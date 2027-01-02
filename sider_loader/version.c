/*
 * SP FL 27 PS5 — In-Process Sider Loader + DualSense Sider Bridge (version.dll proxy)
 *
 * 1. Waits in a background thread until FL_2027.exe creates its window
 *    (matching sider.exe's WH_CBT timing on Windows, AFTER dinput8.dll
 *    has already initialized and hooked), then loads SiderAddons\sider.dll.
 * 2. Lets players control the Sider overlay directly from DualSense without
 *    a USB keyboard:
 *      - L3 + R3          : Toggle Sider overlay (Space)
 *      - While open:
 *          R1 / L1        : Next / Previous module (1 / ~)
 *          D-Pad R / L    : PageDown / PageUp (browse stadiums, kits, etc.)
 *          D-Pad Up / Dn  : Up / Down
 *          R2 / L2        : + / - (Camera Zoom/Height/Angle, hold to repeat)
 *          Triangle (Y)   : 9 (Camera prev property / Stadium Manual-Auto)
 *          Circle (B)     : 0 (Camera next property / Reload maps)
 *          Square (X)     : 8 (Camera restore default / Use favorite)
 *          Cross (A)      : 7 (Set favorite / Away kit)
 *          Right Stick    : Up=3 (Time), Right=4 (Weather), Down=5 (Effects), Left=6 (Home kit / Season)
 *          L3 (tap)       : 2 (Kit Editor toggle)
 *          R3 (tap)       : F3 (Search stadiums/balls; use Touchpad for PS5 keyboard)
 *          OPTIONS (Start): Enter (Confirm search)
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <dwrite.h>
#include "spfl_hud.h"
#include <wchar.h>

static HMODULE g_real_version = NULL;

static void ensure_real_version(void)
{
    if (!g_real_version)
        g_real_version = LoadLibraryW(L"C:\\windows\\system32\\version_real.dll");
}

static FARPROC get_real(const char *name)
{
    ensure_real_version();
    return g_real_version ? GetProcAddress(g_real_version, name) : NULL;
}

#define FWD_6(ret, name, t1, t2, t3, t4, t5, t6) \
    ret WINAPI proxy_##name(t1 a1, t2 a2, t3 a3, t4 a4, t5 a5, t6 a6) { \
        typedef ret (WINAPI *fn_t)(t1, t2, t3, t4, t5, t6); \
        fn_t fn = (fn_t)get_real(#name); \
        return fn ? fn(a1, a2, a3, a4, a5, a6) : (ret)0; \
    }

#define FWD_5(ret, name, t1, t2, t3, t4, t5) \
    ret WINAPI proxy_##name(t1 a1, t2 a2, t3 a3, t4 a4, t5 a5) { \
        typedef ret (WINAPI *fn_t)(t1, t2, t3, t4, t5); \
        fn_t fn = (fn_t)get_real(#name); \
        return fn ? fn(a1, a2, a3, a4, a5) : (ret)0; \
    }

#define FWD_4(ret, name, t1, t2, t3, t4) \
    ret WINAPI proxy_##name(t1 a1, t2 a2, t3 a3, t4 a4) { \
        typedef ret (WINAPI *fn_t)(t1, t2, t3, t4); \
        fn_t fn = (fn_t)get_real(#name); \
        return fn ? fn(a1, a2, a3, a4) : (ret)0; \
    }

#define FWD_3(ret, name, t1, t2, t3) \
    ret WINAPI proxy_##name(t1 a1, t2 a2, t3 a3) { \
        typedef ret (WINAPI *fn_t)(t1, t2, t3); \
        fn_t fn = (fn_t)get_real(#name); \
        return fn ? fn(a1, a2, a3) : (ret)0; \
    }

#define FWD_2(ret, name, t1, t2) \
    ret WINAPI proxy_##name(t1 a1, t2 a2) { \
        typedef ret (WINAPI *fn_t)(t1, t2); \
        fn_t fn = (fn_t)get_real(#name); \
        return fn ? fn(a1, a2) : (ret)0; \
    }

#define FWD_8(ret, name, t1, t2, t3, t4, t5, t6, t7, t8) \
    ret WINAPI proxy_##name(t1 a1, t2 a2, t3 a3, t4 a4, t5 a5, t6 a6, t7 a7, t8 a8) { \
        typedef ret (WINAPI *fn_t)(t1, t2, t3, t4, t5, t6, t7, t8); \
        fn_t fn = (fn_t)get_real(#name); \
        return fn ? fn(a1, a2, a3, a4, a5, a6, a7, a8) : (ret)0; \
    }

FWD_4(BOOL,  GetFileVersionInfoA,      LPCSTR, DWORD, DWORD, LPVOID)
FWD_5(BOOL,  GetFileVersionInfoExA,    DWORD, LPCSTR, DWORD, DWORD, LPVOID)
FWD_5(BOOL,  GetFileVersionInfoExW,    DWORD, LPCWSTR, DWORD, DWORD, LPVOID)
FWD_2(DWORD, GetFileVersionInfoSizeA,  LPCSTR, LPDWORD)
FWD_3(DWORD, GetFileVersionInfoSizeExA,DWORD, LPCSTR, LPDWORD)
FWD_3(DWORD, GetFileVersionInfoSizeExW,DWORD, LPCWSTR, LPDWORD)
FWD_2(DWORD, GetFileVersionInfoSizeW,  LPCWSTR, LPDWORD)
FWD_4(BOOL,  GetFileVersionInfoW,      LPCWSTR, DWORD, DWORD, LPVOID)
FWD_8(DWORD, VerFindFileA,             DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT)
FWD_8(DWORD, VerFindFileW,             DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT)
FWD_8(DWORD, VerInstallFileA,          DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT)
FWD_8(DWORD, VerInstallFileW,          DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT)
FWD_3(DWORD, VerLanguageNameA,         DWORD, LPSTR, DWORD)
FWD_3(DWORD, VerLanguageNameW,         DWORD, LPWSTR, DWORD)
FWD_4(BOOL,  VerQueryValueA,           LPCVOID, LPCSTR, LPVOID *, PUINT)
FWD_4(BOOL,  VerQueryValueW,           LPCVOID, LPCWSTR, LPVOID *, PUINT)

/* Minimal XInput structs to avoid extra DLL imports */
typedef struct {
    WORD  wButtons;
    BYTE  bLeftTrigger;
    BYTE  bRightTrigger;
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
} MY_XINPUT_GAMEPAD;

