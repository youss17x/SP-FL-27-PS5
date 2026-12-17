/*
 * SP FL 27 PS5 — Luxury Glassmorphism FPS & Online Ping HUD (D3D11)
 *
 * Pure D3D11 alpha-blended pill rendered in top-left via IDXGISwapChain::Present
 * vtable hook (compatible with Sider's MinHook and all resolutions 720p..4K).
 * Reads live smoothed RTT (ms) from ws2_32.dll shared memory "SPFL27_NET_STATS".
 */
#ifndef SPFL_HUD_H
#define SPFL_HUD_H

#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    volatile LONG ping_ms;
    volatile LONG mode;
    volatile ULONGLONG last_ts;
} spfl_net_stats_t;

typedef struct {
    uint32_t magic;
    volatile uint32_t enabled;
    volatile uint32_t peer_ipv4_be;
    volatile uint64_t peer_last_ms;
    volatile uint32_t tx_speaking;
    volatile uint32_t rx_speaking;
    volatile uint32_t rx_packets;
    volatile uint32_t tx_packets;
    volatile uint32_t mic_level_pct;
    volatile uint32_t mic_muted;
    volatile uint32_t peer_voice_on;
    volatile uint32_t peer_muted;
    volatile uint32_t voice_mode;
    volatile uint32_t room_active;
    volatile uint32_t soft_mute;
    volatile uint32_t vol_idx;
    volatile uint32_t team_rgb;
    volatile uint32_t match_evt_seq;
    volatile uint32_t match_evt_type;
} spfl_hud_voice_shm_t;

#define HUD_TEX_W 416
#define HUD_TEX_H 52

typedef HRESULT (WINAPI *PFN_D3DCompile)(
    LPCVOID pSrcData, SIZE_T SrcDataSize, LPCSTR pSourceName,
    const void *pDefines, void *pInclude, LPCSTR pEntrypoint,
    LPCSTR pTarget, UINT Flags1, UINT Flags2,
    ID3DBlob **ppCode, ID3DBlob **ppErrorMsgs);

typedef HRESULT (WINAPI *PFN_D3D11CreateDeviceAndSwapChain)(
    IDXGIAdapter *pAdapter, D3D_DRIVER_TYPE DriverType, HMODULE Software,
    UINT Flags, const D3D_FEATURE_LEVEL *pFeatureLevels, UINT FeatureLevels,
    UINT SDKVersion, const DXGI_SWAP_CHAIN_DESC *pSwapChainDesc,
    IDXGISwapChain **ppSwapChain, ID3D11Device **ppDevice,
    D3D_FEATURE_LEVEL *pFeatureLevel, ID3D11DeviceContext **ppImmediateContext);

typedef HRESULT (WINAPI *PFN_Present)(IDXGISwapChain *This, UINT SyncInterval, UINT Flags);
typedef HRESULT (WINAPI *PFN_Present1)(IDXGISwapChain *This, UINT SyncInterval, UINT PresentFlags, const void *pPresentParameters);

static PFN_Present g_orig_present = NULL;
static PFN_Present1 g_orig_present1 = NULL;
static volatile LONG g_hud_enabled = 0; /* 0=OFF, 1=FPS+Ping, 2=Ping Only, 3=FPS Only */
static volatile LONG g_hud_online_mode = 0;
static volatile LONG g_hud_voice_enabled = 0;
static spfl_net_stats_t *g_hud_net_stats = NULL;
static spfl_hud_voice_shm_t *g_hud_voice_shm = NULL;
static volatile LONG g_hud_voice_shm_tried = 0;
static int g_hud_last_drawn_voice = -1;

/* D3D11 overlay resources */
static ID3D11Device *g_hud_dev = NULL;
static ID3D11VertexShader *g_hud_vs = NULL;
static ID3D11PixelShader *g_hud_ps = NULL;
static ID3D11BlendState *g_hud_blend = NULL;
static ID3D11SamplerState *g_hud_samp = NULL;
static ID3D11RasterizerState *g_hud_rs = NULL;
static ID3D11DepthStencilState *g_hud_dss = NULL;
static ID3D11Texture2D *g_hud_tex = NULL;
static ID3D11ShaderResourceView *g_hud_srv = NULL;
static uint32_t g_hud_pixels[HUD_TEX_W * HUD_TEX_H];
static int g_hud_d3d_failed = 0;

/* FPS smoothing */
static ULONGLONG g_fps_last_ts = 0;
static DWORD g_fps_frames = 0;
static int g_fps_display = 60;
static int g_hud_last_drawn_fps = -1;
static int g_hud_last_drawn_ping = -999;
static int g_hud_last_show_ping = -1;
static ULONGLONG g_hud_last_redraw = 0;
static int g_hud_pill_w = 136;

