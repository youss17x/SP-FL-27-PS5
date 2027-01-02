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
#include "spfl27_stadium_db.h"

static int spfl_auto_map_stadiums(const char *game_dir);
static int spfl_auto_mount_livecpk(const char *game_dir);
static const char *spfl_find_ci(const char *hay, const char *needle);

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
    st->stadiums     = sider_line_is_active(ini, "stadiums.lua") || sider_line_is_active(ini, "StadiumServer.lua");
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
    int seen_overlay = 0;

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
            seen_overlay = 1;
            snprintf(line, sizeof(line), "\toverlay.enabled = %d", st->overlay ? 1 : 0);
        } else {
            if (spfl_ci_strstr(trim, "stadiums.lua") || spfl_ci_strstr(trim, "StadiumServer.lua"))
                want = st->stadiums;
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

    if (!seen_overlay) {
        int n = snprintf(out + olen, cap - olen, "\toverlay.enabled = %d\r\n", st->overlay ? 1 : 0);
        if (n > 0 && (size_t)n < cap - olen) olen += (size_t)n;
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
    const char *want_exe = is_pes21 ? "\\PES2021.exe"
                                    : (pesbul_on ? "\\FL_2027_Online.exe" : "\\FL_2027.exe");

    /* Pre-scan to see if [sider] header or exe.name is missing (if either is
     * missing, sider.dll ignores the ini or unloads immediately on FL_2027.exe). */
    int has_sider_hdr = 0, has_exe_name = 0;
    {
        const char *sp = (const char *)buf;
        while (*sp) {
            const char *seol = strchr(sp, '\n');
            size_t slen = seol ? (size_t)(seol - sp) : strlen(sp);
            char sline[256];
            size_t scl = slen < sizeof(sline) - 1 ? slen : sizeof(sline) - 1;
            memcpy(sline, sp, scl);
            sline[scl] = 0;
            while (scl > 0 && (sline[scl - 1] == '\r' || sline[scl - 1] == ' ' || sline[scl - 1] == '\t'))
                sline[--scl] = 0;
            char *st = sline;
            while (*st == ' ' || *st == '\t') st++;
            if (spfl_ci_strstr(st, "[sider]") == st) has_sider_hdr = 1;
            if (*st != ';' && spfl_ci_strstr(st, "exe.name")) has_exe_name = 1;
            sp = seol ? seol + 1 : sp + strlen(sp);
        }
    }

    size_t cap = len + 4096;
    char *out = malloc(cap);
    if (!out) { free(buf); return; }
    size_t olen = 0;
    int seen_lua = 0, seen_cpk = 0, inserted_exe = has_exe_name;

    if (!has_sider_hdr) {
        int n = snprintf(out + olen, cap - olen, "[sider]\r\n");
        if (n > 0 && (size_t)n < cap - olen) olen += (size_t)n;
        if (!inserted_exe) {
            n = snprintf(out + olen, cap - olen, "\texe.name = \"%s\"\r\n", want_exe);
            if (n > 0 && (size_t)n < cap - olen) olen += (size_t)n;
            inserted_exe = 1;
        }
    }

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

        int is_sider_hdr_line = (spfl_ci_strstr(trim, "[sider]") == trim);
        if (spfl_ci_strstr(trim, "exe.name")) {
            snprintf(line, sizeof(line), "\texe.name = \"%s\"", want_exe);
            inserted_exe = 1;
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
        } else if (spfl_ci_strstr(trim, "common\\stadiums.lua") || spfl_ci_strstr(trim, "StadiumServer.lua")) {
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
        if (is_sider_hdr_line && !inserted_exe) {
            int n = snprintf(out + olen, cap - olen, "\texe.name = \"%s\"\r\n", want_exe);
            if (n > 0 && (size_t)n < cap - olen) olen += (size_t)n;
            inserted_exe = 1;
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
    if (online_mode == 0) {
        (void)spfl_auto_map_stadiums(game_dir);
        (void)spfl_auto_mount_livecpk(game_dir);
    } else {
        /* Still disable Sider's LT/RT module-switch hijack in Online modes so L2/R2 work cleanly */
        size_t sz2 = 0;
        char *b2 = (char *)read_whole_file(path, 1024 * 1024, &sz2);
        if (b2 && !spfl_find_ci(b2, "gamepad.overlay.next-module")) {
            const char *gp_fix = "\r\ngamepad.overlay.next-module = \"\"\r\ngamepad.overlay.prev-module = \"\"\r\n";
            size_t gl = strlen(gp_fix);
            char *o2 = (char *)malloc(sz2 + gl + 4);
            if (o2) {
                memcpy(o2, b2, sz2);
                memcpy(o2 + sz2, gp_fix, gl);
                (void)write_whole_file(path, o2, sz2 + gl);
                free(o2);
            }
        }
        free(b2);
    }
}

static const char *spfl_find_ci(const char *hay, const char *needle)
{
    size_t nl = strlen(needle);
    if (nl == 0) return hay;
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < nl && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return hay;
    }
    return NULL;
}

/* Auto-mount any custom livecpk mod folders dropped into SiderAddons/livecpk/
 * (e.g. Adboards, Chants, Turf, Atmosphere) by adding `cpk.root = ".\livecpk\<Name>"`
 * to sider.ini if not already present. Never touches stock SmokePatch roots. */
static int spfl_auto_mount_livecpk(const char *game_dir)
{
    if (!game_dir || !game_dir[0]) return 0;
    char ini[1024];
    if (spfl_find_sider_ini(game_dir, ini, sizeof(ini)) != 0) return 0;

    char sdir[1024];
    snprintf(sdir, sizeof(sdir), "%s", ini);
    char *sl = strrchr(sdir, '/');
    if (!sl) return 0;
    *sl = 0;

    char ldir[1088];
    snprintf(ldir, sizeof(ldir), "%s/livecpk", sdir);
    char mods[32][128];
    int nmods = 0;
    DIR *d = opendir(ldir);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL && nmods < 32) {
            const char *n = ent->d_name;
            if (n[0] == '.') continue;
            if (spfl_ci_eq(n, "root") || spfl_ci_eq(n, "nobk_fl27") ||
                spfl_ci_eq(n, "FL27_ONLINE_TEAMPLAY1")) continue;
            char full[1280];
            snprintf(full, sizeof(full), "%s/%s", ldir, n);
            struct stat st;
            if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) {
                snprintf(mods[nmods++], 128, "%s", n);
            }
        }
        closedir(d);
    }

    size_t sz = 0;
    char *buf = (char *)read_whole_file(ini, 1024 * 1024, &sz);
    if (!buf) return 0;

    char add_block[8192];
    size_t ab_len = 0;
    int added = 0;
    for (int i = 0; i < nmods; i++) {
        char needle[192];
        snprintf(needle, sizeof(needle), "livecpk\\%s\"", mods[i]);
        char needle2[192];
        snprintf(needle2, sizeof(needle2), "livecpk/%s\"", mods[i]);
        if (spfl_find_ci(buf, needle) || spfl_find_ci(buf, needle2)) continue;
        int w = snprintf(add_block + ab_len, sizeof(add_block) - ab_len,
                         "cpk.root = \".\\livecpk\\%s\"\r\n", mods[i]);
        if (w > 0 && ab_len + (size_t)w < sizeof(add_block)) {
            ab_len += (size_t)w;
            added++;
        }
    }

    /* Also auto-register known community Lua modules if present in SiderAddons/modules/ */
    static const struct { const char *name; int def_on; } k_comm_lua[] = {
        { "Fox_Core.lua",                1 },
        { "Fox_FreeHeart.lua",           1 },
        { "Fox_Movement.lua",            1 },
        { "Fox_BallPhysics.lua",         1 },
        { "Fox_Control.lua",             1 },
        { "camera_dinamica.lua",         1 },
        { "TouchlineRealismMarket.lua",  1 },
        { "kit_slots.lua",               1 },
        { "UnlockCam.lua",               1 },
        { "awaygoals.lua",               0 },
        { "ShotControlMod.lua",          0 },
        { "CalcioM_FootballAI.lua",      0 },
        { "CalcioM_MovementControl.lua", 0 },
        { "calciom_pass_schuss.lua",     0 },
        { NULL,                          0 }
    };
    char lua_block[3072];
    size_t lb_len = 0;
    int lua_added = 0;
    for (int i = 0; k_comm_lua[i].name; i++) {
        char lp[1280];
        snprintf(lp, sizeof(lp), "%s/modules/%s", sdir, k_comm_lua[i].name);
        struct stat lst;
        if (stat(lp, &lst) != 0 || !S_ISREG(lst.st_mode)) continue;
        if (spfl_find_ci(buf, k_comm_lua[i].name)) continue;
        int w = snprintf(lua_block + lb_len, sizeof(lua_block) - lb_len,
                         "%slua.module = \"%s\"\r\n",
                         k_comm_lua[i].def_on ? "" : ";", k_comm_lua[i].name);
        if (w > 0 && lb_len + (size_t)w < sizeof(lua_block)) {
            lb_len += (size_t)w;
            lua_added++;
        }
    }
    /* Auto-enable Optimized Realism 3.5.4 (PS5 Edition) if installed from NextPort Store */
    int need_luajit_ext = 0;
    {
        char or_lua[1280];
        snprintf(or_lua, sizeof(or_lua), "%s/modules/OptimizedRealism/OptimizedRealism.lua", sdir);
        struct stat or_st;
        if (stat(or_lua, &or_st) == 0 && S_ISREG(or_st.st_mode)) {
            if (!spfl_find_ci(buf, "OptimizedRealism.lua")) {
                int w = snprintf(lua_block + lb_len, sizeof(lua_block) - lb_len,
                                 "lua.module = \"OptimizedRealism\\OptimizedRealism.lua\"\r\n");
                if (w > 0 && lb_len + (size_t)w < sizeof(lua_block)) {
                    lb_len += (size_t)w;
                    lua_added++;
                }
            }
            if (!spfl_find_ci(buf, "luajit.ext.enabled = 1")) {
                need_luajit_ext = 1;
            }
        }
    }
    int need_gp_fix = !spfl_find_ci(buf, "gamepad.overlay.next-module");
    if (added == 0 && lua_added == 0 && !need_gp_fix && !need_luajit_ext) { free(buf); return 0; }

    size_t cap = sz + ab_len + lb_len + 256;
    char *out = (char *)malloc(cap);
    if (!out) { free(buf); return 0; }

    size_t olen = 0;
    const char *anchor = (ab_len > 0) ? spfl_find_ci(buf, "livecpk\\root\"") : NULL;
    if (anchor) {
        const char *eol = strchr(anchor, '\n');
        size_t pos = eol ? (size_t)(eol - buf + 1) : sz;
        memcpy(out, buf, pos);
        olen = pos;
        memcpy(out + olen, add_block, ab_len);
        olen += ab_len;
        memcpy(out + olen, buf + pos, sz - pos);
        olen += (sz - pos);
    } else {
        memcpy(out, buf, sz);
        olen = sz;
        if (ab_len > 0) {
            if (olen > 0 && out[olen - 1] != '\n') { out[olen++] = '\r'; out[olen++] = '\n'; }
            memcpy(out + olen, add_block, ab_len);
            olen += ab_len;
        }
    }
    if (lb_len > 0) {
        if (olen > 0 && out[olen - 1] != '\n') { out[olen++] = '\r'; out[olen++] = '\n'; }
        memcpy(out + olen, lua_block, lb_len);
        olen += lb_len;
    }
    if (need_luajit_ext) {
        const char *lj_fix = "\r\nluajit.ext.enabled = 1\r\n";
        size_t ll = strlen(lj_fix);
        if (olen + ll < cap) { memcpy(out + olen, lj_fix, ll); olen += ll; }
    }
    /* Disable Sider's default LT/RT (L2/R2) module-switch hijack so our PS5 DualSense
     * bridge has clean, conflict-free L1/R1 (modules) and L2/R2 (-/+ camera zoom). */
    if (!spfl_find_ci(buf, "gamepad.overlay.next-module")) {
        const char *gp_fix = "\r\ngamepad.overlay.next-module = \"\"\r\ngamepad.overlay.prev-module = \"\"\r\n";
        size_t gl = strlen(gp_fix);
        if (olen + gl < cap) { memcpy(out + olen, gp_fix, gl); olen += gl; }
    }
    (void)write_whole_file(ini, out, olen);
    free(out);
    free(buf);
    return added + lua_added;
}

