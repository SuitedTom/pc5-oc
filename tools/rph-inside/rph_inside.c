/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * rph_inside.c - ASI plugin that runs RAGEPluginHook.exe inside GTA5.exe (docs/lspdfr-ps5.md), in
 * place of a second process beside it, which froze the console.
 *
 * RAGEPluginHook.exe is a .NET program, so once the game's window is there this starts the .NET
 * runtime in the game and has rph_inside_host.dll run the program's own entry point. Its "other
 * process" is then the one it runs in, which Windows' calls allow. Two things don't work that way
 * by themselves, and are seen to here:
 *  - EasyHook's RhInjectLibrary refuses the calling process: for it, its own loading step
 *    (EasyHook.InjectionLoader) is run directly.
 *  - A program started from here would, on PC5, end the game or freeze the console: from now on
 *    CreateProcess is refused in the game, and the log says what was asked for.
 *
 * Goes beside GTA5.exe and dinput8.dll (Ultimate ASI Loader), with rph_inside_host.dll and the
 * .NET runtime in libmono-2.0-x86_64.dll. What happens is in rph_inside.log. Settings:
 * rph_inside.ini (optional). tools/rph-inside/build.sh builds it.
 */
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <tlhelp32.h>
#include <stdarg.h>
#include <stdio.h>
#include <wchar.h>

#define VERSION L"1.1"   /* in the log: raise it with every change to the launcher or its .NET */

static wchar_t dir[MAX_PATH], log_path[MAX_PATH], ini_path[MAX_PATH];
static CRITICAL_SECTION log_lock;
static DWORD began;

static void say(const wchar_t *format, ...)
{
    wchar_t text[1400], line[1500];
    char utf8[4600];
    va_list args;
    int n;
    DWORD written;
    HANDLE file;

    va_start(args, format);
    n = _vsnwprintf(text, ARRAYSIZE(text) - 1, format, args);
    va_end(args);
    text[n < 0 ? (int)ARRAYSIZE(text) - 1 : n] = 0;
    _snwprintf(line, ARRAYSIZE(line) - 1, L"[%6lu.%03lu] %s\r\n", (GetTickCount() - began) / 1000,
               (GetTickCount() - began) % 1000, text);
    line[ARRAYSIZE(line) - 1] = 0;
    n = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), NULL, NULL);
    if (n <= 1) return;
    EnterCriticalSection(&log_lock);
    file = CreateFileW(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        WriteFile(file, utf8, (DWORD)n - 1, &written, NULL);
        FlushFileBuffers(file);   /* a console that freezes keeps what was said */
        CloseHandle(file);
    }
    LeaveCriticalSection(&log_lock);
}

/* rph_inside_host.dll's lines go to the same log. */
__declspec(dllexport) void __stdcall rph_inside_log(const wchar_t *text) { say(L"%s", text); }

/* Which files of the launcher's are there: a log alone then tells which ones somebody has. */
static void say_file(const wchar_t *name)
{
    static BYTE piece[64 * 1024];
    wchar_t path[MAX_PATH];
    DWORD crc = ~0u, size = 0, got;
    HANDLE file;

    _snwprintf(path, ARRAYSIZE(path) - 1, L"%s\\%s", dir, name);
    path[ARRAYSIZE(path) - 1] = 0;
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE) { say(L"  %s: not here", name); return; }
    while (ReadFile(file, piece, sizeof(piece), &got, NULL) && got) {
        size += got;
        for (DWORD i = 0; i < got; i++) {
            crc ^= piece[i];
            for (int bit = 0; bit < 8; bit++) crc = crc >> 1 ^ (crc & 1 ? 0xedb88320u : 0);
        }
    }
    CloseHandle(file);
    say(L"  %s: %lu bytes, crc32 %08lx", name, size, ~crc);
}

/* ---- a module's own calls of a system function, sent elsewhere ---- */