typedef struct {
    DWORD dwPacketNumber;
    MY_XINPUT_GAMEPAD Gamepad;
} MY_XINPUT_STATE;

typedef DWORD (WINAPI *PFN_XInputGetState)(DWORD, MY_XINPUT_STATE *);

#define BTN_DPAD_UP    0x0001
#define BTN_DPAD_DOWN  0x0002
#define BTN_DPAD_LEFT  0x0004
#define BTN_DPAD_RIGHT 0x0008
#define BTN_START      0x0010
#define BTN_BACK       0x0020
#define BTN_L3         0x0040
#define BTN_R3         0x0080
#define BTN_LB         0x0100
#define BTN_RB         0x0200
#define BTN_A          0x1000
#define BTN_B          0x2000
#define BTN_X          0x4000
#define BTN_Y          0x8000

static WCHAR g_sider_path[MAX_PATH];

/* ---- Built-in PESBUL 2021 DNS Redirect Hook (for eFootball PES 2021 on PS5) ----
 * Mirrors PESBUL_2021_Server_Connector.bat's hosts entries in-process without needing
 * a writable PS5 /etc/hosts. Active only when SPFL_PESBUL_PES21=1. */
static char  g_pesbul_ip_a[64] = "151.247.209.104";
static WCHAR g_pesbul_ip_w[64] = L"151.247.209.104";
static int   g_pesbul_enabled  = 0;

typedef int (WSAAPI *PFN_getaddrinfo)(PCSTR, PCSTR, const ADDRINFOA *, PADDRINFOA *);
typedef int (WSAAPI *PFN_GetAddrInfoW)(PCWSTR, PCWSTR, const ADDRINFOW *, PADDRINFOW *);
typedef struct hostent *(WSAAPI *PFN_gethostbyname)(const char *);
typedef int (WSAAPI *PFN_connect)(SOCKET, const struct sockaddr *, int);

static PFN_getaddrinfo   g_real_getaddrinfo   = NULL;
static PFN_GetAddrInfoW  g_real_GetAddrInfoW  = NULL;
static PFN_gethostbyname g_real_gethostbyname = NULL;
static PFN_connect       g_real_connect       = NULL;
static int               g_voice_room_hook    = 0;

static int pesbul_is_konami_host_a(const char *host)
{
    if (!host || !host[0]) return 0;
    size_t len = strlen(host);
    /* Match konami.net or any *.konami.net subdomain */
    if (len == 10 && _stricmp(host, "konami.net") == 0) return 1;
    if (len > 11 && _stricmp(host + len - 11, ".konami.net") == 0) return 1;
    return 0;
}

static int pesbul_is_konami_host_w(const WCHAR *host)
{
    if (!host || !host[0]) return 0;
    size_t len = wcslen(host);
    if (len == 10 && _wcsicmp(host, L"konami.net") == 0) return 1;
    if (len > 11 && _wcsicmp(host + len - 11, L".konami.net") == 0) return 1;
    return 0;
}

static int WSAAPI hook_getaddrinfo(PCSTR node, PCSTR svc, const ADDRINFOA *hints, PADDRINFOA *res)
{
    if (g_pesbul_enabled && pesbul_is_konami_host_a(node)) node = g_pesbul_ip_a;
    return g_real_getaddrinfo ? g_real_getaddrinfo(node, svc, hints, res) : WSAHOST_NOT_FOUND;
}

