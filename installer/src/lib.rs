//! The installer, uninstaller and log collector of sotf-complete.
//!
//! The mod files lie beside the program (`files\`), laid out as in the game
//! folder. Installing copies them there, writes down what was copied with its
//! SHA-256 (`manifest`), and copies the program itself into
//! `<game>\sotf-complete`, where it uninstalls and collects logs later.
//! Nothing outside the game folder is changed, except that the log archive goes to
//! the desktop.
//!
//! When the menu opens, it asks GitHub for the newest version (`update`), and fetches
//! it when the user says so. That is the only use of the internet, and a build without
//! the feature `update` has no code for it.
//!
//! On Linux the game runs in Steam's Proton. Wine gives a program its own copy of a
//! DLL before one in the program's folder, but not with hid.dll, which Wine marks as
//! one where the program's own comes first (`--prefer-native` in dlls/hid/Makefile.in,
//! since 2021). So the same files work there, and Proton needs no setting.

pub mod app;
pub mod cli;
#[cfg(windows)]
pub mod dialog;
pub mod game;
pub mod ini;
pub mod install;
#[cfg(unix)]
pub mod linux;
pub mod linux_text;
pub mod logs;
pub mod manifest;
#[cfg(feature = "update")]
pub mod net;
pub mod package;
pub mod paths;
pub mod pe;
pub mod privacy;
pub mod sha256;
pub mod steam;
pub mod ui;
pub mod uninstall;
pub mod update;
#[cfg(windows)]
pub mod win32;
pub mod zip;

/// The functions of the system the program runs on: the same names on both.
pub mod os {
    #[cfg(unix)]
    pub use crate::linux::*;
    #[cfg(windows)]
    pub use crate::{dialog::pick_folder, win32::*};
}

pub const VERSION: &str = env!("CARGO_PKG_VERSION");

/// The mod's name, which is also its folder in the game folder.
pub const MOD: &str = "sotf-complete";
/// The mod's DLL. UnityPlayer.dll imports it by this name.
pub const HID: &str = "hid.dll";
/// This program's file name.
pub const PROGRAM: &str = if cfg!(windows) { "sotf-complete-setup.exe" } else { "sotf-complete-setup" };
/// Paths relative to the game folder; see `paths`.
pub const INI: &str = "sotf-complete\\sotf-complete.ini";
pub const SETUP: &str = if cfg!(windows) { "sotf-complete\\sotf-complete-setup.exe" } else { "sotf-complete\\sotf-complete-setup" };
/// A setup program that ran while it was replaced; the next start removes it.
pub const SETUP_OLD: &str = "sotf-complete\\sotf-complete-setup.exe.old";
pub const MANIFEST: &str = "sotf-complete\\install-manifest.txt";
pub const BACKUP_DIR: &str = "sotf-complete\\backup";
pub const LOG_DIR: &str = "sotf-complete\\logs";
/// Which hints the player has seen; the mod writes it.
pub const HINTS: &str = "sotf-complete\\hints_seen.txt";

pub const GAME: &str = "Sons Of The Forest";
pub const GAME_EXE: &str = "SonsOfTheForest.exe";
pub const SERVER_EXE: &str = "SonsOfTheForestDS.exe";
pub const STEAM_APP: &str = "1326470";

pub const ISSUES: &str = "https://github.com/flopsy2iqq/sotf-complete/issues/new/choose";
