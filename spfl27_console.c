/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SP FL 27 — Native PS5 Port UI, Settings, Splash Screen & Background Music.
 * Built directly on prospero-win (zero PC5 library dependencies). */
#include "pw_audio_ps5.h"
#include "pw_pad_ps5.h"
#include "pw_videoout_ps5.h"
#include "../src/pw_present.h"
#include "../include/prospero_win.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#define STBTT_assert(x) ((void)0)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma clang diagnostic pop

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

int sceSystemServiceParamGetInt(int id, int *value);
int sceSystemServiceLoadExec(const char *path, char *const argv[]);

enum {
    SPFL_PATH    = 1024,
    PAD_UP       = 0x00000010u,
    PAD_RIGHT    = 0x00000020u,
    PAD_DOWN     = 0x00000040u,
    PAD_LEFT     = 0x00000080u,
    PAD_L1       = 0x00000400u,
    PAD_R1       = 0x00000800u,
    PAD_TRIANGLE = 0x00001000u,
    PAD_CIRCLE   = 0x00002000u,
    PAD_CROSS    = 0x00004000u,
    PAD_SQUARE   = 0x00008000u,
    PARAM_ENTER  = 1000,
};

typedef struct SpflRes {
    uint32_t w, h;
    const char *label;
    const char *short_label;
} SpflRes;

static const SpflRes g_resolutions[] = {
    { 1920, 1080, "1080p (1920x1080)", "1080p" },
    { 2560, 1440, "1440p (2560x1440)", "1440p" },
    { 3840, 2160, "4K (3840x2160)",    "4K"    },
};
enum { SPFL_RES_COUNT = 3, SPFL_RES_DEFAULT = 0 };

enum {
    GAME_FL27  = 0,
    GAME_PES21 = 1,
    GAME_COUNT = 2
};

typedef struct SpflConfig {
    int active_game;  /* 0 = SP Football Life 2027, 1 = eFootball PES 2021 */
    int res_idx;
    int framegen;
    int fps_ingame;
    int fps_replay;
    int hdr;
    int vsync;        /* 1 = Enable 1, 2 = Enable 2, 0 = OFF */
    int fps_hud;      /* 0 = OFF, 1 = FPS + Ping, 2 = Ping Only, 3 = FPS Only */
    int af16;         /* 0 = Auto, 1 = 16x (dxvk.conf) */
    int online_mode;  /* 0 = Fast Offline (4s boot), 1 = NOBK Online, 2 = PESBUL Online */
    int udp_port_idx; /* 0 = 5739 (Default), 1 = 10000, 2 = 12000, 3 = 15000, 4 = 20000, 5 = 35000 */
    int voice_chat;   /* 0 = OFF, 1 = All Online Matches, 2 = Friendly Rooms Only */
    int sider_on;     /* 1 = Built-in Sider + DualSense L3+R3, 0 = OFF */
    int bgm_mode;     /* 0 = ON, 1 = OFF */
    int quick_launch; /* 0 = OFF, 1 = ON (Skip menu; hold L1 on boot to open) */
} SpflConfig;

static const uint32_t g_udp_ports[] = { 5739, 10000, 12000, 15000, 20000, 35000 };
static const char *const g_udp_port_labels[] = {
    "5739 (Default)", "10000", "12000", "15000", "20000", "35000"
};
#define SPFL_UDP_PORT_COUNT 6

enum {
    TAB_DISPLAY = 0,
    TAB_ONLINE_SIDER,
    TAB_TOOLS,
    TAB_COUNT
};

enum {
    GFX_ROW_RES = 0,
    GFX_ROW_FG,
    GFX_ROW_INGAME_FPS,
    GFX_ROW_REPLAY_FPS,
    GFX_ROW_HDR,
    GFX_ROW_VSYNC,
    GFX_ROW_HUD,
    GFX_ROW_AF16,
    GFX_ROW_BGM,
    GFX_ROW_QUICK_LAUNCH,
    GFX_ROW_COUNT
};

enum {
    ONL_ROW_ONLINE = 0,
    ONL_ROW_UDP_PORT,
    ONL_ROW_VOICE,
    ONL_ROW_SIDER,
    ONL_ROW_OVERLAY,
    ONL_ROW_STADIUMS,
    ONL_ROW_SCOREBOARDS,
    ONL_ROW_KITS,
    ONL_ROW_CAMERA,
    ONL_ROW_WEATHER,
    ONL_ROW_COUNT
};

enum {
    TOOL_ROW_BACKUP = 0,
    TOOL_ROW_RESTORE,
    TOOL_ROW_PATCHES,
    TOOL_ROW_GAMEPLAY,
    TOOL_ROW_COPY_SSD,
    TOOL_ROW_VOICE_TEST,
    TOOL_ROW_COUNT
};

#define SPFL_PREFIX_ID "spfl27"
#define SPFL_PLAY_ID   "spfl27-play"

typedef struct SpflCanvas {
    uint32_t *px;
    int w, h, stride;
    int alpha_mode; /* 0 = opaque BGRX8, 1 = premultiplied BGRA8 overlay */
} SpflCanvas;

typedef struct SpflFont {
    uint8_t *ttf_data;
    size_t ttf_len;
    stbtt_fontinfo info;
    int loaded;
} SpflFont;

static PwVideoOutPs5 g_video;
static PwPadPs5 g_pad;
static int g_video_status = PW_ERR_STATE;
static int g_pad_status = PW_ERR_STATE;
static int g_lightbar_mode = -1;
static uint32_t *g_bg_pixels;
static uint32_t *g_bg_pes21_pixels;

typedef struct SpflPadLightBar { uint8_t r, g, b, pad; } SpflPadLightBar;
extern int scePadSetLightBar(int32_t handle, const SpflPadLightBar *param);

static void spfl_update_lightbar(int in_settings, int online_mode, int active_game)
{
    int mode = in_settings ? 3 : (online_mode > 0 ? online_mode : (active_game == GAME_PES21 ? 4 : 0));
    if (mode == g_lightbar_mode) return;
    if (g_pad_status != PW_OK || !g_pad.opened || g_pad.pad_handle < 0) return;
    SpflPadLightBar col;
    if (mode == 3)      col = (SpflPadLightBar){ 245, 195,  50, 0 }; /* Gold: Settings */
    else if (mode == 2) col = (SpflPadLightBar){ 175,  70, 255, 0 }; /* Purple: PESBUL Online */
    else if (mode == 1) col = (SpflPadLightBar){  20, 155, 255, 0 }; /* Cyan/Blue: NOBK Online */
    else if (mode == 4) col = (SpflPadLightBar){ 235, 145,  30, 0 }; /* Royal Gold-Amber: PES 2021 */
    else                col = (SpflPadLightBar){  18, 220, 120, 0 }; /* Emerald: FL 27 */
    (void)scePadSetLightBar(g_pad.pad_handle, &col);
    g_lightbar_mode = mode;
}

/* ---- File helpers (zero external dependencies) ---- */
static int file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

static int mkdirs(const char *path)
{
    char tmp[SPFL_PATH];
    size_t n = strlen(path);
    if (!n || n >= sizeof(tmp)) return -1;
    memcpy(tmp, path, n + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            (void)mkdir(tmp, 0777);
            *p = '/';
        }
    }
    return (mkdir(tmp, 0777) == 0 || errno == EEXIST) ? 0 : -1;
}

static uint8_t *read_whole_file(const char *path, size_t max_bytes, size_t *out_len)
{
    int fd = open(path, O_RDONLY);
    struct stat st;
    if (fd < 0) return NULL;
    if (fstat(fd, &st) != 0 || st.st_size < 0 || (size_t)st.st_size > max_bytes) {
        close(fd);
        return NULL;
    }
    size_t sz = (size_t)st.st_size;
    uint8_t *buf = malloc(sz + 1);
    if (!buf) { close(fd); return NULL; }
    size_t got = 0;
    while (got < sz) {
        ssize_t r = read(fd, buf + got, sz - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    buf[got] = 0;
    if (out_len) *out_len = got;
    return buf;
}

static int write_whole_file(const char *path, const void *data, size_t len)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return -1;
    const uint8_t *p = (const uint8_t *)data;
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, p + off, len - off);
        if (w <= 0) { close(fd); return -1; }
        off += (size_t)w;
    }
    close(fd);
    return 0;
}

#include "spfl27_tools.h"
#include "spfl_voice_ps5.h"

/* ---- 2D Software Canvas (BGRX8 = 0xAARRGGBB little-endian) ---- */
static inline uint32_t rgba(int r, int g, int b, int a)
{
    return ((uint32_t)(a & 255) << 24) | ((uint32_t)(r & 255) << 16) |
           ((uint32_t)(g & 255) << 8)  |  (uint32_t)(b & 255);
}

static inline uint32_t blend_px_mode(uint32_t dst, uint32_t src, int alpha, int alpha_mode)
{
    if (alpha <= 0) return dst;
    if (alpha >= 255) return src | 0xff000000u;
    int inv = 255 - alpha;
    int sr = (int)((src >> 16) & 255), sg = (int)((src >> 8) & 255), sb = (int)(src & 255);
    int dr = (int)((dst >> 16) & 255), dg = (int)((dst >> 8) & 255), db = (int)(dst & 255);
    if (!alpha_mode) {
        int r = (sr * alpha + dr * inv) / 255;
        int g = (sg * alpha + dg * inv) / 255;
        int b = (sb * alpha + db * inv) / 255;
        return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }
    /* Premultiplied Porter-Duff source-over accumulation for cached UI overlay */
    int da = (int)((dst >> 24) & 255);
    int oa = alpha + (da * inv) / 255;
    int r  = (sr * alpha + dr * inv) / 255;
    int g  = (sg * alpha + dg * inv) / 255;
    int b  = (sb * alpha + db * inv) / 255;
    if (oa > 255) oa = 255;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return ((uint32_t)oa << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static inline uint32_t blend_px(uint32_t dst, uint32_t src, int alpha)
{
    return blend_px_mode(dst, src, alpha, 0);
}

static void composite_overlay(uint32_t *dst, const uint32_t *ov, int y0, int y1)
{
    for (int y = y0; y < y1; y++) {
        uint32_t *drow = dst + (size_t)y * 1920u;
        const uint32_t *orow = ov + (size_t)y * 1920u;
        for (int x = 0; x < 1920; x++) {
            uint32_t s = orow[x];
            if (!s) continue;
            uint32_t a = s >> 24;
            if (a >= 255u) {
                drow[x] = s;
            } else {
                uint32_t inv = 255u - a;
                uint32_t d = drow[x];
                uint32_t r = ((s >> 16) & 255u) + ((((d >> 16) & 255u) * inv) >> 8);
                uint32_t g = ((s >> 8)  & 255u) + ((((d >> 8)  & 255u) * inv) >> 8);
                uint32_t b = (s & 255u)         + (((d & 255u)         * inv) >> 8);
                if (r > 255u) r = 255u;
                if (g > 255u) g = 255u;
                if (b > 255u) b = 255u;
                drow[x] = 0xff000000u | (r << 16) | (g << 8) | b;
            }
        }
    }
}

static inline uint32_t mix_col(uint32_t a, uint32_t b, int t)
{
    return blend_px(a, b, t);
}

static float sd_round_box(float px, float py, float bx, float by, float r)
{
    float qx = fabsf(px) - bx + r;
    float qy = fabsf(py) - by + r;
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float inner = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (inner < 0.0f ? inner : 0.0f) - r;
}

static void draw_round_rect(SpflCanvas *c, float x, float y, float w, float h, float r, uint32_t col)
{
    int a_base = (int)((col >> 24) & 255);
    if (a_base <= 0) return;
    int x0 = (int)floorf(x - 1.0f), y0 = (int)floorf(y - 1.0f);
    int x1 = (int)ceilf(x + w + 1.0f), y1 = (int)ceilf(y + h + 1.0f);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > c->w) x1 = c->w; if (y1 > c->h) y1 = c->h;
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    float hx = w * 0.5f, hy = h * 0.5f;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = c->px + (size_t)py * (size_t)c->stride;
        for (int px = x0; px < x1; px++) {
            float d = sd_round_box((float)px + 0.5f - cx, (float)py + 0.5f - cy, hx, hy, r);
            if (d <= -0.5f) {
                row[px] = blend_px_mode(row[px], col, a_base, c->alpha_mode);
            } else if (d < 0.5f) {
                int a = (int)((0.5f - d) * (float)a_base);
                row[px] = blend_px_mode(row[px], col, a, c->alpha_mode);
            }
        }
    }
}

static void draw_round_frame(SpflCanvas *c, float x, float y, float w, float h, float r,
                             float thick, uint32_t col_a, uint32_t col_b)
{
    int x0 = (int)floorf(x - thick - 1.0f), y0 = (int)floorf(y - thick - 1.0f);
    int x1 = (int)ceilf(x + w + thick + 1.0f), y1 = (int)ceilf(y + h + thick + 1.0f);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > c->w) x1 = c->w; if (y1 > c->h) y1 = c->h;
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    float hx = w * 0.5f, hy = h * 0.5f;
    float half = thick * 0.5f;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = c->px + (size_t)py * (size_t)c->stride;
        for (int px = x0; px < x1; px++) {
            float d = fabsf(sd_round_box((float)px + 0.5f - cx, (float)py + 0.5f - cy, hx, hy, r)) - half;
            if (d < 0.5f) {
                int t = w > 1.0f ? (int)(((float)px - x) * 255.0f / w) : 0;
                if (t < 0) t = 0; if (t > 255) t = 255;
                uint32_t col = (col_a == col_b) ? col_a : mix_col(col_a, col_b, t);
                int a_base = (int)((col >> 24) & 255);
                int a = d <= -0.5f ? a_base : (int)((0.5f - d) * (float)a_base);
                row[px] = blend_px_mode(row[px], col, a, c->alpha_mode);
            }
        }
    }
}

static void draw_shadow(SpflCanvas *c, float x, float y, float w, float h, float r, float spread, uint32_t col)
{
    int a_max = (int)((col >> 24) & 255);
    if (a_max <= 0 || spread <= 0.0f) return;
    int x0 = (int)floorf(x - spread), y0 = (int)floorf(y - spread);
    int x1 = (int)ceilf(x + w + spread), y1 = (int)ceilf(y + h + spread);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > c->w) x1 = c->w; if (y1 > c->h) y1 = c->h;
    float cx = x + w * 0.5f, cy = y + h * 0.5f;
    float hx = w * 0.5f, hy = h * 0.5f;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = c->px + (size_t)py * (size_t)c->stride;
        for (int px = x0; px < x1; px++) {
            float d = sd_round_box((float)px + 0.5f - cx, (float)py + 0.5f - cy, hx, hy, r);
            if (d > 0.0f && d < spread) {
                float k = 1.0f - (d / spread);
                int a = (int)(k * k * (float)a_max);
                row[px] = blend_px_mode(row[px], col, a, c->alpha_mode);
            }
        }
    }
}

static void draw_circle(SpflCanvas *c, float cx, float cy, float r, uint32_t col)
{
    int a_base = (int)((col >> 24) & 255);
    int x0 = (int)floorf(cx - r - 1.0f), y0 = (int)floorf(cy - r - 1.0f);
    int x1 = (int)ceilf(cx + r + 1.0f), y1 = (int)ceilf(cy + r + 1.0f);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > c->w) x1 = c->w; if (y1 > c->h) y1 = c->h;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = c->px + (size_t)py * (size_t)c->stride;
        float dy = (float)py + 0.5f - cy;
        for (int px = x0; px < x1; px++) {
            float dx = (float)px + 0.5f - cx;
            float d = sqrtf(dx * dx + dy * dy) - r;
            if (d <= -0.5f) row[px] = blend_px_mode(row[px], col, a_base, c->alpha_mode);
            else if (d < 0.5f) row[px] = blend_px_mode(row[px], col, (int)((0.5f - d) * (float)a_base), c->alpha_mode);
        }
    }
}

