//! Collects what a bug report needs into one zip: the mod's logs, settings and
//! install record, the versions of the game and of the mods next to it, and the
//! hardware. Every text goes through `privacy` first. Nothing is sent anywhere.

use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use crate::manifest::Manifest;
use crate::privacy::Scrubber;
use crate::paths::within;
use crate::zip::Archive;
use crate::{os, steam, GAME_EXE, HID, INI, LOG_DIR, MANIFEST, MOD, VERSION};

#[cfg(unix)]
pub use crate::linux::hardware;

/// The most that is taken of one log.
pub const LIMIT: usize = 8 << 20;

pub struct Collected {
    pub archive: PathBuf,
    /// How many logs of the mod were found.
    pub logs: usize,
}

/// Writes the archive into the first of `folders` that takes it.
pub fn collect(game: &Path, folders: &[PathBuf]) -> io::Result<Collected> {
    let scrubber = Scrubber::of_this_pc();
    let time = os::local_time();
    let mut zip = Archive::new(time);
    let mut add = |name: &str, bytes: Vec<u8>| {
        let text = String::from_utf8_lossy(&bytes);
        zip.add(&name.replace('\\', "/"), scrubber.scrub(&text).as_bytes());
    };
    let logs = log_files(game);
    for path in &logs {
        match fs::read(within(game, path)) {
            Ok(bytes) => add(path, shorten(bytes)),
            Err(e) => add(path, format!("this log could not be read: {e}").into_bytes()),
        }
    }
    for path in [INI, MANIFEST] {
        if let Ok(bytes) = fs::read(within(game, path)) {
            add(path, bytes);
        }
    }
    add("versions.txt", versions(game).into_bytes());
    add("hardware.txt", hardware().into_bytes());

    let (year, month, day, hour, minute, second) = time;
    let name = format!("sotf-complete-logs-{year:04}{month:02}{day:02}-{hour:02}{minute:02}{second:02}.zip");
    let bytes = zip.finish();
    let mut error = io::Error::from(io::ErrorKind::NotFound);
    for folder in folders {
        let archive = folder.join(&name);
        match fs::write(&archive, &bytes) {
            Ok(()) => return Ok(Collected { archive, logs: logs.len() }),
            Err(e) => error = e,
        }
    }
    Err(error)
}

/// The mod's text logs. Crash dumps are left where they are: they hold a copy of
/// the game's memory, which nobody can clean of names.
pub fn log_files(game: &Path) -> Vec<String> {
    let mut out: Vec<String> = [MOD, LOG_DIR]
        .into_iter()
        .flat_map(|folder| files(&within(game, folder)).into_iter().map(move |name| format!("{folder}\\{name}")))
        .filter(|path| path.to_lowercase().ends_with(".log"))
        .collect();
    out.sort();
    out
}

fn files(folder: &Path) -> Vec<String> {
    let entries = fs::read_dir(folder).into_iter().flatten().flatten();
    let mut out: Vec<String> = entries.filter(|e| e.path().is_file()).map(|e| e.file_name().to_string_lossy().into_owned()).collect();
    out.sort();
    out
}

/// The beginning and the end of a log that is too long, cut between lines.
pub fn shorten(bytes: Vec<u8>) -> Vec<u8> {
    if bytes.len() <= LIMIT {
        return bytes;
    }
    let head = LIMIT / 4;
    let head = bytes[..head].iter().rposition(|b| *b == b'\n').map_or(head, |at| at + 1);
    let tail = bytes.len() - LIMIT * 3 / 4;
    let tail = bytes[tail..].iter().position(|b| *b == b'\n').map_or(tail, |at| tail + at + 1);
    let mut out = bytes[..head].to_vec();
    out.extend(format!("[{} bytes left out here]\n", tail - head).bytes());
    out.extend(&bytes[tail..]);
    out
}

