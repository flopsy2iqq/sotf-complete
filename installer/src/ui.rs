//! What the user sees and types: a console window, in Russian or English.

use std::io::{BufRead, Write};
use std::path::{Path, PathBuf};

use crate::{dialog, win32};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Lang {
    En,
    Ru,
}

/// A text in the user's language: `tr!(lang, "copied {n}", "скопировано {n}")`.
/// Both texts are format strings that name variables in scope.
#[macro_export]
macro_rules! tr {
    ($lang:expr, $en:literal, $ru:literal) => {
        match $lang {
            $crate::ui::Lang::En => format!($en),
            $crate::ui::Lang::Ru => format!($ru),
        }
    };
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Tone {
    Plain,
    Title,
    Good,
    Warn,
    Bad,
}

pub trait Ui {
    fn lang(&self) -> Lang;
    /// Whether a person sits in front of it, so that a window may open.
    fn interactive(&self) -> bool;
    fn say(&mut self, tone: Tone, text: &str);
    /// The next key; `None` when there is nobody to press one.
    fn key(&mut self) -> Option<char>;
    /// Explorer's folder window; `None` when it was cancelled.
    fn pick_folder(&mut self, title: &str, start: Option<&Path>) -> Option<PathBuf>;
}

/// A yes/no question. Enter takes `default`; keys that mean nothing are ignored.
/// `None` when nobody answers.
///
/// The question shows the letters of its language, and people press the keys they
/// see, whatever layout is on. The key of the Russian "н", no, sends "y" with the
/// English layout, and that of "д", yes, sends "l"; the key of the English "y"
/// sends "н" with the Russian one.
pub fn ask(ui: &mut dyn Ui, question: &str, default: bool) -> Option<bool> {
    let hint = match (ui.lang(), default) {
        (Lang::En, true) => "[Y/n]",
        (Lang::En, false) => "[y/N]",
        (Lang::Ru, true) => "[Д/н]",
        (Lang::Ru, false) => "[д/Н]",
    };
    let (yes, no) = match ui.lang() {
        Lang::En => ("yнд", "nт\u{1b}"),
        Lang::Ru => ("дl", "нynт\u{1b}"),
    };
    ui.say(Tone::Title, &format!("{question} {hint}"));
    loop {
        match ui.key()?.to_lowercase().next()? {
            '\r' | '\n' => return Some(default),
            key if yes.contains(key) => return Some(true),
            key if no.contains(key) => return Some(false),
            _ => {}
        }
    }
}

pub struct Console {
    lang: Lang,
    colours: bool,
    keyboard: bool,
}

impl Console {
    pub fn new() -> Console {
        Console {
            lang: if win32::russian() { Lang::Ru } else { Lang::En },
            colours: win32::enable_colours(),
            keyboard: win32::keyboard_attached(),
        }
    }

    /// Keeps the window open until a key is pressed, when it would close with the
    /// program.
    pub fn hold(&mut self) {
        if self.keyboard && win32::owns_console() {
            self.say(Tone::Plain, "");
            self.say(Tone::Plain, &tr!(self.lang, "Press any key to close this window.", "Нажмите любую клавишу, чтобы закрыть окно."));
            self.key();
        }
    }
}

impl Default for Console {
    fn default() -> Self {
        Console::new()
    }
}

impl Ui for Console {
    fn lang(&self) -> Lang {
        self.lang
    }

    fn interactive(&self) -> bool {
        self.keyboard
    }

    fn say(&mut self, tone: Tone, text: &str) {
        let colour = match tone {
            Tone::Plain => "",
            Tone::Title => "\x1b[1m",
            Tone::Good => "\x1b[92m",
            Tone::Warn => "\x1b[93m",
            Tone::Bad => "\x1b[91m",
        };
        // A closed pipe is no reason to stop half-way through an install.
        let mut out = std::io::stdout().lock();
        let _ = if self.colours && !colour.is_empty() {
            writeln!(out, "{colour}{text}\x1b[0m")
        } else {
            writeln!(out, "{text}")
        };
        let _ = out.flush();
    }

    fn key(&mut self) -> Option<char> {
        if self.keyboard {
            return win32::read_key();
        }
        let mut line = String::new();
        match std::io::stdin().lock().read_line(&mut line) {
            // PowerShell with a UTF-8 console pipes a byte order mark before the answer.
            Ok(n) if n > 0 => Some(line.trim_start_matches('\u{feff}').trim().chars().next().unwrap_or('\r')),
            _ => None,
        }
    }

    fn pick_folder(&mut self, title: &str, start: Option<&Path>) -> Option<PathBuf> {
        match dialog::pick_folder(title, start) {
            Ok(folder) => folder,
            Err(e) => {
                let text = tr!(
                    self.lang,
                    "The folder window could not open ({e}). Drag the game folder onto this program instead.",
                    "Не удалось открыть окно выбора папки ({e}). Перетащите папку игры мышью на эту программу."
                );
                self.say(Tone::Bad, &text);
                None
            }
        }
    }
}