static void draw_ring(SpflCanvas *c, float cx, float cy, float r, float thick, uint32_t col)
{
    int a_base = (int)((col >> 24) & 255);
    float half = thick * 0.5f;
    float outer = r + half + 1.0f;
    int x0 = (int)floorf(cx - outer), y0 = (int)floorf(cy - outer);
    int x1 = (int)ceilf(cx + outer), y1 = (int)ceilf(cy + outer);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 > c->w) x1 = c->w; if (y1 > c->h) y1 = c->h;
    for (int py = y0; py < y1; py++) {
        uint32_t *row = c->px + (size_t)py * (size_t)c->stride;
        float dy = (float)py + 0.5f - cy;
        for (int px = x0; px < x1; px++) {
            float dx = (float)px + 0.5f - cx;
            float d = fabsf(sqrtf(dx * dx + dy * dy) - r) - half;
            if (d <= -0.5f) row[px] = blend_px_mode(row[px], col, a_base, c->alpha_mode);
            else if (d < 0.5f) row[px] = blend_px_mode(row[px], col, (int)((0.5f - d) * (float)a_base), c->alpha_mode);
        }
    }
}

static void draw_line(SpflCanvas *c, float x1, float y1, float x2, float y2, float thick, uint32_t col)
{
    int a_base = (int)((col >> 24) & 255);
    float half = thick * 0.5f;
    float minx = (x1 < x2 ? x1 : x2) - half - 1.0f;
    float maxx = (x1 > x2 ? x1 : x2) + half + 1.0f;
    float miny = (y1 < y2 ? y1 : y2) - half - 1.0f;
    float maxy = (y1 > y2 ? y1 : y2) + half + 1.0f;
    int ix0 = (int)floorf(minx), iy0 = (int)floorf(miny);
    int ix1 = (int)ceilf(maxx),  iy1 = (int)ceilf(maxy);
    if (ix0 < 0) ix0 = 0; if (iy0 < 0) iy0 = 0;
    if (ix1 > c->w) ix1 = c->w; if (iy1 > c->h) iy1 = c->h;
    float vx = x2 - x1, vy = y2 - y1;
    float len2 = vx * vx + vy * vy;
    if (len2 < 1e-6f) { draw_circle(c, x1, y1, half, col); return; }
    for (int py = iy0; py < iy1; py++) {
        uint32_t *row = c->px + (size_t)py * (size_t)c->stride;
        for (int px = ix0; px < ix1; px++) {
            float wx = (float)px + 0.5f - x1, wy = (float)py + 0.5f - y1;
            float t = (wx * vx + wy * vy) / len2;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
            float dx = wx - t * vx, dy = wy - t * vy;
            float d = sqrtf(dx * dx + dy * dy) - half;
            if (d <= -0.5f) row[px] = blend_px_mode(row[px], col, a_base, c->alpha_mode);
            else if (d < 0.5f) row[px] = blend_px_mode(row[px], col, (int)((0.5f - d) * (float)a_base), c->alpha_mode);
        }
    }
}

/* ---- TrueType Font Rendering (stb_truetype with subpixel + UTF-8 + crisp drop shadow) ---- */
static void font_load(SpflFont *f, const char *path)
{
    memset(f, 0, sizeof(*f));
    f->ttf_data = read_whole_file(path, 16u << 20, &f->ttf_len);
    if (f->ttf_data && stbtt_InitFont(&f->info, f->ttf_data, stbtt_GetFontOffsetForIndex(f->ttf_data, 0))) {
        f->loaded = 1;
    } else {
        free(f->ttf_data);
        f->ttf_data = NULL;
    }
}

static void font_free(SpflFont *f)
{
    free(f->ttf_data);
    memset(f, 0, sizeof(*f));
}

static int next_utf8(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    if (!*p) return 0;
    if (p[0] < 0x80) { *s += 1; return p[0]; }
    if ((p[0] & 0xe0) == 0xc0 && p[1]) { *s += 2; return ((p[0] & 0x1f) << 6) | (p[1] & 0x3f); }
    if ((p[0] & 0xf0) == 0xe0 && p[1] && p[2]) {
        *s += 3;
        return ((p[0] & 0x0f) << 12) | ((p[1] & 0x3f) << 6) | (p[2] & 0x3f);
    }
    *s += 1;
    return p[0];
}

static float measure_text(const SpflFont *f, float px_height, const char *text)
{
    if (!f->loaded || !text) return 0.0f;
    float scale = stbtt_ScaleForPixelHeight(&f->info, px_height);
    float w = 0.0f;
    const char *p = text;
    int prev = 0, cp;
    while ((cp = next_utf8(&p)) != 0) {
        if (prev) w += (float)stbtt_GetCodepointKernAdvance(&f->info, prev, cp) * scale;
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&f->info, cp, &adv, &lsb);
        w += (float)adv * scale;
        prev = cp;
    }
    return w;
}

static void draw_text_pass(SpflCanvas *c, const SpflFont *f, float px_height, float xpos, int baseline_y,
                           uint32_t col, const char *text)
{
    float scale = stbtt_ScaleForPixelHeight(&f->info, px_height);
    int a_base = (int)((col >> 24) & 255);
    const char *p = text;
    int prev = 0, cp;
    while ((cp = next_utf8(&p)) != 0) {
        if (prev) xpos += (float)stbtt_GetCodepointKernAdvance(&f->info, prev, cp) * scale;
        int adv = 0, lsb = 0, gw = 0, gh = 0, xoff = 0, yoff = 0;
        stbtt_GetCodepointHMetrics(&f->info, cp, &adv, &lsb);
        float shift_x = xpos - floorf(xpos);
        uint8_t *bmp = stbtt_GetCodepointBitmapSubpixel(&f->info, scale, scale, shift_x, 0.0f,
                                                        cp, &gw, &gh, &xoff, &yoff);
        if (bmp) {
            int dx0 = (int)floorf(xpos) + xoff;
            int dy0 = baseline_y + yoff;
            for (int gy = 0; gy < gh; gy++) {
                int py = dy0 + gy;
                if (py < 0 || py >= c->h) continue;
                uint32_t *row = c->px + (size_t)py * (size_t)c->stride;
                for (int gx = 0; gx < gw; gx++) {
                    int px = dx0 + gx;
                    if (px < 0 || px >= c->w) continue;
                    int cov = bmp[gy * gw + gx];
                    if (cov) {
                        /* Slight gamma lift for crisp anti-aliased bright text on dark glass */
                        int boosted = cov + ((cov * (255 - cov)) >> 9);
                        if (boosted > 255) boosted = 255;
                        row[px] = blend_px_mode(row[px], col, (boosted * a_base) / 255, c->alpha_mode);
                    }
                }
            }
            stbtt_FreeBitmap(bmp, NULL);
        }
        xpos += (float)adv * scale;
        prev = cp;
    }
}

static void draw_text(SpflCanvas *c, const SpflFont *f, float px_height, int x, int baseline_y,
                      uint32_t col, const char *text, int center)
{
    if (!f->loaded || !text || !text[0]) return;
    float xpos = (float)x;
    if (center) xpos -= measure_text(f, px_height, text) * 0.5f;
    /* Subtle 2px dark shadow for razor-sharp legibility on TV */
    draw_text_pass(c, f, px_height, xpos, baseline_y + 2, rgba(0, 0, 0, 145), text);
    draw_text_pass(c, f, px_height, xpos, baseline_y, col, text);
}

/* ---- Pure-C Animated Per-Game Splash Screen (960x540 raw BGRX8, 30 FPS, zero malloc) ---- */
enum { SPFL_SPLASH_W = 960, SPFL_SPLASH_H = 540 };
static uint32_t g_splash_base[SPFL_SPLASH_W * SPFL_SPLASH_H];
static uint32_t g_splash_work[SPFL_SPLASH_W * SPFL_SPLASH_H];
static int g_splash_ready;
static int g_splash_is_pes21;

static inline uint32_t add_glow_px(uint32_t dst, int ar, int ag, int ab)
{
    int r = (int)((dst >> 16) & 255) + ar;
    int g = (int)((dst >> 8)  & 255) + ag;
    int b = (int)(dst & 255) + ab;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static void splash_add_orb(uint32_t *buf, float cx, float cy, float rad, int cr, int cg, int cb, float strength)
{
    int x0 = (int)(cx - rad), x1 = (int)(cx + rad);
    int y0 = (int)(cy - rad), y1 = (int)(cy + rad);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= SPFL_SPLASH_W) x1 = SPFL_SPLASH_W - 1;
    if (y1 >= SPFL_SPLASH_H) y1 = SPFL_SPLASH_H - 1;
    float inv_r2 = 1.0f / (rad * rad + 0.001f);
    for (int y = y0; y <= y1; y++) {
        float dy = (float)y - cy;
        uint32_t *row = buf + (size_t)y * SPFL_SPLASH_W;
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x - cx;
            float d2 = (dx * dx + dy * dy) * inv_r2;
            if (d2 >= 1.0f) continue;
            float f = (1.0f - d2);
            f = f * f * strength;
            row[x] = add_glow_px(row[x], (int)(cr * f), (int)(cg * f), (int)(cb * f));
        }
    }
}

static void splash_add_star(uint32_t *buf, float cx, float cy, float len, int cr, int cg, int cb, float strength)
{
    if (strength <= 0.01f) return;
    int icx = (int)cx, icy = (int)cy, ilen = (int)len;
    for (int d = -ilen; d <= ilen; d++) {
        float f = 1.0f - fabsf((float)d) / (len + 0.001f);
        f = f * f * strength;
        int ar = (int)(cr * f), ag = (int)(cg * f), ab = (int)(cb * f);
        int xh = icx + d, yv = icy + d;
        if (xh >= 0 && xh < SPFL_SPLASH_W && icy >= 0 && icy < SPFL_SPLASH_H)
            buf[(size_t)icy * SPFL_SPLASH_W + (size_t)xh] = add_glow_px(buf[(size_t)icy * SPFL_SPLASH_W + (size_t)xh], ar, ag, ab);
        if (icx >= 0 && icx < SPFL_SPLASH_W && yv >= 0 && yv < SPFL_SPLASH_H)
            buf[(size_t)yv * SPFL_SPLASH_W + (size_t)icx] = add_glow_px(buf[(size_t)yv * SPFL_SPLASH_W + (size_t)icx], ar, ag, ab);
    }
    splash_add_orb(buf, cx, cy, len * 0.45f, cr, cg, cb, strength * 0.75f);
}

void spfl27_splash_free(void)
{
    g_splash_ready = 0;
}

const uint32_t *spfl27_splash_next(const char *app, uint32_t step)
{
    const size_t bytes = sizeof(g_splash_base);
    if (!g_splash_ready) {
        g_splash_ready = 1;
        g_splash_is_pes21 = 0;
        {
            size_t clen = 0;
            uint8_t *cbuf = read_whole_file("/data/spfl27/active_game.txt", 64, &clen);
            if (!cbuf) cbuf = read_whole_file("/data/spfl27/settings.cfg", 4096, &clen);
            if (cbuf) {
                if (cbuf[0] == '1' || strstr((const char *)cbuf, "active_game=1")) g_splash_is_pes21 = 1;
                free(cbuf);
            }
        }
        int loaded = 0;
        if (app && app[0]) {
            char p[SPFL_PATH];
            snprintf(p, sizeof(p), "%s/sce_sys/%s", app,
                     g_splash_is_pes21 ? "splash_pes21.bin" : "splash.bin");
            int fd = open(p, O_RDONLY);
            if (fd < 0 && g_splash_is_pes21) {
                snprintf(p, sizeof(p), "%s/sce_sys/splash.bin", app);
                fd = open(p, O_RDONLY);
            }
            if (fd >= 0) {
                size_t got = 0;
                while (got < bytes) {
                    ssize_t r = read(fd, (uint8_t *)g_splash_base + got, bytes - got);
                    if (r <= 0) break;
                    got += (size_t)r;
                }
                close(fd);
                if (got == bytes) loaded = 1;
            }
        }
        if (!loaded) {
            uint32_t top = g_splash_is_pes21 ? rgba(22, 10, 20, 255) : rgba(9, 20, 30, 255);
            uint32_t bot = g_splash_is_pes21 ? rgba(14, 18, 38, 255) : rgba(11, 38, 28, 255);
            for (int y = 0; y < SPFL_SPLASH_H; y++) {
                int t = (y * 255) / SPFL_SPLASH_H;
                uint32_t col = mix_col(top, bot, t);
                uint32_t *row = g_splash_base + (size_t)y * SPFL_SPLASH_W;
                for (int x = 0; x < SPFL_SPLASH_W; x++) row[x] = col;
            }
        }
    }

    memcpy(g_splash_work, g_splash_base, bytes);
    float t = (float)step * 0.033f;
    float breathe = 0.55f + 0.45f * sinf(t * 2.6f);

    /* 1. Metallic Gleam + Star Glint across the 3-tier title (x=190..770, y=135..295) */
    float sweep = fmodf(t * 0.48f, 1.25f);
    if (sweep < 1.0f) {
        float sx = 175.0f + sweep * 610.0f;
        for (int y = 135; y <= 295; y++) {
            uint32_t *row = g_splash_work + (size_t)y * SPFL_SPLASH_W;
            float diag = sx + ((float)y - 215.0f) * 0.58f;
            int x0 = (int)(diag - 68.0f), x1 = (int)(diag + 68.0f);
            if (x0 < 185) x0 = 185;
            if (x1 > 775) x1 = 775;
            for (int x = x0; x <= x1; x++) {
                uint32_t px = row[x];
                int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
                int hit = g_splash_is_pes21 ? (r > 135 && g > 85) : (r > 110 && g > 135 && b > 135);
                if (hit) {
                    float d = fabsf((float)x - diag) / 68.0f;
                    float aura = (1.0f - d); aura = aura * aura;
                    float core = d < 0.28f ? (1.0f - d / 0.28f) : 0.0f;
                    core = core * core;
                    int ar = g_splash_is_pes21 ? (int)(120.0f * aura + 155.0f * core) : (int)(75.0f * aura + 150.0f * core);
                    int ag = g_splash_is_pes21 ? (int)(92.0f  * aura + 135.0f * core) : (int)(135.0f * aura + 158.0f * core);
                    int ab = g_splash_is_pes21 ? (int)(40.0f  * aura + 85.0f  * core) : (int)(145.0f * aura + 158.0f * core);
                    row[x] = add_glow_px(px, ar, ag, ab);
                }
            }
        }
        if (sx > 210.0f && sx < 750.0f) {
            float sp = sinf(sweep * 3.14159f);
            splash_add_star(g_splash_work, sx, 175.0f + 16.0f * sinf(sweep * 9.0f), 16.0f,
                            g_splash_is_pes21 ? 255 : 185,
                            g_splash_is_pes21 ? 225 : 250,
                            g_splash_is_pes21 ? 140 : 255,
                            0.85f * sp);
        }
    }

    /* 2. Flowing Twin Energy Trails along the pitch */
    for (int s = 0; s < 2; s++) {
        float phase = fmodf(t * (s == 0 ? 0.36f : 0.29f) + (float)s * 0.52f, 1.0f);
        float head_x = 55.0f + phase * 850.0f;
        for (int i = 0; i < 38; i++) {
            float tr = (float)i / 38.0f;
            float x = head_x - (float)i * 6.0f;
            if (x < 40.0f || x > 920.0f) continue;
            float nx = (x - 480.0f) / 480.0f;
            float y = (s == 0)
                ? (378.0f + 42.0f * sinf(nx * 3.4f + 0.4f) - 18.0f * cosf(nx * 2.0f))
                : (394.0f - 30.0f * sinf(nx * 2.9f - 0.8f) + 12.0f * sinf(nx * 5.0f + t * 1.4f));
            float fade = (1.0f - tr) * (1.0f - tr);
            float rad = 3.5f + 7.5f * (1.0f - tr);
            if (g_splash_is_pes21) {
                splash_add_orb(g_splash_work, x, y, rad,
                               s == 0 ? 250 : 235, s == 0 ? 185 : 55, s == 0 ? 55 : 95,
                               0.32f * fade);
            } else {
                splash_add_orb(g_splash_work, x, y, rad,
                               s == 0 ? 40 : 65, s == 0 ? 245 : 220, s == 0 ? 210 : 255,
                               0.32f * fade);
            }
        }
    }

    /* 3. Gentle Rising Stadium Light Motes */
    for (int m = 0; m < 16; m++) {
        float seed = (float)m * 1.6180339f;
        float life = fmodf(t * (0.14f + 0.01f * (float)(m % 5)) + seed, 1.0f);
        float mx = 80.0f + fmodf(seed * 317.0f, 800.0f) + sinf(t * 1.4f + seed * 6.0f) * 12.0f;
        float my = 465.0f - life * 220.0f;
        float alpha = sinf(life * 3.14159f) * 0.50f * (0.75f + 0.25f * breathe);
        splash_add_orb(g_splash_work, mx, my, 4.0f,
                       g_splash_is_pes21 ? 255 : 75,
                       g_splash_is_pes21 ? 200 : 245,
                       g_splash_is_pes21 ? 85  : 220,
                       alpha);
    }

    return g_splash_work;
}

