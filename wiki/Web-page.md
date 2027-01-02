PC5 has a page of its own for a browser, so you can manage it from a phone or a PC on the same network as the console: send a game to install, change a game's launch options, and download logs for a report. It works while PC5 is open.

## Opening it

1. In PC5, turn on **Settings › Network › Web page**. The row shows the address, for example `http://192.168.1.20:8125`.
2. Open that address in a browser on your phone or PC (Chrome, Safari, Firefox, Edge). On a phone, press **△** on the **Web page** row and scan the QR code (from 2.0.4).
3. If you set a username or password in **Settings › Network**, the browser asks for them.

The page stops when you leave PC5, and starts again the next time PC5 opens while **Web page** is on.

## What it shows

| Part | What it does |
| --- | --- |
| The top | PC5's version, the free space on the console, and the free space where the INSTALL folder is when that is another drive. |
| Games | Every game in the library by its cover (its first letter when PC5 keeps none), with a tag for one played from a **USB drive** and one that **can't start**; **Find a game** from six games on. Choose a game to open it, as below. **Refresh** reads them again. |
| Send a game | **Choose a folder** sends a game's installed folder to PC5's [INSTALL folder](Installing-games#the-install-folder), a few files at a time, with a progress bar. When it is done, PC5 asks to install the game, as after FTP. **Choose a .zip** sends a game packed in one .zip, the quickest way: PC5 unpacks it, then deletes the zip. On a PC you can also drop the .zip on the page. A phone that can't choose a folder: open **My phone can't choose a folder**, type the game's folder name, then **Choose files**, and the files go into that folder. |
| Logs | Each game's newest log, those that had a problem marked, to download. **Every log PC5 keeps** lists the rest, newest first, with their dates. See [Reporting a problem](Reporting-a-problem). |

A game opened shows its settings (Graphics mode by its technical name, controller, frame generation, memory, stutter fix), and:

| Part | What it does |
| --- | --- |
| Newest log | Downloads the game's newest log zip. |
| Report a problem | (From 2.0.4, in a PC5 that has reports.) Downloads the log too and opens GitHub's issue form with the game, PC5's version, what went wrong, the log's name and the settings filled in: attach the zip there. |
| Launch options | The game's [launch.txt](Launch-options). |
| Files | The text files in the game's folder and its Windows (.ini, .cfg, .json, .reg and the like, up to 8 MB), to change and save as they were: the same encoding and line ends. |
| Which game it is | The Steam app ID PC5 picks the game's pictures by, and where it came from; type another to fix a cover or background that is another game's (see [Which game it is](Covers#which-game-it-is)). |
| Environment variables | The game's [env.txt](Launch-options#a-games-environment-variables-envtxt). |
| Extra logging | Its `winedebug.txt`, only when an issue asks for it; empty it afterwards, as it slows the game down. |

**Save** keeps launch options, variables and logging for the game's next start; saving an empty box deletes the file. Text typed and not saved stays while the game is closed and opened again, and the page asks before another game takes its place.

## Good to know

- It uses port 8125. It is plain HTTP: with no username or password set, anyone on your network can open it, and even with them nothing is encrypted. Use it on your home network only.
- Sending a big game is quicker over a cable than over Wi-Fi, from a PC than from a phone, and quickest from a USB drive.
- A file is kept only once all of it has arrived: a transfer that stops part way leaves nothing behind. Send the game again to finish it.
- The page can't start or stop games, and it doesn't see anything on the console outside PC5's games, their launch options and its logs.
