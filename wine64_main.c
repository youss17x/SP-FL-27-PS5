/* SPDX-License-Identifier: LGPL-2.1-or-later */
/*
 * Native entry for running Wine's own Unix side inside the title.
 *
 * The title runs one game per process (src/pw_wine_launch.h). Started with
 * no game it shows the launcher, without loading Wine; choosing a game
 * restarts the title with sceSystemServiceLoadExec and the game's
 * arguments. Holding Options+Create in a game sends it Alt+F4; when Wine
 * exits, or the game does not close in time, the title restarts into the
 * launcher.
 *
 * The launcher and a game request the /data mount, where the library is.
 * A game then loads ntdll.prx, prepares Wine's
 * environment and enters __wine_main on a dedicated thread
 * (src/pw_wine_start.c). Wine's stderr reaches ps5log/1 through the sink
 * ntdll exports (Wine patch 0560), so its debug channels become telemetry;
 * the main thread shows the frames Wine's user driver presents (patch 0400)
 * on VideoOut, turns DualSense buttons into Wine key events, and reports
 * Wine's address-space counters until Wine exits the process or the run
 * deadline passes. Wine's audio driver plays its mix on the console's main
 * audio port through the title's audio sink.
 */
#include "ps5log/ps5log.h"
#include "pw_diagnostics.h"
#undef PS5LOG_LOG
#define PS5LOG_LOG(...) pw_diagnostics_log(__VA_ARGS__)
#ifndef PW_BUILD_ID
#define PW_BUILD_ID "unknown"
#endif
#include "../src/pw_wine_start.h"
#include "../src/pw_launcher_render.h"
#include "../src/pw_script_input.h"
#include "../src/pw_wine_launch.h"
#include "pw_data_mount.h"
#include "pw_title_id.h"
#include "pw_audio_ps5.h"
#include "pw_pad_ps5.h"
#include "pw_players_ps5.h"
#include "pw_hid_ps5.h"
#include "pw_videoout_ps5.h"
#include "pw_wine_library.h"
#include "pw_wine_prefix.h"
#include "../src/pw_present.h"
#include "../src/pw_spinner.h"
#include "../src/pw_tsc_calibrate.h"
#include "pw_wine_display.h"
#include "../include/prospero_win.h"
#ifdef PW_PC5
#include "pc5_console.h"
#include "pc5_game.h"
#include "pc5_library.h"
#include "pc5_i18n.h"
#include "pc5_matrix.h"
#include "pc5_tile.h"
#include "pc5_children.h"
#include "pc5.h"
#include "../wine/ps5/pw_pc5_hud.h"
#endif

#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* The title's id; a build for another title sets its own (build_native.sh,
 * PW_TITLE_ID). Its sandbox view of app0 and its Lapy helper follow it. */
#ifndef PW_TITLE_ID
#define PW_TITLE_ID "PPSA99995"
#endif
#define PW_APP_NAME "prospero-win-wine64"

/* Where the title's Wine runtime can be seen: /app0 inside the sandbox;
 * once /data is granted the process sees the real root, where /app0 does
 * not exist (measured), and the sandbox's view of app0 is used instead. */
#define PW_WINE64_RUNTIME "/win/wine/lib/wine/x86_64-unix"
/* Its 64-bit PE modules, among them the WoW64 CPU backends. */
#define PW_WINE64_PE_RUNTIME "/win/wine/lib/wine/x86_64-windows"
#define PW_SANDBOX_APP0 "/mnt/sandbox/" PW_TITLE_ID "_000/app0"
/* The id this process runs as: the titleId of its own app0's param.json,
 * read before /data is granted (find_title_id), or PW_TITLE_ID when that
 * can't be read. A copy of the app under another id (a PC5 home screen tile)
 * then finds its own sandbox, not the one of the id it was built with. */
#define PW_TITLE_PARAM "/app0/sce_sys/param.json"
static char title_id[PW_TITLE_ID_SIZE] = PW_TITLE_ID;
static const char *title_id_from = "built-in";
/* The console counts the sandbox instance up (_001, ...) when an earlier one
 * was left behind, so once /data is granted the one that holds the runtime
 * is looked for (find_sandbox_app0); _000 until then. */
static char sandbox_app0[64] = PW_SANDBOX_APP0;
/* A PC5 home screen tile's runtime: PC5's installed folder, which its pc5-tile.json names
 * (pc5_tile_runtime). The tile holds only what the console starts; its Wine and PC5's
 * files are read from there. "" for any other title. */
static char tile_runtime[128];
static const char *const runtime_roots[] = { "/app0", sandbox_app0, tile_runtime };

/* Games played from a USB drive live behind drive_c/Games/.pw-symlinks
 * ("name<TAB>target\n"), which Wine follows at runtime but host stat() does not. */
static void resolve_game_link(const char *prefix, char *host, size_t size)
{
    char games[PW_WINE_LIBRARY_PATH + 64], table[PW_WINE_LIBRARY_PATH + 80];
    char line[PW_WINE_LIBRARY_PATH + PW_APP_PATH_CAPACITY + 64];
    char resolved[PW_WINE_LIBRARY_PATH + PW_APP_PATH_CAPACITY + 16];
    struct stat st;
    int games_len;
    const char *rel, *rest;
    size_t comp_len;
    FILE *f;

    if (!stat(host, &st)) return;
    games_len = snprintf(games, sizeof(games), "%s/drive_c/Games/", prefix);
    if (games_len <= 0 || (size_t)games_len >= sizeof(games)) return;
    if (strncmp(host, games, (size_t)games_len) != 0) return;
    rel = host + games_len;
    rest = strchr(rel, '/');
    comp_len = rest ? (size_t)(rest - rel) : strlen(rel);
    if (!comp_len) return;
    if (snprintf(table, sizeof(table), "%s.pw-symlinks", games) >= (int)sizeof(table)) return;
    f = fopen(table, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        char *tab;
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        tab = strchr(line, '\t');
        if (!tab || (size_t)(tab - line) != comp_len || strncmp(line, rel, comp_len) != 0)
            continue;
        if (snprintf(resolved, sizeof(resolved), "%s%s", tab + 1, rest ? rest : "") < (int)size) {
            strcpy(host, resolved);
        }
        break;
    }
    fclose(f);
}

/* A Unity game: its program has its "<name>_Data" folder beside it, or Unity's
 * player library (UnityPlayer.dll) from Unity 2017 on. */
static int unity_game(const char *prefix, const char *executable)
{
    char windows[PW_APP_PATH_CAPACITY], host[PW_WINE_LIBRARY_PATH + PW_APP_PATH_CAPACITY + 16];
    const char *slash = strrchr(executable, '\\'), *name;
    size_t dir_length, name_length;
    struct stat st;

    if (!slash || (dir_length = (size_t)(slash - executable)) >= sizeof(windows)) return 0;
    memcpy(windows, executable, dir_length);
    windows[dir_length] = 0;
    if (pw_wine_launch_host_dir(prefix, windows, host, sizeof(host) - 16)) return 0;
    resolve_game_link(prefix, host, sizeof(host) - 16);
    name = slash + 1;
    name_length = strlen(name);
    if (name_length > 4 && name[name_length - 4] == '.' && (name[name_length - 3] | 0x20) == 'e' &&
        (name[name_length - 2] | 0x20) == 'x' && (name[name_length - 1] | 0x20) == 'e')
        name_length -= 4;
    dir_length = strlen(host);
    if (dir_length + 1 + name_length + 5 < sizeof(host)) {
        snprintf(host + dir_length, sizeof(host) - dir_length, "/%.*s_Data", (int)name_length, name);
        if (!stat(host, &st) && S_ISDIR(st.st_mode)) return 1;
    }
    snprintf(host + dir_length, sizeof(host) - dir_length, "/UnityPlayer.dll");
    return !stat(host, &st) && S_ISREG(st.st_mode);
}

/* A Java game with its own Java beside its program (a "jre" folder: Necesse, and libGDX
 * and LWJGL games packed the same way). GLFW, which reads their controllers, finds an Xbox
 * controller through XInput and again through DirectInput, and leaves the second out only
 * when raw input lists it as an XInput device (IG_): without that it saw one controller as
 * two, and every press of a button counted twice (Necesse's inventory opened and closed). */
static int java_game(const char *prefix, const char *executable)
{
    char windows[PW_APP_PATH_CAPACITY], host[PW_WINE_LIBRARY_PATH + PW_APP_PATH_CAPACITY + 16];
    const char *slash = strrchr(executable, '\\');
    size_t dir_length;
    struct stat st;

    if (!slash || (dir_length = (size_t)(slash - executable)) >= sizeof(windows)) return 0;
    memcpy(windows, executable, dir_length);
    windows[dir_length] = 0;
    if (pw_wine_launch_host_dir(prefix, windows, host, sizeof(host) - 16)) return 0;
    resolve_game_link(prefix, host, sizeof(host) - 16);
    dir_length = strlen(host);
    snprintf(host + dir_length, sizeof(host) - dir_length, "/jre");
    return !stat(host, &st) && S_ISDIR(st.st_mode);
}

/* Before anything else: /app0 is not visible once /data is granted. */
static void find_title_id(void)
{
    char id[PW_TITLE_ID_SIZE];

    if (pw_title_id_read(PW_TITLE_PARAM, id) == 0) {
        memcpy(title_id, id, sizeof(title_id));
        title_id_from = "param.json";
    }
    snprintf(sandbox_app0, sizeof(sandbox_app0), "/mnt/sandbox/%s_000/app0", title_id);
}
/* The title's data: profiles/, input/, prefix/ and prefixes/<name>. */
#ifndef PW_WINE64_ROOT_DATA
#define PW_WINE64_ROOT_DATA "/data/spfl27"                  /* when /data is granted */
#endif
#define PW_WINE64_ROOT_SANDBOX "/download0/spfl27"          /* sandbox fallback */
#ifndef PW_WINE64_DEBUG
/* No +seh: WoW64 callback returns unwind with 80000026 many times a second
 * and would flood the sink. */
#define PW_WINE64_DEBUG "err+all,+loaddll,+process"
#endif
#ifndef PW_WINE64_SECONDS
/* A game closes itself this long after it started; 0 lets it run until it
 * is closed. Pinball presents its first frame about 31 s in (run 13). */
#define PW_WINE64_SECONDS 0
#endif
#ifndef PW_WINE64_WAIT_WATCHDOG
/* 1 turns on Wine's wait watchdog (patch 0680): a snapshot of what every
 * thread waits on every two seconds, for stalls that logging hides. */
#define PW_WINE64_WAIT_WATCHDOG 0
#endif
#ifndef PW_WINE64_SCRIPT
/* 1 drives the launcher unattended for validation: it opens
 * PW_WINE64_SCRIPT_CYCLES games, one per cycle in the library's order
 * (starting again after the last), each closed by the deadline above. */
#define PW_WINE64_SCRIPT 0
#endif
#ifndef PW_WINE64_SCRIPT_CYCLES
#define PW_WINE64_SCRIPT_CYCLES 2
#endif

#if PW_WINE64_SCRIPT
/* Unattended runs may also press keys in the game, from <root>/pw_script_keys:
 * one "<milliseconds after the game starts> <virtual-key code>" per line, for
 * instance "45000 0x0d" for ENTER. Each is posted as a press and release. */
#define PW_WINE64_SCRIPT_KEYS_MAX 64
static struct { uint64_t at_ns; uint32_t vk; } script_keys[PW_WINE64_SCRIPT_KEYS_MAX];
static size_t script_key_count, script_key_next;

static void script_keys_load(const char *root)
{
    char path[512];
    FILE *file;
    unsigned long ms, vk;

    script_key_count = script_key_next = 0;
    snprintf(path, sizeof(path), "%s/pw_script_keys", root);
    if (!(file = fopen(path, "r"))) return;
    while (script_key_count < PW_WINE64_SCRIPT_KEYS_MAX && fscanf(file, "%lu %li", &ms, (long *)&vk) == 2) {
        script_keys[script_key_count].at_ns = (uint64_t)ms * 1000000u;
        script_keys[script_key_count].vk = (uint32_t)vk;
        script_key_count++;
    }
    fclose(file);
    PS5LOG_LOG("PW_WINE64 script keys=%u", (unsigned)script_key_count);
}

/* A recorded macro (src/pw_script_input.h) from <root>/pw_script_input,
 * replayed through the path a USB keyboard and mouse take. */
static PwScriptInput script_input;
static size_t script_input_next;
/* What its pad and stick events hold: the game's XInput controller 0 adds
 * it to the DualSense's state every frame (xinput mode only). */
static PwScriptPad script_pad;
static uint64_t script_input_start_ns; /* 0 until its sync text appeared */
static PwScriptInputSync script_input_sync;
static long script_input_sync_offset;
static char script_input_sync_file[768];