static int WSAAPI hook_GetAddrInfoW(PCWSTR node, PCWSTR svc, const ADDRINFOW *hints, PADDRINFOW *res)
{
    if (g_pesbul_enabled && pesbul_is_konami_host_w(node)) node = g_pesbul_ip_w;
    return g_real_GetAddrInfoW ? g_real_GetAddrInfoW(node, svc, hints, res) : WSAHOST_NOT_FOUND;
}

static struct hostent *WSAAPI hook_gethostbyname(const char *name)
{
    if (g_pesbul_enabled && pesbul_is_konami_host_a(name)) name = g_pesbul_ip_a;
    return g_real_gethostbyname ? g_real_gethostbyname(name) : NULL;
}

static int WSAAPI hook_connect(SOCKET s, const struct sockaddr *name, int namelen)
{
    if (g_voice_room_hook && name && name->sa_family == AF_INET) {
        unsigned short port = ntohs(((const struct sockaddr_in *)name)->sin_port);
        if (port == 5001 || port == 10001) {
            spfl_hud_voice_shm_t *vp = hud_ensure_voice_shm();
            if (vp && vp->enabled && vp->voice_mode == 2) vp->room_active = 1u;
        }
    }
    return g_real_connect ? g_real_connect(s, name, namelen) : SOCKET_ERROR;
}

static void pesbul_patch_iat_module(HMODULE mod)
{
    if (!mod) return;
    BYTE *base = (BYTE *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return;

    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva);
    for (; imp->Name; imp++) {
        const char *dll = (const char *)(base + imp->Name);
        if (_stricmp(dll, "ws2_32.dll") != 0 && _stricmp(dll, "wsock32.dll") != 0) continue;
        IMAGE_THUNK_DATA *orig = (IMAGE_THUNK_DATA *)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        IMAGE_THUNK_DATA *iat  = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; orig->u1.AddressOfData; orig++, iat++) {
            void *replacement = NULL;
            if (!IMAGE_SNAP_BY_ORDINAL(orig->u1.Ordinal)) {
                IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + orig->u1.AddressOfData);
                const char *fn = (const char *)ibn->Name;
                if (g_pesbul_enabled && strcmp(fn, "getaddrinfo") == 0)        replacement = (void *)hook_getaddrinfo;
                else if (g_pesbul_enabled && strcmp(fn, "GetAddrInfoW") == 0)  replacement = (void *)hook_GetAddrInfoW;
                else if (g_pesbul_enabled && strcmp(fn, "gethostbyname") == 0) replacement = (void *)hook_gethostbyname;
                else if (g_voice_room_hook && strcmp(fn, "connect") == 0)      replacement = (void *)hook_connect;
            } else {
                WORD ord = (WORD)IMAGE_ORDINAL(orig->u1.Ordinal);
                if (g_pesbul_enabled && ord == 52)      replacement = (void *)hook_gethostbyname;
                else if (g_voice_room_hook && ord == 4) replacement = (void *)hook_connect;
            }
            if (replacement && (void *)iat->u1.Function != replacement) {
                DWORD old_prot = 0;
                if (VirtualProtect(&iat->u1.Function, sizeof(void *), PAGE_READWRITE, &old_prot)) {
                    iat->u1.Function = (ULONG_PTR)replacement;
                    VirtualProtect(&iat->u1.Function, sizeof(void *), old_prot, &old_prot);
                }
            }
        }
    }
}

static void pesbul_install_dns_hooks(int is_pes21)
{
    char env[16] = {0}, vc[16] = {0};
    int want_dns   = (is_pes21 && GetEnvironmentVariableA("SPFL_PESBUL_PES21", env, sizeof(env)) > 0 && env[0] == '1');
    int want_vroom = (GetEnvironmentVariableA("SPFL_VOICE_CHAT", vc, sizeof(vc)) > 0 && vc[0] == '2');
    if (!want_dns && !want_vroom) return;

    if (want_dns) {
        char ip[64] = {0};
        if (GetEnvironmentVariableA("SPFL_PESBUL_IP", ip, sizeof(ip)) > 0 && ip[0]) {
            lstrcpynA(g_pesbul_ip_a, ip, (int)sizeof(g_pesbul_ip_a));
            for (int i = 0; i < 63 && g_pesbul_ip_a[i]; i++) {
                g_pesbul_ip_w[i] = (WCHAR)(unsigned char)g_pesbul_ip_a[i];
                g_pesbul_ip_w[i + 1] = 0;
            }
        }
        g_pesbul_enabled = 1;
    }
    if (want_vroom) g_voice_room_hook = 1;

    HMODULE ws2 = LoadLibraryW(L"ws2_32.dll");
    if (ws2) {
        if (!g_real_getaddrinfo)   g_real_getaddrinfo   = (PFN_getaddrinfo)GetProcAddress(ws2, "getaddrinfo");
        if (!g_real_GetAddrInfoW)  g_real_GetAddrInfoW  = (PFN_GetAddrInfoW)GetProcAddress(ws2, "GetAddrInfoW");
        if (!g_real_gethostbyname) g_real_gethostbyname = (PFN_gethostbyname)GetProcAddress(ws2, "gethostbyname");
        if (!g_real_connect)       g_real_connect       = (PFN_connect)GetProcAddress(ws2, "connect");
    }
    pesbul_patch_iat_module(GetModuleHandleW(NULL));
    if (want_dns) {
        pesbul_patch_iat_module(GetModuleHandleW(L"winhttp.dll"));
        pesbul_patch_iat_module(GetModuleHandleW(L"wininet.dll"));
    }
}

