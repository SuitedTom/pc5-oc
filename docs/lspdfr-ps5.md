# How RAGE Plugin Hook and LSPDFR run in GTA V

For setting it up, see [the guide](../guides/gta-v-lspdfr.md). This page is how it works, for changing it.

On Windows `RAGEPluginHook.exe` (RPH) is a .NET program of its own: it opens GTA V's process, writes into
it and has its library loaded there. On the console a second process beside the game doesn't work (see
[What was tried before](#what-was-tried-before)), so here RPH runs **inside `GTA5.exe`**, as a program
hosted in the game's own process. "The other process" it works on is then the one it is in.

## What happens at a start

1. PC5 starts the game. Before that, `title/pc5_rph.c` puts the launcher beside `GTA5.exe`, when
   `RAGEPluginHook.exe` is there too. Other games never get here.
2. Ultimate ASI Loader (`dinput8.dll`, the player's own) loads `rph_inside.asi`.
3. `rph_inside.asi` waits for the game's window and 90 seconds more, then starts .NET in the process:
   Wine Mono, with `libmono-2.0-x86_64.dll` from the game's folder as its runtime.
4. `rph_inside_host.dll` runs the entry point of `RAGEPluginHook.exe` in an application domain of its own.
5. RPH loads its library into the game, the library hooks the game's drawing, and once story mode has
   loaded, RPH runs `Startup.rphs`, which loads LSPDFR.

Nothing of RPH's or LSPDFR's is changed or part of this repository.

## The pieces

| Piece | What it is |
| --- | --- |
| `title/pc5_rph.c` | Puts the files below into the game's folder. The first three follow the app; `rph_inside.ini` and `Startup.rphs` are the player's and are only written when missing |
| `tools/rph-inside/rph_inside.c` | `rph_inside.asi`: hosts .NET, stands in for what doesn't work in one process, and watches for a freeze |
| `tools/rph-inside/rph_inside_host.cs` | `rph_inside_host.dll`: runs RPH, and answers its first-start windows, which the controller can't reach |
| `patches/wine-mono/` | What Mono needs to run RPH and LSPDFR as .NET Framework does. The patch lists each change and why |
| `patches/prospero-win/0277-*` | Wine reads and writes the title's own memory in the server. RPH writes to "the other process" through `WriteProcessMemory`, which in Wine 11.17 always goes that way |
| `tools/rph-inside/files/` | The finished files, as tried on the console. PC5's build copies them into the app's `pc5/rph` |

What `rph_inside.asi` stands in for:

- **EasyHook** refuses to inject into the process it is in, so its loading step is run directly.
- **Starting programs** is refused from then on. One would end the game, or freeze the console.
- **The loader's lock.** RPH's library waits for RPH in its `DllMain`, which would hold the lock that
  every `LoadLibrary`, `GetProcAddress` and new thread needs. It is let go around that `DllMain`, and
  .NET's own look-ups are answered from what is already loaded when the lock is taken.

## The freeze on the loading screen

Seen once on the console (14.42, 2027-01-01), a few seconds after RPH's library had started. The game's
drawing thread was inside RPH's hook, setting up RPH's text, and waited for the loader's lock in
`LoadLibrary("DWrite.dll")`. RPH's start had that lock and never let go of it. After a minute GTA V's own
watchdog ended the game.

What is done about it, in `rph_inside.c` and the Mono patch:

- **The drawing thread no longer needs the lock there.** What it asks for has been loaded since long
  before, so it gets it without (`free_drawing`). Wine's libraries that it then uses are covered too:
  each looks up its debug functions the first time it runs.
- **A .NET thread that ends lets go of the lock** while it detaches. That was a freeze of its own, found
  while looking for the first.
- **The rescue.** When one thread has kept the lock for 4 seconds while others wait, and isn't working,
  the lock is taken from it. One that is working gets 8 seconds.
- **The report.** The first two times, `rph_inside.log` gets where every thread was (`STUCK` lines).

Not proven: why RPH's start kept the lock. If it happens again, the `STUCK` lines say so.

## Reading `rph_inside.log`

It is beside `GTA5.exe`, in the zip of a game's **Get log**, and grows with each start. A start begins
with the launcher's version and each file's size and CRC-32, which tell which build somebody has.

| Line | Meaning |
| --- | --- |
| `the game is … RPH is …` | Their versions |
| `RPH SAYS:` | What RPH's own windows say, its errors too |
| `WAITING: RPH's disclaimer` | `AcceptDisclaimer=1` is missing in `rph_inside.ini` |
| `REFUSED: a start of another program` | Normal, for `conhost.exe` |
| `RPH's library has started: well` | RPH is in the game. `RagePluginHook.log` goes on from there |
| `STUCK`, `RESCUE` | A freeze was noticed, and ended |
| `CRASH` | The game crashed, with where |

`rph_inside.ini` has `AcceptDisclaimer`, `DelaySeconds` (90), `Update` (0 keeps launcher files of your
own in place) and, for trying things, `Exe`, `Args` and `PressButtons`.

## Changing it

```sh
tools/rph-inside/build.sh launcher <Wine Mono's mono-2.0 folder>   # rph_inside.asi, rph_inside_host.dll
tools/rph-inside/build.sh mono                                     # libmono-2.0-x86_64.dll
```

Raise `VERSION` in `rph_inside.c` with each change. To try a build without making the app again, put its
files beside `GTA5.exe` with `Update=0` in `rph_inside.ini`. `tests/test_pc5.c` (`test_rph`) checks which
files go where.

What has been tried on the console: GTA V Legacy 1.0.3889.0, RPH 1.131.1424.17745 and LSPDFR 0.4.9 (Build
9695) on firmware 14.42, for twenty minutes, twelve of them on duty: a holdup, an ambulance, and a
pursuit with air support. Not yet: other RPH plugins, callout packs, other firmwares.

## What was tried before

RPH was first started as a process of its own beside the game, hidden, the way PC5 can start the programs
a game asks for (`title/pc5_children.c`, off for every game). On 14.42 that froze the console, or ended the
game's threads within two seconds of the second process loading the same system modules. Giving that
process its own copies of the modules (73 MB) didn't help: the screen went black. The code for it was taken
out again; it is in the history at `971382e`.
