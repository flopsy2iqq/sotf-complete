# Changelog

All notable changes to sotf-complete. The release notes on GitHub are taken from this file.

## [1.0.1] - 2026-12-29

The setup program updates the mod by itself. The mod is the same as in 1.0.0.

### Added

- **An update button:** start `sotf-complete-setup.exe` in the folder `sotf-complete` of the game folder. When there is a newer version, the menu says so, and Enter fetches it from GitHub, checks it and installs it. Your settings are kept. It works on Linux too.
- `--update` does the same from the command line, and `--offline` opens the menu without asking GitHub.

### Install or update

Close the game, unpack the zip and start `sotf-complete-setup.exe`. It puts 1.0.1 over an older version and keeps your settings. On Linux, unpack the `-linux.tar.gz` and start `sotf-complete-setup`. This is the last time you have to do it by hand. [How to install](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/INSTALL.md)

### Before you play this version

- **Copy your saves first:** `%USERPROFILE%\AppData\LocalLow\Endnight\SonsOfTheForest\Saves`

Found something? [Open an issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and attach the log archive that the setup program makes for you.

## [1.0.0] - 2026-12-29

The first full release: one mod instead of dozens. 110 features fix what the game gets wrong, make it faster, easier to build in and better to look at and listen to, and nearly every one has its own switch in the game's options.

### Added

- **News from home:** when you come back to your base, one line says which traps have gone off or caught an animal, which plants are ripe and which pieces of buildings are damaged (`home_news`).
- **Lost arrows:** with a bow or a crossbow in your hands, its arrows that lie around or stick in something nearby have a thin outline (`spent_arrows`).
- **Tracks:** footprints in snow and soft ground last several times as long (`long_tracks`).

All three are on from the start, and each has its own switch on the mod's page in the game's options.

### Install or update

Close the game, unpack the zip and start `sotf-complete-setup.exe`. It puts 1.0.0 over an older version and keeps your settings. On Linux, unpack the `-linux.tar.gz` and start `sotf-complete-setup`. [How to install](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/INSTALL.md)

### Before you play this version

- **Copy your saves first:** `%USERPROFILE%\AppData\LocalLow\Endnight\SonsOfTheForest\Saves`
- Version 0.1.2 has been played on a PC with an RTX 3080, on a laptop with an RTX 3050 Ti and on Linux through Proton (CachyOS). Reports from co-op are especially welcome.
- **The three new features have passed the automatic tests, but nobody has seen them in the game yet.** If one of them bothers you, switch it off and tell us.

Found something? [Open an issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and attach the log archive that the setup program makes for you.

## [0.1.2] - 2026-12-28

Still a beta. Six new features for playing together and for the caves, 107 in all.

### Added

- **Playing together:** a line in the corner says when a friend is down, how far away and in which direction (`friend_down`). The distance stands below the names of friends who are far away (`friend_distance`). Who waits in bed learns who is still up, and the others learn that somebody waits (`sleep_news`). Only the one who wants to see it needs the mod.
- **Caves:** drops fall from the ceiling around you, splash and echo (`cave_drips`), thin mist on the floor shows in the light of your lamp (`cave_mist`), and the rock is damp and shines (`wet_rock`). Without a lamp caves are as dark as before.

All six are on from the start, and each has its own switch on the mod's page in the game's options.

### Install or update

Close the game, unpack the zip and start `sotf-complete-setup.exe`. It puts 0.1.2 over an older version and keeps your settings. On Linux, unpack the `-linux.tar.gz` and start `sotf-complete-setup`. [How to install](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/INSTALL.md) explains the Windows warning too.

### Before you play this version

- **Copy your saves first:** `%USERPROFILE%\AppData\LocalLow\Endnight\SonsOfTheForest\Saves`
- **The six new features have passed the automatic tests, but nobody has reported yet how they look and sound in the game.** If one of them bothers you, switch it off and tell us. Still not tried: co-op, slow computers and Linux.

Found something? [Open an issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and attach the log archive that the setup program makes for you.

## [0.1.1] - 2026-12-28

Still a beta, and a big one: 101 features instead of 56. **[Compare the scenes yourself](https://flopsy2iqq.github.io/sotf-complete/)**.

### Added

**45 new features, most of them on from the start.** [docs/FEATURES.md](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/FEATURES.md) describes each one and says how far it has been tried in the game.

- **Sky and weather:** a rainbow after the rain (`rainbow`), shooting stars (`shooting_stars`), northern lights in clear winter nights (`northern_lights`), an orange moon low over the horizon and sometimes a ring around it (`moonrise`), steam over wet ground when the sun comes out (`rain_steam`).
- **Light:** fires, lamps, the flashlight and the sun in a doorway light up what is around the place they shine on (`light_bounce`). Built lamps cast shadows, and small things get shadows in their light (`lamp_shadows`). Corners, roots and bushes have more depth by day (`deep_corners`). With clouds on LOW there are more of them, and their shadows wander over the land (`cloud_shadows`). You can see the bottom of lakes and streams down to 2 or 3 metres (`clear_water`).
- **Life:** flocks, geese in a V and a circling bird of prey (`sky_birds`), crows that rise from the trees at a shot (`startled_crows`), bats at dusk (`dusk_bats`), jumping fish (`fish_jump`), butterflies, dragonflies, moths around fires and lamps. Pollen in spring, falling leaves in autumn, blown snow in winter (`season_air`). The smoke of your fires can be seen from afar (`fire_smoke`), and powder smoke hangs in the air after a shot (`gun_smoke`).
- **Sound:** hills and cliffs around you answer shots, explosions, falling trees and the axe (`valley_echo`). Far bangs arrive after their flash, dull, and carry farther (`far_sounds`). An explosion nearby dulls your hearing for a few seconds (`stunned_ears`). You hear your heart when your health is low (`heartbeat`), hits have weight (`hit_weight`), and a loon, a woodpecker or crows call from afar (`distant_calls`).
- **Building:** hold a key to fill or empty a holder (`hold_store`), read what is in it from a few metres (`storage_look`), bring back the last plan with K (`last_plan`), turn plans in fine steps (`fine_turn`), see what a building or a repair still needs (`plan_needs`, `repair_info`), and hear about fires that went out and gates left open (`home_fires`, `open_gate`).
- **Handling:** hold F to look closer (`zoom`), press H to run on by yourself (`auto_run`), press N to mark a place on the GPS map (`way_mark`). The line after a pick-up says how many you carry (`pickup_count`), a look at a fire how long it burns (`look_info`). Day and time stand above the inventory (`inventory_clock`), and a line reminds you when you have not saved for long (`save_reminder`).
- **Speed:** on a hard disk a world loads in 44 seconds instead of 66 (measured on one computer, with nothing of the game in its memory yet): the game spends its whole time on loading (`fast_loading`), and what a world needs is read while you are still in the menu, from the second world on (`read_ahead`). The logo before the menu stays 1.5 seconds instead of 5 (`quick_start`). With `high` and `ultra` bushes and stones reach farther (`far_plants`).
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

- `handful` took raw meat from fires and drying racks along with what lay beside it.
- Fires grew darker over hours of play.
- The free camera did not give the view back to the game when the player was knocked down.
- With a gun or the lighter in the hand the free camera fell under the ground.
- The flames of village fires (`distant_camps`) were left out by the game's camera beyond 150 m, and from a hill they were too small to be seen: by night a glow stands over them now.
- `better_lighter` did nothing for the lighter in a single-player world. It reaches 22.5 m now instead of 15, and with `lighter_flame` its violet arc burns like fire.
- Changing an option made the game stutter for a moment: the settings file is written beside the game now.
- No cloud of breath in front of the free camera.
- An edit of `sotf-complete.ini` by hand is no longer overlooked when the mod saves a setting in the same second.
- With the window in the background, `background_fps` no longer slows down the loading of a world.
- After the free camera had been used, the prompt with the key E showed only right beside a thing, and after several uses not at all, until the game was started again.

### Install or update

Close the game, unpack the zip and start `sotf-complete-setup.exe`. It finds the game through Steam, puts 0.1.1 over 0.1.0 and keeps your settings. On Linux, unpack the `-linux.tar.gz` and start `sotf-complete-setup`. [How to install](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/INSTALL.md) explains the Windows warning too.

### Before you play this version

- **Copy your saves first:** `%USERPROFILE%\AppData\LocalLow\Endnight\SonsOfTheForest\Saves`
- Tried in single player with the game's build of 10 September 2026, on one computer with Windows 10 and an RTX 3080. **Not tried yet:** co-op, caves, slow computers and Linux.

Found something? [Open an issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and attach the log archive that the setup program makes for you.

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
