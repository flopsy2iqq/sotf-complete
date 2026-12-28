# Autopilot

A tool for developing the mod: it plays the real game from a text file, to test features and to film them without a
person at the keyboard. It is not in the shipped ini and not on the settings page. Switch it on in
`<game>\sotf-complete\sotf-complete.ini`:

```ini
[debug]
autopilot=test.txt
```

The script is `<game>\sotf-complete\test.txt`. It starts as soon as the mod runs, normally in the main menu. After its
last line the world stays as it is, and the autopilot waits: write the file again and it runs again. So a session can be
driven step by step from outside the game. Another file name in the ini starts that one.

Everything is in `sotf-complete.log`: `>` when a command starts, `ok` or `FAILED` with the seconds it took, `finished` or
`STOPPED` at the end.

## Limits

- **Single player only.** In a network game the script stops.
- **Nothing is saved.** From the first script on, the game writes no save until it is closed, not even by hand in the
  pause menu. Never start one in a session you want to keep.
- **The first fault of any feature of the mod ends the script**, as does a command that fails or takes too long. Camera,
  hands, interface, time, weather and the mod's settings are then put back.
- Changes of the mod's settings are for the session only and never reach the ini.
- While the window is not in front, the game mutes its sound; it goes on running.

## A script

One command per line; `#` starts a comment; names with spaces go in quotes.

```
newgame creative
wait_world
godmode on
teleport -300 ground 420 90
time 18:30
freeze_time on
weather heavy
wait 20                      # the clouds need a while, the world gets wet
mod off
fps 15 "rain, without the mod"
mod on
wait 5
fps 15 "rain, with the mod"
hud off
hands off
path beach.txt 20
quit
```

| In front of a command | |
|---|---|
| `try COMMAND` | A failure is logged and the script goes on. |
| `within SECONDS COMMAND` | Another time limit than the command's own. |

`loop N` ... `end` repeats; `include FILE` runs another script in place.

## Commands