static void script_input_load(const char *root)
{
    char path[512];
    FILE *file;
    long length = -1;
    char *text = MAP_FAILED;
    size_t bad = 0, capacity = 0, text_bytes = 0, storage_bytes = 0;
    PwScriptInputEvent *storage = MAP_FAILED;
    int status = PW_ERR_TRUNCATED; /* read short */

    memset(&script_input, 0, sizeof(script_input));
    memset(&script_pad, 0, sizeof(script_pad));
    script_input_next = 0;
    script_input_start_ns = 0;
    snprintf(path, sizeof(path), "%s/pw_script_input", root);
    if (!(file = fopen(path, "rb"))) return;
    /* The title's heap is small: the text and the events get pages of their own. */
    if (!fseek(file, 0, SEEK_END) && (length = ftell(file)) > 0 && !fseek(file, 0, SEEK_SET)) {
        text_bytes = (size_t)length;
        text = mmap(NULL, text_bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (text != MAP_FAILED && fread(text, 1, text_bytes, file) == text_bytes) {
            capacity = pw_script_input_lines(text, text_bytes);
            storage_bytes = capacity * sizeof(*storage);
            storage = mmap(NULL, storage_bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
            status = storage == MAP_FAILED ? PW_ERR_VM :
                     pw_script_input_parse(text, text_bytes, storage, capacity, &script_input, &bad);
        }
    }
    fclose(file);
    if (text != MAP_FAILED) munmap(text, text_bytes);
    if (status != PW_OK && storage != MAP_FAILED) {
        munmap(storage, storage_bytes);
        memset(&script_input, 0, sizeof(script_input));
    }
    if (script_input.sync_path[0]) {
        snprintf(script_input_sync_file, sizeof(script_input_sync_file), "%s/%s", root, script_input.sync_path);
        script_input_sync = (PwScriptInputSync){ script_input.sync_text, 0 };
        /* Only what the file gains from now on: a game's log may keep
         * earlier sessions (Source's -condebug appends). */
        script_input_sync_offset = 0;
        if ((file = fopen(script_input_sync_file, "rb"))) {
            if (!fseek(file, 0, SEEK_END)) script_input_sync_offset = ftell(file);
            if (script_input_sync_offset < 0) script_input_sync_offset = 0;
            fclose(file);
        }
    }
    PS5LOG_LOG("PW_WINE64 script input status=%s events=%u bad_line=%u sync=%s pad_events=%u",
               pw_result_name(status), (unsigned)script_input.count, (unsigned)bad,
               script_input.sync_path[0] ? script_input.sync_path : "-", (unsigned)script_input.pad_events);
}

/* With a sync line, reads what the file gained since the last look; the
 * replay's clock starts once the text appeared. */
static void script_input_poll_sync(uint64_t now)
{
    char chunk[4096];
    size_t got;
    FILE *file;

    if (script_input_start_ns || !script_input.count) return;
    if (!script_input.sync_path[0]) {
        script_input_start_ns = now;
        return;
    }
    if (!(file = fopen(script_input_sync_file, "rb"))) return;
    if (!fseek(file, script_input_sync_offset, SEEK_SET)) {
        while ((got = fread(chunk, 1, sizeof(chunk), file)) > 0) {
            script_input_sync_offset += (long)got;
            if (pw_script_input_sync_feed(&script_input_sync, chunk, got)) {
                script_input_start_ns = now;
                PS5LOG_LOG("PW_WINE64 script input synced at offset=%ld", script_input_sync_offset);
                break;
            }
        }
    }
    fclose(file);
}
#endif

/* The games, from <root>/profiles (native/pw_wine_library.h); nothing is
 * built in. catalog holds the valid ones for pw_wine_launch. */
static PwWineLibrary library;
static PwWineApp catalog[PW_WINE_LIBRARY_MAX];
static char catalog_detail[PW_WINE_LIBRARY_MAX][64];
static size_t catalog_count;
static const char *library_root = PW_WINE64_ROOT_SANDBOX;

/* The largest desktop shown: Wine's PS5 driver defaults to 800x600
 * (WINE_PS5_DESKTOP overrides, 1920x1080 for Warcraft III); bigger frames
 * are counted and dropped. */
enum { PW_WINE64_MAX_FRAME = 1920 * 1200 * 4, PW_WINE64_TICK_US = 16000,
       PW_WINE64_TICKS_PER_S = 60, PW_WINE64_CLOSE_WAIT_S = 5 };

#ifdef PW_PC5
/* PC5: a game closes with the touchpad and Options held for two seconds. */
enum { PAD_CREATE = 0x1u, PAD_OPTIONS = 0x8u, PAD_UP = 0x10u, PAD_RIGHT = 0x20u,
       PAD_DOWN = 0x40u, PAD_LEFT = 0x80u, PAD_L1 = 0x400u, PAD_R1 = 0x800u,
       PAD_CROSS = 0x4000u, PAD_SQUARE = 0x8000u, PAD_TOUCH = 0x100000u, PAD_CLOSE = PAD_OPTIONS | PAD_TOUCH,
       PW_WINE64_CLOSE_HOLD_TICKS = 2 * PW_WINE64_TICKS_PER_S };
#else
enum { PAD_CREATE = 0x1u, PAD_OPTIONS = 0x8u, PAD_UP = 0x10u, PAD_RIGHT = 0x20u,
       PAD_DOWN = 0x40u, PAD_LEFT = 0x80u, PAD_L1 = 0x400u, PAD_R1 = 0x800u,
       PAD_CROSS = 0x4000u, PAD_SQUARE = 0x8000u, PAD_CLOSE = PAD_OPTIONS | PAD_CREATE,
       PW_WINE64_CLOSE_HOLD_TICKS = PW_WINE64_TICKS_PER_S };
#endif
/* The pad core needs a key map to open; the title reads raw edges and maps
 * them with the game's bindings (pw_game_profile). */
static const PwPadKeyMap pad_open_map[] = { { PAD_CROSS, 0x20, 0, 0, "cross" } };

#ifdef PW_PC5
/* PC5's settings in the game: the loading screen, the controller and the
 * frame counter (pc5_game.h, title/ of the PC5 repo). */
static Pc5GameSession pc5_game;
static int pc5_game_on;
void pc5_game_ps5_ops(Pc5GameOps *ops, void (*log)(const char *line));
#endif


int sceSystemServiceLoadExec(const char *path, char *const argv[]);
int sceSystemServiceGetAppIdOfRunningBigApp(void);
int sceSystemServiceKillApp(int app_id, int how, int reason, int core_dump);
int32_t sceKernelLoadStartModule(const char *path, size_t argc, const void *argv,
                                 uint32_t flags, const void *option, int *result);
int sceKernelGetModuleInfo(int32_t handle, void *info);
int sceKernelAvailableFlexibleMemorySize(size_t *bytes);
size_t sceKernelGetDirectMemorySize(void);
int sceKernelAvailableDirectMemorySize(long long start, long long end, size_t alignment, long long *start_out,
                                       size_t *size_out);

/* libkernel's description of one mapping of the title's own address space
 * (the layout every PS4 and PS5 SDK documents). */
typedef struct {
    uintptr_t start, end;
    int64_t offset;
    int32_t protection, memory_type;
    uint8_t flags;     /* bit 0 flexible, 1 direct, 2 stack, 3 pooled, 4 committed */
    char name[32];
} PwVirtualQueryInfo;
int sceKernelVirtualQuery(const void *address, int flags, void *info, size_t size);

/* Who holds the flexible memory: the title's mappings of it, summed by name
 * and protection, largest first. Logged once when less than 64 MiB is left
 * and once below 4 MiB, the levels at which a browser's views and then a
 * new thread's translator state were refused. */
/* The console's direct memory still free, which every allocation of the game and of the GPU comes
 * from: the figure Windows is told (Wine patch 0914, which asks the kernel as MihawkOS's patch
 * 0912 does). The kernel only says where the first free run in a range is, so each answer splits
 * the range in two and both are asked in turn; at most 512 questions and 64 ranges waiting, so
 * the figure is a lower bound. Logged once a minute, so a log that stops shows whether memory had
 * run out. */
static size_t direct_memory_free(size_t *total)
{
    struct range { long long low, high; } waiting[64], now = { 0, 0 };
    const size_t alignment = 0x4000;
    unsigned count = 0, questions = 0;
    size_t free_bytes = 0;

    *total = sceKernelGetDirectMemorySize();
    now.high = (long long)*total;
    for (;;) {
        long long start = 0;
        size_t size = 0;

        if (now.high - now.low >= (long long)alignment && questions++ < 512 &&
            !sceKernelAvailableDirectMemorySize(now.low, now.high, alignment, &start, &size) && size &&
            start >= now.low && size <= (unsigned long long)(now.high - start)) {
            struct range after = { start + (long long)size, now.high };

            free_bytes += size;
            if (after.high - after.low >= (long long)alignment && count < sizeof(waiting) / sizeof(waiting[0]))
                waiting[count++] = after;
            now.high = start;
            continue;
        }
        if (!count) break;
        now = waiting[--count];
    }
    return free_bytes;
}

static void log_flexible_holders(size_t available)
{
    enum { BUCKETS = 64, TOP = 16 };
    struct { char name[33]; int32_t protection; uint64_t bytes; uint32_t count; } bucket[BUCKETS];
    unsigned used = 0, other = 0;
    uint64_t total = 0, unnamed = 0;
    uintptr_t address = 0;
    PwVirtualQueryInfo info;

    memset(bucket, 0, sizeof(bucket));
    for (unsigned steps = 0; steps < 200000; steps++) {
        uint64_t bytes;
        unsigned i;

        memset(&info, 0, sizeof(info));
        if (sceKernelVirtualQuery((const void *)address, 1, &info, sizeof(info)) || info.end <= address) break;
        address = info.end;
        if (!(info.flags & 1)) continue;
        bytes = info.end - info.start;
        total += bytes;
        info.name[sizeof(info.name) - 1] = 0;
        if (!info.name[0]) unnamed += bytes;
        for (i = 0; i < used; i++)
            if (bucket[i].protection == info.protection && !strcmp(bucket[i].name, info.name)) break;
        if (i == used) {
            if (used == BUCKETS) { other++; continue; }
            used++;
            memcpy(bucket[i].name, info.name, sizeof(info.name));
            bucket[i].protection = info.protection;
        }
        bucket[i].bytes += bytes;
        bucket[i].count++;
    }
    PS5LOG_LOG("PW_WINE64 flexible_holders available=%zuK mapped=%lluK unnamed=%lluK buckets=%u overflow=%u",
               available >> 10, (unsigned long long)(total >> 10), (unsigned long long)(unnamed >> 10), used,
               other);
    for (unsigned rank = 0; rank < TOP && rank < used; rank++) {
        unsigned best = rank;
        for (unsigned i = rank + 1; i < used; i++)
            if (bucket[i].bytes > bucket[best].bytes) best = i;
        if (best != rank) {
            __typeof__(bucket[0]) swap = bucket[rank];
            bucket[rank] = bucket[best];
            bucket[best] = swap;
        }
        PS5LOG_LOG("PW_WINE64 flexible_holder rank=%u bytes=%lluK count=%u prot=%#x name=%s", rank + 1,
                   (unsigned long long)(bucket[rank].bytes >> 10), bucket[rank].count,
                   (unsigned)bucket[rank].protection, bucket[rank].name[0] ? bucket[rank].name : "-");
    }
}

static uint64_t now_ns(void)
{
    struct timespec value;

    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) return 0u;
    return (uint64_t)value.tv_sec * 1000000000u + (uint64_t)value.tv_nsec;
}

/* [runtime] fast_clock: the readers pw_tsc_measure takes. */
static uint64_t calibration_clock(void *context) { (void)context; return now_ns(); }
static uint64_t calibration_tsc(void *context) { (void)context; return __builtin_ia32_rdtsc(); }

/* ---- Wine stderr -> ps5log, one line per text line -------------------- */

static char sink_line[1024];
static size_t sink_used;
static pthread_mutex_t sink_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile unsigned long sink_calls;
/* For the log as a game ends (on_exit_report): with Keyboard & mouse, the controls the title
 * still holds down in the game (a key left down shows there), and the buttons pressed and let go
 * within one read of the controller (taps, which the alive line counts too). */
static const PwGameInput *held_input;
static volatile uint32_t held_buttons, held_touch;
static volatile unsigned long long held_taps;

/* Traces of the default channels a game makes many times a second that say nothing about a
 * problem: the process information Unity and Unreal games poll (over half of some games' logs,
 * pushing out what came before) and the environment variables a game reads. Left out of the
 * log and counted (the exit line's quiet=), with the default WINEDEBUG only: a profile's own
 * [debug] line keeps them. -1 until the first line, when WINEDEBUG is set. */
static int quiet_traces = -1;
static unsigned long long quiet_count;

static int is_quiet(const char *line)
{
    const char *trace = strstr(line, ":trace:process:");
    if (!trace) return 0;
    trace += 15;
    return !strncmp(trace, "NtQueryInformationProcess", 25) || !strncmp(trace, "GetEnvironmentVariable", 22);
}

static void wine_output_sink(const char *str, size_t len)
{
    sink_calls++;
    pthread_mutex_lock(&sink_lock);
    if (quiet_traces < 0) {
        const char *debug = getenv("WINEDEBUG");
        quiet_traces = debug && !strcmp(debug, PW_WINE64_DEBUG);
    }
    for (size_t i = 0; i < len; i++) {
        if (str[i] == '\n' || sink_used == sizeof(sink_line) - 1) {
            sink_line[sink_used] = 0;
            if (quiet_traces && is_quiet(sink_line)) quiet_count++;
            else PS5LOG_LOG("WINE %s", sink_line);
            sink_used = 0;
            if (str[i] == '\n') continue;
        }
        sink_line[sink_used++] = str[i];
    }
    pthread_mutex_unlock(&sink_lock);
}

/* ---- frames and input -------------------------------------------------- */

/* Wine presents on its own threads: keep a copy for the main thread. The
 * two frame buffers are mapped, not static: the title image must stay clear
 * of the low range PE32 executables occupy, and libc's heap is too small. */
static PwWineFrameBox frames;
static uint8_t *frame_shown;

static int wine_present(void *context, const void *bgra, uint32_t width, uint32_t height,
                        uint32_t stride)
{
    (void)context;
    return pw_wine_frame_box_put(&frames, bgra, width, height, stride);
}

/* A game presenting with Vulkan scans out through the GPU driver's own video
 * output (patch 0460), which the title must close first. The main thread
 * owns the title's, so the driver's request waits for it to be closed. */
static int display_request, display_closed;
enum { PW_WINE64_QUIESCE_MS = 500 };

/* Wine's dlsym, for the exports of the modules it loaded (libvulkan.prx). */
static void *(*wine_dlsym_fn)(void *, const char *);

/* Once the display is Vulkan's, the game's last flips are still on their
 * way when Wine exits: RADV's own flip thread submits them after the game's
 * threads are gone. A process replaced with such a flip queued stayed at
 * the system's "Closing" screen (Project Eagle, 2026-10-12). libvulkan.prx
 * drains them (pw_videoout_quiesce); an older driver has no such export. */
static void display_quiesce(const char *reason)
{
    int (*quiesce)(unsigned, unsigned *, int *);
    unsigned waited = 0;
    int pending = 0, status;

    if (!__atomic_load_n(&display_closed, __ATOMIC_ACQUIRE) || !wine_dlsym_fn) return;
    quiesce = (int (*)(unsigned, unsigned *, int *))(uintptr_t)wine_dlsym_fn(NULL, "pw_videoout_quiesce");
    if (!quiesce) {
        PS5LOG_LOG("PW_WINE64 display quiesce reason=%s status=unavailable", reason);
        return;
    }
    status = quiesce(PW_WINE64_QUIESCE_MS, &waited, &pending);
    PS5LOG_LOG("PW_WINE64 display quiesce reason=%s status=%d waited_ms=%u pending=%d", reason, status,
               waited, pending);
}

static int wine_release_display(void *context)
{
    (void)context;
    __atomic_store_n(&display_request, 1, __ATOMIC_RELEASE);
    for (int waited = 0; waited < 5000; waited++) {
        if (__atomic_load_n(&display_closed, __ATOMIC_ACQUIRE)) return 0;
        usleep(1000);
    }
    return -1;
}

/* ---- sound -------------------------------------------------------------- */

/* Wine's audio driver (wine/wineps5) mixes every stream a game plays into
 * one grain at a time and hands it to this sink, which plays it on the
 * console's main port. sceAudioOutOutput returns once the port has taken
 * the grain, so the port clocks the driver. */
_Static_assert(PW_WINE_AUDIO_GRAIN == PW_AUDIO_PS5_GRAIN && PW_WINE_AUDIO_RATE == PW_AUDIO_PS5_RATE,
               "Wine's audio grain is the port's");
static PwAudioPs5Ops audio_ops;
static int audio_port = -1;
/* Channels per frame the port takes: 2, or 8 (7.1) for a game's surround Sound output in PC5
 * (WINE_PS5_SPEAKERS 6 or 8, which the driver reads too: it offers games 5.1 or 7.1). */
static unsigned audio_channels = PW_AUDIO_PS5_CHANNELS;
/* Grains played, those with any sound in them, and the loudest sample since the last alive
 * line (0 to 32768): "audible" alone can't tell a game's sound from noise a step above
 * silence, and a player who hears nothing needs to know which. */
static volatile unsigned long audio_grains, audio_audible;
static volatile int audio_peak;

static int wine_audio(void *context, const int16_t *frames)
{
    int peak = 0;
    (void)context;
    audio_grains++;
    for (size_t i = 0; i < (size_t)audio_channels * PW_WINE_AUDIO_GRAIN; i++) {
        int level = frames[i] < 0 ? -(int)frames[i] : frames[i];
        if (level > peak) peak = level;
    }
    if (peak) audio_audible++;
    if (peak > audio_peak) audio_peak = peak;
    return audio_ops.output(audio_port, frames) < 0 ? -1 : 0;
}

/* Scale a frame onto the whole screen as the profile asks (fit keeps the
 * aspect ratio: 800x600 becomes 1440x1080), straight into the scanout, and
 * flip it. */
/*
 * Once a game's Vulkan swapchain owns the video output, its GDI frames (a
 * DirectShow movie drawn outside Direct3D) are shown through RADV's VideoOut
 * WSI while no swapchain presents: libvulkan.prx's pw_videoout_idle and
 * pw_videoout_show_tiled, found with Wine's dlsym among the modules it has
 * loaded (a NULL handle), which never loads a second driver. The frame is
 * drawn as the title's own presenter draws it.
 */
typedef struct VulkanFrames {
    int resolved;
    int swapchain_seen;        /* a swapchain of the game's has presented (the display was busy) */
    int (*idle)(void);
    int (*show_tiled)(const void *, uint64_t, uint32_t, uint32_t);
    uint32_t *tiled;
    uint64_t shown, busy, failed;
    uint64_t kept;             /* empty desktop frames that left a swapchain's picture on screen */
    uint64_t busy_ns;          /* when the display was last seen busy with a swapchain's flips */
    uint64_t held;             /* loading screens not drawn over a swapchain's picture */
} VulkanFrames;

static void vulkan_frames_resolve(VulkanFrames *vf, const PwPrxDescriptor *ntdll)
{
    void *(*wine_dlsym)(void *, const char *) = (void *(*)(void *, const char *))
        (uintptr_t)pw_prx_lookup(ntdll, "dlsym");

    vf->resolved = 1;
    if (wine_dlsym) {
        vf->idle = (int (*)(void))(uintptr_t)wine_dlsym(NULL, "pw_videoout_idle");
        vf->show_tiled = (int (*)(const void *, uint64_t, uint32_t, uint32_t))
            (uintptr_t)wine_dlsym(NULL, "pw_videoout_show_tiled");
    }
    if (vf->idle && vf->show_tiled) {
        void *tiled = mmap(NULL, PW_VIDEOOUT_PS5_FRAME_BYTES, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANON, -1, 0);
        vf->tiled = tiled == MAP_FAILED ? NULL : tiled;
    }
    PS5LOG_LOG("PW_WINE64 vulkan frames idle=%d show=%d buffer=%d", vf->idle != NULL,
               vf->show_tiled != NULL, vf->tiled != NULL);
}

/*
 * While a game loads, Wine and the game show nothing for seconds: the
 * title shows a spinner (src/pw_spinner.h) until the game's first frame
 * with content, or until it has presented with Vulkan for a second on end.
 * One present is not enough: a Direct3D game presents once when it creates
 * its device, then loads for seconds (Warcraft III: 25 s, measured). Blank
 * frames until then are not shown. Half a second passes first, so a game
 * that is quick to show something never flashes it.
 */
enum { PW_WINE64_SPINNER_DELAY_MS = 500, PW_WINE64_SPINNER_STEP_MS = 83,
       PW_WINE64_PRESENTING_MS = 1000, PW_WINE64_LOADING_BACK_MS = 3000 };
typedef struct Loading {
    int content;               /* the game has shown something */
    uint32_t *pixels;          /* PW_SPINNER_WIDTH x PW_SPINNER_HEIGHT */
    uint32_t step;
    uint64_t next_ns;
    uint64_t presenting_since;  /* the Vulkan driver busy without a pause, or 0 */
} Loading;

/* The game has shown something: no more splash screen. */
#ifndef PW_PC5
#include "spfl_ime_ps5.h"
static SpflImeState g_spfl_ime;
#endif

extern const uint32_t *spfl27_splash_next(const char *app, uint32_t step);
extern void spfl27_splash_free(void);
extern void spfl27_console_run(const char *root, const char *app, void (*play_fn)(const char *id));
extern void spfl27_apply_game_env(const char *root);

static const char *spfl27_app_root(void)
{
    for (size_t i = 0; i < sizeof(runtime_roots) / sizeof(runtime_roots[0]); i++) {
        char p[256];
        struct stat st;
        if (!runtime_roots[i][0]) continue;
        snprintf(p, sizeof(p), "%s/runtime/font.ttf", runtime_roots[i]);
        if (stat(p, &st) == 0) return runtime_roots[i];
    }
    return "/app0";
}

static void loading_done(Loading *loading, const char *by)
{
    if (loading->content) return;
    loading->content = 1;
    spfl27_splash_free();
#ifdef PW_PC5
    if (pc5_game_on) pc5_game_loading_done(&pc5_game);
#endif
    PS5LOG_LOG("PW_WINE64 loading done by=%s spinner_steps=%u", by, loading->step);
}

/* The splash screen's next image, or NULL when none is due. */
static const PwPresentFrame *loading_frame(Loading *loading, uint64_t now, uint64_t started,
                                           PwPresentFrame *frame)
{
    (void)started;
    if (loading->content || now < loading->next_ns) return NULL;
    const char *app = spfl27_app_root();
    const uint32_t *pixels = spfl27_splash_next(app, loading->step++);
    loading->next_ns = now + 33000000ull;
    if (!pixels) return NULL;
    *frame = (PwPresentFrame){ (const uint8_t *)pixels, 960, 540, 960 * 4, PW_PRESENT_BGRX8 };
    return frame;
}

/* Whether a frame the game drew is shown: always once it has shown content. */
static int loading_admits(Loading *loading, const PwPresentView *view)
{
    if (!loading->content &&
        !pw_spinner_frame_blank(view->pixels, view->width, view->height, view->stride))
        loading_done(loading, "frame");
    return loading->content;
}

/* Draws frame for the Vulkan driver and shows it: 1 when shown. */
static int vulkan_frames_flip(VulkanFrames *vf, const PwPresentFrame *frame, int scaling)
{
    if (pw_videoout_ps5_draw_scaled(frame, scaling, 0x000000u, vf->tiled) != PW_OK) {
        vf->failed++;
        return 0;
    }
    int status = vf->show_tiled(vf->tiled, PW_VIDEOOUT_PS5_FRAME_BYTES, PW_VIDEOOUT_PS5_WIDTH,
                                PW_VIDEOOUT_PS5_HEIGHT);
    if (status == 0) vf->shown++;
    else if (status == 1) vf->busy++;
    else if (!vf->failed++) PS5LOG_LOG("PW_WINE64 vulkan frames show failed=%d", status);
    return status == 0;
}

/* 1 when the newest GDI frame, or the spinner while the game loads, was
 * shown through the Vulkan driver. A game presenting has shown content. */
static int vulkan_frames_show(VulkanFrames *vf, uint64_t *sequence, int scaling, Loading *loading,
                              uint64_t now, uint64_t started)
{
    PwPresentView view;
    PwPresentFrame spinner;
    const PwPresentFrame *next;

    if (!vf->tiled) return 0;
    if (!vf->idle()) {
        vf->swapchain_seen = 1;
        vf->busy_ns = now;
        if (!loading->presenting_since) loading->presenting_since = now;
        else if (now - loading->presenting_since >= PW_WINE64_PRESENTING_MS * 1000000ull)
            loading_done(loading, "vulkan");
        return 0;
    }
    loading->presenting_since = 0;
    if (pw_wine_frame_box_take(&frames, sequence, frame_shown, PW_WINE64_MAX_FRAME, &view) == 1 &&
        loading_admits(loading, &view)) {
        /* The display counts as idle 150 ms after a swapchain's last flip, and a game that
         * draws through its swapchain only when something changes (a loading screen's bar,
         * a still menu: Warcraft III, Age of Empires II HD) leaves it so; the desktop's frame
         * a moved pointer then makes is black where the game's window is, and it took the
         * game's picture's place: the screen flickered black. Once a swapchain has shown the
         * game, an empty desktop frame leaves its picture; one with something on it (a
         * message box, a launcher) still shows. */
        if (vf->swapchain_seen && pw_spinner_frame_blank(view.pixels, view.width, view.height, view.stride)) {
            vf->kept++;
            return 0;
        }
        const PwPresentFrame frame = { view.pixels, view.width, view.height, view.stride,
                                       PW_PRESENT_BGRX8 };
        return vulkan_frames_flip(vf, &frame, scaling);
    }
    /* A game that draws its own loading screen only now and then (Silence of the Siren) leaves
     * the display idle between its pictures, before it has presented for a second on end: the
     * loading screen came back over its picture each time, and the two flickered. It comes back
     * only once the game has drawn nothing for PW_WINE64_LOADING_BACK_MS, as when a game
     * presents once as it starts and then loads for seconds (Warcraft III). */
    if (vf->swapchain_seen && !loading->content &&
        now - vf->busy_ns < PW_WINE64_LOADING_BACK_MS * 1000000ull) {
        vf->held++;
        return 0;
    }
    if ((next = loading_frame(loading, now, started, &spinner)))
        return vulkan_frames_flip(vf, next, PW_PRESENT_SCALE_FIT);
    return 0;
}

static int show_scaled(PwVideoOutPs5 *video, const PwPresentView *view, int scaling)
{
    const PwPresentFrame frame = { view->pixels, view->width, view->height, view->stride,
                                   PW_PRESENT_BGRX8 };

    return pw_videoout_ps5_present_scaled(video, &frame, scaling, 0x000000u);
}

/* ---- fd 1 and fd 2 -> ps5log ------------------------------------------- */

/* The in-process wineserver writes its errors with fprintf(stderr), and a
 * console program's output reaches Wine's standard output handle, fd 1,
 * neither of which a title shows: each becomes one end of a socket pair
 * (pipe() is not available and dup2 onto fd 2 is refused, measured) whose
 * lines a thread forwards as "WINESERVER ..." and "STDOUT ..." records. */
typedef struct PwFdForward { int reader; const char *tag; } PwFdForward;

static void *forward_fd(void *arg)
{
    const PwFdForward *forward = arg;
    char buffer[1024];
    size_t used = 0;

    for (;;) {
        ssize_t got = read(forward->reader, buffer + used, sizeof(buffer) - 1 - used);
        if (got <= 0) break;
        used += (size_t)got;
        for (;;) {
            char *newline = memchr(buffer, '\n', used);
            if (!newline && used < sizeof(buffer) - 1) break;
            size_t line = newline ? (size_t)(newline - buffer) : used;
            buffer[line] = 0;
            if (line && buffer[line - 1] == '\r') buffer[line - 1] = 0;
            PS5LOG_LOG("%s %s", forward->tag, buffer);
            line += newline ? 1u : 0u;
            memmove(buffer, buffer + line, used - line);
            used -= line;
        }
    }
    return NULL;
}

/* Close fd first: descriptors are allocated lowest first, so one end of the
 * new pair takes its number. Both ends of a socket pair are alike, so that
 * end is the writer and the other the reader, with no dup2. */
static int capture_fd(int fd, PwFdForward *forward)
{
    int pair[2];
    pthread_t thread;

    close(fd);
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair) != 0) return -1;
    if (pair[0] == fd || pair[1] == fd) {
        forward->reader = pair[0] == fd ? pair[1] : pair[0];
    } else {
        /* lower numbers were free too: move the writer onto fd */
        forward->reader = pair[0];
        if (dup2(pair[1], fd) != fd) return -3;
    }
    return pthread_create(&thread, NULL, forward_fd, forward) ? -4 : 0;
}