/* ---- Live Sider Overlay Prompt Translator (Keyboard -> PS5 DualSense) ---- */
typedef HRESULT (WINAPI *PFN_DWriteCreateFactory)(DWRITE_FACTORY_TYPE, REFIID, IUnknown **);
typedef HRESULT (STDMETHODCALLTYPE *PFN_CreateTextLayout)(
    IDWriteFactory *, const WCHAR *, UINT32, IDWriteTextFormat *, FLOAT, FLOAT, IDWriteTextLayout **);

static PFN_DWriteCreateFactory g_real_DWriteCreateFactory = NULL;
static PFN_CreateTextLayout    g_real_CreateTextLayout    = NULL;
static volatile LONG           g_in_search_ui             = 0;

static int wcs_match_ci(const WCHAR *s, UINT32 rem, const WCHAR *tok, UINT32 tok_len)
{
    if (rem < tok_len) return 0;
    for (UINT32 i = 0; i < tok_len; i++) {
        WCHAR a = s[i], b = tok[i];
        if (a >= L'A' && a <= L'Z') a = (WCHAR)(a + 32);
        if (b >= L'A' && b <= L'Z') b = (WCHAR)(b + 32);
        if (a != b) return 0;
    }
    return 1;
}

static UINT32 translate_sider_prompts(const WCHAR *src, UINT32 src_len, WCHAR *dst, UINT32 dst_cap)
{
    static const struct { const WCHAR *from; UINT32 flen; const WCHAR *to; UINT32 tlen; } map[] = {
        { L"[PageUp]",   8, L"[D\x25C4]",  4 },  /* [D◄] */
        { L"[PageDn]",   8, L"[D\x25BA]",  4 },  /* [D►] */
        { L"[PageDown]",10, L"[D\x25BA]",  4 },  /* [D►] */
        { L"[Space]",    7, L"[L3+R3]",    7 },
        { L"[Enter]",    7, L"[OPT]",      5 },
        { L"[DEL]",      5, L"[D\x25BC]",  4 },  /* [D▼] */
        { L"[F3]",       4, L"[R3]",       4 },
        { L"[0]",        3, L"[\x25CF]",   3 },  /* [●] Circle */
        { L"[9]",        3, L"[\x25B2]",   3 },  /* [▲] Triangle */
        { L"[8]",        3, L"[\x25A0]",   3 },  /* [■] Square */
        { L"[7]",        3, L"[\x00D7]",   3 },  /* [×] Cross */
        { L"[6]",        3, L"[R\x25C4]",  4 },  /* [R◄] */
        { L"[5]",        3, L"[R\x25BC]",  4 },  /* [R▼] */
        { L"[4]",        3, L"[R\x25BA]",  4 },  /* [R►] */
        { L"[3]",        3, L"[R\x25B2]",  4 },  /* [R▲] */
        { L"[2]",        3, L"[L3]",       4 },
        { L"[1]",        3, L"[R1]",       4 },
        { L"[~]",        3, L"[L1]",       4 },
        { L"[-]",        3, L"[L2]",       4 },
        { L"[+]",        3, L"[R2]",       4 },
    };
    UINT32 i = 0, o = 0;
    while (i < src_len && o + 1 < dst_cap) {
        if (src[i] == L'[') {
            int matched = 0;
            for (UINT32 k = 0; k < (UINT32)(sizeof(map) / sizeof(map[0])); k++) {
                if (wcs_match_ci(src + i, src_len - i, map[k].from, map[k].flen)) {
                    if (o + map[k].tlen < dst_cap) {
                        wmemcpy(dst + o, map[k].to, map[k].tlen);
                        o += map[k].tlen;
                    }
                    i += map[k].flen;
                    matched = 1;
                    break;
                }
            }
            if (matched) continue;
        }
        dst[o++] = src[i++];
    }
    dst[o] = 0;
    return o;
}