/* ---- Crisp 5x7 vector-like bold glyph bitmaps (scaled 2x with soft AA) ---- */
static const uint8_t *hud_glyph(char c)
{
    static const uint8_t g_0[7] = {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E};
    static const uint8_t g_1[7] = {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E};
    static const uint8_t g_2[7] = {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F};
    static const uint8_t g_3[7] = {0x0E,0x11,0x01,0x06,0x01,0x11,0x0E};
    static const uint8_t g_4[7] = {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02};
    static const uint8_t g_5[7] = {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E};
    static const uint8_t g_6[7] = {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E};
    static const uint8_t g_7[7] = {0x1F,0x01,0x02,0x04,0x08,0x08,0x08};
    static const uint8_t g_8[7] = {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E};
    static const uint8_t g_9[7] = {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C};
    static const uint8_t g_F[7] = {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10};
    static const uint8_t g_P[7] = {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10};
    static const uint8_t g_S[7] = {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E};
    static const uint8_t g_m[7] = {0x00,0x00,0x1A,0x15,0x15,0x15,0x15};
    static const uint8_t g_s[7] = {0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E};
    static const uint8_t g_dash[7] = {0x00,0x00,0x00,0x0E,0x00,0x00,0x00};
    static const uint8_t g_sp[7] = {0,0,0,0,0,0,0};
    switch (c) {
        case '0': return g_0; case '1': return g_1; case '2': return g_2;
        case '3': return g_3; case '4': return g_4; case '5': return g_5;
        case '6': return g_6; case '7': return g_7; case '8': return g_8;
        case '9': return g_9; case 'F': return g_F; case 'P': return g_P;
        case 'S': return g_S; case 'm': return g_m; case 's': return g_s;
        case '-': return g_dash; default: return g_sp;
    }
}

static inline uint32_t hud_pack(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static void hud_blend_px(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (x < 0 || x >= HUD_TEX_W || y < 0 || y >= HUD_TEX_H || a == 0) return;
    uint32_t dst = g_hud_pixels[y * HUD_TEX_W + x];
    uint32_t dr = dst & 0xFF, dg = (dst >> 8) & 0xFF, db = (dst >> 16) & 0xFF, da = (dst >> 24) & 0xFF;
    uint32_t inv = 255 - a;
    uint32_t oa = a + (da * inv) / 255;
    if (oa == 0) return;
    uint32_t or_ = (r * a + dr * da * inv / 255) / oa;
    uint32_t og_ = (g * a + dg * da * inv / 255) / oa;
    uint32_t ob_ = (b * a + db * da * inv / 255) / oa;
    if (or_ > 255) or_ = 255;
    if (og_ > 255) og_ = 255;
    if (ob_ > 255) ob_ = 255;
    if (oa > 255) oa = 255;
    g_hud_pixels[y * HUD_TEX_W + x] = hud_pack((uint8_t)or_, (uint8_t)og_, (uint8_t)ob_, (uint8_t)oa);
}

static void hud_draw_str(int x, int y, const char *s, int scale, uint8_t r, uint8_t g, uint8_t b, uint8_t a, int bold)
{
    int cx = x;
    while (*s) {
        const uint8_t *bm = hud_glyph(*s++);
        for (int row = 0; row < 7; row++) {
            for (int col = 0; col < 5; col++) {
                if (bm[row] & (1 << (4 - col))) {
                    int px = cx + col * scale;
                    int py = y + row * scale;
                    for (int dy = 0; dy < scale; dy++) {
                        for (int dx = 0; dx < scale + (bold ? 1 : 0); dx++) {
                            /* subtle dark text shadow */
                            hud_blend_px(px + dx, py + dy + 1, 0, 0, 0, (uint8_t)(a / 3));
                            hud_blend_px(px + dx, py + dy, r, g, b, a);
                        }
                    }
                }
            }
        }
        cx += 6 * scale + (bold ? 1 : 0);
    }
}

static void hud_draw_glow_dot(float cx, float cy, float core_r, uint8_t r, uint8_t g, uint8_t b)
{
    int x0 = (int)(cx - core_r * 2.4f), x1 = (int)(cx + core_r * 2.4f) + 1;
    int y0 = (int)(cy - core_r * 2.4f), y1 = (int)(cy + core_r * 2.4f) + 1;
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float dx = (x + 0.5f) - cx, dy = (y + 0.5f) - cy;
            float d = sqrtf(dx * dx + dy * dy);
            if (d < core_r * 2.2f) {
                float glow = 1.0f - (d / (core_r * 2.2f));
                glow = glow * glow * 0.45f;
                hud_blend_px(x, y, r, g, b, (uint8_t)(glow * 255.0f));
            }
            if (d < core_r + 0.8f) {
                float aa = (core_r + 0.8f - d) / 1.2f;
                if (aa > 1.0f) aa = 1.0f;
                if (aa > 0.0f) hud_blend_px(x, y, r, g, b, (uint8_t)(aa * 255.0f));
            }
        }
    }
}

static void hud_draw_signal_bars(int x, int y_bottom, int bars, uint8_t r, uint8_t g, uint8_t b)
{
    const int heights[4] = {5, 9, 13, 17};
    for (int i = 0; i < 4; i++) {
        int bx = x + i * 5;
        int bh = heights[i];
        int lit = (i < bars);
        uint8_t cr = lit ? r : 90, cg = lit ? g : 104, cb = lit ? b : 128, ca = lit ? 245 : 110;
        for (int dy = 0; dy < bh; dy++) {
            for (int dx = 0; dx < 3; dx++) {
                hud_blend_px(bx + dx, y_bottom - dy, cr, cg, cb, ca);
            }
        }
    }
}

