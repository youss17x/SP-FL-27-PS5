/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SP FL 27 PS5 — Sider INI Manager, Saves Backup/Restore, Patch Installer,
 * Gameplay Switcher, and USB-to-SSD Copier (pure POSIX, zero banned PS5 imports). */
#ifndef SPFL27_TOOLS_H
#define SPFL27_TOOLS_H

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

typedef void (*SpflProgressFn)(const char *title, const char *detail, float frac, void *ctx);

typedef struct SpflSiderState {
    int loaded;
    int overlay;
    int stadiums;
    int scoreboards;
    int kits;
    int camera;
    int weather_nets;
} SpflSiderState;

static int spfl_is_dir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int spfl_ci_eq(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = tolower((unsigned char)*a++);
        int cb = tolower((unsigned char)*b++);
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

static int spfl_ci_ends_with(const char *s, const char *suffix)
{
    size_t sl = strlen(s), xl = strlen(suffix);
    return sl >= xl && spfl_ci_eq(s + sl - xl, suffix);
}

/* Case-insensitive substring search (avoids banned strcasestr on PS5). */
static const char *spfl_ci_strstr(const char *hay, const char *needle)
{
    size_t nl = strlen(needle);
    if (!nl) return hay;
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nl && p[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == nl) return p;
    }
    return NULL;
}

static uint64_t g_spfl_copy_start_ms = 0;
static uint64_t g_spfl_copy_actual_bytes = 0;
static int g_spfl_copy_skip_existing = 0;

static uint64_t spfl_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000);
}

static void spfl_copy_begin_session(int skip_existing)
{
    g_spfl_copy_start_ms = spfl_now_ms();
    g_spfl_copy_actual_bytes = 0;
    g_spfl_copy_skip_existing = skip_existing;
}

static void spfl_copy_end_session(void)
{
    g_spfl_copy_skip_existing = 0;
}

static void spfl_copy_emit_progress(uint64_t *bytes_done, uint64_t bytes_total,
                                    const char *title, SpflProgressFn cb,
                                    void *ctx, uint64_t *last_ms)
{
    if (!cb || !last_ms) return;
    uint64_t now = spfl_now_ms();
    if (now - *last_ms < 200) return;
    *last_ms = now;

    float frac = (bytes_total > 0 && bytes_done)
                     ? (float)((double)(*bytes_done) / (double)bytes_total)
                     : 0.0f;
    if (frac > 1.0f) frac = 1.0f;

    double mb_s = 0.0;
    if (g_spfl_copy_start_ms > 0 && now > g_spfl_copy_start_ms + 400 && g_spfl_copy_actual_bytes > 0) {
        double secs = (double)(now - g_spfl_copy_start_ms) / 1000.0;
        if (secs > 0.1) mb_s = ((double)g_spfl_copy_actual_bytes / (1024.0 * 1024.0)) / secs;
    }

    char detail[160];
    if (bytes_total >= (100ULL << 20) && bytes_done) {
        double done_gb = (double)(*bytes_done) / (1024.0 * 1024.0 * 1024.0);
        double tot_gb = (double)bytes_total / (1024.0 * 1024.0 * 1024.0);
        if (mb_s >= 0.5) {
            uint64_t rem = (bytes_total > *bytes_done) ? (bytes_total - *bytes_done) : 0;
            uint64_t eta = (uint64_t)(((double)rem / (1024.0 * 1024.0)) / mb_s);
            if (eta >= 60) {
                snprintf(detail, sizeof(detail), "%.2f / %.2f GB  •  %.1f MB/s  •  %llum %02llus left",
                         done_gb, tot_gb, mb_s,
                         (unsigned long long)(eta / 60), (unsigned long long)(eta % 60));
            } else {
                snprintf(detail, sizeof(detail), "%.2f / %.2f GB  •  %.1f MB/s  •  %llus left",
                         done_gb, tot_gb, mb_s, (unsigned long long)eta);
            }
        } else {
            snprintf(detail, sizeof(detail), "%.2f GB / %.2f GB", done_gb, tot_gb);
        }
    } else if (bytes_done) {
        double done_mb = (double)(*bytes_done) / (1024.0 * 1024.0);
        double tot_mb = (double)(bytes_total ? bytes_total : *bytes_done) / (1024.0 * 1024.0);
        if (mb_s >= 0.5) {
            snprintf(detail, sizeof(detail), "%.1f / %.1f MB  •  %.1f MB/s", done_mb, tot_mb, mb_s);
        } else {
            snprintf(detail, sizeof(detail), "%.1f MB / %.1f MB", done_mb, tot_mb);
        }
    } else {
        snprintf(detail, sizeof(detail), "Copying...");
    }
    cb(title, detail, frac, ctx);
}

static int spfl_write_all(int fd, const uint8_t *buf, size_t len)
{
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, buf + off, len - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (w == 0) return -1;
        off += (size_t)w;
    }
    return 0;
}

typedef struct SpflDblBuf {
    int out_fd;
    uint8_t *buf[2];
    size_t len[2];
    int full[2];
    int eof;
    int err;
    pthread_mutex_t mu;
    pthread_cond_t cv;
} SpflDblBuf;

static void *spfl_writer_thread(void *arg)
{
    SpflDblBuf *db = (SpflDblBuf *)arg;
    int slot = 0;
    pthread_mutex_lock(&db->mu);
    for (;;) {
        while (!db->full[slot] && !db->eof && !db->err)
            pthread_cond_wait(&db->cv, &db->mu);
        if (!db->full[slot])
            break;
        size_t n = db->len[slot];
        pthread_mutex_unlock(&db->mu);
        int wrc = spfl_write_all(db->out_fd, db->buf[slot], n);
        pthread_mutex_lock(&db->mu);
        if (wrc != 0) {
            db->err = -1;
            db->full[slot] = 0;
            pthread_cond_signal(&db->cv);
            break;
        }
        db->full[slot] = 0;
        pthread_cond_signal(&db->cv);
        slot ^= 1;
    }
    pthread_mutex_unlock(&db->mu);
    return NULL;
}

