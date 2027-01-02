/*
 * SP FL 27 PS5 — In-Process PE Runner for OptimizedRealismStage.exe
 *
 * PS5 (prospero-win) does not support NtCreateUserProcess (spawning a second
 * Windows process). OptimizedRealism.dll launches OptimizedRealismStage.exe
 * via CreateProcessA with a shared-memory name (e.g. Local\OR38_32_1) to render
 * its live 3D menus using D3D11 + GDI + Shared Memory.
 *
 * This module intercepts CreateProcessA/W in OptimizedRealism.dll, converts a
 * copy of OptimizedRealismStage.exe into a DLL (IMAGE_FILE_DLL + stub DllMain),
 * loads it via Wine's native LoadLibraryA (handling .reloc, .tls, .pdata, and
 * all UCRT/D3D11/DXGI/GDI/USER32 imports), hooks its CRT argv/exit/path IAT
 * entries, and runs its original CRT entry point on a dedicated thread while
 * returning a real waitable HANDLE as pi.hProcess.
 */
#ifndef OR_STAGE_RUNNER_H
#define OR_STAGE_RUNNER_H

#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define OR_MAX_PROCS 16
#define OR_MAX_ARGS  16

typedef struct {
    volatile LONG active;
    volatile LONG alive;
    DWORD         exit_code;
    DWORD         orig_ep_rva;
    HMODULE       hMod;
    HANDLE        hThread;
    HANDLE        hProcDup;
    DWORD         tid;
    ID3D11Device        *d3d_dev;
    ID3D11DeviceContext *d3d_ctx;
    int           argc;
    char         *argv[OR_MAX_ARGS];
    char        **argv_ptr;
    char          arg_storage[1024];
    char          cmdline_a[1024];
    char         *acmdln_ptr;
    WCHAR         cmdline_w[1024];
    char          exe_path_a[MAX_PATH];
    WCHAR         exe_path_w[MAX_PATH];
    char          tmp_dll_a[MAX_PATH];
} OrStageProc;

static OrStageProc       g_or_procs[OR_MAX_PROCS];
static DWORD             g_or_tls = TLS_OUT_OF_INDEXES;
static OrStageProc      *g_or_last_slot = NULL;
static volatile LONG     g_or_seq = 0;
static volatile LONG     g_or_dll_hooked = 0;
static CRITICAL_SECTION  g_or_cs;
static volatile LONG     g_or_cs_init = 0;

static void or_cleanup_temp_dlls(void)
{
    char tdir[MAX_PATH] = {0}, pat[MAX_PATH] = {0};
    GetTempPathA(MAX_PATH, tdir);
    snprintf(pat, sizeof(pat), "%sor_stage_*.dll", tdir);
    WIN32_FIND_DATAA fd;
    HANDLE hf = FindFirstFileA(pat, &fd);
    if (hf != INVALID_HANDLE_VALUE) {
        do {
            char full[MAX_PATH];
            snprintf(full, sizeof(full), "%s%s", tdir, fd.cFileName);
            DeleteFileA(full);
        } while (FindNextFileA(hf, &fd));
        FindClose(hf);
    }
}

static void or_ensure_init(void)
{
    if (InterlockedCompareExchange(&g_or_cs_init, 1, 0) == 0) {
        InitializeCriticalSection(&g_or_cs);
        g_or_tls = TlsAlloc();
        or_cleanup_temp_dlls();
        InterlockedExchange(&g_or_cs_init, 2);
    } else {
        while (g_or_cs_init != 2) Sleep(1);
    }
}

static void or_log(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    buf[sizeof(buf) - 1] = '\0';
    va_end(ap);
    OutputDebugStringA(buf);
}

static OrStageProc *or_cur_slot(void)
{
    if (g_or_tls != TLS_OUT_OF_INDEXES) {
        OrStageProc *s = (OrStageProc *)TlsGetValue(g_or_tls);
        if (s) return s;
    }
    return g_or_last_slot;
}

static OrStageProc *or_find_by_handle(HANDLE h)
{
    if (!h) return NULL;
    for (int i = 0; i < OR_MAX_PROCS; i++) {
        if (g_or_procs[i].active &&
            (g_or_procs[i].hProcDup == h || g_or_procs[i].hThread == h)) {
            return &g_or_procs[i];
        }
    }
    return NULL;
}

