[![English](https://img.shields.io/badge/lang-English-blue)](INSTALL.md) [![Русский](https://img.shields.io/badge/lang-Русский-red)](INSTALL.ru.md)

# How to install sotf-complete

You need **Sons Of The Forest** from Steam and **Windows 10 or 11** (64-bit). No mod loader and no internet connection are needed for the install itself. You play on Linux? There is [a setup program for it](#linux) too.

## Install

1. **Close the game.**
2. **Download** `sotf-complete-<version>.zip` from [Releases](https://github.com/flopsy2iqq/sotf-complete/releases).
3. **Unpack it.** Right-click the zip, **Extract All**. The program does not work from inside the zip.
4. **Double-click `sotf-complete-setup.exe`** in the unpacked folder. If Windows shows a blue warning, see [below](#windows-warns-about-the-program).
5. **Look at the game folder** that the program shows. If it is the wrong one, press **5** and choose another. If the game is not found through Steam, a window for choosing the folder opens by itself.
6. Press **2** if you want to change the quality. `auto` is recommended: it is picked for this computer, by its graphics card, processor, memory and screen resolution, and corrects itself while you play. You can also set `low`, `medium`, `high` or `ultra` yourself.
7. **Press Enter** to install, and wait for "Installed". You can delete the zip and the unpacked folder now.
8. Start the game as usual.

**Co-op:** the other players install nothing. World features work when the host has the mod, everything else for whoever has it.

## Linux

The game itself is a Windows program, and Steam runs it with Proton. The setup program for Linux does everything Proton needs: you type no launch options and change nothing in Wine.

1. **Start the game once** through Steam, if you never have on this computer, and close it. Proton makes its folder for the game then.
2. **Download** `sotf-complete-<version>-linux.tar.gz` from [Releases](https://github.com/flopsy2iqq/sotf-complete/releases).
3. **Unpack it.** Right-click the file and choose **Extract**.
4. **Double-click `sotf-complete-setup`** in the unpacked folder and confirm that it may run. It opens a terminal window with a menu.
5. **Press Enter** to install, and wait for "Installed". Press any key and then **0** to leave.
6. Start the game as usual.

If the double click opens nothing, right-click an empty place in the unpacked folder, open a terminal there, type `./sotf-complete-setup` and press Enter. Do not use `sudo`.

**To update,** do the same with the new archive. **To uninstall or to collect logs,** open the game folder (in Steam, right-click the game, **Manage**, **Browse local files**), then the folder `sotf-complete`, and double-click `sotf-complete-setup`: **3** uninstalls, **4** collects logs.

**What it does there.** It installs the same files as on Windows and adds one entry to a settings file of Proton, `steamapps/compatdata/1326470/pfx/user.reg` in your Steam library. Without it, Proton takes a `hid.dll` of its own and the mod does not start. The entry counts for this game only. A copy of the file from before lies next to it, and uninstalling takes the entry and the copy away again. An update of Proton keeps the entry. If you switch the game to an older Proton, or delete Proton's folder for the game, the entry is gone: run the setup program once more.

**By hand:** copy everything inside the folder `files` into the game folder. Then right-click the game in Steam, choose **Properties**, and put this into the launch options: `WINEDLLOVERRIDES="hid=n,b" %command%`

## Copy your saves

The mod writes nothing into a save that the game could not have written itself. But it is a beta, so copy your saves before you play with it for the first time:

1. Close the game.
2. Press **Win + R**, paste `%USERPROFILE%\AppData\LocalLow\Endnight\SonsOfTheForest\Saves` and press Enter.
3. Copy the folders you find there to another place, for example to the desktop.

To go back to the copy, put them where they were, with the game closed.

On Linux the saves are in your Steam library, in `steamapps/compatdata/1326470/pfx/drive_c/users/steamuser/AppData/LocalLow/Endnight/SonsOfTheForest/Saves`.

## What the program does

- It puts `hid.dll` and the folder `sotf-complete` into the game folder, and a copy of itself into that folder for later. It changes none of the game's own files.
- It notes every file it installed with its checksum. Uninstalling goes by that list, and a file you changed stays.
- If something fails half way, it puts everything back as it was.
- It writes nothing into the registry of Windows, downloads nothing and does not start with Windows. On Linux it changes [one setting of Proton](#linux).
- It asks for administrator rights only when Windows does not let you write into the game folder. The game itself runs without them, so in such a folder what you change on the mod's settings page lasts only until the game closes, and the mod writes no log. To change a setting for good, edit `sotf-complete\sotf-complete.ini` in a text editor started as administrator.

## Windows warns about the program

**"Windows protected your PC"** comes from Microsoft Defender SmartScreen. It appears for programs that are not signed with a paid certificate and that few people have downloaded. It says nothing about what is inside. sotf-complete is not signed.

Check the download first. The release page shows the SHA-256 of the zip. In the folder with the zip, open PowerShell and run:

```
Get-FileHash .\sotf-complete-<version>.zip
```

If the hash is the same as on the release page, you have the file that was released there. With the [GitHub CLI](https://cli.github.com) you can also check that GitHub built it from this repository:

```
gh attestation verify sotf-complete-<version>.zip --repo flopsy2iqq/sotf-complete
```

If it matches and you want to go on, click **More info**, then **Run anyway**. If it does not match, delete the file and download it again from the release page.

You do not have to run the program at all: [install by hand](#install-by-hand).

**Smart App Control** of Windows 11 is a different feature. It blocks programs that are not signed and has no exception for a single one. It may stop the mod's `hid.dll` too.

**Your antivirus** may be suspicious, because the mod is a DLL that the game loads. Do not turn the antivirus off. Check the hash as above, and if it is right, [report it](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) with the name of the antivirus.

## Install by hand

1. Close the game and unpack the zip.
2. In Steam, right-click **Sons Of The Forest**, choose **Manage**, then **Browse local files**. This opens the game folder.
3. If there already is a file named `hid.dll` that is not from sotf-complete, stop: it belongs to another program, and only one of the two can use that name.
4. Copy everything **inside** the folder `files` into the game folder: `hid.dll` has to lie next to `SonsOfTheForest.exe`.

To update by hand, do the same again. Leave out `sotf-complete.ini` if you want to keep your settings.

To uninstall by hand, delete `hid.dll` and the folder `sotf-complete` from the game folder.

## Update

Unpack the new zip and run its `sotf-complete-setup.exe`. Your settings are kept, and options that are new in this version are added to the file.

## Uninstall

1. Close the game.
2. In Steam, right-click **Sons Of The Forest**, choose **Manage**, then **Browse local files**.
3. Open the folder `sotf-complete` and double-click `sotf-complete-setup.exe`.
4. Press **3**. The program asks whether to keep your settings and the logs.
5. Close the window and delete the folder `sotf-complete`: a running program cannot delete itself. If the program named files of your own that stay, such as `camera.txt` with your camera points, keep them first.

If another program's `hid.dll` was moved aside during the install, it is back in its place now.

## Something is wrong?

- **"SonsOfTheForest.exe is running":** the game is still open. If its window is gone, wait a few seconds or end it in the Task Manager.
- **"The folder "files" is not next to this program":** the program was started from inside the zip, or alone. Unpack the whole zip first.
- **"The package is not complete" or "is not the file that was released":** the zip was damaged, or an antivirus removed a file. Download and unpack it again.
- **"The game folder already holds the hid.dll of another program":** the program tells which one, if the file says so. If you answer yes, the file is kept in `sotf-complete\backup` and comes back when you uninstall. Until then the other program does not work in this game.
- **"this is a dedicated server":** the mod belongs into the game, not into the server.
- **"needs functions that the mod's hid.dll does not have":** the game was updated and needs a newer version of the mod. Nothing was changed.
- **The game does not start any more:** collect the logs as described below, then uninstall. Without `hid.dll` the game starts as before.

**Collect logs:** start `sotf-complete-setup.exe` in `<game>\sotf-complete` and press **4**. It puts `sotf-complete-logs-<date>.zip` on your desktop. The zip holds the mod's logs and settings, the versions of the files involved and a list of your hardware. User names, Steam IDs and network addresses are taken out. Attach it to a [new issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose).

## Command line

The program also works without the menu. On Linux it is called `sotf-complete-setup`, without `.exe`.

| Switch | What it does |
|---|---|
| `--install` | installs or updates |
| `--uninstall` | removes the mod |
| `--collect-logs` | makes the zip for a bug report |
| `--game "D:\Games\Sons Of The Forest"` | takes this game folder instead of looking for it |
| `--quality auto` | `auto` (recommended: picked for this computer), `low`, `medium`, `high` or `ultra`; together with `--install` |
| `--yes` | answers yes: moves another program's `hid.dll` aside, and keeps the settings when uninstalling |
| `--help` | shows this list |

The exit code is 0 when it is done, 1 when it refused or failed, and 2 for a wrong command line.

## Support

sotf-complete is free. If you want to say thank you, you can [buy a coffee on Ko-fi](https://ko-fi.com/flopsy2iq) or [join on Patreon](https://www.patreon.com/c/flopsy2iq). It is optional.