static int spfl_copy_file_chunked(const char *src, const char *dst, uint64_t *bytes_done,
                                  uint64_t bytes_total, const char *title,
                                  SpflProgressFn cb, void *ctx, uint64_t *last_ms)
{
    struct stat st_s;
    int has_src_stat = (stat(src, &st_s) == 0);

    /* Smart Resume: skip already-copied files >= 1 MB with exact matching size */
    if (g_spfl_copy_skip_existing && has_src_stat && st_s.st_size >= (1024 * 1024)) {
        struct stat st_d;
        if (stat(dst, &st_d) == 0 && S_ISREG(st_d.st_mode) && st_d.st_size == st_s.st_size) {
            if (bytes_done) *bytes_done += (uint64_t)st_s.st_size;
            spfl_copy_emit_progress(bytes_done, bytes_total, title, cb, ctx, last_ms);
            return 0;
        }
    }

    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) return -1;
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out_fd < 0) { close(in_fd); return -1; }

    enum { SPFL_FAST_BUF = 4 * 1024 * 1024, SPFL_DBL_THRESH = 8 * 1024 * 1024 };
    static uint8_t *g_buf0 = NULL;
    static uint8_t *g_buf1 = NULL;
    static uint8_t g_fallback[262144];
    if (!g_buf0) g_buf0 = (uint8_t *)malloc(SPFL_FAST_BUF);
    if (!g_buf1) g_buf1 = (uint8_t *)malloc(SPFL_FAST_BUF);

    int rc = 0;
    if (has_src_stat && st_s.st_size >= SPFL_DBL_THRESH && g_buf0 && g_buf1) {
        /* Large file (>= 8 MB): 2x4 MB double-buffered parallel read/write */
        SpflDblBuf db;
        memset(&db, 0, sizeof(db));
        db.out_fd = out_fd;
        db.buf[0] = g_buf0;
        db.buf[1] = g_buf1;
        pthread_mutex_init(&db.mu, NULL);
        pthread_cond_init(&db.cv, NULL);

        pthread_t wt;
        int has_wt = (pthread_create(&wt, NULL, spfl_writer_thread, &db) == 0);
        if (has_wt) {
            int slot = 0;
            for (;;) {
                pthread_mutex_lock(&db.mu);
                while (db.full[slot] && !db.err)
                    pthread_cond_wait(&db.cv, &db.mu);
                int werr = db.err;
                pthread_mutex_unlock(&db.mu);
                if (werr) { rc = -1; break; }

                ssize_t r;
                do {
                    r = read(in_fd, db.buf[slot], SPFL_FAST_BUF);
                } while (r < 0 && errno == EINTR);

                pthread_mutex_lock(&db.mu);
                if (r > 0) {
                    db.len[slot] = (size_t)r;
                    db.full[slot] = 1;
                    pthread_cond_signal(&db.cv);
                    pthread_mutex_unlock(&db.mu);

                    if (bytes_done) *bytes_done += (uint64_t)r;
                    g_spfl_copy_actual_bytes += (uint64_t)r;
                    spfl_copy_emit_progress(bytes_done, bytes_total, title, cb, ctx, last_ms);
                    slot ^= 1;
                } else {
                    if (r < 0) { db.err = -1; rc = -1; }
                    db.eof = 1;
                    pthread_cond_signal(&db.cv);
                    pthread_mutex_unlock(&db.mu);
                    break;
                }
            }
            pthread_mutex_lock(&db.mu);
            db.eof = 1;
            pthread_cond_signal(&db.cv);
            pthread_mutex_unlock(&db.mu);
            pthread_join(wt, NULL);
            if (db.err) rc = -1;
            pthread_cond_destroy(&db.cv);
            pthread_mutex_destroy(&db.mu);
            close(out_fd);
            close(in_fd);
            return rc;
        }
        pthread_cond_destroy(&db.cv);
        pthread_mutex_destroy(&db.mu);
    }

    /* Small/medium file (< 8 MB) or thread fallback: single 4 MB (or 256 KB) buffer */
    uint8_t *buf = g_buf0 ? g_buf0 : g_fallback;
    size_t buf_sz = g_buf0 ? (size_t)SPFL_FAST_BUF : sizeof(g_fallback);
    ssize_t r;
    while ((r = read(in_fd, buf, buf_sz)) != 0) {
        if (r < 0) {
            if (errno == EINTR) continue;
            rc = -1;
            break;
        }
        if (spfl_write_all(out_fd, buf, (size_t)r) != 0) { rc = -1; break; }
        if (bytes_done) *bytes_done += (uint64_t)r;
        g_spfl_copy_actual_bytes += (uint64_t)r;
        spfl_copy_emit_progress(bytes_done, bytes_total, title, cb, ctx, last_ms);
    }
    close(out_fd);
    close(in_fd);
    return rc;
}

static uint64_t spfl_dir_bytes(const char *dir, int *file_count)
{
    DIR *d = opendir(dir);
    if (!d) return 0;
    uint64_t total = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' && (e->d_name[1] == 0 || (e->d_name[1] == '.' && e->d_name[2] == 0)))
            continue;
        char path[1024];
        if (snprintf(path, sizeof(path), "%s/%s", dir, e->d_name) >= (int)sizeof(path)) continue;
        struct stat st;
        if (stat(path, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            total += spfl_dir_bytes(path, file_count);
        } else if (S_ISREG(st.st_mode)) {
            total += (uint64_t)st.st_size;
            if (file_count) (*file_count)++;
        }
    }
    closedir(d);
    return total;
}