/* Auto-quarantine conflicting PC graphics hook DLLs (ReShade / RenoDX / external DXGI/D3D11)
 * in the game folder that override Wine-PS5's DXVK and cause 14 FPS lock (Issue #20).
 * Non-destructive: renames to <name>.disabled_ps5. Never touches dinput8.dll or xinput1_3.dll. */
static void spfl_quarantine_conflict_dlls(const char *game_dir)
{
    if (!game_dir || !game_dir[0]) return;
    static const char *const bad_dlls[] = {
        "dxgi.dll", "d3d11.dll", "d3d10.dll", "d3d10_1.dll", "d3d9.dll",
        "reshade.dll", "reshade64.dll", "reshade32.dll",
        "nvapi64.dll", "specialk64.dll", "vkbasalt.dll",
        NULL
    };
    DIR *d = opendir(game_dir);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        for (int i = 0; bad_dlls[i]; i++) {
            if (spfl_ci_eq(ent->d_name, bad_dlls[i])) {
                char src[1088], dst[1120];
                snprintf(src, sizeof(src), "%s/%s", game_dir, ent->d_name);
                snprintf(dst, sizeof(dst), "%s/%s.disabled_ps5", game_dir, ent->d_name);
                (void)rename(src, dst);
                break;
            }
        }
    }
    closedir(d);
}

/* Auto-heal missing optional CPK placeholders listed in download/spFileList.bin or DpFileList.bin
 * (e.g. 01_smkdb_fa1..A.cpk when the 37 GB Facepack is not installed).
 * Fox Engine aborts loading subsequent CPKs (SMK_Addcontrol.cpk, SMK_Addtheme.cpk, SMK_AddLUT.cpk)
 * if an earlier listed CPK is missing; cloning SmokePatch's 6 KB empty dummy CPK restores PS5
 * DualSense icons and full FL27 Switcher functionality while never touching existing CPKs. */
