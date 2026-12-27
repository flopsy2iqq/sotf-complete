//! Paths inside the game folder. The program names them the way Windows does
//! (`sotf-complete\logs`), in the record of an install too, so that the record means
//! the same on Linux. Only here do they become paths of the running system.

use std::fs;
use std::io;
use std::path::{Path, PathBuf};

/// The path as this system writes it, to show it.
pub fn local(path: &str) -> String {
    if cfg!(windows) {
        path.into()
    } else {
        path.replace('\\', "/")
    }
}

/// The path below `dir`.
pub fn within(dir: &Path, path: &str) -> PathBuf {
    if cfg!(windows) {
        dir.join(path)
    } else {
        path.split('\\').fold(dir.to_path_buf(), |dir, part| any_case(&dir, part))
    }
}

/// Windows programs do not care about case, and Wine sees to that on Linux. So a
/// `HID.dll` that lies there is the file, and not a second one beside `hid.dll`.
fn any_case(dir: &Path, name: &str) -> PathBuf {
    let exact = dir.join(name);
    if exact.symlink_metadata().is_ok() {
        return exact;
    }
    let mut entries = fs::read_dir(dir).into_iter().flatten().flatten();
    entries.find(|e| e.file_name().to_string_lossy().eq_ignore_ascii_case(name)).map_or(exact, |e| e.path())
}

/// Whether this account may create files in `dir`: tried with an empty file.
pub fn writable(dir: &Path) -> io::Result<bool> {
    let probe = dir.join(format!(".sotf-complete-write-test-{}.tmp", std::process::id()));
    match fs::write(&probe, b"") {
        Ok(()) => {
            fs::remove_file(&probe)?;
            Ok(true)
        }
        Err(e) if e.kind() == io::ErrorKind::PermissionDenied => Ok(false),
        Err(e) => Err(e),
    }
}

/// Writes beside the file and renames, so that no half-written file is ever left
/// under its name.
pub fn replace(path: &Path, bytes: &[u8]) -> io::Result<()> {
    let mut name = path.file_name().unwrap_or_default().to_os_string();
    name.push(".sotf-complete-new");
    let new = path.with_file_name(name);
    let done = fs::write(&new, bytes).and_then(|()| fs::rename(&new, path));
    if done.is_err() {
        let _ = fs::remove_file(&new);
    }
    done
}
