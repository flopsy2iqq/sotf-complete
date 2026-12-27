//! Finds the game through Steam: on Windows the registry names the Steam folder, on
//! Linux it is one of a few, and Steam's own files name its libraries.

use std::fs;
use std::path::{Path, PathBuf};

use crate::{GAME, GAME_EXE, SERVER_EXE, STEAM_APP};

/// The Steam folders the registry names, then Steam's default folder.
#[cfg(windows)]
pub fn roots() -> Vec<PathBuf> {
    use crate::win32::{registry_text, Root};
    let mut out: Vec<PathBuf> = [
        registry_text(Root::User, "Software\\Valve\\Steam", "SteamPath"),
        registry_text(Root::Machine, "SOFTWARE\\WOW6432Node\\Valve\\Steam", "InstallPath"),
        registry_text(Root::Machine, "SOFTWARE\\Valve\\Steam", "InstallPath"),
    ]
    .into_iter()
    .flatten()
    .map(|path| PathBuf::from(path.replace('/', "\\")))
    .collect();
    if let Some(programs) = std::env::var_os("ProgramFiles(x86)") {
        out.push(Path::new(&programs).join("Steam"));
    }
    out
}

#[cfg(unix)]
pub fn roots() -> Vec<PathBuf> {
    linux_roots(&std::env::var_os("HOME").map(PathBuf::from).unwrap_or_default())
}

/// The Steam folders in a home folder: of the usual packages, of Debian's own, of
/// Flatpak and of Snap. Most of them are links to one another.
pub fn linux_roots(home: &Path) -> Vec<PathBuf> {
    let places = [
        ".local/share/Steam",
        ".steam/steam",
        ".steam/root",
        ".steam/debian-installation",
        ".var/app/com.valvesoftware.Steam/.local/share/Steam",
        ".var/app/com.valvesoftware.Steam/data/Steam",
        "snap/steam/common/.local/share/Steam",
    ];
    once(places.map(|place| home.join(place)).into_iter().filter(|dir| dir.is_dir()))
}

/// Every folder once, by its first name, whatever links lead to it.
fn once(folders: impl IntoIterator<Item = PathBuf>) -> Vec<PathBuf> {
    let mut real: Vec<PathBuf> = Vec::new();
    let mut out = Vec::new();
    for folder in folders {
        let target = folder.canonicalize().unwrap_or_else(|_| folder.clone());
        if !real.contains(&target) {
            real.push(target);
            out.push(folder);
        }
    }
    out
}

/// The texts in quotes on one line of a Steam file, with `\\` read as `\`.
fn quoted(line: &str) -> Vec<String> {
    let mut out = Vec::new();
    let mut chars = line.chars();
    while chars.by_ref().any(|c| c == '"') {
        let mut text = String::new();
        while let Some(c) = chars.next() {
            match c {
                '"' => break,
                '\\' => text.extend(chars.next()),
                _ => text.push(c),
            }
        }
        out.push(text);
    }
    out
}

/// The libraries in the text of `libraryfolders.vdf`: `"path" "D:\\Steam"` today,
/// `"1" "D:\\Steam"` before 2021.
pub fn library_folders(text: &str) -> Vec<PathBuf> {
    text.lines()
        .map(quoted)
        .filter_map(|pair| {
            let [key, value] = pair.try_into().ok()?;
            let is_path = key.eq_ignore_ascii_case("path") || key.bytes().all(|b| b.is_ascii_digit());
            (is_path && value.contains(['\\', '/'])).then(|| PathBuf::from(value))
        })
        .collect()
}

fn read(path: &Path) -> String {
    fs::read(path).map(|bytes| String::from_utf8_lossy(&bytes).into_owned()).unwrap_or_default()
}

/// One value of the file Steam keeps about the installed game.
fn app_value(library_apps: &Path, key: &str) -> Option<String> {
    read(&library_apps.join(format!("appmanifest_{STEAM_APP}.acf"))).lines().find_map(|line| {
        let [name, value] = quoted(line).try_into().ok()?;
        (name.eq_ignore_ascii_case(key) && !value.is_empty()).then_some(value)
    })
}

/// The libraries of these Steam folders. The first one of each is the Steam folder
/// itself, which Flatpak's Steam names as it looks from inside of its container.
pub fn libraries(roots: &[PathBuf]) -> Vec<PathBuf> {
    once(roots.iter().flat_map(|root| {
        let mut libraries = vec![root.clone()];
        libraries.extend(library_folders(&read(&root.join("steamapps").join("libraryfolders.vdf"))));
        libraries
    }))
}

/// The first folder with the game in the libraries of these Steam folders. A
/// library on a drive that is gone is passed over.
pub fn find_game(roots: &[PathBuf]) -> Option<PathBuf> {
    libraries(roots)
        .into_iter()
        .map(|library| {
            let apps = library.join("steamapps");
            let folder = app_value(&apps, "installdir").unwrap_or_else(|| GAME.into());
            apps.join("common").join(folder)
        })
        .find(|dir| dir.join(GAME_EXE).is_file() && !dir.join(SERVER_EXE).is_file())
}

/// Steam's number of the installed build. The same file also names the owner's
/// Steam account, so nothing else is taken from it.
pub fn build_id(game: &Path) -> Option<String> {
    let id = app_value(game.parent()?.parent()?, "buildid")?;
    id.bytes().all(|b| b.is_ascii_digit()).then_some(id)
}

/// The Proton that ran the game last, and a folder inside of it. `None` where the
/// game has not run in one.
pub fn proton(game: &Path) -> Option<String> {
    let data = game.parent()?.parent()?.join("compatdata").join(STEAM_APP);
    let version = fs::read_to_string(data.join("version")).ok()?;
    // The second line of config_info is that folder.
    let info = read(&data.join("config_info"));
    Some(format!("{} ({})", version.trim(), info.lines().nth(1).unwrap_or("?")))
}