static int reroute(HMODULE module, const char *name, void *to, void **before)
{
    BYTE *base = (BYTE *)module;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY *where = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    const IMAGE_IMPORT_DESCRIPTOR *from;

    if (!where->VirtualAddress) return 0;
    for (from = (const IMAGE_IMPORT_DESCRIPTOR *)(base + where->VirtualAddress); from->Name; from++) {
        const IMAGE_THUNK_DATA *names = (const IMAGE_THUNK_DATA *)(base + from->OriginalFirstThunk);
        IMAGE_THUNK_DATA *slots = (IMAGE_THUNK_DATA *)(base + from->FirstThunk);
        if (!from->OriginalFirstThunk) continue;
        for (; names->u1.AddressOfData; names++, slots++) {
            DWORD old;
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (strcmp((const char *)((const IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, name)) continue;
            if (!VirtualProtect(slots, sizeof(*slots), PAGE_READWRITE, &old)) return 0;
            *before = (void *)slots->u1.Function;
            slots->u1.Function = (ULONG_PTR)to;
            VirtualProtect(slots, sizeof(*slots), old, &old);
            return 1;
        }
    }
    return 0;
}

/* ---- the .NET runtime (the interfaces' layouts from the Windows SDK's metahost.h) ---- */

static const GUID clsid_metahost = { 0x9280188d, 0x0e8e, 0x4867, { 0xb3, 0x0c, 0x7f, 0xa8, 0x38, 0x84, 0xe8, 0xde } };
static const GUID iid_metahost = { 0xd332db9e, 0xb9b3, 0x4125, { 0x82, 0x07, 0xa1, 0x48, 0x84, 0xf5, 0x32, 0x16 } };
static const GUID iid_runtimeinfo = { 0xbd39d1d2, 0xba2f, 0x486a, { 0x89, 0xb0, 0xb4, 0xb0, 0xcb, 0x46, 0x68, 0x91 } };
static const GUID clsid_runtimehost = { 0x90f1a06e, 0x7712, 0x4762, { 0x86, 0xb5, 0x7a, 0x5e, 0xba, 0x6b, 0xdb, 0x02 } };
static const GUID iid_runtimehost = { 0x90f1a06c, 0x7712, 0x4762, { 0x86, 0xb5, 0x7a, 0x5e, 0xba, 0x6b, 0xdb, 0x02 } };

typedef struct Com { void **vtbl; } Com;
typedef HRESULT (STDMETHODCALLTYPE *GetRuntimeFn)(Com *, LPCWSTR, REFIID, void **);              /* ICLRMetaHost 3 */
typedef HRESULT (STDMETHODCALLTYPE *GetInterfaceFn)(Com *, REFCLSID, REFIID, void **);           /* ICLRRuntimeInfo 9 */
typedef HRESULT (STDMETHODCALLTYPE *StartFn)(Com *);                                             /* ICLRRuntimeHost 3 */
typedef HRESULT (STDMETHODCALLTYPE *ExecuteFn)(Com *, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, DWORD *); /* 11 */
typedef HRESULT (STDAPICALLTYPE *CreateInstanceFn)(REFCLSID, REFIID, void **);

/* Wine Mono refuses some of RPH's code (valid, but in an order Mono doesn't read), so a Mono that
 * takes it is used when it's beside GTA5.exe: for this game only, PC5's own stays as it is. */
static HMODULE (WINAPI *mscoree_load)(LPCWSTR);
static HMODULE WINAPI load_mono(LPCWSTR name)
{
    static const wchar_t mono[] = L"libmono-2.0-x86_64.dll";
    const wchar_t *slash = name ? wcsrchr(name, L'\\') : NULL;
    wchar_t own[MAX_PATH];
    HMODULE module;

    if (name && !_wcsicmp(slash ? slash + 1 : name, mono)) {
        _snwprintf(own, ARRAYSIZE(own) - 1, L"%s\\%s", dir, mono);
        own[ARRAYSIZE(own) - 1] = 0;
        if (GetFileAttributesW(own) == INVALID_FILE_ATTRIBUTES) say(L"note: %s isn't beside GTA5.exe: PC5's own is used", mono);
        else if ((module = LoadLibraryW(own))) { say(L"Mono from the game's folder"); return module; }
        else say(L"ERROR: %s doesn't load (error %lu): PC5's own is used", own, GetLastError());
    }
    return mscoree_load(name);
}

static Com *runtime_host(void)
{
    static Com *host;
    Com *meta = NULL, *info = NULL, *made = NULL;
    CreateInstanceFn create;
    HMODULE mscoree;
    HRESULT hr;

    if (host) return host;
    if (!(mscoree = LoadLibraryW(L"mscoree.dll")) ||
        !(create = (CreateInstanceFn)(void *)GetProcAddress(mscoree, "CLRCreateInstance"))) {
        say(L"ERROR: no .NET runtime (mscoree.dll, error %lu)", GetLastError());
        return NULL;
    }
    if (!reroute(mscoree, "LoadLibraryW", (void *)load_mono, (void **)&mscoree_load)) say(L"note: PC5's own Mono is used");
    if (FAILED(hr = create(&clsid_metahost, &iid_metahost, (void **)&meta)) ||
        FAILED(hr = ((GetRuntimeFn)meta->vtbl[3])(meta, L"v4.0.30319", &iid_runtimeinfo, (void **)&info)) ||
        FAILED(hr = ((GetInterfaceFn)info->vtbl[9])(info, &clsid_runtimehost, &iid_runtimehost, (void **)&made))) {
        say(L"ERROR: the .NET runtime didn't load (0x%08lx)", (unsigned long)hr);
        return NULL;
    }
    hr = ((StartFn)made->vtbl[3])(made);
    if (FAILED(hr) && hr != E_NOTIMPL) {   /* E_NOTIMPL: older Wines, which start it at the first call */
        say(L"ERROR: the .NET runtime didn't start (0x%08lx)", (unsigned long)hr);
        return NULL;
    }
    return host = made;
}

/* A program hosted in another has no command line of its own for .NET: Environment's is empty, and
 * WPF ends the process over it. This gives it the one RPH would have: its path and arguments. */
static void set_command_line(const wchar_t *exe, const wchar_t *args)
{
    void (*set)(int, char **);
    HMODULE mono = GetModuleHandleW(L"libmono-2.0-x86_64.dll");
    static char utf8[3000];
    static char *argv[34];
    int argc = 0;
    char *next;

    set = mono ? (void (*)(int, char **))(void *)GetProcAddress(mono, "mono_runtime_set_main_args") : NULL;
    if (!set) { say(L"note: no Mono here: .NET's command line is the game's"); return; }
    if (!WideCharToMultiByte(CP_UTF8, 0, exe, -1, utf8, 1200, NULL, NULL)) return;
    argv[argc++] = utf8;
    next = utf8 + strlen(utf8) + 1;
    if (WideCharToMultiByte(CP_UTF8, 0, args, -1, next, (int)(utf8 + sizeof(utf8) - next), NULL, NULL))
        for (char *word = strtok(next, " "); word && argc < 33; word = strtok(NULL, " ")) argv[argc++] = word;
    argv[argc] = NULL;
    set(argc, argv);
}

/* RPH gives each plugin an application domain of its own, and has it make a type of RPH's library
 * (the assembly RagePluginHook). That library was loaded from a file with a made-up name, so Mono
 * looks for RagePluginHook.dll and .exe in the game's folder and takes RAGEPluginHook.exe, RPH's
 * launcher, which has no such type. The library that is loaded already is the answer. */
typedef void *(*MonoPreload)(void *name, char **paths, void *data);

/* RPH reads how the arguments of a dynamic call are passed from two private fields of .NET
 * Framework's Microsoft.CSharp, which Wine Mono's (corefx's) names and types otherwise. This is
 * Wine Mono's own with those two as there (make_csharp.cs). */
__asm__(".section .rdata,\"dr\"\n.balign 16\n.globl csharp_start\ncsharp_start:\n.incbin \"Microsoft.CSharp.framework.dll\"\n"
        ".globl csharp_end\ncsharp_end:\n.text\n");
extern const char csharp_start[], csharp_end[];
static void *(*mono_from_data)(const char *, DWORD, int, int *, int, const char *);
static void *(*mono_load_image)(void *, const char *, int *);

static void *own_csharp(void)
{
    static volatile LONG count;
    char name[40];
    int status = 0;
    void *image, *assembly = NULL;
    snprintf(name, sizeof(name), "Microsoft.CSharp-%ld", InterlockedIncrement(&count));   /* one for each domain */
    image = mono_from_data(csharp_start, (DWORD)(csharp_end - csharp_start), 1, &status, 0, name);
    if (image) assembly = mono_load_image(image, name, &status);
    say(L"RPH's Microsoft.CSharp: %s", assembly ? L"ready" : L"ERROR: it can't be loaded");
    return assembly;
}
static void (*mono_hook)(MonoPreload, void *);
static const char *(*mono_name)(void *);
static void *(*mono_loaded)(const char *);
static const char *(*mono_file)(void *);
static void *(*mono_open)(const char *, int *);

static void *own_library(void *name, char **paths, void *data)
{
    const char *wanted = mono_name(name);
    void *image, *assembly;
    int status = 0;
    (void)paths; (void)data;
    if (wanted && !_stricmp(wanted, "Microsoft.CSharp")) return own_csharp();
    if (!wanted || _stricmp(wanted, "RagePluginHook") || !(image = mono_loaded("RagePluginHook"))) return NULL;
    assembly = mono_open(mono_file(image), &status);
    say(L"a plugin's domain asks for RPH's library: %s", assembly ? L"it has it" : L"ERROR: it can't be opened there");
    return assembly;
}

static void give_library(void)
{
    HMODULE mono = GetModuleHandleW(L"libmono-2.0-x86_64.dll");
    if (!mono) return;
    mono_hook = (void (*)(MonoPreload, void *))(void *)GetProcAddress(mono, "mono_install_assembly_preload_hook");
    mono_name = (const char *(*)(void *))(void *)GetProcAddress(mono, "mono_assembly_name_get_name");
    mono_loaded = (void *(*)(const char *))(void *)GetProcAddress(mono, "mono_image_loaded");
    mono_file = (const char *(*)(void *))(void *)GetProcAddress(mono, "mono_image_get_filename");
    mono_open = (void *(*)(const char *, int *))(void *)GetProcAddress(mono, "mono_assembly_open");
    mono_from_data = (void *(*)(const char *, DWORD, int, int *, int, const char *))(void *)GetProcAddress(mono, "mono_image_open_from_data_with_name");
    mono_load_image = (void *(*)(void *, const char *, int *))(void *)GetProcAddress(mono, "mono_assembly_load_from");
    if (mono_from_data && mono_load_image && mono_hook && mono_name && mono_loaded && mono_file && mono_open) mono_hook(own_library, NULL);
    else say(L"note: this Mono can't be told about RPH's library");
}

static HRESULT run_managed(const wchar_t *assembly, const wchar_t *type, const wchar_t *method, const wchar_t *argument,
                           DWORD *result)
{
    Com *host = runtime_host();
    *result = (DWORD)-1;
    return host ? ((ExecuteFn)host->vtbl[11])(host, assembly, type, method, argument, result) : E_FAIL;
}

/* ---- replacing a function ---- */

/* From now on a call of target runs replacement: a jump at its start (12 bytes, rax free). */
static int replace(void *target, void *replacement)
{
    unsigned char jump[12] = { 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0 };   /* mov rax, imm64; jmp rax */
    DWORD old;
    memcpy(jump + 2, &replacement, 8);
    if (!VirtualProtect(target, sizeof(jump), PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(target, jump, sizeof(jump));
    VirtualProtect(target, sizeof(jump), old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(jump));
    return 1;
}

static BOOL WINAPI refuse_process(HANDLE token, LPCWSTR app, LPWSTR command, LPSECURITY_ATTRIBUTES a, LPSECURITY_ATTRIBUTES b,
                                  BOOL inherit, DWORD flags, LPVOID env, LPCWSTR cwd, LPSTARTUPINFOW start,
                                  LPPROCESS_INFORMATION out, PHANDLE new_token)
{
    (void)token; (void)a; (void)b; (void)inherit; (void)flags; (void)env; (void)cwd; (void)start; (void)out; (void)new_token;
    say(L"REFUSED: a start of another program: %s | %s", app ? app : L"-", command ? command : L"-");
    SetLastError(ERROR_ACCESS_DENIED);
    return FALSE;
}

/* ---- looking functions up while the loader's lock is taken ---- */

/* RPH's loading step starts LoadLibrary in "the other process" and has the library wait in its
 * DllMain until RPH has gone on. In one process that DllMain holds the lock every LoadLibrary and
 * GetProcAddress needs, and .NET looks each system function up that way the first time it's
 * called: both would wait for ever. So .NET's look-ups, when they can't have the lock, are
 * answered from what is loaded already. */
typedef struct Link { struct Link *next, *last; } Link;
static CRITICAL_SECTION *loader_lock;
static HMODULE (WINAPI *real_load)(LPCWSTR, HANDLE, DWORD);
static FARPROC (WINAPI *real_find)(HMODULE, LPCSTR);
static BOOL (WINAPI *real_free)(HMODULE);

static BYTE *process_block;   /* the PEB */
static BYTE *peb(void) { return process_block; }

/* The loader's lock, when it's free within a moment. */
static int have_loader(DWORD wait)
{
    DWORD start = GetTickCount();
    if (!loader_lock) return 1;
    do {
        if (TryEnterCriticalSection(loader_lock)) return 1;
        Sleep(1);
    } while (GetTickCount() - start < wait);
    return 0;
}
static void leave_loader(void) { if (loader_lock) LeaveCriticalSection(loader_lock); }

/* A module by its file's name, with or without ".dll", from the process's own list. */
static HMODULE loaded_module(const wchar_t *name)
{
    BYTE *ldr = *(BYTE **)(peb() + 0x18);
    Link *head = (Link *)(ldr + 0x10);
    size_t length = wcslen(name);
    if (length > 4 && !_wcsicmp(name + length - 4, L".dll")) length -= 4;
    for (Link *at = head->next; at && at != head; at = at->next) {
        const BYTE *entry = (const BYTE *)at;   /* LDR_DATA_TABLE_ENTRY */
        USHORT bytes = *(const USHORT *)(entry + 0x58);
        const wchar_t *base = *(wchar_t *const *)(entry + 0x60);
        if (base && bytes / 2 >= length && !_wcsnicmp(base, name, length) &&
            (bytes / 2 == length || (bytes / 2 == length + 4 && !_wcsnicmp(base + length, L".dll", 4))))
            return *(HMODULE const *)(entry + 0x30);
    }
    return NULL;
}

static FARPROC find_export(HMODULE module, const char *name, int depth)
{
    BYTE *base = (BYTE *)module;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY *where = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    const IMAGE_EXPORT_DIRECTORY *exports = (const IMAGE_EXPORT_DIRECTORY *)(base + where->VirtualAddress);
    const DWORD *functions, *names;
    const WORD *ordinals;
    DWORD index = ~0u, rva;

    if (!where->VirtualAddress || !where->Size || depth > 4) return NULL;
    functions = (const DWORD *)(base + exports->AddressOfFunctions);
    names = (const DWORD *)(base + exports->AddressOfNames);
    ordinals = (const WORD *)(base + exports->AddressOfNameOrdinals);
    if ((ULONG_PTR)name < 0x10000) index = (DWORD)(ULONG_PTR)name - exports->Base;
    else for (DWORD i = 0; i < exports->NumberOfNames; i++)
        if (!strcmp((const char *)base + names[i], name)) { index = ordinals[i]; break; }
    if (index >= exports->NumberOfFunctions || !(rva = functions[index])) return NULL;
    if (rva >= where->VirtualAddress && rva < where->VirtualAddress + where->Size) {   /* "module.function" */
        const char *to = (const char *)base + rva, *dot = strrchr(to, '.');
        wchar_t other[80];
        HMODULE next;
        int n;
        if (!dot || dot[1] == '#' || dot - to > 70) return NULL;
        for (n = 0; n < dot - to; n++) other[n] = (wchar_t)(unsigned char)to[n];
        other[n] = 0;
        next = loaded_module(other);
        return next ? find_export(next, dot + 1, depth + 1) : NULL;
    }
    return (FARPROC)(void *)(base + rva);
}

/* SuspendThread for .NET code: not while that thread has the heap's or the loader's lock, which
 * the library RPH then loads needs. */
static DWORD WINAPI suspend_thread(HANDLE thread)
{
    CONTEXT context;
    DWORD count;
    int loader = have_loader(2000);
    HANDLE heap = GetProcessHeap();

    HeapLock(heap);
    count = SuspendThread(thread);
    if (count != (DWORD)-1) {
        context.ContextFlags = CONTEXT_CONTROL;
        GetThreadContext(thread, &context);   /* returns once the thread has stopped */
    }
    HeapUnlock(heap);
    if (loader) leave_loader();
    say(L"RPH holds the game's main thread: %s", count != (DWORD)-1 ? L"held" : L"refused");
    return count;
}

static DWORD WINAPI resume_thread(HANDLE thread)
{
    DWORD count = ResumeThread(thread);
    say(L"RPH lets it go on: %s", count != (DWORD)-1 ? L"done" : L"refused");
    return count;
}

/* RPH's text (FW1FontWrapper.dll) is set up by the game's own drawing thread, inside the game's call
 * that shows a picture, while RPH's start still goes on in a thread of its own. Seen once on a
 * console (14.42, 2027-01-01): a picture was shown just as the start's thread had the loader's lock,
 * which it then didn't let go of, and the drawing thread waited for it in LoadLibrary("DWrite.dll"):
 * the game stood still. What the drawing thread asks for there has been loaded since long before, so
 * it gets it without the lock when somebody else has it:
 * - the text's own LoadLibrary and GetProcAddress, for DWrite.dll and d3dcompiler_43.dll;
 * - in the libraries it then works with: each of Wine's looks its debug functions up in ntdll the
 *   first time it's used (winecrt0's load_func: GetModuleHandle, GetProcAddress). */
static int text_loader(void)
{
    static DWORD busy;   /* when it last couldn't be had: no waiting again and again then */
    DWORD now = GetTickCount();
    if (have_loader(busy && now - busy < 2000 ? 1 : 50)) return 1;
    busy = now ? now : 1;
    return 0;
}

static HMODULE WINAPI text_load(LPCWSTR name)
{
    const wchar_t *slash = name ? wcsrchr(name, L'\\') : NULL;
    HMODULE found;

    if (!name) return LoadLibraryW(name);
    if (text_loader()) { found = LoadLibraryW(name); leave_loader(); return found; }
    if ((found = loaded_module(slash ? slash + 1 : name))) { say(L"the drawing thread has %s without waiting for the loader", name); return found; }
    say(L"the drawing thread waits for the loader: %s isn't loaded yet", name);
    return LoadLibraryW(name);
}

static HMODULE WINAPI text_module(LPCWSTR name)
{
    const wchar_t *slash = name ? wcsrchr(name, L'\\') : NULL;
    HMODULE found;

    if (!name) return GetModuleHandleW(name);   /* the program itself: needs no lock */
    if (text_loader()) { found = GetModuleHandleW(name); leave_loader(); return found; }
    found = loaded_module(slash ? slash + 1 : name);
    return found ? found : GetModuleHandleW(name);
}

static FARPROC WINAPI text_find(HMODULE module, LPCSTR name)
{
    FARPROC found;
    if (text_loader()) { found = GetProcAddress(module, name); leave_loader(); return found; }
    found = module ? find_export(module, name, 0) : NULL;
    return found ? found : GetProcAddress(module, name);
}

/* The text's libraries stay: one it was given without the loader isn't counted as its own. */
static BOOL WINAPI text_free(HMODULE module) { (void)module; return TRUE; }

static void free_drawing(void)
{
    static const wchar_t *const uses[] = { L"dwrite.dll", L"d3dcompiler_43.dll", L"wined3d.dll", L"d3dx11_43.dll", L"gdiplus.dll",
                                           L"windowscodecs.dll" };
    HMODULE text = loaded_module(L"FW1FontWrapper.dll"), module;
    void *before;
    int own, others = 0;

    if (!text) { say(L"note: no FW1FontWrapper.dll here: the drawing thread is left as it is"); return; }
    own = reroute(text, "LoadLibraryW", (void *)text_load, &before) + reroute(text, "GetProcAddress", (void *)text_find, &before) +
          reroute(text, "FreeLibrary", (void *)text_free, &before);
    for (unsigned i = 0; i < ARRAYSIZE(uses); i++)
        if ((module = loaded_module(uses[i])))
            others += reroute(module, "GetModuleHandleW", (void *)text_module, &before) + reroute(module, "GetProcAddress", (void *)text_find, &before);
    say(L"the drawing thread doesn't wait for the loader (%d of 3, and %d in the libraries it uses)", own, others);
}

/* CreateRemoteThread for .NET code. A thread RPH starts in LoadLibrary loads its library into the
 * game; that library's DllMain waits for RPH, which goes on in threads of its own. Threads can't
 * start or end while the loader's lock is taken, so the lock is let go around that DllMain: the
 * loader announces the library just before (LdrRegisterDllNotification), and its entry in the
 * loader's list is pointed at unlocked_entry for that call. The library itself is as it was. */
typedef BOOL (WINAPI *DllEntry)(HINSTANCE, DWORD, LPVOID);
typedef struct Notice { ULONG flags; const void *full, *base; PVOID module; ULONG size; } Notice;
static volatile DWORD loading_thread;
static BYTE *loading_entry;   /* its LDR_DATA_TABLE_ENTRY */
static DllEntry own_entry;

static BOOL WINAPI unlocked_entry(HINSTANCE module, DWORD reason, LPVOID reserved)
{
    LONG held = 0;
    BOOL done;

    *(void **)(loading_entry + 0x38) = (void *)own_entry;
    if (loader_lock && loader_lock->OwningThread == (HANDLE)(ULONG_PTR)GetCurrentThreadId()) held = loader_lock->RecursionCount;
    free_drawing();
    say(L"RPH's library starts at %p, with the loader free", (void *)module);
    for (LONG i = 0; i < held; i++) LeaveCriticalSection(loader_lock);
    done = own_entry(module, reason, reserved);
    for (LONG i = 0; i < held; i++) EnterCriticalSection(loader_lock);
    say(L"RPH's library has started: %s", done ? L"well" : L"it refused");
    return done;
}

static void CALLBACK announced(ULONG reason, const Notice *notice, void *name)
{
    Link *head, *at;
    if (reason != 1 || loading_thread != GetCurrentThreadId()) return;
    head = (Link *)(*(BYTE **)(peb() + 0x18) + 0x10);
    for (at = head->next; at && at != head; at = at->next)
        if (*(PVOID *)((BYTE *)at + 0x30) == notice->module) {
            const wchar_t *full = *(wchar_t **)((BYTE *)at + 0x50), *slash = wcsrchr((wchar_t *)name, L'\\');
            const wchar_t *base = *(wchar_t **)((BYTE *)at + 0x60);
            if (!full || !base || _wcsicmp(base, slash ? slash + 1 : (wchar_t *)name) || !*(void **)((BYTE *)at + 0x38)) return;
            loading_entry = (BYTE *)at;
            own_entry = (DllEntry)*(void **)((BYTE *)at + 0x38);
            *(void **)((BYTE *)at + 0x38) = (void *)unlocked_entry;
            loading_thread = 0;
            return;
        }
}

static DWORD WINAPI load_library(LPVOID name)
{
    LONG (WINAPI *ask)(ULONG, void *, void *, void **);
    LONG (WINAPI *stop)(void *);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll"), library;
    void *cookie = NULL;

    ask = (LONG (WINAPI *)(ULONG, void *, void *, void **))(void *)GetProcAddress(ntdll, "LdrRegisterDllNotification");
    stop = (LONG (WINAPI *)(void *))(void *)GetProcAddress(ntdll, "LdrUnregisterDllNotification");
    say(L"RPH loads %s", (wchar_t *)name);
    loading_thread = GetCurrentThreadId();
    if (!ask || ask(0, (void *)announced, name, &cookie)) say(L"note: the loader can't be kept free");
    library = LoadLibraryW(name);
    if (!library) say(L"ERROR: RPH's library didn't load (error %lu)", GetLastError());
    loading_thread = 0;
    if (cookie && stop) stop(cookie);
    return (DWORD)(ULONG_PTR)library;
}

static HANDLE WINAPI remote_thread(HANDLE process, LPSECURITY_ATTRIBUTES security, SIZE_T stack, LPTHREAD_START_ROUTINE code,
                                   LPVOID argument, DWORD flags, LPDWORD id)
{
    void *at = (void *)code;
    HMODULE kernel32 = loaded_module(L"kernel32"), kernelbase = loaded_module(L"kernelbase");
    if (GetProcessId(process) == GetCurrentProcessId() &&
        ((kernel32 && at == (void *)find_export(kernel32, "LoadLibraryW", 0)) ||
         (kernelbase && at == (void *)find_export(kernelbase, "LoadLibraryW", 0)) ||
         (real_find && at == (void *)LoadLibraryW)))
        code = load_library;
    else say(L"RPH starts a thread at %p", at);
    return CreateRemoteThread(process, security, stack, code, argument, flags, id);
}

static FARPROC WINAPI net_find(HMODULE module, LPCSTR name)
{
    FARPROC found;
    if (have_loader(200)) { found = real_find(module, name); leave_loader(); }
    else {
        found = find_export(module ? module : GetModuleHandleW(NULL), name, 0);
        if (found) say(L"the loader is busy: %S found without it", (ULONG_PTR)name < 0x10000 ? "an ordinal" : name);
        else SetLastError(ERROR_PROC_NOT_FOUND);
    }
    if (found && (ULONG_PTR)name >= 0x10000) {
        if (!strcmp(name, "SuspendThread")) return (FARPROC)(void *)suspend_thread;
        if (!strcmp(name, "ResumeThread")) return (FARPROC)(void *)resume_thread;
        if (!strcmp(name, "CreateRemoteThread")) return (FARPROC)(void *)remote_thread;
    }
    return found;
}

static HMODULE WINAPI net_load(LPCWSTR name, HANDLE file, DWORD flags)
{
    HMODULE found;
    const wchar_t *slash = wcsrchr(name, L'\\');

    if (have_loader(200)) { found = real_load(name, file, flags); leave_loader(); return found; }
    if (slash && GetFileAttributesW(name) == INVALID_FILE_ATTRIBUTES) { SetLastError(ERROR_MOD_NOT_FOUND); return NULL; }
    if ((found = loaded_module(slash ? slash + 1 : name))) {
        say(L"the loader is busy: %s is loaded already", slash ? slash + 1 : name);
        return found;
    }
    say(L"the loader is busy: waiting for it to load %s", name);
    return real_load(name, file, flags);
}

static BOOL WINAPI net_free(HMODULE module)
{
    BOOL done;
    if (!have_loader(200)) return TRUE;   /* stays loaded */
    done = real_free(module);
    leave_loader();
    return done;
}

static void free_lookups(void)
{
    HMODULE mono = GetModuleHandleW(L"libmono-2.0-x86_64.dll");
    int done;
    BYTE *(WINAPI *block)(void);

    if (!mono) { say(L"note: no Mono here: its look-ups stay as they are"); return; }
    block = (BYTE *(WINAPI *)(void))(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetCurrentPeb");
    if (!block || !(process_block = block())) { say(L"note: .NET's look-ups stay as they are"); return; }
    loader_lock = *(CRITICAL_SECTION **)(peb() + 0x110);
    real_load = LoadLibraryExW;
    real_find = GetProcAddress;
    real_free = FreeLibrary;
    done = reroute(mono, "LoadLibraryExW", (void *)net_load, (void **)&real_load) +
           reroute(mono, "GetProcAddress", (void *)net_find, (void **)&real_find) +
           reroute(mono, "FreeLibrary", (void *)net_free, (void **)&real_free);
    say(L".NET's look-ups don't wait for the loader (%d of 3)", done);
}

/* ---- EasyHook into the calling process ---- */

typedef struct RemoteEntryInfo { ULONG host_pid; BYTE *data; ULONG size; } RemoteEntryInfo;
typedef struct Injection { RemoteEntryInfo info; wchar_t library[MAX_PATH]; HANDLE loaded; volatile LONG result; } Injection;

static DWORD WINAPI injected(LPVOID parameter)
{
    Injection *i = parameter;
    wchar_t pointer[20];
    DWORD result;
    HRESULT hr;
    HMODULE native = NULL;
    void (WINAPI *entry)(RemoteEntryInfo *) = NULL;
    const wchar_t *name = wcsrchr(i->library, L'\\');

    name = name ? name + 1 : i->library;
    if (_wcsicmp(name, L"EasyHook.dll") && _wcsicmp(name, L"EasyLoad64.dll") && _wcsicmp(name, L"EasyLoad32.dll")) {
        /* a native library: its entry point, as HookCompleteInjection calls it */
        if ((native = LoadLibraryW(i->library)))
            entry = (void (WINAPI *)(RemoteEntryInfo *))(void *)GetProcAddress(native, "NativeInjectionEntryPoint");
        say(L"EasyHook: native library %s: %s", i->library, entry ? L"entry point found" : L"no entry point");
        i->result = entry ? 1 : 0;
        SetEvent(i->loaded);
        if (entry) entry(&i->info);
        return 0;
    }
    /* EasyHook.dll itself, in place of EasyLoad64.dll, which only calls it: first the connection
     * to the host, then the user's library, which runs until it ends. */
    _snwprintf(i->library, ARRAYSIZE(i->library) - 1, L"%s\\EasyHook.dll", dir);
    _snwprintf(pointer, ARRAYSIZE(pointer) - 1, L"%llX", (unsigned long long)(ULONG_PTR)&i->info);
    pointer[ARRAYSIZE(pointer) - 1] = 0;
    hr = run_managed(i->library, L"EasyHook.InjectionLoader", L"Main", pointer, &result);
    say(L"EasyHook: connection hr=0x%08lx result=%ld", (unsigned long)hr, (long)result);
    i->result = SUCCEEDED(hr) && result != 0;
    SetEvent(i->loaded);
    if (!i->result) return 0;
    hr = run_managed(i->library, L"EasyHook.InjectionLoader", L"Main", pointer, &result);
    say(L"EasyHook: the library ended hr=0x%08lx result=%ld", (unsigned long)hr, (long)result);
    return 0;
}

static LONG WINAPI inject_library(ULONG pid, ULONG wake, ULONG options, const wchar_t *x86, const wchar_t *x64, void *data,
                                  ULONG size)
{
    Injection *i;
    HANDLE thread;

    (void)wake; (void)x86;
    say(L"EasyHook: inject pid=%lu (this is %lu) options=0x%lx library=%s data=%lu", pid, GetCurrentProcessId(), options,
        x64 ? x64 : L"-", size);
    if (pid != GetCurrentProcessId() || !x64) return (LONG)0xC00000BB;   /* STATUS_NOT_SUPPORTED */
    if (!(i = calloc(1, sizeof(*i) + size))) return (LONG)0xC0000017;    /* kept: the library uses it as long as it runs */
    i->info.host_pid = pid;
    i->info.data = (BYTE *)(i + 1);
    i->info.size = size;
    if (size) memcpy(i->info.data, data, size);
    wcsncpy(i->library, x64, ARRAYSIZE(i->library) - 1);
    i->loaded = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!(thread = CreateThread(NULL, 0, injected, i, 0, NULL))) return (LONG)0xC0000017;
    CloseHandle(thread);
    WaitForSingleObject(i->loaded, 30000);
    return i->result ? 0 : (LONG)0xC00000E5;   /* STATUS_INTERNAL_ERROR */
}

/* ---- the windows the program opens: an error nobody can see is in the log ---- */

static HWND known[256], told[128];
static unsigned known_count, told_count;

static BOOL CALLBACK remember(HWND window, LPARAM unused)
{
    DWORD pid = 0;
    (void)unused;
    GetWindowThreadProcessId(window, &pid);
    if (pid == GetCurrentProcessId() && known_count < ARRAYSIZE(known)) known[known_count++] = window;
    return TRUE;
}

static BOOL CALLBACK tell_child(HWND window, LPARAM unused)
{
    wchar_t text[600] = L"", class[64] = L"";
    DWORD_PTR got;
    (void)unused;
    GetClassNameW(window, class, ARRAYSIZE(class));
    if (SendMessageTimeoutW(window, WM_GETTEXT, ARRAYSIZE(text) - 1, (LPARAM)text, SMTO_ABORTIFHUNG, 200, &got) && text[0])
        say(L"WINDOW   %s: %s", class, text);
    return TRUE;
}

static BOOL CALLBACK tell_new(HWND window, LPARAM unused)
{
    wchar_t text[300] = L"", class[64] = L"";
    DWORD pid = 0;
    DWORD_PTR got;
    (void)unused;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(window)) return TRUE;
    for (unsigned i = 0; i < known_count; i++) if (known[i] == window) return TRUE;
    for (unsigned i = 0; i < told_count; i++) if (told[i] == window) return TRUE;
    if (told_count < ARRAYSIZE(told)) told[told_count++] = window;
    GetClassNameW(window, class, ARRAYSIZE(class));
    SendMessageTimeoutW(window, WM_GETTEXT, ARRAYSIZE(text) - 1, (LPARAM)text, SMTO_ABORTIFHUNG, 200, &got);
    say(L"WINDOW opened: %s \"%s\"", class, text);
    EnumChildWindows(window, tell_child, 0);
    return TRUE;
}

/* ---- a crash of the game, in the log ---- */

/* RPH's own report didn't get written on the console (an empty file), and the game's end takes the
 * rest along. This one is written line by line, by a thread of its own that is ready before: where
 * it happened, the registers, and the calls that led there, .NET's by their names. */
static HANDLE crash_ask, crash_done;
static EXCEPTION_POINTERS *crash_what;
static DWORD crash_thread, reporter_id;
static volatile LONG crash_count;
static LPTOP_LEVEL_EXCEPTION_FILTER next_filter;
static void *(*mono_ji_find)(void *, void *);
static void *(*mono_ji_method)(void *);
static char *(*mono_ji_name)(void *, int);
static void (*mono_each_domain)(void (*)(void *, void *), void *);
static void *(*mono_attach)(void *), *(*mono_root)(void);
static DWORD64 net_code[400];   /* places in .NET's own code, named once the rest is written */
static unsigned net_count;

typedef struct Search { void *at, *info; } Search;
static void in_domain(void *domain, void *data)
{
    Search *s = data;
    if (!s->info) s->info = mono_ji_find(domain, s->at);
}

/* The module an address is in, from the process's own list: GetModuleFileName and its kind wait for
 * the loader's lock, which may be just what something is stuck on. */
static BYTE *module_at(DWORD64 at, wchar_t *name, size_t size)
{
    BYTE *block;
    Link *head;
    int n = 0;
    __asm__ ("movq %%gs:0x60, %0" : "=r" (block));   /* the PEB */
    head = (Link *)(*(BYTE **)(block + 0x18) + 0x10);
    for (Link *i = head->next; i && i != head && n++ < 2000; i = i->next) {
        const BYTE *entry = (const BYTE *)i;
        BYTE *base = *(BYTE *const *)(entry + 0x30);
        USHORT bytes = *(const USHORT *)(entry + 0x58);
        const wchar_t *text = *(wchar_t *const *)(entry + 0x60);
        if (at < (DWORD64)base || at >= (DWORD64)base + *(const ULONG *)(entry + 0x40)) continue;
        if (name) {
            size_t length = text ? min((size_t)bytes / 2, size - 1) : 0;
            if (length) memcpy(name, text, length * sizeof(wchar_t));
            name[length] = 0;
        }
        return base;
    }
    return NULL;
}

static void place(DWORD64 at, wchar_t *out, size_t size)
{
    MEMORY_BASIC_INFORMATION where;
    wchar_t name[80];
    BYTE *base;

    out[0] = 0;
    if (!at || !VirtualQuery((void *)at, &where, sizeof(where)) || where.State != MEM_COMMIT) { wcsncpy(out, L"(nothing there)", size - 1); return; }
    if ((base = module_at(at, name, ARRAYSIZE(name)))) _snwprintf(out, size - 1, L"%s+0x%llx", name, at - (DWORD64)base);
    else if (where.Type == MEM_IMAGE) _snwprintf(out, size - 1, L"(a library at %p)+0x%llx", where.AllocationBase, at - (DWORD64)where.AllocationBase);
    else if (where.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) {
        unsigned i;
        for (i = 0; i < net_count && net_code[i] != at; i++) ;
        if (i == net_count && net_count < ARRAYSIZE(net_code)) net_code[net_count++] = at;
        _snwprintf(out, size - 1, L"(.NET or other code made at run time, in %p)", where.AllocationBase);
    } else _snwprintf(out, size - 1, L"(not code)");
    out[size - 1] = 0;
}

static int readable(DWORD64 at)
{
    MEMORY_BASIC_INFORMATION where;
    return at && VirtualQuery((void *)at, &where, sizeof(where)) && where.State == MEM_COMMIT &&
           !(where.Protect & (PAGE_NOACCESS | PAGE_GUARD));
}

/* One call further out. A library's unwind data is found in its own headers, without the loader. */
static int step_out(CONTEXT *c)
{
    DWORD64 base = 0, frame = 0, before = c->Rsp;
    void *data = NULL;
    const RUNTIME_FUNCTION *function = NULL;
    BYTE *module = module_at(c->Rip, NULL, 0);

    if (module && readable((DWORD64)module) && *(const WORD *)module == IMAGE_DOS_SIGNATURE) {
        const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(module + ((const IMAGE_DOS_HEADER *)module)->e_lfanew);
        const IMAGE_DATA_DIRECTORY *where = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        const RUNTIME_FUNCTION *all = (const RUNTIME_FUNCTION *)(module + where->VirtualAddress);
        DWORD at = (DWORD)(c->Rip - (DWORD64)module);
        int low = 0, high = where->VirtualAddress ? (int)(where->Size / sizeof(*all)) - 1 : -1;
        while (low <= high) {
            int middle = (low + high) / 2;
            if (at < all[middle].BeginAddress) high = middle - 1;
            else if (at >= all[middle].EndAddress) low = middle + 1;
            else { function = &all[middle]; break; }
        }
        if (function && (function->UnwindData & 1)) function = (const RUNTIME_FUNCTION *)(module + (function->UnwindData & ~1u));
        base = (DWORD64)module;
    } else if (!module && readable(c->Rip)) function = RtlLookupFunctionEntry(c->Rip, &base, NULL);
    if (function) RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c->Rip, (RUNTIME_FUNCTION *)function, c, &data, &frame, NULL);
    else {
        if (!readable(c->Rsp)) return 0;
        c->Rip = *(const DWORD64 *)c->Rsp;
        c->Rsp += 8;
    }
    return c->Rip && c->Rsp > before && readable(c->Rsp);
}

/* The same for a stack that may be changing meanwhile, or is damaged: what can't be read ends it
 * (with walk_fault asked first about an exception, as the two reports have it). */
static volatile DWORD walker;
static CONTEXT walk_back;
static LONG CALLBACK walk_fault(EXCEPTION_POINTERS *what)
{
    if (walker != GetCurrentThreadId()) return EXCEPTION_CONTINUE_SEARCH;
    walker = 0;
    *what->ContextRecord = walk_back;   /* back to after RtlCaptureContext */
    return EXCEPTION_CONTINUE_EXECUTION;
}

static __attribute__((noinline)) int step_safely(CONTEXT *c)
{
    volatile int failed = 0;
    int more = 0;

    RtlCaptureContext(&walk_back);
    if (!failed) {
        failed = 1;
        walker = GetCurrentThreadId();
        more = step_out(c);
        walker = 0;
        failed = 0;
    }
    return failed ? 0 : more;
}

static void name_net_code(const wchar_t *report)
{
    if (!net_count || !mono_ji_find || !mono_each_domain || !mono_attach || !mono_root) return;
    say(L"%s: the .NET code among these:", report);
    mono_attach(mono_root());
    for (unsigned i = 0; i < net_count; i++) {
        Search found = { (void *)net_code[i], NULL };
        void *method;
        char *text;
        mono_each_domain(in_domain, &found);
        if (found.info && (method = mono_ji_method(found.info)) && (text = mono_ji_name(method, 1))) say(L"%s: %llx = %S", report, net_code[i], text);
    }
}

static void report_crash(void)
{
    const EXCEPTION_RECORD *e = crash_what->ExceptionRecord;
    CONTEXT c = *crash_what->ContextRecord;
    wchar_t where[420];
    DWORD64 first = c.Rsp;
    void *guard = AddVectoredExceptionHandler(1, walk_fault);

    net_count = 0;
    say(L"CRASH: code 0x%08lx at %p in thread %lu%s%s", e->ExceptionCode, e->ExceptionAddress, crash_thread,
        e->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && e->NumberParameters > 1 ?
            (e->ExceptionInformation[0] == 8 ? L", running " : e->ExceptionInformation[0] ? L", writing " : L", reading ") : L"", L"");
    if (e->NumberParameters > 1) say(L"CRASH: details 0x%llx 0x%llx", (DWORD64)e->ExceptionInformation[0], (DWORD64)e->ExceptionInformation[1]);
    say(L"CRASH: rax=%llx rbx=%llx rcx=%llx rdx=%llx rsi=%llx rdi=%llx rbp=%llx rsp=%llx", c.Rax, c.Rbx, c.Rcx, c.Rdx, c.Rsi, c.Rdi, c.Rbp, c.Rsp);
    say(L"CRASH: r8=%llx r9=%llx r10=%llx r11=%llx r12=%llx r13=%llx r14=%llx r15=%llx", c.R8, c.R9, c.R10, c.R11, c.R12, c.R13, c.R14, c.R15);
    if (readable(c.Rip)) {
        const unsigned char *b = (const unsigned char *)c.Rip;
        say(L"CRASH: code there %02x %02x %02x %02x %02x %02x %02x %02x", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
    }
    for (int i = 0; i < 48; i++) {
        place(c.Rip, where, ARRAYSIZE(where));
        say(L"CRASH: %2d  %llx  %s", i, c.Rip, where);
        if (!step_safely(&c)) break;
    }
    if (guard) RemoveVectoredExceptionHandler(guard);
    /* what else the stack holds of code, should the calls above have been lost */
    for (int i = 0, n = 0; i < 600 && n < 40; i++) {
        DWORD64 at = first + 8ull * i;
        MEMORY_BASIC_INFORMATION m;
        if (!(at & 0xfff) && !readable(at)) break;
        if (!VirtualQuery(*(void **)at, &m, sizeof(m)) || m.State != MEM_COMMIT || !(m.Protect & 0xf0)) continue;
        place(*(DWORD64 *)at, where, ARRAYSIZE(where));
        say(L"CRASH: stack+%x  %llx  %s", i * 8, *(DWORD64 *)at, where);
        n++;
    }
    name_net_code(L"CRASH");
    say(L"CRASH: end of the report");
}

static DWORD WINAPI reporter(LPVOID unused)
{
    (void)unused;
    for (;;) {
        WaitForSingleObject(crash_ask, INFINITE);
        report_crash();
        SetEvent(crash_done);
    }
    return 0;
}

static volatile DWORD crash_passing;
static LONG WINAPI crashed(EXCEPTION_POINTERS *what)
{
    LONG answer;

    if (GetCurrentThreadId() == reporter_id) { SetEvent(crash_done); ExitThread(1); }   /* the report itself failed */
    if (crash_passing == GetCurrentThreadId()) return EXCEPTION_CONTINUE_SEARCH;   /* the next one asks the one before it */
    if (InterlockedIncrement(&crash_count) <= 3) {
        crash_what = what;
        crash_thread = GetCurrentThreadId();
        SetEvent(crash_ask);
        WaitForSingleObject(crash_done, 20000);
    }
    if (!next_filter) return EXCEPTION_CONTINUE_SEARCH;
    crash_passing = GetCurrentThreadId();
    answer = next_filter(what);
    crash_passing = 0;
    return answer;
}

/* The game and RPH set filters of their own: this one goes before whichever is there. */
static void keep_filter(void)
{
    LPTOP_LEVEL_EXCEPTION_FILTER was;
    if (!crash_ask) {
        HMODULE mono = peb() ? loaded_module(L"libmono-2.0-x86_64.dll") : NULL;   /* without the loader: it may be stuck */
        HANDLE thread;
        if (mono) {
            mono_ji_method = (void *(*)(void *))(void *)find_export(mono, "mono_jit_info_get_method", 0);
            mono_ji_name = (char *(*)(void *, int))(void *)find_export(mono, "mono_method_full_name", 0);
            mono_each_domain = (void (*)(void (*)(void *, void *), void *))(void *)find_export(mono, "mono_domain_foreach", 0);
            mono_attach = (void *(*)(void *))(void *)find_export(mono, "mono_thread_attach", 0);
            mono_root = (void *(*)(void))(void *)find_export(mono, "mono_get_root_domain", 0);
            if (mono_ji_method && mono_ji_name) mono_ji_find = (void *(*)(void *, void *))(void *)find_export(mono, "mono_jit_info_table_find", 0);
        }
        crash_done = CreateEventW(NULL, FALSE, FALSE, NULL);
        crash_ask = CreateEventW(NULL, FALSE, FALSE, NULL);
        if (!(thread = CreateThread(NULL, 1 << 20, reporter, NULL, 0, &reporter_id))) return;
        CloseHandle(thread);
        say(L"a crash of the game will be in this log");
    }
    was = SetUnhandledExceptionFilter(crashed);
    if (was != crashed) next_filter = was;
}

/* ---- a lock-up of the game, in the log ---- */

/* A lock-up leaves nothing behind: no error, no end. Two signs of one are looked for: a thread that
 * keeps the loader's lock, which every start and end of a thread and every library needs, and a
 * main thread that has stopped running. Then the log gets where each thread is. */

/* The exported function an address is in or after: for the system's own libraries, that says what a thread waits in. */
static const char *export_before(BYTE *base, DWORD at)
{
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(base + ((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY *where = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    const IMAGE_EXPORT_DIRECTORY *exports = (const IMAGE_EXPORT_DIRECTORY *)(base + where->VirtualAddress);
    const DWORD *functions, *names;
    const WORD *ordinals;
    DWORD best = 0;
    const char *name = NULL;

    if (!where->VirtualAddress) return NULL;
    functions = (const DWORD *)(base + exports->AddressOfFunctions);
    names = (const DWORD *)(base + exports->AddressOfNames);
    ordinals = (const WORD *)(base + exports->AddressOfNameOrdinals);
    for (DWORD i = 0; i < exports->NumberOfNames; i++) {
        DWORD rva = functions[ordinals[i]];
        if (rva <= at && rva > best) { best = rva; name = (const char *)base + names[i]; }
    }
    return name;
}

/* Lines gathered while everything stands still, written once the lock is free again. */
static wchar_t *kept;
static size_t kept_used;
enum { KEPT_SIZE = 400 * 1024 };
static void keep_line(const wchar_t *format, ...)
{
    va_list args;
    int n;
    if (!kept || kept_used + 1500 >= KEPT_SIZE) return;
    va_start(args, format);
    n = _vsnwprintf(kept + kept_used, 1400, format, args);
    va_end(args);
    if (n < 0) n = 1400;
    kept[kept_used + (size_t)n] = 0;
    kept_used += (size_t)n + 1;
}

static void write_kept(void)
{
    for (size_t at = 0; at < kept_used; at += wcslen(kept + at) + 1) say(L"%s", kept + at);
    kept_used = 0;
}

static void say_thread(DWORD id, const wchar_t *what)
{
    HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
    CONTEXT c;
    wchar_t line[1300];
    size_t used = 0;
    DWORD held;
    BOOL known;

    if (!thread) return;
    memset(&c, 0, sizeof(c));
    c.ContextFlags = CONTEXT_FULL;
    if ((held = SuspendThread(thread)) == (DWORD)-1) { CloseHandle(thread); return; }
    known = GetThreadContext(thread, &c);
    ResumeThread(thread);   /* it's read while it may run: a thread that is stuck stays where it is */
    CloseHandle(thread);
    if (!known) { keep_line(L"STUCK: thread %lu%s: its place isn't known", id, what); return; }
    line[0] = 0;
    for (int i = 0; i < 40; i++) {
        wchar_t name[64], step[160];
        BYTE *base = module_at(c.Rip, name, ARRAYSIZE(name));
        if (base) {
            const char *after = !_wcsicmp(name, L"ntdll.dll") || !_wcsicmp(name, L"kernelbase.dll") || !_wcsicmp(name, L"win32u.dll") ||
                               !_wcsicmp(name, L"kernel32.dll") || !_wcsicmp(name, L"user32.dll") ?
                               export_before(base, (DWORD)(c.Rip - (DWORD64)base)) : NULL;
            wchar_t *dot = wcsrchr(name, L'.');
            if (dot && !_wcsicmp(dot, L".dll")) *dot = 0;
            _snwprintf(step, ARRAYSIZE(step) - 1, after ? L"%s+%llx(%.50S)" : L"%s+%llx", name, c.Rip - (DWORD64)base, after);
        } else {
            unsigned k;
            for (k = 0; k < net_count && net_code[k] != c.Rip; k++) ;
            if (k == net_count && net_count < ARRAYSIZE(net_code)) net_code[net_count++] = c.Rip;
            _snwprintf(step, ARRAYSIZE(step) - 1, L"%llx", c.Rip);
        }
        step[ARRAYSIZE(step) - 1] = 0;
        if (used + wcslen(step) + 4 >= ARRAYSIZE(line)) break;
        used += (size_t)_snwprintf(line + used, ARRAYSIZE(line) - used - 1, i ? L" < %s" : L"%s", step);
        line[used] = 0;
        if (!step_safely(&c)) break;
    }
    if (held) keep_line(L"STUCK: thread %lu%s, suspended %lu times: %s", id, what, held, line);
    else keep_line(L"STUCK: thread %lu%s: %s", id, what, line);
}

/* The loader's lock, taken from a thread that keeps it while others wait. Without this the game stands
 * still for good: each start and end of a thread, each library and most system calls by name need it.
 * The thread is held for the moment, so that it can't leave the lock by itself at the same time. Wine's
 * own critical sections (dlls/ntdll/sync.c): LockCount is one less than the times taken plus those waiting. */
static DWORD paused_thread, paused_since;
static void free_loader(DWORD owner)
{
    HMODULE ntdll = loaded_module(L"ntdll.dll");
    LONG (WINAPI *wake)(CRITICAL_SECTION *) = ntdll ? (LONG (WINAPI *)(CRITICAL_SECTION *))(void *)find_export(ntdll, "RtlpUnWaitCriticalSection", 0) : NULL;
    HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, owner);
    CONTEXT c;
    LONG times = 0;
    int waiting = 0;
    DWORD held = 0;   /* how often others have suspended it */

    if (!wake || !thread || !find_export(ntdll, "wine_get_version", 0) || (held = SuspendThread(thread)) == (DWORD)-1) {
        say(L"RESCUE: not possible here");
        if (thread) CloseHandle(thread);
        return;
    }
    c.ContextFlags = CONTEXT_CONTROL;
    GetThreadContext(thread, &c);   /* returns once it has stopped */
    if (held) {
        /* Somebody suspended it with the lock: it only has to go on until it lets go by itself. Then it's
         * suspended again, as it was found: the one who did it (.NET's collector stops threads that
         * way) may have been waiting for the lock too, and lets it go on when it's done. */
        DWORD start = GetTickCount();
        for (DWORD i = 0; i <= held; i++) ResumeThread(thread);
        while (loader_lock->OwningThread == (HANDLE)(ULONG_PTR)owner && GetTickCount() - start < 500) YieldProcessor();
        for (DWORD i = 0; i < held; i++) SuspendThread(thread);
        paused_thread = owner;
        paused_since = GetTickCount();
        if (loader_lock->OwningThread != (HANDLE)(ULONG_PTR)owner) {
            say(L"RESCUE: thread %lu was suspended with the loader's lock (%lu times): it went on and let go of it", owner, held);
            CloseHandle(thread);
            return;
        }
        SuspendThread(thread);
        GetThreadContext(thread, &c);
    }
    if (loader_lock->OwningThread == (HANDLE)(ULONG_PTR)owner) {
        times = loader_lock->RecursionCount;
        loader_lock->RecursionCount = 0;
        loader_lock->OwningThread = NULL;
        if (times > 1) InterlockedExchangeAdd(&loader_lock->LockCount, 1 - times);
        waiting = InterlockedDecrement(&loader_lock->LockCount) >= 0;
    }
    ResumeThread(thread);
    CloseHandle(thread);
    if (waiting) wake(loader_lock);
    if (times) say(L"RESCUE: the loader's lock was taken from thread %lu (it had it %ld times)", owner, times);
    else say(L"RESCUE: thread %lu let go of it by itself", owner);
}

/* A thread the rescue found suspended: when nobody has let it go on since, nobody will. */
static void wake_paused(void)
{
    HANDLE thread;
    DWORD held;
    if (!paused_thread || GetTickCount() - paused_since < 2000) return;
    if ((thread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, paused_thread))) {
        held = SuspendThread(thread);
        if (held != (DWORD)-1) ResumeThread(thread);
        if (held != (DWORD)-1 && held) {
            for (DWORD i = 0; i < held; i++) ResumeThread(thread);
            say(L"RESCUE: nobody let thread %lu go on: it does now", paused_thread);
        }
        CloseHandle(thread);
    }
    paused_thread = 0;
}

static int stuck_reports;
static HANDLE stuck_ask, stuck_seen;
static volatile DWORD stuck_owner;
static volatile LONG stuck_busy;   /* a report is being written (its .NET names may wait for .NET) */
static void report_stuck(DWORD id)
{
    DWORD own = GetCurrentThreadId();
    HANDLE all;
    THREADENTRY32 one = { .dwSize = sizeof(one) };
    void *guard = AddVectoredExceptionHandler(1, walk_fault);

    net_count = 0;
    if (id) { say_thread(id, L" (it has the loader's lock)"); write_kept(); }
    all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (all != INVALID_HANDLE_VALUE) {
        for (BOOL more = Thread32First(all, &one); more; more = Thread32Next(all, &one))
            if (one.th32OwnerProcessID == GetCurrentProcessId() && one.th32ThreadID != own && one.th32ThreadID != id)
                say_thread(one.th32ThreadID, L"");
        CloseHandle(all);
    }
    SetEvent(stuck_seen);   /* from here on things may move again */
    if (guard) RemoveVectoredExceptionHandler(guard);
    write_kept();
    say(L"STUCK: that was every thread");
    name_net_code(L"STUCK");
    say(L"STUCK: end of the report");
}

/* Ready from the start: no thread can begin while the loader's lock is taken. */
static DWORD WINAPI stuck_reporter(LPVOID unused)
{
    (void)unused;
    for (;;) {
        WaitForSingleObject(stuck_ask, INFINITE);
        report_stuck(stuck_owner);
        stuck_busy = 0;
    }
    return 0;
}

/* The game's first thread: its main one. */
static HANDLE main_thread(void)
{
    HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0), thread = NULL;
    THREADENTRY32 one = { .dwSize = sizeof(one) };
    if (all == INVALID_HANDLE_VALUE) return NULL;
    for (BOOL more = Thread32First(all, &one); more && !thread; more = Thread32Next(all, &one))
        if (one.th32OwnerProcessID == GetCurrentProcessId()) thread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, one.th32ThreadID);
    CloseHandle(all);
    return thread;
}

/* How long a thread has worked, in ms. */
static DWORD worked(DWORD id)
{
    HANDLE thread = OpenThread(THREAD_QUERY_INFORMATION, FALSE, id);
    FILETIME made, ended, kernel, user;
    ULONGLONG time = 0;
    if (!thread) return 0;
    if (GetThreadTimes(thread, &made, &ended, &kernel, &user))
        time = (((ULONGLONG)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime) + (((ULONGLONG)user.dwHighDateTime << 32) | user.dwLowDateTime);
    CloseHandle(thread);
    return (DWORD)(time / 10000);
}

static void look_if_stuck(void)
{
    static DWORD owner, since, before, moved, told, freed, looked;
    static ULONGLONG ran;
    static HANDLE game;
    static int first = 1, runs, rescues;
    DWORD now = GetTickCount(), has = loader_lock ? (DWORD)(ULONG_PTR)loader_lock->OwningThread : 0;
    FILETIME made, ended, kernel, user;
    int stuck = 0;

    if (first) {
        HANDLE thread;
        first = 0;
        game = main_thread();
        moved = now;
        stuck_ask = CreateEventW(NULL, FALSE, FALSE, NULL);
        stuck_seen = CreateEventW(NULL, FALSE, FALSE, NULL);
        kept = VirtualAlloc(NULL, KEPT_SIZE * sizeof(wchar_t), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (!(thread = CreateThread(NULL, 1 << 20, stuck_reporter, NULL, 0, NULL))) stuck_reports = 100;
        else CloseHandle(thread);
    }
    if (now - looked > 3000) { owner = 0; moved = now; }   /* the whole game was paused (the console's home screen), this too */
    looked = now;
    if (!has || has != owner || loader_lock->LockCount < loader_lock->RecursionCount) {   /* free, another's, or nobody waits */
        if (has) before = worked(has);
        owner = has;
        since = now;
    } else if (now - since > 8000) stuck = 1;
    else if (now - since > (rescues && now - freed < 60000 ? 1500u : 4000u)) stuck = worked(has) - before < 200;   /* not one that is loading something big */
    if (game && GetThreadTimes(game, &made, &ended, &kernel, &user)) {
        ULONGLONG time = (((ULONGLONG)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime) + (((ULONGLONG)user.dwHighDateTime << 32) | user.dwLowDateTime);
        if (time > ran + 50000) { if (ran) runs = 1; ran = time; moved = now; }   /* 5 ms of work */
    }
    wake_paused();
    if (stuck) {
        say(L"STUCK: thread %lu has had the loader's lock for %lu s", has, (now - since) / 1000);
        if (stuck_reports < 2 && !stuck_busy) {
            stuck_reports++;
            told = now;
            stuck_owner = has;
            stuck_busy = 1;
            SetEvent(stuck_ask);
            WaitForSingleObject(stuck_seen, 3000);
        }
        if (rescues < 500) { rescues++; free_loader(has); freed = since = GetTickCount(); owner = 0; }
    } else if (runs && now - moved > 25000 && stuck_reports < 2 && !stuck_busy && (!stuck_reports || now - told > 20000)) {
        say(L"STUCK: the game's main thread hasn't run for %lu s", (now - moved) / 1000);
        stuck_reports++;
        told = now;
        stuck_owner = 0;
        stuck_busy = 1;
        SetEvent(stuck_ask);
    }
}

static DWORD WINAPI watch(LPVOID unused)
{
    (void)unused;
    for (unsigned s = 0;; s++) {
        if (s < 1200) EnumWindows(tell_new, 0);
        if (s && (s <= 600 ? s % 30 == 0 : s % 120 == 0)) say(L"(the game still runs, %u s after the start)", s / 2);
        if (s > 60 || (peb() && loaded_module(L"libmono-2.0-x86_64.dll"))) keep_filter();
        look_if_stuck();
        Sleep(500);
    }
    return 0;
}

/* ---- what RPH asks for ---- */

/* RPH looks for the Visual C++ 2015 runtime by the key Microsoft's installer leaves. Wine has the
 * runtime's DLLs itself (PC5 registers them under another key), so the key is added when the
 * DLLs are there. */
static void tell_runtime(void)
{
    static const wchar_t key[] = L"SOFTWARE\\Microsoft\\DevDiv\\vc\\Servicing\\14.0\\RuntimeMinimum";
    DWORD one = 1, have = 0, size = sizeof(have);
    HKEY made;
    HMODULE runtime = LoadLibraryW(L"vcruntime140.dll"), library = LoadLibraryW(L"msvcp140.dll");

    if (!runtime || !library) { say(L"note: no Visual C++ 2015 runtime here"); return; }
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, key, 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &made, NULL)) return;
    if (RegQueryValueExW(made, L"Install", NULL, NULL, (BYTE *)&have, &size) || have != 1) {
        RegSetValueExW(made, L"Install", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
        RegSetValueExW(made, L"Version", 0, REG_SZ, (const BYTE *)L"14.51.36247", sizeof(L"14.51.36247"));
        say(L"the Visual C++ runtime is registered for RPH");
    }
    RegCloseKey(made);
}

/* ---- the start ---- */

static int wait_for_window(const wchar_t *class, DWORD timeout)
{
    DWORD start = GetTickCount();
    while (GetTickCount() - start < timeout) {
        DWORD pid = 0;
        HWND window = FindWindowW(class, NULL);
        if (window && (GetWindowThreadProcessId(window, &pid), pid == GetCurrentProcessId())) return 1;
        Sleep(250);
    }
    return 0;
}

static DWORD WINAPI start(LPVOID unused)
{
    wchar_t exe[MAX_PATH], path[MAX_PATH], host[MAX_PATH], easyhook[MAX_PATH], args[512], argument[1400];
    DWORD delay, result;
    HMODULE kernelbase, hook;
    void *inject, *create;
    HRESULT hr;

    (void)unused;
    GetPrivateProfileStringW(L"Inside", L"Exe", L"RAGEPluginHook.exe", exe, ARRAYSIZE(exe), ini_path);
    GetPrivateProfileStringW(L"Inside", L"Args", L"", args, ARRAYSIZE(args), ini_path);
    delay = (DWORD)GetPrivateProfileIntW(L"Inside", L"DelaySeconds", 90, ini_path);
    _snwprintf(path, ARRAYSIZE(path) - 1, L"%s\\%s", dir, exe);
    path[ARRAYSIZE(path) - 1] = 0;
    _snwprintf(host, ARRAYSIZE(host) - 1, L"%s\\rph_inside_host.dll", dir);
    host[ARRAYSIZE(host) - 1] = 0;
    say(L"---- rph_inside " VERSION L": %s, %lu s after the game's window", path, delay);
    say_file(L"rph_inside.asi");
    say_file(L"rph_inside_host.dll");
    say_file(L"libmono-2.0-x86_64.dll");
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) { say(L"ERROR: %s isn't there", path); return 1; }
    if (GetFileAttributesW(host) == INVALID_FILE_ATTRIBUTES) { say(L"ERROR: rph_inside_host.dll isn't beside GTA5.exe"); return 1; }
    say(wait_for_window(L"grcWindow", 180000) ? L"the game's window is there" : L"no game window after 180 s: going on");
    Sleep(delay * 1000);

    kernelbase = GetModuleHandleW(L"kernelbase.dll");
    create = kernelbase ? (void *)GetProcAddress(kernelbase, "CreateProcessInternalW") : NULL;
    if (!create || !replace(create, (void *)refuse_process)) {
        say(L"ERROR: other programs' starts can't be refused: RPH isn't started");
        return 1;
    }
    _snwprintf(easyhook, ARRAYSIZE(easyhook) - 1, L"%s\\EasyHook64.dll", dir);
    easyhook[ARRAYSIZE(easyhook) - 1] = 0;
    hook = LoadLibraryW(easyhook);
    inject = hook ? (void *)GetProcAddress(hook, "RhInjectLibrary") : NULL;
    say(L"EasyHook64.dll %s", inject && replace(inject, (void *)inject_library) ? L"ready" : L"not used");

    EnumWindows(remember, 0);
    CloseHandle(CreateThread(NULL, 0, watch, NULL, 0, NULL));
    if (!runtime_host()) return 1;
    set_command_line(path, args);
    free_lookups();
    give_library();
    tell_runtime();
    _snwprintf(argument, ARRAYSIZE(argument) - 1, L"%s|%s", path, args);
    argument[ARRAYSIZE(argument) - 1] = 0;
    hr = run_managed(host, L"RphInside.Entry", L"Run", argument, &result);
    say(L"rph_inside_host.dll hr=0x%08lx result=%ld%s", (unsigned long)hr, (long)result,
        SUCCEEDED(hr) && result == 1 ? L" (RPH's start is running)" : L"");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved)
{
    wchar_t *slash;
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        HANDLE once, thread;
        wchar_t name[64];
        DisableThreadLibraryCalls(module);
        /* Two ASI loaders in the game's folder (version.dll and dinput8.dll) would load it twice. */
        _snwprintf(name, ARRAYSIZE(name) - 1, L"rph_inside_%lu", GetCurrentProcessId());
        name[ARRAYSIZE(name) - 1] = 0;
        once = CreateMutexW(NULL, FALSE, name);
        if (!once || GetLastError() == ERROR_ALREADY_EXISTS) return TRUE;
        began = GetTickCount();
        InitializeCriticalSection(&log_lock);
        GetModuleFileNameW(NULL, dir, ARRAYSIZE(dir) - 1);
        if ((slash = wcsrchr(dir, L'\\'))) *slash = 0;
        _snwprintf(log_path, ARRAYSIZE(log_path) - 1, L"%s\\rph_inside.log", dir);
        _snwprintf(ini_path, ARRAYSIZE(ini_path) - 1, L"%s\\rph_inside.ini", dir);
        if ((thread = CreateThread(NULL, 0, start, NULL, 0, NULL))) CloseHandle(thread);
    } else if (reason == DLL_PROCESS_DETACH && began) say(L"the game's process ends here");
    return TRUE;
}
