/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * clr_probe.c - Standalone ASI probe to test hosting .NET 4.x (Wine Mono 11.3.0)
 * inside GTA5.exe without involving RAGEPluginHook.exe.
 *
 * Uses raw COM vtable layouts so it builds cleanly with x86_64-w64-mingw32-gcc
 * without requiring MSVC's metahost.h/mscoree.h.
 *
 * Drop clr_probe.asi + clr_probe_payload.dll in the GTA V root folder beside
 * dinput8.dll and check clr_probe.log (and clr_probe_managed.log on success).
 */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <objbase.h>
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>

static wchar_t g_game_dir[MAX_PATH];
static wchar_t g_log_path[MAX_PATH];

static void log_line(const wchar_t *fmt, ...)
{
    wchar_t buf[1024];
    char utf8[2048];
    va_list args;
    HANDLE file;
    int len, ulen;
    DWORD written;

    va_start(args, fmt);
    len = _vsnwprintf(buf, ARRAYSIZE(buf) - 3, fmt, args);
    va_end(args);
    if (len < 0) len = ARRAYSIZE(buf) - 3;
    buf[len++] = L'\r';
    buf[len++] = L'\n';
    buf[len] = L'\0';

    ulen = WideCharToMultiByte(CP_UTF8, 0, buf, len, utf8, sizeof(utf8), NULL, NULL);
    if (ulen <= 0) return;

    file = CreateFileW(g_log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return;
    WriteFile(file, utf8, (DWORD)ulen, &written, NULL);
    CloseHandle(file);
}

/* CLSID/IID definitions from Windows SDK metahost.h / mscoree.h */
static const GUID CLSID_CLRMetaHost_ =
    { 0x9280188d, 0x0e8e, 0x4867, { 0xb3, 0x0c, 0x7f, 0xa8, 0x38, 0x84, 0xe8, 0xde } };
static const GUID IID_ICLRMetaHost_ =
    { 0xd332db9e, 0xb9b3, 0x4125, { 0x82, 0x07, 0xa1, 0x48, 0x84, 0xf5, 0x32, 0x16 } };
static const GUID IID_ICLRRuntimeInfo_ =
    { 0xbd39d1d2, 0xba2f, 0x486a, { 0x89, 0xb0, 0xb4, 0xb0, 0xcb, 0x46, 0x68, 0x91 } };
static const GUID CLSID_CLRRuntimeHost_ =
    { 0x90f1a06e, 0x7712, 0x4762, { 0x86, 0xb5, 0x7a, 0x5e, 0xba, 0x6b, 0xdb, 0x02 } };
static const GUID IID_ICLRRuntimeHost_ =
    { 0x90f1a06c, 0x7712, 0x4762, { 0x86, 0xb5, 0x7a, 0x5e, 0xba, 0x6b, 0xdb, 0x02 } };

typedef struct IUnknownVtbl_ {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppv);
    ULONG   (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG   (STDMETHODCALLTYPE *Release)(void *This);
} IUnknownVtbl_;

typedef struct ICLRMetaHost_ ICLRMetaHost_;
typedef struct ICLRMetaHostVtbl_ {
    IUnknownVtbl_ unk;
    HRESULT (STDMETHODCALLTYPE *GetRuntime)(ICLRMetaHost_ *This, LPCWSTR pwzVersion,
                                            REFIID riid, LPVOID *ppRuntime);
} ICLRMetaHostVtbl_;
struct ICLRMetaHost_ { const ICLRMetaHostVtbl_ *lpVtbl; };

typedef struct ICLRRuntimeInfo_ ICLRRuntimeInfo_;
typedef struct ICLRRuntimeInfoVtbl_ {
    IUnknownVtbl_ unk;
    HRESULT (STDMETHODCALLTYPE *GetVersionString)(ICLRRuntimeInfo_ *This, LPWSTR pwzBuffer, DWORD *pcchBuffer);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeDirectory)(ICLRRuntimeInfo_ *This, LPWSTR pwzBuffer, DWORD *pcchBuffer);
    HRESULT (STDMETHODCALLTYPE *IsLoaded)(ICLRRuntimeInfo_ *This, HANDLE hndProcess, BOOL *pbLoaded);
    HRESULT (STDMETHODCALLTYPE *LoadErrorString)(ICLRRuntimeInfo_ *This, UINT iResourceID, LPWSTR pwzBuffer,
                                                 DWORD *pcchBuffer, LONG iLocaleID);
    HRESULT (STDMETHODCALLTYPE *LoadLibraryW)(ICLRRuntimeInfo_ *This, LPCWSTR pwzDllName, HMODULE *phndModule);
    HRESULT (STDMETHODCALLTYPE *GetProcAddress)(ICLRRuntimeInfo_ *This, LPCSTR pszProcName, LPVOID *ppvProc);
    HRESULT (STDMETHODCALLTYPE *GetInterface)(ICLRRuntimeInfo_ *This, REFCLSID rclsid, REFIID riid, LPVOID *ppUnk);
} ICLRRuntimeInfoVtbl_;
struct ICLRRuntimeInfo_ { const ICLRRuntimeInfoVtbl_ *lpVtbl; };

