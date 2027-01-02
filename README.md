# PC5 Private

<p align="center"><img src="art/icon0.png" width="200" alt="PC5's icon"></p>

My own version of [PC5](https://github.com/bornaradusin/PC5), a launcher for your own PC games on a
PS5 that runs homebrew. I change it the way I want and try new things in it. The app is
`PPSA99018`, shown as **PC5 Private**.

> [!IMPORTANT]
> This is a personal project, so expect things to break.
>
> **If you want to contribute or show support, please do it for the
> [original PC5](https://github.com/bornaradusin/PC5) instead**
> ([how to help](https://github.com/bornaradusin/PC5/blob/main/CONTRIBUTING.md)). It is the
> maintained version, and the one to use if you just want to play your games.

## Guides

Step-by-step guides for things you can do with PC5 Private are in [guides](guides/README.md).

## Next to PC5

PC5 (`PPSA11018`) and PC5 Private can be installed at the same time. Both use
`/data/prospero-win`, so games, saves, settings and logs are shared. Each app has its own
INSTALL folder.

## Install

1. Download `PPSA99018.zip` from the newest build on the
   [Releases](https://github.com/SuitedTom/pc5-oc/releases) page.
2. Unzip it and copy the `PPSA99018` folder to the console like any homebrew app.

## Update

PC5 Private updates itself. When a newer build is out, it asks as you open it. Choose **Update now**:
it downloads the build from this repo, puts it in place and restarts. Your games, saves and settings
stay.

In **Settings** > **System**:

- **Check when PC5 opens:** **On** offers full releases only, **Test versions too** every build.
- **Check now** asks straight away. **Update now** is there while a newer build is out.

It looks for its folder in `homebrew` or `etaHEN/games` on the console's drives, or at the top of a
USB or extended drive. If yours is somewhere else, or an update doesn't work, download
`PPSA99018.zip` again and replace the folder on the console with the new one.

PC5 Private has version numbers of its own: 1.0.8 is build 8. Yours is in **Settings** >
**About PC5 Private**, with the PC5 it is based on.

## Play

Install games from a USB drive (**Install** tab) or from PC5 Private's INSTALL folder. Press
**✕** to play, **△** for a game's menu. Hold the **touchpad** and **Options** for two seconds to
leave a game.

## Logs

- **On the PS5:** game menu > **Get log**, then scan the QR code with your phone.
- **On a phone or PC:** open `http://<PS5 IP>:8125` > **Logs**, then the arrow beside the game.

A game's log appears once you have closed it and PC5 is open again. Logs are kept for seven days.

The web page works only while PC5 is open. Anyone on your network can open it, and send files to
the console, unless you set a username and password in **Settings** > **Network**.

## Build it yourself

**On GitHub:** in your own fork, **Actions** > **Build** > **Run workflow**. A first build takes a
few hours. The app is then on your fork's Releases page. To have it update from there too, put your
fork's name in `PC5_OWN_REPO` in `title/pc5.h` first.

**On a PC** with Debian 13 or Ubuntu 24.04 (x86-64), as root:

```sh
apt-get install -y $(cat tools/packages.txt)
tools/build.sh
```

The app comes out as `release/PPSA99018.zip`. `tests/test.sh` runs the host checks (after
`tools/build.sh sources`).

## How it is made

- `title/`: PC5's own code, plain C built into prospero-win's title.
- `patches/`: patches to prospero-win and its Wine, DXVK, RADV, Zink, VKD3D-Proton and Wine Mono.
- `tools/`: the build. `lang/`: translations.
- `guides/`: how to set things up. `docs/`: how parts of it work.

## Credits and licence

PC5's own code is free software under the GNU GPL 3.0 or later ([LICENSE](LICENSE)), since 2.5.6
(before, the LGPL 2.1 or later). Its patches to prospero-win and Wine (`patches/`) stay under the
LGPL 2.1 or later, as prospero-win and Wine are. The app as a whole is under the GPL 3.0 or later.

It is built on [prospero-win](https://github.com/mpereiraesaa/prospero-win) by mpereiraesaa and
the projects it uses: Wine, DXVK, Mesa (RADV, Zink; including mihawk-99's PS5 work), the PS5
payload SDK and boilerplate, and the Lapy helper. Also:

- Wine patches from PS5_MihawkOS by mihawk-99 (LGPL 2.1 or later)
- a logging patch from NFS Black Box by lavavex (LGPL 2.1 or later)
- movie and controller fixes by SuperLeiyan (LGPL 2.1 or later, the DXVK one zlib)
- FAudio's resampler fix as Leo Lobato backported it to prospero-win (zlib)
- Wine Mono (MIT, its parts under their own licences), FFmpeg (LGPL 2.1 or later)
- ps5-framegen by Swordpdf (GPL 3.0 or later, its shaders from AMD's FSR3 under MIT)
- VKD3D-Proton (LGPL 2.1 or later), Mbed TLS (Apache 2.0 or GPL 2.0 or later), GnuTLS and nettle (LGPL), Mozilla's root
  certificates (MPL 2.0)
- stb_image and stb_image_write (public domain / MIT), Project Nayuki's QR Code generator (MIT)
- the PS5 Forwarder Format by heydemoura (GPL 3.0 or later)
- the Liberation fonts (SIL OFL 1.1), Droid Sans Fallback (Apache 2.0), Inter (SIL OFL 1.1) and
  Noto Sans KR (SIL OFL 1.1)

PC5 is not made by or connected to Sony, Valve, GOG, GitHub, PCGamingWiki or the Wikimedia
Foundation.