static void spfl_ensure_download_placeholders(const char *game_dir)
{
    if (!game_dir || !game_dir[0]) return;
    char dl_dir[1024];
    snprintf(dl_dir, sizeof(dl_dir), "%s/download", game_dir);
    if (!spfl_is_dir(dl_dir)) return;

    static const char *const dummy_cands[] = {
        "SMK_Extra1.cpk", "SMK_Extra2.cpk", "SMK_Extra3.cpk",
        "SMK_Addlockdown.cpk", "SMK_Addreplay.cpk", NULL
    };
    uint8_t *dummy = NULL;
    size_t dummy_sz = 0;
    for (int i = 0; dummy_cands[i]; i++) {
        char p[1088];
        snprintf(p, sizeof(p), "%s/%s", dl_dir, dummy_cands[i]);
        struct stat st;
        if (stat(p, &st) == 0 && st.st_size >= 2048 && st.st_size <= 16384) {
            dummy = read_whole_file(p, 16384, &dummy_sz);
            if (dummy && dummy_sz >= 2048 && memcmp(dummy, "CPK ", 4) == 0) break;
            free(dummy);
            dummy = NULL;
            dummy_sz = 0;
        }
    }
    if (!dummy) return;

    static const char *const lists[2] = { "spFileList.bin", "DpFileList.bin" };
    for (int li = 0; li < 2; li++) {
        char lp[1088];
        snprintf(lp, sizeof(lp), "%s/%s", dl_dir, lists[li]);
        size_t lsz = 0;
        uint8_t *lbuf = read_whole_file(lp, 16384, &lsz);
        if (!lbuf || lsz < 56) { free(lbuf); continue; }
        uint32_t cnt = 0;
        memcpy(&cnt, lbuf + 4, 4);
        if (cnt > 64) cnt = 64;
        for (uint32_t i = 0; i < cnt && 8 + (size_t)(i + 1) * 48 <= lsz; i++) {
            char cname[36];
            memcpy(cname, lbuf + 8 + (size_t)i * 48 + 8, 35);
            cname[35] = 0;
            if (!cname[0] || !spfl_ci_ends_with(cname, ".cpk")) continue;
            if (strchr(cname, '/') || strchr(cname, '\\') || strstr(cname, "..")) continue;
            char cp[1120];
            snprintf(cp, sizeof(cp), "%s/%s", dl_dir, cname);
            if (access(cp, F_OK) != 0) {
                (void)write_whole_file(cp, dummy, dummy_sz);
            }
        }
        free(lbuf);
    }
    free(dummy);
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

/* ---- Count installed Stadium Packs in content/stadiums or content/stadium-server ---- */
static int spfl_count_stadium_packs(const char *game_dir)
{
    if (!game_dir || !game_dir[0]) return 0;
    static const char *const rels[] = {
        "SiderAddons/content/stadiums",
        "SiderAddons/content/stadium-server",
        "sider/content/stadiums",
        "sider/content/stadium-server",
        "content/stadiums",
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

static void spfl_resolve_save_dir(const char *root, int is_pes21, char *out, size_t sz)
{
    if (is_pes21) {
        char base[768];
        snprintf(base, sizeof(base),
                 "%s/prefixes/spfl27/drive_c/users/prospero/Documents/KONAMI/eFootball PES 2021 SEASON UPDATE",
                 root);
        char best[768] = "";
        long long best_mtime = -1;
        DIR *d = opendir(base);
        if (d) {
            struct dirent *e;
            while ((e = readdir(d)) != NULL) {
                if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
                char cand[1024];
                struct stat st;
                snprintf(cand, sizeof(cand), "%s/%s/save", base, e->d_name);
                if (stat(cand, &st) == 0 && S_ISDIR(st.st_mode)) {
                    if ((long long)st.st_mtime > best_mtime) {
                        best_mtime = (long long)st.st_mtime;
                        snprintf(best, sizeof(best), "%s", cand);
                    }
                }
            }
            closedir(d);
        }
        if (best[0]) snprintf(out, sz, "%s", best);
        else         snprintf(out, sz, "%s/save", base);
    } else {
        snprintf(out, sz,
                 "%s/prefixes/spfl27/drive_c/users/prospero/Documents/SPGAME/Football Life/2027/save",
                 root);
    }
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
            spfl_resolve_save_dir(root, is_pes21, save_dir, sizeof(save_dir));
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

/* ---- Action 6: Quick USB Option File (EDIT00000000) Auto-Finder & Installer ---- */
static int tool_quick_option_file(const char *root, int is_pes21, char *msg, size_t msg_sz,
                                  SpflProgressFn cb, void *ctx)
{
    char usb[256] = "";
    if (find_usb_root(usb, sizeof(usb)) != 0) {
        snprintf(msg, msg_sz, "No USB drive found (/mnt/usb0..1)");
        return -1;
    }
    static const char *const subdirs[] = {
        "", "WEPES", "OptionFile", "FL27_PATCHES", "SPFL27_PATCHES", "PES21_PATCHES", "save", "SAVE"
    };
    char found[1024] = "";
    uint64_t fsize = 0;
    for (size_t i = 0; i < sizeof(subdirs) / sizeof(subdirs[0]) && !found[0]; i++) {
        char cand[1024];
        if (subdirs[i][0]) snprintf(cand, sizeof(cand), "%s/%s/EDIT00000000", usb, subdirs[i]);
        else               snprintf(cand, sizeof(cand), "%s/EDIT00000000", usb);
        struct stat st;
        if (stat(cand, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 1024) {
            snprintf(found, sizeof(found), "%s", cand);
            fsize = (uint64_t)st.st_size;
        }
    }
    if (!found[0]) {
        snprintf(msg, msg_sz, "EDIT00000000 not found on USB (put in USB root or WEPES/)");
        return -1;
    }
    char save_dir[1024], dp[1024], bak[1024];
    spfl_resolve_save_dir(root, is_pes21, save_dir, sizeof(save_dir));
    mkdirs(save_dir);
    snprintf(dp, sizeof(dp), "%s/EDIT00000000", save_dir);
    snprintf(bak, sizeof(bak), "%s/EDIT00000000.bak", save_dir);
    if (cb) cb("Installing Option File...", found, 0.35f, ctx);
    struct stat dst_st;
    int backed = 0;
    if (stat(dp, &dst_st) == 0 && S_ISREG(dst_st.st_mode)) {
        uint64_t bdone = 0, blast = 0;
        if (spfl_copy_file_chunked(dp, bak, &bdone, (uint64_t)dst_st.st_size, "Backing up old Option File...", NULL, NULL, &blast) == 0)
            backed = 1;
    }
    uint64_t done = 0, last_ms = 0;
    if (spfl_copy_file_chunked(found, dp, &done, fsize, "Installing Option File...", cb, ctx, &last_ms) != 0) {
        snprintf(msg, msg_sz, "Failed to copy EDIT00000000");
        return -1;
    }
    if (cb) cb("Option File Installed!", "EDIT00000000", 1.0f, ctx);
    snprintf(msg, msg_sz, "Installed EDIT00000000 for %s%s",
             is_pes21 ? "PES 2021" : "FL 27",
             backed ? " (old saved as .bak)" : "");
    return 0;
}

/* ---- Action 7: Full Interactive Sider Mod Manager (all cpk.root & lua.module entries) ---- */
#define SPFL_MAX_SIDER_MODS 64

typedef struct SpflSiderModEntry {
    int  line_idx;
    int  enabled;
    int  is_lua; /* 0 = cpk.root, 1 = lua.module */
    char label[72];
} SpflSiderModEntry;

typedef struct SpflSiderModList {
    int count;
    int loaded;
    char ini_path[1024];
    SpflSiderModEntry items[SPFL_MAX_SIDER_MODS];
} SpflSiderModList;

static void sider_mod_list_load(const char *game_dir, SpflSiderModList *ml)
{
    memset(ml, 0, sizeof(*ml));
    (void)spfl_auto_mount_livecpk(game_dir);
    if (spfl_find_sider_ini(game_dir, ml->ini_path, sizeof(ml->ini_path)) != 0) return;
    size_t len = 0;
    uint8_t *buf = read_whole_file(ml->ini_path, 512 * 1024, &len);
    if (!buf) return;
    ml->loaded = 1;

    int line_idx = 0;
    char *p = (char *)buf;
    while (*p && ml->count < SPFL_MAX_SIDER_MODS) {
        char *eol = p;
        while (*eol && *eol != '\n') eol++;
        size_t llen = (size_t)(eol - p);
        if (llen > 0 && p[llen - 1] == '\r') llen--;

        char line[512];
        size_t cp = llen < sizeof(line) - 1 ? llen : sizeof(line) - 1;
        memcpy(line, p, cp);
        line[cp] = 0;

        char *t = line;
        while (*t == ' ' || *t == '\t') t++;
        int commented = 0;
        if (*t == ';') {
            commented = 1;
            t++;
            while (*t == ' ' || *t == '\t') t++;
        }
        int is_lua = -1;
        if (strncmp(t, "lua.module", 10) == 0) is_lua = 1;
        else if (strncmp(t, "cpk.root", 8) == 0) is_lua = 0;

        if (is_lua >= 0) {
            char *q1 = strchr(t, '"');
            char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            if (q1 && q2 && q2 > q1 + 1) {
                char name[128];
                size_t nlen = (size_t)(q2 - (q1 + 1));
                if (nlen >= sizeof(name)) nlen = sizeof(name) - 1;
                memcpy(name, q1 + 1, nlen);
                name[nlen] = 0;
                /* Clean prefix .\livecpk\ for readability */
                const char *disp = name;
                if (strncmp(disp, ".\\livecpk\\", 10) == 0 || strncmp(disp, "./livecpk/", 10) == 0)
                    disp += 10;
                else if (strncmp(disp, "livecpk\\", 8) == 0 || strncmp(disp, "livecpk/", 8) == 0)
                    disp += 8;
                SpflSiderModEntry *e = &ml->items[ml->count++];
                e->line_idx = line_idx;
                e->enabled = commented ? 0 : 1;
                e->is_lua = is_lua;
                snprintf(e->label, sizeof(e->label), "%s %s", is_lua ? "[LUA]" : "[CPK]", disp);
            }
        }
        line_idx++;
        p = (*eol == '\n') ? (eol + 1) : eol;
    }
    free(buf);
}

static int sider_mod_list_toggle(SpflSiderModList *ml, int idx)
{
    if (!ml->loaded || idx < 0 || idx >= ml->count) return -1;
    size_t len = 0;
    uint8_t *buf = read_whole_file(ml->ini_path, 512 * 1024, &len);
    if (!buf) return -1;

    int target_line = ml->items[idx].line_idx;
    int want_enable = !ml->items[idx].enabled;
    size_t cap = len + 128;
    char *out = (char *)malloc(cap);
    if (!out) { free(buf); return -1; }
    size_t olen = 0;

    int line_idx = 0;
    char *p = (char *)buf;
    while (*p) {
        char *eol = p;
        while (*eol && *eol != '\n') eol++;
        size_t raw_len = (size_t)(eol - p);
        int has_nl = (*eol == '\n');
        int has_cr = (raw_len > 0 && p[raw_len - 1] == '\r');
        size_t llen = has_cr ? (raw_len - 1) : raw_len;

        if (line_idx == target_line) {
            char line[512];
            size_t cp = llen < sizeof(line) - 1 ? llen : sizeof(line) - 1;
            memcpy(line, p, cp);
            line[cp] = 0;
            char *t = line;
            while (*t == ' ' || *t == '\t') t++;
            if (want_enable) {
                if (*t == ';') {
                    t++;
                    while (*t == ' ' || *t == '\t') t++;
                }
                size_t tl = strlen(t);
                if (olen + tl + 4 < cap) {
                    memcpy(out + olen, t, tl);
                    olen += tl;
                }
            } else {
                size_t tl = strlen(t);
                if (olen + tl + 5 < cap) {
                    if (*t != ';') out[olen++] = ';';
                    memcpy(out + olen, t, tl);
                    olen += tl;
                }
            }
            if (has_cr) out[olen++] = '\r';
            if (has_nl) out[olen++] = '\n';
        } else {
            size_t chunk = raw_len + (has_nl ? 1 : 0);
            if (olen + chunk < cap) {
                memcpy(out + olen, p, chunk);
                olen += chunk;
            }
        }
        line_idx++;
        p = has_nl ? (eol + 1) : eol;
    }

    int rc = write_whole_file(ml->ini_path, out, olen);
    free(out);
    free(buf);
    if (rc == 0) ml->items[idx].enabled = want_enable;
    return rc;
}

/* ---- Auto-Deploy ps5_dualsense.lua Sider Module for Live Match Light Bar / Haptics / Whistle ---- */
static void spfl_deploy_dualsense_lua(const char *game_dir)
{
    char ini[1024];
    if (spfl_find_sider_ini(game_dir, ini, sizeof(ini)) != 0) return;

    char mod_dir[1024], lua_path[1024];
    snprintf(mod_dir, sizeof(mod_dir), "%s", ini);
    char *sl = strrchr(mod_dir, '/');
    if (!sl) return;
    *sl = 0;
    snprintf(lua_path, sizeof(lua_path), "%s/modules", mod_dir);
    mkdirs(lua_path);
    snprintf(lua_path, sizeof(lua_path), "%s/modules/ps5_dualsense.lua", mod_dir);

    static const char lua_src[] =
        "-- PS5 DualSense Live Match Bridge (Team & Kit Light Bar Colors, Goal Haptics & Whistle)\n"
        "local m = {}\n"
        "local seq = 0\n"
        "local cur_rgb = 0\n"
        "local home_id = 0\n"
        "local last_goal_t = 0\n"
        "local team_kits = {\n"
        "  [109]={0xFFFFFF,0xFF6A00,0x384878}, [108]={0x004D98,0xFFD000,0x20D080}, [103]={0xE01828,0x182848,0x00C896},\n"
        "  [173]={0x58B8F0,0x1C2840,0xC81840}, [101]={0xDC1428,0x182030,0xF5D018}, [102]={0x1450D8,0xF5D018,0x182030},\n"
        "  [100]={0xD81820,0x181820,0x20B8E0}, [127]={0xDC1428,0x181820,0xF5E8D0}, [126]={0xF5D018,0x181820,0xE8E8E8},\n"
        "  [114]={0x143888,0xF0F0F0,0xE02040}, [120]={0xFFFFFF,0xF5D018,0x182848}, [121]={0xD81428,0xF0F0F0,0x202838},\n"
        "  [119]={0x1450D0,0xF0F0F0,0xF5B818}, [327]={0x2090F0,0x182848,0xF0F0F0}, [116]={0xD82028,0xF0F0F0,0x182030},\n"
        "  [122]={0x881828,0xF0F0F0,0x182848}, [125]={0x68B8F0,0x182848,0xF0F0F0}, [179]={0xFFFFFF,0x182848,0x20B8A0},\n"
        "  [191]={0x147838,0xF0F0F0,0x182028}, [192]={0x1448C8,0xF5B818,0x182030}, [172]={0xD81828,0x182848,0xF0F0F0},\n"
        "  [45]={0xF5D018,0x1448D8,0x14A048}, [50]={0x60B8F5,0x142868,0xF0F0F0}, [9]={0x1848D8,0xF0F0F0,0xE01828},\n"
        "  [12]={0xD81820,0xF5D018,0x182848}, [7]={0xFFFFFF,0x181820,0xD81820}, [14]={0xFFFFFF,0xD81820,0x183888},\n"
        "  [16]={0x1858D8,0xF0F0F0,0x182030}, [15]={0xD81820,0x148840,0xF0F0F0}, [13]={0xF57818,0x143888,0x182030},\n"
        "  [10]={0x209040,0xF0F0F0,0x182030},\n"
        "}\n"
        "local fallback_pal = { 0x1E90FF, 0xFF3040, 0x20D070, 0xF5B818, 0xA855F7, 0x00D4C8 }\n"
        "local function kit_color(tid, slot)\n"
        "  local k = team_kits[tid]\n"
        "  if k then return k[slot] or k[1] end\n"
        "  local idx = ((tid + (slot - 1) * 2) % #fallback_pal) + 1\n"
        "  return fallback_pal[idx]\n"
        "end\n"
        "local function emit(evt, rgb)\n"
        "  seq = seq + 1\n"
        "  if rgb and rgb ~= 0 then cur_rgb = rgb end\n"
        "  local f = io.open('C:\\\\spfl_match_event.txt', 'wb')\n"
        "  if f then\n"
        "    f:write(string.format('%d %d %06x\\n', seq, evt, cur_rgb))\n"
        "    f:close()\n"
        "  end\n"
        "end\n"
        "local function on_set_teams(ctx, home, away)\n"
        "  home_id = home or away or 0\n"
        "  emit(0, kit_color(home_id, 1))\n"
        "end\n"
        "local function on_set_conditions(ctx)\n"
        "  emit(1, cur_rgb)\n"
        "end\n"
        "local function on_data_ready(ctx, filename)\n"
        "  local tid_s, p_s = string.match(filename, 'u0*(%d+)p([123])')\n"
        "  if tid_s and p_s then\n"
        "    local tid = tonumber(tid_s) or 0\n"
        "    local slot = tonumber(p_s) or 1\n"
        "    if home_id == 0 or tid == home_id then\n"
        "      local c = kit_color(tid, slot)\n"
        "      if c ~= cur_rgb then emit(0, c) end\n"
        "    end\n"
        "  elseif string.find(filename, 'common\\\\demo\\\\fixdemo\\\\goal\\\\cut_data\\\\goal', 1, true) then\n"
        "    local now = os.time()\n"
        "    if now - last_goal_t >= 6 then\n"
        "      last_goal_t = now\n"
        "      emit(2, cur_rgb)\n"
        "    end\n"
        "  elseif filename == 'common\\\\script\\\\flow\\\\Match\\\\MatchEnd.json' then\n"
        "    emit(3, cur_rgb)\n"
        "  end\n"
        "end\n"
        "function m.init(ctx)\n"
        "  ctx.register('set_teams', on_set_teams)\n"
        "  ctx.register('after_set_conditions', on_set_conditions)\n"
        "  ctx.register('livecpk_data_ready', on_data_ready)\n"
        "end\n"
        "return m\n";

    (void)write_whole_file(lua_path, lua_src, sizeof(lua_src) - 1);

    /* Ensure lua.module = "ps5_dualsense.lua" is registered in sider.ini */
    size_t len = 0;
    uint8_t *buf = read_whole_file(ini, 512 * 1024, &len);
    if (!buf) return;
    if (!strstr((const char *)buf, "ps5_dualsense.lua")) {
        const char *add = "\r\nlua.module = \"ps5_dualsense.lua\"\r\n";
        size_t alen = strlen(add);
        char *out = (char *)malloc(len + alen + 1);
        if (out) {
            memcpy(out, buf, len);
            memcpy(out + len, add, alen);
            (void)write_whole_file(ini, out, len + alen);
            free(out);
        }
    }
    free(buf);
}

/* ---- Shared PS5 LAN IPv4 Detector (zero packets sent) ---- */
static int spfl_detect_lan_ip(char *out, size_t out_sz)
{
    if (!out || out_sz < 16) return -1;
    out[0] = 0;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    struct sockaddr_in dst, local;
    memset(&dst, 0, sizeof(dst));
    memset(&local, 0, sizeof(local));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    dst.sin_addr.s_addr = htonl(0x08080808u); /* 8.8.8.8 */
    socklen_t sl = sizeof(local);
    int ok = (connect(s, (struct sockaddr *)&dst, sizeof(dst)) == 0 &&
              getsockname(s, (struct sockaddr *)&local, &sl) == 0 &&
              local.sin_addr.s_addr != 0);
    close(s);
    if (!ok) return -1;
    const uint8_t *b = (const uint8_t *)&local.sin_addr.s_addr;
    snprintf(out, out_sz, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    return 0;
}

/* ---- Action 8: Online Server & Ping Test (PESBUL RTT + LAN IP + UDP Port) ---- */
static int spfl_tcp_ping_ms(const char *ip, uint16_t port, int timeout_ms)
{
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    int fl = fcntl(s, F_GETFL, 0);
    if (fl >= 0) (void)fcntl(s, F_SETFL, fl | O_NONBLOCK);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) { close(s); return -1; }

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int rc = connect(s, (struct sockaddr *)&addr, sizeof(addr));
    if (rc < 0 && errno != EINPROGRESS) { close(s); return -1; }

    if (rc != 0) {
        struct pollfd pfd;
        pfd.fd = s;
        pfd.events = POLLOUT;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, timeout_ms);
        if (pr <= 0) { close(s); return -1; }
        int so_err = 0;
        socklen_t slen = sizeof(so_err);
        if (getsockopt(s, SOL_SOCKET, SO_ERROR, &so_err, &slen) != 0) { close(s); return -1; }
        /* Both 0 (SYN-ACK) and ECONNREFUSED (RST from target host) prove host reachability + exact RTT */
        if (so_err != 0 && so_err != ECONNREFUSED) { close(s); return -1; }
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    close(s);
    int ms = (int)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000);
    return (ms < 1) ? 1 : ms;
}

static int tool_online_ping_test(uint32_t udp_port, char *msg, size_t msg_sz, SpflProgressFn cb, void *ctx)
{
    char lan_ip[32] = "Offline";
    int has_lan = (spfl_detect_lan_ip(lan_ip, sizeof(lan_ip)) == 0);
    if (cb) cb("Testing Online Servers...", "Checking PS5 network...", 0.12f, ctx);
    if (!has_lan) {
        snprintf(msg, msg_sz, "PS5 is Offline — check Wi-Fi / LAN connection");
        return -1;
    }

    int pb_sum = 0, pb_cnt = 0;
    for (int i = 0; i < 3; i++) {
        char det[96];
        snprintf(det, sizeof(det), "Ping %d / 3 to PESBUL (151.247.209.104)...", i + 1);
        if (cb) cb("Testing Online Servers...", det, 0.18f + 0.13f * (float)i, ctx);
        int ms = spfl_tcp_ping_ms("151.247.209.104", 443, 1500);
        if (ms < 0) ms = spfl_tcp_ping_ms("151.247.209.104", 80, 1500);
        if (ms > 0) { pb_sum += ms; pb_cnt++; }
    }

    int nb_sum = 0, nb_cnt = 0;
    for (int i = 0; i < 3; i++) {
        char det[96];
        snprintf(det, sizeof(det), "Ping %d / 3 to NOBK (159.195.86.133:8080)...", i + 1);
        if (cb) cb("Testing Online Servers...", det, 0.58f + 0.13f * (float)i, ctx);
        int ms = spfl_tcp_ping_ms("159.195.86.133", 8080, 1500);
        if (ms < 0) ms = spfl_tcp_ping_ms("159.195.86.133", 443, 1500);
        if (ms > 0) { nb_sum += ms; nb_cnt++; }
    }

    char pb_str[32], nb_str[32];
    if (pb_cnt > 0) snprintf(pb_str, sizeof(pb_str), "%d ms", pb_sum / pb_cnt);
    else            snprintf(pb_str, sizeof(pb_str), "OFF");
    if (nb_cnt > 0) snprintf(nb_str, sizeof(nb_str), "%d ms", nb_sum / nb_cnt);
    else            snprintf(nb_str, sizeof(nb_str), "OFF");

    snprintf(msg, msg_sz, "PESBUL: %s  •  NOBK: %s  •  LAN: %s  •  UDP: %u",
             pb_str, nb_str, lan_ip, (unsigned)udp_port);
    return (pb_cnt > 0 || nb_cnt > 0) ? 0 : -1;
}

/* ---- Action 9: Internal SSD Quick Save Snapshots (3 Slots, Zero USB Required) ---- */
static void spfl_snapshot_slot_dir(const char *root, int is_pes21, int slot, char *out, size_t out_sz)
{
    snprintf(out, out_sz, "%s/snapshots/%s/slot%d", root, is_pes21 ? "pes21" : "fl27", slot + 1);
}

static void spfl_snapshot_slot_info(const char *root, int is_pes21, int slot, char *out, size_t out_sz, int *has_data)
{
    char sdir[1024], meta[1024];
    spfl_snapshot_slot_dir(root, is_pes21, slot, sdir, sizeof(sdir));
    snprintf(meta, sizeof(meta), "%s/meta.txt", sdir);
    size_t len = 0;
    uint8_t *buf = read_whole_file(meta, 256, &len);
    if (buf && len > 0) {
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = 0;
        snprintf(out, out_sz, "%s", (const char *)buf);
        if (has_data) *has_data = 1;
        free(buf);
        return;
    }
    free(buf);
    snprintf(out, out_sz, "Empty Slot");
    if (has_data) *has_data = 0;
}

static int spfl_snapshot_save(const char *root, int is_pes21, int slot, char *msg, size_t msg_sz,
                              SpflProgressFn cb, void *ctx)
{
    const char *sub = is_pes21 ? "KONAMI" : "SPGAME";
    char src_dir[1024], sdir[1024], dst_sub[1024], meta_path[1024];
    snprintf(src_dir, sizeof(src_dir),
             "%s/prefixes/spfl27/drive_c/users/prospero/Documents/%s", root, sub);
    uint64_t total = spfl_dir_bytes(src_dir, NULL);
    if (total == 0) {
        snprintf(msg, msg_sz, "No %s saves found to snapshot yet", is_pes21 ? "PES 2021" : "FL 27");
        return -1;
    }
    spfl_snapshot_slot_dir(root, is_pes21, slot, sdir, sizeof(sdir));
    snprintf(dst_sub, sizeof(dst_sub), "%s/%s", sdir, sub);
    mkdirs(dst_sub);

    uint64_t done = 0, last_ms = 0;
    int files = 0;
    if (cb) cb("Saving SSD Snapshot...", is_pes21 ? "PES 2021 Saves" : "FL 27 Saves", 0.1f, ctx);
    spfl_copy_tree(src_dir, dst_sub, &done, total, "Saving SSD Snapshot...", cb, ctx, &last_ms, &files);

    time_t now = time(NULL);
    struct tm *tm_now = localtime(&now);
    char meta[128];
    if (tm_now) {
        snprintf(meta, sizeof(meta), "%04d-%02d-%02d %02d:%02d  (%d files)\n",
                 tm_now->tm_year + 1900, tm_now->tm_mon + 1, tm_now->tm_mday,
                 tm_now->tm_hour, tm_now->tm_min, files);
    } else {
        snprintf(meta, sizeof(meta), "Saved  (%d files)\n", files);
    }
    snprintf(meta_path, sizeof(meta_path), "%s/meta.txt", sdir);
    (void)write_whole_file(meta_path, meta, strlen(meta));
    snprintf(msg, msg_sz, "Saved Slot %d (%d files) on Internal SSD", slot + 1, files);
    return 0;
}

static int spfl_snapshot_restore(const char *root, int is_pes21, int slot, char *msg, size_t msg_sz,
                                 SpflProgressFn cb, void *ctx)
{
    const char *sub = is_pes21 ? "KONAMI" : "SPGAME";
    char sdir[1024], src_sub[1024], dst_sub[1024];
    spfl_snapshot_slot_dir(root, is_pes21, slot, sdir, sizeof(sdir));
    snprintf(src_sub, sizeof(src_sub), "%s/%s", sdir, sub);
    if (!spfl_is_dir(src_sub)) {
        snprintf(msg, msg_sz, "Slot %d is empty", slot + 1);
        return -1;
    }
    snprintf(dst_sub, sizeof(dst_sub),
             "%s/prefixes/spfl27/drive_c/users/prospero/Documents/%s", root, sub);
    uint64_t total = spfl_dir_bytes(src_sub, NULL);
    uint64_t done = 0, last_ms = 0;
    int files = 0;
    if (cb) cb("Restoring SSD Snapshot...", is_pes21 ? "PES 2021 Saves" : "FL 27 Saves", 0.1f, ctx);
    spfl_copy_tree(src_sub, dst_sub, &done, total, "Restoring SSD Snapshot...", cb, ctx, &last_ms, &files);
    snprintf(msg, msg_sz, "Restored Slot %d (%d files) from Internal SSD", slot + 1, files);
    return 0;
}

/* ---- Auto DpFileList.bin Generator (Native PS5, No PC Required!) ---- */
static int spfl_cpk_name_cmp(const void *a, const void *b)
{
    const char *sa = (const char *)a;
    const char *sb = (const char *)b;
    int da = (strncasecmp(sa, "dt80_", 5) == 0) ? 0 : 1;
    int db = (strncasecmp(sb, "dt80_", 5) == 0) ? 0 : 1;
    if (da != db) return da - db;
    return strcasecmp(sa, sb);
}

static int tool_generate_dpfilelist(const char *game_dir, char *msg, size_t msg_sz)
{
    if (!game_dir || !game_dir[0]) {
        snprintf(msg, msg_sz, "Game folder not found");
        return -1;
    }
    char dl_dir[1024], dp_path[1024], bak_path[1024];
    snprintf(dl_dir, sizeof(dl_dir), "%s/download", game_dir);
    if (!spfl_is_dir(dl_dir)) {
        snprintf(msg, msg_sz, "No download/ folder found in game directory");
        return -1;
    }

    char names[64][36];
    int count = 0;
    DIR *d = opendir(dl_dir);
    if (!d) {
        snprintf(msg, msg_sz, "Cannot open download/ folder");
        return -1;
    }
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && count < 64) {
        if (ent->d_name[0] == '.') continue;
        if (!spfl_ci_ends_with(ent->d_name, ".cpk")) continue;
        if (strlen(ent->d_name) >= 36) continue;
        snprintf(names[count], sizeof(names[count]), "%s", ent->d_name);
        count++;
    }
    closedir(d);

    if (count == 0) {
        snprintf(msg, msg_sz, "No .cpk files found in download/");
        return -1;
    }
    qsort(names, (size_t)count, sizeof(names[0]), spfl_cpk_name_cmp);

    uint32_t dlc_ver = 700u; /* Default Data Pack 7.00 (0x2bc) */
    snprintf(dp_path, sizeof(dp_path), "%s/DpFileList.bin", dl_dir);
    snprintf(bak_path, sizeof(bak_path), "%s/DpFileList.bin.bak", dl_dir);

    uint8_t out[8 + 64 * 48];
    memset(out, 0, sizeof(out));
    int existing_cnt = 0;

    FILE *old_fp = fopen(dp_path, "rb");
    if (old_fp) {
        size_t nread = fread(out, 1, sizeof(out), old_fp);
        fclose(old_fp);
        if (nread >= 8) {
            uint32_t v = 0, c = 0;
            memcpy(&v, out + 0, 4);
            memcpy(&c, out + 4, 4);
            if (v >= 100 && v <= 9999) dlc_ver = v;
            if (c > 0 && c <= 64 && nread >= 8 + (size_t)c * 48) {
                existing_cnt = (int)c;
            } else {
                memset(out, 0, sizeof(out));
            }
        }
        if (access(bak_path, F_OK) != 0) {
            uint64_t bdone = 0, btot = 3080, lms = 0;
            (void)spfl_copy_file_chunked(dp_path, bak_path, &bdone, btot, NULL, NULL, NULL, &lms);
        }
    }

    if (existing_cnt > 0) {
        /* SmokePatch-safe append-only mode: preserve ALL original entries & order
         * (e.g. 01_smkdb_fa*, SMK_Addcontrol.cpk, etc.) and only append brand-new CPKs. */
        int appended = 0;
        for (int i = 0; i < count && existing_cnt < 64; i++) {
            int found = 0;
            for (int j = 0; j < existing_cnt; j++) {
                const char *enm = (const char *)(out + 8 + (size_t)j * 48 + 8);
                if (spfl_ci_eq(enm, names[i])) { found = 1; break; }
            }
            if (found) continue;
            uint8_t *e = out + 8 + (size_t)existing_cnt * 48;
            uint32_t seq1 = (uint32_t)((existing_cnt + 1) * 100);
            uint32_t seq2 = 10000u + seq1;
            uint32_t en = 1u;
            memcpy(e + 0, &seq1, 4);
            memcpy(e + 4, &seq2, 4);
            strncpy((char *)(e + 8), names[i], 35);
            memcpy(e + 44, &en, 4);
            existing_cnt++;
            appended++;
        }
        if (appended == 0) {
            snprintf(msg, msg_sz, "DpFileList.bin already up to date (%d CPKs, order preserved)", existing_cnt);
            return 0;
        }
        uint32_t cnt_u32 = (uint32_t)existing_cnt;
        memcpy(out + 0, &dlc_ver, 4);
        memcpy(out + 4, &cnt_u32, 4);
        if (write_whole_file(dp_path, out, sizeof(out)) != 0) {
            snprintf(msg, msg_sz, "Failed to update DpFileList.bin");
            return -1;
        }
        snprintf(msg, msg_sz, "Updated DpFileList.bin: +%d new CPK(s) (%d total)", appended, existing_cnt);
        return 0;
    }

    uint32_t cnt_u32 = (uint32_t)count;
    memcpy(out + 0, &dlc_ver, 4);
    memcpy(out + 4, &cnt_u32, 4);
    for (int i = 0; i < count; i++) {
        uint8_t *e = out + 8 + (size_t)i * 48;
        uint32_t seq1 = (uint32_t)((i + 1) * 100);
        uint32_t seq2 = 10000u + seq1;
        uint32_t en = 1u;
        memcpy(e + 0, &seq1, 4);
        memcpy(e + 4, &seq2, 4);
        strncpy((char *)(e + 8), names[i], 35);
        memcpy(e + 44, &en, 4);
    }
    if (write_whole_file(dp_path, out, sizeof(out)) != 0) {
        snprintf(msg, msg_sz, "Failed to write DpFileList.bin");
        return -1;
    }
    snprintf(msg, msg_sz, "Generated DpFileList.bin: %d CPKs (DLC v%u.%02u)",
             count, dlc_ver / 100, dlc_ver % 100);
    return 0;
}

/* ---- Stadium Server Health Checker (Detect Missing Paths -> Black Screen Fix) ---- */
static void spfl_trim_str(char *s)
{
    char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n'))
        s[--n] = 0;
}

static void spfl_check_stadium_map(const char *std_root, const char *map_file, int path_col,
                                   int *total, int *missing, char *first_bad, size_t first_bad_sz)
{
    char p[1024];
    snprintf(p, sizeof(p), "%s/%s", std_root, map_file);
    FILE *fp = fopen(p, "rb");
    if (!fp) return;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        char *hash = strchr(line, '#');
        if (hash) *hash = 0;
        spfl_trim_str(line);
        if (!line[0]) continue;
        /* Extract N-th comma-separated field (0-based) */
        char *cur = line;
        char *field = NULL;
        for (int col = 0; col <= path_col; col++) {
            char *comma = strchr(cur, ',');
            if (col == path_col) {
                if (comma) *comma = 0;
                field = cur;
                break;
            }
            if (!comma) break;
            cur = comma + 1;
        }
        if (!field) continue;
        spfl_trim_str(field);
        if (!field[0]) continue;
        for (char *q = field; *q; q++) if (*q == '\\') *q = '/';
        (*total)++;
        char full[1024];
        snprintf(full, sizeof(full), "%s/%s", std_root, field);
        if (!spfl_is_dir(full)) {
            (*missing)++;
            if (first_bad && !first_bad[0])
                snprintf(first_bad, first_bad_sz, "%s", field);
        }
    }
    fclose(fp);
}

/* Auto-map any installed SmokePatch or drop-in Stadium Packs into map_teams.txt:
 *  1) Preserves ALL existing user entries in map_teams.txt (never overwrites/deletes).
 *  2) Merges any drop-in map_*.txt files placed in content/stadiums (e.g. from NextPort Store).
 *  3) Matches any folder on disk against the embedded 639-stadium SmokePatch official DB,
 *     so even standalone GitHub port users who only copy stadium folders via FTP/USB get
 *     100% automatic mapping with zero manual map_teams.txt editing! */
static int spfl_tid_in_list(const char tids[][16], int count, const char *tid)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(tids[i], tid) == 0) return 1;
    }
    return 0;
}