/* ---- Direct 48 kHz Stereo PCM WAV Background Music Playlist Player (up to 3 tracks) ---- */
enum { BGM_GRAIN = 256, BGM_RATE = 48000, BGM_VOL_0DB = 0x8000, BGM_LEVEL_PCT = 75, BGM_MAX_TRACKS = 3 };
static pthread_t g_bgm_thread;
static atomic_int g_bgm_stop;
static atomic_int g_bgm_skip;
static atomic_int g_bgm_cur_idx;
static atomic_int g_bgm_single_track; /* -1 = playlist, 0..2 = loop that track */
static atomic_int g_bgm_jump_to;      /* -1 = none, 0..2 = jump immediately */
static int g_bgm_running;
static int g_bgm_count;
static char g_bgm_tracks[BGM_MAX_TRACKS][SPFL_PATH];

static int wav_find_data(FILE *fp, long *data_start, uint32_t *data_size)
{
    uint8_t hdr[12];
    if (fread(hdr, 1, 12, fp) != 12) return -1;
    if (memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) return -1;
    for (;;) {
        uint8_t ch[8];
        if (fread(ch, 1, 8, fp) != 8) return -1;
        uint32_t sz = (uint32_t)ch[4] | ((uint32_t)ch[5] << 8) | ((uint32_t)ch[6] << 16) | ((uint32_t)ch[7] << 24);
        if (memcmp(ch, "data", 4) == 0) {
            *data_start = ftell(fp);
            *data_size = sz;
            return 0;
        }
        if (fseek(fp, (long)(sz + (sz & 1u)), SEEK_CUR) != 0) return -1;
    }
}

static FILE *bgm_open_track(int idx, long *data_start, uint32_t *data_size)
{
    if (idx < 0 || idx >= g_bgm_count) return NULL;
    FILE *fp = fopen(g_bgm_tracks[idx], "rb");
    if (!fp) return NULL;
    if (wav_find_data(fp, data_start, data_size) != 0 || *data_size < BGM_GRAIN * 4u) {
        fclose(fp);
        return NULL;
    }
    return fp;
}

static void *bgm_worker(void *arg)
{
    (void)arg;
    int idx = atomic_load(&g_bgm_cur_idx) % g_bgm_count;
    long data_start = 0;
    uint32_t data_size = 0, left = 0;
    FILE *fp = bgm_open_track(idx, &data_start, &data_size);
    PwAudioPs5Ops ops;
    int16_t grain[BGM_GRAIN * 2];
    int port = -1, gain = 0;

    if (!fp) return NULL;
    left = data_size;

    if (pw_audio_ps5_platform_ops(&ops) == PW_OK && ops.init() >= 0) {
        port = ops.open(0xff, 0, 0, BGM_GRAIN, BGM_RATE, 1);
        if (port >= 0) {
            int32_t vols[8];
            for (int i = 0; i < 8; i++) vols[i] = BGM_VOL_0DB;
            (void)ops.volume(port, 3, vols);
        }
    }
    while (port >= 0) {
        int stopping = atomic_load(&g_bgm_stop);
        if (stopping && !gain) break;
        int jump = atomic_exchange(&g_bgm_jump_to, -1);
        int skip = atomic_exchange(&g_bgm_skip, 0);
        if (jump >= 0 && jump < g_bgm_count) {
            idx = jump;
            atomic_store(&g_bgm_cur_idx, idx);
            FILE *nfp = bgm_open_track(idx, &data_start, &data_size);
            if (nfp) { fclose(fp); fp = nfp; left = data_size; gain = 0; }
        } else if (skip != 0 && g_bgm_count > 1) {
            idx = (idx + skip + g_bgm_count * 16) % g_bgm_count;
            atomic_store(&g_bgm_cur_idx, idx);
            FILE *nfp = bgm_open_track(idx, &data_start, &data_size);
            if (nfp) {
                fclose(fp);
                fp = nfp;
                left = data_size;
                gain = 0;
            }
        }
        uint8_t *dst = (uint8_t *)grain;
        size_t need = BGM_GRAIN * 4u;
        while (need > 0) {
            if (left == 0) {
                int single = atomic_load(&g_bgm_single_track);
                if (single < 0 && g_bgm_count > 1) {
                    idx = (idx + 1) % g_bgm_count;
                    atomic_store(&g_bgm_cur_idx, idx);
                    FILE *nfp = bgm_open_track(idx, &data_start, &data_size);
                    if (nfp) { fclose(fp); fp = nfp; left = data_size; gain = 0; }
                    else     { fseek(fp, data_start, SEEK_SET); left = data_size; }
                } else {
                    fseek(fp, data_start, SEEK_SET);
                    left = data_size;
                }
            }
            size_t chunk = need < left ? need : left;
            size_t got = fread(dst, 1, chunk, fp);
            if (got == 0) { left = 0; break; }
            dst += got;
            need -= got;
            left -= (uint32_t)got;
        }
        if (need > 0) break;
        for (int i = 0; i < BGM_GRAIN; i++) {
            if (stopping) { if (gain) gain--; }
            else if (gain < 4800) gain++;
            for (int c = 0; c < 2; c++) {
                grain[i * 2 + c] = (int16_t)((int64_t)grain[i * 2 + c] * gain * BGM_LEVEL_PCT / 480000);
            }
        }
        if (ops.output(port, grain) < 0) break;
    }
    if (port >= 0) {
        (void)ops.output(port, NULL);
        (void)ops.close(port);
    }
    fclose(fp);
    return NULL;
}

static void bgm_start(const char *app)
{
    if (g_bgm_running || !app || !app[0]) return;
    static const char *const names[BGM_MAX_TRACKS] = { "bgm.wav", "bgm2.wav", "bgm3.wav" };
    g_bgm_count = 0;
    for (int i = 0; i < BGM_MAX_TRACKS; i++) {
        char p[SPFL_PATH];
        snprintf(p, sizeof(p), "%s/sce_sys/%s", app, names[i]);
        if (access(p, R_OK) == 0) {
            snprintf(g_bgm_tracks[g_bgm_count++], SPFL_PATH, "%s", p);
        }
    }
    if (g_bgm_count == 0) return;
    atomic_store(&g_bgm_stop, 0);
    atomic_store(&g_bgm_skip, 0);
    if (pthread_create(&g_bgm_thread, NULL, bgm_worker, NULL) == 0) g_bgm_running = 1;
}

static int bgm_skip_track(int delta)
{
    if (!g_bgm_running || g_bgm_count <= 1) return -1;
    int next = (atomic_load(&g_bgm_cur_idx) + delta + g_bgm_count * 16) % g_bgm_count;
    atomic_fetch_add(&g_bgm_skip, delta);
    return next + 1;
}

static void bgm_stop(void)
{
    if (!g_bgm_running) return;
    atomic_store(&g_bgm_stop, 1);
    (void)pthread_join(g_bgm_thread, NULL);
    g_bgm_running = 0;
}

/* ---- Settings persistence (/data/spfl27/settings.cfg + WECF settings.dat) ---- */
static void bgm_apply_mode(const char *app, int mode)
{
    if (mode != 0) {
        bgm_stop();
        return;
    }
    atomic_store(&g_bgm_single_track, 0);
    if (!g_bgm_running) {
        atomic_store(&g_bgm_cur_idx, 0);
        atomic_store(&g_bgm_jump_to, -1);
        bgm_start(app);
    }
}

static void default_config(SpflConfig *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->res_idx = SPFL_RES_DEFAULT;
    cfg->framegen = 0;
    cfg->fps_ingame = 1;
    cfg->fps_replay = 1;
    cfg->hdr = 1;
    cfg->vsync = 1;
    cfg->fps_hud = 0;
    cfg->af16 = 1;
    cfg->online_mode = 0;
    cfg->sider_on = 1;
    cfg->bgm_mode = 0;
}

static int load_active_game(const char *root)
{
    char path[SPFL_PATH];
    size_t len = 0;
    snprintf(path, sizeof(path), "%s/active_game.txt", root);
    uint8_t *buf = read_whole_file(path, 64, &len);
    if (buf) {
        int g = (buf[0] == '1') ? GAME_PES21 : GAME_FL27;
        free(buf);
        return g;
    }
    snprintf(path, sizeof(path), "%s/settings.cfg", root);
    buf = read_whole_file(path, 4096, &len);
    if (buf) {
        int g = strstr((const char *)buf, "active_game=1") ? GAME_PES21 : GAME_FL27;
        free(buf);
        return g;
    }
    return GAME_FL27;
}

static void save_active_game(const char *root, int game)
{
    char path[SPFL_PATH];
    const char *txt = (game == GAME_PES21) ? "1\n" : "0\n";
    mkdirs(root);
    snprintf(path, sizeof(path), "%s/active_game.txt", root);
    (void)write_whole_file(path, txt, strlen(txt));
}

static void load_saved_config(const char *root, int game, SpflConfig *cfg)
{
    char path[SPFL_PATH];
    size_t len = 0;
    uint8_t *buf;
    int is_pes21 = (game == GAME_PES21);

    default_config(cfg);
    cfg->active_game = is_pes21 ? GAME_PES21 : GAME_FL27;

    if (is_pes21) {
        snprintf(path, sizeof(path),
                 "%s/prefixes/" SPFL_PREFIX_ID "/drive_c/users/prospero/Documents/KONAMI/eFootball PES 2021 SEASON UPDATE/settings.dat",
                 root);
    } else {
        snprintf(path, sizeof(path),
                 "%s/prefixes/" SPFL_PREFIX_ID "/drive_c/users/prospero/Documents/SPGAME/Football Life/settings.dat",
                 root);
    }
    buf = read_whole_file(path, 65536, &len);
    if (buf && len >= 20) {
        uint32_t flags = 0, w = 0, h = 0;
        memcpy(&flags, buf + 8, 4);
        memcpy(&w, buf + 12, 4);
        memcpy(&h, buf + 16, 4);
        for (int i = 0; i < SPFL_RES_COUNT; i++) {
            if (g_resolutions[i].w == w && g_resolutions[i].h == h) { cfg->res_idx = i; break; }
        }
        cfg->fps_ingame = (flags & 0x0004u) ? 1 : 0;
        cfg->fps_replay = (flags & 0x0008u) ? 1 : 0;
        cfg->hdr        = (flags & 0x0100u) ? 1 : 0;
        if (flags & 0x0200u)      cfg->vsync = 0;
        else if (flags & 0x0800u) cfg->vsync = 2;
        else                      cfg->vsync = 1;
    }
    free(buf);

    snprintf(path, sizeof(path), "%s/%s", root, is_pes21 ? "settings_pes21.cfg" : "settings.cfg");
    buf = read_whole_file(path, 4096, &len);
    if (buf) {
        const char *s = (const char *)buf;
        if (strstr(s, "frame_generation=1")) cfg->framegen = 1;
        if (strstr(s, "fps_hud=3"))          cfg->fps_hud = 3;
        else if (strstr(s, "fps_hud=2"))     cfg->fps_hud = 2;
        else if (strstr(s, "fps_hud=1"))     cfg->fps_hud = 1;
        if (strstr(s, "af16=0"))             cfg->af16 = 0;
        if (strstr(s, "online_mode=2"))      cfg->online_mode = 2;
        else if (!is_pes21 && strstr(s, "online_mode=1")) cfg->online_mode = 1;
        const char *up = strstr(s, "udp_port=");
        if (up) {
            uint32_t port = (uint32_t)strtoul(up + 9, NULL, 10);
            for (int i = 0; i < SPFL_UDP_PORT_COUNT; i++) {
                if (g_udp_ports[i] == port) { cfg->udp_port_idx = i; break; }
            }
        }
        cfg->voice_chat = 1;
        if (strstr(s, "voice_chat=0"))       cfg->voice_chat = 0;
        else if (strstr(s, "voice_chat=2"))  cfg->voice_chat = 2;
        if (strstr(s, "sider_on=0"))         cfg->sider_on = 0;
        if (strstr(s, "bgm_mode=4") || strstr(s, "bgm_mute=1")) cfg->bgm_mode = 1;
        else cfg->bgm_mode = 0;
        if (strstr(s, "quick_launch=1"))     cfg->quick_launch = 1;
        free(buf);
    }
}

static void save_config_files(const char *root, const char *app, const SpflConfig *cfg)
{
    char cfg_path[SPFL_PATH], dxvk_path[SPFL_PATH], doc_dir[SPFL_PATH], dst_dat[SPFL_PATH], src_dat[SPFL_PATH];
    int is_pes21 = (cfg->active_game == GAME_PES21);
    const SpflRes *res = &g_resolutions[(cfg->res_idx >= 0 && cfg->res_idx < SPFL_RES_COUNT)
                                        ? cfg->res_idx : SPFL_RES_DEFAULT];
    char cfg_txt[512];
    uint32_t udp_port = g_udp_ports[(cfg->udp_port_idx >= 0 && cfg->udp_port_idx < SPFL_UDP_PORT_COUNT)
                                    ? cfg->udp_port_idx : 0];
    snprintf(cfg_txt, sizeof(cfg_txt),
             "frame_generation=%d\nwidth=%u\nheight=%u\nfps_hud=%d\naf16=%d\nonline_mode=%d\nudp_port=%u\nvoice_chat=%d\nsider_on=%d\nbgm_mute=%d\nquick_launch=%d\n",
             cfg->framegen ? 1 : 0, res->w, res->h,
             cfg->fps_hud, cfg->af16 ? 1 : 0,
             cfg->online_mode, udp_port, cfg->voice_chat, cfg->sider_on ? 1 : 0,
             cfg->bgm_mode ? 1 : 0, cfg->quick_launch ? 1 : 0);
    mkdirs(root);
    snprintf(cfg_path, sizeof(cfg_path), "%s/%s", root, is_pes21 ? "settings_pes21.cfg" : "settings.cfg");
    (void)write_whole_file(cfg_path, cfg_txt, strlen(cfg_txt));
    save_active_game(root, cfg->active_game);

    snprintf(dxvk_path, sizeof(dxvk_path), "%s/dxvk.conf", root);
    if (cfg->af16) {
        const char *dxvk_txt = "d3d11.samplerAnisotropy = 16\n";
        (void)write_whole_file(dxvk_path, dxvk_txt, strlen(dxvk_txt));
    } else {
        (void)unlink(dxvk_path);
    }

    if (is_pes21) {
        snprintf(doc_dir, sizeof(doc_dir),
                 "%s/prefixes/" SPFL_PREFIX_ID "/drive_c/users/prospero/Documents/KONAMI/eFootball PES 2021 SEASON UPDATE",
                 root);
    } else {
        snprintf(doc_dir, sizeof(doc_dir),
                 "%s/prefixes/" SPFL_PREFIX_ID "/drive_c/users/prospero/Documents/SPGAME/Football Life",
                 root);
    }
    snprintf(dst_dat, sizeof(dst_dat), "%s/settings.dat", doc_dir);
    snprintf(src_dat, sizeof(src_dat), "%s/runtime/default_settings.dat", app);
    const char *load_from = file_exists(dst_dat) ? dst_dat : src_dat;
    size_t len = 0;
    uint8_t *dat = read_whole_file(load_from, 65536, &len);
    if (dat && len >= 20) {
        uint32_t flags = 0;
        memcpy(&flags, dat + 8, 4);
        flags &= ~0x0f0fu;
        flags |= 0x0001u; /* Full Screen */
        if (cfg->vsync != 0) flags |= 0x0002u;
        if (cfg->fps_ingame) flags |= 0x0004u;
        if (cfg->fps_replay) flags |= 0x0008u;
        if (cfg->hdr)        flags |= 0x0100u;
        if (cfg->vsync == 0)      flags |= 0x0200u;
        else if (cfg->vsync == 2) flags |= 0x0800u;
        else                      flags |= 0x0400u;
        /* Bit 4 (0x0010) is XInput (always ON); Bit 6 (0x0040) is Auto UDP:
         * clear bit 6 when user picks a manual port (e.g. 10000). */
        flags |= 0x0010u;
        if (cfg->udp_port_idx != 0) flags &= ~0x0040u;
        else                        flags |=  0x0040u;
        memcpy(dat + 8,  &flags,  4);
        memcpy(dat + 12, &res->w, 4);
        memcpy(dat + 16, &res->h, 4);
        if (len >= 0x24) {
            uint32_t udp_port2 = udp_port + 1;
            memcpy(dat + 0x1c, &udp_port,  4);
            memcpy(dat + 0x20, &udp_port2, 4);
        }
        mkdirs(doc_dir);
        (void)write_whole_file(dst_dat, dat, len);
    }
    free(dat);
}