/* ---- IAT hook helper for any module ---- */
static void *or_patch_iat_entry(HMODULE mod, const char *dll_filter, const char *func_name, void *replacement)
{
    if (!mod) return NULL;
    BYTE *base = (BYTE *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return NULL;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return NULL;
    DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return NULL;

    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + rva);
    for (; imp->Name; imp++) {
        const char *dll = (const char *)(base + imp->Name);
        if (dll_filter && _stricmp(dll, dll_filter) != 0) continue;
        IMAGE_THUNK_DATA *orig = (IMAGE_THUNK_DATA *)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        IMAGE_THUNK_DATA *iat  = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; orig->u1.AddressOfData; orig++, iat++) {
            if (IMAGE_SNAP_BY_ORDINAL(orig->u1.Ordinal)) continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + orig->u1.AddressOfData);
            if (strcmp((const char *)ibn->Name, func_name) == 0) {
                void *old_fn = (void *)(uintptr_t)iat->u1.Function;
                DWORD old_prot = 0;
                if (VirtualProtect(&iat->u1.Function, sizeof(iat->u1.Function), PAGE_READWRITE, &old_prot)) {
                    iat->u1.Function = (ULONGLONG)(uintptr_t)replacement;
                    VirtualProtect(&iat->u1.Function, sizeof(iat->u1.Function), old_prot, &old_prot);
                    return old_fn;
                }
            }
        }
    }
    return NULL;
}

/* ---- Hooked CRT / Win32 functions inside OptimizedRealismStage.exe ---- */
static int * __cdecl or_stage___p___argc(void)
{
    OrStageProc *s = or_cur_slot();
    static int fallback_argc = 1;
    return s ? &s->argc : &fallback_argc;
}

static char *** __cdecl or_stage___p___argv(void)
{
    OrStageProc *s = or_cur_slot();
    static char *fb_v[2] = { "OptimizedRealismStage.exe", NULL };
    static char **fb_p = fb_v;
    return s ? &s->argv_ptr : &fb_p;
}

static char ** __cdecl or_stage___p__acmdln(void)
{
    OrStageProc *s = or_cur_slot();
    static char *fb_cmd = "OptimizedRealismStage.exe";
    return s ? &s->acmdln_ptr : &fb_cmd;
}

static int __cdecl or_stage__configure_narrow_argv(int mode)
{
    (void)mode;
    return 0;
}

static void __cdecl or_stage__set_app_type(int t)
{
    (void)t;
}

static LPSTR WINAPI or_stage_GetCommandLineA(void)
{
    OrStageProc *s = or_cur_slot();
    return s ? s->cmdline_a : GetCommandLineA();
}

static LPWSTR WINAPI or_stage_GetCommandLineW(void)
{
    OrStageProc *s = or_cur_slot();
    return s ? s->cmdline_w : GetCommandLineW();
}

static DWORD WINAPI or_stage_GetModuleFileNameA(HMODULE hMod, LPSTR lpFilename, DWORD nSize)
{
    if (hMod == NULL) {
        OrStageProc *s = or_cur_slot();
        if (s && s->exe_path_a[0] && lpFilename && nSize > 1) {
            size_t len = strlen(s->exe_path_a);
            if (len >= nSize) len = nSize - 1;
            memcpy(lpFilename, s->exe_path_a, len);
            lpFilename[len] = '\0';
            return (DWORD)len;
        }
    }
    return GetModuleFileNameA(hMod, lpFilename, nSize);
}

static DWORD WINAPI or_stage_GetModuleFileNameW(HMODULE hMod, LPWSTR lpFilename, DWORD nSize)
{
    if (hMod == NULL) {
        OrStageProc *s = or_cur_slot();
        if (s && s->exe_path_w[0] && lpFilename && nSize > 1) {
            size_t len = wcslen(s->exe_path_w);
            if (len >= nSize) len = nSize - 1;
            wmemcpy(lpFilename, s->exe_path_w, len);
            lpFilename[len] = L'\0';
            return (DWORD)len;
        }
    }
    return GetModuleFileNameW(hMod, lpFilename, nSize);
}

