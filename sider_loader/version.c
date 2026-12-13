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
#include <windows.h>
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
#define BTN_L3         0x0040
#define BTN_R3         0x0080
#define BTN_LB         0x0100
#define BTN_RB         0x0200
#define BTN_A          0x1000
#define BTN_B          0x2000
#define BTN_X          0x4000
#define BTN_Y          0x8000

static WCHAR g_sider_path[MAX_PATH];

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
    ZeroMemory(in, sizeof(in));
    in[0].type = INPUT_KEYBOARD;
    in[0].ki.wVk = vk;
    in[0].ki.wScan = scan;
    in[1].type = INPUT_KEYBOARD;
    in[1].ki.wVk = vk;
    in[1].ki.wScan = scan;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &in[0], sizeof(INPUT));
    Sleep(35);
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

    HMODULE sider = LoadLibraryW(g_sider_path);
    if (!sider) return 0;

    /* Poll DualSense via XInput to toggle & navigate Sider overlay without a keyboard. */
    PFN_XInputGetState pXInputGetState = NULL;
    BOOL overlay_open = FALSE;
    WORD prev_btns = 0;
    BOOL prev_combo = FALSE;
    BOOL combo_used = FALSE;
    BOOL prev_l2 = FALSE, prev_r2 = FALSE;
    BOOL prev_rs_u = FALSE, prev_rs_d = FALSE, prev_rs_l = FALSE, prev_rs_r = FALSE;
    DWORD l2_next_ms = 0, r2_next_ms = 0;

    for (;;) {
        if (!pXInputGetState) {
            HMODULE xmod = GetModuleHandleW(L"xinput1_3.dll");
            if (!xmod) xmod = GetModuleHandleW(L"xinput1_4.dll");
            if (xmod) pXInputGetState = (PFN_XInputGetState)GetProcAddress(xmod, "XInputGetState");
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
            BOOL l2 = (st.Gamepad.bLeftTrigger > 120);
            BOOL r2 = (st.Gamepad.bRightTrigger > 120);
            BOOL rs_u = (st.Gamepad.sThumbRY >  20000);
            BOOL rs_d = (st.Gamepad.sThumbRY < -20000);
            BOOL rs_r = (st.Gamepad.sThumbRX >  20000);
            BOOL rs_l = (st.Gamepad.sThumbRX < -20000);
            DWORD now = GetTickCount();

            if (combo && !prev_combo) {
                overlay_open = !overlay_open;
                combo_used = TRUE;
                send_vkey(VK_SPACE);
            } else if (overlay_open && !combo) {
                if (edge & BTN_RB)         send_vkey('1');
                if (edge & BTN_LB)         send_vkey(VK_OEM_3);
                if (edge & BTN_DPAD_RIGHT) send_vkey(VK_NEXT);
                if (edge & BTN_DPAD_LEFT)  send_vkey(VK_PRIOR);
                if (edge & BTN_DPAD_UP)    send_vkey(VK_UP);
                if (edge & BTN_DPAD_DOWN)  send_vkey(VK_DOWN);
                if (edge & BTN_Y)          send_vkey('9');
                if (edge & BTN_X)          send_vkey('8');
                if (edge & BTN_B)          send_vkey('0');
                if (edge & BTN_A)          send_vkey('7');
                if (edge & BTN_START)      send_vkey(VK_RETURN);

                /* Right Stick: 3 (Time), 4 (Weather), 5 (Effects), 6 (Home Kit / Season) */
                if (rs_u && !prev_rs_u)    send_vkey('3');
                if (rs_r && !prev_rs_r)    send_vkey('4');
                if (rs_d && !prev_rs_d)    send_vkey('5');
                if (rs_l && !prev_rs_l)    send_vkey('6');

                /* L3 tap -> '2' (Kit Editor), R3 tap -> F3 (Search), only if L3+R3 wasn't used */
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

            if (!(cur & (BTN_L3 | BTN_R3))) combo_used = FALSE;

            prev_btns = cur;
            prev_combo = combo;
            prev_l2 = l2;
            prev_r2 = r2;
            prev_rs_u = rs_u;
            prev_rs_d = rs_d;
            prev_rs_l = rs_l;
            prev_rs_r = rs_r;
        }
        Sleep(45);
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
        _wcsicmp(slash + 1, L"FL_2027_Online.exe") != 0) return;

    size_t dir_len = (size_t)(slash - exe);
    if (dir_len + 24 >= MAX_PATH) return;
    wmemcpy(g_sider_path, exe, dir_len);
    wcscpy(g_sider_path + dir_len, L"\\SiderAddons\\sider.dll");

    if (GetFileAttributesW(g_sider_path) != INVALID_FILE_ATTRIBUTES) {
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