static float hud_sd_rounded_box(float px, float py, float cx, float cy, float hx, float hy, float rad)
{
    float qx = fabsf(px - cx) - (hx - rad);
    float qy = fabsf(py - cy) - (hy - rad);
    float ax = qx > 0.0f ? qx : 0.0f;
    float ay = qy > 0.0f ? qy : 0.0f;
    float m = qx > qy ? qx : qy;
    return sqrtf(ax * ax + ay * ay) + (m < 0.0f ? m : 0.0f) - rad;
}

static void hud_draw_mic_icon(int cx, int cy, int my_state)
{
    /* Local player mic: 1=Ready(slate), 2=Talking(emerald+waves), 3=Muted(red+slash) */
    uint8_t r = 148, g = 163, b = 184, a = 210;
    if (my_state == 2)      { r = 34;  g = 229; b = 139; a = 255; }
    else if (my_state == 3) { r = 244; g = 63;  b = 94;  a = 235; }

    if (my_state == 2)
        hud_draw_glow_dot((float)cx, (float)cy, 3.0f, r, g, b);

    /* Mic capsule (6x10 rounded) */
    for (int dy = -6; dy <= 2; dy++) {
        int hw = (dy == -6 || dy == 2) ? 2 : 3;
        for (int dx = -hw; dx <= hw; dx++)
            hud_blend_px(cx + dx, cy + dy, r, g, b, a);
    }
    /* U-cradle arc */
    for (int dx = -5; dx <= 5; dx++) {
        if (dx == -5 || dx == 5) {
            for (int dy = -1; dy <= 3; dy++) hud_blend_px(cx + dx, cy + dy, r, g, b, a);
        }
    }
    for (int dx = -4; dx <= 4; dx++) hud_blend_px(cx + dx, cy + 4, r, g, b, a);
    /* Stem & base */
    for (int dy = 5; dy <= 7; dy++) hud_blend_px(cx, cy + dy, r, g, b, a);
    for (int dx = -3; dx <= 3; dx++) hud_blend_px(cx + dx, cy + 8, r, g, b, a);

    if (my_state == 3) {
        /* Bold diagonal mute slash with dark shadow cutout */
        for (int d = -7; d <= 7; d++) {
            hud_blend_px(cx + d - 1, cy + d + 1, 12, 16, 26, 225);
            hud_blend_px(cx + d + 1, cy + d - 1, 12, 16, 26, 225);
            hud_blend_px(cx + d,     cy + d,     255, 92, 114, 255);
            hud_blend_px(cx + d + 1, cy + d,     255, 92, 114, 220);
        }
    } else if (my_state == 2) {
        /* Emerald sound waves when you are speaking */
        for (int dy = -3; dy <= 1; dy++) hud_blend_px(cx + 8, cy + dy, r, g, b, 235);
        for (int dy = -5; dy <= 3; dy++) hud_blend_px(cx + 11, cy + dy, r, g, b, 185);
    }
}

static void hud_draw_opp_speaker_icon(int cx, int cy, int opp_state)
{
    /* Remote opponent speaker: 1=Ready(slate), 2=Talking(cyan+waves), 3=Muted(red+slash) */
    uint8_t r = 148, g = 163, b = 184, a = 210;
    if (opp_state == 2)      { r = 56;  g = 189; b = 248; a = 255; }
    else if (opp_state == 3) { r = 244; g = 63;  b = 94;  a = 235; }

    if (opp_state == 2)
        hud_draw_glow_dot((float)cx, (float)cy, 3.0f, r, g, b);

    /* Speaker box (left) */
    for (int dy = -3; dy <= 3; dy++) {
        for (int dx = -6; dx <= -3; dx++)
            hud_blend_px(cx + dx, cy + dy, r, g, b, a);
    }
    /* Speaker cone (expanding right) */
    for (int dx = -2; dx <= 2; dx++) {
        int h = 3 + (dx + 2);
        for (int dy = -h; dy <= h; dy++)
            hud_blend_px(cx + dx, cy + dy, r, g, b, a);
    }

    if (opp_state == 3) {
        /* Bold diagonal mute slash across opponent speaker */
        for (int d = -7; d <= 7; d++) {
            hud_blend_px(cx + d - 1, cy + d + 1, 12, 16, 26, 225);
            hud_blend_px(cx + d + 1, cy + d - 1, 12, 16, 26, 225);
            hud_blend_px(cx + d,     cy + d,     255, 92, 114, 255);
            hud_blend_px(cx + d + 1, cy + d,     255, 92, 114, 220);
        }
    } else if (opp_state == 2) {
        /* Glowing cyan sound waves when opponent is speaking */
        for (int dy = -3; dy <= 3; dy++) hud_blend_px(cx + 6, cy + dy, r, g, b, 240);
        for (int dy = -5; dy <= 5; dy++) hud_blend_px(cx + 9, cy + dy, r, g, b, 195);
    } else {
        /* Subtle single wave arc when opponent voice is ready */
        for (int dy = -2; dy <= 2; dy++) hud_blend_px(cx + 6, cy + dy, r, g, b, 130);
    }
}