static HRESULT WINAPI or_stage_D3D11CreateDevice(
    IDXGIAdapter *pAdapter, D3D_DRIVER_TYPE DriverType, HMODULE Software,
    UINT Flags, const D3D_FEATURE_LEVEL *pFeatureLevels, UINT FeatureLevels,
    UINT SDKVersion, ID3D11Device **ppDevice, D3D_FEATURE_LEVEL *pFeatureLevel,
    ID3D11DeviceContext **ppImmediateContext)
{
    HRESULT hr = D3D11CreateDevice(pAdapter, DriverType, Software, Flags,
                                   pFeatureLevels, FeatureLevels, SDKVersion,
                                   ppDevice, pFeatureLevel, ppImmediateContext);
    if (SUCCEEDED(hr)) {
        OrStageProc *s = or_cur_slot();
        if (s) {
            if (ppDevice && *ppDevice) s->d3d_dev = *ppDevice;
            if (ppImmediateContext && *ppImmediateContext) s->d3d_ctx = *ppImmediateContext;
        }
    }
    return hr;
}

static DWORD WINAPI or_reaper_thread(LPVOID param)
{
    OrStageProc *s = (OrStageProc *)param;
    if (!s) return 0;
    if (s->hThread) {
        WaitForSingleObject(s->hThread, 5000);
    }
    /* Do NOT call FreeLibrary(s->hMod): Stage.exe spawns internal helper threads
     * that may still wind down after main thread exits (calling FreeLibrary causes
     * C0000005 in module=unknown). Waiting cleanly for hThread lets Stage release
     * its own D3D11 VRAM safely! */
    InterlockedExchangePointer((PVOID *)&s->d3d_ctx, NULL);
    InterlockedExchangePointer((PVOID *)&s->d3d_dev, NULL);
    InterlockedExchange(&s->active, 0);
    return 0;
}

static void or_schedule_reap(OrStageProc *s)
{
    if (!s) return;
    HANDLE hr = CreateThread(NULL, 64 * 1024, or_reaper_thread, s, 0, NULL);
    if (hr) CloseHandle(hr);
}

static void __cdecl or_stage_exit(int code)
{
    OrStageProc *s = or_cur_slot();
    or_log("OR_RUNNER: stage exit(%d)\n", code);
    if (s) {
        s->exit_code = (DWORD)code;
        if (InterlockedExchange(&s->alive, 0) != 0) {
            or_schedule_reap(s);
        }
    }
    ExitThread((DWORD)code);
}

static void __cdecl or_stage_abort(void)
{
    or_stage_exit(3);
}

static void WINAPI or_stage_ExitProcess(UINT code)
{
    or_stage_exit((int)code);
}

static BOOL WINAPI or_stage_TerminateProcess(HANDLE hProc, UINT code)
{
    if (hProc == GetCurrentProcess()) {
        or_stage_exit((int)code);
        return TRUE;
    }
    return TerminateProcess(hProc, code);
}

/* ---- Parse narrow Windows command line into argc/argv ---- */
static void or_parse_cmdline(OrStageProc *s, const char *exe_path, const char *cmdline)
{
    memset(s->argv, 0, sizeof(s->argv));
    s->argc = 0;

    const char *src = (cmdline && cmdline[0]) ? cmdline : exe_path;
    strncpy(s->cmdline_a, src ? src : "", sizeof(s->cmdline_a) - 1);
    s->cmdline_a[sizeof(s->cmdline_a) - 1] = '\0';
    s->acmdln_ptr = s->cmdline_a;
    MultiByteToWideChar(CP_ACP, 0, s->cmdline_a, -1, s->cmdline_w, (int)(sizeof(s->cmdline_w) / sizeof(WCHAR)));

    char *dst = s->arg_storage;
    char *dst_end = s->arg_storage + sizeof(s->arg_storage) - 2;
    const char *p = s->cmdline_a;
    while (*p && s->argc < OR_MAX_ARGS - 1 && dst < dst_end) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        s->argv[s->argc++] = dst;
        int in_quote = 0;
        while (*p && dst < dst_end) {
            if (*p == '"') {
                in_quote = !in_quote;
                p++;
                continue;
            }
            if (!in_quote && (*p == ' ' || *p == '\t')) break;
            *dst++ = *p++;
        }
        *dst++ = '\0';
    }
    s->argv[s->argc] = NULL;
    s->argv_ptr = s->argv;
}

