/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SP FL 27 / PES 21 PS5 — Native DualSense Light Bar, Adaptive Triggers & Controller Speaker UI SFX */
#ifndef SPFL_DUALSENSE_PS5_H
#define SPFL_DUALSENSE_PS5_H

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

#include "pw_audio_ps5.h"

typedef struct SpflPadLightBar {
    uint8_t r, g, b, reserved;
} SpflPadLightBar;

typedef struct SpflPadTriggerCmd {
    uint32_t mode;
    uint8_t  padding[4];
    uint8_t  data[48];
} SpflPadTriggerCmd;

typedef struct SpflPadTriggerParam {
    uint8_t           mask;
    uint8_t           padding[7];
    SpflPadTriggerCmd command[2]; /* 0 = L2, 1 = R2 */
} SpflPadTriggerParam;

_Static_assert(sizeof(SpflPadTriggerParam) == 120, "ScePadTriggerEffectParam must be 120 bytes");

extern int scePadInit(void);
extern int scePadOpen(int32_t user_id, int32_t type, int32_t index, const void *param);
extern int scePadSetLightBar(int32_t handle, const SpflPadLightBar *light);
extern int scePadResetLightBar(int32_t handle);
extern int scePadSetTriggerEffect(int32_t handle, const SpflPadTriggerParam *param);
extern int scePadSetVibration(int32_t handle, const uint8_t motors[2]);
extern int scePadGetHandle(int32_t user_id, int32_t type, int32_t index);
extern int sceUserServiceGetInitialUser(int32_t *user);

static int g_ds_night_mode = 0;

static inline void spfl_ds_set_night_mode(int on)
{
    g_ds_night_mode = on ? 1 : 0;
}

static inline void spfl_ds_set_vibration(int32_t handle, uint8_t large, uint8_t small)
{
    if (handle < 0) return;
    if (g_ds_night_mode) { large = (uint8_t)(large / 3); small = (uint8_t)(small / 3); }
    uint8_t m[2] = { large, small };
    (void)scePadSetVibration(handle, m);
}

/* ---- 1. DualSense Light Bar ---- */
static inline void spfl_ds_set_lightbar(int32_t handle, uint8_t r, uint8_t g, uint8_t b)
{
    if (handle < 0) return;
    if (g_ds_night_mode) { r = (uint8_t)(r >> 2); g = (uint8_t)(g >> 2); b = (uint8_t)(b >> 2); }
    SpflPadLightBar lb = { r, g, b, 0 };
    (void)scePadSetLightBar(handle, &lb);
}

static inline void spfl_ds_set_lightbar_theme(int32_t handle, int is_pes21)
{
    if (is_pes21)
        spfl_ds_set_lightbar(handle, 24, 128, 255);  /* eFootball Signature Royal Blue */
    else
        spfl_ds_set_lightbar(handle, 245, 185, 30);  /* FL 27 Luxury Gold */
}

static inline int32_t spfl_ds_get_active_pad_handle(void)
{
    int32_t uid = -1;
    if (sceUserServiceGetInitialUser(&uid) == 0 && uid >= 0) {
        int32_t h = scePadGetHandle(uid, 0, 0);
        if (h >= 0) return h;
        (void)scePadInit();
        h = scePadOpen(uid, 0, 0, NULL);
        if (h >= 0) return h;
        h = scePadGetHandle(uid, 0, 0);
        if (h >= 0) return h;
    }
    return -1;
}

/* ---- 2. DualSense Adaptive Triggers (R2 Sprint / L2 Shield) ----
 * mode: 0 = OFF, 1 = Light (Smooth Sprint), 2 = Strong (Pro Feel)
 */
