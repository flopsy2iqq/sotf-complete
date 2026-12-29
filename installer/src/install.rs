//! Copies the mod into the game folder. Either everything succeeds, or the folder
//! is as it was before.

use std::fs;
use std::io;
use std::path::{Path, PathBuf};

use crate::game::{self, Hid};
use crate::ini::{self, Quality};
use crate::manifest::{Entry, Manifest};
use crate::package::Package;
use crate::paths::{replace, within};
use crate::{os, BACKUP_DIR, HID, INI, MANIFEST, SETUP, SETUP_OLD, VERSION};

pub struct Request<'a> {
    pub game: &'a Path,
    pub package: &'a Package,
    /// This program, which goes into the mod's folder to uninstall later.
    pub exe: &'a Path,
    /// `None` leaves the quality as it is.
    pub quality: Option<Quality>,
    /// The user agreed that another program's hid.dll is moved aside.
    pub replace_foreign: bool,
}

#[derive(Debug, Default)]
pub struct Done {
    /// Options that are new in the user's ini.
    pub added: Vec<String>,
    /// Where another program's hid.dll went.
    pub backup: Option<String>,
}

#[derive(Debug)]
pub enum Stop {
    /// Another program's hid.dll is there, and the user was not asked.
    Foreign,
    Failed {
        /// Relative to the game folder.
        path: String,
        error: io::Error,
        /// What could not be put back.
        not_restored: Vec<PathBuf>,
    },
}

type Step<T> = Result<T, (String, io::Error)>;

pub fn install(request: &Request) -> Result<Done, Stop> {
    let mut undo = Undo::default();
    match copy(request, &mut undo) {
        Ok(Some(done)) => Ok(done),
        Ok(None) => Err(Stop::Foreign),
        Err((path, error)) => Err(Stop::Failed { path, error, not_restored: undo.roll_back() }),
    }
}

/// `None` when the user has to be asked first; nothing was changed then.
fn copy(request: &Request, undo: &mut Undo) -> Step<Option<Done>> {
    let game = request.game;
    let at = |path: &str| {
        let path = path.to_string();
        move |error| (path, error)
    };
    // An unreadable record is replaced by a new one.
    let old = Manifest::load(game).ok().flatten();
    let mut manifest = Manifest { version: VERSION.into(), files: Vec::new(), backups: old.iter().flat_map(|m| m.backups.clone()).collect() };
    let mut done = Done::default();

    let foreign = match game::hid(game, old.as_ref()).map_err(at(HID))? {
        Hid::Foreign(_) if !request.replace_foreign => return Ok(None),
        Hid::Foreign(_) => Some(fs::read(within(game, HID)).map_err(at(HID))?),
        Hid::Absent | Hid::Ours => None,
    };

    let mut put = |undo: &mut Undo, path: &str, bytes: &[u8]| -> Step<()> {
        undo.write(&within(game, path), bytes).map_err(at(path))?;
        manifest.files.push(Entry { path: path.into(), sha256: os::sha256(bytes) });
        Ok(())
    };
    let mut dll = None;
    for file in &request.package.files {
        if file.path.eq_ignore_ascii_case(HID) {
            dll = Some(file);
        } else if file.path.eq_ignore_ascii_case(INI) {
            let (mut text, added) = settings(&within(game, INI), &file.bytes).map_err(at(INI))?;
            if let Some(quality) = request.quality {
                text = ini::set(&text, "general", "quality", quality.text());
            }
            done.added = added;
            put(undo, INI, &text)?;
        } else {
            put(undo, &file.path, &file.bytes)?;
        }
    }
    let program = fs::read(request.exe).map_err(at(SETUP))?;
    match put(undo, SETUP, &program) {
        // The installed copy runs: it fetched this version and waits for it. Windows
        // does not let anybody replace a running program, but it can be renamed.
        Err((_, e)) if cfg!(windows) && e.kind() == io::ErrorKind::PermissionDenied => {
            undo.rename(&within(game, SETUP), &within(game, SETUP_OLD)).map_err(|_| (SETUP.into(), e))?;
            put(undo, SETUP, &program)?;
        }
        done => done?,
    }
    os::make_executable(&within(game, SETUP));

    if let Some(old) = &old {
        let dropped = old.files.iter().filter(|e| !e.path.eq_ignore_ascii_case(HID) && manifest.hash_of(&e.path).is_none());
        for entry in dropped {
            let path = within(game, &entry.path);
            // A file the user changed is the user's now.
            if fs::read(&path).is_ok_and(|bytes| os::sha256(&bytes) == entry.sha256) {
                undo.remove(&path).map_err(at(&entry.path))?;
            }
        }
    }
    if let Some(bytes) = foreign {
        let sha256 = os::sha256(&bytes);
        let path = format!("{BACKUP_DIR}\\{HID}.{}", &sha256[..8]);
        undo.write(&within(game, &path), &bytes).map_err(at(&path))?;
        manifest.backups.retain(|b| b.path != path);
        manifest.backups.push(Entry { path: path.clone(), sha256 });
        done.backup = Some(path);
    }

    // hid.dll comes last: until then the game starts as before, whatever happens.
    // The record comes before it, so that hid.dll never lies there without one.
    let dll = dll.expect("package::open checks that hid.dll is there");
    manifest.files.push(Entry { path: HID.into(), sha256: dll.sha256.clone() });
    undo.write(&within(game, MANIFEST), manifest.to_text().as_bytes()).map_err(at(MANIFEST))?;
    undo.write(&within(game, HID), &dll.bytes).map_err(at(HID))?;
    Ok(Some(done))
}