/* ---- Convert OptimizedRealismStage.exe -> temporary DLL with stub DllMain ---- */
static BOOL or_make_stage_dll(const char *src_exe, char *out_dll, size_t out_cap, DWORD *out_orig_ep)
{
    HANDLE hf = CreateFileA(src_exe, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) {
        or_log("OR_RUNNER: cannot open %s (err=%lu)\n", src_exe, GetLastError());
        return FALSE;
    }
    DWORD fsize = GetFileSize(hf, NULL);
    if (fsize == INVALID_FILE_SIZE || fsize < 4096 || fsize > 64 * 1024 * 1024) {
        CloseHandle(hf);
        return FALSE;
    }
    BYTE *buf = (BYTE *)VirtualAlloc(NULL, fsize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf) { CloseHandle(hf); return FALSE; }

    DWORD got = 0;
    BOOL rok = ReadFile(hf, buf, fsize, &got, NULL);
    CloseHandle(hf);
    if (!rok || got != fsize) { VirtualFree(buf, 0, MEM_RELEASE); return FALSE; }

    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)buf;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) { VirtualFree(buf, 0, MEM_RELEASE); return FALSE; }
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(buf + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) { VirtualFree(buf, 0, MEM_RELEASE); return FALSE; }

    *out_orig_ep = nt->OptionalHeader.AddressOfEntryPoint;

    /* Find 6+ bytes of 0xCC or 0x00 padding at end of first executable section (.text) */
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    DWORD stub_rva = 0;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if ((sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) && sec[i].SizeOfRawData >= 64) {
            DWORD end_raw = sec[i].PointerToRawData + sec[i].SizeOfRawData;
            if (end_raw <= fsize) {
                DWORD off = end_raw - 16;
                /* Write: mov eax, 1; ret (6 bytes) */
                static const BYTE stub[6] = { 0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3 };
                memcpy(buf + off, stub, sizeof(stub));
                stub_rva = sec[i].VirtualAddress + (off - sec[i].PointerToRawData);
                break;
            }
        }
    }
    if (!stub_rva) { VirtualFree(buf, 0, MEM_RELEASE); return FALSE; }

    /* Convert PE header to DLL with harmless stub DllMain */
    nt->FileHeader.Characteristics |= IMAGE_FILE_DLL;
    nt->OptionalHeader.AddressOfEntryPoint = stub_rva;

    char tdir[MAX_PATH] = {0};
    GetTempPathA(MAX_PATH, tdir);
    LONG seq = InterlockedIncrement(&g_or_seq);
    snprintf(out_dll, out_cap, "%sor_stage_%ld.dll", tdir, (long)seq);

    HANDLE ho = CreateFileA(out_dll, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (ho == INVALID_HANDLE_VALUE) {
        VirtualFree(buf, 0, MEM_RELEASE);
        return FALSE;
    }
    DWORD written = 0;
    BOOL wok = WriteFile(ho, buf, fsize, &written, NULL);
    CloseHandle(ho);
    VirtualFree(buf, 0, MEM_RELEASE);
    return (wok && written == fsize);
}

static DWORD WINAPI or_stage_thread_fn(LPVOID param)
{
    OrStageProc *s = (OrStageProc *)param;
    if (g_or_tls != TLS_OUT_OF_INDEXES) TlsSetValue(g_or_tls, s);
    or_log("OR_RUNNER: thread start tid=%lu ep=0x%p argc=%d arg1=%s\n",
           GetCurrentThreadId(), (BYTE *)s->hMod + s->orig_ep_rva,
           s->argc, (s->argc > 1 && s->argv[1]) ? s->argv[1] : "(none)");

    typedef void (*ep_fn_t)(void);
    ep_fn_t ep = (ep_fn_t)((BYTE *)s->hMod + s->orig_ep_rva);
    ep();

    s->exit_code = 0;
    if (InterlockedExchange(&s->alive, 0) != 0) {
        or_schedule_reap(s);
    }
    or_log("OR_RUNNER: thread returned cleanly\n");
    return 0;
}

