//! What is in the game folder.

use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use crate::manifest::Manifest;
use crate::paths::within;
use crate::pe::{self, FileVersion};
use crate::{os, GAME_EXE, HID, MOD, SERVER_EXE};

#[derive(Debug, PartialEq, Eq)]
pub enum Wrong {
    NoFolder,
    /// The dedicated server draws nothing and plays nothing.
    Server,
    NoGame,
}

pub fn check(dir: &Path) -> Result<(), Wrong> {
    if !dir.is_dir() {
        Err(Wrong::NoFolder)
    } else if dir.join(SERVER_EXE).is_file() {
        Err(Wrong::Server)
    } else if !dir.join(GAME_EXE).is_file() {
        Err(Wrong::NoGame)
    } else {
        Ok(())
    }
}

/// The game folder a user means: the folder itself, the game's program in it, or a
/// folder right inside it. A path that leads nowhere comes back as it is.
pub fn locate(given: &Path) -> PathBuf {
    let given = std::path::absolute(given).unwrap_or_else(|_| given.to_path_buf());
    // Without a separator at its end, which `absolute` keeps.
    let given: PathBuf = given.components().collect();
    match given.parent() {
        Some(parent) if !given.join(GAME_EXE).is_file() && parent.join(GAME_EXE).is_file() => parent.to_path_buf(),
        _ => given,
    }
}

/// The mods and loaders this one is built to run next to, each with its DLL.
pub fn neighbours(game: &Path) -> Vec<&'static str> {
    [
        ("dxgi.dll", "sotf-dlssg", "sotf-dlssg (dxgi.dll)"),
        ("version.dll", "_RedLoader", "RedLoader (version.dll)"),
        ("winhttp.dll", "BepInEx", "BepInEx (winhttp.dll)"),
    ]
    .into_iter()
    .filter(|(dll, folder, _)| within(game, dll).is_file() && within(game, folder).is_dir())
    .map(|(_, _, text)| text)
    .collect()
}

#[derive(Debug, PartialEq, Eq)]
pub enum Hid {
    Absent,
    Ours,
    /// Another program's, with what it says about itself.
    Foreign(Option<FileVersion>),
}

/// Whose hid.dll lies in the game folder. Ours is the one the manifest names, or
/// one that carries the mod's name (copied by hand, or its manifest was lost).
pub fn hid(game: &Path, manifest: Option<&Manifest>) -> io::Result<Hid> {
    let path = within(game, HID);
    let bytes = match fs::read(&path) {
        Ok(bytes) => bytes,
        Err(e) if e.kind() == io::ErrorKind::NotFound => return Ok(Hid::Absent),
        Err(e) => return Err(e),
    };
    let recorded = manifest.and_then(|m| m.hash_of(HID)) == Some(os::sha256(&bytes).as_str());
    if recorded || carries_our_name(&bytes) {
        return Ok(Hid::Ours);
    }
    Ok(Hid::Foreign(os::file_version(&path)))
}

fn carries_our_name(bytes: &[u8]) -> bool {
    let wide: Vec<u8> = MOD.encode_utf16().flat_map(u16::to_le_bytes).collect();
    [MOD.as_bytes(), &wide].iter().any(|name| bytes.windows(name.len()).any(|w| w == *name))
}

/// The functions the game's UnityPlayer.dll takes from hid.dll that `dll` does not
/// have. With one missing, the game would not start.
pub fn missing_functions(game: &Path, dll: &[u8]) -> Vec<String> {
    let needed = fs::read(game.join("UnityPlayer.dll")).ok().and_then(|unity| pe::imports_from(&unity, HID)).unwrap_or_default();
    let offered = pe::exports(dll).unwrap_or_default();
    needed.into_iter().filter(|name| !offered.contains(name)).collect()
}
