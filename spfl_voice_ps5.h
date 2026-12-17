/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SP FL 27 PS5 — Native DualSense Microphone (libSceAudioIn) + IMA ADPCM P2P Voice Engine */
#ifndef SPFL_VOICE_PS5_H
#define SPFL_VOICE_PS5_H

#include <arpa/inet.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "pw_audio_ps5.h"
#include "spfl_voice_shm.h"

extern int sceKernelLoadStartModule(const char *path, size_t args, const void *argp,
                                    uint32_t flags, const void *opts, int *res);
extern int sceKernelDlsym(int32_t handle, const char *symbol, void **address);
extern int sceUserServiceGetInitialUser(int32_t *user);
extern int sceSysmoduleLoadModuleInternal(uint32_t id);
extern int sceSysmoduleGetModuleHandleInternal(uint32_t id, int32_t *handle);

/* ---- Standard IMA ADPCM (16 kHz mono -> 64 kbps, 256 samples -> 128 bytes) ---- */
typedef struct SpflAdpcmState {
    int16_t pred;
    uint8_t idx;
    uint8_t pad;
} SpflAdpcmState;

typedef struct __attribute__((packed)) SpflVoicePacket {
    uint32_t magic;       /* SPFL_VOICE_SHM_MAGIC ("SV27") */
    uint32_t seq;         /* Monotonic packet sequence */
    int16_t  pred;        /* ADPCM predictor at start of frame */
    uint8_t  idx;         /* ADPCM step index at start of frame */
    uint8_t  flags;       /* 0 = voice frame, 1 = keepalive punch */
    uint8_t  data[128];   /* 256 x 4-bit IMA ADPCM samples (16 ms @ 16 kHz) */
} SpflVoicePacket;