static int spfl_parse_map_line(const char *raw, char *tid, size_t tid_sz,
                               char *sid, size_t sid_sz,
                               char *name, size_t name_sz,
                               char *folder, size_t folder_sz)
{
    const char *p = raw;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p || *p == '#' || *p == ';' || *p == '\r' || *p == '\n') return 0;
    char buf[512];
    snprintf(buf, sizeof(buf), "%s", p);
    char *hash = strchr(buf, '#');
    if (hash) *hash = 0;
    char *cols[4] = {0};
    int nc = 0;
    char *cur = buf;
    while (nc < 4 && cur) {
        char *comma = (nc < 3) ? strchr(cur, ',') : NULL;
        if (comma) *comma = 0;
        while (*cur == ' ' || *cur == '\t') cur++;
        size_t len = strlen(cur);
        while (len > 0 && (cur[len - 1] == ' ' || cur[len - 1] == '\t' ||
                           cur[len - 1] == '\r' || cur[len - 1] == '\n'))
            cur[--len] = 0;
        cols[nc++] = cur;
        cur = comma ? comma + 1 : NULL;
    }
    if (nc < 4 || !cols[0][0] || !cols[1][0] || !cols[3][0]) return 0;
    for (const char *c = cols[0]; *c; c++) {
        if (!isdigit((unsigned char)*c)) return 0;
    }
    snprintf(tid, tid_sz, "%s", cols[0]);
    snprintf(sid, sid_sz, "%s", cols[1]);
    snprintf(name, name_sz, "%s", cols[2]);
    snprintf(folder, folder_sz, "%s", cols[3]);
    for (char *f = folder; *f; f++) if (*f == '\\') *f = '/';
    return 1;
}