static int spfl_copy_tree(const char *src_dir, const char *dst_dir, uint64_t *bytes_done,
                          uint64_t bytes_total, const char *title, SpflProgressFn cb,
                          void *ctx, uint64_t *last_ms, int *copied_files)
{
    mkdirs(dst_dir);
    DIR *d = opendir(src_dir);
    if (!d) return -1;
    struct dirent *e;
    int rc = 0;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' && (e->d_name[1] == 0 || (e->d_name[1] == '.' && e->d_name[2] == 0)))
            continue;
        char sp[1024], dp[1024];
        if (snprintf(sp, sizeof(sp), "%s/%s", src_dir, e->d_name) >= (int)sizeof(sp) ||
            snprintf(dp, sizeof(dp), "%s/%s", dst_dir, e->d_name) >= (int)sizeof(dp))
            continue;
        struct stat st;
        if (stat(sp, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (spfl_copy_tree(sp, dp, bytes_done, bytes_total, title, cb, ctx, last_ms, copied_files) != 0) {
                rc = -1;
                break;
            }
        } else if (S_ISREG(st.st_mode)) {
            /* Smart skip: avoid re-copying huge (>10MB) .cpk files already present with identical size */
            if (st.st_size > (off_t)(10 * 1024 * 1024) && spfl_ci_ends_with(e->d_name, ".cpk")) {
                struct stat dst_st;
                if (stat(dp, &dst_st) == 0 && S_ISREG(dst_st.st_mode) && dst_st.st_size == st.st_size) {
                    if (bytes_done) *bytes_done += (uint64_t)st.st_size;
                    continue;
                }
            }
            if (spfl_copy_file_chunked(sp, dp, bytes_done, bytes_total, title, cb, ctx, last_ms) != 0) {
                rc = -1;
                break;
            }
            if (copied_files) (*copied_files)++;
        }
    }
    closedir(d);
    return rc;
}

/* ---- Sider sider.ini Reader & Editor ---- */
static int sider_line_is_active(const char *ini, const char *needle)
{
    const char *p = ini;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        const char *s = p;
        while (len > 0 && (*s == ' ' || *s == '\t' || *s == '\r')) { s++; len--; }
        if (len > 0 && *s != ';' && *s != '#') {
            char line[512];
            size_t cl = len < sizeof(line) - 1 ? len : sizeof(line) - 1;
            memcpy(line, s, cl);
            line[cl] = 0;
            if (spfl_ci_strstr(line, needle)) return 1;
        }
        p = eol ? eol + 1 : p + strlen(p);
    }
    return 0;
}

static int spfl_find_sider_ini(const char *game_dir, char *out, size_t out_sz)
{
    if (!game_dir || !game_dir[0]) return -1;
    static const char *const rels[] = {
        "SiderAddons/sider.ini",
        "sider/sider.ini",
        "sider.ini",
        NULL
    };
    for (int i = 0; rels[i]; i++) {
        snprintf(out, out_sz, "%s/%s", game_dir, rels[i]);
        if (file_exists(out)) return 0;
    }
    snprintf(out, out_sz, "%s/SiderAddons/sider.ini", game_dir);
    return -1;
}

static int spfl_has_sider_dll(const char *game_dir)
{
    if (!game_dir || !game_dir[0]) return 0;
    char p[1024];
    static const char *const rels[] = {
        "SiderAddons/sider.dll",
        "sider/sider.dll",
        "sider.dll",
        NULL
    };
    for (int i = 0; rels[i]; i++) {
        snprintf(p, sizeof(p), "%s/%s", game_dir, rels[i]);
        if (file_exists(p)) return 1;
    }
    return 0;
}

static void sider_state_load(const char *game_dir, SpflSiderState *st)
{
    memset(st, 0, sizeof(*st));
    st->overlay = 1;
    st->stadiums = 1;
    st->scoreboards = 1;
    st->kits = 1;
    st->camera = 1;
    st->weather_nets = 1;
    if (!game_dir || !game_dir[0]) return;

    char path[1024];
    if (spfl_find_sider_ini(game_dir, path, sizeof(path)) != 0) return;
    size_t len = 0;
    uint8_t *buf = read_whole_file(path, 256 * 1024, &len);
    if (!buf) return;
    const char *ini = (const char *)buf;
    st->loaded       = 1;
    st->overlay      = sider_line_is_active(ini, "overlay.enabled = 1") || sider_line_is_active(ini, "overlay.enabled=1");
    st->stadiums     = sider_line_is_active(ini, "stadiums.lua");
    st->scoreboards  = sider_line_is_active(ini, "scoreboards.lua");
    st->kits         = sider_line_is_active(ini, "kits.lua");
    st->camera       = sider_line_is_active(ini, "camera.lua");
    st->weather_nets = sider_line_is_active(ini, "weather.lua") || sider_line_is_active(ini, "nets.lua");
    free(buf);
}

static int sider_state_save(const char *game_dir, const SpflSiderState *st)
{
    if (!game_dir || !game_dir[0]) return -1;
    char path[1024];
    if (spfl_find_sider_ini(game_dir, path, sizeof(path)) != 0) return -1;
    size_t len = 0;
    uint8_t *buf = read_whole_file(path, 256 * 1024, &len);
    if (!buf) return -1;

    size_t cap = len + 4096;
    char *out = malloc(cap);
    if (!out) { free(buf); return -1; }
    size_t olen = 0;

    const char *p = (const char *)buf;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        char line[512];
        size_t cl = llen < sizeof(line) - 1 ? llen : sizeof(line) - 1;
        memcpy(line, p, cl);
        line[cl] = 0;
        while (cl > 0 && line[cl - 1] == '\r') line[--cl] = 0;

        char *trim = line;
        while (*trim == ' ' || *trim == '\t') trim++;

        int want = -1;
        if (spfl_ci_strstr(trim, "overlay.enabled")) {
            snprintf(line, sizeof(line), "\toverlay.enabled = %d", st->overlay ? 1 : 0);
        } else {
            if (spfl_ci_strstr(trim, "stadiums.lua"))         want = st->stadiums;
            else if (spfl_ci_strstr(trim, "scoreboards.lua")) want = st->scoreboards;
            else if (spfl_ci_strstr(trim, "kits.lua"))        want = st->kits;
            else if (spfl_ci_strstr(trim, "camera.lua"))      want = st->camera;
            else if (spfl_ci_strstr(trim, "weather.lua") || spfl_ci_strstr(trim, "nets.lua"))
                want = st->weather_nets;

            if (want == 1 && *trim == ';') {
                memmove(trim, trim + 1, strlen(trim));
            } else if (want == 0 && *trim != ';' && *trim != 0) {
                size_t rem = strlen(trim);
                if ((size_t)(trim - line) + rem + 2 < sizeof(line)) {
                    memmove(trim + 1, trim, rem + 1);
                    *trim = ';';
                }
            }
        }

        size_t nl = strlen(line);
        if (olen + nl + 3 < cap) {
            memcpy(out + olen, line, nl);
            olen += nl;
            out[olen++] = '\r';
            out[olen++] = '\n';
        }
        p = eol ? eol + 1 : p + strlen(p);
    }

    int rc = write_whole_file(path, out, olen);
    free(out);
    free(buf);
    return rc;
}

