//! The record of an install, `<game>\sotf-complete\install-manifest.txt`: every
//! file that was put there with its SHA-256, and what was moved aside for it. The
//! uninstaller removes what this file names and nothing else.

use std::fs;
use std::io;
use std::path::Path;

use crate::paths::within;
use crate::proton::Written;
use crate::{BACKUP_DIR, HID, MANIFEST, MOD, PROGRAM};

const HEADER: &str = "sotf-complete install manifest 1";

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Entry {
    /// Relative to the game folder.
    pub path: String,
    pub sha256: String,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Manifest {
    pub version: String,
    pub files: Vec<Entry>,
    /// Other programs' hid.dll files that were moved aside, the newest last.
    pub backups: Vec<Entry>,
    /// Linux only: what the installer added to the registry of the Wine prefix.
    pub proton: Option<Written>,
}

/// Whether the mod may own this path in the game folder: hid.dll, or something
/// inside `sotf-complete\`. A manifest that names anything else is not followed.
pub fn allowed(path: &str) -> bool {
    if path.eq_ignore_ascii_case(HID) {
        return true;
    }
    let mut parts = path.split('\\');
    let own_folder = parts.next().is_some_and(|first| first.eq_ignore_ascii_case(MOD));
    let mut inside = parts.peekable();
    own_folder
        && inside.peek().is_some()
        && inside.all(|part| {
            // Windows drops dots and spaces at the end of a name, so ".. " is "..".
            !part.is_empty() && !part.ends_with(['.', ' ']) && !part.contains(|c: char| c.is_control() || "/:*?\"<>|".contains(c))
        })
}

fn entry(text: &str) -> Option<Entry> {
    let (sha256, path) = text.split_once(' ')?;
    let valid = sha256.len() == 64 && sha256.bytes().all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b));
    (valid && allowed(path)).then(|| Entry { path: path.into(), sha256: sha256.into() })
}

impl Manifest {
    pub fn to_text(&self) -> String {
        let mut out = format!(
            "{HEADER}\r\n; Written by {PROGRAM}, which needs it to uninstall. Do not edit.\r\nversion={}\r\n",
            self.version
        );
        for (key, entries) in [("file", &self.files), ("backup", &self.backups)] {
            for e in entries {
                out += &format!("{key}={} {}\r\n", e.sha256, e.path);
            }
        }
        out += match self.proton {
            Some(Written::Key) => "proton=key\r\n",
            Some(Written::Value) => "proton=value\r\n",
            None => "",
        };
        out
    }

    /// The error is the line that is wrong.
    pub fn parse(text: &str) -> Result<Manifest, String> {
        let mut lines = text.lines();
        let first = lines.next().unwrap_or_default();
        if first != HEADER {
            return Err(first.into());
        }
        let mut out = Manifest::default();
        for line in lines.filter(|l| !l.is_empty() && !l.starts_with(';')) {
            let wrong = || line.to_string();
            match line.split_once('=').ok_or_else(wrong)? {
                ("version", version) => out.version = version.into(),
                ("proton", "key") => out.proton = Some(Written::Key),
                ("proton", "value") => out.proton = Some(Written::Value),
                ("file", text) => out.files.push(entry(text).ok_or_else(wrong)?),
                ("backup", text) => {
                    let backup = entry(text).ok_or_else(wrong)?;
                    if !backup.path.starts_with(BACKUP_DIR) {
                        return Err(wrong());
                    }
                    out.backups.push(backup);
                }
                _ => return Err(wrong()),
            }
        }
        Ok(out)
    }

    /// `None` when the mod is not installed there. A manifest that cannot be
    /// understood is an error of the kind `InvalidData`.
    pub fn load(game: &Path) -> io::Result<Option<Manifest>> {
        match fs::read_to_string(within(game, MANIFEST)) {
            Ok(text) => Manifest::parse(&text).map(Some).map_err(|line| io::Error::new(io::ErrorKind::InvalidData, line)),
            Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(None),
            Err(e) => Err(e),
        }
    }

    pub fn hash_of(&self, path: &str) -> Option<&str> {
        self.files.iter().find(|e| e.path.eq_ignore_ascii_case(path)).map(|e| e.sha256.as_str())
    }
}