typedef struct ICLRRuntimeHost_ ICLRRuntimeHost_;
typedef struct ICLRRuntimeHostVtbl_ {
    IUnknownVtbl_ unk;
    HRESULT (STDMETHODCALLTYPE *Start)(ICLRRuntimeHost_ *This);
    HRESULT (STDMETHODCALLTYPE *Stop)(ICLRRuntimeHost_ *This);
    HRESULT (STDMETHODCALLTYPE *SetHostControl)(ICLRRuntimeHost_ *This, void *pHostControl);
    HRESULT (STDMETHODCALLTYPE *GetCLRControl)(ICLRRuntimeHost_ *This, void **ppCLRControl);
    HRESULT (STDMETHODCALLTYPE *UnloadAppDomain)(ICLRRuntimeHost_ *This, DWORD dwAppDomainId, BOOL fWait);
    HRESULT (STDMETHODCALLTYPE *ExecuteInAppDomain)(ICLRRuntimeHost_ *This, DWORD dwAppDomainId,
                                                    void *pCallback, void *cookie);
    HRESULT (STDMETHODCALLTYPE *GetCurrentAppDomainId)(ICLRRuntimeHost_ *This, DWORD *pdwAppDomainId);
    HRESULT (STDMETHODCALLTYPE *ExecuteApplication)(ICLRRuntimeHost_ *This, LPCWSTR pwzAppFullName,
                                                    DWORD dwManifestPaths, LPCWSTR *ppwzManifestPaths,
                                                    DWORD dwActivationData, LPCWSTR *ppwzActivationData,
                                                    int *pReturnValue);
    HRESULT (STDMETHODCALLTYPE *ExecuteInDefaultAppDomain)(ICLRRuntimeHost_ *This,
                                                           LPCWSTR pwzAssemblyPath,
                                                           LPCWSTR pwzTypeName,
                                                           LPCWSTR pwzMethodName,
                                                           LPCWSTR pwzArgument,
                                                           DWORD *pReturnValue);
} ICLRRuntimeHostVtbl_;
struct ICLRRuntimeHost_ { const ICLRRuntimeHostVtbl_ *lpVtbl; };

typedef HRESULT (WINAPI *CLRCreateInstanceFn)(REFCLSID clsid, REFIID riid, LPVOID *ppInterface);

static DWORD WINAPI probe_thread(LPVOID param)
{
    wchar_t *slash;
    wchar_t payload_path[MAX_PATH];
    HMODULE mscoree = NULL;
    CLRCreateInstanceFn pCLRCreateInstance = NULL;
    ICLRMetaHost_ *meta = NULL;
    ICLRRuntimeInfo_ *info = NULL;
    ICLRRuntimeHost_ *host = NULL;
    HRESULT hr;
    DWORD ret = 0;

    (void)param;
    GetModuleFileNameW(NULL, g_game_dir, ARRAYSIZE(g_game_dir));
    slash = wcsrchr(g_game_dir, L'\\');
    if (slash) *slash = L'\0';

    _snwprintf(g_log_path, ARRAYSIZE(g_log_path), L"%s\\clr_probe.log", g_game_dir);
    g_log_path[ARRAYSIZE(g_log_path) - 1] = L'\0';
    _snwprintf(payload_path, ARRAYSIZE(payload_path), L"%s\\clr_probe_payload.dll", g_game_dir);
    payload_path[ARRAYSIZE(payload_path) - 1] = L'\0';

    Sleep(3000);
    log_line(L"clr_probe started pid=%lu payload=%s", (unsigned long)GetCurrentProcessId(), payload_path);

    if (GetFileAttributesW(payload_path) == INVALID_FILE_ATTRIBUTES) {
        log_line(L"ERROR: payload missing: %s", payload_path);
        return 1;
    }

    mscoree = LoadLibraryW(L"mscoree.dll");
    if (!mscoree) {
        log_line(L"ERROR: LoadLibraryW(mscoree.dll) failed err=%lu", (unsigned long)GetLastError());
        return 2;
    }
    pCLRCreateInstance = (CLRCreateInstanceFn)(void *)GetProcAddress(mscoree, "CLRCreateInstance");
    if (!pCLRCreateInstance) {
        log_line(L"ERROR: CLRCreateInstance export not found");
        return 3;
    }

    hr = pCLRCreateInstance(&CLSID_CLRMetaHost_, &IID_ICLRMetaHost_, (void **)&meta);
    log_line(L"CLRCreateInstance hr=0x%08lx meta=%p", (unsigned long)hr, (void *)meta);
    if (FAILED(hr) || !meta) goto done;

    hr = meta->lpVtbl->GetRuntime(meta, L"v4.0.30319", &IID_ICLRRuntimeInfo_, (void **)&info);
    log_line(L"GetRuntime(v4.0.30319) hr=0x%08lx info=%p", (unsigned long)hr, (void *)info);
    if (FAILED(hr) || !info) goto done;

    hr = info->lpVtbl->GetInterface(info, &CLSID_CLRRuntimeHost_, &IID_ICLRRuntimeHost_, (void **)&host);
    log_line(L"GetInterface(ICLRRuntimeHost) hr=0x%08lx host=%p", (unsigned long)hr, (void *)host);
    if (FAILED(hr) || !host) goto done;

    hr = host->lpVtbl->Start(host);
    log_line(L"ICLRRuntimeHost::Start hr=0x%08lx", (unsigned long)hr);
    if (FAILED(hr)) goto done;

    hr = host->lpVtbl->ExecuteInDefaultAppDomain(
        host, payload_path, L"ClrProbe.Entry", L"Run", L"ps5-probe", &ret);
    log_line(L"ExecuteInDefaultAppDomain hr=0x%08lx ret=%lu (expected 42)",
             (unsigned long)hr, (unsigned long)ret);

done:
    if (host) host->lpVtbl->unk.Release(host);
    if (info) info->lpVtbl->unk.Release(info);
    if (meta) meta->lpVtbl->unk.Release(meta);
    return SUCCEEDED(hr) ? 0 : 4;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    HANDLE thread;

    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinst);
        thread = CreateThread(NULL, 0, probe_thread, NULL, 0, NULL);
        if (thread) CloseHandle(thread);
    }
    return TRUE;
}