/* Sync sider.ini for Online Mode:
 *   FL 27 (is_pes21 == 0):
 *     0 = Offline: FL_2027.exe, disable both NOBK & PESBUL livecpk/lua
 *     1 = NOBK:    FL_2027.exe, enable NOBK livecpk/lua, disable PESBUL
 *     2 = PESBUL:  FL_2027_Online.exe, enable PESBUL livecpk/lua, disable NOBK
 *   PES 21 (is_pes21 == 1):
 *     Always keep exe.name = "\\PES2021.exe" and auto-disable stadium server when online */
static void sider_sync_online_mode(const char *game_dir, int online_mode, int is_pes21)
{
    if (!game_dir || !game_dir[0]) return;
    char path[1024];
    if (spfl_find_sider_ini(game_dir, path, sizeof(path)) != 0) return;
    size_t len = 0;
    uint8_t *buf = read_whole_file(path, 256 * 1024, &len);
    if (!buf) return;

    int pesbul_on = (!is_pes21 && online_mode == 2);
    int nobk_on   = (!is_pes21 && online_mode == 1);
    size_t cap = len + 4096;
    char *out = malloc(cap);
    if (!out) { free(buf); return; }
    size_t olen = 0;
    int seen_lua = 0, seen_cpk = 0;

    const char *p = (const char *)buf;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        char line[512];
        size_t cl = llen < sizeof(line) - 1 ? llen : sizeof(line) - 1;
        memcpy(line, p, cl);
        line[cl] = 0;
        while (cl > 0 && line[cl - 1] == '\r') line[--cl] = 0;

        char *trim = line;
        while (*trim == ' ' || *trim == '\t') trim++;

        if (spfl_ci_strstr(trim, "exe.name")) {
            snprintf(line, sizeof(line), "\texe.name = \"%s\"",
                     is_pes21 ? "\\PES2021.exe"
                              : (pesbul_on ? "\\FL_2027_Online.exe" : "\\FL_2027.exe"));
        } else if (!is_pes21 && spfl_ci_strstr(trim, "FL27OnlineMenu.lua")) {
            seen_lua = 1;
            snprintf(line, sizeof(line), "%s\tlua.module = \"FL27OnlineMenu.lua\"",
                     pesbul_on ? "" : ";");
        } else if (!is_pes21 && spfl_ci_strstr(trim, "FL27_ONLINE_TEAMPLAY1")) {
            seen_cpk = 1;
            snprintf(line, sizeof(line), "%s\tcpk.root = \".\\livecpk\\FL27_ONLINE_TEAMPLAY1\"",
                     pesbul_on ? "" : ";");
        } else if (!is_pes21 && (spfl_ci_strstr(trim, "nobk_fl27") || spfl_ci_strstr(trim, "nobk_online.lua"))) {
            if (nobk_on && *trim == ';') {
                memmove(trim, trim + 1, strlen(trim));
            } else if (!nobk_on && *trim != ';' && *trim != 0) {
                size_t rem = strlen(trim);
                if ((size_t)(trim - line) + rem + 2 < sizeof(line)) {
                    memmove(trim + 1, trim, rem + 1);
                    *trim = ';';
                }
            }
        } else if (spfl_ci_strstr(trim, "common\\stadiums.lua")) {
            /* Stadium Server causes a black pitch in Online matches when opponent stadium ID mismatches;
             * auto-disable in Online modes (NOBK / PESBUL) and auto-restore in Offline mode. */
            int want_stadiums = (online_mode == 0);
            if (want_stadiums && *trim == ';') {
                memmove(trim, trim + 1, strlen(trim));
            } else if (!want_stadiums && *trim != ';' && *trim != 0) {
                size_t rem = strlen(trim);
                if ((size_t)(trim - line) + rem + 2 < sizeof(line)) {
                    memmove(trim + 1, trim, rem + 1);
                    *trim = ';';
                }
            }
        }

        size_t nl = strlen(line);
        if (olen + nl + 3 < cap) {
            memcpy(out + olen, line, nl);
            olen += nl;
            out[olen++] = '\r';
            out[olen++] = '\n';
        }
        p = eol ? eol + 1 : p + strlen(p);
    }

    if (pesbul_on) {
        if (!seen_cpk) {
            const char *add = "\tcpk.root = \".\\livecpk\\FL27_ONLINE_TEAMPLAY1\"\r\n";
            size_t al = strlen(add);
            if (olen + al < cap) { memcpy(out + olen, add, al); olen += al; }
        }
        if (!seen_lua) {
            const char *add = "\tlua.module = \"FL27OnlineMenu.lua\"\r\n";
            size_t al = strlen(add);
            if (olen + al < cap) { memcpy(out + olen, add, al); olen += al; }
        }
    }

    (void)write_whole_file(path, out, olen);
    free(out);
    free(buf);
}

/* Sync <game_dir>/sys.ini SteamID:
 *   pesbul_on == 1 -> persistent unique SteamID64 stored in <root>/pesbul_id.txt
 *   pesbul_on == 0 -> restore default SteamID=2027 for Offline & NOBK */