static const int8_t g_adpcm_idx_tbl[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const uint16_t g_adpcm_step_tbl[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
    19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static void spfl_adpcm_encode(const int16_t *pcm, int count, SpflAdpcmState *st, uint8_t *out)
{
    int pred = st->pred;
    int idx = st->idx;
    for (int i = 0; i < count; i++) {
        int step = g_adpcm_step_tbl[idx];
        int diff = (int)pcm[i] - pred;
        int code = 0;
        if (diff < 0) { code = 8; diff = -diff; }
        int vpdiff = step >> 3;
        if (diff >= step)       { code |= 4; diff -= step;       vpdiff += step; }
        if (diff >= (step >> 1)) { code |= 2; diff -= (step >> 1); vpdiff += (step >> 1); }
        if (diff >= (step >> 2)) { code |= 1;                     vpdiff += (step >> 2); }
        pred += (code & 8) ? -vpdiff : vpdiff;
        if (pred > 32767) pred = 32767;
        else if (pred < -32768) pred = -32768;
        idx += g_adpcm_idx_tbl[code];
        if (idx < 0) idx = 0;
        else if (idx > 88) idx = 88;
        if ((i & 1) == 0) out[i >> 1] = (uint8_t)(code & 0x0f);
        else              out[i >> 1] |= (uint8_t)((code & 0x0f) << 4);
    }
    st->pred = (int16_t)pred;
    st->idx = (uint8_t)idx;
}

static void spfl_adpcm_decode(const uint8_t *in, int count, SpflAdpcmState *st, int16_t *pcm)
{
    int pred = st->pred;
    int idx = st->idx;
    for (int i = 0; i < count; i++) {
        int code = (i & 1) == 0 ? (in[i >> 1] & 0x0f) : ((in[i >> 1] >> 4) & 0x0f);
        int step = g_adpcm_step_tbl[idx];
        int vpdiff = step >> 3;
        if (code & 4) vpdiff += step;
        if (code & 2) vpdiff += (step >> 1);
        if (code & 1) vpdiff += (step >> 2);
        pred += (code & 8) ? -vpdiff : vpdiff;
        if (pred > 32767) pred = 32767;
        else if (pred < -32768) pred = -32768;
        idx += g_adpcm_idx_tbl[code];
        if (idx < 0) idx = 0;
        else if (idx > 88) idx = 88;
        pcm[i] = (int16_t)pred;
    }
    st->pred = (int16_t)pred;
    st->idx = (uint8_t)idx;
}

/* Simple 1st-order High-Pass Filter (~100 Hz @ 16 kHz) to remove DualSense DC/rumble hum */
typedef struct SpflHpfState {
    float prev_x;
    float prev_y;
} SpflHpfState;

static float spfl_hpf_process(int16_t *pcm, int count, SpflHpfState *st)
{
    float px = st->prev_x, py = st->prev_y;
    double sum = 0.0;
    for (int i = 0; i < count; i++) {
        float x = (float)pcm[i];
        float y = 0.96f * (py + x - px);
        px = x;
        py = y;
        if (y > 32767.0f) y = 32767.0f;
        else if (y < -32768.0f) y = -32768.0f;
        pcm[i] = (int16_t)y;
        double n = (double)y / 32768.0;
        sum += n * n;
    }
    st->prev_x = px;
    st->prev_y = py;
    return (float)sqrt(sum / (double)count);
}

/* ---- Dynamic libSceAudioIn.sprx Loader ---- */
typedef struct SpflAudioInApi {
    int loaded;
    int32_t mod;
    int (*init)(void);
    int (*open)(int32_t user_id, uint32_t type, uint32_t index, uint32_t len, uint32_t freq, uint32_t param);
    int (*input)(int32_t handle, void *dest);
    int (*close)(int32_t handle);
} SpflAudioInApi;

static SpflAudioInApi g_audioin;
static char g_audioin_err[160];

static int spfl_audioin_resolve(char *err_msg, size_t err_sz)
{
    if (g_audioin.loaded && g_audioin.init && g_audioin.open && g_audioin.input && g_audioin.close)
        return 0;

    int32_t mod = -1;
    int r1 = sceKernelLoadStartModule("libSceAudioIn.sprx", 0, NULL, 0, NULL, NULL);
    if (r1 >= 0) mod = r1;
    int r2 = -1;
    if (mod < 0) {
        r2 = sceKernelLoadStartModule("/system/common/lib/libSceAudioIn.sprx", 0, NULL, 0, NULL, NULL);
        if (r2 >= 0) mod = r2;
    }
    int r3 = -1;
    if (mod < 0) {
        r3 = sceSysmoduleLoadModuleInternal(0x80000002u);
        int32_t h = -1;
        if (sceSysmoduleGetModuleHandleInternal(0x80000002u, &h) == 0 && h >= 0)
            mod = h;
    }
    if (mod < 0) {
        snprintf(g_audioin_err, sizeof(g_audioin_err),
                 "AudioIn load err: r1=0x%x r2=0x%x r3=0x%x",
                 (unsigned)r1, (unsigned)r2, (unsigned)r3);
        if (err_msg) snprintf(err_msg, err_sz, "%s", g_audioin_err);
        return -1;
    }
    g_audioin.mod = mod;
    void *p = NULL;
    if (sceKernelDlsym(mod, "sceAudioInInit", &p) == 0)  g_audioin.init  = (int (*)(void))p;
    if (sceKernelDlsym(mod, "sceAudioInOpen", &p) == 0)  g_audioin.open  = (int (*)(int32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t))p;
    if (sceKernelDlsym(mod, "sceAudioInInput", &p) == 0) g_audioin.input = (int (*)(int32_t,void *))p;
    if (sceKernelDlsym(mod, "sceAudioInClose", &p) == 0) g_audioin.close = (int (*)(int32_t))p;
    if (!g_audioin.init || !g_audioin.open || !g_audioin.input || !g_audioin.close) {
        snprintf(g_audioin_err, sizeof(g_audioin_err),
                 "AudioIn syms missing (mod=%d: i=%d o=%d r=%d c=%d)",
                 mod, !!g_audioin.init, !!g_audioin.open, !!g_audioin.input, !!g_audioin.close);
        if (err_msg) snprintf(err_msg, err_sz, "%s", g_audioin_err);
        return -1;
    }
    int irc = g_audioin.init();
    if (irc < 0 && irc != (int)0x80260101) { /* ignore already-initialized */
        snprintf(g_audioin_err, sizeof(g_audioin_err), "AudioInInit failed (0x%08x)", (unsigned)irc);
        if (err_msg) snprintf(err_msg, err_sz, "%s", g_audioin_err);
        return -1;
    }
    g_audioin.loaded = 1;
    return 0;
}

/* Upsample 256 mono 16kHz samples -> 768 mono 48kHz samples (exact 16ms frame for DualSense PADSPK) */
static void spfl_upsample_16k_to_48k_mono(const int16_t *in256, int16_t *out768, int16_t *prev_s)
{
    int16_t prev = *prev_s;
    for (int i = 0; i < 256; i++) {
        int cur = in256[i];
        int idx = i * 3;
        out768[idx + 0] = (int16_t)((prev * 2 + cur) / 3);
        out768[idx + 1] = (int16_t)((prev + cur * 2) / 3);
        out768[idx + 2] = (int16_t)cur;
        prev = (int16_t)cur;
    }
    *prev_s = prev;
}

/* Upsample 256 mono 16kHz samples -> 768 stereo 48kHz samples (exact 16ms frame) */
static void spfl_upsample_16k_to_48k_stereo(const int16_t *in256, int16_t *out768x2, int16_t *prev_s)
{
    int16_t prev = *prev_s;
    for (int i = 0; i < 256; i++) {
        int cur = in256[i];
        int s0 = (prev * 2 + cur) / 3;
        int s1 = (prev + cur * 2) / 3;
        int s2 = cur;
        int idx = i * 6;
        out768x2[idx + 0] = (int16_t)s0; out768x2[idx + 1] = (int16_t)s0;
        out768x2[idx + 2] = (int16_t)s1; out768x2[idx + 3] = (int16_t)s1;
        out768x2[idx + 4] = (int16_t)s2; out768x2[idx + 5] = (int16_t)s2;
        prev = (int16_t)cur;
    }
    *prev_s = prev;
}

/* Open PS5 AudioOut port according to voice_output:
 *   0 = DualSense Controller Speaker (SCE_AUDIO_OUT_PORT_TYPE_PADSPK = 4, fallback VOICE -> MAIN)
 *   1 = Headset / PS5 Auto Voice     (SCE_AUDIO_OUT_PORT_TYPE_VOICE  = 2, fallback MAIN)
 *   2 = TV / Main Audio              (SCE_AUDIO_OUT_PORT_TYPE_MAIN   = 0)
 */
static int spfl_voice_open_output(PwAudioPs5Ops *aops, int voice_output, int32_t vol_gain,
                                  int *is_mono_out, char *route_label, size_t label_sz)
{
    if (is_mono_out) *is_mono_out = 0;
    if (route_label && label_sz) snprintf(route_label, label_sz, "OFF");
    if (pw_audio_ps5_platform_ops(aops) != PW_OK || !aops->init || !aops->open)
        return -1;
    int irc = aops->init();
    if (irc < 0 && irc != (int)0x80260001)
        return -1;

    int32_t uid = 0xff;
    int have_uid = (sceUserServiceGetInitialUser(&uid) == 0 && uid >= 0);
    int h = -1;
    int mono = 0;
    const char *label = "TV Main";

    if (voice_output == 0 && have_uid) {
        /* Try DualSense built-in speaker (PADSPK = 4): mono S16 first, then stereo S16 */
        h = aops->open(uid, 4 /*PADSPK*/, 0, 768, 48000, 0 /*S16_MONO*/);
        if (h >= 0) {
            mono = 1;
            label = "DualSense Speaker";
        } else {
            h = aops->open(uid, 4 /*PADSPK*/, 0, 768, 48000, 1 /*S16_STEREO*/);
            if (h >= 0) {
                mono = 0;
                label = "DualSense Speaker";
            }
        }
    }
    if (h < 0 && (voice_output == 1 || voice_output == 0) && have_uid) {
        /* Try PS5 Voice Chat port (VOICE = 2): routes to Headset or DualSense automatically */
        h = aops->open(uid, 2 /*VOICE*/, 0, 768, 48000, 0 /*S16_MONO*/);
        if (h >= 0) {
            mono = 1;
            label = "Headset / PS5 Voice";
        } else {
            h = aops->open(uid, 2 /*VOICE*/, 0, 768, 48000, 1 /*S16_STEREO*/);
            if (h >= 0) {
                mono = 0;
                label = "Headset / PS5 Voice";
            }
        }
    }
    if (h < 0) {
        /* Fallback / explicit TV Main Audio (MAIN = 0) */
        h = aops->open(0xff, 0 /*MAIN*/, 0, 768, 48000, 1 /*S16_STEREO*/);
        mono = 0;
        label = "TV / Main Audio";
    }
    if (h >= 0 && aops->volume) {
        int32_t vols[8];
        for (int i = 0; i < 8; i++) vols[i] = vol_gain;
        aops->volume(h, mono ? 1 : 3, vols);
    }
    if (is_mono_out) *is_mono_out = mono;
    if (route_label && label_sz) snprintf(route_label, label_sz, "%s", h >= 0 ? label : "Unavailable");
    return h;
}

static uint64_t spfl_voice_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000);
}