static void hud_render_texture(int fps, int ping_ms, int show_ping, int voice_state)
{
    memset(g_hud_pixels, 0, sizeof(g_hud_pixels));

    int hud_mode  = (int)g_hud_enabled;
    int want_fps  = (hud_mode == 1 || hud_mode == 3);
    int want_ping = (hud_mode == 1 || hud_mode == 2) && show_ping;
    int my_state  = voice_state & 0xF;
    int opp_state = (voice_state >> 4) & 0xF;
    int want_voice = (my_state > 0 && hud_mode != 3 && show_ping);

    int pw = 0;
    if (want_fps)   pw += 144;
    if (want_ping)  pw += 142;
    if (want_voice) pw += (opp_state > 0 ? 108 : 58);
    if (pw == 0) {
        g_hud_pill_w = 0;
        return;
    }
    if (pw < 146 && want_fps && !want_ping && !want_voice) pw = 146;
    int ph = 42;
    g_hud_pill_w = pw;

    float pad_x = 5.0f, pad_y = 5.0f;
    float cx = pad_x + pw * 0.5f;
    float cy = pad_y + ph * 0.5f;
    float hx = pw * 0.5f;
    float hy = ph * 0.5f;
    float rad = 20.0f;

    /* 1. SDF Rounded Obsidian Glass Capsule + Soft Shadow + Specular Border */
    for (int y = 0; y < HUD_TEX_H; y++) {
        float py = y + 0.5f;
        float t = (py - pad_y) / (float)ph;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        for (int x = 0; x < pw + 12 && x < HUD_TEX_W; x++) {
            float px = x + 0.5f;
            float d = hud_sd_rounded_box(px, py, cx, cy, hx, hy, rad);

            /* Outer drop shadow */
            float ds = hud_sd_rounded_box(px, py - 1.5f, cx, cy, hx, hy, rad);
            if (ds > -1.0f && ds < 5.0f) {
                float sa = (1.0f - (ds + 1.0f) / 6.0f);
                sa = sa * sa * 0.42f;
                if (sa > 0.0f) hud_blend_px(x, y, 0, 0, 0, (uint8_t)(sa * 255.0f));
            }

            /* Glass body fill */
            if (d < 0.7f) {
                float cov = (0.7f - d) / 1.4f;
                if (cov > 1.0f) cov = 1.0f;
                uint8_t br = (uint8_t)(16.0f - 8.0f * t);
                uint8_t bg = (uint8_t)(23.0f - 12.0f * t);
                uint8_t bb = (uint8_t)(38.0f - 18.0f * t);
                uint8_t ba = (uint8_t)((214.0f + 18.0f * t) * cov);
                /* Subtle upper glass gloss */
                if (t < 0.46f) {
                    float gloss = (1.0f - t / 0.46f) * 20.0f;
                    br = (uint8_t)(br + gloss);
                    bg = (uint8_t)(bg + gloss * 1.1f);
                    bb = (uint8_t)(bb + gloss * 1.25f);
                }
                hud_blend_px(x, y, br, bg, bb, ba);
            }

            /* Crisp 1.4px hairline border (platinum-cyan top -> subtle white bottom) */
            float bd = fabsf(d + 0.6f);
            if (bd < 1.1f) {
                float ba = (1.0f - bd / 1.1f) * (0.42f - 0.24f * t);
                uint8_t br = (uint8_t)(140.0f + 60.0f * (1.0f - t));
                uint8_t bg = (uint8_t)(195.0f + 45.0f * (1.0f - t));
                uint8_t bb = 255;
                hud_blend_px(x, y, br, bg, bb, (uint8_t)(ba * 255.0f));
            }
        }
    }

    int cur_x = (int)pad_x;
    int has_prev = 0;

    /* 2. FPS status dot + value + label */
    if (want_fps) {
        uint8_t fr = 34, fg = 229, fb = 139; /* Emerald >= 55 */
        if (fps < 40)      { fr = 248; fg = 113; fb = 113; } /* Coral */
        else if (fps < 55) { fr = 251; fg = 191; fb = 36;  } /* Gold */

        hud_draw_glow_dot((float)cur_x + 20.0f, cy, 4.3f, fr, fg, fb);

        char fps_num[16];
        snprintf(fps_num, sizeof(fps_num), "%d", fps);
        int fx = cur_x + 34;
        hud_draw_str(fx, (int)pad_y + 12, fps_num, 3, 248, 250, 252, 255, 1);
        int num_w = (int)strlen(fps_num) * 19;
        hud_draw_str(fx + num_w + 5, (int)pad_y + 17, "FPS", 2, 148, 163, 184, 235, 0);
        cur_x += 144;
        has_prev = 1;
    }

    /* 3. Online PING section (optional divider + 4-bar signal + value + ms) */
    if (want_ping) {
        if (has_prev) {
            for (int dy = (int)pad_y + 10; dy < (int)pad_y + ph - 10; dy++) {
                hud_blend_px(cur_x, dy, 255, 255, 255, 52);
            }
        }

        uint8_t pr = 34, pg = 229, pb = 139;
        int bars = 4;
        if (ping_ms < 0) {
            pr = 148; pg = 163; pb = 184; bars = 0;
        } else if (ping_ms > 140) {
            pr = 248; pg = 113; pb = 113; bars = 1;
        } else if (ping_ms > 85) {
            pr = 251; pg = 146; pb = 60; bars = 2;
        } else if (ping_ms > 45) {
            pr = 251; pg = 191; pb = 36; bars = 3;
        }

        hud_draw_signal_bars(cur_x + 13, (int)pad_y + 30, bars, pr, pg, pb);

        char ping_num[16];
        if (ping_ms >= 0) snprintf(ping_num, sizeof(ping_num), "%d", ping_ms);
        else              snprintf(ping_num, sizeof(ping_num), "--");

        int px_txt = cur_x + 40;
        hud_draw_str(px_txt, (int)pad_y + 12, ping_num, 3, pr, pg, pb, 255, 1);
        int pw_num = (int)strlen(ping_num) * 19;
        hud_draw_str(px_txt + pw_num + 4, (int)pad_y + 17, "ms", 2, 148, 163, 184, 235, 0);
        cur_x += 142;
        has_prev = 1;
    }

    /* 4. P2P Voice Chat indicators: YOU (mic) + OPPONENT (speaker when connected) */
    if (want_voice) {
        if (has_prev) {
            for (int dy = (int)pad_y + 10; dy < (int)pad_y + ph - 10; dy++) {
                hud_blend_px(cur_x, dy, 255, 255, 255, 52);
            }
        }
        hud_draw_mic_icon(cur_x + 24, (int)cy, my_state);
        if (opp_state > 0) {
            int odiv_x = cur_x + 52;
            for (int dy = (int)pad_y + 13; dy < (int)pad_y + ph - 13; dy++) {
                hud_blend_px(odiv_x, dy, 255, 255, 255, 36);
            }
            hud_draw_opp_speaker_icon(odiv_x + 24, (int)cy, opp_state);
        }
    }
}