fn versions(game: &Path) -> String {
    let installed = match Manifest::load(game) {
        Ok(Some(manifest)) => manifest.version,
        Ok(None) => "no".into(),
        Err(e) => format!("the record cannot be read: {e}"),
    };
    let mut out = vec![
        format!("sotf-complete-setup {VERSION}"),
        format!("installed: {installed}"),
        format!("game folder: {}", game.display()),
        format!("Steam build: {}", steam::build_id(game).unwrap_or_else(|| "unknown".into())),
    ];
    out.extend(steam::proton(game).map(|proton| format!("Proton: {proton}")));
    out.push(String::new());
    for name in [
        GAME_EXE,
        "UnityPlayer.dll",
        "GameAssembly.dll",
        HID,
        "dxgi.dll",
        "d3d11.dll",
        "version.dll",
        "winhttp.dll",
        "_RedLoader\\net6\\RedLoader.dll",
        "BepInEx\\core\\BepInEx.Core.dll",
    ] {
        out.push(describe(game, name).unwrap_or_else(|| format!("{name}: not there")));
    }
    out.push(String::new());
    out.push(format!("sotf-dlssg: {}", dlssg_version(game).unwrap_or_else(|| "no log of it".into())));
    for folder in ["Mods", "BepInEx\\plugins"] {
        for name in files(&within(game, folder)).iter().filter(|n| n.to_lowercase().ends_with(".dll")) {
            out.extend(describe(game, &format!("{folder}\\{name}")));
        }
    }
    out.join("\r\n") + "\r\n"
}

fn describe(game: &Path, name: &str) -> Option<String> {
    let path = within(game, name);
    let bytes = fs::read(&path).ok()?;
    let version = os::file_version(&path).map(|v| format!("{} {}, ", v.product, v.version)).unwrap_or_default();
    Some(format!("{name}: {version}{} bytes, SHA-256 {}", bytes.len(), os::sha256(&bytes)))
}

/// sotf-dlssg's DLL has no version resource; the first line of its log names the
/// version: "... INFO sotf-dlssg 0.1.0 (DLSS Frame Generation ...".
fn dlssg_version(game: &Path) -> Option<String> {
    let bytes = fs::read(within(game, "sotf-dlssg\\logs\\bridge.log")).ok()?;
    let first = String::from_utf8_lossy(bytes.split(|b| *b == b'\n').next()?).into_owned();
    let version = first.split_once("INFO sotf-dlssg ")?.1.split_whitespace().next()?;
    Some(format!("sotf-dlssg {version} by its last log"))
}

#[cfg(windows)]
pub fn hardware() -> String {
    use crate::win32::{self, registry_number, registry_text, Root};
    const WINDOWS: &str = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    const CPU: &str = "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
    const PC: &str = "HARDWARE\\DESCRIPTION\\System\\BIOS";
    const CARDS: &str = "SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
    let text = |key: &str, name: &str| registry_text(Root::Machine, key, name).unwrap_or_else(|| "?".into());
    let gigabytes = |bytes: u64| format!("{:.1} GB", bytes as f64 / f64::from(1 << 30));

    let build = text(WINDOWS, "CurrentBuild");
    let mut name = text(WINDOWS, "ProductName");
    if build.parse::<u32>().is_ok_and(|b| b >= 22000) {
        // Windows 11 still calls itself 10 there.
        name = name.replace("Windows 10", "Windows 11");
    }
    let update = registry_number(Root::Machine, WINDOWS, "UBR").unwrap_or(0);
    let threads = std::thread::available_parallelism().map_or(0, usize::from);
    let mut out = vec![
        format!("{name} {}, build {build}.{update}", text(WINDOWS, "DisplayVersion")),
        format!("PC: {} {}", text(PC, "SystemManufacturer"), text(PC, "SystemProductName")),
        format!("CPU: {}, {threads} threads", text(CPU, "ProcessorNameString")),
        format!("memory: {}", gigabytes(win32::memory())),
        "(Windows also lists graphics cards that are no longer in the PC)".into(),
    ];
    for i in 0..32 {
        let key = format!("{CARDS}\\{i:04}");
        let Some(card) = registry_text(Root::Machine, &key, "DriverDesc") else { continue };
        let memory = registry_number(Root::Machine, &key, "HardwareInformation.qwMemorySize").map_or("? GB".into(), gigabytes);
        out.push(format!("graphics: {card}, {memory}, driver {} ({})", text(&key, "DriverVersion"), text(&key, "DriverDate")));
    }
    out.extend(win32::displays().into_iter().map(|d| format!("monitor on {d}")));
    out.join("\r\n") + "\r\n"
}
