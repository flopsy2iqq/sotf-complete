# Compatibility

sotf-complete is a beta. This page says how it is built to get along with co-op and with other mods. So far only sotf-dlssg has been tried together with it in the game; co-op and the other mods have not. When one has, this page will say so.

## Co-op

- The other players do not need the mod, and the host does not need it for your sound, picture, interface and speed.
- World features run in single player and on the host. For a player who joins somebody else's game they are off.
- They change only things the game itself sends to all players. The mod adds no network messages, no items and no objects that a game without the mod would not know.
- Nothing is meant to get into a save that the game could not have written itself.

[FEATURES.md](FEATURES.md) says for every feature who needs the mod.

**Dedicated servers** are not supported. The setup program refuses the server's folder. You can join a dedicated server with the mod: everything that is only yours works, world features do not.

## File names in the game folder

A mod without a loader has to use the name of a Windows file that the game loads. Every such name can be taken only once.

| File | Used by |
|---|---|
| `hid.dll` | **sotf-complete** |
| `dxgi.dll` | sotf-dlssg, ReShade |
| `version.dll` | RedLoader |
| `winhttp.dll` | BepInEx |

If another program already uses `hid.dll`, the setup program asks before it does anything. It can keep that file as a copy and puts it back when you uninstall.

## sotf-dlssg

[sotf-dlssg](https://github.com/flopsy2iqq/sotf-dlssg) by the same author adds DLSS Frame Generation. The two mods use different files and folders and can be installed and removed in any order. sotf-complete does not touch the functions of the game that sotf-dlssg works with.

Tried on 27 December 2026 with sotf-dlssg 0.1.0 at 3X on an RTX 3080: the game drew 111 frames per second, sotf-dlssg added 222, and neither log showed an error of the other.

## RedLoader and its mods

RedLoader and its mods can stay. The setup program does not change them.

Some mods do the same as one of the features of sotf-complete. Such a feature stays out of the way although it is `on`, and the mod's page and the log say why. Set it to `always` in `sotf-complete.ini` if you want it anyway. The mods it looks for in the folder `Mods`:

- Sound Physics SOTF
- More Than Little things
- HideHUD
- RealFog
- RealWeather
- Realistic Seasons

For all others the rule is: sotf-complete changes values relative to what it finds, and when another mod changes the same value, it takes that as the new starting point.

If you miss a mod in the list, or two mods disagree, [open an issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and name the mod.

## ReShade

ReShade uses `dxgi.dll` or `d3d11.dll`, not `hid.dll`, so the files do not collide.

## Linux and Proton

There is [a setup program for Linux](INSTALL.md#linux). It looks for Steam where the usual packages, Flatpak and Snap put it. Steam's Proton then loads the mod's `hid.dll` from the game folder without any setting; Proton 6.3 and later do that. Every build is tested on Linux: installing and uninstalling, and that Wine, which Proton is made from, loads the installed mod.

What those tests cannot show is how the mod's features look and sound in Proton. Nobody has told us about playing with it there yet, on a PC or on a Steam Deck. If you do, [open an issue](https://github.com/flopsy2iqq/sotf-complete/issues/new/choose) and add the log archive.

## Not supported

- Dedicated servers, see above
- VR mods
