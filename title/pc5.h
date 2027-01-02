/* SPDX-License-Identifier: GPL-3.0-or-later */
/* PC5: a launcher for PC games on the PS5, on top of prospero-win.
 *
 * This header holds what every part of the title shares: limits, memory,
 * byte buffers, images, files and SHA-256. Everything here is plain C11 and
 * POSIX, so the same code runs in the host tests and on the console. */
#ifndef PC5_H
#define PC5_H
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

/* PC5 Private's own version. Its last number is the Build run's on GitHub (tools/build.sh gives
 * it, from PC5_BUILD_NUMBER), so each build is newer than the one before and the updater
 * (pc5_update.h) can tell. A build made by hand is 1.0.0. */
#ifndef PC5_VERSION
#define PC5_VERSION "1.0.0"
#endif
/* The PC5 it is made from (github.com/bornaradusin/PC5). Raise it when that one's changes are
 * taken over. */
#define PC5_BASE_VERSION "2.7.4"
/* Where PC5 Private is on GitHub: its releases, its guides, its source. */
#define PC5_OWN_REPO "SuitedTom/pc5-oc"
#define PC5_OWN_PAGE "https://github.com/" PC5_OWN_REPO
#ifndef PC5_TITLE_ID
#define PC5_TITLE_ID "PPSA99018"
#endif
/* PC5 Private updates itself from its own releases (pc5_update.h). 0 leaves that out. */
#ifndef PC5_SELF_UPDATE
#define PC5_SELF_UPDATE 1
#endif
/* What this private build leaves out, and what it adds. The host tests build the other way
 * round (tests/test.sh), so the code left out keeps being checked.
 * PC5_REPORTS: reports on GitHub, and everything sent to PC5's results server (game results,
 * log ends, the heartbeat, detailed logs). PC5_STORES: Steam, GOG and Epic accounts, their
 * libraries and downloads, and Steam Online (the Steam emulator stays). PC5_COMPAT_LIST: the
 * game compatibility list, its tab and its settings. PC5_EASY_LOGS: the web page is always
 * on, and a game's menu has Get log. */
#ifndef PC5_REPORTS
#define PC5_REPORTS 0
#endif
#ifndef PC5_STORES
#define PC5_STORES 0
#endif
#ifndef PC5_COMPAT_LIST
#define PC5_COMPAT_LIST 0
#endif
#ifndef PC5_EASY_LOGS
#define PC5_EASY_LOGS 1
#endif

enum {
    PC5_PATH = 1024,     /* a path on the console */
    PC5_NAME = 96,       /* a game's name, as a profile allows it (95 bytes) */
    PC5_ID = 64,         /* a profile id (63 bytes) */
    PC5_MAX_GAMES = 128, /* the library (prospero-win holds as many, patch 0001) */
    PC5_ERROR = 256,
};

/* ---- memory ---------------------------------------------------------------
 * The title's heap is small (prospero-win maps its large buffers itself), so
 * blocks of 64 KiB and more get pages of their own. */
void *pc5_alloc(size_t size);            /* zeroed; NULL when out of memory */
void *pc5_realloc(void *block, size_t size);
void pc5_free(void *block);

/* ---- threads ------------------------------------------------------------------
 * The console gives a new thread 64 KiB of stack, too little for paths and buffers on it;
 * PC5's threads get PC5_THREAD_STACK. 0, or the error pthread_create gave. */
enum { PC5_THREAD_STACK = 256 * 1024 };
int pc5_thread_start(pthread_t *thread, void *(*main)(void *), void *arg, int detached);

/* ---- byte buffers ----------------------------------------------------------- */
typedef struct Pc5Buf {
    uint8_t *data;
    size_t len, cap;
} Pc5Buf;

int pc5_buf_reserve(Pc5Buf *buf, size_t extra);   /* 0, or -1 out of memory */
int pc5_buf_put(Pc5Buf *buf, const void *data, size_t size);
int pc5_buf_puts(Pc5Buf *buf, const char *text);
int pc5_buf_printf(Pc5Buf *buf, const char *format, ...) __attribute__((format(printf, 2, 3)));
/* Ends the text with a 0 byte that len does not count. */
int pc5_buf_terminate(Pc5Buf *buf);
void pc5_buf_free(Pc5Buf *buf);