static int hud_init_d3d(ID3D11Device *dev)
{
    if (g_hud_dev == dev && g_hud_vs && g_hud_ps && g_hud_tex) return 1;
    if (g_hud_d3d_failed) return 0;

    HMODULE d3dc = LoadLibraryA("d3dcompiler_47.dll");
    if (!d3dc) { g_hud_d3d_failed = 1; return 0; }
    PFN_D3DCompile pCompile = (PFN_D3DCompile)GetProcAddress(d3dc, "D3DCompile");
    if (!pCompile) { g_hud_d3d_failed = 1; return 0; }

    static const char vs_src[] =
        "struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };\n"
        "VSOut main(uint id : SV_VertexID) {\n"
        "  VSOut o;\n"
        "  if (id == 0) { o.pos = float4(-1.0,  1.0, 0.0, 1.0); o.uv = float2(0.0, 0.0); }\n"
        "  else if (id == 1) { o.pos = float4( 1.0,  1.0, 0.0, 1.0); o.uv = float2(1.0, 0.0); }\n"
        "  else if (id == 2) { o.pos = float4(-1.0, -1.0, 0.0, 1.0); o.uv = float2(0.0, 1.0); }\n"
        "  else { o.pos = float4( 1.0, -1.0, 0.0, 1.0); o.uv = float2(1.0, 1.0); }\n"
        "  return o;\n"
        "}\n";
    static const char ps_src[] =
        "Texture2D tex0 : register(t0);\n"
        "SamplerState samp0 : register(s0);\n"
        "float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET {\n"
        "  return tex0.Sample(samp0, uv);\n"
        "}\n";

    ID3DBlob *vsb = NULL, *psb = NULL, *errb = NULL;
    HRESULT hrv = pCompile(vs_src, sizeof(vs_src) - 1, NULL, NULL, NULL, "main", "vs_4_0", 0, 0, &vsb, &errb);
    if (FAILED(hrv)) {
        if (errb) ID3D10Blob_Release(errb);
        g_hud_d3d_failed = 1;
        return 0;
    }
    if (errb) { ID3D10Blob_Release(errb); errb = NULL; }
    HRESULT hrp = pCompile(ps_src, sizeof(ps_src) - 1, NULL, NULL, NULL, "main", "ps_4_0", 0, 0, &psb, &errb);
    if (FAILED(hrp)) {
        if (errb) ID3D10Blob_Release(errb);
        if (vsb) ID3D10Blob_Release(vsb);
        g_hud_d3d_failed = 1;
        return 0;
    }
    if (errb) ID3D10Blob_Release(errb);

    HRESULT hr = ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &g_hud_vs);
    if (SUCCEEDED(hr))
        hr = ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &g_hud_ps);
    ID3D10Blob_Release(vsb);
    ID3D10Blob_Release(psb);
    if (FAILED(hr)) { g_hud_d3d_failed = 1; return 0; }

    D3D11_BLEND_DESC bd;
    memset(&bd, 0, sizeof(bd));
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ID3D11Device_CreateBlendState(dev, &bd, &g_hud_blend);

    D3D11_SAMPLER_DESC sd;
    memset(&sd, 0, sizeof(sd));
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    ID3D11Device_CreateSamplerState(dev, &sd, &g_hud_samp);

    D3D11_RASTERIZER_DESC rd;
    memset(&rd, 0, sizeof(rd));
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    ID3D11Device_CreateRasterizerState(dev, &rd, &g_hud_rs);

    D3D11_DEPTH_STENCIL_DESC dsd;
    memset(&dsd, 0, sizeof(dsd));
    dsd.DepthEnable = FALSE;
    dsd.StencilEnable = FALSE;
    ID3D11Device_CreateDepthStencilState(dev, &dsd, &g_hud_dss);

    D3D11_TEXTURE2D_DESC td;
    memset(&td, 0, sizeof(td));
    td.Width = HUD_TEX_W;
    td.Height = HUD_TEX_H;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DYNAMIC;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(ID3D11Device_CreateTexture2D(dev, &td, NULL, &g_hud_tex))) {
        g_hud_d3d_failed = 1;
        return 0;
    }
    ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)g_hud_tex, NULL, &g_hud_srv);

    g_hud_dev = dev;
    return 1;
}

