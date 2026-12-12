#ifndef SPFL_IME_PS5_H
#define SPFL_IME_PS5_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

typedef struct SpflImeDialogParam {
    int32_t user_id, type;
    uint64_t languages;
    int32_t enter_label, input_method;
    void *filter;
    uint32_t option, max_text_length;
    uint16_t *text;
    float x, y;
    int32_t horizontal, vertical;
    const uint16_t *placeholder, *title;
    int8_t reserved[16];
} SpflImeDialogParam;
_Static_assert(sizeof(SpflImeDialogParam) == 96, "SceImeDialogParam must be 96 bytes");

typedef struct SpflImeDialogResult {
    int32_t end_status;
    int8_t reserved[12];
} SpflImeDialogResult;

enum {
    SPFL_IME_MODULE        = 0x0096,
    SPFL_IME_RUNNING       = 1,
    SPFL_IME_FINISHED      = 2,
    SPFL_IME_END_OK        = 0,
    SPFL_IME_CENTER        = 1,
    SPFL_IME_BOTTOM        = 2,
    SPFL_IME_PAD_TOUCHPAD  = 0x100000u,
    SPFL_IME_TEXT_CAP      = 256
};

extern int sceSysmoduleLoadModule(uint16_t id);
extern int sceSysmoduleGetModuleHandleInternal(uint32_t id, int32_t *handle);
extern int sceKernelDlsym(int32_t handle, const char *symbol, void **address);
extern int sceUserServiceGetInitialUser(int32_t *user);

typedef struct SpflImeState {
    int looked;
    int32_t handle;
    int (*init)(const SpflImeDialogParam *, const void *);
    int (*get_status)(void);
    int (*get_result)(SpflImeDialogResult *);
    int (*abort_fn)(void);
    int (*term)(void);
    int (*common_init)(void);
    int open;
    uint32_t taken;
    uint16_t text[SPFL_IME_TEXT_CAP];
    uint32_t length;
    uint32_t typed;
} SpflImeState;

static void *spfl_ime_sym(int32_t h, const char *name)
{
    void *addr = NULL;
    return sceKernelDlsym(h, name, &addr) == 0 ? addr : NULL;
}

static int spfl_ime_resolve(SpflImeState *s)
{
    if (s->looked) return s->init && s->get_status && s->get_result && s->term;
    s->looked = 1;
    s->handle = -1;
    (void)sceSysmoduleLoadModule(SPFL_IME_MODULE);
    if (sceSysmoduleGetModuleHandleInternal(SPFL_IME_MODULE, &s->handle) || s->handle < 0)
        (void)sceSysmoduleGetModuleHandleInternal(0x80000000u | SPFL_IME_MODULE, &s->handle);
    if (s->handle >= 0) {
        s->init        = (int (*)(const SpflImeDialogParam *, const void *))(uintptr_t)spfl_ime_sym(s->handle, "sceImeDialogInit");
        s->get_status  = (int (*)(void))(uintptr_t)spfl_ime_sym(s->handle, "sceImeDialogGetStatus");
        s->get_result  = (int (*)(SpflImeDialogResult *))(uintptr_t)spfl_ime_sym(s->handle, "sceImeDialogGetResult");
        s->abort_fn    = (int (*)(void))(uintptr_t)spfl_ime_sym(s->handle, "sceImeDialogAbort");
        s->term        = (int (*)(void))(uintptr_t)spfl_ime_sym(s->handle, "sceImeDialogTerm");
        s->common_init = (int (*)(void))(uintptr_t)spfl_ime_sym(s->handle, "sceCommonDialogInitialize");
    }
    return s->init && s->get_status && s->get_result && s->term;
}

