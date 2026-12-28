# Developing sotf-complete

The mod is one DLL, `hid.dll`, in the game's folder. Windows lets the game load it in place of the system file of the
same name; it passes every call on to the real one, waits until the game is up, and then runs its features once per
frame on Unity's main thread. There is no mod loader and no C#: the mod calls the game's compiled functions directly.

You need Visual Studio 2022 with the C++ tools, CMake 3.24 or newer, and Python 3 for the checks. The build downloads
nothing.

```
cmake -S . -B .work/build -G "Visual Studio 17 2022" -A x64
cmake --build .work/build --config Release
ctest --test-dir .work/build -C Release --parallel 8 --output-on-failure
```

The results are `.work/build/Release/hid.dll` and `sotf-complete.ini` beside it. The ini is generated from the code.
`.work` is ignored by git: builds, dumps and rendered audio belong there and never into a commit.

## Where things are

| Path | What it is |
| --- | --- |
| `src/features/*.cpp` | The features, one file each. CMake finds new files by itself. |
| `src/core/feature.h` | The class every feature derives from, and the rules it has to keep. |
| `src/core/frame.h` | What a feature knows about the game on a tick: place, camera, room, weather, time, role, quality. |
| `src/core/bind.h` | `SC_CLASS`, `SC_METHOD`, `SC_FIELD`, `SC_ICALL`: names of the game with their types. |
| `src/core/options.h` | Values the player can change. |
| `src/core/borrow.h` | `Borrowed<T>`: changing a value that the game changes too. |
| `src/core/unity.h` | Objects, components, transforms, rays, materials, time, text. |
| `src/core/hdrp.h` | Lights, and volumes with overrides (fog, exposure, bloom and so on). |
| `src/core/particles.h` | Particle systems of the mod's own. |
| `src/core/fmod.h` | Sound: events, buses, parameters, filters. |
| `src/core/events.h` | An extra hook, for the rare feature that cannot do without. |
| `src/core/compat.h` | Which other mods are installed. |
| `src/core/runner.h`, `host.h`, `world.h`, `quality.h`, `settings.h` | The machinery behind it. |
| `tests/fake_game.h` | A game for tests, without the game. |
| `tests/example_feature.cpp` | A whole small feature with comments. Start by reading it. |

## Writing a feature

1. **Find the names.** Make a dump of your copy of the game with Il2CppDumper and point `SC_DUMP` at its `dump.cs`.
   Then `python tools/dump_query.py ShutterControl` prints a class as finished binding lines, `--search Shutter` lists
   class names and `--uses ShutterControl` finds who refers to it.
2. **Copy `tests/example_feature.cpp`** to `src/features/<id>.cpp` and change it. Nothing else has to be registered:
   the object made by `SC_FEATURE` puts the feature on the list, into the ini and on the settings page.
3. **Write the test** in `tests/test_<id>.cpp` along the lines of `tests/test_example.cpp`. A `FakeGame` contains every
   class and member that any binding names, so there is nothing to set up but the objects your feature looks for.
4. **Run `python tools/check_bindings.py`.** It compares every binding with the dump: class, name, parameter types,
   return type, static or not, the size of structs and enums. It has to report 0 wrong. The compiler has already
   refused C++ types that do not fit the literal.

### The rules

- `Tick` and `Reset` run on the main thread. Start no threads that touch the game.
- `Reset` puts back every value and destroys every object. It is called when the feature is switched off, when the
  player leaves the world and after a fault, possibly twice, possibly when the game's objects are gone.
- A value the game writes too is borrowed (`Borrowed<T>`), never owned. Other mods keep their say this way as well.
- Objects are kept over frames in a `ManagedRef`, and pass `unity::Alive` before they are used again.
- A search for a script class (MonoBehaviour) takes 40 to 100 ms in a loaded world, whatever it finds, and everybody
  sees that. `unity::FindAll` and `unity::Scan` therefore refuse scripts. Take the game's own managers and lists, or
  `unity::Scan` over an engine class (Light, Rigidbody) and `GetComponent` on each, or an `Overlap` around the player.
  For something that is there from the start of a world and that nothing leads to, there is `unity::ScriptSearch`: it
  searches once per world, behind the black screen. The fake game fails a test whose feature searches during play.