static spfl_hud_voice_shm_t *hud_ensure_voice_shm(void)
{
    if (!g_hud_voice_shm && !InterlockedCompareExchange(&g_hud_voice_shm_tried, 1, 0)) {
        HANDLE vf = CreateFileA("C:\\spfl_voice_shm.bin", GENERIC_READ | GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, NULL);
        if (vf != INVALID_HANDLE_VALUE) {
            HANDLE vm = CreateFileMappingA(vf, NULL, PAGE_READWRITE, 0, sizeof(spfl_hud_voice_shm_t), NULL);
            if (vm) {
                spfl_hud_voice_shm_t *vp = (spfl_hud_voice_shm_t *)MapViewOfFile(vm, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(spfl_hud_voice_shm_t));
                if (vp && vp->magic == 0x37325653u) g_hud_voice_shm = vp;
                CloseHandle(vm);
            }
            CloseHandle(vf);
        }
    }
    return g_hud_voice_shm;
}

static void spfl_hud_toggle_voice_room(void)
{
    spfl_hud_voice_shm_t *vp = hud_ensure_voice_shm();
    if (vp && vp->enabled) {
        vp->room_active = vp->room_active ? 0u : 1u;
    }
}

static void spfl_hud_toggle_soft_mute(void)
{
    spfl_hud_voice_shm_t *vp = hud_ensure_voice_shm();
    if (vp && vp->enabled) {
        vp->soft_mute = vp->soft_mute ? 0u : 1u;
    }
}

static void spfl_hud_adjust_voice_vol(int delta)
{
    spfl_hud_voice_shm_t *vp = hud_ensure_voice_shm();
    if (vp && vp->enabled) {
        int v = (int)vp->vol_idx + delta;
        if (v < 0) v = 0;
        if (v > 4) v = 4;
        vp->vol_idx = (uint32_t)v;
    }
}

static void spfl_hud_cycle_hud(void)
{
    LONG cur = InterlockedCompareExchange(&g_hud_enabled, 0, 0);
    LONG next = (cur + 1) % 4;
    InterlockedExchange(&g_hud_enabled, next);
}