/* Called from wine64_main.c right before starting Wine in game mode. */
void spfl27_apply_game_env(const char *root)
{
    SpflConfig cfg;
    char dxvk_path[SPFL_PATH];
    int game = load_active_game(root);
    load_saved_config(root, game, &cfg);
    setenv("CPU_TOPOLOGY", "4:0,1,2,3", 1);
    setenv("WINE_PS5_SUD", "1", 1);
    setenv("PW_PC5_STRETCH", "1", 1);
    setenv("WINE_PS5_SPEAKERS", "2", 1);
    setenv("WINE_PS5_CURSOR_IDLE_MS", "5000", 1);
    setenv("WINE_D3D_CONFIG", "renderer=vulkan", 1);
    {
        /* Detect real PS5 LAN IPv4 (zero packets sent) for Wine nsi.dll P2P online. */
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s >= 0) {
            struct sockaddr_in dst, local;
            memset(&dst, 0, sizeof(dst));
            memset(&local, 0, sizeof(local));
            dst.sin_family = AF_INET;
            dst.sin_port = htons(53);
            dst.sin_addr.s_addr = htonl(0x08080808u); /* 8.8.8.8 */
            socklen_t sl = sizeof(local);
            if (connect(s, (struct sockaddr *)&dst, sizeof(dst)) == 0 &&
                getsockname(s, (struct sockaddr *)&local, &sl) == 0 &&
                local.sin_addr.s_addr != 0) {
                const uint8_t *b = (const uint8_t *)&local.sin_addr.s_addr;
                char ip[32];
                snprintf(ip, sizeof(ip), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
                setenv("WINE_PS5_LAN_IP", ip, 1);
            }
            close(s);
        }
    }
    unsetenv("DXVK_HUD");
    {
        char hud_buf[8];
        snprintf(hud_buf, sizeof(hud_buf), "%d", cfg.fps_hud);
        setenv("SPFL_FPS_HUD", hud_buf, 1);
    }
    {
        char om_buf[8];
        snprintf(om_buf, sizeof(om_buf), "%d", cfg.online_mode);
        setenv("SPFL_ONLINE_MODE", om_buf, 1);
    }
    setenv("SPFL_LOAD_SIDER", (cfg.sider_on || (game == GAME_FL27 && cfg.online_mode == 2)) ? "1" : "0", 1);
    setenv("SPFL_PESBUL_PES21", (game == GAME_PES21 && cfg.online_mode == 2) ? "1" : "0", 1);
    setenv("SPFL_PESBUL_IP", "151.247.209.104", 1);
    setenv("SPFL_VOICE_CHAT", (cfg.voice_chat > 0 && cfg.online_mode > 0) ? (cfg.voice_chat == 2 ? "2" : "1") : "0", 1);
    if (cfg.voice_chat > 0 && cfg.online_mode > 0) {
        char pdir[SPFL_PATH], gdir[SPFL_PATH];
        snprintf(pdir, sizeof(pdir), "%s/prefixes/%s", root, SPFL_PREFIX_ID);
        snprintf(gdir, sizeof(gdir), "%s/game/%s", root,
                 game == GAME_PES21 ? "eFootball PES 2021" : "SP Football Life 2027");
        spfl_voice_start(pdir, gdir, cfg.voice_chat);
    }
    snprintf(dxvk_path, sizeof(dxvk_path), "%s/dxvk.conf", root);
    if (cfg.af16 && file_exists(dxvk_path)) setenv("DXVK_CONFIG_FILE", dxvk_path, 1);
    else                                    unsetenv("DXVK_CONFIG_FILE");
    if (cfg.framegen) {
        setenv("PW_PC5_FRAMEGEN", "1", 1);
        setenv("PW_PC5_HIGH_REFRESH", "1", 1);
    } else {
        unsetenv("PW_PC5_FRAMEGEN");
        setenv("PW_PC5_HIGH_REFRESH", "0", 1);
    }
}

/* ---- Game Discovery & Prefix Setup ---- */
static int find_game_dir_for(int game, const char *app, char *out, size_t out_size)
{
    if (game == GAME_PES21) {
        const char *candidates[] = {
            "/data/spfl27/game/eFootball PES 2021",
            "/data/spfl27/game/eFootball PES 2021 SEASON UPDATE",
            "/data/spfl27/game/PES 2021",
            "/data/eFootball PES 2021",
            "/data/eFootball PES 2021 SEASON UPDATE",
            "/data/PES 2021",
            "/data/games/eFootball PES 2021",
            "/data/games/eFootball PES 2021 SEASON UPDATE",
            "/mnt/usb0/eFootball PES 2021",
            "/mnt/usb0/eFootball PES 2021 SEASON UPDATE",
            "/mnt/usb0/PES 2021",
            "/mnt/usb0/PES2021",
            "/mnt/usb1/eFootball PES 2021",
            "/mnt/usb1/eFootball PES 2021 SEASON UPDATE",
            "/mnt/usb1/PES 2021",
            "/mnt/usb1/PES2021",
            "/mnt/ext0/eFootball PES 2021",
            "/mnt/ext0/eFootball PES 2021 SEASON UPDATE",
            "/mnt/ext1/eFootball PES 2021",
            NULL
        };
        for (int i = 0; candidates[i]; i++) {
            char exe[SPFL_PATH];
            snprintf(exe, sizeof(exe), "%s/PES2021.exe", candidates[i]);
            if (file_exists(exe)) {
                snprintf(out, out_size, "%s", candidates[i]);
                return 0;
            }
        }
        out[0] = 0;
        return -1;
    }

    char app_game[SPFL_PATH];
    snprintf(app_game, sizeof(app_game), "%s/game", app ? app : "/app0");
    const char *candidates[] = {
        "/data/spfl27/game/SP Football Life 2027",
        "/data/SP Football Life 2027",
        "/data/games/SP Football Life 2027",
        app_game,
        "/mnt/usb0/SP Football Life 2027",
        "/mnt/usb1/SP Football Life 2027",
        "/mnt/ext0/SP Football Life 2027",
        "/mnt/ext1/SP Football Life 2027",
        NULL
    };
    for (int i = 0; candidates[i]; i++) {
        char exe[SPFL_PATH];
        snprintf(exe, sizeof(exe), "%s/FL_2027.exe", candidates[i]);
        if (file_exists(exe)) {
            snprintf(out, out_size, "%s", candidates[i]);
            return 0;
        }
    }
    out[0] = 0;
    return -1;
}