static inline void spfl_ds_set_triggers(int32_t handle, int mode)
{
    if (handle < 0) return;
    if (g_ds_night_mode && mode == 2) mode = 1; /* Soften triggers in Night Mode */
    SpflPadTriggerParam p;
    memset(&p, 0, sizeof(p));
    p.mask = 0x03; /* L2 | R2 */
    if (mode == 1) {
        /* Light: ultra-light minimum tactile tension (strength 1/8) */
        p.command[0].mode = 1; /* FEEDBACK */
        p.command[0].data[0] = 5; /* L2 start pos (0..9) */
        p.command[0].data[1] = 1; /* L2 minimum strength (1/8) */
        p.command[1].mode = 1; /* FEEDBACK */
        p.command[1].data[0] = 4; /* R2 start pos */
        p.command[1].data[1] = 1; /* R2 minimum strength (1/8) */
    } else if (mode == 2) {
        /* Strong: firm pro tension */
        p.command[0].mode = 1; /* FEEDBACK */
        p.command[0].data[0] = 3; /* L2 start pos */
        p.command[0].data[1] = 4; /* L2 strength */
        p.command[1].mode = 1; /* FEEDBACK */
        p.command[1].data[0] = 2; /* R2 start pos */
        p.command[1].data[1] = 5; /* R2 strength */
    } else {
        p.command[0].mode = 0; /* OFF */
        p.command[1].mode = 0; /* OFF */
    }
    (void)scePadSetTriggerEffect(handle, &p);
}

/* ---- 3. DualSense Controller Speaker Launcher UI SFX ---- */
enum {
    SPFL_SFX_NONE    = 0,
    SPFL_SFX_MOVE    = 1,
    SPFL_SFX_CONFIRM = 2,
    SPFL_SFX_BACK    = 3,
    SPFL_SFX_SWITCH  = 4,
    SPFL_SFX_WHISTLE = 5,
    SPFL_SFX_GOAL    = 6
};

typedef struct SpflDsSfx {
    int           running;
    int           port;
    int           mono;
    int           grain;
    PwAudioPs5Ops aops;
    atomic_int    stop;
    atomic_int    pending;
    pthread_t     th;
} SpflDsSfx;

static SpflDsSfx g_ds_sfx;

static void spfl_ds_sfx_synth(int kind, int16_t *buf, int nframes, int mono)
{
    const float sr = 48000.0f;
    const float two_pi = 6.2831853f;
    float f0 = 980.0f, f1 = 1220.0f, f_harm = 0.0f, decay = 95.0f, amp = 14000.0f;

    if (kind == SPFL_SFX_CONFIRM) {
        f0 = 880.0f; f1 = 1320.0f; f_harm = 1760.0f; decay = 48.0f; amp = 16000.0f;
    } else if (kind == SPFL_SFX_BACK) {
        f0 = 660.0f; f1 = 440.0f; f_harm = 0.0f; decay = 58.0f; amp = 14000.0f;
    } else if (kind == SPFL_SFX_SWITCH) {
        f0 = 740.0f; f1 = 1110.0f; f_harm = 1480.0f; decay = 55.0f; amp = 15000.0f;
    }

    if (kind == SPFL_SFX_WHISTLE) {
        /* Loud crisp referee pea-whistle (~0.55s): 2820 Hz + 2980 Hz with 38 Hz trill */
        float ph1 = 0.0f, ph2 = 0.0f;
        for (int i = 0; i < nframes; i++) {
            float t = (float)i / sr;
            float env = 1.0f;
            if (i < 640) env = (float)i / 640.0f;
            else if (i > nframes - 2400) env = (float)(nframes - i) / 2400.0f;
            float trill = 0.62f + 0.38f * sinf(two_pi * 38.0f * t);
            ph1 += two_pi * 2820.0f / sr;
            ph2 += two_pi * 2985.0f / sr;
            float v = (sinf(ph1) * 0.6f + sinf(ph2) * 0.4f) * trill * env;
            int s = (int)(v * 26000.0f);
            if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
            if (mono) buf[i] = (int16_t)s;
            else { buf[i * 2] = (int16_t)s; buf[i * 2 + 1] = (int16_t)s; }
        }
        return;
    }
    if (kind == SPFL_SFX_GOAL) {
        /* Modern TV Broadcast Goal Whoosh + Sub Boom + Crisp Harmonic Ding (~0.95s) */
        uint32_t rng = 0x12345678u;
        float lp = 0.0f, pb = 0.0f, pd1 = 0.0f, pd2 = 0.0f;
        for (int i = 0; i < nframes; i++) {
            float t = (float)i / sr;
            rng = rng * 1664525u + 1013904223u;
            float wn = ((float)((int32_t)(rng >> 8)) / 8388608.0f) - 1.0f;
            float alpha = 0.03f + 0.35f * (t < 0.22f ? (t / 0.22f) : 1.0f);
            lp += alpha * (wn - lp);
            float wenv = (t < 0.22f) ? (t / 0.22f) : expf(-14.0f * (t - 0.22f));
            float whoosh = lp * wenv * 0.65f;
            float boom = 0.0f, ding = 0.0f;
            if (t >= 0.20f) {
                float u = t - 0.20f;
                pb += two_pi * (140.0f * expf(-6.0f * u) + 52.0f) / sr;
                boom = sinf(pb) * expf(-5.5f * u) * 0.85f;
                pd1 += two_pi * 880.0f / sr;
                pd2 += two_pi * 1318.51f / sr;
                float denv = (u < 0.008f ? (u / 0.008f) : 1.0f) * expf(-4.2f * u);
                ding = (sinf(pd1) * 0.55f + sinf(pd2) * 0.45f) * denv * 0.48f;
            }
            float v = tanhf((whoosh + boom + ding) * 1.25f);
            int s = (int)(v * 27000.0f);
            if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
            if (mono) buf[i] = (int16_t)s;
            else { buf[i * 2] = (int16_t)s; buf[i * 2 + 1] = (int16_t)s; }
        }
        return;
    }

    float phase = 0.0f, phase2 = 0.0f;
    for (int i = 0; i < nframes; i++) {
        float t = (float)i / sr;
        float u = (float)i / (float)nframes;
        float freq = f0 + (f1 - f0) * u;
        phase += two_pi * freq / sr;
        float env = expf(-decay * t);
        if (i < 48) env *= (float)i / 48.0f; /* 1ms soft attack to avoid click */
        float v = sinf(phase);
        if (f_harm > 0.0f) {
            phase2 += two_pi * f_harm / sr;
            v = v * 0.72f + sinf(phase2) * 0.28f;
        }
        int s = (int)(v * env * amp);
        if (s > 32767) s = 32767;
        else if (s < -32768) s = -32768;
        if (mono) {
            buf[i] = (int16_t)s;
        } else {
            buf[i * 2 + 0] = (int16_t)s;
            buf[i * 2 + 1] = (int16_t)s;
        }
    }
}