static void hud_draw_overlay(IDXGISwapChain *sc)
{
    ULONGLONG now = GetTickCount64();
    g_fps_frames++;
    if (!g_fps_last_ts) g_fps_last_ts = now;
    ULONGLONG elapsed = now - g_fps_last_ts;
    if (elapsed >= 500) {
        g_fps_display = (int)((g_fps_frames * 1000ULL + elapsed / 2) / elapsed);
        if (g_fps_display > 240) g_fps_display = 240;
        g_fps_frames = 0;
        g_fps_last_ts = now;
    }

    ID3D11Device *dev = NULL;
    if (FAILED(IDXGISwapChain_GetDevice(sc, &IID_ID3D11Device, (void **)&dev)) || !dev) return;
    if (!hud_init_d3d(dev)) { ID3D11Device_Release(dev); return; }

    ID3D11DeviceContext *ctx = NULL;
    ID3D11Device_GetImmediateContext(dev, &ctx);
    if (!ctx) { ID3D11Device_Release(dev); return; }

    /* Read live Ping from ws2_32.dll shared memory */
    if (!g_hud_net_stats) {
        HANDLE h = OpenFileMappingA(FILE_MAP_READ, FALSE, "SPFL27_NET_STATS");
        if (h) {
            g_hud_net_stats = (spfl_net_stats_t *)MapViewOfFile(h, FILE_MAP_READ, 0, 0, sizeof(spfl_net_stats_t));
            CloseHandle(h);
        }
    }
    int ping_ms = -1;
    int show_ping = (g_hud_online_mode != 0);
    if (g_hud_net_stats && g_hud_net_stats->last_ts && (now - g_hud_net_stats->last_ts) < 12000) {
        ping_ms = (int)g_hud_net_stats->ping_ms;
        if (ping_ms >= 0) show_ping = 1;
    }

    /* Update RGBA texture only when values change (max 4 Hz) */
    /* Read P2P Voice Chat shared memory */
    int voice_state = 0;
    if (g_hud_voice_enabled) {
        spfl_hud_voice_shm_t *vp = hud_ensure_voice_shm();
        if (vp && vp->enabled) {
            int room_on  = vp->room_active   ? 1 : 0;
            int tx       = vp->tx_speaking   ? 1 : 0;
            int rx       = vp->rx_speaking   ? 1 : 0;
            int muted    = vp->mic_muted     ? 1 : 0;
            int peer_on  = vp->peer_voice_on ? 1 : 0;
            int peer_mut = vp->peer_muted    ? 1 : 0;
            int my_s  = (!room_on || muted) ? 3 : (tx ? 2 : 1);
            int opp_s = 0;
            if (room_on && (peer_on || rx)) opp_s = rx ? 2 : (peer_mut ? 3 : 1);
            voice_state = my_s | (opp_s << 4);
        }
    }

    if ((now - g_hud_last_redraw) >= 120 &&
        (g_fps_display != g_hud_last_drawn_fps || ping_ms != g_hud_last_drawn_ping ||
         show_ping != g_hud_last_show_ping || voice_state != g_hud_last_drawn_voice)) {
        hud_render_texture(g_fps_display, ping_ms, show_ping, voice_state);
        D3D11_MAPPED_SUBRESOURCE map;
        if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)g_hud_tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
            for (int y = 0; y < HUD_TEX_H; y++)
                memcpy((BYTE *)map.pData + y * map.RowPitch, g_hud_pixels + y * HUD_TEX_W, HUD_TEX_W * 4);
            ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)g_hud_tex, 0);
        }
        g_hud_last_drawn_fps = g_fps_display;
        g_hud_last_drawn_ping = ping_ms;
        g_hud_last_show_ping = show_ping;
        g_hud_last_drawn_voice = voice_state;
        g_hud_last_redraw = now;
    }

    ID3D11Texture2D *bb = NULL;
    if (FAILED(IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void **)&bb)) || !bb) {
        ID3D11DeviceContext_Release(ctx);
        ID3D11Device_Release(dev);
        return;
    }
    D3D11_TEXTURE2D_DESC bb_desc;
    ID3D11Texture2D_GetDesc(bb, &bb_desc);
    ID3D11RenderTargetView *rtv = NULL;
    if (FAILED(ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)bb, NULL, &rtv)) || !rtv) {
        ID3D11Texture2D_Release(bb);
        ID3D11DeviceContext_Release(ctx);
        ID3D11Device_Release(dev);
        return;
    }

    /* Save minimal D3D11 state */
    ID3D11RenderTargetView *old_rtv = NULL;
    ID3D11DepthStencilView *old_dsv = NULL;
    ID3D11BlendState *old_bs = NULL; FLOAT old_bf[4]; UINT old_sm = 0;
    ID3D11DepthStencilState *old_dss = NULL; UINT old_sr = 0;
    ID3D11RasterizerState *old_rs = NULL;
    ID3D11VertexShader *old_vs = NULL;
    ID3D11PixelShader *old_ps = NULL;
    ID3D11ShaderResourceView *old_srv = NULL;
    ID3D11SamplerState *old_samp = NULL;
    ID3D11InputLayout *old_il = NULL;
    D3D11_PRIMITIVE_TOPOLOGY old_topo;
    D3D11_VIEWPORT old_vp[8]; UINT old_nvp = 8;

    ID3D11DeviceContext_OMGetRenderTargets(ctx, 1, &old_rtv, &old_dsv);
    ID3D11DeviceContext_OMGetBlendState(ctx, &old_bs, old_bf, &old_sm);
    ID3D11DeviceContext_OMGetDepthStencilState(ctx, &old_dss, &old_sr);
    ID3D11DeviceContext_RSGetState(ctx, &old_rs);
    ID3D11DeviceContext_RSGetViewports(ctx, &old_nvp, old_vp);
    ID3D11DeviceContext_VSGetShader(ctx, &old_vs, NULL, NULL);
    ID3D11DeviceContext_PSGetShader(ctx, &old_ps, NULL, NULL);
    ID3D11DeviceContext_PSGetShaderResources(ctx, 0, 1, &old_srv);
    ID3D11DeviceContext_PSGetSamplers(ctx, 0, 1, &old_samp);
    ID3D11DeviceContext_IAGetInputLayout(ctx, &old_il);
    ID3D11DeviceContext_IAGetPrimitiveTopology(ctx, &old_topo);

    /* Scale cleanly for 720p / 1080p / 1440p / 4K */
    float sc_f = (float)bb_desc.Height / 1080.0f;
    if (sc_f < 0.75f) sc_f = 0.75f;
    D3D11_VIEWPORT vp;
    vp.TopLeftX = 20.0f * sc_f;
    vp.TopLeftY = 16.0f * sc_f;
    vp.Width    = (float)HUD_TEX_W * sc_f;
    vp.Height   = (float)HUD_TEX_H * sc_f;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;

    FLOAT bf[4] = {0, 0, 0, 0};
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, NULL);
    ID3D11DeviceContext_OMSetBlendState(ctx, g_hud_blend, bf, 0xFFFFFFFF);
    ID3D11DeviceContext_OMSetDepthStencilState(ctx, g_hud_dss, 0);
    ID3D11DeviceContext_RSSetState(ctx, g_hud_rs);
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    ID3D11DeviceContext_IASetInputLayout(ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_VSSetShader(ctx, g_hud_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, g_hud_ps, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &g_hud_srv);
    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &g_hud_samp);
    ID3D11DeviceContext_Draw(ctx, 4, 0);

    /* Restore game D3D11 state */
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &old_rtv, old_dsv);
    ID3D11DeviceContext_OMSetBlendState(ctx, old_bs, old_bf, old_sm);
    ID3D11DeviceContext_OMSetDepthStencilState(ctx, old_dss, old_sr);
    ID3D11DeviceContext_RSSetState(ctx, old_rs);
    ID3D11DeviceContext_RSSetViewports(ctx, old_nvp, old_vp);
    ID3D11DeviceContext_VSSetShader(ctx, old_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, old_ps, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &old_srv);
    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &old_samp);
    ID3D11DeviceContext_IASetInputLayout(ctx, old_il);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, old_topo);

    if (old_rtv)  ID3D11RenderTargetView_Release(old_rtv);
    if (old_dsv)  ID3D11DepthStencilView_Release(old_dsv);
    if (old_bs)   ID3D11BlendState_Release(old_bs);
    if (old_dss)  ID3D11DepthStencilState_Release(old_dss);
    if (old_rs)   ID3D11RasterizerState_Release(old_rs);
    if (old_vs)   ID3D11VertexShader_Release(old_vs);
    if (old_ps)   ID3D11PixelShader_Release(old_ps);
    if (old_srv)  ID3D11ShaderResourceView_Release(old_srv);
    if (old_samp) ID3D11SamplerState_Release(old_samp);
    if (old_il)   ID3D11InputLayout_Release(old_il);

    ID3D11RenderTargetView_Release(rtv);
    ID3D11Texture2D_Release(bb);
    ID3D11DeviceContext_Release(ctx);
    ID3D11Device_Release(dev);
}

