//! The installer, uninstaller and log collector of sotf-complete.
//!
//! The mod files lie beside the program (`files\`), laid out as in the game
//! folder. Installing copies them there, writes down what was copied with its
//! SHA-256 (`manifest`), and copies the program itself into
//! `<game>\sotf-complete`, where it uninstalls and collects logs later.
//! Nothing is downloaded, and nothing outside the game folder is changed, except
//! that the log archive goes to the desktop.

pub mod app;
pub mod cli;
pub mod dialog;
pub mod game;
pub mod ini;
pub mod install;
pub mod logs;
pub mod manifest;
pub mod package;
pub mod pe;
pub mod privacy;
pub mod steam;
pub mod ui;
pub mod uninstall;
pub mod win32;
pub mod zip;

pub const VERSION: &str = env!("CARGO_PKG_VERSION");

/// The mod's name, which is also its folder in the game folder.
pub const MOD: &str = "sotf-complete";
/// The mod's DLL. UnityPlayer.dll imports it by this name.
pub const HID: &str = "hid.dll";
/// Paths relative to the game folder.
pub const INI: &str = "sotf-complete\\sotf-complete.ini";
pub const SETUP: &str = "sotf-complete\\sotf-complete-setup.exe";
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