static void spfl_sync_sys_ini(const char *root, const char *game_dir, int pesbul_on)
{
    if (!root || !game_dir || !game_dir[0]) return;
    char id_str[64] = "2027";
    if (pesbul_on) {
        char id_path[1024];
        snprintf(id_path, sizeof(id_path), "%s/pesbul_id.txt", root);
        size_t id_len = 0;
        uint8_t *ibuf = read_whole_file(id_path, 128, &id_len);
        if (ibuf && id_len >= 6) {
            size_t n = 0;
            while (n < id_len && n < sizeof(id_str) - 1 && ibuf[n] >= '0' && ibuf[n] <= '9') {
                id_str[n] = (char)ibuf[n];
                n++;
            }
            id_str[n] = 0;
        }
        free(ibuf);
        if (strcmp(id_str, "2027") == 0 || strlen(id_str) < 6) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            uint64_t seed = ((uint64_t)ts.tv_sec * 1000003ull) ^ (uint64_t)ts.tv_nsec ^ ((uint64_t)getpid() << 20);
            seed ^= seed >> 17;
            seed *= 0xbf58476d1ce4e5b9ull;
            uint64_t uid = 0x464c000000000000ull | (seed & 0x0000ffffffffffffull);
            snprintf(id_str, sizeof(id_str), "%llu", (unsigned long long)uid);
            mkdirs(root);
            (void)write_whole_file(id_path, id_str, strlen(id_str));
        }
    }

    char ini_path[1024];
    snprintf(ini_path, sizeof(ini_path), "%s/sys.ini", game_dir);
    size_t len = 0;
    uint8_t *buf = read_whole_file(ini_path, 16384, &len);
    if (!buf) return;

    size_t cap = len + 256;
    char *out = malloc(cap);
    if (!out) { free(buf); return; }
    size_t olen = 0;
    const char *p = (const char *)buf;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        char line[256];
        size_t cl = llen < sizeof(line) - 1 ? llen : sizeof(line) - 1;
        memcpy(line, p, cl);
        line[cl] = 0;
        while (cl > 0 && line[cl - 1] == '\r') line[--cl] = 0;

        char *trim = line;
        while (*trim == ' ' || *trim == '\t') trim++;
        if (spfl_ci_strstr(trim, "SteamID") && strchr(trim, '=')) {
            snprintf(line, sizeof(line), "SteamID=%s", id_str);
        }
        size_t nl = strlen(line);
        if (olen + nl + 3 < cap) {
            memcpy(out + olen, line, nl);
            olen += nl;
            out[olen++] = '\r';
            out[olen++] = '\n';
        }
        p = eol ? eol + 1 : p + strlen(p);
    }
    (void)write_whole_file(ini_path, out, olen);
    free(out);
    free(buf);
}

/* Sync eFootball PES 2021 CPY.ini SteamID when PESBUL Online is enabled,
 * so each PS5 player gets a unique persistent SteamID64 instead of colliding on CPY's default ID. */
static void spfl_sync_cpy_ini(const char *root, const char *game_dir, int pesbul_on)
{
    if (!root || !game_dir || !game_dir[0] || !pesbul_on) return;
    char ini_path[1024];
    snprintf(ini_path, sizeof(ini_path), "%s/CPY.ini", game_dir);
    size_t len = 0;
    uint8_t *buf = read_whole_file(ini_path, 16384, &len);
    if (!buf) return;

    char id_str[64] = "";
    char id_path[1024];
    snprintf(id_path, sizeof(id_path), "%s/pesbul_pes21_id.txt", root);
    size_t id_len = 0;
    uint8_t *ibuf = read_whole_file(id_path, 128, &id_len);
    if (ibuf && id_len >= 10) {
        size_t n = 0;
        while (n < id_len && n < sizeof(id_str) - 1 && ibuf[n] >= '0' && ibuf[n] <= '9') {
            id_str[n] = (char)ibuf[n];
            n++;
        }
        id_str[n] = 0;
    }
    free(ibuf);
    if (strlen(id_str) < 10) {
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        uint64_t seed = ((uint64_t)ts.tv_sec * 1000003ull) ^ (uint64_t)ts.tv_nsec ^ ((uint64_t)getpid() << 20);
        seed ^= seed >> 17;
        seed *= 0xbf58476d1ce4e5b9ull;
        /* Standard SteamID64 range: 76561198000000000 + random 32-bit offset */
        uint64_t uid = 76561198000000000ull + (seed & 0x3fffffffull);
        snprintf(id_str, sizeof(id_str), "%llu", (unsigned long long)uid);
        mkdirs(root);
        (void)write_whole_file(id_path, id_str, strlen(id_str));
    }

    size_t cap = len + 256;
    char *out = malloc(cap);
    if (!out) { free(buf); return; }
    size_t olen = 0;
    const char *p = (const char *)buf;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t llen = eol ? (size_t)(eol - p) : strlen(p);
        char line[256];
        size_t cl = llen < sizeof(line) - 1 ? llen : sizeof(line) - 1;
        memcpy(line, p, cl);
        line[cl] = 0;
        while (cl > 0 && line[cl - 1] == '\r') line[--cl] = 0;

        char *trim = line;
        while (*trim == ' ' || *trim == '\t') trim++;
        if (spfl_ci_strstr(trim, "SteamID") && strchr(trim, '=')) {
            snprintf(line, sizeof(line), "SteamID=%s", id_str);
        }
        size_t nl = strlen(line);
        if (olen + nl + 3 < cap) {
            memcpy(out + olen, line, nl);
            olen += nl;
            out[olen++] = '\r';
            out[olen++] = '\n';
        }
        p = eol ? eol + 1 : p + strlen(p);
    }
    (void)write_whole_file(ini_path, out, olen);
    free(out);
    free(buf);
}

/* ---- Count installed Stadium Packs in SiderAddons/content/stadium-server ---- */
static int spfl_count_stadium_packs(const char *game_dir)
{
    if (!game_dir || !game_dir[0]) return 0;
    static const char *const rels[] = {
        "SiderAddons/content/stadium-server",
        "sider/content/stadium-server",
        "content/stadium-server",
        NULL
    };
    for (int i = 0; rels[i]; i++) {
        char sdir[1024];
        snprintf(sdir, sizeof(sdir), "%s/%s", game_dir, rels[i]);
        DIR *d = opendir(sdir);
        if (!d) continue;
        int count = 0;
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            if (e->d_name[0] == '.') continue;
            char p[1024];
            snprintf(p, sizeof(p), "%s/%s", sdir, e->d_name);
            if (spfl_is_dir(p)) count++;
        }
        closedir(d);
        return count;
    }
    return 0;
}

/* ---- USB Path Helper ---- */
static int find_usb_root(char *out, size_t sz)
{
    const char *usbs[] = { "/mnt/usb0", "/mnt/usb1", NULL };
    for (int i = 0; usbs[i]; i++) {
        if (spfl_is_dir(usbs[i])) {
            snprintf(out, sz, "%s", usbs[i]);
            return 0;
        }
    }
    out[0] = 0;
    return -1;
}