static HRESULT STDMETHODCALLTYPE hook_CreateTextLayout(
    IDWriteFactory *This, const WCHAR *string, UINT32 len,
    IDWriteTextFormat *format, FLOAT max_w, FLOAT max_h, IDWriteTextLayout **layout)
{
    if (string && len > 0 && len < 4096) {
        int has_bracket = 0;
        int is_searching = 0;
        for (UINT32 i = 0; i < len; i++) {
            if (string[i] == L'[') has_bracket = 1;
            if (!is_searching && string[i] == L'S' &&
                wcs_match_ci(string + i, len - i, L"Searching for:", 14)) {
                is_searching = 1;
            }
        }
        /* Sider renders the whole overlay text in one layout call; track search mode live. */
        if (has_bracket || is_searching) {
            InterlockedExchange(&g_in_search_ui, is_searching ? 1 : 0);
        }
        if (has_bracket || wcs_match_ci(string, len, L"sider ", 6)) {
            WCHAR buf[8192];
            UINT32 new_len = has_bracket ? translate_sider_prompts(string, len, buf, 7900)
                                         : (len < 7900 ? (wmemcpy(buf, string, len), len) : 7900);
            if (wcs_match_ci(string, len, L"sider ", 6)) {
                static const WCHAR legend[] =
                    L"\nPS5: [L1/R1] Module  \x2022  [D\x25C4/\x25BA / L-Stick] Prev/Next  \x2022  [L2/R2] -/+  \x2022  [L3+R3] Close";
                UINT32 llen = (UINT32)(sizeof(legend) / sizeof(legend[0]) - 1);
                if (new_len + llen < 8190) {
                    wmemcpy(buf + new_len, legend, llen);
                    new_len += llen;
                }
            }
            buf[new_len] = 0;
            return g_real_CreateTextLayout(This, buf, new_len, format, max_w, max_h, layout);
        }
    }
    return g_real_CreateTextLayout(This, string, len, format, max_w, max_h, layout);
}

static HRESULT WINAPI hook_DWriteCreateFactory(
    DWRITE_FACTORY_TYPE type, REFIID iid, IUnknown **factory)
{
    HRESULT hr = g_real_DWriteCreateFactory ? g_real_DWriteCreateFactory(type, iid, factory) : E_FAIL;
    if (SUCCEEDED(hr) && factory && *factory && !g_real_CreateTextLayout) {
        IDWriteFactory *f = (IDWriteFactory *)(*factory);
        if (f->lpVtbl && f->lpVtbl->CreateTextLayout &&
            f->lpVtbl->CreateTextLayout != hook_CreateTextLayout) {
            DWORD oldp = 0;
            void **slot = (void **)&f->lpVtbl->CreateTextLayout;
            if (VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &oldp)) {
                g_real_CreateTextLayout = f->lpVtbl->CreateTextLayout;
                *slot = (void *)hook_CreateTextLayout;
                VirtualProtect(slot, sizeof(void *), oldp, &oldp);
            }
        }
    }
    return hr;
}

static void hook_sider_dwrite(HMODULE sider)
{
    BYTE *base = (BYTE *)sider;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return;
    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva);
    for (; imp->Name; imp++) {
        const char *dll = (const char *)(base + imp->Name);
        if (_stricmp(dll, "DWrite.dll") != 0) continue;
        IMAGE_THUNK_DATA *orig = (IMAGE_THUNK_DATA *)(base + imp->OriginalFirstThunk);
        IMAGE_THUNK_DATA *iat  = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; orig->u1.AddressOfData; orig++, iat++) {
            if (IMAGE_SNAP_BY_ORDINAL(orig->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + orig->u1.AddressOfData);
            if (strcmp((const char *)ibn->Name, "DWriteCreateFactory") == 0) {
                DWORD oldp = 0;
                if (VirtualProtect(&iat->u1.Function, sizeof(void *), PAGE_READWRITE, &oldp)) {
                    g_real_DWriteCreateFactory = (PFN_DWriteCreateFactory)(ULONG_PTR)iat->u1.Function;
                    iat->u1.Function = (ULONG_PTR)hook_DWriteCreateFactory;
                    VirtualProtect(&iat->u1.Function, sizeof(void *), oldp, &oldp);
                }
                return;
            }
        }
    }
}

/* ---- Block Game XInput While Sider Overlay Is Open (14-byte inline hook) ---- */
static volatile LONG      g_overlay_open        = 0;
static PFN_XInputGetState g_real_XInputGetState = NULL;

static DWORD WINAPI hook_XInputGetState(DWORD dwUserIndex, MY_XINPUT_STATE *pState)
{
    DWORD r = g_real_XInputGetState ? g_real_XInputGetState(dwUserIndex, pState) : ERROR_DEVICE_NOT_CONNECTED;
    if (r == 0 && pState && InterlockedCompareExchange(&g_overlay_open, 0, 0) != 0) {
        ZeroMemory(&pState->Gamepad, sizeof(pState->Gamepad));
    }
    return r;
}

