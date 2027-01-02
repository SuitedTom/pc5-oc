/* SPDX-License-Identifier: GPL-3.0-or-later */
/* PC5's host check of Wine patch 1132: when a game ends itself, its sound is out of the
 * console's sound library before Wine ends the thread that plays it, and the title gets to its
 * exit handlers, which go back to PC5. tests/test.sh takes NtTerminateProcess from Wine's
 * dlls/ntdll/unix/process.c with prospero-win's patches applied, as the console compiles it,
 * into exit_funcs.c; the exit hook, the sound's gate and the log are prospero-win's own.
 *
 * The console is made up: a sound library that takes 5.3 ms a grain and in which no thread can
 * be ended (the process stops there, as the title did), and a server that ends every other
 * thread with a signal. Each ending runs in a process of its own. */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winternl.h"
#include "pw_wine_sink.h"
#include "pw_sound_gate.h"
#include "pw_diagnostics.h"
#include "ps5log/ps5log.h"

/* --- the console --------------------------------------------------------- */

enum { DIED_IN_SOUND = 40, NO_MENU = 41, STUCK = 42 };
static pthread_t mixer, second;
static int have_second;
static __thread volatile sig_atomic_t in_library;
static volatile unsigned long grains, refused_grains;

static void port_output(void)
{
    struct timespec grain = { 0, 5333000 };
    in_library = 1;
    while (nanosleep(&grain, &grain) && errno == EINTR) {}
    in_library = 0;
}

/* Wine's quit_handler: the thread ends where it is. */
static void quit_handler(int sig)
{
    (void)sig;
    if (in_library) _exit(DIED_IN_SOUND);
    pthread_exit(NULL);
}

/* No network for the log (ps5log.h). */
int ps5log_line(const char *level, const char *text) { (void)level; (void)text; return 0; }
int ps5log_enabled(void) { return 1; }
int ps5log_reconnect(void) { return 0; }
void ps5log_close(const char *reason) { (void)reason; }
int ps5log_raw(const void *bytes, size_t length) { (void)bytes; (void)length; return 0; }

/* --- the title (native/wine64_main.c's, with the made-up port) ------------ */

static PwSoundGate gate;
static int *menu;      /* shared with the test: the exit handlers were reached */

static int title_audio(void *context, const int16_t *frames)
{
    (void)context; (void)frames;
    if (!pw_sound_gate_enter(&gate)) { refused_grains++; return -1; }
    port_output();
    pw_sound_gate_leave(&gate);
    grains++;
    return 0;
}

static void title_ending(int stage, int exit_code)
{
    if (stage == PW_WINE_EXIT_ENDING) {
        int waited = pw_sound_gate_stop(&gate, 500);
        pw_diagnostics_log("PW_WINE64 game ending code=0x%08x sound=%s waited_ms=%d", (unsigned)exit_code,
                           waited < 0 ? "still-playing" : "stopped", waited);
    } else if (stage == PW_WINE_EXIT_THREADS_ENDED) {
        pw_diagnostics_log("PW_WINE64 game ending threads=ended");
    } else {
        pw_sound_gate_open(&gate);
        pw_diagnostics_log("PW_WINE64 game ending refused: it goes on");
    }
    pw_diagnostics_flush(500);
}

static void title_exit(void) { *menu = 1; }

/* Wine's mixer_loop: a grain the title refuses is waited for instead. */
static void *mixer_loop(void *arg)
{
    static int16_t frames[2 * PW_WINE_AUDIO_GRAIN];
    (void)arg;
    for (;;) if (pw_wine_audio_output(frames)) usleep(5333);
    return NULL;
}

/* --- Wine ----------------------------------------------------------------- */

#define OWN_HANDLE   ((HANDLE)0x44)     /* a real handle to this process */
#define OTHER_HANDLE ((HANDLE)0x48)     /* another process */
#undef GetCurrentProcess
#define GetCurrentProcess() ((HANDLE)~(ULONG_PTR)0)
#undef GetCurrentThreadId
#define GetCurrentThreadId() 0x24
#define wine_server_obj_handle(handle) (handle)
struct request { HANDLE handle; int exit_code; };
struct reply { int self; };
#define SERVER_START_REQ(name) do { struct request request_ = { 0 }, *req = &request_; struct reply reply_ = { 0 }, *reply = &reply_;
#define SERVER_END_REQ } while (0)
#define wine_server_call(request) server_terminate(request, reply)

static BOOL process_exiting;
static int refuse;
static pthread_mutex_t server = PTHREAD_MUTEX_INITIALIZER;

BOOL ps5_is_mw4_process(void) { return FALSE; }
static void write_gather_flush(void) {}
static DECLSPEC_NORETURN void exit_process(int status) { exit(status); }

NTSTATUS WINAPI NtCompareObjects(HANDLE first, HANDLE second)
{
    return first == OWN_HANDLE && second == GetCurrentProcess() ? STATUS_SUCCESS : STATUS_NOT_SAME_OBJECT;
}

static unsigned int server_terminate(struct request *req, struct reply *reply)
{
    static int ended;
    if (req->handle == OTHER_HANDLE) return STATUS_SUCCESS;
    if (refuse) return STATUS_ACCESS_DENIED;
    /* a thread in a request has the signal blocked, as Wine's have */
    sigset_t quit, old;
    sigemptyset(&quit); sigaddset(&quit, SIGQUIT);
    pthread_sigmask(SIG_BLOCK, &quit, &old);
    pthread_mutex_lock(&server);
    if (!ended) {
        ended = 1;
        pthread_kill(mixer, SIGQUIT);
        if (have_second && !pthread_equal(second, pthread_self())) pthread_kill(second, SIGQUIT);
    }
    pthread_mutex_unlock(&server);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    usleep(12000);   /* the signals arrive */
    reply->self = 1;
    return STATUS_SUCCESS;
}

