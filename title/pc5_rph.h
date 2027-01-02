/* SPDX-License-Identifier: GPL-3.0-or-later */
/* PC5: RAGE Plugin Hook, and with it LSPDFR, in GTA V (docs/lspdfr-ps5.md; for players,
 * guides/gta-v-lspdfr.md). On Windows RAGEPluginHook.exe is a program of its own beside the
 * game, which the console can't run next to one. The app's pc5/rph has a launcher that runs it
 * inside GTA5.exe instead (tools/rph-inside); this puts it into the game's folder. */
#ifndef PC5_RPH_H
#define PC5_RPH_H

#include <stddef.h>

/* The launcher's files in game_dir, the folder of the game's program, before the game starts.
 * Only with both GTA5.exe and RAGEPluginHook.exe there: every other game is left alone, and so
 * is GTA V once RAGEPluginHook.exe is renamed or gone.
 * - rph_inside.asi, rph_inside_host.dll and libmono-2.0-x86_64.dll are this app's: copied when
 *   missing or different, so they follow PC5's updates. Update=0 in rph_inside.ini keeps the
 *   ones that are there.
 * - rph_inside.ini, and Startup.rphs when LSPDFR is in plugins, are the player's: copied only
 *   when missing, never changed.
 * What was done goes to told, for the log ("" when the folder isn't one of these). Returns the
 * number of files copied, or -1 when one couldn't be (the game starts all the same). */
int pc5_rph_files(const char *app, const char *game_dir, char *told, size_t size);

#endif