static int spfl_auto_map_stadiums(const char *game_dir)
{
    if (!game_dir || !game_dir[0]) return 0;
    static const char *const cands[] = {
        "SiderAddons/content/stadiums",
        "SiderAddons/content/stadium-server",
        "sider/content/stadiums",
        "sider/content/stadium-server",
        "content/stadiums",
        "content/stadium-server",
        NULL
    };
    char std_root[1024] = {0};
    for (int i = 0; cands[i]; i++) {
        char t[1024];
        snprintf(t, sizeof(t), "%s/%s", game_dir, cands[i]);
        if (spfl_is_dir(t)) { snprintf(std_root, sizeof(std_root), "%s", t); break; }
    }
    if (!std_root[0]) return 0;

    char map_path[1088];
    snprintf(map_path, sizeof(map_path), "%s/map_teams.txt", std_root);

    enum { MAX_MAPPED_TIDS = 2048 };
    char (*mapped_tids)[16] = (char (*)[16])calloc(MAX_MAPPED_TIDS, 16);
    if (!mapped_tids) return 0;
    int mapped_n = 0;
    int has_trailing_nl = 1;

    FILE *rf = fopen(map_path, "rb");
    if (rf) {
        char line[512];
        int last_ch = '\n';
        while (fgets(line, sizeof(line), rf)) {
            size_t ll = strlen(line);
            if (ll > 0) last_ch = (unsigned char)line[ll - 1];
            char tid[16], sid[16], sname[128], folder[256];
            if (spfl_parse_map_line(line, tid, sizeof(tid), sid, sizeof(sid),
                                    sname, sizeof(sname), folder, sizeof(folder))) {
                if (mapped_n < MAX_MAPPED_TIDS && !spfl_tid_in_list(mapped_tids, mapped_n, tid)) {
                    snprintf(mapped_tids[mapped_n++], 16, "%s", tid);
                }
            }
        }
        has_trailing_nl = (last_ch == '\n');
        fclose(rf);
    }

    size_t add_cap = 65536;
    char *add_buf = (char *)malloc(add_cap);
    if (!add_buf) { free(mapped_tids); return 0; }
    size_t add_len = 0;
    int added = 0;

    /* Pass 1: Merge any drop-in map_*.txt files (excluding map_teams.txt & map_competitions.txt) */
    DIR *d = opendir(std_root);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            const char *fn = ent->d_name;
            if (strncasecmp(fn, "map_", 4) != 0 || !spfl_ci_ends_with(fn, ".txt")) continue;
            if (spfl_ci_eq(fn, "map_teams.txt") || spfl_ci_eq(fn, "map_competitions.txt")) continue;
            char mp[1200];
            snprintf(mp, sizeof(mp), "%s/%s", std_root, fn);
            FILE *mf = fopen(mp, "rb");
            if (!mf) continue;
            char line[512];
            while (fgets(line, sizeof(line), mf)) {
                char tid[16], sid[16], sname[128], folder[256];
                if (!spfl_parse_map_line(line, tid, sizeof(tid), sid, sizeof(sid),
                                         sname, sizeof(sname), folder, sizeof(folder))) continue;
                if (spfl_tid_in_list(mapped_tids, mapped_n, tid)) continue;
                char fdir[1280];
                snprintf(fdir, sizeof(fdir), "%s/%s", std_root, folder);
                if (!spfl_is_dir(fdir)) continue;
                int n = snprintf(add_buf + add_len, add_cap - add_len,
                                 "%s, %s, %s, %s\r\n", tid, sid, sname, folder);
                if (n > 0 && add_len + (size_t)n < add_cap) {
                    add_len += (size_t)n;
                    added++;
                    if (mapped_n < MAX_MAPPED_TIDS) snprintf(mapped_tids[mapped_n++], 16, "%s", tid);
                }
            }
            fclose(mf);
        }
        closedir(d);
    }

    /* Pass 2: Auto-map any SmokePatch stadium folders found on disk via embedded 639-stadium DB */
    for (int i = 0; i < SPFL_STADIUM_DB_COUNT; i++) {
        const SpflStadiumDbEntry *e = &k_spfl_stadium_db[i];
        if (spfl_tid_in_list(mapped_tids, mapped_n, e->team_id)) continue;
        char fdir[1280];
        snprintf(fdir, sizeof(fdir), "%s/%s", std_root, e->folder);
        if (!spfl_is_dir(fdir)) continue;
        int n = snprintf(add_buf + add_len, add_cap - add_len,
                         "%s, %s, %s, %s\r\n", e->team_id, e->stad_id, e->name, e->folder);
        if (n > 0 && add_len + (size_t)n < add_cap) {
            add_len += (size_t)n;
            added++;
            if (mapped_n < MAX_MAPPED_TIDS) snprintf(mapped_tids[mapped_n++], 16, "%s", e->team_id);
        }
    }

    if (added > 0 && add_len > 0) {
        FILE *af = fopen(map_path, "ab");
        if (af) {
            if (!has_trailing_nl) fwrite("\r\n", 1, 2, af);
            fwrite(add_buf, 1, add_len, af);
            fclose(af);
        }
    }

    free(add_buf);
    free(mapped_tids);
    return added;
}