/* ---- Action 1: Backup Saves to USB (per-game: SPFL27_BACKUP vs PES21_BACKUP) ---- */
static int tool_backup_saves(const char *root, int is_pes21, char *msg, size_t msg_sz, SpflProgressFn cb, void *ctx)
{
    char usb[256], src_dir[1024], dst_root[1024], dst_sub[1024];
    if (find_usb_root(usb, sizeof(usb)) != 0) {
        snprintf(msg, msg_sz, "No USB drive connected");
        return -1;
    }
    const char *bname = is_pes21 ? "PES21_BACKUP" : "SPFL27_BACKUP";
    const char *sub   = is_pes21 ? "KONAMI"       : "SPGAME";
    snprintf(src_dir, sizeof(src_dir),
             "%s/prefixes/spfl27/drive_c/users/prospero/Documents/%s", root, sub);
    snprintf(dst_root, sizeof(dst_root), "%s/%s", usb, bname);
    snprintf(dst_sub,  sizeof(dst_sub),  "%s/%s", dst_root, sub);

    uint64_t total = spfl_dir_bytes(src_dir, NULL);
    if (total == 0) {
        snprintf(msg, msg_sz, "No %s saves found to back up yet", is_pes21 ? "PES 2021" : "FL 27");
        return -1;
    }
    uint64_t done = 0, last_ms = 0;
    int files = 0;
    const char *title = is_pes21 ? "Backing up PES 2021 Saves to USB..." : "Backing up FL 27 Saves to USB...";
    if (cb) cb(title, "Copying...", 0.05f, ctx);
    spfl_copy_tree(src_dir, dst_sub, &done, total, title, cb, ctx, &last_ms, &files);
    snprintf(msg, msg_sz, "Backed up %d %s save files to %s/%s",
             files, is_pes21 ? "PES 2021" : "FL 27", usb, bname);
    return 0;
}

/* ---- Action 2: Restore Saves from USB (per-game: SPFL27_BACKUP vs PES21_BACKUP) ---- */
static int tool_restore_saves(const char *root, int is_pes21, char *msg, size_t msg_sz, SpflProgressFn cb, void *ctx)
{
    char usb[256], src_sub[1024], dst_sub[1024];
    if (find_usb_root(usb, sizeof(usb)) != 0) {
        snprintf(msg, msg_sz, "No USB drive connected");
        return -1;
    }
    const char *bname = is_pes21 ? "PES21_BACKUP" : "SPFL27_BACKUP";
    const char *sub   = is_pes21 ? "KONAMI"       : "SPGAME";
    snprintf(src_sub, sizeof(src_sub), "%s/%s/%s", usb, bname, sub);
    if (!spfl_is_dir(src_sub)) {
        snprintf(msg, msg_sz, "No backup found at %s/%s", usb, bname);
        return -1;
    }
    snprintf(dst_sub, sizeof(dst_sub),
             "%s/prefixes/spfl27/drive_c/users/prospero/Documents/%s", root, sub);
    uint64_t total = spfl_dir_bytes(src_sub, NULL);
    uint64_t done = 0, last_ms = 0;
    int files = 0;
    const char *title = is_pes21 ? "Restoring PES 2021 Saves from USB..." : "Restoring FL 27 Saves from USB...";
    if (cb) cb(title, "Copying...", 0.05f, ctx);
    spfl_copy_tree(src_sub, dst_sub, &done, total, title, cb, ctx, &last_ms, &files);
    snprintf(msg, msg_sz, "Restored %d %s save files from USB", files, is_pes21 ? "PES 2021" : "FL 27");
    return 0;
}

