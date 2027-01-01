# LSPDFR / RAGE Plugin Hook on GTA V Legacy (PS5 / PC5)

This guide covers the PC5 changes, companion ASI tools, and staged test plan for running **LSPDFR** on **GTA V Legacy (story mode, offline)** under Wine 11.17 + Wine Mono 11.3.0 on PS5.

## How it works

1. **`GTA5.exe` stays the main title process** so it keeps Vulkan/DXVK (all `pc5child` processes run with `winevulkan=d`).
2. **`rph_launcher.asi`** (loaded via Ultimate ASI Loader `dinput8.dll`) runs on a background thread inside `GTA5.exe`, waits for `grcWindow`, and calls `CreateProcessW` on `RAGEPluginHook.exe` (attach mode).
3. **Wine patch 1130** (`patches/prospero-win/0276-*`) exempts `"ragepluginhook"` from `ps5_hand_off()` (so launching it does **not** close `GTA5.exe`) and allowlists it in `ps5_spawn_allowed()` (so it spawns as a hidden `pc5child` with `PW_CHILD=1`).
4. **`title/pc5_game.c`** keeps `PW_PC5_CHILDREN` defaulting to `"0"` for every game, and allowlists `PW_PC5_CHILDREN` in `pc5_game_env_name_ok()` so a game can opt in via `pc5/env.txt`.
5. **`title/pc5_children.c`** exempts `RAGEPluginHook.exe` from the 20-minute `HIDDEN_S` kill timeout while keeping `READY_S` (60 s load check) and normal cleanup on title exit.
6. **Wine patch 1131** (`patches/prospero-win/0277-*`) handles cross-process `read_process_memory` / `write_process_memory` targeting the title process (`process->unix_pid == getpid()`) inside `wineserver.prx` using a single lazily created, mutex-guarded `O_NONBLOCK` pipe pair in 4096-byte chunks:
   - The kernel validates addresses and returns `EFAULT` on unmapped, `PROT_NONE`, or read-only pages instead of crashing `wineserver`.
   - Never acquires `ntdll`'s `virtual_mutex`, avoiding deadlocks when a Wine thread calls `wineserver` while holding `virtual_mutex`.
   - Wine's `WriteProcessMemory` already handles remote `NtProtectVirtualMemory` via APC for non-writable pages.
7. **Each program beside the game gets its own copies of Wine's modules** (`title/pc5_children.c`, `title/child/pc5child.c`, `patches/prospero-win/0278-*`). Before it starts one, the title copies the `.prx` files and `libc.prx` (73 MB) to `/data/prospero-win/run/modules-<n>/`, or only checks them when they are there already. If that fails, the program doesn't start and the game goes on.

## Problems found on the console (firmware 14.42)

| Build | What happened | Cause | Fix |
| --- | --- | --- | --- |
| v2.7.4.5 | The console froze about a second after `RAGEPluginHook.exe` was handed to elfldr; the loader never said hello | `pc5child.elf` was built with payload SDK v0.42, which has no kernel offsets past 13.60 | Built with the SDK that knows 14.42 (`tools/build.sh`) |
| v2.7.4.6 | The loader ran and Wine connected to the server; within 2 seconds GTA V's threads ended with stack overflows and the game hung | Execute faults on the page of `ntdll.prx` with `__wine_syscall_dispatcher`, from the moment the second process loaded the same file. Likely the console taking a module's code from the first process; not proven | Item 7 above. Not tested on the console yet |

## Build-machine steps (not runnable in a bare repo checkout)

1. **Rebuild PC5 / `prospero-win` (`tools/build.sh`)**:
   - Patch `0276` uses verified context from `0127`, `0220`, and `0263`.
2. **Build the ASI tools**:
   ```sh
   chmod +x tools/rph-launcher/build.sh
   ./tools/rph-launcher/build.sh
   ```
   Requires `x86_64-w64-mingw32-gcc` (and `mcs` or `csc` to compile `clr_probe_payload.dll`). Outputs land in `tools/rph-launcher/dist/`.

