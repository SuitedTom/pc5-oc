# GTA V Legacy with LSPDFR

Play as a police officer in GTA V's story mode, on the PS5 itself: patrols, callouts, pursuits and
backup. This is the real [LSPDFR](https://www.lcpdfr.com/lspdfr/), running on RAGE Plugin Hook (RPH),
the program it needs on a PC too.

> [!IMPORTANT]
> Story mode only. Never go online with it.

**Tested with**

| | Version |
| --- | --- |
| PS5 firmware | 14.42 |
| GTA V Legacy | 1.0.3889.0 |
| LSPDFR | 0.4.9 (Build 9695) |
| RAGE Plugin Hook | 1.131.1424.17745, the one in that LSPDFR download |

LSPDFR and RPH are made for one version of GTA V at a time. With another version of the game, get the
LSPDFR build made for it.

## What you need

| | What | Where from |
| --- | --- | --- |
| 1 | **PC5 Private**, the newest build | [Releases](https://github.com/SuitedTom/pc5-oc/releases) |
| 2 | **GTA V Legacy**, your own copy, already playing in PC5 Private. GTA V Enhanced doesn't work. | |
| 3 | **LSPDFR** for GTA V Legacy. RAGE Plugin Hook is in the same download. | [lcpdfr.com](https://www.lcpdfr.com/files/file/7792-lspd-first-response/). Take the manual installation zip, not the installer |
| 4 | **Ultimate ASI Loader**, 64-bit: one file, `dinput8.dll` | [dinput8-x64.zip](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases/download/x64-latest/dinput8-x64.zip) from [its GitHub page](https://github.com/ThirteenAG/Ultimate-ASI-Loader) |

You don't need Script Hook V, .NET Framework or a download from RAGE Plugin Hook's own site. Everything
else comes with PC5 Private.

## Step 1: check that GTA V works on its own

Start GTA V in PC5 Private, get into story mode, and leave the game again. If that doesn't work, LSPDFR
won't either.

This guide doesn't cover getting GTA V itself to run. PC5 can't run the Rockstar Games Launcher, and
that isn't something I can help with.

## Step 2: get the files ready

On a PC or a phone:

1. Unzip the LSPDFR download.
2. Unzip `dinput8-x64.zip`. You only need `dinput8.dll` from it.
3. Make a text file called `rph_inside.ini` with these two lines in it:

   ```ini
   [Inside]
   AcceptDisclaimer=1
   ```

**What that file is for:** RPH has a disclaimer to accept before it starts, and on the PS5 you can't get
to its window. The `1` means you accept it. In short, it says that RPH comes as it is with no warranty,
that you use it at your own risk, that its authors aren't liable for anything that goes wrong, and that
they aren't connected to Rockstar Games or Take-Two.

Want to read all of it first? Leave this file out and start the game once. The whole text is then in
`rph_inside.log`, next to `GTA5.exe`. PC5 Private has made the `rph_inside.ini` there for you by then:
change the `0` in it to `1`.

## Step 3: put them in GTA V's folder

Everything goes in the folder that has `GTA5.exe` in it. On the console that is:

```text
/data/prospero-win/prefixes/grand-theft-auto-v/drive_c/Games/Grand Theft Auto V/
```

If the game's folder had another name when you installed it, yours is named after that.

Two ways to get them there:

- **With a USB drive:** put the files in a folder on the drive. In PC5 Private, open **Settings** >
  **File manager**, go to that folder, and choose **△** > **Tick all**, then **△** > **Copy**. Back in the
  library, press **△** on GTA V, choose **Manage** > **Game files**, then **△** > **Paste**. If it asks,
  choose **Replace**.
- **Over your network:** use the FTP or web file manager you already use for homebrew, and go to the folder
  above.

When you're done, this is in the folder, next to the game's own files:

| File or folder | From |
| --- | --- |
| `GTA5.exe` | The game, it was there already |
| `RAGEPluginHook.exe`, and all the files that came with it | The LSPDFR download |
| `lspdfr` folder | The LSPDFR download |
| `plugins` folder, with `LSPD First Response.dll` in it | The LSPDFR download |
| `dinput8.dll` | Ultimate ASI Loader |
| `rph_inside.ini` | The one you made |

<details>
<summary><b>Every file from the LSPDFR download, to check yours against</b></summary>

Next to `GTA5.exe`:

```text
cursor_32_2.png
DdsConvert.dll
DefaultSkin.png
discord-rpc.dll
DiscordRpcNet.dll
EasyHook.dll
EasyHook64.dll
EasyLoad64.dll
FW1FontWrapper.dll
Gwen.dll
Gwen.UnitTest.dll
LMS.Common.dll
LMS.PortableExecutable.dll
Microsoft.Expression.Drawing.dll
Microsoft.VisualStudio.QualityTools.UnitTestFramework.dll
Mono.Cecil.dll
Mono.Cecil.Mdb.dll
Mono.Cecil.Pdb.dll
Mono.Cecil.Rocks.dll
RAGEPluginHook.exe
RAGEPluginHook.exe.config
RPH_Readme.txt
SlimDX.dll
System.ValueTuple.dll
```

And the folders `lspdfr`, `plugins` and `licenses`.

</details>

<details>
<summary><b>Files PC5 Private adds by itself</b></summary>

You don't have to do anything for these. They appear when you start the game, and PC5 Private keeps them
up to date.

| File | What it is |
| --- | --- |
| `rph_inside.asi`, `rph_inside_host.dll` | They run RAGE Plugin Hook inside the game |
| `libmono-2.0-x86_64.dll` | The .NET that RPH and LSPDFR run on |
| `Startup.rphs` | Tells RPH to load LSPDFR. Once it's there, PC5 Private never changes it |
| `rph_inside.ini` | Only if you didn't make it yourself in step 2 |

</details>

## Step 4: play

Start GTA V from PC5 Private like always, and give it time. It waits a minute and a half on purpose, so
the game can settle first. Counted from when the game opens:

| After about | You should see |
| --- | --- |
| 2½ minutes | Small text from RPH in the bottom right corner of the loading screen, ending in **Loading Story Mode** |
| 4½ minutes | You're in story mode and LSPDFR is loaded: the pause menu has an **LSPDFR** tab, and police stations are on the map |

The very first start can take longer.

**To go on duty:** open the pause menu, go to the **LSPDFR** tab and choose **Character** > **Go to
nearest Police Station**. Go inside and follow what it says on screen. The first time, you also make your
officer or pick a ready-made one.

PC5 Private takes a controller and a USB keyboard at the same time. **Key Bindings** in the same LSPDFR tab
shows what does what, and **F4** on a keyboard opens RPH's console. LSPDFR's own pages explain the rest:
[getting started](https://www.lcpdfr.com/wiki/lspdfr/04/getting-started/) and
[all its features](https://www.lcpdfr.com/lspdfr/04/features/).

## Turn it off, or take it out

- **Off:** rename `RAGEPluginHook.exe` to anything else, for example `RAGEPluginHook.off`. GTA V then
  starts as it did before. Give it its name back to turn it on again.
- **Out:** delete what you added in step 3, and the files PC5 Private added.

## If something goes wrong

| What happens | What to do |
| --- | --- |
| The game plays, but nothing from RPH shows up | Check that `dinput8.dll` is next to `GTA5.exe` and is the 64-bit one. If there is no `rph_inside.log` there, that file isn't loading. |
| `rph_inside.log` says `WAITING: RPH's disclaimer` | Do the `rph_inside.ini` part of step 2. |
| `rph_inside.log` says the game version isn't supported | Your GTA V and your LSPDFR don't match. The log also says which version of GTA V and RPH you have. |
| RPH loads, LSPDFR doesn't | Check that `LSPD First Response.dll` is in `plugins`, then delete `Startup.rphs` and start again. |
| The loading screen stands still | Wait 15 seconds. PC5 Private notices this kind of freeze and gets the game going again. If it doesn't, close the game and start it again. |
| It crashes back to PC5 Private | Start it once more. If it keeps happening, look at the logs. |

**The logs:** in PC5 Private, press **△** on GTA V and choose **Get log**. The zip has everything in it,
also RPH's two files: `rph_inside.log` (getting RPH into the game) and `RagePluginHook.log` (RPH and LSPDFR
themselves).

## Good to know

- Other RPH plugins and LSPDFR callout packs aren't tested yet.
- When LSPDFR updates, copy its new files over the old ones. Your `rph_inside.ini` and `Startup.rphs` stay.
- Running this on a PS5 isn't supported by the people who make LSPDFR, RPH or GTA V, so please don't ask
  them for help with it. This project isn't connected to any of them.
- How it works inside: [docs/lspdfr-ps5.md](../docs/lspdfr-ps5.md).