static uint32_t spfl_ime_poll(SpflImeState *s, uint32_t held, uint32_t pressed,
                              uint32_t released, unsigned fingers)
{
    (void)fingers;
    uint32_t hidden = s->taken;
    if ((released & SPFL_IME_PAD_TOUCHPAD) || !(held & SPFL_IME_PAD_TOUCHPAD))
        s->taken = 0;

    if (s->open) {
        int st = s->get_status ? s->get_status() : -1;
        if (st == SPFL_IME_RUNNING) return hidden;
        SpflImeDialogResult res = { 0 };
        int rc = (st == SPFL_IME_FINISHED && s->get_result) ? s->get_result(&res) : -1;
        if (s->term) (void)s->term();
        s->open = 0;
        if (st == SPFL_IME_FINISHED && rc >= 0 && res.end_status == SPFL_IME_END_OK) {
            uint32_t len = 0;
            while (len < SPFL_IME_TEXT_CAP - 1 && s->text[len]) len++;
            s->length = len;
            s->typed = 0;
        }
        return hidden;
    }

    if (pressed & SPFL_IME_PAD_TOUCHPAD) {
        s->taken = SPFL_IME_PAD_TOUCHPAD;
        hidden |= SPFL_IME_PAD_TOUCHPAD;
        if (spfl_ime_resolve(s)) {
            if (s->common_init) (void)s->common_init();
            memset(s->text, 0, sizeof(s->text));
            s->length = s->typed = 0;
            static const uint16_t title[] = u"SP FL 27 Keyboard";
            SpflImeDialogParam param;
            memset(&param, 0, sizeof(param));
            param.user_id = -1;
            (void)sceUserServiceGetInitialUser(&param.user_id);
            param.max_text_length = SPFL_IME_TEXT_CAP - 1;
            param.text = s->text;
            param.x = 960.0f;
            param.y = 1040.0f;
            param.horizontal = SPFL_IME_CENTER;
            param.vertical = SPFL_IME_BOTTOM;
            param.title = title;
            if (s->init(&param, NULL) == 0) s->open = 1;
        }
    }
    return hidden;
}

static inline void spfl_ime_close(SpflImeState *s)
{
    if (!s->open) return;
    if (s->get_status && s->get_status() == SPFL_IME_RUNNING && s->abort_fn) {
        struct timespec tick = { 0, 16000000 };
        (void)s->abort_fn();
        for (int i = 0; i < 60 && s->get_status() == SPFL_IME_RUNNING; i++)
            nanosleep(&tick, NULL);
    }
    if (s->term) (void)s->term();
    s->open = 0;
}

/* Map common ASCII characters to Windows Virtual-Key code + shift flag so
 * games reading DirectInput/WM_KEYDOWN (like PES 2021 / FL 2027) receive real
 * physical-style keystrokes, with WM_CHAR fallback for other Unicode chars. */
static inline int spfl_ime_char_to_vk(uint16_t ch, uint32_t *vk_out, int *shift_out)
{
    *shift_out = 0;
    if (ch >= 'a' && ch <= 'z') { *vk_out = (uint32_t)('A' + (ch - 'a')); return 1; }
    if (ch >= 'A' && ch <= 'Z') { *vk_out = (uint32_t)ch; *shift_out = 1; return 1; }
    if (ch >= '0' && ch <= '9') { *vk_out = (uint32_t)ch; return 1; }
    switch (ch) {
    case ' ':  *vk_out = 0x20; return 1;
    case '-':  *vk_out = 0xBD; return 1;
    case '_':  *vk_out = 0xBD; *shift_out = 1; return 1;
    case '=':  *vk_out = 0xBB; return 1;
    case '+':  *vk_out = 0xBB; *shift_out = 1; return 1;
    case '.':  *vk_out = 0xBE; return 1;
    case ',':  *vk_out = 0xBC; return 1;
    case '/':  *vk_out = 0xBF; return 1;
    case '!':  *vk_out = '1';  *shift_out = 1; return 1;
    case '@':  *vk_out = '2';  *shift_out = 1; return 1;
    case '#':  *vk_out = '3';  *shift_out = 1; return 1;
    case '$':  *vk_out = '4';  *shift_out = 1; return 1;
    case '%':  *vk_out = '5';  *shift_out = 1; return 1;
    case '&':  *vk_out = '7';  *shift_out = 1; return 1;
    case '*':  *vk_out = '8';  *shift_out = 1; return 1;
    default:   return 0;
    }
}

#endif /* SPFL_IME_PS5_H */