static void *spfl_ds_sfx_thread(void *arg)
{
    SpflDsSfx *sx = (SpflDsSfx *)arg;
    static int16_t pcm[46080 * 2];
    static int16_t silence[768 * 2];

    while (!atomic_load(&sx->stop)) {
        int kind = atomic_exchange(&sx->pending, SPFL_SFX_NONE);
        if (kind == SPFL_SFX_NONE) {
            usleep(8000);
            continue;
        }
        int g = sx->grain > 0 ? sx->grain : 256;
        int total = (kind == SPFL_SFX_MOVE) ? 1536
                  : (kind == SPFL_SFX_WHISTLE ? 26112
                  : (kind == SPFL_SFX_GOAL ? 45600 : 2304));
        total = ((total + g - 1) / g) * g;
        if (total > 46080) total = (46080 / g) * g;
        spfl_ds_sfx_synth(kind, pcm, total, sx->mono);
        for (int off = 0; off < total && !atomic_load(&sx->stop); off += g) {
            if (sx->mono)
                (void)sx->aops.output(sx->port, pcm + off);
            else
                (void)sx->aops.output(sx->port, pcm + off * 2);
        }
        /* Flush 4 silence grains so PS5 PADSPK DMA ring finishes cleanly */
        for (int z = 0; z < 4 && !atomic_load(&sx->stop); z++) {
            (void)sx->aops.output(sx->port, silence);
        }
    }
    return NULL;
}

static void spfl_ds_sfx_stop(void)
{
    if (!g_ds_sfx.running) return;
    atomic_store(&g_ds_sfx.stop, 1);
    pthread_join(g_ds_sfx.th, NULL);
    if (g_ds_sfx.port >= 0 && g_ds_sfx.aops.close) {
        g_ds_sfx.aops.close(g_ds_sfx.port);
        usleep(15000); /* allow PS5 PADSPK handle to release cleanly before reopen */
    }
    g_ds_sfx.port = -1;
    g_ds_sfx.running = 0;
}