static HRESULT WINAPI hook_dxgi_present(IDXGISwapChain *This, UINT SyncInterval, UINT Flags)
{
    if (g_hud_enabled) hud_draw_overlay(This);
    return g_orig_present(This, SyncInterval, Flags);
}

static HRESULT WINAPI hook_dxgi_present1(IDXGISwapChain *This, UINT SyncInterval, UINT PresentFlags, const void *pPresentParameters)
{
    if (g_hud_enabled) hud_draw_overlay(This);
    return g_orig_present1(This, SyncInterval, PresentFlags, pPresentParameters);
}

static void spfl_install_hud_hook(void)
{
    char env[16] = {0};
    if (GetEnvironmentVariableA("SPFL_FPS_HUD", env, sizeof(env)) > 0 && env[0] >= '1' && env[0] <= '3')
        g_hud_enabled = (LONG)(env[0] - '0');
    else
        g_hud_enabled = 0;

    char om[16] = {0};
    if (GetEnvironmentVariableA("SPFL_ONLINE_MODE", om, sizeof(om)) > 0)
        g_hud_online_mode = atoi(om);
    char vc[16] = {0};
    if (GetEnvironmentVariableA("SPFL_VOICE_CHAT", vc, sizeof(vc)) > 0 && (vc[0] == '1' || vc[0] == '2'))
        g_hud_voice_enabled = 1;

    HMODULE d3d11 = LoadLibraryA("d3d11.dll");
    if (!d3d11) return;
    PFN_D3D11CreateDeviceAndSwapChain pCreate =
        (PFN_D3D11CreateDeviceAndSwapChain)GetProcAddress(d3d11, "D3D11CreateDeviceAndSwapChain");
    if (!pCreate) return;

    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "SPFL27_HUD_DUMMY";
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowA("SPFL27_HUD_DUMMY", "", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, NULL, NULL, wc.hInstance, NULL);
    if (!hwnd) return;

    DXGI_SWAP_CHAIN_DESC scd;
    memset(&scd, 0, sizeof(scd));
    scd.BufferCount = 1;
    scd.BufferDesc.Width = 64;
    scd.BufferDesc.Height = 64;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;

    IDXGISwapChain *sc = NULL;
    ID3D11Device *dev = NULL;
    ID3D11DeviceContext *ctx = NULL;
    D3D_FEATURE_LEVEL fl;
    HRESULT hr = pCreate(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &scd, &sc, &dev, &fl, &ctx);
    if (SUCCEEDED(hr) && sc) {
        void **vtable = *(void ***)sc;
        DWORD old_prot = 0;
        if (VirtualProtect(&vtable[8], sizeof(void *) * 16, PAGE_READWRITE, &old_prot)) {
            g_orig_present = (PFN_Present)vtable[8];
            vtable[8] = (void *)hook_dxgi_present;
            g_orig_present1 = (PFN_Present1)vtable[22];
            vtable[22] = (void *)hook_dxgi_present1;
            VirtualProtect(&vtable[8], sizeof(void *) * 16, old_prot, &old_prot);
        }
        IDXGISwapChain_Release(sc);
        if (ctx) ID3D11DeviceContext_Release(ctx);
        if (dev) ID3D11Device_Release(dev);
    }
    DestroyWindow(hwnd);
}

#endif /* SPFL_HUD_H */
