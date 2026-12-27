//! What only Linux needs. The game runs in Steam's Proton there, which is Wine, and
//! Wine takes its own hid.dll before the one in the game folder. An entry in the
//! registry of the game's Wine prefix turns that round, for this game's program only:
//!
//! ```text
//! [Software\\Wine\\AppDefaults\\SonsOfTheForest.exe\\DllOverrides]
//! "hid"="native,builtin"
//! ```
//!
//! `builtin` has to be in it, because the mod's hid.dll loads Wine's own one for the
//! controllers. The registry is the file `user.reg`. The prefix's wineserver reads it
//! when it starts and writes it when it ends, so it is only edited while none runs.

use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use crate::paths::replace;
use crate::{wine_reg, STEAM_APP};

const KEY: &str = "Software\\Wine\\AppDefaults\\SonsOfTheForest.exe\\DllOverrides";
const NAME: &str = "hid";
const VALUE: &str = "native,builtin";
/// Added to the file's name for the copy of how it was.
const BACKUP: &str = ".before-sotf-complete";

/// What was put into the registry, and is taken out of it again.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Written {
    /// The value and the key around it.
    Key,
    /// The value, in a key that was there.
    Value,
}

#[derive(Debug)]
pub enum Stop {
    /// The game folder is in no Steam library, so nobody knows its prefix.
    NoLibrary,
    /// Steam makes the prefix, with this file in it, at the first start of the game.
    NoPrefix(PathBuf),
    /// Proton still runs.
    Busy,
    /// The player has another setting for hid.dll.
    Theirs(String),
    Failed(PathBuf, io::Error),
}

/// `<library>/steamapps/compatdata/1326470` for `<library>/steamapps/common/<game>`.
fn data_folder(game: &Path) -> Option<PathBuf> {
    let common = game.parent().filter(|dir| dir.file_name().is_some_and(|name| name == "common"))?;
    Some(common.parent()?.join("compatdata").join(STEAM_APP))
}

/// The registry file and its text.
fn registry(game: &Path) -> Result<(PathBuf, Vec<u8>), Stop> {
    let file = data_folder(game).ok_or(Stop::NoLibrary)?.join("pfx").join("user.reg");
    // Through a link to the file itself, which `replace` would otherwise take away.
    let file = file.canonicalize().map_err(|_| Stop::NoPrefix(file))?;
    match fs::read(&file) {
        Ok(text) if wine_reg::is_registry(&text) => Ok((file, text)),
        Ok(_) => Err(Stop::Failed(file, io::Error::new(io::ErrorKind::InvalidData, "not a Wine registry file"))),
        Err(e) => Err(Stop::Failed(file, e)),
    }
}

fn backup_of(file: &Path) -> PathBuf {
    let mut name = file.file_name().unwrap_or_default().to_os_string();
    name.push(BACKUP);
    file.with_file_name(name)
}

/// Whether Wine reads the setting as `native,builtin`: only the first letter of each
/// word counts for it (parse_load_order in dlls/ntdll/unix/loadorder.c).
fn is_native_builtin(value: &str) -> bool {
    let letters = value.split([',', ' ', '\t']).filter_map(|word| word.chars().next()).map(|c| c.to_ascii_lowercase());
    letters.filter(|c| "nb".contains(*c)).take(2).eq(['n', 'b'])
}

/// Makes Proton load the mod's hid.dll. `None` when it does so already. `busy` says
/// whether a wineserver runs for a prefix.
pub fn switch_on(game: &Path, busy: &dyn Fn(&Path) -> bool) -> Result<Option<Written>, Stop> {
    let there = |text: &[u8]| match wine_reg::get(text, KEY, NAME) {
        Some(value) if is_native_builtin(&value) => Ok(true),
        Some(value) => Err(Stop::Theirs(value)),
        None => Ok(false),
    };
    let (file, text) = registry(game)?;
    if there(&text)? {
        return Ok(None);
    }
    if busy(file.parent().unwrap_or(&file)) {
        return Err(Stop::Busy);
    }
    // Once more, because a wineserver that has just ended wrote the file.
    let (file, text) = registry(game)?;
    if there(&text)? {
        return Ok(None);
    }
    let (new, new_key) = wine_reg::add(&text, KEY, NAME, VALUE);
    let backup = backup_of(&file);
    fs::write(&backup, &text).map_err(|e| Stop::Failed(backup, e))?;
    replace(&file, &new).map_err(|e| Stop::Failed(file, e))?;
    Ok(Some(if new_key { Written::Key } else { Written::Value }))
}

/// Takes out what `switch_on` put in, and its copy of the file. A prefix that is
/// gone, or a setting the player has changed since, is left as it is.
pub fn switch_off(game: &Path, written: Written, busy: &dyn Fn(&Path) -> bool) -> Result<(), Stop> {
    let ours = |text: &[u8]| wine_reg::get(text, KEY, NAME).is_some_and(|value| value == VALUE);
    let (file, text) = match registry(game) {
        Err(Stop::NoPrefix(_) | Stop::NoLibrary) => return Ok(()),
        other => other?,
    };
    if ours(&text) {
        if busy(file.parent().unwrap_or(&file)) {
            return Err(Stop::Busy);
        }
        let (file, text) = registry(game)?;
        if ours(&text) {
            let new = wine_reg::remove(&text, KEY, NAME, written == Written::Key);
            replace(&file, &new).map_err(|e| Stop::Failed(file, e))?;
        }
    }
    let _ = fs::remove_file(backup_of(&file));
    Ok(())
}

/// For the log archive: which Proton ran the game last, and what it does with
/// hid.dll. `None` where the game has never run in one.
pub fn describe(game: &Path) -> Option<String> {
    let data = data_folder(game)?;
    let version = fs::read_to_string(data.join("version")).ok()?;
    // The second line of config_info is a folder inside that Proton.
    let info = fs::read_to_string(data.join("config_info")).unwrap_or_default();
    let place = info.lines().nth(1).unwrap_or("?");
    let hid = registry(game).ok().and_then(|(_, text)| wine_reg::get(&text, KEY, NAME));
    Some(format!("Proton: {} ({place})\r\nhid.dll in Proton: {}", version.trim(), hid.as_deref().unwrap_or("not set")))
}