static void spfl_ds_sfx_start(void)
{
    if (g_ds_sfx.running) return;
    memset(&g_ds_sfx, 0, sizeof(g_ds_sfx));
    g_ds_sfx.port = -1;
    if (pw_audio_ps5_platform_ops(&g_ds_sfx.aops) != PW_OK ||
        !g_ds_sfx.aops.init || !g_ds_sfx.aops.open)
        return;
    int irc = g_ds_sfx.aops.init();
    if (irc < 0 && irc != (int)0x80260001) return; /* ignore ALREADY_INIT */

    int32_t uid = -1;
    if (sceUserServiceGetInitialUser(&uid) != 0 || uid < 0) return;

    /* Try DualSense PADSPK (4) with 768 grain (proven on PS5) then 256, fallback to VOICE (2) */
    int h = -1, mono = 1, grain = 768;
    h = g_ds_sfx.aops.open(uid, 4 /*PADSPK*/, 0, 768, 48000, 0 /*S16_MONO*/);
    if (h < 0) { h = g_ds_sfx.aops.open(uid, 4 /*PADSPK*/, 0, 768, 48000, 1 /*S16_STEREO*/); mono = 0; }
    if (h < 0) { h = g_ds_sfx.aops.open(uid, 4 /*PADSPK*/, 0, 256, 48000, 0 /*S16_MONO*/); mono = 1; grain = 256; }
    if (h < 0) { h = g_ds_sfx.aops.open(uid, 4 /*PADSPK*/, 0, 256, 48000, 1 /*S16_STEREO*/); mono = 0; grain = 256; }
    if (h < 0) { h = g_ds_sfx.aops.open(uid, 2 /*VOICE*/,  0, 768, 48000, 0 /*S16_MONO*/); mono = 1; grain = 768; }
    if (h < 0) return;

    if (g_ds_sfx.aops.volume) {
        int32_t vols[8];
        for (int i = 0; i < 8; i++) vols[i] = 0x8000; /* Full 100% volume */
        g_ds_sfx.aops.volume(h, mono ? 1 : 3, vols);
    }
    g_ds_sfx.port = h;
    g_ds_sfx.mono = mono;
    g_ds_sfx.grain = grain;
    atomic_store(&g_ds_sfx.stop, 0);
    atomic_store(&g_ds_sfx.pending, SPFL_SFX_NONE);
    if (pthread_create(&g_ds_sfx.th, NULL, spfl_ds_sfx_thread, &g_ds_sfx) == 0) {
        g_ds_sfx.running = 1;
    } else {
        g_ds_sfx.aops.close(h);
        g_ds_sfx.port = -1;
    }
}

static inline void spfl_ds_sfx_play(int kind)
{
    if (!g_ds_sfx.running || g_ds_night_mode) return;
    atomic_store(&g_ds_sfx.pending, kind);
}

/* ---- 4. In-Game DualSense Match Event Watcher (Works Offline & Online!) ---- */
typedef struct SpflMatchDs {
    int        running;
    int        is_pes21;
    int        ds_triggers;
    int        match_fx;       /* 0 = Full (Light+Whistle+FX), 1 = Light Bar Only, 2 = OFF */
    int        use_padspk_sfx; /* 1 when voice chat is NOT holding PADSPK */
    char       evt_path[1024];
    uint32_t   team_rgb;
    atomic_int stop;
    pthread_t  th;
} SpflMatchDs;

static SpflMatchDs g_match_ds;