- The first use of anything is slow: a class, a shader, a picture that is drawn by code. For the first two seconds in a
  world `frame.unseen` says that the game's black screen hides it, and the first ticks of all features are spread over
  that time. Do there what play would need later, also when there is nothing to show yet; `life::Emitter::WarmUp` does
  it for particles. The two seconds are counted in `frame.dt`, so a hitch does not use them up.
- Once a minute the log says whose ticks took more than 2 ms (`ticks above 2 ms: ...`). It should say `none`.
- No managed allocation per tick; functions that allocate say so in their header.
- All features together have 0.30 ms per frame. The log has the cost of the dearest three once a minute. A feature that
  takes more than 0.15 ms on average is run less often, so always move things by `frame.dt`, which is the time since
  the feature's own last tick. A key counts as pressed in one frame only: a feature that asks for one sets
  `everyFrame` and is never run less often.
- `frame.tier` says what the computer can afford. On `low` the mod must cost less than it saves.
- Give titles, help and options in English and Russian. They are what the player reads.
- `kind` says whom it concerns: `kLocal` for what this player sees and hears, `kHost` for what changes the world for
  everybody (such a feature is off for guests by itself), `kSelf` for the player's own body.

### Things worth knowing

- **Polling instead of callbacks.** A C# delegate cannot be made safely from C++ here, so compare a value with that of
  the last tick instead of subscribing to an event. When the moment itself is needed, `events.h` places a hook; it
  refuses functions that belong to the mod's sibling sotf-dlssg or that the linker shares between many methods.
- **Many names in the dump have no code.** The game was built with unused code removed. `check_bindings.py` tells. The
  engine often still has the function: `SC_ENGINE_ICALL` binds it by the name in UnityPlayer.dll.
- **A particle material has to come from the game.** `particles::MaterialNames()` lists what is loaded; shaders cannot
  be compiled at run time.
- **Volumes** of the mod are made with `hdrp::OwnVolume`. Pick a priority above the game's, override only the
  parameters you mean, and fade with `SetWeight`.
- **FMOD keeps mixer channels only while something plays**, so `fmod::Filter::Update` belongs into every tick.

### Sound without the game

`fmod_bench` loads the installed game's sound engine and banks read-only and mixes faster than real time. It runs the
same `fmod.h` as the mod:

```
fmod_bench list rain
fmod_bench buses
fmod_bench play "event:/ambient/amb_streamed/rain" --seconds 20 --meter "bus:/SFX" --lowpass "bus:/SFX=900"
fmod_bench play "event:/ambient/amb_streamed/rain" --wav .work/rain.wav
```

`SC_GAME` names the game's folder. A test can use the same `bench::Bench` (see `tests/test_fmod.cpp`); it has to pass
quietly where the game is not installed. Rendered files contain the game's audio and are never published; the bench
refuses to write outside of a `.work` folder.

## What the tests can and cannot say

The unit tests run on a fake `GameAssembly.dll`. They show that a feature finds its objects, changes the right values
and puts them back, and that a fault in it harms nothing else. The binding check shows that the names and types are
those of the real game. Neither shows how it looks, sounds or feels: that takes the game itself. `docs/FEATURES.md` keeps
the three apart: "written" has only passed the tests, "runs" has run in the game without errors, and "works" is said only
of what somebody has seen, heard or measured there.

The build on GitHub has no dump and no game, so it skips the binding check and the sound tests. Run them locally before
you propose a change.

## The website

<https://flopsy2iqq.github.io/sotf-complete/> is made by `site/build.py` and published by GitHub Pages from `docs/` on `main`. Do not edit the pages in `docs/` by hand: change the files in `site/`, or `docs/FEATURES*.md` and `docs/INSTALL*.md`, which become two of its pages. Then run

```
python site/build.py
```

It needs nothing but Python, writes both languages, and says when a link leads nowhere. The workflow `site.yml` runs the same with `--check`.

After a release is out, run `python site/build.py --release` and push: only then do the download buttons of the site lead to the new version. The numbers of features come from `docs/FEATURES.md` by themselves.
