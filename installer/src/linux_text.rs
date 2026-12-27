//! Reads the texts Linux keeps its answers in. Nothing here needs Linux, so the
//! tests run on Windows too; `linux` gets the texts.

use std::path::{Path, PathBuf};

/// Whether the user reads Russian, by the variables that name the language, the
/// strongest first.
pub fn russian(variables: impl IntoIterator<Item = String>) -> bool {
    variables.into_iter().find(|value| !value.is_empty()).is_some_and(|value| value.to_ascii_lowercase().starts_with("ru"))
}

/// The desktop folder in the text of `user-dirs.dirs`:
/// `XDG_DESKTOP_DIR="$HOME/Рабочий стол"`.
pub fn desktop(text: &str, home: &Path) -> Option<PathBuf> {
    let value = field(text, "XDG_DESKTOP_DIR", '=')?;
    match value.strip_prefix("$HOME") {
        Some(rest) => Some(home.join(rest.trim_start_matches('/'))),
        None => value.starts_with('/').then(|| PathBuf::from(value)),
    }
}

/// The value of the first line `key<mark>value`, without the spaces and quotes around
/// it. The files of /proc, os-release and user-dirs.dirs all look like this.
pub fn field(text: &str, key: &str, mark: char) -> Option<String> {
    let mut lines = text.lines().filter_map(|line| line.split_once(mark));
    let (_, value) = lines.find(|(name, _)| name.trim() == key)?;
    Some(value.trim().trim_matches('"').to_string())
}

/// Whether /proc/<pid>/cmdline belongs to a program of this file name. Wine puts the
/// program's path first, and Steam's own helpers around the game carry that path as
/// an argument for as long as it runs. This program may have been given it too.
pub fn runs(command_line: &[u8], exe: &str) -> bool {
    let mut found = false;
    for arg in command_line.split(|b| *b == 0) {
        let arg = String::from_utf8_lossy(arg).to_ascii_lowercase();
        let name = arg.rsplit(['/', '\\']).next().unwrap_or_default();
        if name.starts_with("sotf-complete-setup") {
            return false;
        }
        found |= name.eq_ignore_ascii_case(exe);
    }
    found
}

/// The key a terminal sent. An arrow or a function key comes as several bytes that
/// begin like Escape, which would leave the menu; it means nothing here.
pub fn key(bytes: &[u8]) -> Option<char> {
    match bytes {
        [0x1b] => Some('\u{1b}'),
        [0x1b, ..] => Some('\0'),
        _ => String::from_utf8_lossy(bytes).chars().next(),
    }
}

/// The folder in a line that was typed, pasted or dropped into the terminal.
pub fn typed_folder(line: &str, home: &Path) -> Option<PathBuf> {
    let line = line.trim();
    let line = line.trim_matches(if line.starts_with('\'') { '\'' } else { '"' });
    match line.strip_prefix('~') {
        Some(rest) => Some(home.join(rest.trim_start_matches('/'))),
        None => (!line.is_empty()).then(|| PathBuf::from(line)),
    }
}