static void *spfl_match_ds_thread(void *arg)
{
    SpflMatchDs *md = (SpflMatchDs *)arg;
    int32_t last_ph = -1;
    int reapply_ticks = 0;
    uint32_t last_seq = 0;

    while (!atomic_load(&md->stop)) {
        int32_t ph = spfl_ds_get_active_pad_handle();
        if (ph >= 0 && md->use_padspk_sfx && !g_ds_sfx.running) {
            spfl_ds_sfx_start();
        }
        if (ph >= 0 && (ph != last_ph || reapply_ticks <= 0)) {
            spfl_ds_set_triggers(ph, md->ds_triggers);
            if (md->match_fx != 2) {
                if (md->team_rgb)
                    spfl_ds_set_lightbar(ph, (uint8_t)(md->team_rgb >> 16), (uint8_t)(md->team_rgb >> 8), (uint8_t)md->team_rgb);
                else
                    spfl_ds_set_lightbar_theme(ph, md->is_pes21);
            }
            last_ph = ph;
            reapply_ticks = 25; /* Re-assert every ~3s so Wine pad init never wipes triggers/lightbar */
        } else if (reapply_ticks > 0) {
            reapply_ticks--;
        }
        if (md->match_fx == 2) {
            usleep(250000);
            continue;
        }

        /* Poll C:\spfl_match_event.txt written by ps5_dualsense.lua: "<seq> <type> <hex_rgb>" */
        FILE *fp = fopen(md->evt_path, "rb");
        if (fp) {
            char line[128] = {0};
            if (fgets(line, sizeof(line), fp)) {
                unsigned seq = 0, evt = 0, rgb = 0;
                if (sscanf(line, "%u %u %x", &seq, &evt, &rgb) >= 2 && seq != last_seq && seq > 0) {
                    last_seq = seq;
                    if (rgb != 0) md->team_rgb = rgb;
                    int full_fx = (md->match_fx == 0);
                    if (evt == 2) {
                        /* GOAL! Celebratory Light Bar flash + double haptic pulse + stadium chime */
                        if (full_fx && md->use_padspk_sfx) spfl_ds_sfx_play(SPFL_SFX_GOAL);
                        if (ph >= 0) {
                            for (int f = 0; f < 4 && !atomic_load(&md->stop); f++) {
                                spfl_ds_set_lightbar(ph, (f & 1) ? 255 : 30, (f & 1) ? 215 : 245, (f & 1) ? 20 : 90);
                                if (full_fx) spfl_ds_set_vibration(ph, (f & 1) ? 210 : 90, (f & 1) ? 180 : 60);
                                usleep(140000);
                            }
                            if (full_fx) spfl_ds_set_vibration(ph, 0, 0);
                        }
                    } else if (evt == 1 || evt == 3) {
                        /* KICKOFF / WHISTLE */
                        if (full_fx && md->use_padspk_sfx) spfl_ds_sfx_play(SPFL_SFX_WHISTLE);
                        if (full_fx && ph >= 0) {
                            spfl_ds_set_vibration(ph, 120, 160);
                            usleep(160000);
                            spfl_ds_set_vibration(ph, 0, 0);
                        }
                    }
                    if (ph >= 0) {
                        if (md->team_rgb)
                            spfl_ds_set_lightbar(ph, (uint8_t)(md->team_rgb >> 16), (uint8_t)(md->team_rgb >> 8), (uint8_t)md->team_rgb);
                        else
                            spfl_ds_set_lightbar_theme(ph, md->is_pes21);
                    }
                }
            }
            fclose(fp);
        }
        usleep(120000);
    }
    return NULL;
}

static void spfl_match_ds_stop(void)
{
    if (!g_match_ds.running) return;
    atomic_store(&g_match_ds.stop, 1);
    pthread_join(g_match_ds.th, NULL);
    if (g_match_ds.use_padspk_sfx) spfl_ds_sfx_stop();
    g_match_ds.running = 0;
}

static void spfl_match_ds_start(const char *prefix_dir, int is_pes21, int ds_triggers,
                                int voice_uses_padspk, int match_fx)
{
    spfl_match_ds_stop();
    if (!prefix_dir || !prefix_dir[0]) return;
    memset(&g_match_ds, 0, sizeof(g_match_ds));
    g_match_ds.is_pes21 = is_pes21;
    g_match_ds.ds_triggers = ds_triggers;
    g_match_ds.match_fx = match_fx;
    g_match_ds.use_padspk_sfx = (!voice_uses_padspk && match_fx == 0 && !g_ds_night_mode) ? 1 : 0;
    snprintf(g_match_ds.evt_path, sizeof(g_match_ds.evt_path), "%s/drive_c/spfl_match_event.txt", prefix_dir);
    unlink(g_match_ds.evt_path);
    if (g_match_ds.use_padspk_sfx) spfl_ds_sfx_start();
    atomic_store(&g_match_ds.stop, 0);
    if (pthread_create(&g_match_ds.th, NULL, spfl_match_ds_thread, &g_match_ds) == 0)
        g_match_ds.running = 1;
}

#endif /* SPFL_DUALSENSE_PS5_H */