static BOOL or_spawn_in_process(const char *app_a, const char *cmd_a, LPPROCESS_INFORMATION lpPI)
{
    or_ensure_init();
    char exe_path[MAX_PATH] = {0};
    if (app_a && app_a[0]) {
        strncpy(exe_path, app_a, sizeof(exe_path) - 1);
    } else if (cmd_a && cmd_a[0]) {
        const char *p = cmd_a;
        while (*p == ' ') p++;
        int q = (*p == '"');
        if (q) p++;
        size_t j = 0;
        while (*p && j + 1 < sizeof(exe_path)) {
            if (q ? (*p == '"') : (*p == ' ' || *p == '\t')) break;
            exe_path[j++] = *p++;
        }
        exe_path[j] = '\0';
    }
    if (!exe_path[0]) return FALSE;

    EnterCriticalSection(&g_or_cs);
    OrStageProc *slot = NULL;
    for (int i = 0; i < OR_MAX_PROCS; i++) {
        if (!g_or_procs[i].active) { slot = &g_or_procs[i]; break; }
    }
    if (!slot) {
        /* Recycle an exited slot */
        for (int i = 0; i < OR_MAX_PROCS; i++) {
            if (!g_or_procs[i].alive) { slot = &g_or_procs[i]; break; }
        }
    }
    if (!slot) {
        LeaveCriticalSection(&g_or_cs);
        return FALSE;
    }
    memset(slot, 0, sizeof(*slot));
    slot->active = 1;
    slot->alive = 1;
    slot->exit_code = STILL_ACTIVE;
    strncpy(slot->exe_path_a, exe_path, sizeof(slot->exe_path_a) - 1);
    MultiByteToWideChar(CP_ACP, 0, slot->exe_path_a, -1, slot->exe_path_w, MAX_PATH);
    or_parse_cmdline(slot, exe_path, cmd_a);
    g_or_last_slot = slot;
    LeaveCriticalSection(&g_or_cs);

    if (!or_make_stage_dll(exe_path, slot->tmp_dll_a, sizeof(slot->tmp_dll_a), &slot->orig_ep_rva)) {
        slot->active = 0;
        slot->alive = 0;
        return FALSE;
    }

    HMODULE hMod = LoadLibraryA(slot->tmp_dll_a);
    if (!hMod) {
        or_log("OR_RUNNER: LoadLibraryA(%s) failed err=%lu\n", slot->tmp_dll_a, GetLastError());
        slot->active = 0;
        slot->alive = 0;
        return FALSE;
    }
    slot->hMod = hMod;

    /* Hook CRT runtime & kernel32 entries inside this stage instance */
    or_patch_iat_entry(hMod, NULL, "__p___argc", (void *)or_stage___p___argc);
    or_patch_iat_entry(hMod, NULL, "__p___argv", (void *)or_stage___p___argv);
    or_patch_iat_entry(hMod, NULL, "__p__acmdln", (void *)or_stage___p__acmdln);
    or_patch_iat_entry(hMod, NULL, "_configure_narrow_argv", (void *)or_stage__configure_narrow_argv);
    or_patch_iat_entry(hMod, NULL, "_set_app_type", (void *)or_stage__set_app_type);
    or_patch_iat_entry(hMod, NULL, "GetCommandLineA", (void *)or_stage_GetCommandLineA);
    or_patch_iat_entry(hMod, NULL, "GetCommandLineW", (void *)or_stage_GetCommandLineW);
    or_patch_iat_entry(hMod, NULL, "GetModuleFileNameA", (void *)or_stage_GetModuleFileNameA);
    or_patch_iat_entry(hMod, NULL, "GetModuleFileNameW", (void *)or_stage_GetModuleFileNameW);
    or_patch_iat_entry(hMod, NULL, "exit", (void *)or_stage_exit);
    or_patch_iat_entry(hMod, NULL, "_exit", (void *)or_stage_exit);
    or_patch_iat_entry(hMod, NULL, "abort", (void *)or_stage_abort);
    or_patch_iat_entry(hMod, NULL, "ExitProcess", (void *)or_stage_ExitProcess);
    or_patch_iat_entry(hMod, NULL, "TerminateProcess", (void *)or_stage_TerminateProcess);
    or_patch_iat_entry(hMod, "d3d11.dll", "D3D11CreateDevice", (void *)or_stage_D3D11CreateDevice);

    DWORD tid = 0;
    HANDLE hTh = CreateThread(NULL, 2 * 1024 * 1024, or_stage_thread_fn, slot, 0, &tid);
    if (!hTh) {
        slot->active = 0;
        slot->alive = 0;
        return FALSE;
    }
    SetThreadPriority(hTh, THREAD_PRIORITY_BELOW_NORMAL);
    slot->hThread = hTh;
    slot->tid = tid;

    HANDLE hDup = NULL;
    if (!DuplicateHandle(GetCurrentProcess(), hTh, GetCurrentProcess(), &hDup, 0, FALSE, DUPLICATE_SAME_ACCESS)) {
        hDup = hTh;
    }
    slot->hProcDup = hDup;

    if (lpPI) {
        lpPI->hProcess = hDup;
        lpPI->hThread = hTh;
        lpPI->dwProcessId = tid;
        lpPI->dwThreadId = tid;
    }
    or_log("OR_RUNNER: launched %s in-process tid=%lu cmd=%s\n", slot->tmp_dll_a, tid, slot->cmdline_a);
    return TRUE;
}