/* ---- Interactive DualSense Mic Test (Dedicated Real-Time Audio Thread = Zero Stutter!) ---- */
typedef int (*SpflMicTestUiFn)(const char *title, const char *detail, float level, void *ctx);

typedef struct SpflMicTestCtx {
    int in_h;
    int out_h;
    int out_mono;
    PwAudioPs5Ops aops;
    atomic_int stop;
    atomic_int level_pct;
    atomic_int frames;
} SpflMicTestCtx;

static void *spfl_mic_test_audio_thread(void *arg)
{
    SpflMicTestCtx *mc = (SpflMicTestCtx *)arg;
    int16_t mic_pcm[256];
    uint8_t adpcm_pkt[128];
    int16_t dec_pcm[256];
    int16_t out_pcm[768 * 2];
    SpflAdpcmState enc_st = {0, 0, 0};
    SpflAdpcmState dec_st = {0, 0, 0};
    SpflHpfState hpf = {0.0f, 0.0f};
    int16_t prev_s = 0;
    float smooth_lvl = 0.0f;

    while (!atomic_load(&mc->stop)) {
        if (g_audioin.input(mc->in_h, mic_pcm) < 0) break;
        float rms = spfl_hpf_process(mic_pcm, 256, &hpf) * 4.2f;
        if (rms > 1.0f) rms = 1.0f;
        smooth_lvl = smooth_lvl * 0.65f + rms * 0.35f;
        atomic_store(&mc->level_pct, (int)(smooth_lvl * 100.0f));

        /* Gentle noise gate for clean loopback */
        if (rms < 0.03f) {
            memset(dec_pcm, 0, sizeof(dec_pcm));
        } else {
            spfl_adpcm_encode(mic_pcm, 256, &enc_st, adpcm_pkt);
            spfl_adpcm_decode(adpcm_pkt, 256, &dec_st, dec_pcm);
        }

        if (mc->out_h >= 0 && mc->aops.output) {
            if (mc->out_mono) {
                spfl_upsample_16k_to_48k_mono(dec_pcm, out_pcm, &prev_s);
            } else {
                spfl_upsample_16k_to_48k_stereo(dec_pcm, out_pcm, &prev_s);
            }
            (void)mc->aops.output(mc->out_h, out_pcm);
        }
        atomic_fetch_add(&mc->frames, 1);
    }
    return NULL;
}