#include "exit_funcs.c"

/* --- the endings ---------------------------------------------------------- */

enum ending { EXIT_PROCESS, TERMINATE_SELF, TERMINATE_REAL_HANDLE, TWO_AT_ONCE, DIES_AFTER, REFUSED, OTHER_PROCESS };
static char root[] = "/tmp/pc5-exit.XXXXXX";

static void *end_too(void *arg) { (void)arg; NtTerminateProcess(GetCurrentProcess(), 7); return NULL; }

static void *stuck(void *arg) { (void)arg; sleep(10); _exit(STUCK); }

static void child(enum ending how, int hook, unsigned delay)
{
    struct sigaction action;
    pthread_t watch;

    memset(&action, 0, sizeof(action));
    action.sa_handler = quit_handler;
    sigaction(SIGQUIT, &action, NULL);
    if (!freopen("/dev/null", "w", stderr)) _exit(NO_MENU);   /* Wine's own exit code line */
    pthread_create(&watch, NULL, stuck, NULL);
    if (pw_diagnostics_open(root, "test", "game", 0)) _exit(NO_MENU);
    atexit(title_exit);
    pw_wine_set_audio_sink(title_audio, NULL);
    if (hook) pw_wine_set_exit_hook(title_ending);
    pthread_create(&mixer, NULL, mixer_loop, NULL);
    usleep(12000 + delay);

    switch (how) {
    case EXIT_PROCESS:             /* RtlExitUserProcess: the other threads, then the process */
        NtTerminateProcess(0, 3);
        NtTerminateProcess(GetCurrentProcess(), 3);
        break;
    case TERMINATE_SELF: NtTerminateProcess(GetCurrentProcess(), 3); break;
    case TERMINATE_REAL_HANDLE: NtTerminateProcess(OWN_HANDLE, 3); break;
    case TWO_AT_ONCE:
        have_second = 1;
        pthread_create(&second, NULL, end_too, NULL);
        NtTerminateProcess(GetCurrentProcess(), 3);
        break;
    case DIES_AFTER:               /* the log has both lines though the process goes at once */
        NtTerminateProcess(0, 3);
        _exit(0);
    case REFUSED: case OTHER_PROCESS: {
        unsigned long before;
        refuse = how == REFUSED;
        NtTerminateProcess(how == REFUSED ? OWN_HANDLE : OTHER_HANDLE, 3);
        before = grains;
        usleep(60000);
        _exit(grains > before + 2 && (how == REFUSED || !refused_grains) ? 0 : NO_MENU);
    }
    }
    _exit(NO_MENU);
}

static int run(enum ending how, int hook, unsigned delay)
{
    int status;
    pid_t pid;

    *menu = 0;
    fflush(stdout);
    if (!(pid = fork())) child(how, hook, delay);
    if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status)) return -1;
    return WEXITSTATUS(status);
}

static int fails;
#define CHECK(c) do { if (!(c)) { printf("test_wine_exit: failed: %s (line %d)\n", #c, __LINE__); fails++; } } while (0)

/* Where the newest session's log has text, or -1. */
static int logged(const char *text)
{
    char command[256], line[4096];
    size_t got;
    FILE *file;

    snprintf(command, sizeof(command), "cat \"$(ls -t %s/logs/*.log | head -1)\"", root);
    if (!(file = popen(command, "r"))) return -1;
    got = fread(line, 1, sizeof(line) - 1, file);
    pclose(file);
    line[got] = 0;
    char *at = strstr(line, text);
    return at ? (int)(at - line) : -1;
}

int main(void)
{
    static const struct { enum ending how; int code; const char *name; } exits[] = {
        { EXIT_PROCESS, 3, "ExitProcess" }, { TERMINATE_SELF, 3, "TerminateProcess" },
        { TERMINATE_REAL_HANDLE, 3, "TerminateProcess, a real handle" },
    };
    char command[64];
    int died = 0;

    if (!mkdtemp(root)) return 1;
    menu = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANON, -1, 0);

    /* Without the hook, as before patch 1132, the thread is ended in the sound library. */
    for (unsigned i = 0; i < 12; i++) died += run(EXIT_PROCESS, 0, i * 440) == DIED_IN_SOUND && !*menu;
    CHECK(died >= 10);

    for (size_t e = 0; e < sizeof(exits) / sizeof(exits[0]); e++)
        for (unsigned i = 0; i < 24; i++) {
            int got = run(exits[e].how, 1, i * 223);
            if (got != exits[e].code || !*menu)
                printf("test_wine_exit: %s: status %d, back in PC5 %d\n", exits[e].name, got, *menu);
            CHECK(got == exits[e].code && *menu);
        }
    for (unsigned i = 0; i < 24; i++) {
        int got = run(TWO_AT_ONCE, 1, i * 223);
        CHECK((got == 3 || got == 7) && *menu);
    }

    CHECK(run(DIES_AFTER, 1, 1000) == 0);
    int stopped = logged("PW_WINE64 game ending code=0x00000003 sound=stopped waited_ms="), ended = logged("PW_WINE64 game ending threads=ended");
    CHECK(stopped > 0 && ended > stopped);

    CHECK(run(REFUSED, 1, 0) == 0);        /* the game goes on, with its sound */
    CHECK(run(OTHER_PROCESS, 1, 0) == 0);  /* ending another process doesn't stop it */
    CHECK(logged("game ending") < 0);

    snprintf(command, sizeof(command), "rm -rf %s", root);
    if (system(command)) fails++;
    if (fails) return 1;
    printf("test_wine_exit: a game that ends itself goes back to PC5, its sound stopped first: passed\n");
    return 0;
}