/* ---- one game per process -------------------------------------------- */

static PwWineLaunch launch;

/* Replace this process with the title again: app's game, or the launcher
 * when app is NULL. /app0 is not visible once /data is granted, so the
 * sandbox's view of the same eboot is tried next. A game started from a home
 * screen tile is told so (exit_after): closing it closes the title. Returns
 * only on failure. */
static void restart_title_exit(const PwWineApp *app, uint32_t cycle, const char *reason, unsigned exit_after)
{
    static char sandbox_eboot[sizeof(sandbox_app0) + 16];
    const char *const eboots[] = { "/app0/eboot.bin", sandbox_eboot };
    static char storage[2 * PW_WINE_LAUNCH_PATH_MAX + 64];
    char *next[PW_WINE_LAUNCH_ARGS + 1];   /* and PC5's lang= */
    size_t words;

    snprintf(sandbox_eboot, sizeof(sandbox_eboot), "%s/eboot.bin", sandbox_app0);
    if (!(words = pw_wine_launch_argv_exit(app, cycle, exit_after, storage, sizeof(storage), next,
                                           PW_WINE_LAUNCH_ARGS))) {
        PS5LOG_LOG("PW_WINE64 restart refused: arguments do not fit");
        return;
    }
#ifdef PW_PC5
    /* The game's loading screen is in PC5's language, as PC5 showed it handing the game over:
     * the language goes with it. */
    if (app) {
        static char lang[24];
        snprintf(lang, sizeof(lang), "lang=%s", pc5_i18n_code());
        next[words++] = lang;
        next[words] = NULL;
    }
#endif
#ifdef PW_PC5
    pc5_children_stop(reason);   /* the programs a game started end before the title does */
#endif
    display_quiesce(reason);
    for (size_t i = 0; i < sizeof(eboots) / sizeof(eboots[0]); i++) {
        PS5LOG_LOG("PW_WINE64 restart to=%s cycle=%u reason=%s eboot=%s", app ? app->id : "launcher",
                   (unsigned)cycle, reason, eboots[i]);
        pw_diagnostics_close(reason);
        int rc = sceSystemServiceLoadExec(eboots[i], next);
        pw_diagnostics_resume();
        PS5LOG_LOG("PW_WINE64 restart failed rc=0x%08x", (unsigned)rc);
    }
}

static void restart_title(const PwWineApp *app, uint32_t cycle, const char *reason)
{
    restart_title_exit(app, cycle, reason, 0);
}

/* A game a home screen tile started has ended: the title closes as an app does, back to the
 * home screen. exit() and _exit() raise SIGSYS on the console, which then reports the title as
 * crashed (CE-108255-1) over a game that closed normally. So the title asks the console's
 * shell to end it, by its own app id (sceSystemServiceKillApp, as other homebrew closes
 * itself), or failing that with LoadExec("exit"), and waits for it; refused both ways, it goes
 * back to PC5 rather than crash. Never returns. */
static void close_title_to_home(const char *reason)
{
    int app = sceSystemServiceGetAppIdOfRunningBigApp(), killed = -1, exited = -1;

    PS5LOG_LOG("PW_WINE64 exit to the home screen: started from a tile app=%d", app);
#ifdef PW_PC5
    pc5_children_stop(reason);
#endif
    display_quiesce(reason);
    pw_diagnostics_close(reason);
    if (app > 0) killed = sceSystemServiceKillApp(app, -1, 0, 0);
    for (int i = 0; killed >= 0 && i < 100; i++) usleep(100000);   /* the shell ends the title */
    exited = sceSystemServiceLoadExec("exit", NULL);
    for (int i = 0; exited >= 0 && i < 100; i++) usleep(100000);
    pw_diagnostics_resume();
    PS5LOG_LOG("PW_WINE64 tile exit refused app=%d kill=0x%08x exit=0x%08x: back to PC5", app, (unsigned)killed,
               (unsigned)exited);
    restart_title(NULL, launch.cycle + 1u, "tile-exit-refused");
    for (;;) usleep(1000000);   /* exit() would be taken for a crash: the player closes it */
}

/* Wine ends the process with exit() when its last program ends: go back to
 * the launcher, or, for a game a home screen tile started, to the home
 * screen (close_title_to_home: the console ends the process). */
static void load_catalog(void);

static void on_exit_report(void)
{
#ifdef PW_PC5
    pc5_children_stop("wine-exit");
#endif
    if (held_input) {
        char held[256];
        pw_wine_held_names(held_input, held_buttons, held_touch, held, sizeof(held));
        PS5LOG_LOG("PW_WINE64 keys held at exit: %s (taps=%llu)", held, held_taps);
    }
    PS5LOG_LOG("PW_WINE64 exit sink_calls=%lu quiet=%llu", sink_calls, quiet_count);
#ifdef PW_PC5
    /* The game's launcher started the game (Wine patch 0923): PC5 writes the game's profile
     * for that program, and the title starts it, as the launcher would have, back to PC5
     * or to the home screen after it as before. */
    if (launch.mode == PW_WINE_LAUNCH_GAME && launch.app && pc5_game_on) {
        char id[PW_WINE_LAUNCH_ID_MAX], error[PC5_ERROR];
        snprintf(id, sizeof(id), "%s", launch.app->id);
        int handed = pc5_handoff_take(library_root, id, error, sizeof(error));
        if (handed < 0) PS5LOG_LOG("PC5 hand-off refused: %s", error);
        if (handed > 0) {
            load_catalog();
            for (size_t i = 0; i < catalog_count; i++) {
                if (strcmp(catalog[i].id, id)) continue;
                PS5LOG_LOG("PC5 hand-off: %s starts the program its launcher started", id);
                restart_title_exit(&catalog[i], launch.cycle + 1u, "handoff", launch.exit_after);
                break;
            }
            PS5LOG_LOG("PC5 hand-off: %s could not be started again", id);
        }
    }
#endif
    if (launch.mode == PW_WINE_LAUNCH_GAME && launch.exit_after) close_title_to_home("tile-exit");
    restart_title(NULL, launch.cycle + 1u, "wine-exit");
    pw_diagnostics_close("wine64-exit");
}

/* The sandbox instance whose app0 holds the runtime, once /data is granted. */
static void find_sandbox_app0(void)
{
    for (unsigned i = 0; i < 256; i++) {
        char candidate[sizeof(sandbox_app0)], ntdll[sizeof(sandbox_app0) + 64];
        struct stat st;

        snprintf(candidate, sizeof(candidate), "/mnt/sandbox/%s_%03u/app0", title_id, i);
        snprintf(ntdll, sizeof(ntdll), "%s" PW_WINE64_RUNTIME "/ntdll.prx", candidate);
        int found = stat(ntdll, &st) == 0;
        /* A PC5 home screen tile's has no Wine of its own: its pc5-tile.json, then. */
        snprintf(ntdll, sizeof(ntdll), "%s/pc5-tile.json", candidate);
        found = found || stat(ntdll, &st) == 0;
        if (found) {
            if (strcmp(candidate, sandbox_app0)) PS5LOG_LOG("PW_WINE64 sandbox app0=%s", candidate);
            memcpy(sandbox_app0, candidate, sizeof(sandbox_app0));
            return;
        }
    }
}


/* ---- library ------------------------------------------------------------ */


/* Complete the one-shot helper exchange before loading profiles or starting
 * Wine. A failed or incomplete request closes this process to Home. */
static int open_library(void)
{
    PwDataMountResult mount;
    int status;

    status = pw_data_mount_request(&mount);
    if (status == 0) {
        library_root = PW_WINE64_ROOT_DATA;
        (void)mkdir(library_root, 0777);
    }
    PS5LOG_LOG("PW_WINE64 data_mount data_before=%d elevated_before=%d helper_completed=%d "
               "helper_errno=%d data_after=%d elevated_after=%d waited_ms=%d settled_ms=%d root=%s",
               mount.data_before, mount.elevated_before, mount.helper_completed,
               mount.helper_errno, mount.data_after, mount.elevated_after, mount.waited_ms,
               mount.settled_ms, status == 0 ? library_root : "unavailable");
    if (status != 0) return -1;
    {
        /* Open files: a game that keeps many open (an Unreal Engine game's archives, an
         * Unreal Engine 2 game's packages) ran out at the process's soft limit, "Too many
         * open files", where Windows has no such limit: raised to the hard one. */
        struct rlimit files;
        if (!getrlimit(RLIMIT_NOFILE, &files)) {
            long long was = (long long)files.rlim_cur;
            if (files.rlim_cur < files.rlim_max) {
                files.rlim_cur = files.rlim_max;
                if (setrlimit(RLIMIT_NOFILE, &files)) getrlimit(RLIMIT_NOFILE, &files);
            }
            PS5LOG_LOG("PW_WINE64 open_files limit=%lld was=%lld most=%lld", (long long)files.rlim_cur, was,
                       (long long)files.rlim_max);
        }
    }
    find_sandbox_app0();
    load_catalog();
    return 0;
}

/* The games: every valid profile under the library root. Read again when PC5
 * starts a game, which may be one it installed since this process began. */
static void load_catalog(void)
{
    int status = pw_wine_library_load(&library, library_root);
    catalog_count = 0;
    for (uint32_t i = 0; i < library.count; i++) {
        const PwWineLibraryEntry *entry = &library.entries[i];
        if (entry->status != PW_OK) {
            PS5LOG_LOG("PW_WINE64 profile refused file=%s status=%s", entry->file,
                       pw_result_name(entry->status));
            continue;
        }
        const PwGameProfile *game = &entry->profile;
        if (game->display.width)
            snprintf(catalog_detail[catalog_count], sizeof(catalog_detail[0]), "%s  %s  %ux%u",
                     game->app.architecture == PW_APP_ARCH_PE64 ? "pe64" : "pe32",
                     game->app.graphics == PW_APP_GRAPHICS_DXVK ? "dxvk" :
                     game->app.graphics == PW_APP_GRAPHICS_ZINK ? "opengl" : "gdi",
                     (unsigned)game->display.width, (unsigned)game->display.height);
        else
            snprintf(catalog_detail[catalog_count], sizeof(catalog_detail[0]), "%s  %s",
                     game->app.architecture == PW_APP_ARCH_PE64 ? "pe64" : "pe32",
                     game->app.graphics == PW_APP_GRAPHICS_DXVK ? "dxvk" :
                     game->app.graphics == PW_APP_GRAPHICS_ZINK ? "opengl" : "gdi");
        catalog[catalog_count] = (PwWineApp){ game->app.id, game->app.name,
                                              catalog_detail[catalog_count], game->app.executable };
        catalog_count++;
    }
    PS5LOG_LOG("PW_WINE64 library status=%s listed_by=%d scan_errno=%d entries=%u games=%u "
                   "root=%s", pw_result_name(status), library.listed_by, library.scan_error,
               (unsigned)library.count, (unsigned)catalog_count, library_root);
}

/* The USB keyboard and mouse's log lines. */
static void hid_log(const char *line)
{
    PS5LOG_LOG("PW_WINE64 hid %s", line);
}

/* Players 2 to 4's log lines (pw_players_ps5.c writes them whole). */
static void players_log(const char *line)
{
    PS5LOG_LOG("%s", line);
}

/* The process's CPU time, user and system, in milliseconds: a stall that
 * waits shows no growth, one that spins grows by a core a second. */