/* ---- Hooks installed into OptimizedRealism.dll ---- */
static BOOL WINAPI or_hook_CreateProcessA(
    LPCSTR lpApp, LPSTR lpCmd, LPSECURITY_ATTRIBUTES lpPA, LPSECURITY_ATTRIBUTES lpTA,
    BOOL bInherit, DWORD dwFlags, LPVOID lpEnv, LPCSTR lpDir,
    LPSTARTUPINFOA lpSI, LPPROCESS_INFORMATION lpPI)
{
    if ((lpApp && strstr(lpApp, "OptimizedRealismStage")) ||
        (lpCmd && strstr(lpCmd, "OptimizedRealismStage"))) {
        return or_spawn_in_process(lpApp, lpCmd, lpPI);
    }
    return CreateProcessA(lpApp, lpCmd, lpPA, lpTA, bInherit, dwFlags, lpEnv, lpDir, lpSI, lpPI);
}

static BOOL WINAPI or_hook_CreateProcessW(
    LPCWSTR lpApp, LPWSTR lpCmd, LPSECURITY_ATTRIBUTES lpPA, LPSECURITY_ATTRIBUTES lpTA,
    BOOL bInherit, DWORD dwFlags, LPVOID lpEnv, LPCWSTR lpDir,
    LPSTARTUPINFOW lpSI, LPPROCESS_INFORMATION lpPI)
{
    if ((lpApp && wcsstr(lpApp, L"OptimizedRealismStage")) ||
        (lpCmd && wcsstr(lpCmd, L"OptimizedRealismStage"))) {
        char app_a[MAX_PATH] = {0}, cmd_a[1024] = {0};
        if (lpApp) WideCharToMultiByte(CP_ACP, 0, lpApp, -1, app_a, sizeof(app_a), NULL, NULL);
        if (lpCmd) WideCharToMultiByte(CP_ACP, 0, lpCmd, -1, cmd_a, sizeof(cmd_a), NULL, NULL);
        return or_spawn_in_process(app_a, cmd_a, lpPI);
    }
    return CreateProcessW(lpApp, lpCmd, lpPA, lpTA, bInherit, dwFlags, lpEnv, lpDir, lpSI, lpPI);
}

static BOOL WINAPI or_hook_GetExitCodeProcess(HANDLE hProcess, LPDWORD lpExitCode)
{
    OrStageProc *s = or_find_by_handle(hProcess);
    if (s) {
        if (lpExitCode) *lpExitCode = s->alive ? STILL_ACTIVE : s->exit_code;
        return TRUE;
    }
    return GetExitCodeProcess(hProcess, lpExitCode);
}

static BOOL WINAPI or_hook_TerminateProcess(HANDLE hProcess, UINT uExitCode)
{
    OrStageProc *s = or_find_by_handle(hProcess);
    if (s) {
        or_log("OR_RUNNER: TerminateProcess on stage tid=%lu code=%u\n", s->tid, uExitCode);
        if (InterlockedExchange(&s->alive, 0) != 0 && s->hThread) {
            /* Give Stage up to 1500ms to finish cleanly and release its own D3D11 VRAM + helper threads */
            if (WaitForSingleObject(s->hThread, 1500) == WAIT_TIMEOUT) {
                /* Do NOT TerminateThread while holding D3D11/CRT locks; mark exited & let reaper handle it */
                s->exit_code = uExitCode;
            } else {
                s->exit_code = uExitCode;
            }
            or_schedule_reap(s);
        }
        return TRUE;
    }
    return TerminateProcess(hProcess, uExitCode);
}

static BOOL WINAPI or_hook_AssignProcessToJobObject(HANDLE hJob, HANDLE hProcess)
{
    if (or_find_by_handle(hProcess)) {
        return TRUE;
    }
    return AssignProcessToJobObject(hJob, hProcess);
}

