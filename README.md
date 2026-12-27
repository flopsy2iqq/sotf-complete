<div align="center">

<img src="docs/logo/sotf-complete-banner.png" alt="sotf-complete: an overhaul mod for Sons Of The Forest" width="100%">

[![English](https://img.shields.io/badge/English-1F1F24?style=for-the-badge)](README.md) [![Русский](https://img.shields.io/badge/Русский-1F1F24?style=for-the-badge)](README.ru.md) [![Install](https://img.shields.io/badge/Install-3B607A?style=for-the-badge&logo=windows&logoColor=white)](docs/INSTALL.md) [![Support on Ko-fi](https://img.shields.io/badge/Support-Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://ko-fi.com/flopsy2iq) [![Support on Patreon](https://img.shields.io/badge/Patreon-FF424D?style=for-the-badge&logo=patreon&logoColor=white)](https://www.patreon.com/c/flopsy2iq)

![Status: in development](https://img.shields.io/badge/status-in%20development-FFC233) [![Build](https://github.com/flopsy2iqq/sotf-complete/actions/workflows/build.yml/badge.svg)](https://github.com/flopsy2iqq/sotf-complete/actions/workflows/build.yml) ![Windows 10 | 11](https://img.shields.io/badge/Windows-10%20%7C%2011-3B607A) [![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE)

One mod for the rough edges of **Sons Of The Forest**: sound, light, weather, small life, building, world rules, interface and speed.

</div>

> [!IMPORTANT]
> **In development, not released yet.** There is nothing to download so far. Of its 52 features, 23 have been seen, heard or measured at work in the real game, 28 run there without errors but still need a close look, and one has not been tried. Co-op has not been tried yet either. [docs/FEATURES.md](docs/FEATURES.md) shows how far each one is.

<!-- The gameplay trailer goes here once it has been recorded in the game. -->

Rain that is as loud inside a house as outside, a downpour from a blue sky, a log that comes off behind the one you meant, a red preview that does not say what is wrong: sotf-complete fixes many small things like these at once, and pays for the nicer picture with speed it gains elsewhere. Nights stay as dark as they are.

<img src="docs/media/before-after-storm.jpg" alt="The same moment of a storm: without the mod the sky is blue, with it the clouds are closed" width="100%">
<img src="docs/media/before-after-dawn.jpg" alt="The same dawn at a lake, without and with the mod" width="49.6%"> <img src="docs/media/before-after-noon.jpg" alt="The same forest at noon: with the mod the shade can be seen into" width="49.6%">

<sub>The same place and the same moment, once without and once with the mod. For the storm the clouds of the game's settings were on Low.</sub>

- **One file and one folder.** The mod is `hid.dll` next to the game, and the folder `sotf-complete`. No mod loader is needed.
- **Every feature has its own switch.** Turn off what you do not like and keep the rest.
- **The game's own files stay as they are.** Uninstalling removes the mod's files and nothing else.

## What it is about

| Area | Examples | Who needs it in co-op |
|---|---|---|
| **Sound** | rain and wind are muffled indoors, rain drums on the roof, thunder arrives after the lightning | only you |
| **Light and picture** | a storm closes the sky, fires flicker with the wind, mist in the morning and after rain | only you |
| **Small life** | drips from the roof, breath in the cold, embers over a fire, dust in the light | only you |
| **World** | animals look for shelter and stop running through walls, a fire warms the house | only the host |
| **Building** | only the piece in the crosshair comes off, with a thin line around it; the game says why something does not fit | only you |
| **Interface** | a settings page in the game, larger subtitles, a display that fades when you do not need it | only you |
| **Speed** | cheaper foliage, shadows, sky and far lights, fewer dips from memory clean-up | only you |
| **Cinema mode** | a free camera with smooth flights, for photos and videos | only you |

The whole list, with the state of every feature: **[docs/FEATURES.md](docs/FEATURES.md)**.

## Speed

The setting `quality` has four values: `auto`, `low`, `medium` and `high`. `low` is for slow computers and runs 9 to 18 % faster than the game without the mod; `medium` and `high` run as fast as the game.

| Frames per second | Without the mod | `low` | `medium` | `high` |
|---|---|---|---|---|
| A lake at noon | 113 | **124** | 112 | 112 |
| Forest | 103 | **121** | 106 | 107 |
| The lake in a storm | 106 | **116** | 107 | 104 |

Measured on one PC with an RTX 3080 at 1920×1080, two runs of nine seconds each, with the camera standing still. DLSS and the frame generation of [sotf-dlssg](https://github.com/flopsy2iqq/sotf-dlssg) were on; the table counts only the frames the game draws itself. There the processor sets the limit, and runs differ by up to 5 %. How much you gain depends on your PC. The mod's own work takes 0.05 to 0.1 ms per frame; it writes that into its log, so you can check it on yours.

## Requirements

- **Sons Of The Forest** from Steam
- **Windows 10 or 11**, 64-bit

That is all: no mod loader, no runtime to install and no internet connection during the install.

## Install

*These steps apply once the first release is out.*

1. Close the game.
2. Download `sotf-complete-<version>.zip` from [Releases](https://github.com/flopsy2iqq/sotf-complete/releases) and unpack it (right-click, **Extract All**).
3. Double-click **`sotf-complete-setup.exe`** and press **Enter** to install. It finds the game through Steam, or asks for its folder.
4. Start the game as usual.

Windows may warn about the program, because it is not signed. **[docs/INSTALL.md](docs/INSTALL.md)** explains the warning, shows how to check the download, and how to install by hand without the program.

To update, run the setup program of the new version: your settings are kept. To uninstall, start `sotf-complete-setup.exe` in `<game>\sotf-complete` and press **3**.

## Settings

`<game>\sotf-complete\sotf-complete.ini` holds every setting with a comment. Each feature is `on`, `off` or `auto`. `auto` means on, unless you have another mod that does the same thing. You can edit the file while the game runs, or change everything inside the game: **Options**, tab **SOTF-COMPLETE**.

## Co-op

The other players do not have to install anything.

- Sound, picture, interface and speed change only your own PC. Whoever wants them installs the mod.
- World features run in single player and on the host. They only use what the game already sends to everybody, so players without the mod see normal game behaviour.
- The mod sends no messages of its own over the network.

## Together with other mods

- **[sotf-dlssg](https://github.com/flopsy2iqq/sotf-dlssg)** by the same author adds DLSS Frame Generation. The two are built to run side by side: sotf-complete for the game itself, sotf-dlssg for more frames.
- **RedLoader and BepInEx** use other file names, so they can stay.
- **Mods that do the same as one of the features** win: that feature turns itself off in `auto`.

More in **[docs/COMPATIBILITY.md](docs/COMPATIBILITY.md)**.

## Questions and problems

- **Is it a cheat?** No. It adds no items, no god mode and no advantage over other players.
- **What happens to my saves?** The mod is built to write nothing into a save that the game itself could not have written, so a save should load after you remove the mod. Until this has been tried widely, keep a copy of a world you care about.
- **The setup program says that another program's `hid.dll` is in the game folder:** two files cannot have the same name. It can move the other file aside and puts it back when you uninstall, but that program does not work in the meantime.
- **The game no longer starts:** remove `hid.dll` from the game folder, or uninstall. The game then runs as it did before.
- **After a game update** a feature that no longer finds what it needs stays off, and the log says which one. The others go on.

**Report a problem:** close the game, start `sotf-complete-setup.exe` in `<game>\sotf-complete`, press **4** and attach the zip from your desktop to a [new issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose). User names, Steam IDs and network addresses are taken out of it.

## Building from source

You need the Visual Studio 2022 Build Tools (MSVC), a Windows 10 or 11 SDK, CMake and [Rust](https://rustup.rs). Nothing else is downloaded.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
cargo test --manifest-path installer\Cargo.toml
cargo build --release --manifest-path installer\Cargo.toml
powershell -NoProfile -ExecutionPolicy Bypass -File tools\make-package.ps1
```

The zip lands in `build\package`. The mod is written in C++, the setup program in Rust.

Release zips are built by GitHub Actions from this repository and carry a build provenance attestation. To check one with the GitHub CLI: `gh attestation verify sotf-complete-<version>.zip --repo flopsy2iqq/sotf-complete`.

Ideas, bug reports and code are welcome: [CONTRIBUTING.md](CONTRIBUTING.md).

## Support

sotf-complete is free, and every feature stays free. If you want to thank the author, you can [buy a coffee on Ko-fi](https://ko-fi.com/flopsy2iq) or [join on Patreon](https://www.patreon.com/c/flopsy2iq). It is optional.

## License

GPL-3.0. See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).

sotf-complete is an unofficial fan project. It is not affiliated with, endorsed by or supported by Endnight Games. Sons Of The Forest is a trademark of its owner. No game files are part of this repository.
