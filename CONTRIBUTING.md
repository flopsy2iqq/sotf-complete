# Contributing

Bug reports, ideas and code are welcome, in English or Russian.

## Bug reports

Use the [bug report form](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and attach the zip from the setup program: start `sotf-complete-setup.exe` in `<game>\sotf-complete` and press **4**. Please try once with the mod switched off (`enabled=off` in `sotf-complete.ini`) and say whether the problem is still there.

## Ideas

Use the feature request form. An idea has the best chance when it makes something that is already in the game feel finished, works in co-op without the other players installing anything, and does not cost much speed.

## Code

The mod is C++20 in `src/`, the setup program is Rust in `installer/`. Building is described in the [README](README.md#building-from-source). Before you open a pull request, run:

```
ctest --test-dir build -C Release
cargo test --manifest-path installer\Cargo.toml
powershell -NoProfile -ExecutionPolicy Bypass -File tools\test-release-tools.ps1
```

The last one needs both programs built and the game closed. It installs into a made-up game folder, never into the real one.

A few rules:

- **No game files.** No assets, no dumps, no decompiled code, no recordings of the game's sounds, neither in the repository nor in an issue.
- **Your own code only.** Ideas from other mods are fine, their code and files are not, unless the licence allows it and you say where it comes from.
- **No other libraries** without talking about it first. The setup program uses only Rust's standard library.
- **Every change of the setup program needs a test** in `installer/tests`.
- **Say only what was tested.** Numbers and effects go into the docs after somebody has seen them in the game, and `docs/FEATURES.md` (in Russian: `docs/FEATURES.ru.md`) says how far a feature is.
- Comments, commit messages and docs are in plain English. The player's texts are in English and Russian.

By contributing you agree that your work is published under the [GPL-3.0](LICENSE).
