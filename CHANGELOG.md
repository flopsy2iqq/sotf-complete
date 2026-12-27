# Changelog

All notable changes to sotf-complete. The release notes on GitHub are taken from this file.

## [0.1.1] - unreleased

### Added

- COMPLETE also stands over the title on the loading screen, and fills with it as the world loads.
- The logs of the last five starts are kept as `sotf-complete.1.log` and so on, so that a crash is still on record after the game was started again.
- A fourth quality preset, `ultra`: the shadows of sun and moon reach twice as far, textures are filtered 16-fold, and there is more dust, rain and snow in the air.
- `auto` knows your computer. It reads the names of the graphics card and the processor, the memory and the size of the picture, starts with the preset that suits them, and corrects itself by the measured frame times. The mod's page says what it found.
- A setup program for Linux, for the game in Steam's Proton: unpack the `-linux.tar.gz`, double-click `sotf-complete-setup`, done. No launch options and no Wine settings. Nobody has played with it there yet, so please [tell how it goes](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose).

### Changed

- Every feature on the mod's page is on or off; "auto" is gone. The quality preset is one row above them, with low, medium, high and ultra, and it says so when you have changed something of a preset yourself.
- In `sotf-complete.ini` a feature that belongs to a preset says `preset`. A feature that gives way to another mod does so when it is `on`; `always` keeps it. Your file from 0.1.0 is renewed with your values, and the old one is kept in the folder `logs`.
- Setup: the menu always comes back alone in a clean window. What an action did stays on the screen until you press a key.

### Fixed

- After the free camera had been used, the prompt with the key E showed only right beside a thing, and after several uses not at all, until the game was started again.

## [0.1.0] - 2026-12-27

The first public version, and a beta. **[Watch the trailer](https://youtu.be/8uecoH932PU)** or [compare the scenes yourself](https://flopsy2iqq.github.io/sotf-complete/).

### What is in it

- **Light and weather:** mist in the valleys and light shafts at dawn, storms that close the sky and hide the far shore, thick snow, puddles, the Milky Way. The nights stay as dark as they are.
- **Sound:** rain, wind and thunder go quiet when you step inside, depending on how closed the room is. Thunder comes after its lightning.
- **Building:** only the piece in the crosshair comes off, and a thin line shows which one that is. When something does not fit, a few words say why.
- **Handling:** take one stick, stone or arrow, and the others beside it follow. The ring with health and needs fades while nothing in it changes.
- **Speed:** `low` ran 8 to 17 % faster than the plain game on an RTX 3080, `medium` and `high` about as fast.
- **Settings:** a page in the game's own options, in English and Russian. Nearly every feature has its own switch.

[docs/FEATURES.md](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/FEATURES.md) lists all 56 features and how far each one is.

### Install

Unpack the zip and start `sotf-complete-setup.exe`. It finds the game through Steam, and it also updates and uninstalls the mod. No mod loader. [How to install](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/INSTALL.md) explains the Windows warning too.

### Before you play

- **Copy your saves first:** `%USERPROFILE%\AppData\LocalLow\Endnight\SonsOfTheForest\Saves`
- Tried in single player with the game's build of 10 September 2026, on one computer. **Not tried yet:** co-op, caves and slow computers.
- Seen once: after a long session with the free camera, the E key did nothing in the world. It worked again after a restart of the game.

Found something? [Open an issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and attach the log archive that the setup program makes for you.