static int tool_check_stadium_server(const char *game_dir, char *msg, size_t msg_sz)
{
    if (!game_dir || !game_dir[0]) {
        snprintf(msg, msg_sz, "Game folder not found");
        return -1;
    }
    int auto_added = spfl_auto_map_stadiums(game_dir);
    char std_root[1024];
    static const char *const cands[] = {
        "SiderAddons/content/stadiums",
        "SiderAddons/content/stadium-server",
        "sider/content/stadiums",
        "sider/content/stadium-server",
        "content/stadiums",
        "content/stadium-server",
        NULL
    };
    std_root[0] = 0;
    for (int i = 0; cands[i]; i++) {
        char t[1024];
        snprintf(t, sizeof(t), "%s/%s", game_dir, cands[i]);
        if (spfl_is_dir(t)) { snprintf(std_root, sizeof(std_root), "%s", t); break; }
    }
    if (!std_root[0]) {
        snprintf(msg, msg_sz, "No stadiums / stadium-server folder found (Sider stadiums not installed)");
        return -1;
    }
    int total = 0, missing = 0;
    char first_bad[128] = {0};
    spfl_check_stadium_map(std_root, "map_teams.txt", 3, &total, &missing, first_bad, sizeof(first_bad));
    spfl_check_stadium_map(std_root, "map_competitions.txt", 3, &total, &missing, first_bad, sizeof(first_bad));
    if (total == 0) {
        snprintf(msg, msg_sz, "Stadium Server found, but map_teams/competitions has 0 entries");
        return 0;
    }
    if (missing == 0) {
        if (auto_added > 0)
            snprintf(msg, msg_sz, "Auto-mapped +%d stadiums! Stadium Server OK: %d/%d verified!", auto_added, total, total);
        else
            snprintf(msg, msg_sz, "Stadium Server OK: %d/%d mapped stadiums verified!", total, total);
    } else {
        snprintf(msg, msg_sz, "Warning: %d/%d stadium paths missing (e.g. %s)", missing, total, first_bad);
    }
    return 0;
}

