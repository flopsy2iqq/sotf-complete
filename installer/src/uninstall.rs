//! Removes what the manifest names, as long as it is still what was installed.

use std::collections::BTreeSet;
use std::fs;
use std::io;
use std::path::Path;

use crate::game::{self, Hid};
use crate::manifest::{Entry, Manifest};
use crate::paths::within;
use crate::{logs, os, HID, HINTS, INI, LOG_DIR, MANIFEST, MOD, SETUP, SETUP_OLD};

#[derive(Debug, Default)]
pub struct Report {
    /// The hid.dll in the game folder is another program's now, and stays.
    pub foreign: bool,
    /// Files that were changed after the install, and stay.
    pub changed: Vec<String>,
    /// Files the system did not let go of.
    pub stuck: Vec<(String, io::Error)>,
    /// Another program's hid.dll is back in its place.
    pub restored: bool,
    /// Copies of other programs' hid.dll files that stay in the backup folder.
    pub backups: Vec<String>,
    /// Files in the mod's folder that are the user's, such as flight points of the
    /// camera. Empty when the settings were kept.
    pub own: Vec<String>,
    /// This program runs from the game folder and cannot delete itself. On Linux it
    /// can, so there this is never true.
    pub runs_from_here: bool,
}

/// Whether there are settings or logs worth asking about.
pub fn has_settings(game: &Path) -> bool {
    within(game, INI).is_file() || within(game, HINTS).is_file() || within(game, LOG_DIR).is_dir() || !logs::log_files(game).is_empty()
}

/// The error means that hid.dll could not be removed; nothing was changed then.
pub fn uninstall(game: &Path, manifest: &Manifest, keep_settings: bool, exe: &Path) -> io::Result<Report> {
    let mut report = Report::default();
    // hid.dll first: without it the game runs as it did before the install.
    // It is ours also when it was updated by hand and the record knows an older one.
    match game::hid(game, Some(manifest))? {
        Hid::Ours => fs::remove_file(within(game, HID))?,
        Hid::Foreign(_) => report.foreign = true,
        Hid::Absent => {}
    }
    put_back(game, &manifest.backups, &mut report);

    report.runs_from_here = cfg!(windows) && matches!((exe.canonicalize(), game.join(SETUP).canonicalize()), (Ok(a), Ok(b)) if a == b);
    let mut left = Manifest { version: manifest.version.clone(), ..Manifest::default() };
    for entry in &manifest.files {
        let separately = [HID, INI].iter().any(|p| entry.path.eq_ignore_ascii_case(p));
        let this_program = report.runs_from_here && entry.path.eq_ignore_ascii_case(SETUP);
        if separately || this_program {
            continue;
        }
        if let Err(e) = remove(game, entry, &mut report) {
            report.stuck.push((entry.path.clone(), e));
            left.files.push(entry.clone());
        }
    }
    if !keep_settings {
        // The logs, and whatever else the mod wrote into its log folder.
        let mut paths: BTreeSet<String> = logs::log_files(game).into_iter().collect();
        paths.extend(fs::read_dir(within(game, LOG_DIR)).into_iter().flatten().flatten().map(|e| format!("{LOG_DIR}\\{}", e.file_name().to_string_lossy())));
        paths.extend([INI.into(), HINTS.into()]);
        for path in paths {
            match fs::remove_file(within(game, &path)) {
                Err(e) if e.kind() != io::ErrorKind::NotFound => report.stuck.push((path, e)),
                _ => {}
            }
        }
    }
    // What is stuck stays on record, so that the next try finds it. So does our
    // hid.dll while another one lies in its place, with what was moved aside for it.
    if report.foreign {
        left.files.extend(manifest.files.iter().filter(|e| e.path.eq_ignore_ascii_case(HID)).cloned());
        left.backups = manifest.backups.clone();
    }
    let record = within(game, MANIFEST);
    let done = if left.files.is_empty() { fs::remove_file(&record) } else { fs::write(&record, left.to_text()) };
    if let Err(e) = done {
        report.stuck.push((MANIFEST.into(), e));
    }
    remove_empty_folders(&within(game, MOD));
    if !keep_settings {
        let mut named: Vec<&str> = report.changed.iter().chain(&report.backups).chain(report.stuck.iter().map(|(path, _)| path)).map(String::as_str).collect();
        named.extend([MANIFEST, SETUP_OLD]);
        if report.runs_from_here {
            named.push(SETUP);
        }
        let mut own = Vec::new();
        files(game, MOD, &mut own);
        own.retain(|path| !named.iter().any(|n| n.eq_ignore_ascii_case(path)));
        own.sort();
        report.own = own;
    }
    Ok(report)
}

/// Removes the file when it still is what the manifest says.
fn remove(game: &Path, entry: &Entry, report: &mut Report) -> io::Result<()> {
    let path = within(game, &entry.path);
    match fs::read(&path) {
        Ok(bytes) if os::sha256(&bytes) == entry.sha256 => fs::remove_file(&path),
        Ok(_) => {
            report.changed.push(entry.path.clone());
            Ok(())
        }
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(()),
        Err(e) => Err(e),
    }
}

/// Moves the newest backup back to hid.dll, if that place is free and the backup is
/// still what was moved aside.
fn put_back(game: &Path, backups: &[Entry], report: &mut Report) {
    for (i, backup) in backups.iter().rev().enumerate() {
        let path = within(game, &backup.path);
        let Ok(bytes) = fs::read(&path) else { continue };
        let intact = os::sha256(&bytes) == backup.sha256;
        if i == 0 && intact && !within(game, HID).exists() && fs::rename(&path, within(game, HID)).is_ok() {
            report.restored = true;
        } else {
            report.backups.push(backup.path.clone());
        }
    }
}

/// Every file below `folder`, relative to the game folder.
fn files(game: &Path, folder: &str, out: &mut Vec<String>) {
    for entry in fs::read_dir(within(game, folder)).into_iter().flatten().flatten() {
        let path = format!("{folder}\\{}", entry.file_name().to_string_lossy());
        if entry.file_type().is_ok_and(|t| t.is_dir()) {
            files(game, &path, out);
        } else {
            out.push(path);
        }
    }
}

fn remove_empty_folders(folder: &Path) {
    for entry in fs::read_dir(folder).into_iter().flatten().flatten() {
        // Not into a link: what lies behind it is not ours.
        if entry.file_type().is_ok_and(|t| t.is_dir()) {
            remove_empty_folders(&entry.path());
        }
    }
    // Fails when something is left in it, which is the point.
    let _ = fs::remove_dir(folder);
}