/* ---- a download, a piece at a time ----------------------------------------------- */
typedef struct Pc5Sink {
    void *context;
    /* Before the first piece: the body's length when the server says it (0 when it
     * doesn't). 0, or -1 to stop. */
    int (*begin)(void *context, uint64_t length);
    /* A piece of the body: 0, or -1 to stop. */
    int (*write)(void *context, const void *data, size_t size);
    /* Asked between pieces: non-zero stops the download (NULL: never). */
    int (*stop)(void *context);
} Pc5Sink;

/* ---- images ------------------------------------------------------------------
 * Pixels are 0xAARRGGBB, which is B, G, R, A in memory: the console's BGRX
 * frame. */
typedef struct Pc5Image {
    int w, h;
    uint32_t *px;
} Pc5Image;

int pc5_image_new(Pc5Image *image, int w, int h);  /* zeroed; 0 or -1 */
void pc5_image_free(Pc5Image *image);

/* ---- files ---------------------------------------------------------------------- */
int pc5_join(char *out, size_t size, const char *a, const char *b);   /* a/b; -1 if too long */
int pc5_is_dir(const char *path);
int pc5_is_file(const char *path);
int pc5_exists(const char *path);                 /* anything, links not followed */
int pc5_mkdirs(const char *path);                 /* mkdir -p */
/* The whole file, up to max bytes (more is an error); text gets a 0 byte. */
int pc5_read_file(const char *path, Pc5Buf *out, size_t max);
/* Written through path.part, flushed and renamed into place. */
int pc5_write_file(const char *path, const void *data, size_t size);
/* Free bytes on the file system that holds path; -1 if unknown. */
int pc5_free_bytes(const char *path, uint64_t *bytes);

/* ---- SHA-256 ---------------------------------------------------------------------- */
typedef struct Pc5Sha256 {
    uint32_t state[8];
    uint64_t bytes;
    uint8_t block[64];
    size_t used;
} Pc5Sha256;

void pc5_sha256_init(Pc5Sha256 *sha);
void pc5_sha256_update(Pc5Sha256 *sha, const void *data, size_t size);
void pc5_sha256_final(Pc5Sha256 *sha, uint8_t digest[32]);
/* SHA-256 is taken with the CPU's SHA instructions (SHA-NI: the console's CPU has them) where
 * the CPU says it has them, else with portable C. For the tests: way 0 always the C; 1 (or -1,
 * as PC5 chooses) the instructions when the CPU has them, else the C. The way now used: 0 the
 * C, 1 the instructions. */
int pc5_sha256_way(int way);

/* ---- text ---------------------------------------------------------------------- */
/* text copied into out, cut to fit (always 0-terminated). */
void pc5_copy(char *out, size_t size, const char *text);
/* snprintf that reports truncation: 0, or -1 when out was too small. */
int pc5_format(char *out, size_t size, const char *format, ...) __attribute__((format(printf, 3, 4)));
/* "23.4 GB", "512 MB", "18 KB". */
void pc5_size_text(uint64_t bytes, char *out, size_t size);
/* ASCII lower case of one byte. */
static inline int pc5_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int pc5_casecmp(const char *a, const char *b);
int pc5_ends_with_ci(const char *text, const char *suffix);
/* UTF-8 text as UTF-16 units (surrogate pairs above U+FFFF) into out, at most size - 1 of
 * them and a 0; a malformed byte becomes U+FFFD. The units written, without the 0. */
size_t pc5_utf16_from_utf8(uint16_t *out, size_t size, const char *text);
/* UTF-16 units up to a 0 as UTF-8 into out, cut before a character that doesn't fit
 * (always 0-terminated); an unpaired surrogate becomes U+FFFD. */
void pc5_utf8_from_utf16(char *out, size_t size, const uint16_t *text);

#endif