/* ---- Storage & Vulkan Shader Cache Manager ---- */
static uint64_t spfl_rm_tree_contents(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return 0;
    uint64_t freed = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        char p[1024];
        snprintf(p, sizeof(p), "%s/%s", dir, ent->d_name);
        struct stat st;
        if (stat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            freed += spfl_rm_tree_contents(p);
            rmdir(p);
        } else {
            freed += (uint64_t)st.st_size;
            unlink(p);
        }
    }
    closedir(d);
    return freed;
}

static int tool_clear_shader_cache(const char *root, const char *game_dir, int is_pes21,
                                   char *msg, size_t msg_sz)
{
    char radv_dir[1024], cache_dir[1024], snap_dir[1024];
    snprintf(radv_dir,  sizeof(radv_dir),  "%s/cache/radv", root);
    snprintf(cache_dir, sizeof(cache_dir), "%s/prefixes/spfl27/pc5-cache", root);
    snprintf(snap_dir,  sizeof(snap_dir),  "%s/%s", root, is_pes21 ? "snapshots_pes21" : "snapshots");

    uint64_t freed = 0;
    if (spfl_is_dir(radv_dir))  freed += spfl_rm_tree_contents(radv_dir);
    if (spfl_is_dir(cache_dir)) freed += spfl_rm_tree_contents(cache_dir);
    /* Also remove any DXVK/vkd3d .dxvk-cache files in game_dir */
    if (game_dir && game_dir[0]) {
        DIR *d = opendir(game_dir);
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                if (spfl_ci_ends_with(ent->d_name, ".dxvk-cache") ||
                    spfl_ci_ends_with(ent->d_name, ".vkd3d-cache")) {
                    char fp[1024];
                    snprintf(fp, sizeof(fp), "%s/%s", game_dir, ent->d_name);
                    struct stat st;
                    if (stat(fp, &st) == 0) { freed += (uint64_t)st.st_size; unlink(fp); }
                }
            }
            closedir(d);
        }
    }

    uint64_t snap_bytes = spfl_is_dir(snap_dir) ? spfl_dir_bytes(snap_dir, NULL) : 0;
    double freed_mb = (double)freed / (1024.0 * 1024.0);
    double snap_mb  = (double)snap_bytes / (1024.0 * 1024.0);
    snprintf(msg, msg_sz, "Cleared %.1f MB Shader Cache • Snapshots: %.1f MB (Saves untouched)",
             freed_mb, snap_mb);
    return 0;
}