static int install_xinput_inline_hook(HMODULE mod)
{
    if (!mod) return 0;
    BYTE *fn = (BYTE *)GetProcAddress(mod, "XInputGetState");
    if (!fn) return 0;
    /* Match Wine's exact 14-byte hotpatch prologue (zero RIP-relative instructions):
     * 48 8d a4 24 00 00 00 00  lea 0(%rsp), %rsp
     * 56                       push %rsi
     * 53                       push %rbx
     * 48 83 ec 38              sub $0x38, %rsp */
    static const BYTE sig[14] = {
        0x48, 0x8d, 0xa4, 0x24, 0x00, 0x00, 0x00, 0x00,
        0x56, 0x53, 0x48, 0x83, 0xec, 0x38
    };
    if (memcmp(fn, sig, 14) != 0) return 0;

    BYTE *tramp = (BYTE *)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return 0;

    /* Trampoline: 14 copied prologue bytes + jmp [rip+0] back to fn+14 */
    memcpy(tramp, fn, 14);
    tramp[14] = 0xFF; tramp[15] = 0x25;
    tramp[16] = 0x00; tramp[17] = 0x00; tramp[18] = 0x00; tramp[19] = 0x00;
    ULONG_PTR ret_addr = (ULONG_PTR)(fn + 14);
    memcpy(tramp + 20, &ret_addr, 8);
    FlushInstructionCache(GetCurrentProcess(), tramp, 28);

    if (!g_real_XInputGetState)
        g_real_XInputGetState = (PFN_XInputGetState)(void *)tramp;

    /* Overwrite fn[0..13] with jmp [rip+0] -> hook_XInputGetState */
    DWORD oldp = 0;
    if (VirtualProtect(fn, 14, PAGE_EXECUTE_READWRITE, &oldp)) {
        BYTE jmp[14];
        jmp[0] = 0xFF; jmp[1] = 0x25;
        jmp[2] = 0x00; jmp[3] = 0x00; jmp[4] = 0x00; jmp[5] = 0x00;
        ULONG_PTR dst = (ULONG_PTR)(void *)hook_XInputGetState;
        memcpy(jmp + 6, &dst, 8);
        memcpy(fn, jmp, 14);
        FlushInstructionCache(GetCurrentProcess(), fn, 14);
        VirtualProtect(fn, 14, oldp, &oldp);
        return 1;
    }
    return 0;
}

static void hook_game_xinput(void)
{
    /* Hook xinput1_3 & xinput1_4 (used by FL_2027.exe), but leave xinput9_1_0.dll
     * unhooked so sider.dll keeps its own native Gamepad support (e.g. camera.lua RS)! */
    install_xinput_inline_hook(GetModuleHandleW(L"xinput1_3.dll"));
    install_xinput_inline_hook(GetModuleHandleW(L"xinput1_4.dll"));
}

static BOOL CALLBACK find_own_window(HWND hwnd, LPARAM lparam)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(hwnd)) {
        *(BOOL *)lparam = TRUE;
        return FALSE;
    }
    return TRUE;
}

static void send_vkey(WORD vk)
{
    INPUT in[2];
    WORD scan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    if (vk == VK_OEM_3)     scan = 0x29; /* US grave/tilde (~) regardless of host keyboard layout */
    if (vk == VK_OEM_MINUS) scan = 0x0C;
    if (vk == VK_OEM_PLUS)  scan = 0x0D;
    DWORD ext = (vk == VK_PRIOR || vk == VK_NEXT || vk == VK_DELETE ||
                 vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT)
                ? KEYEVENTF_EXTENDEDKEY : 0;
    ZeroMemory(in, sizeof(in));
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = vk;
    in[0].ki.wScan = scan;
    in[0].ki.dwFlags = ext;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = vk;
    in[1].ki.wScan = scan;
    in[1].ki.dwFlags = ext | KEYEVENTF_KEYUP;
    SendInput(1, &in[0], sizeof(INPUT));
    Sleep(38);
    SendInput(1, &in[1], sizeof(INPUT));
}