static int seed_prefix_from_list(const char *app, const char *prefix_dir)
{
    char list_path[SPFL_PATH];
    size_t list_len = 0;
    snprintf(list_path, sizeof(list_path), "%s/runtime/prefix.list", app);
    uint8_t *list = read_whole_file(list_path, 32u << 20, &list_len);
    if (!list) return -1;
    char *buf = malloc(65536);
    if (!buf) { free(list); return -1; }
    mkdirs(prefix_dir);
    int rc = 0;
    for (char *line = (char *)list, *next; line && *line; line = next) {
        char sp[SPFL_PATH], dp[SPFL_PATH];
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        size_t n = strlen(line);
        if (!n) continue;
        if (snprintf(sp, sizeof(sp), "%s/runtime/prefix/%s", app, line) >= (int)sizeof(sp) ||
            snprintf(dp, sizeof(dp), "%s/%s", prefix_dir, line) >= (int)sizeof(dp))
            continue;
        if (line[n - 1] == '/') { mkdirs(dp); continue; }
        if (file_exists(dp)) continue;
        char *slash = strrchr(dp, '/');
        if (slash) { *slash = 0; mkdirs(dp); *slash = '/'; }
        int in_fd = open(sp, O_RDONLY);
        if (in_fd >= 0) {
            int out_fd = open(dp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
            if (out_fd >= 0) {
                ssize_t r;
                while ((r = read(in_fd, buf, 65536)) > 0) {
                    ssize_t off = 0;
                    while (off < r) {
                        ssize_t w = write(out_fd, buf + off, (size_t)(r - off));
                        if (w <= 0) { rc = -1; break; }
                        off += w;
                    }
                    if (rc) break;
                }
                close(out_fd);
            }
            close(in_fd);
        }
    }
    free(buf);
    free(list);
    return rc;
}

static void install_sider_loader(const char *app, const char *prefix_dir)
{
    static const struct { const char *src; const char *dst; } files[2] = {
        { "runtime/sider/version_real.dll",  "drive_c/windows/system32/version_real.dll" },
        { "runtime/sider/version_sider.dll", "drive_c/windows/system32/version.dll" },
    };
    char sp[SPFL_PATH], dp[SPFL_PATH], sys32[SPFL_PATH];
    snprintf(sys32, sizeof(sys32), "%s/drive_c/windows/system32", prefix_dir);
    mkdirs(sys32);
    for (int i = 0; i < 2; i++) {
        snprintf(sp, sizeof(sp), "%s/%s", app, files[i].src);
        snprintf(dp, sizeof(dp), "%s/%s", prefix_dir, files[i].dst);
        size_t len = 0;
        uint8_t *data = read_whole_file(sp, 256 * 1024, &len);
        if (data && len > 0) {
            write_whole_file(dp, data, len);
        }
        free(data);
    }
}

static int prepare_for_play(const char *root, const char *app, const char *game_dir,
                            const SpflConfig *cfg, char *err, size_t err_size)
{
    char prefix_dir[SPFL_PATH], games_dir[SPFL_PATH], link_table[SPFL_PATH], link_line[SPFL_PATH + 64];
    char profiles_dir[SPFL_PATH], prof_path[SPFL_PATH], marker[SPFL_PATH];
    char content[2048];
    const SpflRes *res = &g_resolutions[(cfg->res_idx >= 0 && cfg->res_idx < SPFL_RES_COUNT)
                                        ? cfg->res_idx : SPFL_RES_DEFAULT];

    snprintf(prefix_dir, sizeof(prefix_dir), "%s/prefixes/" SPFL_PREFIX_ID, root);
    snprintf(marker, sizeof(marker), "%s/system.reg", prefix_dir);

    if (!file_exists(marker)) {
        if (seed_prefix_from_list(app, prefix_dir) != 0) {
            snprintf(err, err_size, "Failed to initialize prefix");
            return -1;
        }
    }

    int is_pes21   = (cfg->active_game == GAME_PES21);
    int use_pesbul = (!is_pes21 && cfg->online_mode == 2);
    int pes21_pesbul = (is_pes21 && cfg->online_mode == 2);
    int use_nobk   = (!is_pes21 && cfg->online_mode == 1);
    int pes21_dinput = 0;
    if (is_pes21) {
        char dpath[SPFL_PATH];
        snprintf(dpath, sizeof(dpath), "%s/dinput8.dll", game_dir);
        if (cfg->online_mode == 1 && file_exists(dpath)) pes21_dinput = 1;
    } else if (use_pesbul) {
        char pexe[SPFL_PATH];
        snprintf(pexe, sizeof(pexe), "%s/FL_2027_Online.exe", game_dir);
        if (!file_exists(pexe)) {
            snprintf(err, err_size, "FL_2027_Online.exe not found (Install PESBUL first)");
            return -1;
        }
    }
    if (cfg->sider_on || use_pesbul || pes21_pesbul || cfg->fps_hud) install_sider_loader(app, prefix_dir);
    sider_sync_online_mode(game_dir, cfg->online_mode, is_pes21);
    if (!is_pes21) spfl_sync_sys_ini(root, game_dir, use_pesbul);
    else           spfl_sync_cpy_ini(root, game_dir, pes21_pesbul);
    save_config_files(root, app, cfg);

    const char *win_folder = is_pes21 ? "eFootball PES 2021" : "SP Football Life 2027";
    const char *win_exe    = is_pes21 ? "PES2021.exe"
                                      : (use_pesbul ? "FL_2027_Online.exe" : "FL_2027.exe");

    snprintf(games_dir, sizeof(games_dir), "%s/drive_c/Games", prefix_dir);
    mkdirs(games_dir);
    snprintf(link_table, sizeof(link_table), "%s/.pw-symlinks", games_dir);
    snprintf(link_line, sizeof(link_line), "%s\t%s\n", win_folder, game_dir);
    if (write_whole_file(link_table, link_line, strlen(link_line)) != 0) {
        snprintf(err, err_size, "Cannot write link table");
        return -1;
    }

    snprintf(profiles_dir, sizeof(profiles_dir), "%s/profiles", root);
    mkdirs(profiles_dir);
    snprintf(prof_path, sizeof(prof_path), "%s/" SPFL_PLAY_ID ".profile", profiles_dir);
    snprintf(content, sizeof(content),
             "; FL 27 & PES 21 PS5\n"
             "[application]\n"
             "id = " SPFL_PLAY_ID "\n"
             "name = %s\n"
             "executable = C:\\Games\\%s\\%s\n"
             "working_directory = C:\\Games\\%s\n"
             "dll_overrides = d3d8,d3d9,d3d10core,d3d11,dxgi=n;d3d12,d3d12core,amd_ags_x64=b;version=%s;dinput8=%s\n"
             "prefix = " SPFL_PREFIX_ID "\n"
             "runtime = wine-wow64\n"
             "architecture = pe64\n"
             "graphics = dxvk\n"
             "\n"
             "[display]\n"
             "desktop = %ux%u\n"
             "scaling = stretch\n"
             "show_fps = false\n"
             "\n"
             "[input]\n"
             "mode = xinput\n"
             "\n"
             "[debug]\n"
             "env = WINE_D3D_CONFIG=renderer=vulkan\n",
             is_pes21 ? "eFootball PES 2021" : "SP FL 27",
             win_folder, win_exe, win_folder,
             (cfg->sider_on || use_pesbul || pes21_pesbul || cfg->fps_hud) ? "n,b" : "b",
             (use_nobk || pes21_dinput) ? "n,b" : "b",
             res->w, res->h);
    if (write_whole_file(prof_path, content, strlen(content)) != 0) {
        snprintf(err, err_size, "Cannot write profile");
        return -1;
    }
    return 0;
}

/* ---- Luxury Stadium Glassmorphism UI ---- */
static uint32_t *load_bg_raw(const char *app, const char *filename)
{
    const size_t bytes = (size_t)1920 * 1080 * 4;
    if (!app || !app[0]) return NULL;
    char p[SPFL_PATH];
    snprintf(p, sizeof(p), "%s/sce_sys/%s", app, filename);
    int fd = open(p, O_RDONLY);
    if (fd < 0) return NULL;
    uint32_t *buf = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (buf == MAP_FAILED) { close(fd); return NULL; }
    size_t got = 0;
    while (got < bytes) {
        ssize_t r = read(fd, (uint8_t *)buf + got, bytes - got);
        if (r <= 0) break;
        got += (size_t)r;
    }
    close(fd);
    if (got != bytes) { munmap(buf, bytes); return NULL; }
    return buf;
}

static uint32_t *g_ui_overlay;
static int g_ui_overlay_valid = 0;

static void load_launcher_bg(const char *app)
{
    if (!g_bg_pixels)       g_bg_pixels       = load_bg_raw(app, "bg.bin");
    if (!g_bg_pes21_pixels) g_bg_pes21_pixels = load_bg_raw(app, "bg_pes21.bin");
    if (!g_ui_overlay) {
        g_ui_overlay = mmap(NULL, (size_t)1920 * 1080 * 4, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (g_ui_overlay == MAP_FAILED) g_ui_overlay = NULL;
    }
    g_ui_overlay_valid = 0;
}

static void free_launcher_bg(void)
{
    const size_t bytes = (size_t)1920 * 1080 * 4;
    if (g_bg_pixels)       { munmap(g_bg_pixels, bytes);       g_bg_pixels = NULL; }
    if (g_bg_pes21_pixels) { munmap(g_bg_pes21_pixels, bytes); g_bg_pes21_pixels = NULL; }
    if (g_ui_overlay)      { munmap(g_ui_overlay, bytes);      g_ui_overlay = NULL; }
    g_ui_overlay_valid = 0;
}

static void bg_add_orb(SpflCanvas *c, float cx, float cy, float rad, int cr, int cg, int cb, float strength)
{
    int x0 = (int)(cx - rad), x1 = (int)(cx + rad);
    int y0 = (int)(cy - rad), y1 = (int)(cy + rad);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= c->w) x1 = c->w - 1;
    if (y1 >= c->h) y1 = c->h - 1;
    float inv_r2 = 1.0f / (rad * rad + 0.001f);
    for (int y = y0; y <= y1; y++) {
        float dy = (float)y - cy;
        uint32_t *row = c->px + (size_t)y * (size_t)c->stride;
        for (int x = x0; x <= x1; x++) {
            float dx = (float)x - cx;
            float d2 = (dx * dx + dy * dy) * inv_r2;
            if (d2 >= 1.0f) continue;
            float f = (1.0f - d2);
            f = f * f * strength;
            row[x] = add_glow_px(row[x], (int)(cr * f), (int)(cg * f), (int)(cb * f));
        }
    }
}

static void bg_add_star(SpflCanvas *c, float cx, float cy, float len, int cr, int cg, int cb, float strength)
{
    if (strength <= 0.01f) return;
    int icx = (int)cx, icy = (int)cy, ilen = (int)len;
    for (int d = -ilen; d <= ilen; d++) {
        float f = 1.0f - fabsf((float)d) / (len + 0.001f);
        f = f * f * strength;
        int ar = (int)(cr * f), ag = (int)(cg * f), ab = (int)(cb * f);
        int xh = icx + d, yv = icy + d;
        if (xh >= 0 && xh < c->w && icy >= 0 && icy < c->h)
            c->px[(size_t)icy * (size_t)c->stride + (size_t)xh] =
                add_glow_px(c->px[(size_t)icy * (size_t)c->stride + (size_t)xh], ar, ag, ab);
        if (icx >= 0 && icx < c->w && yv >= 0 && yv < c->h)
            c->px[(size_t)yv * (size_t)c->stride + (size_t)icx] =
                add_glow_px(c->px[(size_t)yv * (size_t)c->stride + (size_t)icx], ar, ag, ab);
    }
    bg_add_orb(c, cx, cy, len * 0.42f, cr, cg, cb, strength * 0.75f);
}

static void draw_bg_live_fx(SpflCanvas *c, float t, int active_game)
{
    float breathe = 0.55f + 0.45f * sinf(t * 2.4f);

    if (active_game == GAME_PES21) {
        /* 1. 24K Gold Metallic Gleam + Star Glint across "eFOOTBALL PES 2021" title zone */
        float sweep = fmodf(t * 0.45f, 1.3f);
        if (sweep < 1.0f) {
            float sx = 330.0f + sweep * 1330.0f;
            for (int y = 210; y <= 410; y++) {
                uint32_t *row = c->px + (size_t)y * (size_t)c->stride;
                float diag = sx + ((float)y - 310.0f) * 0.58f;
                int x0 = (int)(diag - 135.0f), x1 = (int)(diag + 135.0f);
                if (x0 < 360) x0 = 360;
                if (x1 > 1600) x1 = 1600;
                for (int x = x0; x <= x1; x++) {
                    uint32_t px = row[x];
                    int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
                    if (r > 145 && g > 125 && b > 80) {
                        float d = fabsf((float)x - diag) / 135.0f;
                        float aura = (1.0f - d); aura = aura * aura;
                        float core = d < 0.28f ? (1.0f - d / 0.28f) : 0.0f;
                        core = core * core;
                        row[x] = add_glow_px(px,
                                             (int)(135.0f * aura + 165.0f * core),
                                             (int)(105.0f * aura + 145.0f * core),
                                             (int)(35.0f * aura + 85.0f * core));
                    }
                }
            }
            if (sx > 410.0f && sx < 1570.0f) {
                float sp = sinf(sweep * 3.14159f);
                bg_add_star(c, sx, 255.0f + 26.0f * sinf(sweep * 9.0f),
                            30.0f, 255, 228, 145, 0.85f * sp);
            }
        }
        /* PES 2021 Royal Gold & Crimson stadium atmosphere */
        bg_add_orb(c, 960.0f, 415.0f, 52.0f + 16.0f * breathe, 245, 175, 55, 0.28f * breathe);
        bg_add_star(c, 960.0f, 415.0f, 34.0f + 12.0f * breathe, 255, 225, 130, 0.38f * breathe);

        for (int s = 0; s < 2; s++) {
            float phase = fmodf(t * (s == 0 ? 0.34f : 0.27f) + (float)s * 0.52f, 1.0f);
            float head_x = 110.0f + phase * 1700.0f;
            for (int i = 0; i < 34; i++) {
                float tr = (float)i / 34.0f;
                float x = head_x - (float)i * 12.0f;
                if (x < 80.0f || x > 1840.0f) continue;
                float nx = (x - 960.0f) / 960.0f;
                float y = (s == 0)
                    ? (756.0f + 78.0f * sinf(nx * 3.4f + 0.4f) - 32.0f * cosf(nx * 2.0f))
                    : (788.0f - 58.0f * sinf(nx * 2.9f - 0.8f) + 22.0f * sinf(nx * 5.0f + t * 1.4f));
                float fade = (1.0f - tr) * (1.0f - tr);
                float rad = 6.0f + 13.0f * (1.0f - tr);
                bg_add_orb(c, x, y, rad,
                           s == 0 ? 250 : 230, s == 0 ? 185 : 55, s == 0 ? 55 : 85,
                           0.30f * fade);
            }
        }
        for (int m = 0; m < 16; m++) {
            float seed = (float)m * 1.6180339f;
            float life = fmodf(t * (0.14f + 0.01f * (float)(m % 5)) + seed, 1.0f);
            float mx = 160.0f + fmodf(seed * 634.0f, 1600.0f) + sinf(t * 1.4f + seed * 6.0f) * 24.0f;
            float my = 930.0f - life * 440.0f;
            float alpha = sinf(life * 3.14159f) * 0.46f;
            bg_add_orb(c, mx, my, 7.5f, 255, 200, 85, alpha);
        }
        return;
    }

    /* 1. Dazzling Metallic Gleam + Star Glint across "FOOTBALL LIFE 2027" (x=250..1670, y=295..430) */
    float sweep = fmodf(t * 0.45f, 1.3f);
    if (sweep < 1.0f) {
        float sx = 220.0f + sweep * 1480.0f;
        for (int y = 295; y <= 430; y++) {
            uint32_t *row = c->px + (size_t)y * (size_t)c->stride;
            float diag = sx + ((float)y - 362.0f) * 0.58f;
            int x0 = (int)(diag - 135.0f), x1 = (int)(diag + 135.0f);
            if (x0 < 245) x0 = 245;
            if (x1 > 1675) x1 = 1675;
            for (int x = x0; x <= x1; x++) {
                uint32_t px = row[x];
                int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
                if (r > 130 && g > 145 && b > 150) {
                    float d = fabsf((float)x - diag) / 135.0f;
                    float aura = (1.0f - d); aura = aura * aura;
                    float core = d < 0.28f ? (1.0f - d / 0.28f) : 0.0f;
                    core = core * core;
                    row[x] = add_glow_px(px,
                                         (int)(75.0f * aura + 145.0f * core),
                                         (int)(135.0f * aura + 155.0f * core),
                                         (int)(145.0f * aura + 155.0f * core));
                }
            }
        }
        if (sx > 270.0f && sx < 1640.0f) {
            float sp = sinf(sweep * 3.14159f);
            bg_add_star(c, sx, 328.0f + 24.0f * sinf(sweep * 9.0f),
                        30.0f, 185, 250, 255, 0.85f * sp);
        }
    }
    bg_add_orb(c, 960.0f, 438.0f, 48.0f + 16.0f * breathe, 55, 240, 235, 0.30f * breathe);
    bg_add_star(c, 960.0f, 438.0f, 34.0f + 12.0f * breathe, 145, 250, 255, 0.38f * breathe);

    /* 2. Flowing Twin Cyan-Emerald Energy Trails across the pitch behind cards */
    for (int s = 0; s < 2; s++) {
        float phase = fmodf(t * (s == 0 ? 0.34f : 0.27f) + (float)s * 0.52f, 1.0f);
        float head_x = 110.0f + phase * 1700.0f;
        for (int i = 0; i < 34; i++) {
            float tr = (float)i / 34.0f;
            float x = head_x - (float)i * 12.0f;
            if (x < 80.0f || x > 1840.0f) continue;
            float nx = (x - 960.0f) / 960.0f;
            float y = (s == 0)
                ? (756.0f + 78.0f * sinf(nx * 3.4f + 0.4f) - 32.0f * cosf(nx * 2.0f))
                : (788.0f - 58.0f * sinf(nx * 2.9f - 0.8f) + 22.0f * sinf(nx * 5.0f + t * 1.4f));
            float fade = (1.0f - tr) * (1.0f - tr);
            float rad = 6.0f + 13.0f * (1.0f - tr);
            bg_add_orb(c, x, y, rad,
                       s == 0 ? 40 : 65, s == 0 ? 245 : 220, s == 0 ? 210 : 255,
                       0.30f * fade);
        }
    }

    /* 3. Rising Stadium Light Motes */
    for (int m = 0; m < 16; m++) {
        float seed = (float)m * 1.6180339f;
        float life = fmodf(t * (0.14f + 0.01f * (float)(m % 5)) + seed, 1.0f);
        float mx = 160.0f + fmodf(seed * 634.0f, 1600.0f) + sinf(t * 1.4f + seed * 6.0f) * 24.0f;
        float my = 930.0f - life * 440.0f;
        float alpha = sinf(life * 3.14159f) * 0.46f;
        bg_add_orb(c, mx, my, 7.5f, 75, 245, 220, alpha);
    }
}

static void draw_background(SpflCanvas *c, int active_game)
{
    uint32_t *src = (active_game == GAME_PES21 && g_bg_pes21_pixels) ? g_bg_pes21_pixels : g_bg_pixels;
    if (src) { memcpy(c->px, src, (size_t)1920 * 1080 * 4); return; }
    uint32_t top = (active_game == GAME_PES21) ? rgba(22, 8, 18, 255) : rgba(6, 14, 24, 255);
    uint32_t bot = (active_game == GAME_PES21) ? rgba(12, 16, 36, 255) : rgba(9, 32, 24, 255);
    for (int y = 0; y < c->h; y++) {
        uint32_t col = mix_col(top, bot, (y * 255) / c->h);
        uint32_t *row = c->px + (size_t)y * (size_t)c->stride;
        for (int x = 0; x < c->w; x++) row[x] = col;
    }
}

static void draw_soccer_ball(SpflCanvas *c, float cx, float cy, float r, uint32_t fg)
{
    const float pi = 3.14159265f;
    draw_ring(c, cx, cy, r, 3.5f, fg);
    float pr = r * 0.38f;
    float vx[5], vy[5];
    for (int i = 0; i < 5; i++) {
        float a = -pi * 0.5f + (float)i * (2.0f * pi / 5.0f);
        vx[i] = cx + cosf(a) * pr;
        vy[i] = cy + sinf(a) * pr;
    }
    draw_circle(c, cx, cy, pr * 0.78f, fg);
    for (int i = 0; i < 5; i++) {
        int j = (i + 1) % 5;
        draw_line(c, vx[i], vy[i], vx[j], vy[j], 3.0f, fg);
        float a = -pi * 0.5f + (float)i * (2.0f * pi / 5.0f);
        draw_line(c, vx[i], vy[i], cx + cosf(a) * (r * 0.94f), cy + sinf(a) * (r * 0.94f), 2.8f, fg);
        draw_circle(c, cx + cosf(a) * (r * 0.92f), cy + sinf(a) * (r * 0.92f), r * 0.14f, fg);
    }
}

static void draw_gear(SpflCanvas *c, float cx, float cy, float r, uint32_t fg)
{
    const float pi = 3.14159265f;
    for (int i = 0; i < 8; i++) {
        float a = (float)i * (2.0f * pi / 8.0f);
        draw_line(c, cx + cosf(a) * (r * 0.62f), cy + sinf(a) * (r * 0.62f),
                     cx + cosf(a) * (r * 1.00f), cy + sinf(a) * (r * 1.00f), 7.0f, fg);
    }
    draw_ring(c, cx, cy, r * 0.68f, 6.0f, fg);
    draw_ring(c, cx, cy, r * 0.28f, 3.0f, fg);
}

static void draw_card(SpflCanvas *c, const SpflFont *font, float x, float y, float w, float h,
                      int selected, int enabled, const char *title, const char *sub, int is_play, int is_pes21)
{
    uint32_t accent_a = is_play
        ? (is_pes21 ? rgba(255, 202, 68, 255) : rgba(42, 235, 145, 255))
        : (is_pes21 ? rgba(235, 80, 105, 255) : rgba(70, 185, 255, 255));
    uint32_t accent_b = is_play
        ? (is_pes21 ? rgba(215, 65, 82, 255)  : rgba(16, 165, 105, 255))
        : (is_pes21 ? rgba(165, 42, 72, 255)  : rgba(38, 120, 230, 255));
    uint32_t fill     = selected
        ? (is_pes21 ? rgba(24, 14, 24, 228) : rgba(10, 24, 32, 224))
        : rgba(8, 16, 24, 188);
    uint32_t text_col = enabled ? (selected ? rgba(255, 255, 255, 255) : rgba(220, 232, 240, 245))
                                : rgba(130, 145, 152, 190);
    uint32_t sub_col  = enabled ? (selected ? (is_pes21 ? rgba(255, 220, 140, 250) : rgba(160, 235, 200, 250))
                                            : rgba(165, 188, 200, 215))
                                : rgba(110, 125, 132, 170);

    if (selected) {
        draw_shadow(c, x - 6.0f, y - 6.0f, w + 12.0f, h + 12.0f, 28.0f, 34.0f,
                    is_play ? (is_pes21 ? rgba(245, 165, 45, 115) : rgba(32, 225, 135, 115))
                            : (is_pes21 ? rgba(225, 65, 95, 115)  : rgba(60, 175, 255, 115)));
    } else {
        draw_shadow(c, x, y + 4.0f, w, h, 24.0f, 20.0f, rgba(0, 0, 0, 120));
    }
    draw_round_rect(c, x, y, w, h, 24.0f, fill);
    if (selected) draw_round_frame(c, x, y, w, h, 24.0f, 3.5f, accent_a, accent_b);
    else          draw_round_frame(c, x, y, w, h, 24.0f, 1.5f, rgba(255, 255, 255, 52), rgba(255, 255, 255, 52));

    float cx = x + 82.0f, cy = y + h * 0.5f;
    draw_circle(c, cx, cy, 42.0f, selected ? accent_a : rgba(255, 255, 255, 24));
    if (is_play) draw_soccer_ball(c, cx, cy, 24.0f, selected ? rgba(14, 14, 18, 255) : rgba(235, 245, 250, 235));
    else         draw_gear(c, cx, cy, 23.0f, selected ? rgba(14, 14, 22, 255) : rgba(235, 245, 250, 235));

    int tx = (int)(x + 150.0f);
    draw_text(c, font, 42.0f, tx, (int)(cy - 4.0f),  text_col, title, 0);
    draw_text(c, font, 25.0f, tx, (int)(cy + 34.0f), sub_col,  sub,   0);
}

static void draw_game_switcher_bar(SpflCanvas *c, const SpflFont *font, int active_game,
                                   int has_fl27, int has_pes21)
{
    /* Sleek top frosted-glass L1 / R1 dual-game pill switcher */
    float bx = 526.0f, by = 36.0f, bw = 868.0f, bh = 68.0f;
    draw_shadow(c, bx, by + 4.0f, bw, bh, 34.0f, 22.0f, rgba(0, 0, 0, 145));
    draw_round_rect(c, bx, by, bw, bh, 34.0f, rgba(8, 16, 26, 212));
    draw_round_frame(c, bx, by, bw, bh, 34.0f, 1.5f, rgba(255, 255, 255, 55), rgba(255, 255, 255, 55));

    /* L1 & R1 shoulder badges */
    draw_round_rect(c, bx + 14.0f, by + 16.0f, 54.0f, 36.0f, 12.0f, rgba(255, 255, 255, 32));
    draw_text(c, font, 20.0f, (int)(bx + 41.0f), (int)(by + 41.0f), rgba(225, 238, 248, 245), "L1", 1);
    draw_round_rect(c, bx + bw - 68.0f, by + 16.0f, 54.0f, 36.0f, 12.0f, rgba(255, 255, 255, 32));
    draw_text(c, font, 20.0f, (int)(bx + bw - 41.0f), (int)(by + 41.0f), rgba(225, 238, 248, 245), "R1", 1);

    /* Two game pills inside the bar */
    float px0 = bx + 80.0f, pw = 344.0f, ph = 52.0f, py = by + 8.0f, gap = 20.0f;
    static const char *const labels[GAME_COUNT] = { "FOOTBALL LIFE 2027", "eFOOTBALL PES 2021" };
    int installed[GAME_COUNT] = { has_fl27, has_pes21 };

    for (int g = 0; g < GAME_COUNT; g++) {
        float px = px0 + (float)g * (pw + gap);
        int active = (g == active_game);
        if (active) {
            uint32_t ca = (g == GAME_PES21) ? rgba(255, 198, 60, 255) : rgba(42, 235, 155, 255);
            uint32_t cb = (g == GAME_PES21) ? rgba(220, 58, 82, 255)  : rgba(55, 185, 255, 255);
            draw_round_rect(c, px, py, pw, ph, 26.0f,
                            (g == GAME_PES21) ? rgba(48, 18, 28, 242) : rgba(14, 46, 58, 242));
            draw_round_frame(c, px, py, pw, ph, 26.0f, 2.5f, ca, cb);
        } else {
            draw_round_rect(c, px, py, pw, ph, 26.0f, rgba(16, 24, 34, 140));
        }
        /* Status indicator dot */
        uint32_t dot_col = installed[g]
            ? ((g == GAME_PES21) ? rgba(255, 205, 75, 255) : rgba(55, 238, 155, 255))
            : rgba(160, 175, 185, 140);
        draw_circle(c, px + 26.0f, py + ph * 0.5f, 6.0f, dot_col);
        draw_text(c, font, 23.0f, (int)(px + pw * 0.5f + 8.0f), (int)(py + 34.0f),
                  active ? rgba(255, 255, 255, 255) : rgba(175, 195, 210, 200), labels[g], 1);
    }
}

static void render_home(SpflCanvas *c, const SpflFont *font, int selected, const SpflConfig *cfg,
                        const char game_dirs[GAME_COUNT][SPFL_PATH], const char *status_msg, int busy)
{
    const SpflRes *res = &g_resolutions[cfg->res_idx];
    int g = (cfg->active_game == GAME_PES21) ? GAME_PES21 : GAME_FL27;
    int is_pes21 = (g == GAME_PES21);
    const char *game_dir = game_dirs[g];
    int found = game_dir[0] != 0;
    int on_ssd = found && strncmp(game_dir, "/data/", 6) == 0;

    draw_game_switcher_bar(c, font, g, game_dirs[GAME_FL27][0] != 0, game_dirs[GAME_PES21][0] != 0);

    if (is_pes21) {
        if (!g_bg_pes21_pixels) {
            draw_text(c, font, 82.0f, 960, 268, rgba(255, 255, 255, 255), "eFOOTBALL PES 2021", 1);
            draw_text(c, font, 27.0f, 960, 316, rgba(255, 210, 95, 245), "SEASON UPDATE", 1);
        }
    } else if (!g_bg_pixels) {
        draw_text(c, font, 82.0f, 960, 268, rgba(255, 255, 255, 255), "FOOTBALL LIFE 2027", 1);
    }

    char play_sub[128];
    const char *mode_txt = cfg->online_mode == 2 ? (is_pes21 ? "Online Mode" : "Online (PESBUL)")
                         : (cfg->online_mode == 1 ? (is_pes21 ? "Online Mode" : "Online (NOBK)")
                         : (cfg->sider_on ? "Kick Off  •  Sider ON" : "Kick Off  •  Fast Boot"));
    if (found)
        snprintf(play_sub, sizeof(play_sub), "%s  •  %s", mode_txt, on_ssd ? "SSD" : "USB");
    else
        snprintf(play_sub, sizeof(play_sub), "Not Installed  •  Connect USB");

    char set_sub[128];
    snprintf(set_sub, sizeof(set_sub), "%s  •  %s  •  HDR %s",
             res->short_label,
             cfg->framegen ? "120 FG" : (cfg->fps_ingame ? "60 FPS" : "30 FPS"),
             cfg->hdr ? "ON" : "OFF");

    draw_card(c, font, 355.0f, 740.0f, 565.0f, 168.0f, selected == 0 && !busy, found,
              is_pes21 ? "PLAY PES 2021" : "PLAY FL 27", play_sub, 1, is_pes21);
    draw_card(c, font, 1000.0f, 740.0f, 565.0f, 168.0f, selected == 1 && !busy, 1,
              "SETTINGS", set_sub, 0, is_pes21);

    if ((status_msg && status_msg[0]) || !found) {
        draw_round_rect(c, 460.0f, 945.0f, 1000.0f, 58.0f, 16.0f, rgba(6, 14, 22, 224));
        uint32_t fc = found
            ? (is_pes21 ? rgba(255, 198, 65, 165) : rgba(55, 220, 145, 140))
            : rgba(245, 180, 65, 175);
        draw_round_frame(c, 460.0f, 945.0f, 1000.0f, 58.0f, 16.0f, 1.5f, fc, fc);
        if (status_msg && status_msg[0]) {
            draw_text(c, font, 25.0f, 960, 983,
                      is_pes21 ? rgba(255, 225, 150, 255) : rgba(175, 245, 210, 255), status_msg, 1);
        } else {
            draw_text(c, font, 24.0f, 960, 983, rgba(255, 200, 95, 255),
                      is_pes21 ? "PES 2021 not found - connect USB with \"eFootball PES 2021\" & press Triangle"
                               : "FL 27 not found - connect USB with \"SP Football Life 2027\" & press Triangle", 1);
        }
    }
}

static int tab_row_count(int tab)
{
    if (tab == TAB_DISPLAY)      return GFX_ROW_COUNT;
    if (tab == TAB_ONLINE_SIDER) return ONL_ROW_COUNT;
    return TOOL_ROW_COUNT;
}

typedef struct SpflTheme {
    uint32_t scrim;
    uint32_t panel_bg;
    uint32_t panel_glow;
    uint32_t accent_a;
    uint32_t accent_b;
    uint32_t row_bg;
    uint32_t row_sel_bg;
    uint32_t pill_bg;
    uint32_t pill_sel_bg;
    uint32_t val_col;
    uint32_t val_sel_col;
    uint32_t banner_bg;
    uint32_t hint_col;
} SpflTheme;

static SpflTheme spfl_get_theme(int is_pes21)
{
    if (is_pes21) {
        return (SpflTheme){
            .scrim       = rgba(14,  6, 16, 206),
            .panel_bg    = rgba(18, 10, 22, 242),
            .panel_glow  = rgba(235, 145, 50, 58),
            .accent_a    = rgba(255, 202, 68, 255),
            .accent_b    = rgba(225,  58, 96, 255),
            .row_bg      = rgba(26, 14, 28, 185),
            .row_sel_bg  = rgba(54, 20, 34, 246),
            .pill_bg     = rgba(16,  9, 20, 215),
            .pill_sel_bg = rgba(74, 28, 42, 245),
            .val_col     = rgba(232, 198, 155, 235),
            .val_sel_col = rgba(255, 222, 118, 255),
            .banner_bg   = rgba(34, 14, 26, 232),
            .hint_col    = rgba(245, 208, 145, 240),
        };
    }
    return (SpflTheme){
        .scrim       = rgba( 3, 11, 18, 202),
        .panel_bg    = rgba( 8, 20, 30, 240),
        .panel_glow  = rgba( 40, 200, 220, 55),
        .accent_a    = rgba( 42, 235, 165, 255),
        .accent_b    = rgba( 60, 185, 255, 255),
        .row_bg      = rgba( 12, 26, 38, 185),
        .row_sel_bg  = rgba( 16, 54, 66, 246),
        .pill_bg     = rgba(  8, 18, 28, 215),
        .pill_sel_bg = rgba( 18, 68, 78, 245),
        .val_col     = rgba(158, 212, 238, 235),
        .val_sel_col = rgba( 95, 250, 185, 255),
        .banner_bg   = rgba(  8, 30, 42, 232),
        .hint_col    = rgba(160, 238, 212, 240),
    };
}

static void draw_setting_row(SpflCanvas *c, const SpflFont *font, const SpflTheme *th,
                             float x, float y, float w, float h, int sel,
                             const char *name, const char *val, int is_action)
{
    if (sel) draw_shadow(c, x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, 14.0f, 16.0f, th->panel_glow);
    draw_round_rect(c, x, y, w, h, 13.0f, sel ? th->row_sel_bg : th->row_bg);
    if (sel) {
        draw_round_frame(c, x, y, w, h, 13.0f, 2.2f, th->accent_a, th->accent_b);
        /* Crisp luxury left vertical neon indicator bar */
        draw_round_rect(c, x + 8.0f, y + 10.0f, 5.0f, h - 20.0f, 2.5f, th->accent_a);
    } else {
        draw_round_frame(c, x, y, w, h, 13.0f, 1.0f, rgba(255, 255, 255, 24), rgba(255, 255, 255, 24));
    }

    int base_y = (int)(y + h * 0.5f + 9.0f);
    draw_text(c, font, 24.0f, (int)(x + 34.0f), base_y,
              sel ? rgba(255, 255, 255, 255) : rgba(210, 224, 236, 228), name, 0);

    /* Sleek rounded value pill on the right */
    float pill_w = is_action ? 168.0f : 330.0f;
    float pill_h = h - 14.0f;
    float pill_x = x + w - pill_w - 16.0f;
    float pill_y = y + 7.0f;
    draw_round_rect(c, pill_x, pill_y, pill_w, pill_h, pill_h * 0.5f,
                    sel ? th->pill_sel_bg : th->pill_bg);
    if (sel)
        draw_round_frame(c, pill_x, pill_y, pill_w, pill_h, pill_h * 0.5f, 1.6f, th->accent_a, th->accent_b);
    else
        draw_round_frame(c, pill_x, pill_y, pill_w, pill_h, pill_h * 0.5f, 1.0f,
                         rgba(255, 255, 255, 28), rgba(255, 255, 255, 28));

    char val_disp[96];
    if (is_action) snprintf(val_disp, sizeof(val_disp), "%s", val);
    else           snprintf(val_disp, sizeof(val_disp), sel ? "<  %s  >" : "%s", val);
    draw_text(c, font, 22.0f, (int)(pill_x + pill_w * 0.5f), base_y - 1,
              sel ? th->val_sel_col : th->val_col, val_disp, 1);
}

static void render_settings(SpflCanvas *c, const SpflFont *font, int tab, int row,
                            const SpflConfig *cfg, const SpflSiderState *sider,
                            const char *game_dir, const char *tool_msg)
{
    static const char *const tab_names[TAB_COUNT] = {
        "DISPLAY & GFX",
        "ONLINE & SIDER",
        "TOOLS & PATCHES",
    };
    int is_pes21 = (cfg->active_game == GAME_PES21);
    SpflTheme th = spfl_get_theme(is_pes21);

    /* Luxury themed backdrop scrim */
    draw_round_rect(c, 0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, th.scrim);

    /* Bespoke Per-Game Header Pill + Flanking Luxury Hairlines */
    draw_line(c, 340.0f, 82.0f, 650.0f, 82.0f, 2.0f, rgba((int)((th.accent_a >> 16) & 255), (int)((th.accent_a >> 8) & 255), (int)(th.accent_a & 255), 110));
    draw_line(c, 1270.0f, 82.0f, 1580.0f, 82.0f, 2.0f, rgba((int)((th.accent_b >> 16) & 255), (int)((th.accent_b >> 8) & 255), (int)(th.accent_b & 255), 110));
    float hx = 670.0f, hy = 48.0f, hw = 580.0f, hh = 68.0f;
    draw_shadow(c, hx, hy, hw, hh, 34.0f, 24.0f, th.panel_glow);
    draw_round_rect(c, hx, hy, hw, hh, 34.0f, th.panel_bg);
    draw_round_frame(c, hx, hy, hw, hh, 34.0f, 2.2f, th.accent_a, th.accent_b);
    draw_circle(c, hx + 36.0f, hy + hh * 0.5f, 7.5f, th.accent_a);
    draw_circle(c, hx + hw - 36.0f, hy + hh * 0.5f, 7.5f, th.accent_b);
    draw_text(c, font, 30.0f, 960, (int)(hy + 44.0f), rgba(255, 255, 255, 255),
              is_pes21 ? "eFOOTBALL PES 2021  •  SETTINGS" : "FOOTBALL LIFE 2027  •  SETTINGS", 1);

    /* Sleek Tab Bar with L1 / R1 shoulder badges */
    float bar_x = 340.0f, ty = 138.0f, th_h = 58.0f;
    draw_round_rect(c, bar_x, ty + 10.0f, 54.0f, 38.0f, 12.0f, rgba(255, 255, 255, 28));
    draw_text(c, font, 20.0f, (int)(bar_x + 27.0f), (int)(ty + 36.0f), rgba(235, 242, 248, 240), "L1", 1);
    draw_round_rect(c, bar_x + 1240.0f - 54.0f, ty + 10.0f, 54.0f, 38.0f, 12.0f, rgba(255, 255, 255, 28));
    draw_text(c, font, 20.0f, (int)(bar_x + 1240.0f - 27.0f), (int)(ty + 36.0f), rgba(235, 242, 248, 240), "R1", 1);

    float tx0 = bar_x + 70.0f, tw = 354.0f, tgap = 19.0f;
    for (int t = 0; t < TAB_COUNT; t++) {
        float x = tx0 + (float)t * (tw + tgap);
        int active = (t == tab);
        if (active) draw_shadow(c, x, ty, tw, th_h, 29.0f, 18.0f, th.panel_glow);
        draw_round_rect(c, x, ty, tw, th_h, 29.0f, active ? th.row_sel_bg : th.panel_bg);
        if (active)
            draw_round_frame(c, x, ty, tw, th_h, 29.0f, 2.4f, th.accent_a, th.accent_b);
        else
            draw_round_frame(c, x, ty, tw, th_h, 29.0f, 1.2f, rgba(255, 255, 255, 34), rgba(255, 255, 255, 34));
        draw_text(c, font, 23.0f, (int)(x + tw * 0.5f), (int)(ty + 37.0f),
                  active ? rgba(255, 255, 255, 255) : rgba(175, 192, 208, 205), tab_names[t], 1);
    }

    /* Main Frosted-Glass Luxury Panel */
    float px = 340.0f, py = 216.0f, pw = 1240.0f, ph = 706.0f;
    draw_shadow(c, px, py, pw, ph, 26.0f, 40.0f, rgba(0, 0, 0, 185));
    draw_shadow(c, px - 2.0f, py - 2.0f, pw + 4.0f, ph + 4.0f, 28.0f, 26.0f, th.panel_glow);
    draw_round_rect(c, px, py, pw, ph, 24.0f, th.panel_bg);
    draw_round_frame(c, px, py, pw, ph, 24.0f, 2.2f, th.accent_a, th.accent_b);

    if (tab == TAB_DISPLAY) {
        static const char *const names[GFX_ROW_COUNT] = {
            "Resolution",
            "120 FPS Frame Generation",
            "In-Game Frame Rate",
            "Replays & Demo Frame Rate",
            "HDR Output",
            "VSync",
            "FPS & Ping HUD",
            "Anisotropic Filtering",
            "Music",
            "Quick Launch (Skip Menu)",
        };
        const char *vals[GFX_ROW_COUNT];
        vals[GFX_ROW_RES]          = g_resolutions[cfg->res_idx].label;
        vals[GFX_ROW_FG]           = cfg->framegen ? "ON  (120Hz)" : "OFF";
        vals[GFX_ROW_INGAME_FPS]   = cfg->fps_ingame ? "60 FPS" : "30 FPS";
        vals[GFX_ROW_REPLAY_FPS]   = cfg->fps_replay ? "60 FPS" : "30 FPS";
        vals[GFX_ROW_HDR]          = cfg->hdr ? "ON" : "OFF";
        vals[GFX_ROW_VSYNC]        = cfg->vsync == 0 ? "OFF" : (cfg->vsync == 2 ? "Enable 2" : "Enable 1");
        vals[GFX_ROW_HUD]          = cfg->fps_hud == 1 ? "FPS + Ping"
                                   : (cfg->fps_hud == 2 ? "Ping Only"
                                   : (cfg->fps_hud == 3 ? "FPS Only" : "OFF"));
        vals[GFX_ROW_AF16]         = cfg->af16 ? "16x (Crisp Pitch)" : "Auto";
        vals[GFX_ROW_BGM]          = cfg->bgm_mode ? "OFF" : "ON";
        vals[GFX_ROW_QUICK_LAUNCH] = cfg->quick_launch ? "ON (Hold L1)" : "OFF";

        float ry = py + 24.0f, rh = 58.0f, gap = 8.0f;
        for (int i = 0; i < GFX_ROW_COUNT; i++) {
            float y = ry + (float)i * (rh + gap);
            draw_setting_row(c, font, &th, px + 28.0f, y, pw - 56.0f, rh, i == row, names[i], vals[i], 0);
        }
    } else if (tab == TAB_ONLINE_SIDER) {
        static const char *const names[ONL_ROW_COUNT] = {
            "Online Mode",
            "Online UDP Port (P2P)",
            "Voice Chat",
            "Built-in Sider Loader",
            "Sider Overlay Menu",
            "Sider: Stadium Server",
            "Sider: Scoreboards",
            "Sider: Kits & Badges",
            "Sider: Camera Mod",
            "Sider: Weather & Nets",
        };
        const char *vals[ONL_ROW_COUNT];
        vals[ONL_ROW_ONLINE]      = cfg->online_mode == 2 ? (is_pes21 ? "Online (PESBUL)" : "PESBUL Online")
                                  : (cfg->online_mode == 1 ? "NOBK Online" : "OFF (Fast Boot)");
        vals[ONL_ROW_UDP_PORT]    = g_udp_port_labels[(cfg->udp_port_idx >= 0 && cfg->udp_port_idx < SPFL_UDP_PORT_COUNT)
                                                      ? cfg->udp_port_idx : 0];
        vals[ONL_ROW_VOICE]       = cfg->voice_chat == 2 ? "Friendly Rooms Only"
                                  : (cfg->voice_chat == 1 ? "All Online Matches" : "OFF");
        vals[ONL_ROW_SIDER]       = cfg->sider_on ? "ON (L3+R3 Menu)" : "OFF";
        vals[ONL_ROW_OVERLAY]     = sider->loaded ? (sider->overlay ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_STADIUMS]    = sider->loaded ? (sider->stadiums ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_SCOREBOARDS] = sider->loaded ? (sider->scoreboards ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_KITS]        = sider->loaded ? (sider->kits ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_CAMERA]      = sider->loaded ? (sider->camera ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_WEATHER]     = sider->loaded ? (sider->weather_nets ? "ON" : "OFF") : "No sider.ini";

        float ry = py + 20.0f, rh = 53.0f, gap = 6.5f;
        for (int i = 0; i < ONL_ROW_COUNT; i++) {
            float y = ry + (float)i * (rh + gap);
            draw_setting_row(c, font, &th, px + 28.0f, y, pw - 56.0f, rh, i == row, names[i], vals[i], 0);
        }
        draw_round_rect(c, px + 28.0f, py + ph - 72.0f, pw - 56.0f, 50.0f, 14.0f, th.banner_bg);
        draw_round_frame(c, px + 28.0f, py + ph - 72.0f, pw - 56.0f, 50.0f, 14.0f, 1.2f, th.accent_a, th.accent_b);
        draw_text(c, font, 21.0f, 960, (int)(py + ph - 40.0f), th.hint_col,
                  "Sider: L3+R3 Toggle • L1/R1 Mod • L2/R2 Cam -/+ • D-Pad Browse  |  Keyboard: Touchpad", 1);
    } else {
        /* System Health Check Banner (Game-Aware & Themed) */
        int has_game = game_dir[0] != 0;
        int on_ssd   = has_game && strncmp(game_dir, "/data/", 6) == 0;
        char chk[1024], usb[256];
        int has_sider = 0, has_nobk = 0, has_pesbul = 0, has_usb = (find_usb_root(usb, sizeof(usb)) == 0);
        if (has_game) {
            has_sider = spfl_has_sider_dll(game_dir);
            snprintf(chk, sizeof(chk), "%s/dinput8.dll", game_dir);
            has_nobk = file_exists(chk);
            if (is_pes21) {
                has_pesbul = 1; /* Built-in PESBUL 2021 DNS Redirect */
            } else {
                snprintf(chk, sizeof(chk), "%s/FL_2027_Online.exe", game_dir);
                has_pesbul = file_exists(chk);
            }
        }
        const char *onl_str = (has_nobk && has_pesbul) ? "NOBK+PESBUL"
                            : (has_nobk ? "NOBK" : (has_pesbul ? "PESBUL" : "No"));
        char health[256];
        int stadiums = has_game ? spfl_count_stadium_packs(game_dir) : 0;
        snprintf(health, sizeof(health),
                 "%s: %s (%s) • Sider: %s (%d Stds) • Online: %s • USB: %s",
                 is_pes21 ? "PES 2021" : "FL 27",
                 has_game ? "OK" : "Missing",
                 has_game ? (on_ssd ? "SSD" : "USB") : "-",
                 has_sider ? "OK" : "No",
                 stadiums,
                 onl_str,
                 has_usb ? "OK" : "None");
        draw_round_rect(c, px + 28.0f, py + 24.0f, pw - 56.0f, 64.0f, 16.0f, th.banner_bg);
        draw_round_frame(c, px + 28.0f, py + 24.0f, pw - 56.0f, 64.0f, 16.0f, 1.8f,
                         has_game ? th.accent_a : rgba(245, 180, 65, 200),
                         has_game ? th.accent_b : rgba(245, 180, 65, 200));
        draw_text(c, font, 23.0f, 960, (int)(py + 64.0f), th.hint_col, health, 1);

        const char *actions[TOOL_ROW_COUNT];
        actions[TOOL_ROW_BACKUP]     = is_pes21 ? "Backup PES 2021 Saves to USB  (PES21_BACKUP)"
                                                : "Backup FL 27 Saves to USB  (SPFL27_BACKUP)";
        actions[TOOL_ROW_RESTORE]    = is_pes21 ? "Restore PES 2021 Saves from USB  (PES21_BACKUP)"
                                                : "Restore FL 27 Saves from USB  (SPFL27_BACKUP)";
        actions[TOOL_ROW_PATCHES]    = is_pes21 ? "Install PES 2021 Patches / Option File / Sider  (PES21_PATCHES)"
                                                : "Install FL 27 Patches / Option File / Sider  (SPFL27_PATCHES)";
        actions[TOOL_ROW_GAMEPLAY]   = is_pes21 ? "Gameplay Switcher  (dt18_all.cpk: PES 21 / Custom)"
                                                : "Gameplay Switcher  (dt18_all.cpk: FL 27 / Custom)";
        actions[TOOL_ROW_COPY_SSD]   = is_pes21 ? "Copy PES 2021 from USB to Internal SSD  (Faster Boot)"
                                                : "Copy FL 27 from USB to Internal SSD  (Faster Boot)";
        actions[TOOL_ROW_VOICE_TEST] = "Test Microphone  (DualSense / Headset)";

        float ry = py + 106.0f, rh = 72.0f, gap = 10.0f;
        for (int i = 0; i < TOOL_ROW_COUNT; i++) {
            float y = ry + (float)i * (rh + gap);
            draw_setting_row(c, font, &th, px + 28.0f, y, pw - 56.0f, rh, i == row,
                             actions[i], (i == row) ? "[ X ] Run" : "Run", 1);
        }

        if (tool_msg && tool_msg[0]) {
            draw_round_rect(c, px + 28.0f, py + ph - 72.0f, pw - 56.0f, 50.0f, 14.0f, th.banner_bg);
            draw_round_frame(c, px + 28.0f, py + ph - 72.0f, pw - 56.0f, 50.0f, 14.0f, 1.2f, th.accent_a, th.accent_b);
            draw_text(c, font, 23.0f, 960, (int)(py + ph - 40.0f), th.val_sel_col, tool_msg, 1);
        }
    }

    draw_round_rect(c, 460.0f, 944.0f, 1000.0f, 44.0f, 22.0f, rgba(8, 12, 18, 185));
    draw_text(c, font, 22.0f, 960, 974, rgba(210, 222, 235, 230),
              "L1 / R1: Switch Tab   •   D-Pad: Navigate   •   X: Select / Change   •   O: Save & Back", 1);
}

static uint32_t g_home_anim_tick;

static void render_screen(uint32_t *pixels, const SpflFont *font, int in_settings,
                          int selected, int set_tab, int set_row, const SpflConfig *cfg,
                          const SpflSiderState *sider, const char game_dirs[GAME_COUNT][SPFL_PATH],
                          const char *status_msg, const char *tool_msg, int busy)
{
    int g = (cfg->active_game == GAME_PES21) ? GAME_PES21 : GAME_FL27;
    SpflCanvas c = { pixels, 1920, 1080, 1920, 0 };
    draw_background(&c, g);
    if (!in_settings) {
        draw_bg_live_fx(&c, (float)g_home_anim_tick * 0.032f, g);
        if (g_ui_overlay) {
            if (!g_ui_overlay_valid) {
                memset(g_ui_overlay, 0, (size_t)1920 * 1080 * 4);
                SpflCanvas ov = { g_ui_overlay, 1920, 1080, 1920, 1 };
                render_home(&ov, font, selected, cfg, game_dirs, status_msg, busy);
                g_ui_overlay_valid = 1;
            }
            /* Composite only the top header+title band and bottom cards+status band (< 0.8 ms total!) */
            composite_overlay(pixels, g_ui_overlay, 10, 360);
            composite_overlay(pixels, g_ui_overlay, 690, 1030);
        } else {
            render_home(&c, font, selected, cfg, game_dirs, status_msg, busy);
        }
    } else {
        render_settings(&c, font, set_tab, set_row, cfg, sider, game_dirs[g], tool_msg);
    }
}

static void adjust_setting(SpflConfig *cfg, SpflSiderState *sider, int tab, int row, int dir,
                           const char *app, const char *game_dir)
{
    if (tab == TAB_DISPLAY) {
        switch (row) {
        case GFX_ROW_RES:        cfg->res_idx = (cfg->res_idx + dir + SPFL_RES_COUNT) % SPFL_RES_COUNT; break;
        case GFX_ROW_FG:         cfg->framegen = !cfg->framegen; break;
        case GFX_ROW_INGAME_FPS: cfg->fps_ingame = !cfg->fps_ingame; break;
        case GFX_ROW_REPLAY_FPS: cfg->fps_replay = !cfg->fps_replay; break;
        case GFX_ROW_HDR:        cfg->hdr = !cfg->hdr; break;
        case GFX_ROW_VSYNC:      cfg->vsync = (cfg->vsync + dir + 3) % 3; break;
        case GFX_ROW_HUD:        cfg->fps_hud = (cfg->fps_hud + dir + 4) % 4; break;
        case GFX_ROW_AF16:       cfg->af16 = !cfg->af16; break;
        case GFX_ROW_BGM:
            cfg->bgm_mode = !cfg->bgm_mode;
            bgm_apply_mode(app, cfg->bgm_mode);
            break;
        case GFX_ROW_QUICK_LAUNCH:
            cfg->quick_launch = !cfg->quick_launch;
            break;
        default: break;
        }
    } else if (tab == TAB_ONLINE_SIDER) {
        switch (row) {
        case ONL_ROW_ONLINE:
            if (cfg->active_game == GAME_PES21) cfg->online_mode = (cfg->online_mode == 0) ? 2 : 0;
            else cfg->online_mode = (cfg->online_mode + dir + 3) % 3;
            break;
        case ONL_ROW_UDP_PORT:    cfg->udp_port_idx = (cfg->udp_port_idx + dir + SPFL_UDP_PORT_COUNT) % SPFL_UDP_PORT_COUNT; break;
        case ONL_ROW_VOICE:       cfg->voice_chat = (cfg->voice_chat + dir + 3) % 3; break;
        case ONL_ROW_SIDER:       cfg->sider_on = !cfg->sider_on; break;
        case ONL_ROW_OVERLAY:     if (sider->loaded) { sider->overlay = !sider->overlay; sider_state_save(game_dir, sider); } break;
        case ONL_ROW_STADIUMS:    if (sider->loaded) { sider->stadiums = !sider->stadiums; sider_state_save(game_dir, sider); } break;
        case ONL_ROW_SCOREBOARDS: if (sider->loaded) { sider->scoreboards = !sider->scoreboards; sider_state_save(game_dir, sider); } break;
        case ONL_ROW_KITS:        if (sider->loaded) { sider->kits = !sider->kits; sider_state_save(game_dir, sider); } break;
        case ONL_ROW_CAMERA:      if (sider->loaded) { sider->camera = !sider->camera; sider_state_save(game_dir, sider); } break;
        case ONL_ROW_WEATHER:     if (sider->loaded) { sider->weather_nets = !sider->weather_nets; sider_state_save(game_dir, sider); } break;
        default: break;
        }
    }
}

static void present_frame(uint32_t *pixels)
{
    if (g_video_status != PW_OK) return;
    const PwPresentFrame frame = { (const uint8_t *)pixels, 1920, 1080, 1920 * 4, PW_PRESENT_BGRX8 };
    (void)pw_videoout_ps5_present_scaled(&g_video, &frame, PW_PRESENT_SCALE_FIT, 0);
}

typedef struct SpflProgCtx {
    uint32_t *pixels;
    const SpflFont *font;
    int active_game;
} SpflProgCtx;

static void draw_progress_cb(const char *title, const char *detail, float frac, void *vctx)
{
    SpflProgCtx *p = (SpflProgCtx *)vctx;
    if (!p || !p->pixels) return;
    SpflTheme th = spfl_get_theme(p->active_game == GAME_PES21);
    SpflCanvas c = { p->pixels, 1920, 1080, 1920, 0 };
    draw_background(&c, p->active_game);
    draw_round_rect(&c, 0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, th.scrim);
    float bx = 460.0f, by = 400.0f, bw = 1000.0f, bh = 260.0f;
    draw_shadow(&c, bx, by, bw, bh, 24.0f, 36.0f, rgba(0, 0, 0, 185));
    draw_shadow(&c, bx - 2.0f, by - 2.0f, bw + 4.0f, bh + 4.0f, 26.0f, 24.0f, th.panel_glow);
    draw_round_rect(&c, bx, by, bw, bh, 22.0f, th.panel_bg);
    draw_round_frame(&c, bx, by, bw, bh, 22.0f, 2.2f, th.accent_a, th.accent_b);
    draw_text(&c, p->font, 36.0f, 960, (int)(by + 74.0f), rgba(255, 255, 255, 255), title ? title : "Working...", 1);
    draw_text(&c, p->font, 26.0f, 960, (int)(by + 128.0f), th.hint_col, detail ? detail : "", 1);
    float barx = bx + 80.0f, bary = by + 168.0f, barw = bw - 160.0f, barh = 28.0f;
    draw_round_rect(&c, barx, bary, barw, barh, 14.0f, th.pill_bg);
    if (frac < 0.02f) frac = 0.02f;
    if (frac > 1.0f)  frac = 1.0f;
    draw_round_rect(&c, barx, bary, barw * frac, barh, 14.0f, th.accent_a);
    present_frame(p->pixels);
}

static int mic_test_ui_cb(const char *title, const char *detail, float level, void *vctx)
{
    draw_progress_cb(title, detail, level, vctx);
    if (g_pad_status == PW_OK && pw_pad_ps5_read(&g_pad) == PW_OK) {
        if (g_pad.core.previous_buttons & PAD_CIRCLE) return 1;
    }
    return 0;
}

void spfl27_console_run(const char *root, const char *app, void (*play_fn)(const char *id))
{
    static const PwPadKeyMap open_map[] = { { PAD_CROSS, 0x20, 0, 0, "cross" } };
    const size_t frame_bytes = (size_t)1920 * 1080 * 4;
    uint32_t *pixels;
    SpflFont font;
    PwPadPs5Ops pad_ops;
    SpflConfig cfgs[GAME_COUNT];
    SpflSiderState sider;
    char font_path[SPFL_PATH], game_dirs[GAME_COUNT][SPFL_PATH], status_msg[256] = "", tool_msg[256] = "";
    int active_game = GAME_FL27, selected = 0, in_settings = 0, set_tab = 0, set_row = 0, enter = 1;
    uint32_t prev_buttons = 0;

    if (sceSystemServiceParamGetInt(PARAM_ENTER, &enter)) enter = 1;
    active_game = load_active_game(root);
    load_saved_config(root, GAME_FL27,  &cfgs[GAME_FL27]);
    load_saved_config(root, GAME_PES21, &cfgs[GAME_PES21]);
    (void)find_game_dir_for(GAME_FL27, app, game_dirs[GAME_FL27], SPFL_PATH);
    (void)find_game_dir_for(GAME_PES21, app, game_dirs[GAME_PES21], SPFL_PATH);
    /* If saved active_game is missing but the other game is installed, select the installed one */
    if (!game_dirs[active_game][0]) {
        int other = 1 - active_game;
        if (game_dirs[other][0]) active_game = other;
    }

    if (pw_pad_ps5_platform_ops(&pad_ops) == PW_OK)
        g_pad_status = pw_pad_ps5_open(&g_pad, &pad_ops, open_map, 1);
    g_lightbar_mode = -1;
    spfl_update_lightbar(0, cfgs[active_game].online_mode, active_game);

    /* Quick Launch: boot straight into active game with zero menu flash (hold L1 to open menu) */
    if (cfgs[active_game].quick_launch && game_dirs[active_game][0]) {
        int l1_held = 0;
        for (int i = 0; i < 16; i++) {
            if (g_pad_status == PW_OK && pw_pad_ps5_read(&g_pad) == PW_OK) {
                if (g_pad.core.previous_buttons & (PAD_L1 | 0x8u)) { l1_held = 1; break; }
            }
            usleep(16000);
        }
        if (l1_held) {
            snprintf(status_msg, sizeof(status_msg), "Launcher opened (L1 held)");
        } else {
            char err[256] = "";
            if (prepare_for_play(root, app, game_dirs[active_game], &cfgs[active_game], err, sizeof(err)) == 0) {
                if (g_pad_status == PW_OK) pw_pad_ps5_close(&g_pad);
                g_pad_status = PW_ERR_STATE;
                play_fn(SPFL_PLAY_ID);
                /* Returned only if launch failed -> reopen pad and fall through to launcher */
                if (pw_pad_ps5_platform_ops(&pad_ops) == PW_OK)
                    g_pad_status = pw_pad_ps5_open(&g_pad, &pad_ops, open_map, 1);
                snprintf(status_msg, sizeof(status_msg), "Failed to launch %s",
                         active_game == GAME_PES21 ? "PES2021.exe" : "FL_2027.exe");
            } else {
                snprintf(status_msg, sizeof(status_msg), "%s", err);
            }
        }
    }

    load_launcher_bg(app);
    bgm_apply_mode(app, cfgs[active_game].bgm_mode);
    snprintf(font_path, sizeof(font_path), "%s/runtime/font.ttf", app);
    font_load(&font, font_path);

    pixels = mmap(NULL, frame_bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    g_video_status = pw_videoout_ps5_open(&g_video);
    if (pixels == MAP_FAILED || g_video_status != PW_OK) {
        if (g_pad_status == PW_OK) pw_pad_ps5_close(&g_pad);
        if (g_video_status == PW_OK) pw_videoout_ps5_close(&g_video);
        if (pixels != MAP_FAILED) munmap(pixels, frame_bytes);
        bgm_stop();
        free_launcher_bg();
        font_free(&font);
        return;
    }

    sider_state_load(game_dirs[active_game], &sider);
    g_lightbar_mode = -1;
    spfl_update_lightbar(in_settings, cfgs[active_game].online_mode, active_game);
    render_screen(pixels, &font, in_settings, selected, set_tab, set_row, &cfgs[active_game], &sider, game_dirs, status_msg, tool_msg, 0);
    present_frame(pixels);

    for (;;) {
        SpflConfig *cur_cfg = &cfgs[active_game];
        spfl_update_lightbar(in_settings, cur_cfg->online_mode, active_game);
        uint32_t cur = 0;
        if (g_pad_status == PW_OK && pw_pad_ps5_read(&g_pad) == PW_OK) {
            cur = g_pad.core.previous_buttons;
            if (g_pad.left_stick.x < 0x40) cur |= PAD_LEFT;
            if (g_pad.left_stick.x > 0xc0) cur |= PAD_RIGHT;
            if (g_pad.left_stick.y < 0x40) cur |= PAD_UP;
            if (g_pad.left_stick.y > 0xc0) cur |= PAD_DOWN;
        }
        uint32_t pressed = cur & ~prev_buttons;
        prev_buttons = cur;

        uint32_t accept = (enter == 0) ? PAD_CIRCLE : PAD_CROSS;
        uint32_t back   = (enter == 0) ? PAD_CROSS  : PAD_CIRCLE;
        int dirty = 0;
        char *cur_game_dir = game_dirs[active_game];

        if (in_settings) {
            int rcount = tab_row_count(set_tab);
            if (pressed & PAD_L1) {
                set_tab = (set_tab + TAB_COUNT - 1) % TAB_COUNT;
                set_row = 0;
                if (set_tab == TAB_ONLINE_SIDER) sider_state_load(cur_game_dir, &sider);
                dirty = 1;
            } else if (pressed & PAD_R1) {
                set_tab = (set_tab + 1) % TAB_COUNT;
                set_row = 0;
                if (set_tab == TAB_ONLINE_SIDER) sider_state_load(cur_game_dir, &sider);
                dirty = 1;
            } else if (pressed & PAD_UP) {
                set_row = (set_row + rcount - 1) % rcount;
                dirty = 1;
            } else if (pressed & PAD_DOWN) {
                set_row = (set_row + 1) % rcount;
                dirty = 1;
            } else if (set_tab == TAB_TOOLS && (pressed & accept)) {
                SpflProgCtx pctx = { pixels, &font, active_game };
                int is_pes21 = (active_game == GAME_PES21);
                if (set_row == TOOL_ROW_BACKUP)
                    (void)tool_backup_saves(root, is_pes21, tool_msg, sizeof(tool_msg), draw_progress_cb, &pctx);
                else if (set_row == TOOL_ROW_RESTORE)
                    (void)tool_restore_saves(root, is_pes21, tool_msg, sizeof(tool_msg), draw_progress_cb, &pctx);
                else if (set_row == TOOL_ROW_PATCHES)
                    (void)tool_install_patches(root, is_pes21, cur_game_dir, tool_msg, sizeof(tool_msg), draw_progress_cb, &pctx);
                else if (set_row == TOOL_ROW_GAMEPLAY)
                    (void)tool_switch_gameplay(is_pes21, cur_game_dir, tool_msg, sizeof(tool_msg));
                else if (set_row == TOOL_ROW_COPY_SSD) {
                    (void)tool_copy_to_ssd(root, is_pes21, cur_game_dir, SPFL_PATH,
                                           tool_msg, sizeof(tool_msg), draw_progress_cb, &pctx);
                    sider_state_load(cur_game_dir, &sider);
                } else if (set_row == TOOL_ROW_VOICE_TEST) {
                    bgm_stop();
                    (void)spfl_voice_run_mic_test(mic_test_ui_cb, &pctx, tool_msg, sizeof(tool_msg));
                    bgm_apply_mode(app, cur_cfg->bgm_mode);
                    prev_buttons = (g_pad_status == PW_OK && pw_pad_ps5_read(&g_pad) == PW_OK)
                                       ? g_pad.core.previous_buttons : 0;
                }
                dirty = 1;
            } else if (set_tab != TAB_TOOLS && (pressed & (PAD_RIGHT | accept))) {
                adjust_setting(cur_cfg, &sider, set_tab, set_row, +1, app, cur_game_dir);
                if (set_tab == TAB_DISPLAY && set_row == GFX_ROW_BGM)
                    cfgs[1 - active_game].bgm_mode = cur_cfg->bgm_mode;
                save_config_files(root, app, cur_cfg);
                dirty = 1;
            } else if (set_tab != TAB_TOOLS && (pressed & PAD_LEFT)) {
                adjust_setting(cur_cfg, &sider, set_tab, set_row, -1, app, cur_game_dir);
                if (set_tab == TAB_DISPLAY && set_row == GFX_ROW_BGM)
                    cfgs[1 - active_game].bgm_mode = cur_cfg->bgm_mode;
                save_config_files(root, app, cur_cfg);
                dirty = 1;
            } else if (pressed & back) {
                save_config_files(root, app, cur_cfg);
                in_settings = 0;
                snprintf(status_msg, sizeof(status_msg), "%s settings saved",
                         active_game == GAME_PES21 ? "PES 2021" : "FL 27");
                dirty = 1;
            }
        } else {
            if (pressed & (PAD_LEFT | PAD_RIGHT)) { selected = 1 - selected; status_msg[0] = 0; dirty = 1; }
            if (pressed & (PAD_L1 | PAD_R1)) {
                active_game = (pressed & PAD_R1)
                    ? ((active_game + 1) % GAME_COUNT)
                    : ((active_game + GAME_COUNT - 1) % GAME_COUNT);
                cur_cfg = &cfgs[active_game];
                cur_game_dir = game_dirs[active_game];
                sider_state_load(cur_game_dir, &sider);
                save_active_game(root, active_game);
                status_msg[0] = 0;
                dirty = 1;
            }
            if (pressed & PAD_SQUARE) {
                int tr = bgm_skip_track(+1);
                if (tr > 0) {
                    snprintf(status_msg, sizeof(status_msg), "Music: Track %d / %d", tr, g_bgm_count);
                    dirty = 1;
                }
            }
            if (pressed & PAD_TRIANGLE) {
                (void)find_game_dir_for(GAME_FL27, app, game_dirs[GAME_FL27], SPFL_PATH);
                (void)find_game_dir_for(GAME_PES21, app, game_dirs[GAME_PES21], SPFL_PATH);
                sider_state_load(cur_game_dir, &sider);
                snprintf(status_msg, sizeof(status_msg), "Rescanned storage  •  FL 27: %s  •  PES 2021: %s",
                         game_dirs[GAME_FL27][0] ? "OK" : "Missing",
                         game_dirs[GAME_PES21][0] ? "OK" : "Missing");
                dirty = 1;
            }
            if (pressed & back) {
                bgm_stop();
                if (g_pad_status == PW_OK) pw_pad_ps5_close(&g_pad);
                if (g_video_status == PW_OK) pw_videoout_ps5_close(&g_video);
                (void)sceSystemServiceLoadExec("exit", NULL);
                for (int i = 0; i < 30; i++) usleep(100000);
                break;
            }
            if (pressed & accept) {
                if (selected == 1) {
                    sider_state_load(cur_game_dir, &sider);
                    tool_msg[0] = 0;
                    in_settings = 1;
                    dirty = 1;
                } else {
                    int is_pes21 = (active_game == GAME_PES21);
                    if (!cur_game_dir[0]) (void)find_game_dir_for(active_game, app, cur_game_dir, SPFL_PATH);
                    if (!cur_game_dir[0]) {
                        snprintf(status_msg, sizeof(status_msg),
                                 is_pes21 ? "PES2021.exe not found - connect USB with \"eFootball PES 2021\""
                                          : "FL_2027.exe not found - connect USB with \"SP Football Life 2027\"");
                        dirty = 1;
                    } else {
                        if (is_pes21) {
                            snprintf(status_msg, sizeof(status_msg),
                                     cur_cfg->online_mode > 0 ? "Starting eFootball PES 2021 (Online)..."
                                                              : "Starting eFootball PES 2021...");
                        } else {
                            snprintf(status_msg, sizeof(status_msg),
                                     cur_cfg->online_mode == 2 ? "Starting Football Life 2027 (PESBUL Online)..."
                                     : (cur_cfg->online_mode == 1 ? "Starting Football Life 2027 (NOBK Online)..." : "Starting Football Life 2027..."));
                        }
                        g_ui_overlay_valid = 0;
                        render_screen(pixels, &font, 0, selected, set_tab, set_row, cur_cfg, &sider, game_dirs, status_msg, tool_msg, 1);
                        present_frame(pixels);

                        char err[256] = "";
                        if (prepare_for_play(root, app, cur_game_dir, cur_cfg, err, sizeof(err)) == 0) {
                            bgm_stop();
                            if (g_pad_status == PW_OK) pw_pad_ps5_close(&g_pad);
                            if (g_video_status == PW_OK) pw_videoout_ps5_close(&g_video);
                            g_pad_status = g_video_status = PW_ERR_STATE;
                            free_launcher_bg();
                            play_fn(SPFL_PLAY_ID);
                            /* Returned only if launch failed */
                            load_launcher_bg(app);
                            bgm_apply_mode(app, cur_cfg->bgm_mode);
                            g_video_status = pw_videoout_ps5_open(&g_video);
                            if (pw_pad_ps5_platform_ops(&pad_ops) == PW_OK)
                                g_pad_status = pw_pad_ps5_open(&g_pad, &pad_ops, open_map, 1);
                            g_lightbar_mode = -1;
                            spfl_update_lightbar(in_settings, cur_cfg->online_mode, active_game);
                            snprintf(status_msg, sizeof(status_msg), "Failed to launch %s",
                                     is_pes21 ? "PES2021.exe" : "FL_2027.exe");
                            dirty = 1;
                        } else {
                            snprintf(status_msg, sizeof(status_msg), "%s", err);
                            dirty = 1;
                        }
                    }
                }
            }
        }

        if (dirty) g_ui_overlay_valid = 0;

        static uint32_t loop_cnt = 0;
        loop_cnt++;
        if (!in_settings && (loop_cnt & 1u) == 0) {
            g_home_anim_tick++;
            dirty = 1;
        }
        if (dirty) {
            render_screen(pixels, &font, in_settings, selected, set_tab, set_row, cur_cfg, &sider, game_dirs, status_msg, tool_msg, 0);
            present_frame(pixels);
        }
        usleep(16000);
    }

    bgm_stop();
    free_launcher_bg();
    font_free(&font);
    munmap(pixels, frame_bytes);
}