/* ---- Action 3: Install Option File (EDIT00000000) & CPK Patches from USB ---- */
static int tool_install_patches(const char *root, int is_pes21, const char *game_dir, char *msg, size_t msg_sz,
                                SpflProgressFn cb, void *ctx)
{
    char usb[256], pdir[1024];
    if (find_usb_root(usb, sizeof(usb)) != 0) {
        snprintf(msg, msg_sz, "No USB drive connected");
        return -1;
    }
    if (!game_dir || !game_dir[0]) {
        snprintf(msg, msg_sz, "Game folder not found");
        return -1;
    }
    const char *pname = is_pes21 ? "PES21_PATCHES" : "SPFL27_PATCHES";
    snprintf(pdir, sizeof(pdir), "%s/%s", usb, pname);
    if (!spfl_is_dir(pdir)) {
        snprintf(msg, msg_sz, "Put EDIT00000000, WEPES, .cpk or Sider in %s/%s", usb, pname);
        return -1;
    }

    uint64_t total = spfl_dir_bytes(pdir, NULL);
    uint64_t done = 0, last_ms = 0;
    int cpks = 0, edits = 0, mod_files = 0;

    DIR *d = opendir(pdir);
    if (!d) return -1;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') continue;
        char sp[1024], dp[1024];
        snprintf(sp, sizeof(sp), "%s/%s", pdir, e->d_name);
        if (spfl_ci_eq(e->d_name, "EDIT00000000")) {
            char save_dir[1024], bak[1024];
            if (is_pes21) {
                snprintf(save_dir, sizeof(save_dir),
                         "%s/prefixes/spfl27/drive_c/users/prospero/Documents/KONAMI/eFootball PES 2021 SEASON UPDATE/save",
                         root);
            } else {
                snprintf(save_dir, sizeof(save_dir),
                         "%s/prefixes/spfl27/drive_c/users/prospero/Documents/SPGAME/Football Life/2027/save",
                         root);
            }
            mkdirs(save_dir);
            snprintf(dp, sizeof(dp), "%s/EDIT00000000", save_dir);
            snprintf(bak, sizeof(bak), "%s/EDIT00000000.bak", save_dir);
            if (file_exists(dp)) (void)rename(dp, bak);
            if (cb) cb("Installing Option File...", "EDIT00000000", 0.2f, ctx);
            if (spfl_copy_file_chunked(sp, dp, &done, total, "Installing Patches...", cb, ctx, &last_ms) == 0)
                edits++;
        } else if (spfl_ci_ends_with(e->d_name, ".cpk") && !spfl_ci_eq(e->d_name, "dt18_all.cpk")) {
            char dl_dir[1024];
            snprintf(dl_dir, sizeof(dl_dir), "%s/download", game_dir);
            mkdirs(dl_dir);
            snprintf(dp, sizeof(dp), "%s/%s", dl_dir, e->d_name);
            if (cb) cb("Installing CPK Patches...", e->d_name, total ? (float)done / (float)total : 0.5f, ctx);
            if (spfl_copy_file_chunked(sp, dp, &done, total, "Installing CPK Patches...", cb, ctx, &last_ms) == 0)
                cpks++;
        } else if ((spfl_ci_eq(e->d_name, "SiderAddons") || spfl_ci_eq(e->d_name, "sider")) && spfl_is_dir(sp)) {
            snprintf(dp, sizeof(dp), "%s/%s", game_dir, e->d_name);
            if (cb) cb("Installing Sider Mods...", e->d_name, total ? (float)done / (float)total : 0.5f, ctx);
            spfl_copy_tree(sp, dp, &done, total, "Installing Sider Mods...", cb, ctx, &last_ms, &mod_files);
        } else if (spfl_ci_eq(e->d_name, "WEPES") && spfl_is_dir(sp)) {
            if (is_pes21) {
                snprintf(dp, sizeof(dp),
                         "%s/prefixes/spfl27/drive_c/users/prospero/Documents/KONAMI/eFootball PES 2021 SEASON UPDATE/WEPES",
                         root);
            } else {
                snprintf(dp, sizeof(dp),
                         "%s/prefixes/spfl27/drive_c/users/prospero/Documents/SPGAME/Football Life/WEPES",
                         root);
            }
            if (cb) cb("Installing WEPES Imports...", "WEPES/", total ? (float)done / (float)total : 0.5f, ctx);
            spfl_copy_tree(sp, dp, &done, total, "Installing WEPES Imports...", cb, ctx, &last_ms, &mod_files);
        } else if ((spfl_ci_eq(e->d_name, "NOBK-FL27-Online") || spfl_ci_eq(e->d_name, "NOBK-PES21-Online")) && spfl_is_dir(sp)) {
            if (cb) cb("Installing NOBK Online...", e->d_name, total ? (float)done / (float)total : 0.5f, ctx);
            spfl_copy_tree(sp, game_dir, &done, total, "Installing NOBK Online...", cb, ctx, &last_ms, &mod_files);
        } else if (spfl_ci_eq(e->d_name, "online_mod") && spfl_is_dir(sp)) {
            snprintf(dp, sizeof(dp), "%s/online_mod", game_dir);
            if (cb) cb("Installing NOBK Online...", "online_mod/", total ? (float)done / (float)total : 0.5f, ctx);
            spfl_copy_tree(sp, dp, &done, total, "Installing NOBK Online...", cb, ctx, &last_ms, &mod_files);
        } else if (spfl_ci_eq(e->d_name, "dinput8.dll")) {
            snprintf(dp, sizeof(dp), "%s/dinput8.dll", game_dir);
            if (cb) cb("Installing NOBK Online...", "dinput8.dll", total ? (float)done / (float)total : 0.5f, ctx);
            if (spfl_copy_file_chunked(sp, dp, &done, total, "Installing NOBK Online...", cb, ctx, &last_ms) == 0)
                mod_files++;
        } else if (!is_pes21 && (spfl_ci_eq(e->d_name, "FL_2027_Online.exe") ||
                                 spfl_ci_eq(e->d_name, "FL_2027.exe"))) {
            snprintf(dp, sizeof(dp), "%s/%s", game_dir, e->d_name);
            if (cb) cb("Installing FL 27 Update...", e->d_name, total ? (float)done / (float)total : 0.5f, ctx);
            if (spfl_copy_file_chunked(sp, dp, &done, total, "Installing FL 27 Update...", cb, ctx, &last_ms) == 0)
                mod_files++;
        } else if (spfl_ci_eq(e->d_name, "download") && spfl_is_dir(sp)) {
            snprintf(dp, sizeof(dp), "%s/download", game_dir);
            if (cb) cb("Installing Data Packs...", "download/", total ? (float)done / (float)total : 0.5f, ctx);
            spfl_copy_tree(sp, dp, &done, total, "Installing Data Packs...", cb, ctx, &last_ms, &mod_files);
        } else if (spfl_ci_eq(e->d_name, "Data") && spfl_is_dir(sp)) {
            snprintf(dp, sizeof(dp), "%s/Data", game_dir);
            if (cb) cb("Installing Game Data...", "Data/", total ? (float)done / (float)total : 0.5f, ctx);
            spfl_copy_tree(sp, dp, &done, total, "Installing Game Data...", cb, ctx, &last_ms, &mod_files);
        } else if (spfl_ci_eq(e->d_name, "DpFileList.bin")) {
            char dl_dir[1024];
            snprintf(dl_dir, sizeof(dl_dir), "%s/download", game_dir);
            mkdirs(dl_dir);
            snprintf(dp, sizeof(dp), "%s/DpFileList.bin", dl_dir);
            if (cb) cb("Installing Data Packs...", "DpFileList.bin", total ? (float)done / (float)total : 0.5f, ctx);
            if (spfl_copy_file_chunked(sp, dp, &done, total, "Installing Data Packs...", cb, ctx, &last_ms) == 0)
                mod_files++;
        } else if (is_pes21 && (spfl_ci_eq(e->d_name, "PES2021.exe") ||
                                spfl_ci_eq(e->d_name, "steam_api64.dll") ||
                                spfl_ci_eq(e->d_name, "steamclient64.dll") ||
                                spfl_ci_eq(e->d_name, "sdkencryptedappticket64.dll"))) {
            snprintf(dp, sizeof(dp), "%s/%s", game_dir, e->d_name);
            if (cb) cb("Installing PES 2021 Update...", e->d_name, total ? (float)done / (float)total : 0.5f, ctx);
            if (spfl_copy_file_chunked(sp, dp, &done, total, "Installing PES 2021 Update...", cb, ctx, &last_ms) == 0)
                mod_files++;
        }
    }
    closedir(d);
    if (!edits && !cpks && !mod_files) {
        snprintf(msg, msg_sz, "No EDIT00000000, .cpk, Sider, WEPES or NOBK in %s", pname);
        return -1;
    }
    snprintf(msg, msg_sz, "Installed: %d Edit, %d CPK, %d Mod/Online file(s)", edits, cpks, mod_files);
    return 0;
}

