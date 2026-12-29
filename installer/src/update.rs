//! Looks on GitHub for a newer version, fetches its package and unpacks it. The setup
//! program in that package then does the install, so that every version is installed
//! by its own program.
//!
//! What goes out is the request for one public page, as a browser sends it, and later
//! the ones for the package and its checksum. Whether the package is the one of the
//! release rests on HTTPS to github.com and on that checksum.

use std::fmt;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::{mpsc, Arc};
use std::time::Duration;

use crate::{os, package, MOD, PROGRAM};

pub const RELEASES: &str = "https://github.com/flopsy2iqq/sotf-complete/releases";

/// How long the menu waits for GitHub before it opens without an answer.
pub const PATIENCE: Duration = Duration::from_secs(4);
/// The same for somebody who asked for the answer.
pub const ASKED: Duration = Duration::from_secs(20);

/// Far more than a package has ever had.
const LARGEST: usize = 64 << 20;

/// What the program asks the internet for. The tests put in their own.
pub trait Web: Send + Sync {
    /// Where an address sends a browser on to.
    fn leads_to(&self, address: &str) -> io::Result<String>;
    /// What lies at an address. More than `most` bytes are an error. `loaded` hears
    /// how many bytes there are so far.
    fn get(&self, address: &str, most: usize, loaded: &mut dyn FnMut(usize)) -> io::Result<Vec<u8>>;
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord)]
pub struct Version([u32; 3]);

impl Version {
    /// Three plain numbers. Anything else, such as a beta, is no version to update to.
    pub fn parse(text: &str) -> Option<Version> {
        let mut parts = text.split('.');
        let mut out = [0u32; 3];
        for number in &mut out {
            let part = parts.next()?;
            if part.is_empty() || !part.bytes().all(|b| b.is_ascii_digit()) {
                return None;
            }
            *number = part.parse().ok()?;
        }
        parts.next().is_none().then_some(Version(out))
    }
}

impl fmt::Display for Version {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        let [major, minor, patch] = self.0;
        write!(f, "{major}.{minor}.{patch}")
    }
}

/// Why there is no new package.
#[derive(Debug)]
pub enum Wrong {
    Net(io::Error),
    /// It is not the file whose checksum the release names.
    Changed,
    Unpack(String),
}

/// The newest full release. GitHub leads `releases/latest` to the page of that
/// release, and the address of that page ends with its version.
pub fn newest(web: &dyn Web) -> io::Result<Version> {
    let page = web.leads_to(&format!("{RELEASES}/latest"))?;
    let version = page.strip_prefix(RELEASES).and_then(|rest| Version::parse(rest.strip_prefix("/tag/v")?));
    version.ok_or_else(|| io::Error::new(io::ErrorKind::InvalidData, format!("unexpected address {page}")))
}

/// The newest version, if the answer comes in time.
pub fn look(web: &Arc<dyn Web>, patience: Duration) -> Option<Version> {
    let (answer, wait) = mpsc::channel();
    let web = web.clone();
    // Not waited for: a request without an answer ends with the program.
    std::thread::spawn(move || answer.send(newest(&*web)));
    wait.recv_timeout(patience).ok()?.ok()
}

/// The file name of a version's package.
pub fn archive(version: Version, linux: bool) -> String {
    format!("{MOD}-{version}{}", if linux { "-linux.tar.gz" } else { ".zip" })
}

/// Fetches the package of a version and compares it with the checksum in the release.
pub fn fetch(web: &dyn Web, version: Version, linux: bool, loaded: &mut dyn FnMut(usize)) -> Result<Vec<u8>, Wrong> {
    let name = archive(version, linux);
    let address = format!("{RELEASES}/download/v{version}/{name}");
    let sums = web.get(&format!("{address}.sha256"), 1000, &mut |_| ()).map_err(Wrong::Net)?;
    let bytes = web.get(&address, LARGEST, loaded).map_err(Wrong::Net)?;
    // "<sha256>  <file name>", as the usual checksum tools write it.
    let named = String::from_utf8_lossy(&sums).lines().any(|line| line == format!("{}  {name}", os::sha256(&bytes)));
    named.then_some(bytes).ok_or(Wrong::Changed)
}

/// A new folder of this program's own, which goes with everything in it.
pub struct Folder(PathBuf);

impl Folder {
    pub fn new(scratch: &Path) -> io::Result<Folder> {
        let (now, id) = (std::time::SystemTime::UNIX_EPOCH.elapsed().unwrap_or_default().as_nanos(), std::process::id());
        let path = scratch.join(format!("{MOD}-update-{id}-{now}"));
        // Fails when somebody else has already put something there.
        os::create_private_folder(&path)?;
        Ok(Folder(path))
    }

    /// Unpacks a package and returns its setup program.
    pub fn unpack(&self, archive: &str, bytes: &[u8]) -> Result<PathBuf, Wrong> {
        let failed = |e: io::Error| Wrong::Unpack(e.to_string());
        fs::write(self.0.join(archive), bytes).map_err(failed)?;
        // tar of Windows takes its arguments in the ANSI code page, and the folder may
        // have a user's name in it. So it gets the name of the file only.
        let done = Command::new(os::tar()).args(["-x", "-f", archive]).current_dir(&self.0).output().map_err(failed)?;
        if !done.status.success() {
            return Err(Wrong::Unpack(String::from_utf8_lossy(&done.stderr).trim().into()));
        }
        let folder = self.0.join(archive.trim_end_matches(".zip").trim_end_matches(".tar.gz"));
        let program = folder.join(PROGRAM);
        match package::open(&folder) {
            Ok(Some(_)) if program.is_file() => Ok(program),
            Ok(_) => Err(Wrong::Unpack(format!("no {PROGRAM} in it"))),
            Err(problem) => Err(Wrong::Unpack(format!("{problem:?}"))),
        }
    }
}

impl Drop for Folder {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}