static DWORD WINAPI sider_loader_thread(LPVOID unused)
{
    (void)unused;
    /* Wait until the game creates its window (after DllMain / dinput8.dll init). */
    for (int i = 0; i < 600; i++) {
        BOOL found = FALSE;
        EnumWindows(find_own_window, (LPARAM)&found);
        if (found) break;
        Sleep(200);
    }

    if (g_pesbul_enabled || g_voice_room_hook) {
        pesbul_patch_iat_module(GetModuleHandleW(NULL));
        if (g_pesbul_enabled) {
            pesbul_patch_iat_module(GetModuleHandleW(L"winhttp.dll"));
            pesbul_patch_iat_module(GetModuleHandleW(L"wininet.dll"));
        }
    }

    /* Install luxury Glassmorphism FPS + Online Ping HUD if SPFL_FPS_HUD=1 */
    spfl_install_hud_hook();

    /* Only load sider.dll if SPFL_LOAD_SIDER is not explicitly "0" */
    {
        char ls[16] = {0};
        if (GetEnvironmentVariableA("SPFL_LOAD_SIDER", ls, sizeof(ls)) > 0 && ls[0] == '0')
            return 0;
    }

    HMODULE sider = LoadLibraryW(g_sider_path);
    if (!sider) return 0;
    hook_sider_dwrite(sider);
    hook_game_xinput();

    /* Poll DualSense via XInput to toggle & navigate Sider overlay without a keyboard. */
    PFN_XInputGetState pXInputGetState = g_real_XInputGetState;
    BOOL overlay_open = FALSE;
    WORD prev_btns = 0;
    BOOL prev_combo = FALSE;
    BOOL combo_used = FALSE;
    BOOL prev_l2 = FALSE, prev_r2 = FALSE;
    BOOL prev_dl = FALSE, prev_dr = FALSE;
    BOOL prev_rs_u = FALSE, prev_rs_d = FALSE, prev_rs_l = FALSE, prev_rs_r = FALSE;
    DWORD l2_next_ms = 0, r2_next_ms = 0;
    DWORD dl_next_ms = 0, dr_next_ms = 0;

    for (;;) {
        if (!pXInputGetState) {
            hook_game_xinput();
            pXInputGetState = g_real_XInputGetState;
            if (!pXInputGetState) {
                HMODULE xmod = GetModuleHandleW(L"xinput1_3.dll");
                if (!xmod) xmod = GetModuleHandleW(L"xinput1_4.dll");
                if (xmod) pXInputGetState = (PFN_XInputGetState)GetProcAddress(xmod, "XInputGetState");
            }
            if (!pXInputGetState) {
                Sleep(500);
                continue;
            }
        }

        MY_XINPUT_STATE st;
        ZeroMemory(&st, sizeof(st));
        if (pXInputGetState(0, &st) == 0) {
            WORD cur = st.Gamepad.wButtons;
            WORD edge = (WORD)(cur & ~prev_btns);
            WORD rel  = (WORD)(prev_btns & ~cur);
            BOOL combo = ((cur & (BTN_L3 | BTN_R3)) == (BTN_L3 | BTN_R3));
            BOOL voice_combo = (!overlay_open && !combo && ((cur & (BTN_LB | BTN_R3)) == (BTN_LB | BTN_R3)));
            BOOL mute_combo  = (!overlay_open && !combo && ((cur & (BTN_LB | BTN_L3)) == (BTN_LB | BTN_L3)));
            BOOL hud_combo   = (!overlay_open && !combo && ((cur & (BTN_RB | BTN_R3)) == (BTN_RB | BTN_R3)));
            static BOOL prev_voice_combo = FALSE;
            static BOOL prev_mute_combo  = FALSE;
            static BOOL prev_hud_combo   = FALSE;
            if (voice_combo && !prev_voice_combo) {
                spfl_hud_toggle_voice_room();
                combo_used = TRUE;
            }
            if (mute_combo && !prev_mute_combo) {
                spfl_hud_toggle_soft_mute();
                combo_used = TRUE;
            }
            if (hud_combo && !prev_hud_combo) {
                spfl_hud_cycle_hud();
                combo_used = TRUE;
            }
            if (!overlay_open && !combo && (cur & BTN_LB)) {
                if (edge & BTN_DPAD_UP)   spfl_hud_adjust_voice_vol(+1);
                if (edge & BTN_DPAD_DOWN) spfl_hud_adjust_voice_vol(-1);
            }
            prev_voice_combo = voice_combo;
            prev_mute_combo  = mute_combo;
            prev_hud_combo   = hud_combo;
            BOOL l2 = (st.Gamepad.bLeftTrigger > 120);
            BOOL r2 = (st.Gamepad.bRightTrigger > 120);
            BOOL dl = ((cur & BTN_DPAD_LEFT) != 0)  || (st.Gamepad.sThumbLX < -20000);
            BOOL dr = ((cur & BTN_DPAD_RIGHT) != 0) || (st.Gamepad.sThumbLX >  20000);
            BOOL rs_u = (st.Gamepad.sThumbRY >  20000);
            BOOL rs_d = (st.Gamepad.sThumbRY < -20000);
            BOOL rs_r = (st.Gamepad.sThumbRX >  20000);
            BOOL rs_l = (st.Gamepad.sThumbRX < -20000);
            DWORD now = GetTickCount();

            if (combo && !prev_combo) {
                overlay_open = !overlay_open;
                InterlockedExchange(&g_overlay_open, overlay_open ? 1 : 0);
                if (!overlay_open) InterlockedExchange(&g_in_search_ui, 0);
                combo_used = TRUE;
                send_vkey(VK_SPACE);
            } else if (overlay_open && !combo) {
                BOOL searching = (InterlockedCompareExchange(&g_in_search_ui, 0, 0) != 0);

                if (dr && (!prev_dr || (LONG)(now - dr_next_ms) >= 0)) {
                    send_vkey(VK_NEXT);
                    dr_next_ms = now + (prev_dr ? 110 : 280);
                }
                if (dl && (!prev_dl || (LONG)(now - dl_next_ms) >= 0)) {
                    send_vkey(VK_PRIOR);
                    dl_next_ms = now + (prev_dl ? 110 : 280);
                }

                if (searching) {
                    /* In Sider Search mode: block digit/symbol buttons so PS5 IME keyboard
                     * navigation (X/O/Square/Triangle) never types 7/8/9/0 into the search box.
                     * Press OPTIONS to confirm (Enter), or tap R3 to cancel (Escape). */
                    if (edge & BTN_START) {
                        send_vkey(VK_RETURN);
                        InterlockedExchange(&g_in_search_ui, 0);
                    }
                    if (!combo_used && (rel & BTN_R3)) {
                        send_vkey(VK_ESCAPE);
                        InterlockedExchange(&g_in_search_ui, 0);
                    }
                } else {
                    if (edge & BTN_RB)         send_vkey('1');
                    if (edge & BTN_LB)         send_vkey(VK_OEM_3);
                    if (edge & BTN_Y)          send_vkey('9');
                    if (edge & BTN_X)          send_vkey('8');
                    if (edge & BTN_B)          send_vkey('0');
                    if (edge & BTN_A)          send_vkey('7');
                    if (edge & BTN_DPAD_UP)    send_vkey(VK_UP);
                    if (edge & BTN_DPAD_DOWN)  send_vkey(VK_DELETE);
                    if (edge & BTN_START)      send_vkey(VK_RETURN);

                    /* Right Stick: 3 (Time), 4 (Weather), 5 (Effects), 6 (Home Kit / Season) */
                    if (rs_u && !prev_rs_u)    send_vkey('3');
                    if (rs_r && !prev_rs_r)    send_vkey('4');
                    if (rs_d && !prev_rs_d)    send_vkey('5');
                    if (rs_l && !prev_rs_l)    send_vkey('6');

                    /* L3 tap -> '2' (Kit Editor), R3 tap -> F3 (Search); hook_CreateTextLayout tracks Search state */
                    if (!combo_used && (rel & BTN_L3)) send_vkey('2');
                    if (!combo_used && (rel & BTN_R3)) send_vkey(VK_F3);

                    /* L2 / R2 -> '-' / '+' (VK_OEM_MINUS / VK_OEM_PLUS) with hold-to-repeat
                     * for Sider camera.lua (Zoom, Height, Angle, etc.). */
                    if (r2 && (!prev_r2 || (LONG)(now - r2_next_ms) >= 0)) {
                        send_vkey(VK_OEM_PLUS);
                        r2_next_ms = now + (prev_r2 ? 100 : 280);
                    }
                    if (l2 && (!prev_l2 || (LONG)(now - l2_next_ms) >= 0)) {
                        send_vkey(VK_OEM_MINUS);
                        l2_next_ms = now + (prev_l2 ? 100 : 280);
                    }
                }
            }

            if (!(cur & (BTN_L3 | BTN_R3))) combo_used = FALSE;

            prev_btns = cur;
            prev_combo = combo;
            prev_l2 = l2;
            prev_r2 = r2;
            prev_dl = dl;
            prev_dr = dr;
            prev_rs_u = rs_u;
            prev_rs_d = rs_d;
            prev_rs_l = rs_l;
            prev_rs_r = rs_r;
        }
        Sleep(16);
    }
    return 0;
}