/* ---- Pro Camera Presets (Sider Camera INI) ----
 * preset: 0 = Default, 1 = Broadcast TV, 2 = Next-Gen Stadium, 3 = Classic Wide
 */
static const char *const g_cam_preset_labels[] = {
    "Default", "Broadcast TV", "Next-Gen Stadium", "Classic Wide"
};
#define SPFL_CAM_PRESET_COUNT 4

static void spfl_apply_camera_preset(const char *game_dir, int preset)
{
    if (!game_dir || !game_dir[0] || preset < 0 || preset >= SPFL_CAM_PRESET_COUNT) return;
    char sider_dir[1024], mod_dir[1088], ini_path[1120];
    snprintf(sider_dir, sizeof(sider_dir), "%s/SiderAddons", game_dir);
    if (!spfl_is_dir(sider_dir)) snprintf(sider_dir, sizeof(sider_dir), "%s", game_dir);
    snprintf(mod_dir, sizeof(mod_dir), "%s/modules", sider_dir);

    /* Apply directly to SmokePatch FL 27's built-in SiderAddons/camera.ini (used by camera.lua) */
    {
        const char *cam_ini_txt = NULL;
        if (preset == 0) {
            cam_ini_txt =
                "# Camera settings. Written by SP FL 27 PS5 (Default)\r\n\r\n"
                "dynwide_camera_angle = 0.20\r\n"
                "fanview_camera_zoom = 25.60\r\n"
                "fanview_camera_height = 0.43\r\n"
                "fanview_camera_angle = 1.00\r\n"
                "replays = on\r\n";
        } else if (preset == 1) {
            cam_ini_txt =
                "# Camera settings. Written by SP FL 27 PS5 (Broadcast TV)\r\n\r\n"
                "dynwide_camera_angle = 8.00\r\n"
                "fanview_camera_zoom = 22.00\r\n"
                "fanview_camera_height = 0.32\r\n"
                "fanview_camera_angle = 9.00\r\n"
                "replays = on\r\n";
        } else if (preset == 2) {
            cam_ini_txt =
                "# Camera settings. Written by SP FL 27 PS5 (Next-Gen Stadium)\r\n\r\n"
                "dynwide_camera_angle = 4.50\r\n"
                "fanview_camera_zoom = 27.50\r\n"
                "fanview_camera_height = 0.58\r\n"
                "fanview_camera_angle = 5.00\r\n"
                "replays = on\r\n";
        } else if (preset == 3) {
            cam_ini_txt =
                "# Camera settings. Written by SP FL 27 PS5 (Classic Wide)\r\n\r\n"
                "dynwide_camera_angle = 0.00\r\n"
                "fanview_camera_zoom = 30.00\r\n"
                "fanview_camera_height = 0.65\r\n"
                "fanview_camera_angle = 0.50\r\n"
                "replays = on\r\n";
        }
        if (cam_ini_txt && spfl_is_dir(sider_dir)) {
            snprintf(ini_path, sizeof(ini_path), "%s/camera.ini", sider_dir);
            (void)write_whole_file(ini_path, cam_ini_txt, strlen(cam_ini_txt));
        }
    }

    if (preset <= 0 || !spfl_is_dir(mod_dir)) return;

    if (preset == 1) {
        /* Broadcast TV (realistic TV broadcast angle) */
        const char *txt =
            "zoom = 11.0\nheight = 0.35\nangle = 24.0\n"
            "pitch_side = 0.0\nreplays = on\n";
        snprintf(ini_path, sizeof(ini_path), "%s/BroadCastCam.ini", mod_dir);
        (void)write_whole_file(ini_path, txt, strlen(txt));
    } else if (preset == 2) {
        /* Next-Gen Stadium (modern FIFA/eFootball dynamic stadium feel) */
        const char *txt =
            "zoom = 13.5\nheight = 0.28\nangle = 18.0\n";
        snprintf(ini_path, sizeof(ini_path), "%s/StadiumCam.ini", mod_dir);
        (void)write_whole_file(ini_path, txt, strlen(txt));
    } else if (preset == 3) {
        /* Classic Wide (competitive online view) */
        const char *txt =
            "zoom = 15.0\nheight = 0.42\nangle = 12.0\n";
        snprintf(ini_path, sizeof(ini_path), "%s/DynamicWideCam.ini", mod_dir);
        (void)write_whole_file(ini_path, txt, strlen(txt));
    }
}

/* ---- Action 11: Mod Conflict & Sider Log Checker ---- */
static int spfl_ci_contains(const char *hay, const char *needle)
{
    if (!hay || !needle || !needle[0]) return 0;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        if (strncasecmp(p, needle, nlen) == 0) return 1;
    }
    return 0;
}

static int tool_check_sider_log(const char *game_dir, char *msg, size_t msg_sz)
{
    if (!game_dir || !game_dir[0]) {
        snprintf(msg, msg_sz, "Game folder not found");
        return -1;
    }
    char sroot[1024], ini_path[1024], log_path[1024];
    snprintf(sroot, sizeof(sroot), "%s/SiderAddons", game_dir);
    if (!spfl_is_dir(sroot)) snprintf(sroot, sizeof(sroot), "%s", game_dir);
    snprintf(ini_path, sizeof(ini_path), "%s/sider.ini", sroot);
    snprintf(log_path, sizeof(log_path), "%s/sider.log", sroot);

    FILE *f = fopen(ini_path, "r");
    if (!f) {
        snprintf(msg, msg_sz, "sider.ini not found in %s", sroot);
        return -1;
    }

    char seen[192][128];
    int seen_n = 0;
    int active_lua = 0, active_cpk = 0;
    int missing_lua = 0, missing_cpk = 0, dups = 0;
    char first_issue[96] = "";
    char line[512];

    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == ';' || *p == '#' || *p == '\r' || *p == '\n' || !*p) continue;

        int is_lua = (strncasecmp(p, "lua.module", 10) == 0);
        int is_cpk = (strncasecmp(p, "cpk.root", 8) == 0);
        if (!is_lua && !is_cpk) continue;

        char *q1 = strchr(p, '"');
        char *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
        if (!q1 || !q2 || q2 <= q1 + 1) continue;

        char val[256];
        size_t vlen = (size_t)(q2 - (q1 + 1));
        if (vlen >= sizeof(val)) vlen = sizeof(val) - 1;
        memcpy(val, q1 + 1, vlen);
        val[vlen] = 0;

        /* Normalize slashes for PS5 */
        for (size_t i = 0; val[i]; i++) if (val[i] == '\\') val[i] = '/';

        /* Duplicate check */
        int is_dup = 0;
        for (int i = 0; i < seen_n; i++) {
            if (strcasecmp(seen[i], val) == 0) { is_dup = 1; break; }
        }
        if (is_dup) {
            dups++;
            if (!first_issue[0]) snprintf(first_issue, sizeof(first_issue), "dup %s", val);
        } else if (seen_n < 192) {
            snprintf(seen[seen_n++], sizeof(seen[0]), "%s", val);
        }

        if (is_lua) {
            active_lua++;
            char fp[1024];
            snprintf(fp, sizeof(fp), "%s/modules/%s", sroot, val);
            if (!file_exists(fp)) {
                missing_lua++;
                if (!first_issue[0]) snprintf(first_issue, sizeof(first_issue), "missing %s", val);
            }
        } else {
            active_cpk++;
            const char *rel = val;
            if (rel[0] == '.' && rel[1] == '/') rel += 2;
            char dp[1024];
            snprintf(dp, sizeof(dp), "%s/%s", sroot, rel);
            if (!spfl_is_dir(dp)) {
                missing_cpk++;
                if (!first_issue[0]) snprintf(first_issue, sizeof(first_issue), "missing %s", rel);
            }
        }
    }
    fclose(f);

    int log_errs = 0;
    FILE *lf = fopen(log_path, "r");
    if (lf) {
        while (fgets(line, sizeof(line), lf)) {
            if (spfl_ci_contains(line, "ERROR:") ||
                spfl_ci_contains(line, "cannot open") ||
                spfl_ci_contains(line, "syntax error") ||
                spfl_ci_contains(line, "attempt to ") ||
                spfl_ci_contains(line, "failed to load")) {
                log_errs++;
            }
        }
        fclose(lf);
    }

    int total_issues = missing_lua + missing_cpk + dups + log_errs;
    if (total_issues == 0) {
        snprintf(msg, msg_sz, "Sider OK: %d Lua + %d CPK roots • 0 conflicts • 0 log errors",
                 active_lua, active_cpk);
    } else {
        snprintf(msg, msg_sz, "Issues: %d miss Lua, %d miss CPK, %d dup, %d log err%s%s",
                 missing_lua, missing_cpk, dups, log_errs,
                 first_issue[0] ? " • " : "", first_issue);
    }
    return 0;
}

#endif /* SPFL27_TOOLS_H */
