**One mod instead of dozens:** over 100 fixes and improvements for the whole game, nearly each with its own switch in the game's options. Bug fixes, more FPS on low, easier building, better sound, weather and light.

![The same forest without the mod and with it](https://raw.githubusercontent.com/flopsy2iqq/sotf-complete/main/docs/media/compare-forest.webp)

[Move the line yourself on the website](https://sotf-complete.flopsy2iq.love/) | [Trailer](https://youtu.be/8uecoH932PU) | [All features](https://sotf-complete.flopsy2iq.love/features/)

## What it does

- **Fixes:** the log you look at comes off the wall, not the one behind it. Plans say why they do not fit. Rain goes quiet indoors. Walls of a base stop animals, and a stuck companion gets free.
- **Speed:** on an RTX 3080 the preset `low` ran 8 to 17 % faster than the game without the mod, `medium` and `high` about as fast. By default the mod picks the preset for your PC.
- **Comfort:** storing, building in fine steps, a line of news when you come home, an outline round your lost arrows, marks on the GPS map.
- **Atmosphere:** mist in the valleys, closing storms, stars, driven snow, caves that drip, echoes from the hills. Nights stay as dark as they are.

Settings are in the game's options, in English and Russian.

## Install

Click **Install with Mod Manager** and start the game with **Modded**. COMPLETE over the title in the main menu shows that the mod is on. The first start takes a few minutes longer: BepInEx prepares itself for the game and downloads 2 MB of Unity files from `unity.bepinex.dev`. The mod itself downloads nothing.

**Copy your saves first:** `%USERPROFILE%\AppData\LocalLow\Endnight\SonsOfTheForest\Saves`

**Already installed with `sotf-complete-setup.exe`?** Then this copy stays out and says so in the log. Uninstall one of the two.

The mod keeps its settings and its log in the folder `sotf-complete` in the game folder, so they stay when you update or remove the package. You can delete that folder afterwards.

## Good to know

- **Co-op:** it is made so that your friends do not need it. Picture, sound, interface and speed change only for you, and the few features that touch the world run on the host. Reports from co-op are especially welcome.
- **Not for dedicated servers.** You can join one with the mod.
- **RedLoader** and BepInEx do not run together. With RedLoader, take the [package with its own setup program](https://github.com/flopsy2iqq/sotf-complete/releases).
- `SotfComplete.Loader.dll` only starts `sotf-complete.dll`, which is the same file as `hid.dll` in the other packages.

**Something is wrong?** [Open an issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and attach `sotf-complete\sotf-complete.log` and `BepInEx\LogOutput.log`.

Free and open source (GPL-3.0): [source code](https://github.com/flopsy2iqq/sotf-complete). Developed with AI coding tools; the pictures are the running game. An unofficial fan project, not affiliated with Endnight Games. If you want to say thanks: [Ko-fi](https://ko-fi.com/flopsy2iq), [Patreon](https://www.patreon.com/c/flopsy2iq).
