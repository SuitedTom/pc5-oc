/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * rph_launcher.c - ASI plugin to launch RAGEPluginHook.exe in attach mode
 * from inside GTA5.exe (reusing PC5's NtCreateUserProcess -> pc5_children path).
 *
 * Build with x86_64-w64-mingw32-gcc and rename to rph_launcher.asi beside
 * dinput8.dll (Ultimate ASI Loader) in the GTA V root folder.
 */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>

static HMODULE g_module;
static wchar_t g_game_dir[MAX_PATH];
static wchar_t g_ini_path[MAX_PATH];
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

static void init_paths(void)
{
    wchar_t *slash;

    g_game_dir[0] = L'\0';
    GetModuleFileNameW(NULL, g_game_dir, ARRAYSIZE(g_game_dir));
    slash = wcsrchr(g_game_dir, L'\\');
    if (slash) *slash = L'\0';

    _snwprintf(g_ini_path, ARRAYSIZE(g_ini_path), L"%s\\rph_launcher.ini", g_game_dir);
    g_ini_path[ARRAYSIZE(g_ini_path) - 1] = L'\0';

    _snwprintf(g_log_path, ARRAYSIZE(g_log_path), L"%s\\rph_launcher.log", g_game_dir);
    g_log_path[ARRAYSIZE(g_log_path) - 1] = L'\0';
}

static int is_absolute_path(const wchar_t *path)
{
    return path && ((path[0] && path[1] == L':') || (path[0] == L'\\' && path[1] == L'\\'));
}

static BOOL wait_for_game_window(const wchar_t *window_class, DWORD timeout_ms)
{
    DWORD start = GetTickCount();

    if (!window_class || !window_class[0]) return TRUE;
    while (GetTickCount() - start < timeout_ms) {
        HWND hwnd = FindWindowW(window_class, NULL);
        if (hwnd) {
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid == GetCurrentProcessId()) {
                log_line(L"Found window class '%s' (hwnd=%p) after %lu ms",
                         window_class, (void *)hwnd, (unsigned long)(GetTickCount() - start));
                return TRUE;
            }
        }
        Sleep(250);
    }
    log_line(L"Timed out waiting for window class '%s' after %lu ms",
             window_class, (unsigned long)timeout_ms);
    return FALSE;
}

static DWORD WINAPI launcher_thread(LPVOID param)
{
    wchar_t exe_name[MAX_PATH];
    wchar_t exe_path[MAX_PATH];
    wchar_t extra_args[512];
    wchar_t window_class[128];
    wchar_t cmdline[1024];
    DWORD delay_ms, timeout_ms;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    BOOL ok;

    (void)param;
    init_paths();
    log_line(L"rph_launcher started inside pid=%lu dir=%s",
             (unsigned long)GetCurrentProcessId(), g_game_dir);

    GetPrivateProfileStringW(L"Launcher", L"Exe", L"RAGEPluginHook.exe",
                             exe_name, ARRAYSIZE(exe_name), g_ini_path);
    GetPrivateProfileStringW(L"Launcher", L"Args", L"",
                             extra_args, ARRAYSIZE(extra_args), g_ini_path);
    GetPrivateProfileStringW(L"Launcher", L"WaitWindowClass", L"grcWindow",
                             window_class, ARRAYSIZE(window_class), g_ini_path);
    delay_ms = (DWORD)GetPrivateProfileIntW(L"Launcher", L"DelayMs", 5000, g_ini_path);
    timeout_ms = (DWORD)GetPrivateProfileIntW(L"Launcher", L"TimeoutMs", 120000, g_ini_path);

    if (is_absolute_path(exe_name)) {
        _snwprintf(exe_path, ARRAYSIZE(exe_path), L"%s", exe_name);
    } else {
        _snwprintf(exe_path, ARRAYSIZE(exe_path), L"%s\\%s", g_game_dir, exe_name);
    }
    exe_path[ARRAYSIZE(exe_path) - 1] = L'\0';

    if (GetFileAttributesW(exe_path) == INVALID_FILE_ATTRIBUTES) {
        log_line(L"ERROR: executable not found: %s (err=%lu)",
                 exe_path, (unsigned long)GetLastError());
        return 1;
    }

    if (!wait_for_game_window(window_class, timeout_ms)) {
        log_line(L"WARNING: proceeding without confirmed game window");
    }

    if (delay_ms > 0) {
        log_line(L"Sleeping %lu ms before launching RPH", (unsigned long)delay_ms);
        Sleep(delay_ms);
    }

    if (extra_args[0]) {
        _snwprintf(cmdline, ARRAYSIZE(cmdline), L"\"%s\" %s", exe_path, extra_args);
    } else {
        _snwprintf(cmdline, ARRAYSIZE(cmdline), L"\"%s\"", exe_path);
    }
    cmdline[ARRAYSIZE(cmdline) - 1] = L'\0';

    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    log_line(L"Launching: %s (cwd=%s)", cmdline, g_game_dir);
    ok = CreateProcessW(exe_path, cmdline, NULL, NULL, FALSE,
                        CREATE_NO_WINDOW, NULL, g_game_dir, &si, &pi);
    if (!ok) {
        DWORD err = GetLastError();
        log_line(L"ERROR: CreateProcessW failed (err=%lu)", (unsigned long)err);
        return err ? err : 2;
    }

    log_line(L"SUCCESS: spawned pid=%lu tid=%lu",
             (unsigned long)pi.dwProcessId, (unsigned long)pi.dwThreadId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    HANDLE thread;

    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = hinst;
        DisableThreadLibraryCalls(hinst);
        /* Never run Wait/CreateProcess inside DllMain (loader lock). */
        thread = CreateThread(NULL, 0, launcher_thread, NULL, 0, NULL);
        if (thread) CloseHandle(thread);
    }
    return TRUE;
}