static int spfl_voice_run_mic_test(SpflMicTestUiFn ui_fn, void *ctx, int voice_output, int32_t vol_gain,
                                   char *msg, size_t msg_sz)
{
    char err[160] = {0};
    if (spfl_audioin_resolve(err, sizeof(err)) != 0) {
        snprintf(msg, msg_sz, "%s", err[0] ? err : "AudioIn unavailable");
        return -1;
    }

    int32_t uid = 0xff;
    (void)sceUserServiceGetInitialUser(&uid);
    int in_h = g_audioin.open(uid, 0 /*VOICE_CHAT*/, 0, 256, 16000, 0 /*S16_MONO*/);
    if (in_h < 0) in_h = g_audioin.open(0xff, 0, 0, 256, 16000, 0);
    if (in_h < 0) {
        snprintf(msg, msg_sz, "Mic open failed (0x%08x) - check DualSense mute LED!", (unsigned)in_h);
        return -1;
    }

    SpflMicTestCtx mc;
    memset(&mc, 0, sizeof(mc));
    mc.in_h = in_h;
    char route_label[48] = "TV Main";
    if (vol_gain <= 0) vol_gain = 0x8000;
    mc.out_h = spfl_voice_open_output(&mc.aops, voice_output,
                                      voice_output == 2 ? (vol_gain * 3 / 4) : vol_gain,
                                      &mc.out_mono, route_label, sizeof(route_label));

    pthread_t th;
    int has_th = (pthread_create(&th, NULL, spfl_mic_test_audio_thread, &mc) == 0);
    if (has_th) {
        for (;;) {
            int pct = atomic_load(&mc.level_pct);
            char detail[160];
            snprintf(detail, sizeof(detail),
                     "Speak into DualSense Mic  •  Out: %s  •  Level %d%%  •  O: Stop", route_label, pct);
            if (ui_fn && ui_fn("DualSense Voice Mic & Speaker Test", detail, (float)pct / 100.0f, ctx))
                break;
            usleep(16000);
        }
        atomic_store(&mc.stop, 1);
        pthread_join(th, NULL);
        snprintf(msg, msg_sz, "DualSense Mic OK! Out: %s (%d frames)", route_label, atomic_load(&mc.frames));
    } else {
        snprintf(msg, msg_sz, "Failed to start audio test thread");
    }

    if (mc.out_h >= 0 && mc.aops.close) mc.aops.close(mc.out_h);
    g_audioin.close(in_h);
    return 0;
}

/* ---- Background In-Game P2P UDP Voice Engine (Port 27027) ---- */
typedef struct SpflVoiceEngine {
    int running;
    int sock;
    int in_h;
    int out_h;
    int out_mono;
    int voice_output;
    int is_pes21;
    int ds_triggers;
    int shm_fd;
    SpflVoiceShm *shm;
    PwAudioPs5Ops aops;
    atomic_int stop;
    atomic_uint active_voice_peer; /* Override peer when direct SV27 peer replies during relayed match */
    char nobk_log_path[1024];      /* Optional fl27nobk.log for auto Friendly Room detection */
    off_t nobk_log_off;
    pthread_t tx_th;
    pthread_t rx_th;
    int has_tx;
    int has_rx;
} SpflVoiceEngine;

static SpflVoiceEngine g_voice;

static void spfl_voice_poll_nobk_room(SpflVoiceEngine *ve)
{
    if (!ve->shm || ve->shm->voice_mode != 2 || !ve->nobk_log_path[0]) return;
    int fd = open(ve->nobk_log_path, O_RDONLY);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= ve->nobk_log_off) {
        if (fstat(fd, &st) == 0 && st.st_size < ve->nobk_log_off) ve->nobk_log_off = 0;
        close(fd);
        return;
    }
    off_t start = ve->nobk_log_off;
    if (st.st_size - start > 4096) start = st.st_size - 4096;
    char buf[4097];
    ssize_t n = pread(fd, buf, 4096, start);
    close(fd);
    if (n <= 0) return;
    buf[n] = 0;
    ve->nobk_log_off = start + n;

    /* Check the latest room/mode event in the newly appended log tail */
    const char *p_room = strstr(buf, "LobbyRoomMain");
    const char *p_sess = strstr(buf, "LobbyProcessConnectGameSession");
    const char *p_qm   = strstr(buf, "Quick Match");
    const char *p_lv   = strstr(buf, "LobbyLeaveRoom");
    const char *best_on = p_room;
    if (p_sess && (!best_on || p_sess > best_on)) best_on = p_sess;
    const char *best_off = p_qm;
    if (p_lv && (!best_off || p_lv > best_off)) best_off = p_lv;

    if (best_on && (!best_off || best_on > best_off))
        ve->shm->room_active = 1u;
    else if (best_off && (!best_on || best_off > best_on))
        ve->shm->room_active = 0u;
}

