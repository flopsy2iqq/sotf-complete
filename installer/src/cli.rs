//! The command line, for scripts and for the run with administrator rights.

use std::ffi::OsString;
use std::path::PathBuf;

use crate::ini::Quality;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Action {
    Menu,
    Install,
    Uninstall,
    Update,
    CollectLogs,
    Help,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Args {
    pub action: Action,
    pub game: Option<PathBuf>,
    pub quality: Option<Quality>,
    pub yes: bool,
    /// Do not ask GitHub for a newer version when the menu opens.
    pub offline: bool,
    /// Another version of this program fetched this one and waits for it. Every
    /// version has to understand this word: older ones say it.
    pub updating: bool,
}

/// Reads the arguments after the program's name. The error is the argument that
/// was not understood, or that lacks its value.
pub fn parse(args: impl IntoIterator<Item = OsString>) -> Result<Args, String> {
    let mut out = Args { action: Action::Menu, game: None, quality: None, yes: false, offline: false, updating: false };
    let mut args = args.into_iter();
    while let Some(arg) = args.next() {
        let text = arg.to_string_lossy().into_owned();
        let action = match text.to_lowercase().as_str() {
            "--install" => Action::Install,
            "--uninstall" => Action::Uninstall,
            "--update" => Action::Update,
            "--collect-logs" => Action::CollectLogs,
            "--help" | "-h" | "/?" => Action::Help,
            "--yes" => {
                out.yes = true;
                continue;
            }
            "--offline" => {
                out.offline = true;
                continue;
            }
            "--updating" => {
                out.updating = true;
                continue;
            }
            "--quality" => {
                let value = args.next().ok_or_else(|| text.clone())?.to_string_lossy().into_owned();
                out.quality = Some(Quality::parse(&value).ok_or(value)?);
                continue;
            }
            // Linux only: see `linux::reopened_in_a_terminal`.
            "--in-window" if cfg!(unix) => continue,
            "--game" => {
                out.game = Some(folder(args.next().ok_or(text)?));
                continue;
            }
            // A folder dropped on the program.
            _ if !text.starts_with('-') && out.game.is_none() => {
                out.game = Some(folder(arg));
                continue;
            }
            _ => return Err(text),
        };
        if out.action != Action::Menu {
            return Err(text);
        }
        out.action = action;
    }
    Ok(out)
}

/// `"D:\Games\"` arrives as `D:\Games"`, because `\"` is a quote character on a
/// Windows command line. No path holds one, so it is dropped.
fn folder(arg: OsString) -> PathBuf {
    match arg.to_str() {
        Some(text) => PathBuf::from(text.trim_end_matches('"')),
        None => PathBuf::from(arg),
    }
}