static void or_patch_rdata_str_exact(HMODULE mod, const char *needle, const char *repl, BOOL exact_cstr)
{
    if (!mod || !needle || !repl) return;
    size_t nlen = strlen(needle);
    size_t rlen = strlen(repl);
    if (rlen > nlen || nlen == 0) return;

    BYTE *base = (BYTE *)mod;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        if (strncmp((const char *)sec[i].Name, ".rdata", 6) != 0) continue;
        BYTE *start = base + sec[i].VirtualAddress;
        size_t sz = sec[i].Misc.VirtualSize;
        if (sz < nlen + 1) continue;
        for (size_t off = 0; off + nlen < sz; off++) {
            if (memcmp(start + off, needle, nlen) == 0) {
                if (exact_cstr) {
                    if (start[off + nlen] != 0) continue;
                    if (off > 0 && start[off - 1] != 0) continue;
                }
                DWORD old_prot = 0;
                if (VirtualProtect(start + off, nlen + 1, PAGE_READWRITE, &old_prot)) {
                    memcpy(start + off, repl, rlen);
                    memset(start + off + rlen, 0, (nlen - rlen) + 1);
                    VirtualProtect(start + off, nlen + 1, old_prot, &old_prot);
                }
                if (!exact_cstr) return;
            }
        }
    }
}

static void or_try_hook_optimized_realism(void)
{
    if (g_or_dll_hooked) return;
    HMODULE mod = GetModuleHandleA("OptimizedRealism.dll");
    if (!mod) return;
    if (InterlockedCompareExchange(&g_or_dll_hooked, 1, 0) != 0) return;

    or_ensure_init();
    or_patch_iat_entry(mod, "KERNEL32.dll", "CreateProcessA", (void *)or_hook_CreateProcessA);
    or_patch_iat_entry(mod, "KERNEL32.dll", "CreateProcessW", (void *)or_hook_CreateProcessW);
    or_patch_iat_entry(mod, "KERNEL32.dll", "GetExitCodeProcess", (void *)or_hook_GetExitCodeProcess);
    or_patch_iat_entry(mod, "KERNEL32.dll", "TerminateProcess", (void *)or_hook_TerminateProcess);
    or_patch_iat_entry(mod, "KERNEL32.dll", "AssignProcessToJobObject", (void *)or_hook_AssignProcessToJobObject);

    /* Replace ALL PC keyboard & PC tier labels inside the menu with native PS5 DualSense labels */
    or_patch_rdata_str_exact(mod,
        " Arrows or WASD   R reset   F1 or Ctrl+1 save",
        " D-Pad: Move   Square: Reset   O/R1+L3: Save", FALSE);
    or_patch_rdata_str_exact(mod,
        " Changes show at once. F1 or Ctrl+1 saves.",
        " Changes show live. O or R1+L3 saves.", FALSE);
    or_patch_rdata_str_exact(mod,
        " Save failed. F1 retry / Esc close unsaved",
        " Save failed. O retry / R1+L3 close", FALSE);
    or_patch_rdata_str_exact(mod,
        " Up arrow: Low, Mid or High PC",
        " D-Pad Up: Fast, Medium, Ultra", FALSE);
    or_patch_rdata_str_exact(mod,
        " Left or Right: Low, Mid or High PC",
        " D-Pad L/R: Fast, Medium or Ultra", FALSE);
    or_patch_rdata_str_exact(mod,
        " True light paths. High PC + a ray tracing card",
        " True light paths. Heavy GPU load on PS5", FALSE);
    or_patch_rdata_str_exact(mod, "Low PC, the game's own light", "Fast, the game's own light", TRUE);
    or_patch_rdata_str_exact(mod, "High PC only", "Ultra only", TRUE);
    or_patch_rdata_str_exact(mod, "Not this card", "Not supported", TRUE);
    or_patch_rdata_str_exact(mod, "Low-end PC", "PS5 Lite", TRUE);
    or_patch_rdata_str_exact(mod, "Low-end mode", "Lite mode", TRUE);
    or_patch_rdata_str_exact(mod, "Off (low-end)", "Off (Lite)", TRUE);
    or_patch_rdata_str_exact(mod, "Your PC", "PS5Mode", TRUE);
    or_patch_rdata_str_exact(mod, "High PC", "Ultra", TRUE);
    or_patch_rdata_str_exact(mod, "Mid PC", "Medium", TRUE);
    or_patch_rdata_str_exact(mod, "Low PC", "Fast", TRUE);
    or_patch_rdata_str_exact(mod, " (Low PC)", " (Fast)", TRUE);

    or_log("OR_RUNNER: hooked OptimizedRealism.dll IAT + PS5 menu strings!\n");
}

#endif /* OR_STAGE_RUNNER_H */