/* ---- Action 4: Gameplay Switcher (dt18_all.cpk) ---- */
static int tool_switch_gameplay(int is_pes21, const char *game_dir, char *msg, size_t msg_sz)
{
    if (!game_dir || !game_dir[0]) {
        snprintf(msg, msg_sz, "Game folder not found");
        return -1;
    }
    const char *pname = is_pes21 ? "PES21_PATCHES" : "SPFL27_PATCHES";
    char cur[1024], orig[1024], custom[1024], usb[256], usb_gp[1024];
    snprintf(cur, sizeof(cur), "%s/Data/dt18_all.cpk", game_dir);
    snprintf(orig, sizeof(orig), "%s/Data/dt18_all.cpk.orig", game_dir);
    snprintf(custom, sizeof(custom), "%s/Data/dt18_all.cpk.custom", game_dir);

    /* First import custom dt18_all.cpk from USB if provided */
    if (find_usb_root(usb, sizeof(usb)) == 0) {
        snprintf(usb_gp, sizeof(usb_gp), "%s/%s/dt18_all.cpk", usb, pname);
        if (file_exists(usb_gp)) {
            uint64_t dummy = 0;
            if (!file_exists(orig) && file_exists(cur))
                spfl_copy_file_chunked(cur, orig, &dummy, 0, NULL, NULL, NULL, NULL);
            if (spfl_copy_file_chunked(usb_gp, custom, &dummy, 0, NULL, NULL, NULL, NULL) == 0 &&
                spfl_copy_file_chunked(custom, cur, &dummy, 0, NULL, NULL, NULL, NULL) == 0) {
                snprintf(msg, msg_sz, "Gameplay switched to Custom (imported from USB)");
                return 0;
            }
        }
    }

    if (file_exists(orig) && file_exists(custom)) {
        struct stat st_cur, st_orig;
        if (stat(cur, &st_cur) == 0 && stat(orig, &st_orig) == 0) {
            uint64_t dummy = 0;
            if (st_cur.st_size == st_orig.st_size) {
                spfl_copy_file_chunked(custom, cur, &dummy, 0, NULL, NULL, NULL, NULL);
                snprintf(msg, msg_sz, "Gameplay switched to Custom (dt18_all.cpk)");
            } else {
                spfl_copy_file_chunked(orig, cur, &dummy, 0, NULL, NULL, NULL, NULL);
                snprintf(msg, msg_sz, "Gameplay switched to %s Default", is_pes21 ? "PES 2021" : "FL 27");
            }
            return 0;
        }
    }
    snprintf(msg, msg_sz, "Place custom dt18_all.cpk in USB:/%s", pname);
    return -1;
}

/* ---- Action 5: Copy Game from USB to Internal SSD (/data/spfl27/game) ---- */
static int tool_copy_to_ssd(const char *root, int is_pes21, char *game_dir, size_t game_dir_sz,
                            char *msg, size_t msg_sz, SpflProgressFn cb, void *ctx)
{
    char usb[256], src[1024], src_exe[1024], dst[1024];
    if (find_usb_root(usb, sizeof(usb)) != 0) {
        snprintf(msg, msg_sz, "No USB drive connected");
        return -1;
    }
    src[0] = 0;
    if (is_pes21) {
        static const char *const pes_folders[] = {
            "eFootball PES 2021",
            "eFootball PES 2021 SEASON UPDATE",
            "PES 2021",
            "PES2021",
            NULL
        };
        for (int i = 0; pes_folders[i]; i++) {
            snprintf(src, sizeof(src), "%s/%s", usb, pes_folders[i]);
            snprintf(src_exe, sizeof(src_exe), "%s/PES2021.exe", src);
            if (file_exists(src_exe)) break;
            src[0] = 0;
        }
        if (!src[0]) {
            snprintf(msg, msg_sz, "PES2021.exe not found on %s (put in \"eFootball PES 2021\")", usb);
            return -1;
        }
        snprintf(dst, sizeof(dst), "%s/game/eFootball PES 2021", root);
    } else {
        snprintf(src, sizeof(src), "%s/SP Football Life 2027", usb);
        snprintf(src_exe, sizeof(src_exe), "%s/FL_2027.exe", src);
        if (!file_exists(src_exe)) {
            snprintf(msg, msg_sz, "FL_2027.exe not found on %s", usb);
            return -1;
        }
        snprintf(dst, sizeof(dst), "%s/game/SP Football Life 2027", root);
    }
    if (cb) cb(is_pes21 ? "Scanning USB PES 2021 Folder..." : "Scanning USB FL 27 Folder...",
               "Counting files...", 0.02f, ctx);
    int total_files = 0;
    uint64_t total_bytes = spfl_dir_bytes(src, &total_files);
    if (total_bytes == 0) {
        snprintf(msg, msg_sz, "USB game folder appears empty");
        return -1;
    }
    uint64_t done = 0, last_ms = 0;
    int copied = 0;
    spfl_copy_begin_session(1);
    int crc = spfl_copy_tree(src, dst, &done, total_bytes,
                             is_pes21 ? "Copying PES 2021 to Internal SSD..." : "Copying FL 27 to Internal SSD...",
                             cb, ctx, &last_ms, &copied);
    spfl_copy_end_session();
    if (crc != 0) {
        snprintf(msg, msg_sz, "Copy failed (check free space on /data)");
        return -1;
    }
    snprintf(game_dir, game_dir_sz, "%s", dst);
    snprintf(msg, msg_sz, "Copied %s (%d files, %.1f GB) to Internal SSD!",
             is_pes21 ? "PES 2021" : "FL 27", copied,
             (double)done / (1024.0 * 1024.0 * 1024.0));
    return 0;
}

#endif /* SPFL27_TOOLS_H */