## Game-prefix setup

1. **Verify GTA V & RPH compatibility**:
   - Ensure your RAGE Plugin Hook build supports your exact `GTA5.exe` Legacy build.
   - Disable BattlEye (story mode offline).
   - Install Ultimate ASI Loader as `dinput8.dll` in the GTA V root folder.
2. **Enable child processes & eager commit** in `<prefix>/pc5/env.txt`:
   ```ini
   PW_PC5_CHILDREN=1
   WINE_PS5_DEMAND_COMMIT=0
   ```
   `WINE_PS5_DEMAND_COMMIT=0` ensures committed pages are mapped rather than left `PROT_NONE` (`VPROT_DEMAND`) when the in-server pipe reads/writes them.
3. **Ensure Wine Mono is staged**:
   - `beside_dotnet()` only scans root-level `.dll` files for `mscoree.dll` imports.
   - Either launch `RAGEPluginHook.exe` once so PC5 writes `pc5/mono-<ver>/.complete`, **or** keep `clr_probe_payload.dll` in the GTA V root folder.
4. **Configure RPH for headless attach mode** (copy from `tools/rph-launcher/`):
   - `RAGEPluginHook.ini` (from `RAGEPluginHook.ini.example`)
   - `Startup.rphs` (from `Startup.rphs.example`)
   - `rph_launcher.ini` (from `rph_launcher.ini.example`, optional)

## Staged test order

1. **Stage 1 — Pre-check (desktop)**: Confirm exact `GTA5.exe` build, RPH version, and whether RPH's injected module is pure IL or mixed-mode.
2. **Stage 2 — Desktop Wine sanity check**: Run Wine 11.17 + Wine Mono 11.3.0 in attach mode with `WINEDEBUG=+server,+loaddll,+module`. Verify whether RPH needs to stay alive after injection (test killing RPH once loaded).
3. **Stage 3 — PS5 CLR hosting probe (no RPH)**: Copy `clr_probe.asi` + `clr_probe_payload.dll` beside `dinput8.dll`, launch GTA V, and verify `clr_probe.log` prints `hr=0x00000000 ret=42` and `clr_probe_managed.log` exists. Remove `clr_probe.asi` once confirmed.
4. **Stage 4 — RPH as a child process**: Add `rph_launcher.asi`, enable `PW_PC5_CHILDREN=1`, launch GTA V. Check `rph_launcher.log` for `SUCCESS: spawned pid=...` and confirm `GTA5.exe` stays running (no hand-off) and RPH survives past 20 minutes.
5. **Stage 5 — Cross-process memory R/W**: Confirm patch `0277` enables RPH to read/write `GTA5.exe` without `STATUS_ACCESS_DENIED` or `wineserver` deadlock.
6. **Stage 6 — Hook → LSPDFR**: Test minimal RPH load, then `Startup.rphs` loading `LSPD First Response.dll`.

## Logs to collect

All inside the GTA V root folder unless noted:

- `clr_probe.log` / `clr_probe_managed.log` — Stage 3 CLR hosting results.
- `rph_launcher.log` — Stage 4 window detection, `CreateProcessW` result, PID, and `GetLastError()`.
- `RagePluginHook.log` — RPH attach/injection/plugin loading log.
- PC5 title log — look for `PC5 programs:` lines (child spawn, ready, exit) and `PC5 env.txt set=` confirming `PW_PC5_CHILDREN` and `WINE_PS5_DEMAND_COMMIT` applied.

## Disable / rollback

- Remove `PW_PC5_CHILDREN=1` from `<prefix>/pc5/env.txt` (returns child processes to off for that game), and/or remove `rph_launcher.asi` from the GTA V folder.
- All other games are unaffected by default because `PW_PC5_CHILDREN` still defaults to `"0"`.
