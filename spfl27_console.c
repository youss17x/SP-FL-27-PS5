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

typedef struct SpflConfig {
    int res_idx;
    int framegen;
    int fps_ingame;
    int fps_replay;
    int hdr;
    int vsync;        /* 1 = Enable 1, 2 = Enable 2, 0 = OFF */
    int fps_hud;      /* 0 = OFF, 1 = ON (DXVK_HUD) */
    int af16;         /* 0 = Auto, 1 = 16x (dxvk.conf) */
    int online_mode;  /* 0 = Fast Offline (4s boot), 1 = NOBK Online, 2 = PESBUL Online */
    int udp_port_idx; /* 0 = 5739 (Default), 1 = 10000, 2 = 12000, 3 = 15000, 4 = 20000, 5 = 35000 */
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
    TOOL_ROW_COUNT
};

#define SPFL_PREFIX_ID "spfl27"
#define SPFL_PLAY_ID   "spfl27-play"

typedef struct SpflCanvas {
    uint32_t *px;
    int w, h, stride;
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

typedef struct SpflPadLightBar { uint8_t r, g, b, pad; } SpflPadLightBar;
extern int scePadSetLightBar(int32_t handle, const SpflPadLightBar *param);

static void spfl_update_lightbar(int in_settings, int online_mode)
{
    int mode = in_settings ? 3 : online_mode;
    if (mode == g_lightbar_mode) return;
    if (g_pad_status != PW_OK || !g_pad.opened || g_pad.pad_handle < 0) return;
    SpflPadLightBar col;
    if (mode == 3)      col = (SpflPadLightBar){ 245, 195,  50, 0 }; /* Gold: Settings */
    else if (mode == 2) col = (SpflPadLightBar){ 175,  70, 255, 0 }; /* Purple: PESBUL Online */
    else if (mode == 1) col = (SpflPadLightBar){  20, 155, 255, 0 }; /* Cyan/Blue: NOBK Online */
    else                col = (SpflPadLightBar){  18, 220, 120, 0 }; /* Emerald: Offline */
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

/* ---- 2D Software Canvas (BGRX8 = 0xAARRGGBB little-endian) ---- */
static inline uint32_t rgba(int r, int g, int b, int a)
{
    return ((uint32_t)(a & 255) << 24) | ((uint32_t)(r & 255) << 16) |
           ((uint32_t)(g & 255) << 8)  |  (uint32_t)(b & 255);
}

static inline uint32_t blend_px(uint32_t dst, uint32_t src, int alpha)
{
    if (alpha <= 0) return dst;
    if (alpha >= 255) return src | 0xff000000u;
    int inv = 255 - alpha;
    int dr = (int)((dst >> 16) & 255), dg = (int)((dst >> 8) & 255), db = (int)(dst & 255);
    int sr = (int)((src >> 16) & 255), sg = (int)((src >> 8) & 255), sb = (int)(src & 255);
    int r = (sr * alpha + dr * inv) / 255;
    int g = (sg * alpha + dg * inv) / 255;
    int b = (sb * alpha + db * inv) / 255;
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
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
                row[px] = blend_px(row[px], col, a_base);
            } else if (d < 0.5f) {
                int a = (int)((0.5f - d) * (float)a_base);
                row[px] = blend_px(row[px], col, a);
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
                row[px] = blend_px(row[px], col, a);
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
                row[px] = blend_px(row[px], col, a);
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
            if (d <= -0.5f) row[px] = blend_px(row[px], col, a_base);
            else if (d < 0.5f) row[px] = blend_px(row[px], col, (int)((0.5f - d) * (float)a_base));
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
            if (d <= -0.5f) row[px] = blend_px(row[px], col, a_base);
            else if (d < 0.5f) row[px] = blend_px(row[px], col, (int)((0.5f - d) * (float)a_base));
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
            if (d <= -0.5f) row[px] = blend_px(row[px], col, a_base);
            else if (d < 0.5f) row[px] = blend_px(row[px], col, (int)((0.5f - d) * (float)a_base));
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
                        row[px] = blend_px(row[px], col, (boosted * a_base) / 255);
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

/* ---- Pure-C Animated Splash Screen (960x540 raw BGRX8, 30 FPS, zero malloc) ---- */
enum { SPFL_SPLASH_W = 960, SPFL_SPLASH_H = 540 };
static uint32_t g_splash_base[SPFL_SPLASH_W * SPFL_SPLASH_H];
static uint32_t g_splash_work[SPFL_SPLASH_W * SPFL_SPLASH_H];
static int g_splash_ready;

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
        int loaded = 0;
        if (app && app[0]) {
            char p[SPFL_PATH];
            snprintf(p, sizeof(p), "%s/sce_sys/splash.bin", app);
            int fd = open(p, O_RDONLY);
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
            for (int y = 0; y < SPFL_SPLASH_H; y++) {
                int t = (y * 255) / SPFL_SPLASH_H;
                uint32_t col = mix_col(rgba(9, 20, 30, 255), rgba(11, 38, 28, 255), t);
                uint32_t *row = g_splash_base + (size_t)y * SPFL_SPLASH_W;
                for (int x = 0; x < SPFL_SPLASH_W; x++) row[x] = col;
            }
        }
    }

    memcpy(g_splash_work, g_splash_base, bytes);
    float t = (float)step * 0.033f;
    float breathe = 0.55f + 0.45f * sinf(t * 2.6f);

    /* 1. Crisp Animated Neon Seams on the Football (cx=360, cy=355, r=88) */
    const float bcx = 360.0f, bcy = 355.0f, br = 88.0f, br2 = br * br;
    for (int y = 265; y <= 445; y++) {
        float dy = (float)y - bcy;
        uint32_t *row = g_splash_work + (size_t)y * SPFL_SPLASH_W;
        for (int x = 270; x <= 450; x++) {
            float dx = (float)x - bcx;
            float d2 = dx * dx + dy * dy;
            if (d2 > br2) continue;
            uint32_t px = row[x];
            int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
            if (g > 140 && b > 125 && (g - r) > 22) {
                float ang = atan2f(dy, dx);
                float wave = 0.5f + 0.5f * sinf(ang * 2.5f - t * 4.2f);
                float boost = (0.35f + 0.65f * wave) * breathe;
                row[x] = add_glow_px(px, (int)(22.0f * boost), (int)(125.0f * boost), (int)(115.0f * boost));
            }
        }
    }

    /* 2. Flowing Twin Neon Energy Trails along the grass around the ball */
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
            splash_add_orb(g_splash_work, x, y, rad,
                           s == 0 ? 40 : 65, s == 0 ? 245 : 220, s == 0 ? 210 : 255,
                           0.32f * fade);
        }
    }

    /* 3. Dazzling Metallic Gleam + Star Glints across "SP FOOTBALL LIFE 2027" (x=192..796, y=95..173) */
    float sweep = fmodf(t * 0.48f, 1.25f);
    if (sweep < 1.0f) {
        float sx = 165.0f + sweep * 665.0f;
        for (int y = 92; y <= 175; y++) {
            uint32_t *row = g_splash_work + (size_t)y * SPFL_SPLASH_W;
            float diag = sx + ((float)y - 134.0f) * 0.60f;
            int x0 = (int)(diag - 72.0f), x1 = (int)(diag + 72.0f);
            if (x0 < 188) x0 = 188;
            if (x1 > 800) x1 = 800;
            for (int x = x0; x <= x1; x++) {
                uint32_t px = row[x];
                int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
                if (r > 130 && g > 145 && b > 150) {
                    float d = fabsf((float)x - diag) / 72.0f;
                    float aura = (1.0f - d); aura = aura * aura;
                    float core = d < 0.28f ? (1.0f - d / 0.28f) : 0.0f;
                    core = core * core;
                    int ar = (int)(80.0f * aura + 155.0f * core);
                    int ag = (int)(140.0f * aura + 160.0f * core);
                    int ab = (int)(150.0f * aura + 160.0f * core);
                    row[x] = add_glow_px(px, ar, ag, ab);
                }
            }
        }
        if (sx > 205.0f && sx < 785.0f) {
            float sp = sinf(sweep * 3.14159f);
            splash_add_star(g_splash_work, sx, 108.0f + 14.0f * sinf(sweep * 9.0f),
                            16.0f, 185, 250, 255, 0.85f * sp);
        }
    }
    /* Breathing cyan energy flare right under the title */
    splash_add_orb(g_splash_work, 480.0f, 178.0f, 26.0f + 10.0f * breathe, 55, 240, 235, 0.36f * breathe);
    splash_add_star(g_splash_work, 480.0f, 178.0f, 18.0f + 8.0f * breathe, 145, 250, 255, 0.45f * breathe);

    /* 4. Animated Shimmer Sweep + Pulse on Bottom Signature ("PS5 PORT BY YOUSS17X • FOOTBALL WITHOUT LIMITS") */
    float sig_sweep = fmodf(t * 0.42f + 0.5f, 1.3f);
    float sig_x = 160.0f + sig_sweep * 640.0f;
    for (int y = 496; y <= 524; y++) {
        uint32_t *row = g_splash_work + (size_t)y * SPFL_SPLASH_W;
        for (int x = 180; x <= 780; x++) {
            uint32_t px = row[x];
            int g = (int)((px >> 8) & 255), b = (int)(px & 255);
            if (g > 90 || b > 90) {
                float glow = 0.22f * breathe;
                if (sig_sweep < 1.0f) {
                    float d = fabsf((float)x - sig_x) / 64.0f;
                    if (d < 1.0f) glow += (1.0f - d) * (1.0f - d) * 1.0f;
                }
                row[x] = add_glow_px(px, (int)(65.0f * glow), (int)(145.0f * glow), (int)(135.0f * glow));
            }
        }
    }

    /* 5. Gentle Rising Stadium Light Motes */
    for (int m = 0; m < 16; m++) {
        float seed = (float)m * 1.6180339f;
        float life = fmodf(t * (0.14f + 0.01f * (float)(m % 5)) + seed, 1.0f);
        float mx = 80.0f + fmodf(seed * 317.0f, 800.0f) + sinf(t * 1.4f + seed * 6.0f) * 12.0f;
        float my = 465.0f - life * 220.0f;
        float alpha = sinf(life * 3.14159f) * 0.50f;
        splash_add_orb(g_splash_work, mx, my, 4.0f, 75, 245, 220, alpha);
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

static void load_saved_config(const char *root, SpflConfig *cfg)
{
    char path[SPFL_PATH];
    size_t len = 0;
    uint8_t *buf;

    default_config(cfg);

    snprintf(path, sizeof(path),
             "%s/prefixes/" SPFL_PREFIX_ID "/drive_c/users/prospero/Documents/SPGAME/Football Life/settings.dat",
             root);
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

    snprintf(path, sizeof(path), "%s/settings.cfg", root);
    buf = read_whole_file(path, 4096, &len);
    if (buf) {
        const char *s = (const char *)buf;
        if (strstr(s, "frame_generation=1")) cfg->framegen = 1;
        if (strstr(s, "fps_hud=1"))          cfg->fps_hud = 1;
        if (strstr(s, "af16=0"))             cfg->af16 = 0;
        if (strstr(s, "online_mode=2"))      cfg->online_mode = 2;
        else if (strstr(s, "online_mode=1")) cfg->online_mode = 1;
        const char *up = strstr(s, "udp_port=");
        if (up) {
            uint32_t port = (uint32_t)strtoul(up + 9, NULL, 10);
            for (int i = 0; i < SPFL_UDP_PORT_COUNT; i++) {
                if (g_udp_ports[i] == port) { cfg->udp_port_idx = i; break; }
            }
        }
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
    const SpflRes *res = &g_resolutions[(cfg->res_idx >= 0 && cfg->res_idx < SPFL_RES_COUNT)
                                        ? cfg->res_idx : SPFL_RES_DEFAULT];
    char cfg_txt[512];
    uint32_t udp_port = g_udp_ports[(cfg->udp_port_idx >= 0 && cfg->udp_port_idx < SPFL_UDP_PORT_COUNT)
                                    ? cfg->udp_port_idx : 0];
    snprintf(cfg_txt, sizeof(cfg_txt),
             "frame_generation=%d\nwidth=%u\nheight=%u\nfps_hud=%d\naf16=%d\nonline_mode=%d\nudp_port=%u\nsider_on=%d\nbgm_mute=%d\nquick_launch=%d\n",
             cfg->framegen ? 1 : 0, res->w, res->h,
             cfg->fps_hud ? 1 : 0, cfg->af16 ? 1 : 0,
             cfg->online_mode, udp_port, cfg->sider_on ? 1 : 0,
             cfg->bgm_mode ? 1 : 0, cfg->quick_launch ? 1 : 0);
    mkdirs(root);
    snprintf(cfg_path, sizeof(cfg_path), "%s/settings.cfg", root);
    (void)write_whole_file(cfg_path, cfg_txt, strlen(cfg_txt));

    snprintf(dxvk_path, sizeof(dxvk_path), "%s/dxvk.conf", root);
    if (cfg->af16) {
        const char *dxvk_txt = "d3d11.samplerAnisotropy = 16\n";
        (void)write_whole_file(dxvk_path, dxvk_txt, strlen(dxvk_txt));
    } else {
        (void)unlink(dxvk_path);
    }

    snprintf(doc_dir, sizeof(doc_dir),
             "%s/prefixes/" SPFL_PREFIX_ID "/drive_c/users/prospero/Documents/SPGAME/Football Life",
             root);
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
    load_saved_config(root, &cfg);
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
    setenv("SPFL_FPS_HUD", cfg.fps_hud ? "1" : "0", 1);
    {
        char om_buf[8];
        snprintf(om_buf, sizeof(om_buf), "%d", cfg.online_mode);
        setenv("SPFL_ONLINE_MODE", om_buf, 1);
    }
    setenv("SPFL_LOAD_SIDER", (cfg.sider_on || cfg.online_mode == 2) ? "1" : "0", 1);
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
static int find_game_dir(const char *app, char *out, size_t out_size)
{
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

    int use_pesbul = (cfg->online_mode == 2);
    int use_nobk   = (cfg->online_mode == 1);
    if (use_pesbul) {
        char pexe[SPFL_PATH];
        snprintf(pexe, sizeof(pexe), "%s/FL_2027_Online.exe", game_dir);
        if (!file_exists(pexe)) {
            snprintf(err, err_size, "FL_2027_Online.exe not found (Install PESBUL first)");
            return -1;
        }
    }
    if (cfg->sider_on || use_pesbul || cfg->fps_hud) install_sider_loader(app, prefix_dir);
    sider_sync_online_mode(game_dir, cfg->online_mode);
    spfl_sync_sys_ini(root, game_dir, use_pesbul);
    save_config_files(root, app, cfg);

    snprintf(games_dir, sizeof(games_dir), "%s/drive_c/Games", prefix_dir);
    mkdirs(games_dir);
    snprintf(link_table, sizeof(link_table), "%s/.pw-symlinks", games_dir);
    snprintf(link_line, sizeof(link_line), "SP Football Life 2027\t%s\n", game_dir);
    if (write_whole_file(link_table, link_line, strlen(link_line)) != 0) {
        snprintf(err, err_size, "Cannot write link table");
        return -1;
    }

    snprintf(profiles_dir, sizeof(profiles_dir), "%s/profiles", root);
    mkdirs(profiles_dir);
    snprintf(prof_path, sizeof(prof_path), "%s/" SPFL_PLAY_ID ".profile", profiles_dir);
    snprintf(content, sizeof(content),
             "; SP FL 27 PS5\n"
             "[application]\n"
             "id = " SPFL_PLAY_ID "\n"
             "name = SP FL 27\n"
             "executable = C:\\Games\\SP Football Life 2027\\%s\n"
             "working_directory = C:\\Games\\SP Football Life 2027\n"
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
             use_pesbul ? "FL_2027_Online.exe" : "FL_2027.exe",
             (cfg->sider_on || use_pesbul || cfg->fps_hud) ? "n,b" : "b",
             use_nobk ? "n,b" : "b",
             res->w, res->h);
    if (write_whole_file(prof_path, content, strlen(content)) != 0) {
        snprintf(err, err_size, "Cannot write profile");
        return -1;
    }
    return 0;
}

/* ---- Luxury Stadium Glassmorphism UI ---- */
static void load_launcher_bg(const char *app)
{
    const size_t bytes = (size_t)1920 * 1080 * 4;
    if (g_bg_pixels) return;
    g_bg_pixels = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (g_bg_pixels == MAP_FAILED) { g_bg_pixels = NULL; return; }
    int ok = 0;
    if (app && app[0]) {
        char p[SPFL_PATH];
        snprintf(p, sizeof(p), "%s/sce_sys/bg.bin", app);
        int fd = open(p, O_RDONLY);
        if (fd >= 0) {
            size_t got = 0;
            while (got < bytes) {
                ssize_t r = read(fd, (uint8_t *)g_bg_pixels + got, bytes - got);
                if (r <= 0) break;
                got += (size_t)r;
            }
            close(fd);
            if (got == bytes) ok = 1;
        }
    }
    if (!ok) { munmap(g_bg_pixels, bytes); g_bg_pixels = NULL; }
}

static void free_launcher_bg(void)
{
    if (g_bg_pixels) { munmap(g_bg_pixels, (size_t)1920 * 1080 * 4); g_bg_pixels = NULL; }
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

static void draw_bg_live_fx(SpflCanvas *c, float t)
{
    float breathe = 0.55f + 0.45f * sinf(t * 2.4f);

    /* 1. Dazzling Metallic Gleam + Star Glint across "SP FOOTBALL LIFE 2027" (x=384..1592, y=190..346) */
    float sweep = fmodf(t * 0.45f, 1.3f);
    if (sweep < 1.0f) {
        float sx = 330.0f + sweep * 1330.0f;
        for (int y = 186; y <= 350; y++) {
            uint32_t *row = c->px + (size_t)y * (size_t)c->stride;
            float diag = sx + ((float)y - 268.0f) * 0.60f;
            int x0 = (int)(diag - 135.0f), x1 = (int)(diag + 135.0f);
            if (x0 < 376) x0 = 376;
            if (x1 > 1600) x1 = 1600;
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
        if (sx > 410.0f && sx < 1570.0f) {
            float sp = sinf(sweep * 3.14159f);
            bg_add_star(c, sx, 216.0f + 26.0f * sinf(sweep * 9.0f),
                        30.0f, 185, 250, 255, 0.85f * sp);
        }
    }
    bg_add_orb(c, 960.0f, 356.0f, 48.0f + 16.0f * breathe, 55, 240, 235, 0.34f * breathe);
    bg_add_star(c, 960.0f, 356.0f, 34.0f + 12.0f * breathe, 145, 250, 255, 0.42f * breathe);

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

static void draw_background(SpflCanvas *c)
{
    if (g_bg_pixels) { memcpy(c->px, g_bg_pixels, (size_t)1920 * 1080 * 4); return; }
    for (int y = 0; y < c->h; y++) {
        uint32_t col = mix_col(rgba(6, 14, 24, 255), rgba(9, 32, 24, 255), (y * 255) / c->h);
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
                      int selected, int enabled, const char *title, const char *sub, int is_play)
{
    uint32_t accent_a = is_play ? rgba(42, 235, 145, 255) : rgba(70, 185, 255, 255);
    uint32_t accent_b = is_play ? rgba(16, 165, 105, 255) : rgba(38, 120, 230, 255);
    uint32_t fill     = selected ? rgba(10, 24, 32, 224)  : rgba(8, 16, 24, 188);
    uint32_t text_col = enabled ? (selected ? rgba(255, 255, 255, 255) : rgba(220, 232, 240, 245))
                                : rgba(130, 145, 152, 190);
    uint32_t sub_col  = enabled ? (selected ? rgba(160, 235, 200, 250) : rgba(165, 188, 200, 215))
                                : rgba(110, 125, 132, 170);

    if (selected) {
        draw_shadow(c, x - 6.0f, y - 6.0f, w + 12.0f, h + 12.0f, 28.0f, 34.0f,
                    is_play ? rgba(32, 225, 135, 115) : rgba(60, 175, 255, 115));
    } else {
        draw_shadow(c, x, y + 4.0f, w, h, 24.0f, 20.0f, rgba(0, 0, 0, 120));
    }
    draw_round_rect(c, x, y, w, h, 24.0f, fill);
    if (selected) draw_round_frame(c, x, y, w, h, 24.0f, 3.5f, accent_a, accent_b);
    else          draw_round_frame(c, x, y, w, h, 24.0f, 1.5f, rgba(255, 255, 255, 52), rgba(255, 255, 255, 52));

    float cx = x + 82.0f, cy = y + h * 0.5f;
    draw_circle(c, cx, cy, 42.0f, selected ? accent_a : rgba(255, 255, 255, 24));
    if (is_play) draw_soccer_ball(c, cx, cy, 24.0f, selected ? rgba(6, 22, 16, 255) : rgba(235, 245, 250, 235));
    else         draw_gear(c, cx, cy, 23.0f, selected ? rgba(8, 20, 34, 255) : rgba(235, 245, 250, 235));

    int tx = (int)(x + 150.0f);
    draw_text(c, font, 44.0f, tx, (int)(cy - 4.0f),  text_col, title, 0);
    draw_text(c, font, 26.0f, tx, (int)(cy + 34.0f), sub_col,  sub,   0);
}

static void render_home(SpflCanvas *c, const SpflFont *font, int selected, const SpflConfig *cfg,
                        const char *game_dir, const char *status_msg, int busy)
{
    const SpflRes *res = &g_resolutions[cfg->res_idx];
    int found = game_dir[0] != 0;

    if (!g_bg_pixels) {
        draw_text(c, font, 80.0f, 960, 210, rgba(255, 255, 255, 255), "SP FOOTBALL LIFE 2027", 1);
    }

    const char *play_sub = cfg->online_mode == 2 ? "Online Mode (PESBUL)"
                         : (cfg->online_mode == 1 ? "Online Mode (NOBK)"
                         : (cfg->sider_on ? "Kick Off  •  Sider ON" : "Kick Off  •  Fast Boot"));

    char set_sub[128];
    snprintf(set_sub, sizeof(set_sub), "%s  •  %s  •  HDR %s",
             res->short_label,
             cfg->framegen ? "120 FG" : (cfg->fps_ingame ? "60 FPS" : "30 FPS"),
             cfg->hdr ? "ON" : "OFF");

    draw_card(c, font, 355.0f, 740.0f, 565.0f, 168.0f, selected == 0 && !busy, found, "PLAY", play_sub, 1);
    draw_card(c, font, 1000.0f, 740.0f, 565.0f, 168.0f, selected == 1 && !busy, 1, "SETTINGS", set_sub, 0);

    if ((status_msg && status_msg[0]) || !found) {
        draw_round_rect(c, 520.0f, 945.0f, 880.0f, 58.0f, 16.0f, rgba(6, 14, 22, 220));
        uint32_t fc = found ? rgba(55, 220, 145, 140) : rgba(245, 180, 65, 175);
        draw_round_frame(c, 520.0f, 945.0f, 880.0f, 58.0f, 16.0f, 1.5f, fc, fc);
        if (status_msg && status_msg[0]) {
            draw_text(c, font, 26.0f, 960, 983, rgba(175, 245, 210, 255), status_msg, 1);
        } else {
            draw_text(c, font, 26.0f, 960, 983, rgba(255, 200, 95, 255),
                      "Game folder not found - connect USB and press Triangle", 1);
        }
    }
}

static int tab_row_count(int tab)
{
    if (tab == TAB_DISPLAY)      return GFX_ROW_COUNT;
    if (tab == TAB_ONLINE_SIDER) return ONL_ROW_COUNT;
    return TOOL_ROW_COUNT;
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

    draw_round_rect(c, 0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, rgba(4, 10, 16, 190));
    draw_text(c, font, 56.0f, 960, 118, rgba(255, 255, 255, 255), "SETTINGS", 1);

    /* Tab bar (L1 / R1) */
    float tx0 = 340.0f, ty = 148.0f, tw = 400.0f, th = 56.0f, tgap = 20.0f;
    for (int t = 0; t < TAB_COUNT; t++) {
        float x = tx0 + (float)t * (tw + tgap);
        int active = (t == tab);
        draw_round_rect(c, x, ty, tw, th, 14.0f,
                        active ? rgba(22, 60, 74, 245) : rgba(12, 22, 30, 200));
        if (active)
            draw_round_frame(c, x, ty, tw, th, 14.0f, 2.5f, rgba(45, 230, 145, 255), rgba(70, 175, 255, 255));
        else
            draw_round_frame(c, x, ty, tw, th, 14.0f, 1.2f, rgba(255, 255, 255, 36), rgba(255, 255, 255, 36));
        draw_text(c, font, 24.0f, (int)(x + tw * 0.5f), (int)(ty + 37.0f),
                  active ? rgba(255, 255, 255, 255) : rgba(165, 190, 205, 210), tab_names[t], 1);
    }

    float px = 340.0f, py = 224.0f, pw = 1240.0f, ph = 696.0f;
    draw_shadow(c, px, py, pw, ph, 26.0f, 36.0f, rgba(0, 0, 0, 170));
    draw_round_rect(c, px, py, pw, ph, 24.0f, rgba(10, 20, 28, 236));
    draw_round_frame(c, px, py, pw, ph, 24.0f, 2.0f, rgba(75, 195, 255, 125), rgba(75, 195, 255, 125));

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
        vals[GFX_ROW_HUD]          = cfg->fps_hud ? "ON" : "OFF";
        vals[GFX_ROW_AF16]         = cfg->af16 ? "16x (Crisp Pitch)" : "Auto";
        vals[GFX_ROW_BGM]          = cfg->bgm_mode ? "OFF" : "ON";
        vals[GFX_ROW_QUICK_LAUNCH] = cfg->quick_launch ? "ON (Hold L1: Menu)" : "OFF";

        float ry = py + 22.0f, rh = 58.0f, gap = 7.0f;
        for (int i = 0; i < GFX_ROW_COUNT; i++) {
            int sel = (i == row);
            float y = ry + (float)i * (rh + gap);
            draw_round_rect(c, px + 28.0f, y, pw - 56.0f, rh, 12.0f,
                            sel ? rgba(22, 52, 64, 245) : rgba(14, 28, 38, 180));
            if (sel) draw_round_frame(c, px + 28.0f, y, pw - 56.0f, rh, 12.0f, 2.5f,
                                      rgba(45, 230, 145, 255), rgba(70, 175, 255, 255));
            else     draw_round_frame(c, px + 28.0f, y, pw - 56.0f, rh, 12.0f, 1.2f,
                                      rgba(255, 255, 255, 26), rgba(255, 255, 255, 26));
            draw_text(c, font, 25.0f, (int)(px + 62.0f), (int)(y + 38.0f),
                      sel ? rgba(255, 255, 255, 255) : rgba(205, 222, 232, 230), names[i], 0);
            char val_disp[96];
            snprintf(val_disp, sizeof(val_disp), sel ? "<  %s  >" : "%s", vals[i]);
            draw_text(c, font, 25.0f, (int)(px + pw - 250.0f), (int)(y + 38.0f),
                      sel ? rgba(85, 245, 170, 255) : rgba(155, 205, 235, 235), val_disp, 1);
        }
    } else if (tab == TAB_ONLINE_SIDER) {
        static const char *const names[ONL_ROW_COUNT] = {
            "Online Mode",
            "Online UDP Port (P2P)",
            "Built-in Sider Loader",
            "Sider Overlay Menu",
            "Sider: Stadium Server",
            "Sider: Scoreboards",
            "Sider: Kits & Badges",
            "Sider: Camera Mod",
            "Sider: Weather & Nets",
        };
        const char *vals[ONL_ROW_COUNT];
        vals[ONL_ROW_ONLINE]      = cfg->online_mode == 2 ? "PESBUL Online"
                                  : (cfg->online_mode == 1 ? "NOBK Online" : "OFF (Fast 4s Boot)");
        vals[ONL_ROW_UDP_PORT]    = g_udp_port_labels[(cfg->udp_port_idx >= 0 && cfg->udp_port_idx < SPFL_UDP_PORT_COUNT)
                                                      ? cfg->udp_port_idx : 0];
        vals[ONL_ROW_SIDER]       = cfg->sider_on ? "ON  (L3+R3 Menu)" : "OFF";
        vals[ONL_ROW_OVERLAY]     = sider->loaded ? (sider->overlay ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_STADIUMS]    = sider->loaded ? (sider->stadiums ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_SCOREBOARDS] = sider->loaded ? (sider->scoreboards ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_KITS]        = sider->loaded ? (sider->kits ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_CAMERA]      = sider->loaded ? (sider->camera ? "ON" : "OFF") : "No sider.ini";
        vals[ONL_ROW_WEATHER]     = sider->loaded ? (sider->weather_nets ? "ON" : "OFF") : "No sider.ini";

        float ry = py + 22.0f, rh = 58.0f, gap = 7.0f;
        for (int i = 0; i < ONL_ROW_COUNT; i++) {
            int sel = (i == row);
            float y = ry + (float)i * (rh + gap);
            draw_round_rect(c, px + 28.0f, y, pw - 56.0f, rh, 12.0f,
                            sel ? rgba(22, 52, 64, 245) : rgba(14, 28, 38, 180));
            if (sel) draw_round_frame(c, px + 28.0f, y, pw - 56.0f, rh, 12.0f, 2.5f,
                                      rgba(45, 230, 145, 255), rgba(70, 175, 255, 255));
            else     draw_round_frame(c, px + 28.0f, y, pw - 56.0f, rh, 12.0f, 1.2f,
                                      rgba(255, 255, 255, 26), rgba(255, 255, 255, 26));
            draw_text(c, font, 26.0f, (int)(px + 62.0f), (int)(y + 41.0f),
                      sel ? rgba(255, 255, 255, 255) : rgba(205, 222, 232, 230), names[i], 0);
            char val_disp[96];
            snprintf(val_disp, sizeof(val_disp), sel ? "<  %s  >" : "%s", vals[i]);
            draw_text(c, font, 26.0f, (int)(px + pw - 250.0f), (int)(y + 41.0f),
                      sel ? rgba(85, 245, 170, 255) : rgba(155, 205, 235, 235), val_disp, 1);
        }
        draw_round_rect(c, px + 28.0f, py + ph - 72.0f, pw - 56.0f, 50.0f, 12.0f, rgba(8, 28, 38, 225));
        draw_text(c, font, 21.0f, 960, (int)(py + ph - 40.0f), rgba(155, 235, 200, 245),
                  "Sider: L3+R3 Toggle • L1/R1 Mod • L2/R2 Cam -/+ • D-Pad Browse  |  Keyboard: Touchpad", 1);
    } else {
        /* System Health Check Banner */
        int has_game = game_dir[0] != 0;
        int on_ssd   = has_game && strncmp(game_dir, "/data/", 6) == 0;
        char chk[1024], usb[256];
        int has_sider = 0, has_nobk = 0, has_pesbul = 0, has_usb = (find_usb_root(usb, sizeof(usb)) == 0);
        if (has_game) {
            snprintf(chk, sizeof(chk), "%s/SiderAddons/sider.dll", game_dir);
            has_sider = file_exists(chk);
            snprintf(chk, sizeof(chk), "%s/dinput8.dll", game_dir);
            has_nobk = file_exists(chk);
            snprintf(chk, sizeof(chk), "%s/FL_2027_Online.exe", game_dir);
            has_pesbul = file_exists(chk);
        }
        const char *onl_str = (has_nobk && has_pesbul) ? "NOBK+PESBUL"
                            : (has_nobk ? "NOBK" : (has_pesbul ? "PESBUL" : "No"));
        char health[256];
        int stadiums = has_game ? spfl_count_stadium_packs(game_dir) : 0;
        snprintf(health, sizeof(health),
                 "Game: %s (%s) • Sider: %s (%d Stds) • Online: %s • USB: %s",
                 has_game ? "OK" : "Missing",
                 has_game ? (on_ssd ? "SSD" : "USB") : "-",
                 has_sider ? "OK" : "No",
                 stadiums,
                 onl_str,
                 has_usb ? "OK" : "None");
        draw_round_rect(c, px + 28.0f, py + 24.0f, pw - 56.0f, 64.0f, 14.0f, rgba(8, 30, 42, 230));
        draw_round_frame(c, px + 28.0f, py + 24.0f, pw - 56.0f, 64.0f, 14.0f, 1.5f,
                         has_game ? rgba(55, 225, 150, 150) : rgba(245, 180, 65, 175),
                         has_game ? rgba(70, 175, 255, 150) : rgba(245, 180, 65, 175));
        draw_text(c, font, 23.0f, 960, (int)(py + 64.0f), rgba(185, 245, 220, 255), health, 1);

        static const char *const actions[TOOL_ROW_COUNT] = {
            "Backup Saves to USB  (SPFL27_BACKUP)",
            "Restore Saves from USB  (SPFL27_BACKUP)",
            "Install Patches / Option File / Sider / NOBK  (SPFL27_PATCHES)",
            "Gameplay Switcher  (dt18_all.cpk: FL27 / Custom)",
            "Copy Game from USB to Internal SSD  (Faster Boot)",
        };
        float ry = py + 112.0f, rh = 86.0f, gap = 14.0f;
        for (int i = 0; i < TOOL_ROW_COUNT; i++) {
            int sel = (i == row);
            float y = ry + (float)i * (rh + gap);
            draw_round_rect(c, px + 28.0f, y, pw - 56.0f, rh, 14.0f,
                            sel ? rgba(22, 52, 64, 245) : rgba(14, 28, 38, 180));
            if (sel) draw_round_frame(c, px + 28.0f, y, pw - 56.0f, rh, 14.0f, 2.5f,
                                      rgba(45, 230, 145, 255), rgba(70, 175, 255, 255));
            else     draw_round_frame(c, px + 28.0f, y, pw - 56.0f, rh, 14.0f, 1.2f,
                                      rgba(255, 255, 255, 26), rgba(255, 255, 255, 26));
            draw_text(c, font, 26.0f, (int)(px + 62.0f), (int)(y + 52.0f),
                      sel ? rgba(255, 255, 255, 255) : rgba(205, 222, 232, 230), actions[i], 0);
            draw_text(c, font, 24.0f, (int)(px + pw - 140.0f), (int)(y + 52.0f),
                      sel ? rgba(85, 245, 170, 255) : rgba(140, 185, 210, 210), sel ? "[ X ] Run" : "Run", 1);
        }

        if (tool_msg && tool_msg[0]) {
            draw_round_rect(c, px + 28.0f, py + ph - 72.0f, pw - 56.0f, 50.0f, 12.0f, rgba(10, 34, 44, 235));
            draw_text(c, font, 23.0f, 960, (int)(py + ph - 40.0f), rgba(165, 245, 205, 255), tool_msg, 1);
        }
    }

    draw_text(c, font, 23.0f, 960, 965, rgba(185, 210, 225, 220),
              "L1 / R1: Switch Tab   •   D-Pad: Navigate   •   X: Select / Change   •   O: Save & Back", 1);
}

static uint32_t g_home_anim_tick;

static void render_screen(uint32_t *pixels, const SpflFont *font, int in_settings,
                          int selected, int set_tab, int set_row, const SpflConfig *cfg,
                          const SpflSiderState *sider, const char *game_dir,
                          const char *status_msg, const char *tool_msg, int busy)
{
    SpflCanvas c = { pixels, 1920, 1080, 1920 };
    draw_background(&c);
    if (!in_settings) draw_bg_live_fx(&c, (float)g_home_anim_tick * 0.032f);
    if (in_settings) render_settings(&c, font, set_tab, set_row, cfg, sider, game_dir, tool_msg);
    else             render_home(&c, font, selected, cfg, game_dir, status_msg, busy);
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
        case GFX_ROW_HUD:        cfg->fps_hud = !cfg->fps_hud; break;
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
        case ONL_ROW_ONLINE:      cfg->online_mode = (cfg->online_mode + dir + 3) % 3; break;
        case ONL_ROW_UDP_PORT:    cfg->udp_port_idx = (cfg->udp_port_idx + dir + SPFL_UDP_PORT_COUNT) % SPFL_UDP_PORT_COUNT; break;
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
} SpflProgCtx;

static void draw_progress_cb(const char *title, const char *detail, float frac, void *vctx)
{
    SpflProgCtx *p = (SpflProgCtx *)vctx;
    if (!p || !p->pixels) return;
    SpflCanvas c = { p->pixels, 1920, 1080, 1920 };
    draw_background(&c);
    draw_round_rect(&c, 0.0f, 0.0f, 1920.0f, 1080.0f, 0.0f, rgba(4, 10, 16, 200));
    float bx = 460.0f, by = 400.0f, bw = 1000.0f, bh = 260.0f;
    draw_shadow(&c, bx, by, bw, bh, 24.0f, 34.0f, rgba(0, 0, 0, 180));
    draw_round_rect(&c, bx, by, bw, bh, 22.0f, rgba(10, 22, 32, 242));
    draw_round_frame(&c, bx, by, bw, bh, 22.0f, 2.0f, rgba(45, 230, 145, 220), rgba(70, 175, 255, 220));
    draw_text(&c, p->font, 36.0f, 960, (int)(by + 74.0f), rgba(255, 255, 255, 255), title ? title : "Working...", 1);
    draw_text(&c, p->font, 26.0f, 960, (int)(by + 128.0f), rgba(165, 230, 210, 240), detail ? detail : "", 1);
    float barx = bx + 80.0f, bary = by + 168.0f, barw = bw - 160.0f, barh = 28.0f;
    draw_round_rect(&c, barx, bary, barw, barh, 14.0f, rgba(20, 38, 50, 235));
    if (frac < 0.02f) frac = 0.02f;
    if (frac > 1.0f)  frac = 1.0f;
    draw_round_rect(&c, barx, bary, barw * frac, barh, 14.0f, rgba(45, 230, 145, 255));
    present_frame(p->pixels);
}

void spfl27_console_run(const char *root, const char *app, void (*play_fn)(const char *id))
{
    static const PwPadKeyMap open_map[] = { { PAD_CROSS, 0x20, 0, 0, "cross" } };
    const size_t frame_bytes = (size_t)1920 * 1080 * 4;
    uint32_t *pixels;
    SpflFont font;
    PwPadPs5Ops pad_ops;
    SpflConfig cfg;
    SpflSiderState sider;
    char font_path[SPFL_PATH], game_dir[SPFL_PATH], status_msg[256] = "", tool_msg[256] = "";
    int selected = 0, in_settings = 0, set_tab = 0, set_row = 0, enter = 1;
    uint32_t prev_buttons = 0;

    if (sceSystemServiceParamGetInt(PARAM_ENTER, &enter)) enter = 1;
    load_saved_config(root, &cfg);
    (void)find_game_dir(app, game_dir, sizeof(game_dir));

    if (pw_pad_ps5_platform_ops(&pad_ops) == PW_OK)
        g_pad_status = pw_pad_ps5_open(&g_pad, &pad_ops, open_map, 1);
    g_lightbar_mode = -1;
    spfl_update_lightbar(0, cfg.online_mode);

    /* Quick Launch: boot straight into FL_2027.exe with zero menu flash (hold L1 to open menu) */
    if (cfg.quick_launch && game_dir[0]) {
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
            if (prepare_for_play(root, app, game_dir, &cfg, err, sizeof(err)) == 0) {
                if (g_pad_status == PW_OK) pw_pad_ps5_close(&g_pad);
                g_pad_status = PW_ERR_STATE;
                play_fn(SPFL_PLAY_ID);
                /* Returned only if launch failed -> reopen pad and fall through to launcher */
                if (pw_pad_ps5_platform_ops(&pad_ops) == PW_OK)
                    g_pad_status = pw_pad_ps5_open(&g_pad, &pad_ops, open_map, 1);
                snprintf(status_msg, sizeof(status_msg), "Failed to launch FL_2027.exe");
            } else {
                snprintf(status_msg, sizeof(status_msg), "%s", err);
            }
        }
    }

    load_launcher_bg(app);
    bgm_apply_mode(app, cfg.bgm_mode);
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

    sider_state_load(game_dir, &sider);
    g_lightbar_mode = -1;
    spfl_update_lightbar(in_settings, cfg.online_mode);
    render_screen(pixels, &font, in_settings, selected, set_tab, set_row, &cfg, &sider, game_dir, status_msg, tool_msg, 0);
    present_frame(pixels);

    for (;;) {
        spfl_update_lightbar(in_settings, cfg.online_mode);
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

        if (in_settings) {
            int rcount = tab_row_count(set_tab);
            if (pressed & PAD_L1) {
                set_tab = (set_tab + TAB_COUNT - 1) % TAB_COUNT;
                set_row = 0;
                if (set_tab == TAB_ONLINE_SIDER) sider_state_load(game_dir, &sider);
                dirty = 1;
            } else if (pressed & PAD_R1) {
                set_tab = (set_tab + 1) % TAB_COUNT;
                set_row = 0;
                if (set_tab == TAB_ONLINE_SIDER) sider_state_load(game_dir, &sider);
                dirty = 1;
            } else if (pressed & PAD_UP) {
                set_row = (set_row + rcount - 1) % rcount;
                dirty = 1;
            } else if (pressed & PAD_DOWN) {
                set_row = (set_row + 1) % rcount;
                dirty = 1;
            } else if (set_tab == TAB_TOOLS && (pressed & accept)) {
                SpflProgCtx pctx = { pixels, &font };
                if (set_row == TOOL_ROW_BACKUP)
                    (void)tool_backup_saves(root, tool_msg, sizeof(tool_msg), draw_progress_cb, &pctx);
                else if (set_row == TOOL_ROW_RESTORE)
                    (void)tool_restore_saves(root, tool_msg, sizeof(tool_msg), draw_progress_cb, &pctx);
                else if (set_row == TOOL_ROW_PATCHES)
                    (void)tool_install_patches(root, game_dir, tool_msg, sizeof(tool_msg), draw_progress_cb, &pctx);
                else if (set_row == TOOL_ROW_GAMEPLAY)
                    (void)tool_switch_gameplay(game_dir, tool_msg, sizeof(tool_msg));
                else if (set_row == TOOL_ROW_COPY_SSD) {
                    (void)tool_copy_to_ssd(root, game_dir, sizeof(game_dir), tool_msg, sizeof(tool_msg), draw_progress_cb, &pctx);
                    sider_state_load(game_dir, &sider);
                }
                dirty = 1;
            } else if (set_tab != TAB_TOOLS && (pressed & (PAD_RIGHT | accept))) {
                adjust_setting(&cfg, &sider, set_tab, set_row, +1, app, game_dir);
                save_config_files(root, app, &cfg);
                dirty = 1;
            } else if (set_tab != TAB_TOOLS && (pressed & PAD_LEFT)) {
                adjust_setting(&cfg, &sider, set_tab, set_row, -1, app, game_dir);
                save_config_files(root, app, &cfg);
                dirty = 1;
            } else if (pressed & back) {
                save_config_files(root, app, &cfg);
                in_settings = 0;
                snprintf(status_msg, sizeof(status_msg), "Settings saved");
                dirty = 1;
            }
        } else {
            if (pressed & (PAD_LEFT | PAD_RIGHT)) { selected = 1 - selected; status_msg[0] = 0; dirty = 1; }
            if (pressed & (PAD_L1 | PAD_R1)) {
                int tr = bgm_skip_track((pressed & PAD_R1) ? +1 : -1);
                if (tr > 0) {
                    snprintf(status_msg, sizeof(status_msg), "Launcher Music: Track %d / %d  (L1/R1 to switch)", tr, g_bgm_count);
                    dirty = 1;
                }
            }
            if (pressed & PAD_TRIANGLE) {
                (void)find_game_dir(app, game_dir, sizeof(game_dir));
                sider_state_load(game_dir, &sider);
                status_msg[0] = 0;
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
                    sider_state_load(game_dir, &sider);
                    tool_msg[0] = 0;
                    in_settings = 1;
                    dirty = 1;
                } else {
                    if (!game_dir[0]) (void)find_game_dir(app, game_dir, sizeof(game_dir));
                    if (!game_dir[0]) {
                        snprintf(status_msg, sizeof(status_msg),
                                 "FL_2027.exe not found - connect USB with \"SP Football Life 2027\"");
                        dirty = 1;
                    } else {
                        snprintf(status_msg, sizeof(status_msg),
                                 cfg.online_mode == 2 ? "Starting SP FL 27 (PESBUL Online)..."
                                 : (cfg.online_mode == 1 ? "Starting SP FL 27 (NOBK Online)..." : "Starting SP Football Life 2027..."));
                        render_screen(pixels, &font, 0, selected, set_tab, set_row, &cfg, &sider, game_dir, status_msg, tool_msg, 1);
                        present_frame(pixels);

                        char err[256] = "";
                        if (prepare_for_play(root, app, game_dir, &cfg, err, sizeof(err)) == 0) {
                            bgm_stop();
                            if (g_pad_status == PW_OK) pw_pad_ps5_close(&g_pad);
                            if (g_video_status == PW_OK) pw_videoout_ps5_close(&g_video);
                            g_pad_status = g_video_status = PW_ERR_STATE;
                            free_launcher_bg();
                            play_fn(SPFL_PLAY_ID);
                            /* Returned only if launch failed */
                            load_launcher_bg(app);
                            bgm_apply_mode(app, cfg.bgm_mode);
                            g_video_status = pw_videoout_ps5_open(&g_video);
                            if (pw_pad_ps5_platform_ops(&pad_ops) == PW_OK)
                                g_pad_status = pw_pad_ps5_open(&g_pad, &pad_ops, open_map, 1);
                            g_lightbar_mode = -1;
                            spfl_update_lightbar(in_settings, cfg.online_mode);
                            snprintf(status_msg, sizeof(status_msg), "Failed to launch FL_2027.exe");
                            dirty = 1;
                        } else {
                            snprintf(status_msg, sizeof(status_msg), "%s", err);
                            dirty = 1;
                        }
                    }
                }
            }
        }

        static uint32_t loop_cnt = 0;
        loop_cnt++;
        if (!in_settings && (loop_cnt & 1u) == 0) {
            g_home_anim_tick++;
            dirty = 1;
        }
        if (dirty) {
            render_screen(pixels, &font, in_settings, selected, set_tab, set_row, &cfg, &sider, game_dir, status_msg, tool_msg, 0);
            present_frame(pixels);
        }
        usleep(16000);
    }

    bgm_stop();
    free_launcher_bg();
    font_free(&font);
    munmap(pixels, frame_bytes);
}