| Command | What it does |
|---|---|
| `newgame [normal\|hard\|hardsurvival\|peaceful\|creative]` | From the main menu, with the menu's own buttons. |
| `wait_world` | Until the world is there and still for three seconds; skips the opening and the crash. |
| `wait SECONDS` | While `record` runs, seconds of the film; that also holds for keys. |
| `time H[:M]`, `freeze_time on\|off`, `time_speed X` | Time of day; how fast it goes (1 is normal, 60 for a time lapse). |
| `timescale X` | Slow motion, 0.05 to 4, for everything in the game. |
| `season spring\|summer\|autumn\|winter` | At once, and it stays. |
| `weather clear\|cloudy\|light\|medium\|heavy\|snow\|lightning` | With its clouds, at once; it stays until the next one. `snow` also makes it winter. |
| `lightning` | One stroke near by. |
| `teleport X Y Z [YAW]` | Onto what is below that point; `ground` for Y takes the terrain, whatever its height. |
| `goto CLASS [NUMBER] [METRES]` | To the nearest object of a class, or the second, third... |
| `find CLASS [AMOUNT]` | Lists the nearest objects with their positions. `Construction.FireStructure`, or a bare name. |
| `where` | Player and camera in the log, the camera as a line for `cam` and for a path file. |
| `look YAW PITCH` | The player's own view, until the crosshair is there. Not while the film camera has the view. |
| `look at X Y Z`, `look at CLASS [NUMBER]` | At a point; at the nearest object of a class, or the second, third... |
| `look at here METRES [SIDEWAYS]` | At the ground in front of the player. |
| `look at built [NUMBER] [HIGHER]` | At the near side of a log from `build`; 1 is the last one that still stands. |
| `key NAME [SECONDS]`, `key NAME down\|up` | Presses a key or mouse button, below. |
| `menu pause\|options\|back`, `menu tab NAME` | The pause menu, the options page and its tabs `gameplay`, `display`, `graphics`, `audio`, `controls`, `mod`, with the menus' own buttons. |
| `cam X Y Z YAW PITCH [ROLL] [FOV]` | Puts the camera there, as a cut. `cam here [FOV]` stops it where it is, `cam off` gives it back. |
| `path FILE [SECONDS] [async]` | Flies along the points of a file, below. With `async` the script goes on meanwhile. |
| `wait_path` | Until that flight has ended. |
| `hud on\|off`, `hands on\|off` | The whole interface; the player's hands and body with all they hold. |
| `hints on\|off` | The game's tutorial messages in the corner. |
| `godmode on\|off` | |
| `enemies on\|off\|none` | `off`: no cannibals and creatures. `none`: no animals and companions either. |
| `give ITEM [AMOUNT]`, `equip ITEM` | By name, part of a name, or number. |
| `build list` | All buildings and prefabs of this version, in the log. |
| `build fire\|tarp\|NAME [METRES]` | Finished, on the ground in front of the player. `build prefab NAME` for a prefab. |
| `build at X Y Z YAW NAME` | The same at a place of your own. |
| `build beam X Y Z YAW` | One log on the ground, its middle there, pointing to YAW. |
| `build wall X Y Z YAW [LOGS]` | The same with LOGS more on top of it, 4 unless said, until the wall is complete. |
| `build gate X Y Z YAW`, `build gate here [METRES] [SIDEWAYS]` | A palisade of five logs with a gate in it, across the view. Its handle: `look at Construction.DefensiveWallGateInteraction`. |
| `build beam here [METRES] [SIDEWAYS]`, `build wall here [METRES] [SIDEWAYS] [LOGS]` | In front of the player, across the view. |
| `clearing [METRES]` | To the nearest flat, empty and dry ground with that radius (5 unless said): new games start anywhere. A new building site: `look at built` and `expect logs` count from here. |
| `plan NAME`, `plan off` | Takes the plan of a building in hand, as from the book; puts it away. |
| `expect logs AMOUNT`, `expect plan on\|off` | Fails when not that many logs of this site stand, or the plan is not in the hand. |
| `expect usable NAME\|nothing` | Fails when the key E would not take a thing with this in its name, or would take one. |
| `console LINE` | A line for the game's own debug console. |
| `animal FEATURE [KIND]` | Lets an animal of the mod appear in front of the camera now, whatever the hour, the season and the weather, and logs how far away and how many pixels wide it is: `sky_birds` (`small`, `crows`, `geese`, `hawk`), `startled_crows`, `dusk_bats` (`bats`, `cave`), `fish_jump` (needs a lake in front, 5 to 20 m away; ends when the fish is at its highest), `butterflies`, `dragonflies`, `distant_calls` (`loon`, `woodpecker`, `crows`). The feature has to be on. |
| `friend me` | What the game sends to the others about the player: name, down, in bed, in which cave. |
| `friend NAME METRES [SIDEWAYS]` | A friend who is not there, with the sign the game hangs over a real one, in front of the player. The features for co-op take them for one. |
| `friend NAME down\|up\|asleep\|awake\|cave\|surface\|gone` | What becomes of them. |
| `feature ID\|all on\|off\|always\|preset` | One feature of the mod, or all but the camera. |
| `option ID NAME VALUE` | One option of a feature, as in the ini. |
| `mod on\|off` | The whole mod at once, for before and after. |
| `quality auto\|low\|medium\|high\|ultra` | The quality preset. |
| `state` | All features with their state, reason and cost. |
| `fps SECONDS [LABEL]` | Frame rate, 1 % low, processor, graphics card and the mod's cost; also a line in `fps.csv`. |
| `mark TEXT` | A line with the seconds since the script started, for cutting. |
| `screenshot NAME [SCALE]` | `shots\NAME.png`. |
| `record NAME [FPS]`, `record off` | Every frame as `shots\NAME\000001.png`, in game time: smooth however slow the computer is, without sound. |
| `onfail quit\|stay` | Closes the game when the script stops. |
| `release` | Puts everything back, as after a fault. |
| `quit` | Closes the game without saving. |

`ground` works for Y wherever `teleport` takes it. For a log that lies about, look at the ground a little ahead and use
`console spawnitem 78`.

### The lab

For trying out what a change would look like before anybody writes a feature for it. `release` and the end of the game
put everything back.