/// The user's ini with the new options, or the default one.
fn settings(path: &Path, defaults: &[u8]) -> io::Result<(Vec<u8>, Vec<String>)> {
    match fs::read(path) {
        Ok(user) => {
            let merged = ini::merge(&ini::to_utf8(user), defaults);
            Ok((merged.text, merged.added))
        }
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok((defaults.to_vec(), Vec::new())),
        Err(e) => Err(e),
    }
}

/// Changes files and remembers how they were.
#[derive(Default)]
struct Undo {
    files: Vec<(PathBuf, Option<Vec<u8>>)>,
    folders: Vec<PathBuf>,
    /// From where to where.
    renamed: Vec<(PathBuf, PathBuf)>,
}

impl Undo {
    fn write(&mut self, path: &Path, bytes: &[u8]) -> io::Result<()> {
        let old = match fs::read(path) {
            // Also the way this program meets itself, when it runs from the mod's folder.
            Ok(old) if old == bytes => return Ok(()),
            Ok(old) => Some(old),
            Err(e) if e.kind() == io::ErrorKind::NotFound => None,
            Err(e) => return Err(e),
        };
        if let Some(folder) = path.parent() {
            self.create_folder(folder)?;
        }
        replace(path, bytes)?;
        self.files.push((path.to_path_buf(), old));
        Ok(())
    }

    fn remove(&mut self, path: &Path) -> io::Result<()> {
        let old = fs::read(path)?;
        fs::remove_file(path)?;
        self.files.push((path.to_path_buf(), Some(old)));
        Ok(())
    }

    /// Whatever has the new name is replaced.
    fn rename(&mut self, from: &Path, to: &Path) -> io::Result<()> {
        fs::rename(from, to)?;
        self.renamed.push((from.to_path_buf(), to.to_path_buf()));
        Ok(())
    }

    fn create_folder(&mut self, folder: &Path) -> io::Result<()> {
        if folder.is_dir() {
            return Ok(());
        }
        if let Some(parent) = folder.parent() {
            self.create_folder(parent)?;
        }
        fs::create_dir(folder)?;
        self.folders.push(folder.to_path_buf());
        Ok(())
    }

    /// Returns what could not be put back.
    fn roll_back(self) -> Vec<PathBuf> {
        let mut failed = Vec::new();
        for (path, old) in self.files.into_iter().rev() {
            let done = match old {
                Some(bytes) => replace(&path, &bytes),
                None => fs::remove_file(&path),
            };
            if done.is_err() {
                failed.push(path);
            }
        }
        // After the files: the name is free again.
        for (from, to) in self.renamed.into_iter().rev() {
            if fs::rename(&to, &from).is_err() {
                failed.push(from);
            }
        }
        for folder in self.folders.into_iter().rev() {
            if fs::remove_dir(&folder).is_err() {
                failed.push(folder);
            }
        }
        failed
    }
}