static void *spfl_voice_tx_thread(void *arg)
{
    SpflVoiceEngine *ve = (SpflVoiceEngine *)arg;
    int16_t mic_pcm[256];
    SpflHpfState hpf = {0.0f, 0.0f};
    SpflAdpcmState enc_st = {0, 0, 0};
    uint32_t seq = 0;
    uint64_t last_speak_ms = 0;
    uint64_t last_punch_ms = 0;
    uint64_t last_hb_val = 0;
    uint64_t last_hb_seen_ms = 0;
    uint64_t last_nobk_poll_ms = 0;
    int zero_frames = 0;
    int prev_muted = -1;
    int prev_lb_state = -1;
    int triggers_applied = 0;

    while (!atomic_load(&ve->stop)) {
        /* Lazy-open DualSense mic after UserService is initialized by Wine/Pad */
        if (ve->in_h < 0) {
            int32_t uid = -1;
            if (sceUserServiceGetInitialUser(&uid) == 0 && uid >= 0) {
                ve->in_h = g_audioin.open(uid, 0, 0, 256, 16000, 0);
            }
            if (ve->in_h < 0) {
                if (ve->shm) ve->shm->mic_muted = 1u;
                usleep(500000);
                continue;
            }
        }
        if (g_audioin.input(ve->in_h, mic_pcm) < 0) {
            if (ve->shm) { ve->shm->mic_muted = 1u; ve->shm->tx_speaking = 0u; }
            usleep(20000);
            continue;
        }
        /* Detect DualSense / headset hardware mute: muted mic outputs 100% exact digital zeros */
        int raw_nonzero = 0;
        for (int i = 0; i < 256; i++) {
            if (mic_pcm[i] != 0) { raw_nonzero = 1; break; }
        }
        if (!raw_nonzero) {
            if (zero_frames < 100) zero_frames++;
        } else {
            zero_frames = 0;
        }
        int hw_muted = (zero_frames >= 16);
        int is_muted = hw_muted || (ve->shm && ve->shm->soft_mute != 0);
        if (ve->shm) ve->shm->mic_muted = is_muted ? 1u : 0u;

        float rms = is_muted ? 0.0f : (spfl_hpf_process(mic_pcm, 256, &hpf) * 4.5f);
        if (rms > 1.0f) rms = 1.0f;
        uint64_t now = spfl_voice_now_ms();

        if (ve->shm) ve->shm->mic_level_pct = (uint32_t)(rms * 100.0f);

        if (ve->shm && ve->shm->voice_mode == 2 && (now - last_nobk_poll_ms) >= 500) {
            spfl_voice_poll_nobk_room(ve);
            last_nobk_poll_ms = now;
        }

        /* VAD with 350ms hangover — raise threshold while DualSense speaker is playing to prevent echo */
        float vad_thresh = (ve->voice_output == 0 && ve->shm && ve->shm->rx_speaking) ? 0.16f : 0.045f;
        int speaking = (!is_muted && rms >= vad_thresh);
        if (speaking) last_speak_ms = now;
        int active = (!is_muted && (now - last_speak_ms <= 350));
        if (ve->shm) ve->shm->tx_speaking = active ? 1u : 0u;

        /* Live DualSense Light Bar status + in-game Adaptive Triggers sync */
        {
            int lb_state = is_muted ? 3
                         : (active ? 1
                         : ((ve->shm && ve->shm->rx_speaking) ? 2 : 0));
            if (lb_state != prev_lb_state || !triggers_applied) {
                int32_t ph = spfl_ds_get_active_pad_handle();
                if (ph >= 0) {
                    if (!triggers_applied) {
                        spfl_ds_set_triggers(ph, ve->ds_triggers);
                        triggers_applied = 1;
                    }
                    if (lb_state != prev_lb_state) {
                        if (lb_state == 3)      spfl_ds_set_lightbar(ph, 230, 25, 35);   /* Muted: Red */
                        else if (lb_state == 1) spfl_ds_set_lightbar(ph, 30, 235, 90);   /* You speaking: Green */
                        else if (lb_state == 2) spfl_ds_set_lightbar(ph, 25, 165, 255);  /* Peer speaking: Cyan */
                        else                    spfl_ds_set_lightbar_theme(ph, ve->is_pes21);
                        prev_lb_state = lb_state;
                    }
                }
            }
        }

        /* Auto-disconnect Voice Chat 10s after P2P match ends (match-only voice!) */
        uint32_t peer_be = ve->shm ? ve->shm->peer_ipv4_be : 0;
        if (ve->shm && peer_be != 0) {
            uint64_t hb = ve->shm->peer_last_ms;
            if (hb != last_hb_val) {
                last_hb_val = hb;
                last_hb_seen_ms = now;
            } else if (last_hb_seen_ms > 0 && (now - last_hb_seen_ms) > 10000) {
                ve->shm->peer_ipv4_be = 0;
                ve->shm->rx_speaking = 0;
                ve->shm->peer_voice_on = 0;
                ve->shm->peer_muted = 0;
                if (ve->shm->voice_mode == 2) ve->shm->room_active = 0;
                peer_be = 0;
            }
        }
        if (peer_be == 0) {
            atomic_store(&ve->active_voice_peer, 0);
            if (ve->shm) { ve->shm->peer_voice_on = 0; ve->shm->peer_muted = 0; }
            prev_muted = is_muted;
            continue;
        }
        /* In Friendly Rooms Only mode (or when toggled OFF via L1+R3), stay silent */
        int room_on = (!ve->shm || ve->shm->room_active != 0);
        if (!room_on) {
            if (ve->shm) { ve->shm->tx_speaking = 0; ve->shm->rx_speaking = 0; }
            prev_muted = is_muted;
            continue;
        }
        uint32_t target_be = atomic_load(&ve->active_voice_peer);
        if (target_be == 0) target_be = peer_be;

        struct sockaddr_in dst;
        memset(&dst, 0, sizeof(dst));
        dst.sin_family = AF_INET;
        dst.sin_port = htons((uint16_t)SPFL_VOICE_UDP_PORT);
        dst.sin_addr.s_addr = target_be;

        if (active) {
            SpflVoicePacket pkt;
            pkt.magic = SPFL_VOICE_SHM_MAGIC;
            pkt.seq   = ++seq;
            pkt.pred  = enc_st.pred;
            pkt.idx   = enc_st.idx;
            pkt.flags = 0;
            spfl_adpcm_encode(mic_pcm, 256, &enc_st, pkt.data);
            (void)sendto(ve->sock, &pkt, sizeof(pkt), 0, (struct sockaddr *)&dst, sizeof(dst));
            if (ve->shm) ve->shm->tx_packets++;
            last_punch_ms = now;
            prev_muted = is_muted;
        } else if (is_muted != prev_muted || (now - last_punch_ms >= 1500)) {
            /* Keep NAT hole open + broadcast local mute status (flags: 1=ready, 2=muted) */
            SpflVoicePacket punch;
            memset(&punch, 0, sizeof(punch));
            punch.magic = SPFL_VOICE_SHM_MAGIC;
            punch.flags = is_muted ? 2 : 1;
            (void)sendto(ve->sock, &punch, 12, 0, (struct sockaddr *)&dst, sizeof(dst));
            last_punch_ms = now;
            prev_muted = is_muted;
        }
    }
    if (ve->shm) ve->shm->tx_speaking = 0;
    return NULL;
}