static unsigned long long cpu_ms(void)
{
    struct rusage usage;

    if (getrusage(RUSAGE_SELF, &usage)) return 0;
    return (unsigned long long)(usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) * 1000u +
           (unsigned long long)(usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1000u;
}

/* The process's file system blocks read and written so far: a stall while a
 * game saves shows whether the disk is busy (Postal 2's two seconds). */
static void io_blocks(long *in, long *out)
{
    struct rusage usage;

    *in = *out = 0;
    if (getrusage(RUSAGE_SELF, &usage)) return;
    *in = usage.ru_inblock;
    *out = usage.ru_oublock;
}

/* ---- launcher ----------------------------------------------------------- */

/* Shown until a game is chosen; Wine is not loaded. Does not return. */
static void run_launcher(void)
{
    static PwVideoOutPs5 video;
    static PwPadPs5 pad;
    PwPadPs5Ops pad_ops;
    PwLauncherItem items[PW_WINE_LIBRARY_MAX];
    const size_t frame_bytes = (size_t)PW_LAUNCHER_RENDER_WIDTH * PW_LAUNCHER_RENDER_HEIGHT * 4u;
    uint8_t *frame = mmap(NULL, frame_bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    PwLauncherScene scene = { items, 0, PW_LAUNCHER_RENDER_NONE,
        launch.refused ? "THAT GAME IS NOT IN THE LIBRARY" :
        !catalog_count ? "ADD PROFILES TO /DATA/PROSPERO-WIN/PROFILES" :
        launch.cycle ? "WELCOME BACK" : "CHOOSE A GAME" };
    static PwHidPs5 hid;
    int video_status = pw_videoout_ps5_open(&video), pad_status = pw_pad_ps5_platform_ops(&pad_ops);
    int hid_status, dirty = 1, chosen = -1;

    if (pad_status == PW_OK)
        pad_status = pw_pad_ps5_open(&pad, &pad_ops, pad_open_map,
                                     sizeof(pad_open_map) / sizeof(pad_open_map[0]));
    /* A USB keyboard works the launcher too, the pad's user's or else the
     * foreground user's, as in a game. */
    {
        int32_t user = pad_status == PW_OK ? pad.user_id : -1;
        if (user < 0 && pw_pad_ps5_platform_ops(&pad_ops) == PW_OK) {
            (void)pad_ops.user_initialize(NULL);
            (void)pad_ops.foreground_user(&user);
        }
        hid_status = pw_hid_ps5_open(&hid, pw_hid_ps5_system_ops(hid_log), user);
    }
    /* The games, then the refused profiles, listed by file as not available. */
    for (size_t i = 0; i < catalog_count; i++)
        items[scene.count++] = (PwLauncherItem){ catalog[i].name, catalog[i].detail, 1 };
    for (uint32_t i = 0; i < library.count; i++)
        if (library.entries[i].status != PW_OK)
            items[scene.count++] = (PwLauncherItem){ library.entries[i].file, "profile refused", 0 };
    if (scene.count) scene.selected = 0;
    PS5LOG_LOG("PW_WINE64 launcher video=%s pad=%s hid=%s frame=%d apps=%u cycle=%u refused=%u script=%d",
               pw_result_name(video_status), pw_result_name(pad_status), pw_result_name(hid_status),
               frame != MAP_FAILED,
               (unsigned)catalog_count, (unsigned)launch.cycle, launch.refused, PW_WINE64_SCRIPT);
    char log_status[80], report_path[96];
    snprintf(report_path, sizeof(report_path), "GET LOGS OVER FTP: %s/LOGS", library_root);
    int report_help = 0;
    pw_diagnostics_status(log_status, sizeof(log_status));
    scene.status = log_status;
    for (uint64_t tick = 1; chosen < 0; tick++) {
        pw_diagnostics_tick(now_ns());
        if (tick % PW_WINE64_TICKS_PER_S == 0 && !report_help) {
            pw_diagnostics_status(log_status, sizeof(log_status)); dirty = 1;
        }
        uint32_t before = scene.selected;
        if (pad_status == PW_OK && pw_pad_ps5_read(&pad) == PW_OK) {
            static const struct { uint32_t button; PwLauncherAction action; } pad_actions[] = {
                { PAD_RIGHT, PW_LAUNCHER_ACTION_RIGHT }, { PAD_LEFT, PW_LAUNCHER_ACTION_LEFT },
                { PAD_DOWN, PW_LAUNCHER_ACTION_DOWN }, { PAD_UP, PW_LAUNCHER_ACTION_UP },
                { PAD_CROSS, PW_LAUNCHER_ACTION_CHOOSE },
            };
            if (pad.core.pressed_edges & PAD_OPTIONS) {
                report_help = !report_help;
                scene.status = report_help ? report_path : log_status;
                dirty = 1;
            }
            for (size_t i = 0; i < sizeof(pad_actions) / sizeof(pad_actions[0]); i++)
                if ((pad.core.pressed_edges & pad_actions[i].button) &&
                    pw_launcher_navigate(&scene, pad_actions[i].action, (uint32_t)catalog_count))
                    chosen = (int)scene.selected;
        }
        /* Key presses; a keyboard plugged in later is found every few seconds. */
        if (hid.ops.load_module) {
            PwHidPs5Poll poll;

            if (hid_status != PW_OK && tick % (5 * PW_WINE64_TICKS_PER_S) == 0)
                hid_status = pw_hid_ps5_retry(&hid);
            pw_hid_ps5_poll(&hid, &poll);
            for (size_t i = 0; i < poll.count && chosen < 0; i++)
                if (poll.events[i].kind == PW_HID_EVENT_KEY && poll.events[i].down &&
                    pw_launcher_navigate(&scene, pw_launcher_key_action(poll.events[i].code),
                                         (uint32_t)catalog_count))
                    chosen = (int)scene.selected;
        }
        dirty |= scene.selected != before;
        if (PW_WINE64_SCRIPT && tick == 3 * PW_WINE64_TICKS_PER_S) {
            if (launch.cycle >= PW_WINE64_SCRIPT_CYCLES) {
                PS5LOG_LOG("PW_WINE64 launcher script done cycles=%u", (unsigned)launch.cycle);
                pw_diagnostics_close("wine64-script-done");
                _exit(0);
            }
            /* One game per cycle, in the library's order. */
            if (catalog_count) chosen = (int)(launch.cycle % catalog_count);
        }
        if (dirty && video_status == PW_OK && frame != MAP_FAILED) {
            const PwPresentTarget target = { frame, PW_LAUNCHER_RENDER_WIDTH, PW_LAUNCHER_RENDER_HEIGHT,
                                             PW_LAUNCHER_RENDER_WIDTH * 4u, frame_bytes };
            const PwPresentView view = { frame, target.width, target.height, target.stride,
                                           (uint32_t)frame_bytes };
            int status = pw_launcher_render(&scene, &target);
            if (status == PW_OK) status = pw_videoout_ps5_present(&video, &view);
            if (status != PW_OK) PS5LOG_LOG("PW_WINE64 launcher present=%s", pw_result_name(status));
            dirty = 0;
        } else {
            usleep(PW_WINE64_TICK_US);
        }
    }
    PS5LOG_LOG("PW_WINE64 launcher chose=%s", catalog[chosen].id);
    if (pad_status == PW_OK) (void)pw_pad_ps5_close(&pad);
    if (video_status == PW_OK) (void)pw_videoout_ps5_close(&video);
    restart_title(&catalog[chosen], launch.cycle, "launcher");
    pw_diagnostics_close("wine64-launch-failed");
    _exit(1);
}

#ifdef PW_PC5
/* ---- PC5: its screens in place of the launcher (title/ of the PC5 repo) ---- */

static void pc5_log(const char *line)
{
    PS5LOG_LOG("%s", line);
}

/* Starts the game PC5 chose. The profiles are read again first: PC5 may
 * have installed the game, or written its profile again, since this process
 * began. Returns only when the title could not be restarted. */
static void pc5_play(const char *id)
{
    /* The game a home screen tile asked for closes back to the home screen
     * when the tile said so; any other goes back to PC5. */
    unsigned exit_after = launch.exit_after && launch.start[0] && !strcmp(id, launch.start);

    load_catalog();
    for (size_t i = 0; i < catalog_count; i++)
        if (!strcmp(catalog[i].id, id)) {
            restart_title_exit(&catalog[i], launch.cycle, "pc5", exit_after);
            break;
        }
    PS5LOG_LOG("PW_WINE64 pc5 play failed id=%s", id);
}

/* The app's folder with PC5's files in it (pc5/fonts.bin), or NULL. */
static const char *pc5_app_root(void)
{
    for (size_t i = 0; i < sizeof(runtime_roots) / sizeof(runtime_roots[0]); i++) {
        char fonts[160];
        struct stat st;
        if (!runtime_roots[i][0]) continue;
        snprintf(fonts, sizeof(fonts), "%s/pc5/fonts.bin", runtime_roots[i]);
        if (stat(fonts, &st) == 0) return runtime_roots[i];
    }
    return NULL;
}

/* A home screen tile that is an app of its own (pc5_tile.h): a copy of PC5's app with
 * pc5-tile.json beside its eboot. On the tile's own start (no arguments: not a restart of
 * this title) its game is readied as PC5's screens ready one, behind PC5's loading screen
 * once that takes half a second, and this process goes on as that game, started from a
 * tile: no restart, so one Lapy request, and closing the game closes the tile
 * (close_title_to_home). When the game can't start, PC5's screens say why, as they do for a
 * forwarder's game (launch.start), and closing that game closes the tile too. Called with
 * the library open, before the session is named. */
static void pc5_tile_mode(void)
{
    static Pc5TilePrep prep;
    static PwVideoOutPs5 video;
    static char profile_word[PW_WINE_LAUNCH_ID_MAX + 16], exit_word[] = "exit=1";
    char game[PC5_ID], error[PC5_ERROR];
    const char *app = pc5_app_root();
    Pc5Matrix *matrix = NULL;
    int found, status, video_status = PW_ERR_STATE, matrix_failed = 0;
    uint32_t copy_logged = 0;
    uint64_t begun = now_ns(), next_frame = 0;

    if (launch.mode == PW_WINE_LAUNCH_GAME || launch.cycle || launch.start[0] || !app) return;
    found = pc5_tile_read(sandbox_app0, game, error, sizeof(error));
    if (!found) return;
    if (found < 0) {
        PS5LOG_LOG("PC5 tile refused app=%s: %s", app, error);
        return;
    }
    PS5LOG_LOG("PC5 tile game=%s app=%s", game, app);
    pc5_tile_prepare_begin(&prep, library_root, app, game);
    while (!(status = pc5_tile_prepare_step(&prep, 30))) {
        uint64_t now = now_ns();
        const uint32_t *pixels;

        if (prep.copying && prep.runtime.done / 500u + 1u != copy_logged) {
            copy_logged = prep.runtime.done / 500u + 1u;
            PS5LOG_LOG("PC5 tile dotnet runtime %u of %u", (unsigned)prep.runtime.done, (unsigned)prep.runtime.total);
        }
        /* The loading screen once readying takes long: .NET's runtime copied the first time, or
         * a stopped uninstall finished (the game's id in it until its name is known). */
        if (matrix_failed || now - begun < PW_WINE64_SPINNER_DELAY_MS * 1000000ull || now < next_frame) continue;
        if (!matrix) {
            Pc5Fonts fonts;
            char path[PC5_PATH];
            memset(&fonts, 0, sizeof(fonts));
            snprintf(path, sizeof(path), "%s/pc5/fonts.bin", app);
            if (pc5_fonts_load(&fonts, path)) PS5LOG_LOG("PC5 tile loading screen without its fonts: %s", path);
            matrix = pc5_matrix_create(&fonts, prep.title, (uint32_t)(now / 1000000u) * 2654435761u);
            pc5_fonts_free(&fonts);
            video_status = matrix ? pw_videoout_ps5_open(&video) : PW_ERR_STATE;
            if (!matrix || video_status != PW_OK) {
                PS5LOG_LOG("PC5 tile loading screen unavailable matrix=%d video=%s", matrix != NULL,
                           pw_result_name(video_status));
                matrix_failed = 1;
                continue;
            }
        }
        next_frame = now + PC5_MATRIX_STEP_MS * 1000000ull;
        if ((pixels = pc5_matrix_step(matrix))) {
            const PwPresentFrame frame = { (const uint8_t *)pixels, PC5_MATRIX_WIDTH, PC5_MATRIX_HEIGHT,
                                           PC5_MATRIX_WIDTH * 4, PW_PRESENT_BGRX8 };
            (void)pw_videoout_ps5_present_scaled(&video, &frame, PW_PRESENT_SCALE_FIT, 0);
        }
    }
    pc5_matrix_destroy(matrix);
    if (video_status == PW_OK) pw_videoout_ps5_close(&video);   /* the game opens its own */
    pc5_tile_prepare_end(&prep);
    if (status > 0) {
        char *words[] = { profile_word, exit_word };
        load_catalog();   /* its profile, as just written */
        snprintf(profile_word, sizeof(profile_word), "profile=%s", game);
        (void)pw_wine_launch_parse(2, words, catalog, catalog_count, &launch);
        if (launch.mode == PW_WINE_LAUNCH_GAME && launch.app && launch.exit_after) {
            PS5LOG_LOG("PC5 tile game=%s ready ms=%llu", game, (unsigned long long)((now_ns() - begun) / 1000000u));
            return;
        }
        snprintf(error, sizeof(error), "its profile was refused");
    } else {
        snprintf(error, sizeof(error), "%s", prep.error);
    }
    PS5LOG_LOG("PC5 tile game=%s can't start: %s", game, error);
    memset(&launch, 0, sizeof(launch));
    launch.mode = PW_WINE_LAUNCH_LAUNCHER;
    snprintf(launch.start, sizeof(launch.start), "%s", game);
    launch.exit_after = 1;
}

/* A PC5 home screen tile that runs from PC5's folder: that folder becomes the last of the
 * runtime roots, where Wine, its modules and PC5's files are looked for. Called once
 * /data is granted and the tile's sandbox instance is known. */
static void pc5_tile_runtime(void)
{
    char game[PC5_ID], runtime[PC5_PATH], error[PC5_ERROR], ntdll[PC5_PATH + 64];
    struct stat st;

    if (pc5_tile_read_all(sandbox_app0, game, runtime, sizeof(runtime), error, sizeof(error)) != 1 || !runtime[0])
        return;
    if (strlen(runtime) >= sizeof(tile_runtime) - 1) {
        PS5LOG_LOG("PC5 tile runtime too long: %s", runtime);
        return;
    }
    snprintf(ntdll, sizeof(ntdll), "%s" PW_WINE64_RUNTIME "/ntdll.prx", runtime);
    if (stat(ntdll, &st)) {
        PS5LOG_LOG("PC5 tile runtime=%s has no Wine (%s): is PC5 still there?", runtime, ntdll);
        return;
    }
    memcpy(tile_runtime, runtime, strlen(runtime) + 1);
    PS5LOG_LOG("PC5 tile runtime=%s game=%s", tile_runtime, game);
}

/* Returns only when PC5 can't show its screens (its files missing, or no
 * screen): prospero-win's own launcher is shown then. */
static void pc5_launcher(void)
{
    const char *app = pc5_app_root();

    if (!app) {
        PS5LOG_LOG("PW_WINE64 pc5 files missing from the app");
        return;
    }
    const Pc5Console console = { library_root, app, launch.cycle, pc5_play, pc5_log,
                                 launch.start[0] ? launch.start : NULL };
    pc5_console_run(&console);
}

/* The language PC5 passed (lang=) with a game it started, for the game's loading screen: PC5
 * showed it in that language as it handed the game over. "" when not passed. */
static char pc5_language_arg[16];

/* The name of the game's folder, for its own loading picture: the part of its program's
 * Windows path after "\Games\" (C:\Games\Blur\Blur.exe: Blur), or "". */
static void pc5_game_folder_name(const char *executable, char *out, size_t size)
{
    const char *at = executable ? strstr(executable, "\\Games\\") : NULL, *end;
    size_t n;

    out[0] = 0;
    if (!at || !size) return;
    at += 7;
    end = strchr(at, '\\');
    n = end ? (size_t)(end - at) : strlen(at);
    if (end && n < size) {
        memcpy(out, at, n);
        out[n] = 0;
    }
}

/* The loading screen was shown as soon as the game's process could draw (pc5_early_loading). */
static int pc5_early_shown;

static void pc5_early_show(const uint32_t *pixels, void *context)
{
    const PwPresentFrame frame = { (const uint8_t *)pixels, PC5_MATRIX_WIDTH, PC5_MATRIX_HEIGHT,
                                   PC5_MATRIX_WIDTH * 4, PW_PRESENT_BGRX8 };
    (void)pw_videoout_ps5_present_scaled(context, &frame, PW_PRESENT_SCALE_FIT, 0);
}

static void pc5_early_wait(uint32_t ms)
{
    usleep(ms * 1000u);
}

/* A game PC5 started (its lang= word): its loading screen fades in from black as soon as the
 * game's process can draw, right after the /data grant, before Wine is loaded and the game made
 * ready (seconds at times). PC5 faded its own screen to black as it handed the game over, and
 * the screen stayed black until Wine ran. The display is opened only after the grant: opened
 * before it, it made the grant fail (2.2.2's first build). Only the display stays open, for the
 * game (video_status is PW_OK when it is), showing the last frame: the fonts and picture are
 * freed again before Wine is loaded, and the game's own loading screen carries on at once. */
static void pc5_early_loading(const PwGameProfile *game, const char *executable, PwVideoOutPs5 *video,
                              int *video_status)
{
    (void)game; (void)executable; (void)video; (void)video_status;
    (void)pc5_early_show; (void)pc5_early_wait; (void)pc5_game_folder_name;
    /* Standalone SPFL27: skip PC5's Matrix / "Launching game" loading screen. */
}

/* In a game: PC5's settings, the game's colour, the loading screen. */
static void pc5_game_start(const PwGameProfile *game, const char *executable)
{
    Pc5GameOps ops;
    const char *app = pc5_app_root();

    pc5_game_ps5_ops(&ops, pc5_log);
    pc5_game_begin(&pc5_game, &ops, library_root, app ? app : "", game ? game->app.prefix : "",
                   game && game->app.name[0] ? game->app.name : executable);
    /* Standalone SPFL27: disable PC5's telemetry/FPS overlay HUD completely. */
    pc5_game.settings.fps = 0;
    pc5_game.settings.frame_time = 0;
    pc5_game.settings.cpu_usage = 0;
    pc5_game.settings.gpu_usage = 0;
    pc5_game.settings.cpu_temperature = 0;
    pc5_game.settings.soc_temperature = 0;
    pc5_game.settings.memory = 0;
    {
        char folder[PC5_NAME];
        pc5_game_folder_name(executable, folder, sizeof(folder));
        pc5_game_loading_setup(&pc5_game, pc5_language_arg, folder);
    }
    if (pc5_early_shown) pc5_game_shown_before(&pc5_game);   /* the same screen carries on */
    pc5_game_on = 1;
}

/* libvulkan.prx's overlay and screen colour (wine/ps5/pw_vulkan_radv.c),
 * looked for once Vulkan has the display, every second until found. */
static struct {
    void (*hud)(int lines, int corner);
    void (*hud_stats)(const PwPc5HudStats *stats);
    void (*hud_tick)(void);
    uint32_t (*screen_color)(void);
    int hud_set;
    uint64_t looked_at;
} pc5_vulkan;
static uint32_t pc5_gdi_color;
static uint64_t pc5_light_at, pc5_gdi_at, pc5_pulse_until;

static void pc5_vulkan_find(const PwPrxDescriptor *ntdll, uint64_t ms)
{
    void *(*wine_dlsym)(void *, const char *);

    if (pc5_vulkan.hud || (pc5_vulkan.looked_at && ms - pc5_vulkan.looked_at < 1000)) return;
    pc5_vulkan.looked_at = ms;
    wine_dlsym = (void *(*)(void *, const char *))(uintptr_t)pw_prx_lookup(ntdll, "dlsym");
    if (!wine_dlsym) return;
    pc5_vulkan.hud = (void (*)(int, int))(uintptr_t)wine_dlsym(NULL, "pw_pc5_hud");
    pc5_vulkan.hud_stats = (void (*)(const PwPc5HudStats *))(uintptr_t)wine_dlsym(NULL, "pw_pc5_hud_stats");
    pc5_vulkan.hud_tick = (void (*)(void))(uintptr_t)wine_dlsym(NULL, "pw_pc5_hud_tick");
    pc5_vulkan.screen_color = (uint32_t (*)(void))(uintptr_t)wine_dlsym(NULL, "pw_pc5_screen_color");
    if (pc5_vulkan.hud)
        PS5LOG_LOG("PW_WINE64 pc5 vulkan hud=%d stats=%d tick=%d color=%d", pc5_vulkan.hud != NULL,
                   pc5_vulkan.hud_stats != NULL, pc5_vulkan.hud_tick != NULL, pc5_vulkan.screen_color != NULL);
}

/* Every tick of the game's loop: the controller, and the overlay once the
 * game shows something (over Vulkan's frames by libvulkan, with the numbers
 * PC5 measures, over the title's own by the title). */
static void pc5_game_tick(const PwPrxDescriptor *ntdll, PwPadPs5 *pad, int pad_ok, PwVideoOutPs5 *video,
                          int video_ok, uint64_t shown, int content, uint64_t now)
{
    uint64_t ms = now / 1000000u;
    int vulkan = __atomic_load_n(&display_closed, __ATOMIC_ACQUIRE);

    if (!pc5_game_on) return;
    if (vulkan) pc5_vulkan_find(ntdll, ms);
    if (pad_ok) {
        uint32_t screen = 0;
        if (pc5_game.settings.light_bar == PC5_LIGHT_SCREEN && ms - pc5_light_at >= 100) {
            pc5_light_at = ms;
            screen = vulkan ? (pc5_vulkan.screen_color ? pc5_vulkan.screen_color() : 0) : pc5_gdi_color;
        }
        pc5_game_pad(&pc5_game, pad->pad_handle, ms, screen);
        if (pc5_pulse_until && ms >= pc5_pulse_until) {
            pc5_pulse_until = 0;
            (void)pw_pad_ps5_vibrate(pad, 0, 0);
        }
    }
    if (!content) return;
    if (vulkan) {
        unsigned lines = pc5_game_overlay_lines(&pc5_game.settings);
        PwPc5HudStats stats;
        if (pc5_vulkan.hud && !pc5_vulkan.hud_set) {
            pc5_vulkan.hud((int)lines, (int)pc5_game.settings.fps_corner);
            pc5_vulkan.hud_set = 1;
        }
        if (lines && pc5_vulkan.hud_stats && pc5_game_overlay_sample(&pc5_game, ms, &stats))
            pc5_vulkan.hud_stats(&stats);
        if (pc5_vulkan.hud_tick && lines) pc5_vulkan.hud_tick();
    } else if (video_ok) {
        pc5_game_hud(&pc5_game, video->handle, shown, ms);
    }
}

/* A frame the title shows itself: its colour, for the light bar, ten times a second. */
static void pc5_game_frame(const PwPresentView *view, uint64_t now)
{
    uint64_t ms = now / 1000000u;
    uint32_t samples[32 * 32];

    if (!pc5_game_on || pc5_game.settings.light_bar != PC5_LIGHT_SCREEN || ms - pc5_gdi_at < 100 || !view->width ||
        !view->height)
        return;
    pc5_gdi_at = ms;
    for (uint32_t y = 0; y < 32; y++)
        for (uint32_t x = 0; x < 32; x++)
            memcpy(&samples[y * 32 + x], view->pixels + (size_t)(view->height * (2 * y + 1) / 64) * view->stride +
                                             (size_t)(view->width * (2 * x + 1) / 64) * 4, 4);
    pc5_gdi_color = pw_pc5_screen_tint(samples, 32 * 32, 1);
}
#endif

/* ---- early fault report ------------------------------------------------ */

/* Until Wine installs its own handlers, a fault inside ntdll would end the
 * process silently; report where it happened relative to ntdll's segments.
 * RIP is read at the measured ucontext offset (224). */
static PwWineStart *fault_start;

static void early_fault(int sig, siginfo_t *info, void *opaque)
{
    uint64_t rip = 0, offset = 0;
    int segment = -1;

    memcpy(&rip, (const uint8_t *)opaque + 224, sizeof(rip));
    for (uint32_t i = 0; fault_start && i < fault_start->segment_count; i++) {
        uint64_t base = (uint64_t)(uintptr_t)fault_start->segments[i].address;
        if (rip >= base && rip < base + fault_start->segments[i].size) {
            segment = (int)i;
            offset = rip - base;
            break;
        }
    }
    pw_diagnostics_emergency(sig, (uintptr_t)(info ? info->si_addr : NULL), rip, segment, offset);
    _exit(3);
}

static void install_early_fault_report(PwWineStart *start)
{
    struct sigaction action;

    fault_start = start;
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = early_fault;
    action.sa_flags = SA_SIGINFO;
    sigemptyset(&action.sa_mask);
    sigaction(SIGSEGV, &action, NULL);
    sigaction(SIGBUS, &action, NULL);
    sigaction(SIGILL, &action, NULL);
    sigaction(SIGABRT, &action, NULL);
}

/* ---- PS5 bindings for the start sequence ------------------------------ */

static int set_env(const char *name, const char *value)
{
    return setenv(name, value, 1);
}

struct thread_start { void (*entry)(void *); void *arg; };

static void *thread_trampoline(void *opaque)
{
    struct thread_start start = *(struct thread_start *)opaque;

    free(opaque);
    PS5LOG_LOG("PW_WINE64 thread entered, calling __wine_main");
    start.entry(start.arg);
    PS5LOG_LOG("PW_WINE64 __wine_main returned");
    return NULL;
}

static int start_thread(void (*entry)(void *), void *arg, size_t stack_bytes)
{
    pthread_attr_t attr;
    pthread_t thread;
    struct thread_start *start = malloc(sizeof(*start));
    int status;

    if (!start) return -1;
    start->entry = entry;
    start->arg = arg;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, stack_bytes);
    status = pthread_create(&thread, &attr, thread_trampoline, start);
    pthread_attr_destroy(&attr);
    if (status) free(start);
    return status;
}

/* xinput_dualsense mode: the motors are asked for twice, by the game's XInput rumble and by
 * the output reports a mod sends the DualSense. Each keeps its last levels and the controller
 * plays the stronger of the two on each motor, so neither stops the other's. */
static int motors_mixed;
static uint8_t xinput_motors[2], hid_motors[2];

static int mixed_vibrate(PwPadPs5 *pad, uint8_t large, uint8_t small, int from_hid)
{
    if (!motors_mixed) return pw_pad_ps5_vibrate(pad, large, small);
    uint8_t *mine = from_hid ? hid_motors : xinput_motors, *other = from_hid ? xinput_motors : hid_motors;
    mine[0] = large;
    mine[1] = small;
    return pw_pad_ps5_vibrate(pad, mine[0] > other[0] ? mine[0] : other[0], mine[1] > other[1] ? mine[1] : other[1]);
}

/* dualsense mode: what the game asked of its DualSense (patch 0475). The
 * motors always; with PC5, at its Vibration strength, and the light bar and
 * the triggers' effects, which once the game sets them replace PC5's own. */
static void dualsense_effects(PwPadPs5 *pad, const PwDualSenseOutput *out, uint64_t *count)
{
    uint8_t large = out->motor_large, small = out->motor_small;
#ifdef PW_PC5
    if (pc5_game_on) {
        Pc5PadOutput pc5;
        memset(&pc5, 0, sizeof(pc5));
        pc5.set = (out->set & PW_DUALSENSE_MOTORS ? PC5_OUTPUT_MOTORS : 0u) |
                  (out->set & PW_DUALSENSE_LIGHT ? PC5_OUTPUT_LIGHT : 0u) |
                  (out->set & (PW_DUALSENSE_LEFT_TRIGGER | PW_DUALSENSE_RIGHT_TRIGGER) ? PC5_OUTPUT_TRIGGERS : 0u);
        pc5.large = large;
        pc5.small = small;
        pc5.light = (uint32_t)out->light[0] << 16 | (uint32_t)out->light[1] << 8 | out->light[2];
        for (int i = 0; i < 2; i++) {
            PwDualSenseTrigger trigger;
            pw_dualsense_trigger(out->trigger[i], &trigger);
            pc5.trigger[i].mode = trigger.mode != PW_DS_TRIGGER_OFF ? PC5_TRIGGER_GAME : PC5_TRIGGER_OFF;
            pc5.trigger[i].effect = (uint8_t)trigger.mode;
            memcpy(pc5.trigger[i].data, trigger.data, sizeof(pc5.trigger[i].data));
        }
        pc5_game_output(&pc5_game, pad->pad_handle, &pc5, &large, &small);
    }
#endif
    /* A report that leaves the motors alone keeps the mod's last levels beside the game's rumble. */
    if (motors_mixed && !(out->set & PW_DUALSENSE_MOTORS)) {
        large = hid_motors[0];
        small = hid_motors[1];
    }
    int vibrate = mixed_vibrate(pad, large, small, 1);
    if (!(*count)++ || vibrate != PW_OK)
        PS5LOG_LOG("PW_WINE64 dualsense output set=%#x motors=%u/%u light=%02x%02x%02x triggers=%#x/%#x "
                   "status=%s rc=%d", (unsigned)out->set, large, small, out->light[0], out->light[1], out->light[2],
                   out->trigger[0][0], out->trigger[1][0], pw_result_name(vibrate), pad->vibration_rc);
}

#ifdef PW_PC5
static void children_log(const char *line) { PS5LOG_LOG("%s", line); }

/* Programs a game starts, each a process of its own (title/pc5_children.h): its installers,
 * hidden. With Settings › In games › Programs a game starts on (PW_PC5_CHILDREN=1, which a
 * game's env.txt can set too), or in a test version of PC5; PW_PC5_CHILDREN=0 turns it off. The loader and Wine's files are given as other processes see them: the
 * sandbox's app0, not /app0. */
static void pc5_children_start(const PwWineStart *start, const char *root)
{
    static char loader[sizeof(sandbox_app0) + 32], app0[sizeof(sandbox_app0) + 128], ntdll[sizeof(app0) + 64],
        run_dir[160];
    const char *wanted = getenv("PW_PC5_CHILDREN");
    int on = wanted ? !strcmp(wanted, "1") : strchr(PC5_VERSION, '-') != NULL;
    void (*set_spawn)(int (*)(const char *const *, const char *const *, int)) =
        (void (*)(int (*)(const char *const *, const char *const *, int)))(uintptr_t)pw_prx_lookup(start->descriptor,
                                                                                                   "__wine_ps5_set_spawn");
    void (*set_remote)(int (*)(pid_t, long, int)) =
        (void (*)(int (*)(pid_t, long, int)))(uintptr_t)pw_prx_lookup(start->descriptor, "__wine_ps5_set_remote_kill");
    Pc5ChildrenConfig config;

    if (!on || !root) {
        PS5LOG_LOG("PC5 programs: off%s", on ? " (no runtime)" : "");
        return;
    }
    if (!set_spawn || !set_remote) {
        PS5LOG_LOG("PC5 programs: off (this ntdll can't start programs)");
        return;
    }
    snprintf(app0, sizeof(app0), "%s", strcmp(root, "/app0") ? root : sandbox_app0);
    snprintf(loader, sizeof(loader), "%s/pc5child.elf", root);
    snprintf(ntdll, sizeof(ntdll), "%s" PW_WINE64_RUNTIME "/ntdll.prx", app0);
    snprintf(run_dir, sizeof(run_dir), "%s/run", library_root);
    memset(&config, 0, sizeof(config));
    config.loader = loader;
    config.app0 = app0;
    config.ntdll = ntdll;
    config.run_dir = run_dir;
    config.log = children_log;
    if (pc5_children_init(&config)) return;
    set_remote(pc5_children_signal);
    set_spawn(pc5_children_spawn);
}
#endif

#ifndef PW_PC5
static void spfl27_play(const char *id)
{
    load_catalog();
    for (size_t i = 0; i < catalog_count; i++) {
        if (!strcmp(catalog[i].id, id)) {
            restart_title_exit(&catalog[i], launch.cycle, "spfl27", 0);
            break;
        }
    }
    PS5LOG_LOG("PW_WINE64 spfl27 play failed id=%s", id);
}
#endif

int main(int argc, char **argv)
{
    static char prefix[PW_WINE_LIBRARY_PATH + PW_APP_ID_CAPACITY], desktop[24], view[8] = "window";
#ifdef PW_PC5
    /* The game's Windows language is the PS5's: Wine takes it from LC_ALL. */
    static char pc5_locale[32] = "en_US.UTF-8";
    static char radv_cache[PW_WINE_LIBRARY_PATH + PW_APP_ID_CAPACITY + 32];
    enum { PC5_FIXED_ENV = 2 };
#else
    static char radv_cache[PW_WINE_LIBRARY_PATH + 16];
    enum { PC5_FIXED_ENV = 0 };
#endif
    enum { WINE64_FIXED_ENV_COUNT = 7 + PC5_FIXED_ENV,
           WINE64_PROFILE_ENV_CAPACITY = 5 + PW_GAME_GRAPHICS_ENV_MAX + PW_GAME_RUNTIME_ENV_MAX + PW_GAME_CPU_ENV_MAX +
                                         PW_GAME_CLOCK_ENV_MAX + PW_GAME_DEBUG_ENV_MAX };
    static PwWineStartEnv extra[WINE64_FIXED_ENV_COUNT + WINE64_PROFILE_ENV_CAPACITY] = {
        { "WINEDEBUG", PW_WINE64_DEBUG },
        /* the i386 exe runs in this process through WoW64; otherwise Wine
         * starts it from start.exe in a new process, which a title cannot */
        { "WINEARCH", "wow64" },
        { "HOME", prefix },
        { "USER", "prospero" },
        { "WINE_PS5_TRACE_STARTUP", "1" },  /* patch 0560: name startup steps */
        { "WINE_PS5_VIEW", view },          /* patch 0430: the game's windows, or the desktop */
        /* RADV's shader cache. The driver's PS5 layer would put it under
         * /app0, which this title cannot write, and then run without one:
         * every launch compiled every pipeline again (2 s of compiles in
         * the first 100 s of GTA San Andreas, in 25-50 ms frames). The
         * driver keeps the first value, so this must be set before it
         * starts; a profile's [debug] env line still overrides it. */
        { "MESA_SHADER_CACHE_DIR", radv_cache },
#ifdef PW_PC5
        { "LC_ALL", pc5_locale },
        /* OpenSSL 1.0.2 up to 1.0.2k, which games bundle (Unreal Engine 4.13
         * to 4.21 among them), crashes on a CPU with the SHA instructions,
         * as the console's has: its SHA code is left out, as Proton does for
         * every game (Intel's article on the OpenSSL SHA crash). */
        { "OPENSSL_ia32cap", ":~0x20000000" },
#endif
        { NULL, NULL }, { NULL, NULL }, { NULL, NULL }, { NULL, NULL }, /* profile-specific environment */
    };
    _Static_assert(sizeof(extra) / sizeof(extra[0]) ==
                   WINE64_FIXED_ENV_COUNT + WINE64_PROFILE_ENV_CAPACITY,
                   "profile environment capacity changed");
    _Static_assert(WINE64_FIXED_ENV_COUNT + WINE64_PROFILE_ENV_CAPACITY <= PW_WINE_START_MAX_ENV,
                   "more environment than pw_wine_start sets");
    /* wine, the executable, the profile's argument words, NULL */
    static const char *wine_argv[2 + PW_WINE_LAUNCH_WORDS + 1] = { "wine" };
    static char argument_words[PW_APP_ARGUMENTS_CAPACITY];
    static char effective_dll_overrides[PW_APP_DLL_OVERRIDES_CAPACITY + sizeof(";opengl32=n")];
    static char ntdll_dir[256], ntdll_path[288];
    const char *runtime_root = NULL;
    (void)runtime_root;
    static const PwWineStartOps ops = {
        sceKernelLoadStartModule, sceKernelGetModuleInfo, set_env, start_thread };
    static PwWineStartConfig config = {
        .ntdll_path = ntdll_path,
        .ntdll_dir = ntdll_dir,
        .prefix = prefix,
        .extra_env = extra, .extra_env_count = WINE64_FIXED_ENV_COUNT,
        .argc = 2, .argv = wine_argv, .stack_bytes = 16u << 20,
    };
    static PwWineStart start;
    static PwVideoOutPs5 video;
    static PwPadPs5 pad;
    static PwPlayersPs5 players;
    static PwHidPs5 hid;
    static PwGameInput game_input;
    const PwGameProfile *game = NULL;
    int scaling = PW_PRESENT_SCALE_FIT;
    PwWinePointer pointer = { 0, 0 };
    uint32_t stick_buttons = 0;     /* the sticks' directions held, for keyboard bindings */
    PwWineTouch touch = { 0 };       /* the touchpad's own buttons and pointer (touchpad_mode) */
    uint32_t touch_held = 0;
    int (*post_input)(const PwWineInput *) = NULL;
    void (*set_pad)(const PwWinePad *) = NULL;
    int (*rumble)(uint32_t *, uint32_t *) = NULL;
    uint64_t vibrations = 0;
    void (*set_dualsense)(const PwDualSenseState *) = NULL;
    int (*dualsense_output)(PwDualSenseOutput *) = NULL;
    uint64_t dualsense_outputs = 0;
    void (*set_pad_at)(uint32_t, const PwWinePad *) = NULL;
    int (*rumble_at)(uint32_t, uint32_t *, uint32_t *) = NULL;
    uint64_t player_vibrations[PW_PLAYERS_PS5_MAX] = { 0 };
    int players_on = 0;
    uint64_t shown_sequence = 0, shown = 0, posted = 0, refused = 0;
    VulkanFrames vulkan_frames = { 0 };
    Loading loading = { 0 };
    ps5log_config log_config;
    PwPadPs5Ops pad_ops;
    int status, video_status = PW_ERR_STATE, pad_status = PW_ERR_STATE, hid_status = PW_ERR_STATE;
    uint64_t close_requested = 0, combo_ticks = 0, started = now_ns();

    find_title_id();   /* while /app0 is still visible */
    ps5log_config_defaults(&log_config);
    if (ps5log_load_config(ps5log_default_conf_paths, ps5log_default_conf_path_count,
                           &log_config, NULL) == 0)
        ps5log_init(&log_config, title_id, PW_APP_NAME, now_ns());
    PS5LOG_LOG("PW_WINE64 title id=%s from=%s built=%s", title_id, title_id_from, PW_TITLE_ID);
    pw_hid_ps5_preload(hid_log);   /* before the /data grant changes the title's credentials */
    if (open_library() != 0) {
        PS5LOG_LOG("PW_WINE64 startup blocked reason=data-helper-incomplete");
        ps5log_close("data-helper-incomplete");
        return 1;
    }
#ifdef PW_PC5
    for (int i = 1; i < argc; i++)
        if (argv[i] && !strncmp(argv[i], "lang=", 5))
            snprintf(pc5_language_arg, sizeof(pc5_language_arg), "%s", argv[i] + 5);
#endif
    (void)pw_wine_launch_parse(argc, argv, catalog, catalog_count, &launch);
#ifdef PW_PC5
    pc5_tile_runtime();   /* a tile's Wine and PC5's files: PC5's folder */
    pc5_tile_mode();   /* a tile that is an app of its own: its game, without PC5's screens */
#endif
    (void)pw_diagnostics_open(library_root, PW_BUILD_ID,
                              launch.app ? launch.app->id : "launcher", launch.cycle);
    PS5LOG_LOG("PW_WINE64 args argc=%d mode=%s profile=%s cycle=%u refused=%u tile=%s exit_after=%u", argc,
               launch.mode == PW_WINE_LAUNCH_GAME ? "game" : "launcher",
               launch.app ? launch.app->id : "-", (unsigned)launch.cycle, launch.refused,
               launch.start[0] ? launch.start : "-", launch.exit_after);
    if (launch.mode != PW_WINE_LAUNCH_GAME) {
#ifdef PW_PC5
        pc5_launcher();
#else
        spfl27_console_run(library_root, spfl27_app_root(), spfl27_play);
#endif
        run_launcher();
    }
    wine_argv[1] = launch.executable;
    /* The game's profile: its prefix, desktop, scaling and input. A bare
     * path= runs in the default prefix with nothing bound. */
    pw_game_input_init(&game_input);
    game = launch.app ? pw_wine_library_find(&library, launch.app->id) : NULL;
    if (game && strcmp(game->app.prefix, "default"))
        snprintf(prefix, sizeof(prefix), "%s/prefixes/%s", library_root, game->app.prefix);
    else
        snprintf(prefix, sizeof(prefix), "%s/prefix", library_root);
#ifdef PW_PC5
    pc5_early_loading(game, launch.executable, &video, &video_status);
#endif
#ifdef PW_PC5
    /* Each game keeps its shaders in its own folder: they last between
     * launches and go when the game is uninstalled. */
    snprintf(radv_cache, sizeof(radv_cache), "%s/pc5-cache/radv", prefix);
    {
        /* The console's language, until PC5's Language setting is in the environment
         * (pc5_game_start, below, which logs the language the game gets). */
        const char *locale = pc5_console_locale();
        if (locale) snprintf(pc5_locale, sizeof(pc5_locale), "%s", locale);
        PS5LOG_LOG("PW_WINE64 shader_cache=%s", radv_cache);
    }
#else
    snprintf(radv_cache, sizeof(radv_cache), "%s/cache/radv", library_root);
    spfl27_apply_game_env(library_root);
#endif
    if (game) {
        int input_status = pw_wine_library_input(game, library_root, &game_input);
        scaling = (int)game->display.scaling;
        if (game->display.view == PW_GAME_VIEW_DESKTOP) snprintf(view, sizeof(view), "desktop");
        if (game->display.width) {
            snprintf(desktop, sizeof(desktop), "%ux%u", (unsigned)game->display.width,
                     (unsigned)game->display.height);
            extra[config.extra_env_count++] = (PwWineStartEnv){ "WINE_PS5_DESKTOP", desktop };
        }
        /* OpenGL selects the native Zink provider; preserve other per-game
         * overrides such as DXVK when composing it. */
        int overrides_status = pw_app_profile_effective_dll_overrides(
            &game->app, effective_dll_overrides, sizeof(effective_dll_overrides));
        if (overrides_status == PW_OK && effective_dll_overrides[0])
            extra[config.extra_env_count++] = (PwWineStartEnv){ "WINEDLLOVERRIDES", effective_dll_overrides };
        else if (overrides_status != PW_OK) {
            PS5LOG_LOG("PW_WINE64 DLL overrides refused: %s", game->app.id);
            return 1;
        }
        {
            PwGameEnv graphics_env[PW_GAME_GRAPHICS_ENV_MAX];
            size_t graphics_count = pw_game_graphics_env(game, graphics_env);
            for (size_t i = 0; i < graphics_count; i++)
                extra[config.extra_env_count++] = (PwWineStartEnv){ graphics_env[i].name, graphics_env[i].value };
        }
        if (game->app.graphics == PW_APP_GRAPHICS_ZINK) {
            int provider_status = PW_ERR_NOT_FOUND;
            unsigned copied = 0;
            for (size_t i = 0; i < sizeof(runtime_roots) / sizeof(runtime_roots[0]); i++) {
                char provider[512];
                if (!runtime_roots[i][0]) continue;
                int length = snprintf(provider, sizeof(provider), "%s/win/mesa-zink/%s", runtime_roots[i],
                    game->app.architecture == PW_APP_ARCH_PE32 ? "i386-windows" : "x86_64-windows");
                if (length < 0 || (size_t)length >= sizeof(provider)) { provider_status = PW_ERR_LIMIT; break; }
                provider_status = pw_wine_prefix_zink_install(prefix, provider, game->app.architecture, &copied);
                if (provider_status != PW_ERR_NOT_FOUND) break;
            }
            PS5LOG_LOG("PW_WINE64 zink provider=%s copied=%u architecture=%s", pw_result_name(provider_status),
                       copied, game->app.architecture == PW_APP_ARCH_PE32 ? "pe32" : "pe64");
            if (provider_status != PW_OK) return 1;
        }
        /* xinput mode: SDL2 games (Half-Life) look for controllers through
         * raw input first, which Wine on the PS5 has none of, and then skip
         * XInput; this hint makes them read controller 0 through XInput. */
        if (game_input.mode == PW_GAME_INPUT_XINPUT_DUALSENSE) {
            /* xinput_dualsense mode: the game's Xbox controller through XInput, and the DualSense
             * beside it for a mod's HID (Wine patch 1048: no raw input, not in DirectInput). SDL
             * would find the DualSense through its own HID driver too: XInput only, one controller. */
            extra[config.extra_env_count++] = (PwWineStartEnv){ "PW_DUALSENSE", "2" };
            extra[config.extra_env_count++] = (PwWineStartEnv){ "SDL_JOYSTICK_RAWINPUT", "0" };
            extra[config.extra_env_count++] = (PwWineStartEnv){ "SDL_JOYSTICK_HIDAPI", "0" };
        }
        else if (game_input.mode == PW_GAME_INPUT_XINPUT) {
            extra[config.extra_env_count++] = (PwWineStartEnv){ "SDL_JOYSTICK_RAWINPUT", "0" };
            /* Unity's own input finds controllers in raw input's list and reads
             * an XInput one through XInput: win32u lists the controller there
             * for a Unity game (patch 1033); other games see no change. */
            if (unity_game(prefix, game->app.executable)) {
                /* 2: a whole HID device (xinput1_3's dualsense.c as an Xbox 360 controller's
                 * collection), which Unity's raw input opens before it reads XInput (#684). */
                extra[config.extra_env_count++] = (PwWineStartEnv){ "PW_RAWINPUT_PAD", "2" };
                PS5LOG_LOG("PW_WINE64 raw input controller for a Unity game: a HID device");
            } else if (java_game(prefix, game->app.executable)) {
                /* so GLFW sees the XInput controller once (java_game) */
                extra[config.extra_env_count++] = (PwWineStartEnv){ "PW_RAWINPUT_PAD", "1" };
                PS5LOG_LOG("PW_WINE64 raw input controller for a Java game");
            }
        }
        /* dualsense mode: Wine's xinput makes the DualSense a game finds
         * (patch 0475), which ntdll loads it for at the start (0476). */
        else if (game_input.mode == PW_GAME_INPUT_DUALSENSE)
            extra[config.extra_env_count++] = (PwWineStartEnv){ "PW_DUALSENSE", "1" };
        /* [runtime]: opt-in runtime settings for this game. */
        {
            PwGameEnv runtime_env[PW_GAME_RUNTIME_ENV_MAX];
            size_t runtime_count = pw_game_runtime_env(&game->runtime, runtime_env);

            for (size_t i = 0; i < runtime_count; i++)
                extra[config.extra_env_count++] = (PwWineStartEnv){ runtime_env[i].name, runtime_env[i].value };
            PS5LOG_LOG("PW_WINE64 runtime thread_scheduling=%d shared_input=%d", game->runtime.thread_scheduling,
                       game->runtime.shared_input);
        }
        /* [runtime] fast_clock: patch 0900 answers QueryPerformanceCounter
         * from the TSC only when told its frequency; measure it now, and
         * leave the game on Wine's normal counter if the two measurements
         * disagree or look wrong (src/pw_tsc_calibrate.h). */
        if (game->runtime.fast_clock) {
            static char tsc_hz_text[24];
            uint64_t hz = 0;
            PwTscStatus clock_status = pw_tsc_measure(calibration_clock, calibration_tsc, NULL, &hz);

            if (clock_status == PW_TSC_OK) {
                snprintf(tsc_hz_text, sizeof(tsc_hz_text), "%llu", (unsigned long long)hz);
                extra[config.extra_env_count++] = (PwWineStartEnv){ "PW_QPC_TSC_VALIDATED", "1" };
                extra[config.extra_env_count++] = (PwWineStartEnv){ "PW_QPC_TSC_HZ", tsc_hz_text };
            }
            PS5LOG_LOG("PW_WINE64 fast_clock=%s tsc_hz=%llu calibration=%s",
                       clock_status == PW_TSC_OK ? "on" : "off", (unsigned long long)hz,
                       pw_tsc_status_name(clock_status));
        }
        /* [runtime] cpu: a 32-bit game runs on the native WoW64 CPU unless it
         * asks for the translator. The native CPU always brings the Vulkan
         * batching (src/pw_game_profile.h). */
        {
            PwGameEnv cpu_env[PW_GAME_CPU_ENV_MAX];
            size_t cpu_count = pw_game_cpu_env(game, cpu_env);
            int installed = -2;

            for (size_t i = 0; i < cpu_count; i++)
                extra[config.extra_env_count++] = (PwWineStartEnv){ cpu_env[i].name, cpu_env[i].value };
            /* WoW64 loads its CPU from the prefix's system32; when this copy
             * fails, patch 0611 falls back to the prefix's own CPU. */
            for (size_t i = 0; cpu_count && installed < 0 &&
                               i < sizeof(runtime_roots) / sizeof(runtime_roots[0]); i++) {
                char source[256];
                if (!runtime_roots[i][0]) continue;
                snprintf(source, sizeof(source), "%s" PW_WINE64_PE_RUNTIME "/wow64native.dll",
                         runtime_roots[i]);
                installed = pw_wine_prefix_cpu_install(prefix, source, "wow64native.dll");
            }
            PS5LOG_LOG("PW_WINE64 cpu=%s prefix_cpu=%d", cpu_count ? "native" : "translator", installed);
        }
        /* [debug] winedebug: this game's channels in place of the title's. */
        if (game->winedebug[0]) {
            extra[0].value = game->winedebug;
            PS5LOG_LOG("PW_WINE64 winedebug=%s", game->winedebug);
        }
        /* [debug] env: diagnostics variables; the parser refuses any the
         * title sets itself, so these only add (src/pw_game_profile.h). */
        {
            PwGameEnv debug_env[PW_GAME_DEBUG_ENV_MAX];
            size_t debug_count = pw_game_debug_env(game, debug_env);
            char names[PW_GAME_DEBUG_ENV_MAX * PW_GAME_DEBUG_ENV_NAME] = "";

            for (size_t i = 0; i < debug_count; i++) {
                extra[config.extra_env_count++] = (PwWineStartEnv){ debug_env[i].name, debug_env[i].value };
                if (i) strcat(names, ",");
                strcat(names, debug_env[i].name);
            }
            if (debug_count) PS5LOG_LOG("PW_WINE64 debug_env=%s", names);
        }
        /* refresh and opengl_thread set the PS5 OpenGL SDK's output rate and
         * glthread; Zink, which replaced it, has neither, so they are ignored. */
        if (game->display.refresh != 60 || game->display.opengl_thread)
            PS5LOG_LOG("PW_WINE64 ignored display refresh=%u opengl_thread=%d (no longer supported)",
                       (unsigned)game->display.refresh, game->display.opengl_thread);
        PS5LOG_LOG("PW_WINE64 profile id=%s prefix=%s desktop=%s scaling=%d view=%s show_fps=%d input=%s "
                   "preset=%s mode=%s mouse=%d dll_overrides=%s", game->app.id, prefix,
                   desktop[0] ? desktop : "default",
                   scaling, view, game->display.show_fps, pw_result_name(input_status),
                   game->input.preset[0] ? game->input.preset : "-",
                   game_input.mode == PW_GAME_INPUT_XINPUT ? "xinput" : game_input.mode == PW_GAME_INPUT_DUALSENSE ? "dualsense" :
                   game_input.mode == PW_GAME_INPUT_XINPUT_DUALSENSE ? "xinput_dualsense" : "keyboard", (int)game_input.mouse,
                   effective_dll_overrides[0] ? effective_dll_overrides : "-");
        /* What Wine gives the game as NumberOfProcessors. */
        PS5LOG_LOG("PW_WINE64 cpus online=%ld", sysconf(_SC_NPROCESSORS_ONLN));
        {
            /* The temp folders the prefix names, which a prefix made on the
             * PC may lack on the console (src/pw_prefix_temp.h). */
            static PwPrefixTemp temp;
            int folders = pw_wine_prefix_temp_create(prefix, &temp);
            PS5LOG_LOG("PW_WINE64 prefix temp folders=%d last=%s", folders,
                       temp.count ? temp.folders[temp.count - 1] : "-");
        }
        if (PW_WINE64_WAIT_WATCHDOG) setenv("WINE_PS5_WAIT_WATCHDOG", "1", 1);
        /* [application] arguments follow the executable in Wine's argv. */
        int words = pw_wine_launch_split(game->app.arguments, argument_words,
                                         sizeof(argument_words), wine_argv + 2,
                                         PW_WINE_LAUNCH_WORDS);
        if (words > 0) config.argc = 2 + words;
        if (words < 0) PS5LOG_LOG("PW_WINE64 arguments refused: %s", game->app.arguments);
        else if (words) PS5LOG_LOG("PW_WINE64 arguments words=%d line=%s", words, game->app.arguments);
    }

    for (size_t i = 0; i < sizeof(runtime_roots) / sizeof(runtime_roots[0]); i++) {
        struct stat st;
        if (!runtime_roots[i][0]) continue;
        snprintf(ntdll_dir, sizeof(ntdll_dir), "%s" PW_WINE64_RUNTIME, runtime_roots[i]);
        snprintf(ntdll_path, sizeof(ntdll_path), "%s/ntdll.prx", ntdll_dir);
        if (stat(ntdll_path, &st) == 0) { runtime_root = runtime_roots[i]; break; }
        PS5LOG_LOG("PW_WINE64 runtime not at %s", ntdll_dir);
    }
    PS5LOG_LOG("PW_WINE64 ntdll=%s prefix=%s exe=%s", config.ntdll_path, config.prefix,
               launch.executable);
    {
        static PwFdForward forward_stderr = { -1, "WINESERVER" }, forward_stdout = { -1, "STDOUT" };
        status = capture_fd(2, &forward_stderr);
        if (status != 0) PS5LOG_LOG("PW_WINE64 fd2_capture=failed status=%d", status);
        status = capture_fd(1, &forward_stdout);
        if (status != 0) PS5LOG_LOG("PW_WINE64 fd1_capture=failed status=%d", status);
    }

    status = pw_wine_start_load(&start, &config, &ops);
    PS5LOG_LOG("PW_WINE64 load status=%d stage=%d module=0x%x segments=%u module_start=%d "
               "adopted=%d stats=%d", status, start.stage, (unsigned)start.module,
               start.segment_count, start.module_start_result, start.adopted != NULL,
               start.virtual_stats != NULL);
    install_early_fault_report(&start);
    if (status == PW_OK)
        wine_dlsym_fn = (void *(*)(void *, const char *))(uintptr_t)pw_prx_lookup(start.descriptor, "dlsym");
    atexit(on_exit_report);
    if (status == PW_OK) {
        void (*set_sink)(void (*)(const char *, size_t)) = (void (*)(void (*)(const char *, size_t)))
            (uintptr_t)pw_prx_lookup(start.descriptor, "__wine_ps5_set_output_sink");
        PS5LOG_LOG("PW_WINE64 output_sink=%d", set_sink != NULL);
        if (set_sink) set_sink(wine_output_sink);
        void (*set_present)(PwWinePresentSink, void *) = (void (*)(PwWinePresentSink, void *))
            (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_set_present_sink");
        post_input = (int (*)(const PwWineInput *))
            (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_post_input");
        /* xinput mode: the DualSense is also the game's XInput controller
         * 0, read by Wine's xinput (patch 0470); bindings still apply. */
        if (game_input.mode == PW_GAME_INPUT_XINPUT || game_input.mode == PW_GAME_INPUT_XINPUT_DUALSENSE) {
            set_pad = (void (*)(const PwWinePad *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_set_pad");
            rumble = (int (*)(uint32_t *, uint32_t *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_rumble");
        }
        /* dualsense mode: the whole controller, touchpad and motion too,
         * for the DualSense Wine's xinput makes (patch 0475), and what the
         * game sends it: rumble, the light bar, the triggers' effects. */
        if (game_input.mode == PW_GAME_INPUT_DUALSENSE || game_input.mode == PW_GAME_INPUT_XINPUT_DUALSENSE) {
            motors_mixed = game_input.mode == PW_GAME_INPUT_XINPUT_DUALSENSE;
            set_dualsense = (void (*)(const PwDualSenseState *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_set_dualsense");
            dualsense_output = (int (*)(PwDualSenseOutput *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_dualsense_output");
        }
        /* Players 2 to 4, in xinput and dualsense modes: other signed-in
         * users' controllers, as XInput controllers 1 to 3 (patch 0926). A
         * keyboard game stays one player, so it doesn't take player 2's
         * controller for its own. */
        if (game_input.mode != PW_GAME_INPUT_KEYBOARD) {
            set_pad_at = (void (*)(uint32_t, const PwWinePad *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_set_pad_at");
            rumble_at = (int (*)(uint32_t, uint32_t *, uint32_t *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_rumble_at");
        }
        if (video_status != PW_OK) video_status = pw_videoout_ps5_open(&video);   /* open with the loading screen */
        pad_status = pw_pad_ps5_platform_ops(&pad_ops);
        if (pad_status == PW_OK)
            pad_status = pw_pad_ps5_open(&pad, &pad_ops, pad_open_map,
                                         sizeof(pad_open_map) / sizeof(pad_open_map[0]));
        if (set_dualsense && pad_status == PW_OK) {
            int motion = pw_pad_ps5_motion(&pad, 1);   /* for games that read the motion sensors */
            PS5LOG_LOG("PW_WINE64 dualsense output=%d motion=%s rc=%d", dualsense_output != NULL,
                       pw_result_name(motion), pad.motion_rc);
        }
        if (set_pad_at && rumble_at && pad_status == PW_OK)
            players_on = pw_players_ps5_start(&players, &pad_ops, pad_open_map,
                                              sizeof(pad_open_map) / sizeof(pad_open_map[0]), pad.user_id,
                                              players_log) == PW_OK;
        /* A USB keyboard and mouse, the foreground user's, as the pad's. */
        if (post_input) {
            int32_t user = pad_status == PW_OK ? pad.user_id : -1;
            if (user < 0 && pw_pad_ps5_platform_ops(&pad_ops) == PW_OK) {
                (void)pad_ops.user_initialize(NULL);
                (void)pad_ops.foreground_user(&user);
            }
            hid_status = pw_hid_ps5_open(&hid, pw_hid_ps5_system_ops(hid_log), user);
        }
#ifdef PW_PC5
        pc5_game_start(game, launch.executable);
        {
            /* The game's language is PC5's (its Language setting: PW_PC5_LOCALE, which
             * pc5_game_start has just set), or the console's with System default. Read
             * before pc5_game_start (before 2.4.6), it was always the console's. pc5_locale
             * reaches Wine as LC_ALL with the rest of its environment, below. */
            const char *chosen = getenv("PW_PC5_LOCALE");
            if (chosen && *chosen) snprintf(pc5_locale, sizeof(pc5_locale), "%s", chosen);
            PS5LOG_LOG("PW_WINE64 pc5 locale=%s", pc5_locale);
        }
        /* After the game's settings are in the environment (pc5_game_start): Programs a game starts. */
        pc5_children_start(&start, runtime_root);
        /* 120 Hz output (PC5's Settings: PW_PC5_HIGH_REFRESH=1): where the TV takes it, RADV opens
         * the display at 119.88 Hz (patches/radv 0004) and Wine offers games 120 Hz modes (Wine
         * patches 0946 and 0947, WINE_PS5_REFRESH). Off, or a TV without it: 60 Hz, as before. */
        {
            const char *wanted = getenv("PW_PC5_HIGH_REFRESH");
            int high = wanted && !strcmp(wanted, "1") && video_status == PW_OK ? pw_videoout_ps5_high_rate(&video) : 0;
            if (high == 1) setenv("WINE_PS5_REFRESH", "120", 1);
            else unsetenv("WINE_PS5_REFRESH");
            PS5LOG_LOG("PW_WINE64 120hz wanted=%d output=%s", wanted && !strcmp(wanted, "1"),
                       high == 1 ? "supported" : high == 0 ? "not-supported" : "unknown");
        }
#endif
        {
            uint8_t *storage = mmap(NULL, 2u * PW_WINE64_MAX_FRAME, PROT_READ | PROT_WRITE,
                                    MAP_PRIVATE | MAP_ANON, -1, 0);
            if (storage != MAP_FAILED &&
                pw_wine_frame_box_init(&frames, storage, PW_WINE64_MAX_FRAME) == 0) {
                frame_shown = storage + PW_WINE64_MAX_FRAME;
                if (set_present) set_present(wine_present, NULL);
            }
        }
        {
            void (*set_release)(PwWineDisplayRelease, void *) = (void (*)(PwWineDisplayRelease, void *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_set_display_release");
            if (set_release) set_release(wine_release_display, NULL);
        }
        PS5LOG_LOG("PW_WINE64 display present_sink=%d frames=%d post_input=%d xinput=%d dualsense=%d video=%s "
                   "pad=%s hid=%s players=%s", set_present != NULL, frame_shown != NULL, post_input != NULL,
                   set_pad != NULL, set_dualsense != NULL,
                   pw_result_name(video_status),
                   pw_result_name(pad_status), pw_result_name(hid_status), players_on ? "up-to-4" : "1");
        {
            void (*set_audio)(PwWineAudioSink, void *) = (void (*)(PwWineAudioSink, void *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_wine_set_audio_sink");
            int audio_status = set_audio ? pw_audio_ps5_platform_ops(&audio_ops) : PW_ERR_NOT_FOUND;
            const char *speakers = getenv("WINE_PS5_SPEAKERS");
            const int wanted = speakers && (!strcmp(speakers, "6") || !strcmp(speakers, "8")) ? atoi(speakers) : 2;
            audio_channels = wanted > 2 ? PW_AUDIO_PS5_SURROUND_CHANNELS : PW_AUDIO_PS5_CHANNELS;
            if (audio_status == PW_OK)
                audio_status = pw_audio_ps5_open_port_channels(&audio_ops, audio_channels, &audio_port);
            if (audio_status != PW_OK && audio_channels != PW_AUDIO_PS5_CHANNELS && set_audio) {
                /* the console would not open 7.1: stereo, and the driver offers games stereo */
                PS5LOG_LOG("PW_WINE64 audio surround refused status=%s: stereo", pw_result_name(audio_status));
                audio_channels = PW_AUDIO_PS5_CHANNELS;
                audio_status = pw_audio_ps5_open_port_channels(&audio_ops, audio_channels, &audio_port);
                setenv("WINE_PS5_SPEAKERS", "2", 1);
            } else if (wanted == 2)
                setenv("WINE_PS5_SPEAKERS", "2", 1);
            if (audio_status == PW_OK) set_audio(wine_audio, NULL);
            PS5LOG_LOG("PW_WINE64 audio sink=%d port=%d status=%s speakers=%d channels=%u", set_audio != NULL, audio_port,
                       pw_result_name(audio_status), audio_channels == PW_AUDIO_PS5_CHANNELS ? 2 : wanted, audio_channels);
        }
        /* The game starts in its profile's working directory. A title
         * cannot chdir, so ntdll keeps a logical one (wine/ps5/pw_wine_cwd.h),
         * which Wine reads as the process's current directory. */
        if (game && game->app.working_directory[0]) {
            int (*set_cwd)(const char *) = (int (*)(const char *))
                (uintptr_t)pw_prx_lookup(start.descriptor, "pw_cwd_set");
            char host_dir[PW_WINE_LIBRARY_PATH + PW_APP_ID_CAPACITY + PW_APP_PATH_CAPACITY];
            int mapped = pw_wine_launch_host_dir(prefix, game->app.working_directory, host_dir,
                                                 sizeof(host_dir));
            int cwd_status = set_cwd && mapped == 0 ? set_cwd(host_dir) : -1;
            PS5LOG_LOG("PW_WINE64 cwd=%s host=%s status=%d", game->app.working_directory,
                       mapped == 0 ? host_dir : "-", cwd_status);
        }
        status = pw_wine_start_environment(&start, &config, &ops);
        PS5LOG_LOG("PW_WINE64 environment status=%d", status);
    }
    if (status == PW_OK) {
        status = pw_wine_start_run(&start, &config, &ops);
        PS5LOG_LOG("PW_WINE64 run status=%d", status);
    }
#if PW_WINE64_SCRIPT
    const uint64_t script_start_ns = now_ns();
    script_keys_load(library_root);
    script_input_load(library_root);
    if (script_input.pad_events && !set_pad)
        PS5LOG_LOG("PW_WINE64 script pad events ignored: the profile's [input] mode is not xinput");
#endif
    for (uint64_t tick = 1; status == PW_OK; tick++) {
        uint64_t now = now_ns();
        pw_diagnostics_tick(now);
        PwPresentView view;
        PwWineInput events[2 * PW_GAME_BUTTON_COUNT + 2 * PW_GAME_TOUCH_COUNT + 2];
        int presented = 0;

        /* The USB keyboard and mouse; one plugged in later is found by a
         * retry every few seconds. */
        if (post_input && hid.ops.load_module) {
            PwHidPs5Poll poll;
            PwWineInput input;

            if (hid_status != PW_OK && tick % (5 * PW_WINE64_TICKS_PER_S) == 0)
                hid_status = pw_hid_ps5_retry(&hid);
            pw_hid_ps5_poll(&hid, &poll);
            /* Wine keeps the pointer's position; the title sends motion. */
            if (poll.dx || poll.dy) {
                input = (PwWineInput){ PW_WINE_INPUT_MOUSE_MOVE, 0, poll.dx, poll.dy, 0 };
                if (post_input(&input) == 0) posted++;
                else refused++;
            }
            /* The wheel's notches, away from the player positive (Wine patch 0942). */
            if (poll.wheel) {
                int32_t notches = poll.wheel < -120 ? -120 : poll.wheel > 120 ? 120 : poll.wheel;
                input = (PwWineInput){ PW_WINE_INPUT_MOUSE_WHEEL, 0, notches, 0, 0 };
                if (post_input(&input) == 0) posted++;
                else refused++;
            }
            for (size_t i = 0; i < poll.count; i++) {
                /* a keyboard's key by its place: the driver gives it the console's layout */
                input = (PwWineInput){ poll.events[i].kind == PW_HID_EVENT_KEY ? PW_WINE_INPUT_KEYBOARD_KEY :
                                       PW_WINE_INPUT_MOUSE_BUTTON, poll.events[i].code, 0, 0,
                                       poll.events[i].down };
                if (post_input(&input) == 0) posted++;
                else refused++;
            }
        }
#if PW_WINE64_SCRIPT
        while (post_input && script_key_next < script_key_count &&
               now - script_start_ns >= script_keys[script_key_next].at_ns) {
            PwWineInput press = { PW_WINE_INPUT_KEY, script_keys[script_key_next].vk, 0, 0, 1 };
            PwWineInput release = press;
            release.down = 0;
            int pressed = post_input(&press), released = post_input(&release);
            PS5LOG_LOG("PW_WINE64 script key=%#x status=%d/%d", (unsigned)press.code, pressed, released);
            script_key_next++;
        }
        if (post_input && script_input_next < script_input.count) {
            uint16_t pad_changed = 0; /* a button changes at most once a frame */

            if (!script_input_start_ns && tick % (PW_WINE64_TICKS_PER_S / 2) == 0) script_input_poll_sync(now);
            while (script_input_start_ns && script_input_next < script_input.count &&
                   now - script_input_start_ns >= (uint64_t)script_input.events[script_input_next].at_ms * 1000000u) {
                const PwScriptInputEvent *event = &script_input.events[script_input_next];
                uint16_t held = script_pad.buttons;
                int pad_event = pw_script_pad_apply(&script_pad, event, &pad_changed);

                if (pad_event < 0) break; /* next frame, after the game saw this one */
                script_input_next++;
                if (pad_event) {
                    if (held != script_pad.buttons)
                        PS5LOG_LOG("PW_WINE64 script pad buttons=%#x at_ms=%u", (unsigned)script_pad.buttons,
                                   (unsigned)event->at_ms);
                } else {
                    PwWineInput input = { event->kind == PW_SCRIPT_INPUT_KEY ? PW_WINE_INPUT_KEY :
                                          event->kind == PW_SCRIPT_INPUT_BUTTON ? PW_WINE_INPUT_MOUSE_BUTTON :
                                          PW_WINE_INPUT_MOUSE_MOVE, event->code, event->dx, event->dy, event->down };
                    if (post_input(&input) == 0) posted++;
                    else refused++;
                }
                if (script_input_next == script_input.count || script_input_next % 2000 == 0)
                    PS5LOG_LOG("PW_WINE64 script input replayed=%u of %u", (unsigned)script_input_next,
                               (unsigned)script_input.count);
            }
        }
#endif
        int pad_read = pad_status == PW_OK && post_input && pw_pad_ps5_read(&pad) == PW_OK;
#ifdef PW_PC5
        /* PC5's on-screen keyboard (the touchpad clicked with two fingers): the buttons
         * it takes are hidden from the game this tick, and held again for the next read. */
        uint32_t pc5_hidden = 0, pc5_held = pad.core.previous_buttons;
        if (pad_read && pc5_game_on) {
            pc5_hidden = pc5_game_keyboard(&pc5_game, pad.core.previous_buttons, pad.core.pressed_edges,
                                           pad.core.released_edges, pad.touch.fingers);
            pad.core.previous_buttons &= ~pc5_hidden;
            pad.core.pressed_edges &= ~pc5_hidden;
            pad.core.released_edges &= ~pc5_hidden;
        }
#else
        uint32_t spfl_ime_held = pad.core.previous_buttons;
        if (pad_read) {
            uint32_t spfl_ime_hidden = spfl_ime_poll(&g_spfl_ime, pad.core.previous_buttons,
                                                     pad.core.pressed_edges, pad.core.released_edges,
                                                     pad.touch.fingers);
            pad.core.previous_buttons &= ~spfl_ime_hidden;
            pad.core.pressed_edges &= ~spfl_ime_hidden;
            pad.core.released_edges &= ~spfl_ime_hidden;
        }
#endif
        /* XInput controller 0: the DualSense, and in a script build the
         * macro's controller added to it, every frame, so a scripted press
         * stays down until its release. */
        if (set_pad) {
            PwWinePad state;
            int connected = pw_wine_game_pad(pad_read ? &pad : NULL, &state), scripted = 0;
#if PW_WINE64_SCRIPT
            scripted = script_input.pad_events != 0;
            connected = pw_wine_script_pad(&state, connected, &script_pad, scripted);
#endif
            if (pad_read || scripted) set_pad(connected ? &state : NULL);
        }
        /* dualsense mode: the controller as the game's DualSense, and what
         * the game sent it back. */
        if (set_dualsense && pad_read) {
            PwDualSenseState state;
            set_dualsense(pw_wine_dualsense_state(&pad, &state) ? &state : NULL);
        }
        if (dualsense_output && pad_status == PW_OK) {
            PwDualSenseOutput out;
            if (dualsense_output(&out)) dualsense_effects(&pad, &out, &dualsense_outputs);
        }
        if (pad_read) {
            /* The sticks' directions, for the keys a profile binds to them. */
            uint32_t sticks = pw_wine_stick_buttons(&pad, game_input.mouse, stick_buttons);
            uint32_t stick_pressed = sticks & ~stick_buttons, stick_released = stick_buttons & ~sticks;
            stick_buttons = sticks;
            /* The touchpad with keyboard and mouse (touchpad_mode): its halves and swipes, a
             * two-finger click bound to a key, or the pointer; the plain touchpad button then
             * sends nothing where they take its place. The pointer's move first: it is measured
             * from where the finger was at the last read. */
            uint32_t touch_now = 0, pad_pressed = pad.core.pressed_edges, pad_released = pad.core.released_edges;
            PwWineInput touch_move;
            int touch_moved = 0, touch_quiet = 0;
            if (game_input.mode == PW_GAME_INPUT_KEYBOARD) {
                int two_bound = game_input.touch[6].kind == PW_GAME_BIND_KEY ||
                                game_input.touch[6].kind == PW_GAME_BIND_MOUSE ||
                                game_input.touch[6].kind == PW_GAME_BIND_WHEEL;
                if (game_input.touch_mode == PW_GAME_TOUCH_MOUSE)
                    touch_moved = pw_wine_touch_pointer(&touch, &pad, &touch_move);
                touch_now = pw_wine_touch_buttons(&touch, &pad, game_input.touch_mode, two_bound, now / 1000u,
                                                  &touch_quiet);
                if (touch_quiet) {
                    pad_pressed &= ~(uint32_t)PW_WINE_TOUCHPAD_BUTTON;
                    pad_released &= ~(uint32_t)PW_WINE_TOUCHPAD_BUTTON;
                }
            }
            /* A button tapped within one read has both edges: its key goes down, then up (a key
             * released first and then pressed stayed down until the button was pressed again). */
            held_taps += pw_wine_taps(pad_pressed, pad_released, pad.core.previous_buttons);
            size_t count = pw_wine_game_inputs_held(&game_input, pad_pressed | stick_pressed,
                                                    pad_released | stick_released,
                                                    pad.core.previous_buttons | sticks, events,
                                                    sizeof(events) / sizeof(events[0]) - 2);
            count += pw_wine_touch_inputs(&game_input, touch_now & ~touch_held, touch_held & ~touch_now, &events[count],
                                          sizeof(events) / sizeof(events[0]) - 2 - count);
            touch_held = touch_now;
            if (game_input.mode == PW_GAME_INPUT_KEYBOARD) {
                held_buttons = pad.core.previous_buttons | sticks;
                held_touch = touch_held;
                held_input = &game_input;
            }
            if (touch_moved) events[count++] = touch_move;
            if (game_input.mouse != PW_GAME_STICK_NONE) {
                const PwPadPs5Stick *stick = game_input.mouse == PW_GAME_STICK_LEFT ?
                                             &pad.left_stick : &pad.right_stick;
                count += (size_t)pw_wine_pointer_step(&pointer, stick->x, stick->y,
                                                      pw_wine_pointer_speed(&game_input,
                                                                            pad.core.previous_buttons),
                                                      PW_WINE64_TICK_US, &events[count]);
            }
            for (size_t i = 0; i < count; i++) {
                if (post_input(&events[i]) == 0) posted++;
                else refused++;
            }
            /* The controller as the game's controller: Cross and the D-pad
             * answer its pop-ups too (a dialog box only). */
            if (game_input.mode != PW_GAME_INPUT_KEYBOARD) {
                PwWineInput dialog[10];
                size_t keys = pw_wine_dialog_inputs_held(pad.core.pressed_edges, pad.core.released_edges,
                                                         pad.core.previous_buttons, dialog,
                                                         sizeof(dialog) / sizeof(dialog[0]));
                for (size_t i = 0; i < keys; i++) {
                    if (post_input(&dialog[i]) == 0) posted++;
                    else refused++;
                }
            }
            /* The rumble the game asked for: XInput's left motor is the
             * DualSense's large one, speeds 0..65535 become 0..255. */
            uint32_t left, right;
            if (rumble && rumble(&left, &right) == 1) {
                uint8_t large = (uint8_t)(left >> 8), small = (uint8_t)(right >> 8);
#ifdef PW_PC5
                /* PC5's Vibration setting, and the triggers that follow the rumble. */
                if (pc5_game_on) pc5_game_rumble(&pc5_game, pad.pad_handle, left, right, &large, &small);
#endif
                int vibrate = mixed_vibrate(&pad, large, small, 0);
                if (!vibrations++ || vibrate != PW_OK)
                    PS5LOG_LOG("PW_WINE64 rumble left=%u right=%u status=%s rc=%d mode_rc=%d", (unsigned)left,
                               (unsigned)right, pw_result_name(vibrate), pad.vibration_rc, pad.vibration_mode_rc);
            }
        }
        /* Players 2 to 4: who is signed in, once a second; each one's
         * controller as their XInput controller, and the rumble the game asks
         * of it. A place nobody holds keeps no rumble for whoever comes next. */
        if (players_on) {
            unsigned changed = pw_players_ps5_update(&players, now / 1000u);
            for (unsigned place = 1; place < PW_PLAYERS_PS5_MAX; place++) {
                PwPadPs5 *extra = pw_players_ps5_pad(&players, place);
                uint32_t left, right;
                if (!extra) {
                    if (changed & (1u << place)) set_pad_at(place, NULL);
                    (void)rumble_at(place, NULL, NULL);
                    continue;
                }
                if (pw_pad_ps5_read(extra) == PW_OK) {
                    PwWinePad state;
                    set_pad_at(place, pw_wine_game_pad(extra, &state) ? &state : NULL);
                }
                if (rumble_at(place, &left, &right) == 1) {
                    uint8_t large = (uint8_t)(left >> 8), small = (uint8_t)(right >> 8);
#ifdef PW_PC5
                    if (pc5_game_on) pc5_game_player_rumble(&pc5_game, left, right, &large, &small);
#endif
                    int vibrate = pw_pad_ps5_vibrate(extra, large, small);
                    if (!player_vibrations[place]++ || vibrate != PW_OK)
                        PS5LOG_LOG("PW_WINE64 player %u rumble left=%u right=%u status=%s rc=%d mode_rc=%d", place + 1,
                                   (unsigned)left, (unsigned)right, pw_result_name(vibrate), extra->vibration_rc,
                                   extra->vibration_mode_rc);
                }
            }
        }
#ifdef PW_PC5
        pad.core.previous_buttons = pc5_held;
        /* The keyboard's text, typed into the game a character a tick, as a person types:
         * a game that reads one character a frame kept only the first of a word sent at
         * once (#589). */
        if (pc5_game_on && post_input) {
            size_t count = 0, sent = 0;
            const uint16_t *text = pc5_game_keyboard_text(&pc5_game, &count);
            if (count > 1) count = 1;
            while (sent < count) {
                PwWineInput unit = { PW_WINE_INPUT_CHAR, text[sent], 0, 0, 1 };
                if (post_input(&unit)) break;
                sent++;
                posted++;
            }
            if (sent) pc5_game_keyboard_typed(&pc5_game, sent);
        }
#else
        pad.core.previous_buttons = spfl_ime_held;
        if (post_input && g_spfl_ime.typed < g_spfl_ime.length) {
            uint16_t ch = g_spfl_ime.text[g_spfl_ime.typed];
            uint32_t vk = 0;
            int need_shift = 0;
            int ok = 0;
            if (spfl_ime_char_to_vk(ch, &vk, &need_shift)) {
                PwWineInput seq[4];
                int n = 0;
                if (need_shift) seq[n++] = (PwWineInput){ PW_WINE_INPUT_KEY, 0x10, 0, 0, 1 };
                seq[n++] = (PwWineInput){ PW_WINE_INPUT_KEY, vk, 0, 0, 1 };
                seq[n++] = (PwWineInput){ PW_WINE_INPUT_KEY, vk, 0, 0, 0 };
                if (need_shift) seq[n++] = (PwWineInput){ PW_WINE_INPUT_KEY, 0x10, 0, 0, 0 };
                ok = 1;
                for (int k = 0; k < n; k++) {
                    if (post_input(&seq[k]) != 0) { ok = 0; break; }
                    posted++;
                }
            } else {
                PwWineInput unit = { PW_WINE_INPUT_CHAR, ch, 0, 0, 1 };
                if (post_input(&unit) == 0) { ok = 1; posted++; }
            }
            if (ok) {
                g_spfl_ime.typed++;
                if (g_spfl_ime.typed >= g_spfl_ime.length)
                    g_spfl_ime.typed = g_spfl_ime.length = 0;
            }
        }
#endif
        if (__atomic_load_n(&display_request, __ATOMIC_ACQUIRE) &&
            !__atomic_load_n(&display_closed, __ATOMIC_RELAXED)) {
            int closed = video_status == PW_OK ? pw_videoout_ps5_close(&video) : PW_OK;
            video_status = PW_ERR_STATE;
            __atomic_store_n(&display_closed, 1, __ATOMIC_RELEASE);
            PS5LOG_LOG("PW_WINE64 display released to vulkan close=%s shown=%llu",
                       pw_result_name(closed), (unsigned long long)shown);
        }
        if (video_status == PW_OK && frame_shown) {
            PwPresentFrame spinner;
            const PwPresentFrame *next;

            if (pw_wine_frame_box_take(&frames, &shown_sequence, frame_shown, PW_WINE64_MAX_FRAME,
                                       &view) == 1 && loading_admits(&loading, &view)) {
                if (show_scaled(&video, &view, scaling) == PW_OK) {
                    shown++;          /* present waits for the vblank */
                    presented = 1;
#ifdef PW_PC5
                    pc5_game_frame(&view, now);
#endif
                }
            } else if ((next = loading_frame(&loading, now, started, &spinner)) &&
                       pw_videoout_ps5_present_scaled(&video, next, PW_PRESENT_SCALE_FIT, 0) == PW_OK) {
                presented = 1;
            }
        } else if (frame_shown && __atomic_load_n(&display_closed, __ATOMIC_ACQUIRE)) {
            if (!vulkan_frames.resolved) vulkan_frames_resolve(&vulkan_frames, start.descriptor);
            (void)vulkan_frames_show(&vulkan_frames, &shown_sequence, scaling, &loading, now, started);
        }
#ifdef PW_PC5
        pc5_game_tick(start.descriptor, &pad, pad_status == PW_OK, &video, video_status == PW_OK, shown, loading.content,
                      now);
#endif
        if (!presented) usleep(PW_WINE64_TICK_US);

        /* Closing: Options+Create held for a second (with PC5: the touchpad
         * and Options for two), or the deadline, asks the game to close with
         * Alt+F4; Wine's exit then restarts the title (on_exit_report). A
         * game that does not close is left. */
        if (pad_status == PW_OK && (pad.core.pressed_edges & PAD_CREATE) &&
            !(pad.core.previous_buttons & PAD_OPTIONS))
            PS5LOG_LOG("PW_WINE64 marker by=player tick=%llu", (unsigned long long)tick);
        /* A game a home screen tile started is closed as any app is, from its own menu or the
         * home screen: the combo is the screens' way back, and a tile has none. */
        combo_ticks = pad_status == PW_OK && !launch.exit_after &&
                      (pad.core.previous_buttons & PAD_CLOSE) == PAD_CLOSE ? combo_ticks + 1 : 0;
        if (!close_requested &&
            (combo_ticks >= PW_WINE64_CLOSE_HOLD_TICKS ||
             (PW_WINE64_SECONDS && now - started >= (uint64_t)PW_WINE64_SECONDS * 1000000000u))) {
            static const PwWineInput alt_f4[] = {
                { PW_WINE_INPUT_KEY, 0x12, 0, 0, 1 }, { PW_WINE_INPUT_KEY, 0x73, 0, 0, 1 },
                { PW_WINE_INPUT_KEY, 0x73, 0, 0, 0 }, { PW_WINE_INPUT_KEY, 0x12, 0, 0, 0 },
            };
            close_requested = now;
#ifdef PW_PC5
            /* A short buzz says the hold was taken. */
            if (pad_status == PW_OK && combo_ticks) {
                (void)pw_pad_ps5_vibrate(&pad, 150, 150);
                pc5_pulse_until = now / 1000000u + 250;
            } else
#endif
            if ((rumble || dualsense_output) && pad_status == PW_OK) (void)pw_pad_ps5_vibrate(&pad, 0, 0);
            for (unsigned place = 1; players_on && place < PW_PLAYERS_PS5_MAX; place++)
                if (pw_players_ps5_pad(&players, place))
                    (void)pw_pad_ps5_vibrate(pw_players_ps5_pad(&players, place), 0, 0);
            for (size_t i = 0; post_input && i < sizeof(alt_f4) / sizeof(alt_f4[0]); i++)
                (void)post_input(&alt_f4[i]);
            PS5LOG_LOG("PW_WINE64 close requested by=%s", combo_ticks ? "combo" : "deadline");
        }
        if (close_requested && now - close_requested >= (uint64_t)PW_WINE64_CLOSE_WAIT_S * 1000000000u) {
            PS5LOG_LOG("PW_WINE64 close timeout: leaving the game");
            if (launch.exit_after) close_title_to_home("tile-exit");   /* started from a tile: back to the home screen */
            restart_title(NULL, launch.cycle + 1u, "close-timeout");
            break;
        }
        if (tick % 60 == 0) {
            uint64_t v[16] = { 0 };
            long blocks_in, blocks_out;

            io_blocks(&blocks_in, &blocks_out);
            PS5LOG_LOG("PW_WINE64 alive tick=%llu sink_calls=%lu frames_put=%llu shown=%llu "
                       "rejected=%llu last=%ux%u inputs=%llu refused=%llu vk_shown=%llu vk_busy=%llu vk_kept=%llu "
                       "vk_held=%llu cpu_ms=%llu audio=%lu audible=%lu peak=%d blocks_in=%ld blocks_out=%ld taps=%llu",
                       (unsigned long long)tick, sink_calls, (unsigned long long)frames.sequence,
                       (unsigned long long)shown, (unsigned long long)frames.rejected,
                       frames.width, frames.height, (unsigned long long)posted,
                       (unsigned long long)refused, (unsigned long long)vulkan_frames.shown,
                       (unsigned long long)vulkan_frames.busy, (unsigned long long)vulkan_frames.kept,
                       (unsigned long long)vulkan_frames.held, cpu_ms(),
                       audio_grains, audio_audible, audio_peak, blocks_in, blocks_out, held_taps);
            audio_peak = 0;
            if (start.virtual_stats && tick % 300 == 0) {
                static uint64_t faults_logged;

                start.virtual_stats(v, 16);
                PS5LOG_LOG("PW_WINE64 mmap=%llu munmap=%llu mprotect=%llu skipped=%llu "
                           "faults=%llu images=%llu",
                           (unsigned long long)v[0], (unsigned long long)v[1], (unsigned long long)v[2],
                           (unsigned long long)v[4], (unsigned long long)v[5], (unsigned long long)v[6]);
                /* Where the faults are, when there were more since the last
                 * line: the pages counted most (Wine patch 0545). kind 0
                 * read, 1 write, 8 execute; result 1 resolved, 2 access
                 * violation, 3 other. */
                if (start.fault_top && v[5] > faults_logged) {
                    uint64_t top[4 * 4];
                    unsigned n = start.fault_top(top, 4 * 4);

                    for (unsigned i = 0; i < n; i++)
                        PS5LOG_LOG("PW_WINE64 fault_top rank=%u count=%llu page=%#llx pc=%#llx kind=%u "
                                   "vprot=%#x host_vprot=%#x result=%u",
                                   i + 1, (unsigned long long)top[i * 4], (unsigned long long)top[i * 4 + 1],
                                   (unsigned long long)top[i * 4 + 2], (unsigned)(top[i * 4 + 3] >> 24),
                                   (unsigned)(top[i * 4 + 3] >> 16) & 0xffu,
                                   (unsigned)(top[i * 4 + 3] >> 8) & 0xffu, (unsigned)top[i * 4 + 3] & 0xffu);
                    faults_logged = v[5];
                }
            }
            if (tick % 30 == 0) {
                static int holders_logged;
                size_t flexible = 0;

                (void)sceKernelAvailableFlexibleMemorySize(&flexible);
                if ((holders_logged == 0 && flexible < ((size_t)64 << 20)) ||
                    (holders_logged == 1 && flexible < ((size_t)4 << 20))) {
                    log_flexible_holders(flexible);
                    holders_logged = flexible < ((size_t)4 << 20) ? 2 : 1;
                }
            }
            if (tick % (60 * PW_WINE64_TICKS_PER_S) == 0) {
                size_t total = 0, free_bytes = direct_memory_free(&total), largest = 0;
                long long where = 0;
                /* With the largest free block: much free in small blocks is fragmented memory. */
                if (sceKernelAvailableDirectMemorySize(0, (long long)total, 0x4000, &where, &largest)) largest = 0;
                PS5LOG_LOG("PW_WINE64 direct memory free=%zu MiB of %zu MiB, largest free block %zu MiB",
                           free_bytes >> 20, total >> 20, largest >> 20);
            }
            if (tick % 300 == 0) {
                uint64_t m[13] = { 0 };
                size_t flexible = 0;

                if (start.memory_stats) start.memory_stats(m, 13);
                (void)sceKernelAvailableFlexibleMemorySize(&flexible);
                /* dmem_low: the part below 4 GiB, where an i386 guest's own
                 * memory lives (2 GiB, or 4 GiB when large-address-aware). */
                PS5LOG_LOG("PW_WINE64 memory flexible_free=%zuK dmem=%lluK dmem_peak=%lluK runs=%llu "
                           "dmem_failures=%llu heap=%lluK heap_peak=%lluK dmem_low=%lluK dmem_low_peak=%lluK "
                           "runs_peak=%llu runs_max=%llu runs_full=%llu heap_dmem=%lluK heap_spill=%lluK",
                           flexible >> 10, (unsigned long long)(m[0] >> 10),
                           (unsigned long long)(m[1] >> 10), (unsigned long long)m[2],
                           (unsigned long long)m[3], (unsigned long long)(m[4] >> 10),
                           (unsigned long long)(m[5] >> 10), (unsigned long long)(m[6] >> 10),
                           (unsigned long long)(m[7] >> 10), (unsigned long long)m[8],
                           (unsigned long long)m[9], (unsigned long long)m[10],
                           (unsigned long long)(m[11] >> 10), (unsigned long long)(m[12] >> 10));
            }
        }
    }
    PS5LOG_LOG("PW_WINE64 done status=%d stage=%d", status, start.stage);
    if (status != PW_OK) restart_title(NULL, launch.cycle + 1u, "start-failed");
    pw_diagnostics_close(status == PW_OK ? "wine64-restart-failed" : "wine64-start-failed");
    _exit(1);
}
