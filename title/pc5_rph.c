/* SPDX-License-Identifier: GPL-3.0-or-later */
/* PC5: RAGE Plugin Hook's launcher put into GTA V's folder (pc5_rph.h). */
#include "pc5_rph.h"
#include "pc5.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static char chunks[2][32768];   /* once, at a game's start */

/* name in the folder dir, in any case, as Windows finds it: 1 and its path. 0 when it isn't
 * there, with the path it would have. */
static int beside(const char *dir, const char *name, char *out, size_t size)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int found = 0;

    while (d && !found && (e = readdir(d)))
        if (!strcasecmp(e->d_name, name)) found = !pc5_format(out, size, "%s/%s", dir, e->d_name);
    if (d) closedir(d);
    if (!found && pc5_format(out, size, "%s/%s", dir, name)) out[0] = 0;
    return found;
}

static int same_content(const char *one, const char *other)
{
    FILE *a = fopen(one, "rb"), *b = a ? fopen(other, "rb") : NULL;
    int same = a && b, more = same;

    while (more) {
        size_t got = fread(chunks[0], 1, sizeof(chunks[0]), a), also = fread(chunks[1], 1, sizeof(chunks[1]), b);
        same = got == also && !memcmp(chunks[0], chunks[1], got) && !ferror(a) && !ferror(b);
        more = same && got == sizeof(chunks[0]);
    }
    if (a) fclose(a);
    if (b) fclose(b);
    return same;
}

/* from's content at to, whole or not at all. */
static int put(const char *from, const char *to)
{
    char part[PC5_PATH];
    FILE *in, *out;
    size_t got;
    int ok;

    if (!to[0] || pc5_format(part, sizeof(part), "%s.pc5-part", to)) return -1;
    in = fopen(from, "rb");
    out = in ? fopen(part, "wb") : NULL;
    ok = in && out;
    while (ok && (got = fread(chunks[0], 1, sizeof(chunks[0]), in)) > 0) ok = fwrite(chunks[0], 1, got, out) == got;
    ok = ok && !ferror(in);
    if (in) fclose(in);
    if (out) ok = !fclose(out) && ok;
    if (ok && !rename(part, to)) return 0;
    if (out) unlink(part);
    return -1;
}

/* Update=0 in rph_inside.ini: the player keeps launcher files of their own. */
static int keeps_own(const char *ini)
{
    Pc5Buf text = { 0 };
    int own = 0;

    if (!pc5_read_file(ini, &text, 65536) && !pc5_buf_terminate(&text))
        for (const char *line = (const char *)text.data; line && *line; line = (line = strchr(line, '\n')) ? line + 1 : NULL) {
            line += strspn(line, " \t");
            if (strncasecmp(line, "Update", 6)) continue;
            const char *value = line + 6 + strspn(line + 6, " \t");
            if (*value == '=') own = value[1 + strspn(value + 1, " \t")] == '0';
        }
    pc5_buf_free(&text);
    return own;
}

int pc5_rph_files(const char *app, const char *game_dir, char *told, size_t size)
{
    static const char *const launcher[] = { "rph_inside.asi", "rph_inside_host.dll", "libmono-2.0-x86_64.dll" };
    char from[PC5_PATH], to[PC5_PATH], plugins[PC5_PATH], wrong[PC5_NAME] = "";
    int copied = 0, own;

    if (size) told[0] = 0;
    if (!app || !game_dir || !beside(game_dir, "GTA5.exe", to, sizeof(to)) ||
        !beside(game_dir, "RAGEPluginHook.exe", to, sizeof(to)))
        return 0;

    own = beside(game_dir, "rph_inside.ini", to, sizeof(to)) && keeps_own(to);
    for (size_t i = 0; i < sizeof(launcher) / sizeof(launcher[0]); i++) {
        const int there = beside(game_dir, launcher[i], to, sizeof(to));
        if (there && own) continue;
        if (pc5_format(from, sizeof(from), "%s/pc5/rph/%s", app, launcher[i])) return -1;
        if (there && same_content(from, to)) continue;
        if (put(from, to)) pc5_copy(wrong, sizeof(wrong), launcher[i]);
        else copied++;
    }

    /* The player's two: a start for each, when there is none. */
    for (int i = 0; i < 2; i++) {
        const char *name = i ? "Startup.rphs" : "rph_inside.ini";
        if (i && (!beside(game_dir, "plugins", plugins, sizeof(plugins)) ||
                  !beside(plugins, "LSPD First Response.dll", to, sizeof(to))))
            continue;   /* without LSPDFR there is nothing for RAGE Plugin Hook to load */
        if (beside(game_dir, name, to, sizeof(to))) continue;
        if (pc5_format(from, sizeof(from), "%s/pc5/rph/%s", app, name)) return -1;
        if (put(from, to)) pc5_copy(wrong, sizeof(wrong), name);
        else copied++;
    }

    if (wrong[0]) snprintf(told, size, "ERROR: %s can't be written", wrong);
    else if (copied) snprintf(told, size, "%d file%s put into the game's folder", copied, copied == 1 ? "" : "s");
    else snprintf(told, size, "%s", own ? "left as it is (Update=0 in rph_inside.ini)" : "up to date");
    if (!beside(game_dir, "dinput8.dll", to, sizeof(to))) {   /* only said: an ASI loader has other names too */
        const size_t at = strlen(told);
        if (at < size) snprintf(told + at, size - at, "; no dinput8.dll (Ultimate ASI Loader) to load it");
    }
    return wrong[0] ? -1 : copied;
}