static void spfl_voice_upnp_map_udp(uint16_t port)
{
    /* 1. Discover PS5 local LAN IP */
    char local_ip[32] = "";
    {
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        if (s < 0) return;
        struct sockaddr_in dst, loc;
        memset(&dst, 0, sizeof(dst));
        memset(&loc, 0, sizeof(loc));
        dst.sin_family = AF_INET;
        dst.sin_port = htons(53);
        dst.sin_addr.s_addr = htonl(0x08080808u);
        socklen_t sl = sizeof(loc);
        if (connect(s, (struct sockaddr *)&dst, sizeof(dst)) == 0 &&
            getsockname(s, (struct sockaddr *)&loc, &sl) == 0 && loc.sin_addr.s_addr != 0) {
            const uint8_t *b = (const uint8_t *)&loc.sin_addr.s_addr;
            snprintf(local_ip, sizeof(local_ip), "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
        }
        close(s);
    }
    if (!local_ip[0]) return;

    /* 2. SSDP M-SEARCH to 239.255.255.250:1900 */
    int us = socket(AF_INET, SOCK_DGRAM, 0);
    if (us < 0) return;
    struct timeval tv = { 0, 700000 };
    (void)setsockopt(us, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in mcast;
    memset(&mcast, 0, sizeof(mcast));
    mcast.sin_family = AF_INET;
    mcast.sin_port = htons(1900);
    mcast.sin_addr.s_addr = inet_addr("239.255.255.250");

    static const char msearch[] =
        "M-SEARCH * HTTP/1.1\r\n"
        "HOST: 239.255.255.250:1900\r\n"
        "MAN: \"ssdp:discover\"\r\n"
        "MX: 1\r\n"
        "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n";
    (void)sendto(us, msearch, sizeof(msearch) - 1, 0, (struct sockaddr *)&mcast, sizeof(mcast));

    char resp[1536];
    ssize_t n = recvfrom(us, resp, sizeof(resp) - 1, 0, NULL, NULL);
    close(us);
    if (n <= 0) return;
    resp[n] = 0;

    /* Parse LOCATION: http://host:port/path */
    const char *loc = spfl_ci_strstr(resp, "location:");
    if (!loc) return;
    loc += 9;
    while (*loc == ' ' || *loc == '\t') loc++;
    if (strncmp(loc, "http://", 7) != 0) return;
    loc += 7;
    char gw_host[64] = "", desc_path[256] = "/";
    uint16_t gw_port = 80;
    const char *p = loc;
    size_t hi = 0;
    while (*p && *p != ':' && *p != '/' && *p != '\r' && *p != '\n' && hi + 1 < sizeof(gw_host))
        gw_host[hi++] = *p++;
    gw_host[hi] = 0;
    if (*p == ':') { gw_port = (uint16_t)atoi(p + 1); while (*p && *p != '/' && *p != '\r' && *p != '\n') p++; }
    if (*p == '/') {
        size_t pi = 0;
        while (*p && *p != '\r' && *p != '\n' && pi + 1 < sizeof(desc_path)) desc_path[pi++] = *p++;
        desc_path[pi] = 0;
    }
    if (!gw_host[0]) return;

    /* 3. Fetch IGD XML description to find WANIPConnection/WANPPPConnection controlURL */
    struct sockaddr_in gwa;
    memset(&gwa, 0, sizeof(gwa));
    gwa.sin_family = AF_INET;
    gwa.sin_port = htons(gw_port);
    gwa.sin_addr.s_addr = inet_addr(gw_host);
    if (gwa.sin_addr.s_addr == INADDR_NONE) return;

    int ts = socket(AF_INET, SOCK_STREAM, 0);
    if (ts < 0) return;
    struct timeval ttv = { 1, 0 };
    (void)setsockopt(ts, SOL_SOCKET, SO_RCVTIMEO, &ttv, sizeof(ttv));
    (void)setsockopt(ts, SOL_SOCKET, SO_SNDTIMEO, &ttv, sizeof(ttv));
    if (connect(ts, (struct sockaddr *)&gwa, sizeof(gwa)) != 0) { close(ts); return; }

    char req[512];
    int rlen = snprintf(req, sizeof(req),
                        "GET %s HTTP/1.1\r\nHost: %s:%u\r\nConnection: close\r\n\r\n",
                        desc_path, gw_host, gw_port);
    (void)send(ts, req, (size_t)rlen, 0);

    static char xml[16384];
    size_t xlen = 0;
    while (xlen + 1 < sizeof(xml)) {
        ssize_t r = recv(ts, xml + xlen, sizeof(xml) - 1 - xlen, 0);
        if (r <= 0) break;
        xlen += (size_t)r;
    }
    xml[xlen] = 0;
    close(ts);
    if (xlen < 64) return;

    const char *svc_type = "urn:schemas-upnp-org:service:WANIPConnection:1";
    const char *svc = strstr(xml, svc_type);
    if (!svc) {
        svc_type = "urn:schemas-upnp-org:service:WANPPPConnection:1";
        svc = strstr(xml, svc_type);
    }
    if (!svc) return;
    const char *cu = strstr(svc, "<controlURL>");
    if (!cu) return;
    cu += 12;
    const char *cue = strstr(cu, "</controlURL>");
    if (!cue || cue <= cu) return;
    char ctrl_path[256];
    size_t clen = (size_t)(cue - cu);
    if (clen >= sizeof(ctrl_path)) clen = sizeof(ctrl_path) - 1;
    memcpy(ctrl_path, cu, clen);
    ctrl_path[clen] = 0;

    /* 4. Send SOAP AddPortMapping for UDP port */
    char soap[1024];
    int slen = snprintf(soap, sizeof(soap),
        "<?xml version=\"1.0\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
        "<s:Body><u:AddPortMapping xmlns:u=\"%s\">"
        "<NewRemoteHost></NewRemoteHost>"
        "<NewExternalPort>%u</NewExternalPort>"
        "<NewProtocol>UDP</NewProtocol>"
        "<NewInternalPort>%u</NewInternalPort>"
        "<NewInternalClient>%s</NewInternalClient>"
        "<NewEnabled>1</NewEnabled>"
        "<NewPortMappingDescription>SPFL27 Voice</NewPortMappingDescription>"
        "<NewLeaseDuration>7200</NewLeaseDuration>"
        "</u:AddPortMapping></s:Body></s:Envelope>",
        svc_type, (unsigned)port, (unsigned)port, local_ip);

    char http_post[1600];
    int plen = snprintf(http_post, sizeof(http_post),
        "POST %s%s HTTP/1.1\r\n"
        "Host: %s:%u\r\n"
        "Content-Type: text/xml; charset=\"utf-8\"\r\n"
        "SOAPAction: \"%s#AddPortMapping\"\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n\r\n%s",
        ctrl_path[0] == '/' ? "" : "/", ctrl_path, gw_host, gw_port, svc_type, slen, soap);

    int ps = socket(AF_INET, SOCK_STREAM, 0);
    if (ps < 0) return;
    (void)setsockopt(ps, SOL_SOCKET, SO_RCVTIMEO, &ttv, sizeof(ttv));
    (void)setsockopt(ps, SOL_SOCKET, SO_SNDTIMEO, &ttv, sizeof(ttv));
    if (connect(ps, (struct sockaddr *)&gwa, sizeof(gwa)) == 0) {
        (void)send(ps, http_post, (size_t)plen, 0);
        char dummy[256];
        (void)recv(ps, dummy, sizeof(dummy), 0);
    }
    close(ps);
}

static void *spfl_voice_rx_thread(void *arg)
{
    SpflVoiceEngine *ve = (SpflVoiceEngine *)arg;
    spfl_voice_upnp_map_udp((uint16_t)SPFL_VOICE_UDP_PORT);
    SpflVoicePacket pkt;
    int16_t dec_pcm[256];
    int16_t out_pcm[768 * 2];
    int16_t prev_s = 0;
    uint64_t last_rx_ms = 0;
    uint64_t last_peer_pkt_ms = 0;
    uint32_t last_vol_idx = ve->shm ? ve->shm->vol_idx : 2u;

    while (!atomic_load(&ve->stop)) {
        if (ve->shm && ve->shm->vol_idx != last_vol_idx && ve->out_h >= 0 && ve->aops.volume) {
            static const int32_t vtbl[5] = { 0x4000, 0x6000, 0x8000, 0xA000, 0xC000 };
            last_vol_idx = ve->shm->vol_idx;
            int32_t g = (last_vol_idx < 5u) ? vtbl[last_vol_idx] : 0x8000;
            int32_t vols[8];
            for (int i = 0; i < 8; i++) vols[i] = g;
            ve->aops.volume(ve->out_h, ve->out_mono ? 1 : 3, vols);
        }
        struct sockaddr_in src;
        socklen_t slen = sizeof(src);
        ssize_t n = recvfrom(ve->sock, &pkt, sizeof(pkt), 0, (struct sockaddr *)&src, &slen);
        uint64_t now = spfl_voice_now_ms();
        if (n >= 12 && pkt.magic == SPFL_VOICE_SHM_MAGIC) {
            /* Match-only: only accept SV27 voice packets while a match is active and room voice is armed */
            if (!ve->shm || ve->shm->peer_ipv4_be == 0 || ve->shm->room_active == 0)
                continue;
            /* If opponent connects directly via SV27 (e.g. during a NOBK relayed match), lock onto their IP */
            if (src.sin_addr.s_addr != 0)
                atomic_store(&ve->active_voice_peer, src.sin_addr.s_addr);
            last_peer_pkt_ms = now;
            ve->shm->peer_voice_on = 1;
            if (pkt.flags == 0 && n == (ssize_t)sizeof(pkt)) {
                SpflAdpcmState st = { pkt.pred, pkt.idx < 89 ? pkt.idx : 0, 0 };
                spfl_adpcm_decode(pkt.data, 256, &st, dec_pcm);
                if (ve->out_h >= 0 && ve->aops.output) {
                    if (ve->out_mono) {
                        spfl_upsample_16k_to_48k_mono(dec_pcm, out_pcm, &prev_s);
                    } else {
                        spfl_upsample_16k_to_48k_stereo(dec_pcm, out_pcm, &prev_s);
                    }
                    (void)ve->aops.output(ve->out_h, out_pcm);
                }
                last_rx_ms = now;
                ve->shm->rx_packets++;
                ve->shm->rx_speaking = 1;
                ve->shm->peer_muted = 0;
            } else if (pkt.flags == 1) {
                ve->shm->peer_muted = 0;
            } else if (pkt.flags == 2) {
                ve->shm->peer_muted = 1;
                ve->shm->rx_speaking = 0;
            }
        }
        if (ve->shm) {
            if (ve->shm->rx_speaking && (now - last_rx_ms > 350))
                ve->shm->rx_speaking = 0;
            if (ve->shm->peer_voice_on && last_peer_pkt_ms > 0 && (now - last_peer_pkt_ms > 5000)) {
                ve->shm->peer_voice_on = 0;
                ve->shm->peer_muted = 0;
                ve->shm->rx_speaking = 0;
            }
        }
    }
    if (ve->shm) {
        ve->shm->rx_speaking = 0;
        ve->shm->peer_voice_on = 0;
        ve->shm->peer_muted = 0;
    }
    return NULL;
}

static void spfl_voice_stop(void)
{
    if (!g_voice.running) return;
    atomic_store(&g_voice.stop, 1);
    if (g_voice.sock >= 0) { close(g_voice.sock); g_voice.sock = -1; }
    if (g_voice.has_tx) { pthread_join(g_voice.tx_th, NULL); g_voice.has_tx = 0; }
    if (g_voice.has_rx) { pthread_join(g_voice.rx_th, NULL); g_voice.has_rx = 0; }
    if (g_voice.out_h >= 0 && g_voice.aops.close) { g_voice.aops.close(g_voice.out_h); g_voice.out_h = -1; }
    if (g_voice.in_h >= 0 && g_audioin.close) { g_audioin.close(g_voice.in_h); g_voice.in_h = -1; }
    if (g_voice.shm) {
        g_voice.shm->enabled = 0;
        g_voice.shm->tx_speaking = 0;
        g_voice.shm->rx_speaking = 0;
        munmap(g_voice.shm, sizeof(SpflVoiceShm));
        g_voice.shm = NULL;
    }
    if (g_voice.shm_fd >= 0) { close(g_voice.shm_fd); g_voice.shm_fd = -1; }
    g_voice.running = 0;
}

static void spfl_voice_start(const char *prefix_dir, const char *game_dir, int voice_mode,
                             int voice_output, int32_t vol_gain, int is_pes21, int ds_triggers)
{
    spfl_voice_stop();
    if (!prefix_dir || !prefix_dir[0]) return;
    if (spfl_audioin_resolve(NULL, 0) != 0) return;

    memset(&g_voice, 0, sizeof(g_voice));
    g_voice.sock = -1;
    g_voice.in_h = -1;
    g_voice.out_h = -1;
    g_voice.voice_output = voice_output;
    g_voice.is_pes21 = is_pes21;
    g_voice.ds_triggers = ds_triggers;
    g_voice.shm_fd = -1;
    if (game_dir && game_dir[0]) {
        snprintf(g_voice.nobk_log_path, sizeof(g_voice.nobk_log_path), "%s/fl27nobk.log", game_dir);
        struct stat lst;
        if (stat(g_voice.nobk_log_path, &lst) == 0) {
            g_voice.nobk_log_off = lst.st_size;
        } else if (stat("/mnt/usb0/SP Football Life 2027/fl27nobk.log", &lst) == 0) {
            snprintf(g_voice.nobk_log_path, sizeof(g_voice.nobk_log_path),
                     "/mnt/usb0/SP Football Life 2027/fl27nobk.log");
            g_voice.nobk_log_off = lst.st_size;
        }
    }

    char shm_path[1024];
    snprintf(shm_path, sizeof(shm_path), "%s/drive_c/spfl_voice_shm.bin", prefix_dir);
    int fd = open(shm_path, O_RDWR | O_CREAT, 0666);
    if (fd >= 0) {
        if (ftruncate(fd, (off_t)sizeof(SpflVoiceShm)) == 0) {
            void *p = mmap(NULL, sizeof(SpflVoiceShm), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            if (p != MAP_FAILED) {
                g_voice.shm = (SpflVoiceShm *)p;
                memset(g_voice.shm, 0, sizeof(SpflVoiceShm));
                g_voice.shm->magic = SPFL_VOICE_SHM_MAGIC;
                g_voice.shm->enabled = 1;
                g_voice.shm->voice_mode = (voice_mode == 2) ? 2u : 1u;
                g_voice.shm->room_active = (voice_mode == 2) ? 0u : 1u;
                g_voice.shm->soft_mute = 0u;
                g_voice.shm->vol_idx = (vol_gain <= 0x4000) ? 0u
                                     : (vol_gain <= 0x6000) ? 1u
                                     : (vol_gain <= 0x8000) ? 2u
                                     : (vol_gain <= 0xA000) ? 3u : 4u;
            }
        }
        g_voice.shm_fd = fd;
    }

    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) { spfl_voice_stop(); return; }
    int yes = 1;
    (void)setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct timeval tv = { 0, 100000 }; /* 100 ms recv timeout */
    (void)setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    struct sockaddr_in bind_addr;
    memset(&bind_addr, 0, sizeof(bind_addr));
    bind_addr.sin_family = AF_INET;
    bind_addr.sin_port = htons((uint16_t)SPFL_VOICE_UDP_PORT);
    bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) != 0) {
        close(sock);
        spfl_voice_stop();
        return;
    }
    g_voice.sock = sock;

    int32_t uid = -1;
    if (sceUserServiceGetInitialUser(&uid) == 0 && uid >= 0)
        g_voice.in_h = g_audioin.open(uid, 0, 0, 256, 16000, 0);

    g_voice.out_h = spfl_voice_open_output(&g_voice.aops, voice_output,
                                           vol_gain > 0 ? vol_gain : 0x8000,
                                           &g_voice.out_mono, NULL, 0);

    atomic_store(&g_voice.stop, 0);
    g_voice.running = 1;
    g_voice.has_tx = (pthread_create(&g_voice.tx_th, NULL, spfl_voice_tx_thread, &g_voice) == 0);
    g_voice.has_rx = (pthread_create(&g_voice.rx_th, NULL, spfl_voice_rx_thread, &g_voice) == 0);
}

#endif /* SPFL_VOICE_PS5_H */
