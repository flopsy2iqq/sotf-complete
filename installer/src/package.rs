//! The unpacked release zip: the mod files in `files\` beside the program, laid out
//! as in the game folder, and `SHA256SUMS.txt`, which names each of them.

use std::fs;
use std::path::Path;

use crate::paths::within;
use crate::{manifest, os, HID};

#[derive(Debug)]
pub struct File {
    /// Relative to the game folder.
    pub path: String,
    pub bytes: Vec<u8>,
    pub sha256: String,
}

#[derive(Debug)]
pub struct Package {
    pub files: Vec<File>,
}

/// Why the package cannot be used, with the file in it.
#[derive(Debug, PartialEq, Eq)]
pub enum Problem {
    Missing(String),
    Changed(String),
    /// A file the checksums do not name, or one that has no business in the game.
    Unknown(String),
    /// The system refused to read it; antivirus programs do that.
    Unreadable(String, String),
}

/// Opens the package in `dir` and checks every file. `None` when there is no
/// `files` folder: the program was started from the game folder, or alone.
pub fn open(dir: &Path) -> Result<Option<Package>, Problem> {
    let root = dir.join("files");
    if !root.is_dir() {
        return Ok(None);
    }
    let sums = fs::read_to_string(dir.join("SHA256SUMS.txt")).map_err(|_| Problem::Missing("SHA256SUMS.txt".into()))?;
    // "<sha256>  files/hid.dll", as the usual checksum tools write it.
    let mut listed: Vec<(String, String)> = Vec::new();
    for (sha256, path) in sums.lines().filter_map(|line| line.split_once("  ")) {
        let path = path.trim().replace('/', "\\");
        if let Some(path) = path.strip_prefix("files\\") {
            if !manifest::allowed(path) {
                return Err(Problem::Unknown(format!("files\\{path}")));
            }
            listed.push((path.into(), sha256.to_ascii_lowercase()));
        }
    }
    if !listed.iter().any(|(path, _)| path.eq_ignore_ascii_case(HID)) {
        return Err(Problem::Missing(format!("files\\{HID}")));
    }
    let mut present = Vec::new();
    walk(&root, &root, &mut present).map_err(|e| Problem::Unreadable("files".into(), e.to_string()))?;
    if let Some(extra) = present.iter().find(|p| !listed.iter().any(|(path, _)| path.eq_ignore_ascii_case(p))) {
        return Err(Problem::Unknown(format!("files\\{extra}")));
    }
    listed.sort();
    let mut files = Vec::new();
    for (path, sha256) in listed {
        let shown = format!("files\\{path}");
        let bytes = match fs::read(within(&root, &path)) {
            Ok(bytes) => bytes,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Err(Problem::Missing(shown)),
            Err(e) => return Err(Problem::Unreadable(shown, e.to_string())),
        };
        if os::sha256(&bytes) != sha256 {
            return Err(Problem::Changed(shown));
        }
        files.push(File { path, bytes, sha256 });
    }
    Ok(Some(Package { files }))
}

fn walk(root: &Path, dir: &Path, out: &mut Vec<String>) -> std::io::Result<()> {
    for entry in fs::read_dir(dir)? {
        let path = entry?.path();
        if cfg!(unix) && path.file_name().is_some_and(|name| name == ".directory") {
            // KDE's file manager leaves it in a folder whose view was changed.
        } else if path.is_dir() {
            walk(root, &path, out)?;
        } else if let Ok(rel) = path.strip_prefix(root) {
            out.push(rel.to_string_lossy().replace('/', "\\"));
        }
    }
    Ok(())
}