static void schedule_sider_load(void)
{
    WCHAR exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return;

    WCHAR *slash = wcsrchr(exe, L'\\');
    if (!slash) return;
    if (_wcsicmp(slash + 1, L"FL_2027.exe") != 0 &&
        _wcsicmp(slash + 1, L"FL_2027_Online.exe") != 0 &&
        _wcsicmp(slash + 1, L"PES2021.exe") != 0) return;

    size_t dir_len = (size_t)(slash - exe);
    if (dir_len + 24 >= MAX_PATH) return;
    wmemcpy(g_sider_path, exe, dir_len);
    wcscpy(g_sider_path + dir_len, L"\\SiderAddons\\sider.dll");
    if (GetFileAttributesW(g_sider_path) == INVALID_FILE_ATTRIBUTES) {
        wmemcpy(g_sider_path, exe, dir_len);
        wcscpy(g_sider_path + dir_len, L"\\sider\\sider.dll");
    }
    if (GetFileAttributesW(g_sider_path) == INVALID_FILE_ATTRIBUTES) {
        wmemcpy(g_sider_path, exe, dir_len);
        wcscpy(g_sider_path + dir_len, L"\\sider.dll");
    }

    pesbul_install_dns_hooks(_wcsicmp(slash + 1, L"PES2021.exe") == 0);

    char hud_env[16] = {0};
    BOOL want_hud = (GetEnvironmentVariableA("SPFL_FPS_HUD", hud_env, sizeof(hud_env)) > 0 && hud_env[0] >= '1' && hud_env[0] <= '3');
    if (want_hud || g_pesbul_enabled || g_voice_room_hook || GetFileAttributesW(g_sider_path) != INVALID_FILE_ATTRIBUTES) {
        HANDLE h = CreateThread(NULL, 0, sider_loader_thread, NULL, 0, NULL);
        if (h) CloseHandle(h);
    }
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        ensure_real_version();
        schedule_sider_load();
    }
    return TRUE;
}