| Command | What it does |
|---|---|
| `global NAME ?`, `global NAME X [Y Z W]`, `global NAME off` | Reads a shader variable, or holds it at a value. |
| `volume CLASS FIELD VALUE...`, `volume off` | Overrides a parameter of a volume component, above the game's own volumes. |
| `field CLASS FIELD ?`, `field CLASS FIELD VALUE`, `field CLASS FIELD off` | The same for a number in the nearest object of a class. |
| `resolution W H`, `resolution off` | A window of that size, also one larger than the screen, for films. The game saves the size when it closes, so end with `off`. |
| `canvas window W H` | Leaves the camera alone and films the window as it is, with the interface. The window has to have that size: `resolution W H` first. A PNG in 4K takes most of a second, and the game then no longer notices a held key. |
| `canvas W H`, `canvas off` | The camera draws into a picture of that size instead of onto the screen, without the interface. For films in 4K: see [A film in 4K](#a-film-in-4k). |
| `places` | The game's own list of places, and the times of the keys that are held. |

### Keys

`a` to `z`, `0` to `9`, `f1` to `f12`, `space`, `enter`, `tab`, `shift`, `ctrl`, `escape`, `backspace`, the arrows `left`,
`right`, `up`, `down`, and the mouse buttons `lmb`, `rmb`, `mmb`. Nothing else, so no Alt and no Windows key.

- They are pressed inside the game's own input system. Windows never hears of them: they cannot reach another program, and
  the mod's own hotkeys, which ask Windows, do not see them either.
- The game takes keys only while its window is in front. When it is not, the command fails.
- All of them go up when the script ends or fails and when the window goes to the back.

### A film in 4K

`record` writes each frame as a PNG, which takes about 0.7 seconds in 4K. While a canvas is there it hands the bare frames to a program that is waiting for them instead, and that is about seventeen times as fast:

```
python tools/film_server.py <ffmpeg.exe> <folder>
```

```
quality high
canvas 3840 2160
record lake 60
path lake.txt 8
record off
canvas off
```

The result is `<folder>\lake.mkv`, encoded by the graphics card (NVENC). Set the quality by hand first: 4K is slow, and on `auto` the mod would step down while you film. A script that stops puts the canvas away, so begin a new one with `canvas` again.

## The scripts in tools/autopilot

Copy them next to the ini, and name one there.

| Script | Start it in | |
|---|---|---|
| `interface.txt` | the main menu | The mark under the title, the mod's page in the options. |
| `interface_pause.txt` | a loaded world | The same page from the pause menu. |
| `building.txt` | a loaded world | The four building features, each off and on. |
| `base_life.txt` | a loaded world of a normal game | Holders, plans, repairs and fires: the features that help with living in a base. |
| `animals.txt` | a loaded world | Every small animal of the mod, called before the camera and photographed. |
| `prompt.txt` | a loaded world | The prompt with the key E, before and after the free camera. |
| `all.txt` | the main menu | All of them, with a new creative game in between. |
| `loading.txt` | the main menu | How long a world loads, with and without the two loading features. `tools/cold_files.py` first. |

What a script can judge it says with `expect`; `FAILED` in the log is a test that did not pass. The rest is in the
pictures.

## A path

```
seconds 20              # or: speed 6, in metres per second
ease 1.5                # seconds to speed up and to slow down
look 10 25 -300         # optional: always look at this place
# x y z yaw pitch [roll] [fov]
-120.0 14.0 300.0  45 -5  0 60
 -80.0 16.0 330.0  60 -8  5 55
 -20.0 22.0 340.0  90 -3  0 50
```

The camera flies through all points on one smooth curve at a constant speed. Yaw is the compass direction (0 is +z, 90 is
+x), pitch is up, roll tilts to the left. `where` prints the camera in this form, and the photo camera (`cinema`, F9 in the
game) writes its points to `camera.txt` in the same form, so a flight set by hand can be played by a script.

Trees, grass, creatures, weather and the sound follow the camera wherever it goes. The player does not: `hands off` hides
them, and a flight should start and end on the side of a cave's entrance the player is on.
