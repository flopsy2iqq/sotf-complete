//! Edits `sotf-complete.ini` by the rules the mod reads it with (src\core\ini.h):
//! names without regard to case, `;` and `#` start a comment line, a value ends at
//! the first `;`, the last of repeated keys wins, a UTF-8 mark is skipped.
//!
//! Everything works on bytes, so the user's own lines stay exactly as they are,
//! even in a file that is not UTF-8.

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Quality {
    /// Picked for this computer: the mod starts with the preset that suits the graphics
    /// card, the processor, the memory and the resolution, and corrects itself by the
    /// frame times it measures.
    Auto,
    Low,
    Medium,
    High,
    Ultra,
}

impl Quality {
    pub fn parse(text: &str) -> Option<Quality> {
        match text.trim().to_lowercase().as_str() {
            "auto" => Some(Quality::Auto),
            "low" => Some(Quality::Low),
            "medium" => Some(Quality::Medium),
            "high" => Some(Quality::High),
            "ultra" => Some(Quality::Ultra),
            _ => None,
        }
    }
    pub fn text(self) -> &'static str {
        match self {
            Quality::Auto => "auto",
            Quality::Low => "low",
            Quality::Medium => "medium",
            Quality::High => "high",
            Quality::Ultra => "ultra",
        }
    }
    pub fn next(self) -> Quality {
        match self {
            Quality::Auto => Quality::Low,
            Quality::Low => Quality::Medium,
            Quality::Medium => Quality::High,
            Quality::High => Quality::Ultra,
            Quality::Ultra => Quality::Auto,
        }
    }
}

const BOM: &[u8] = b"\xEF\xBB\xBF";

enum Line {
    Section(String),
    Key(String),
    /// A comment.
    Comment,
    /// An empty line, or one the mod does not understand.
    Other,
}

fn lower(bytes: &[u8]) -> String {
    String::from_utf8_lossy(bytes).trim().to_ascii_lowercase()
}

fn kind(line: &[u8]) -> Line {
    let text = line.strip_prefix(BOM).unwrap_or(line).trim_ascii();
    match text.first() {
        Some(b';' | b'#') => Line::Comment,
        Some(b'[') => match text.iter().position(|b| *b == b']') {
            Some(end) => Line::Section(lower(&text[1..end])),
            None => Line::Other,
        },
        Some(_) => match text.iter().position(|b| *b == b'=') {
            Some(eq) if !text[..eq].trim_ascii().is_empty() => Line::Key(lower(&text[..eq])),
            _ => Line::Other,
        },
        None => Line::Other,
    }
}

/// The lines of a text, each with its line ending.
pub(crate) fn lines(text: &[u8]) -> Vec<&[u8]> {
    text.split_inclusive(|b| *b == b'\n').collect()
}

pub(crate) fn newline(text: &[u8]) -> &'static [u8] {
    match text.iter().position(|b| *b == b'\n') {
        Some(at) if at == 0 || text[at - 1] != b'\r' => b"\n",
        _ => b"\r\n",
    }
}

pub(crate) fn end_line(out: &mut Vec<u8>, newline: &[u8]) {
    if !out.is_empty() && !out.ends_with(b"\n") {
        out.extend_from_slice(newline);
    }
}

/// Where the value lies in a key line: after `=` and its spaces, up to a comment.
fn value_range(line: &[u8]) -> std::ops::Range<usize> {
    let mut start = line.iter().position(|b| *b == b'=').map_or(line.len(), |eq| eq + 1);
    let mut end = line[start..].iter().position(|b| *b == b';').map_or(line.len(), |semi| start + semi);
    while end > start && line[end - 1].is_ascii_whitespace() {
        end -= 1;
    }
    while start < end && line[start].is_ascii_whitespace() {
        start += 1;
    }
    start..end
}

pub fn get(text: &[u8], section: &str, key: &str) -> Option<String> {
    let (section, key) = (section.to_ascii_lowercase(), key.to_ascii_lowercase());
    let mut current = String::new();
    let mut found = None;
    for line in lines(text) {
        match kind(line) {
            Line::Section(name) => current = name,
            Line::Key(name) if current == section && name == key => {
                found = Some(String::from_utf8_lossy(&line[value_range(line)]).into_owned());
            }
            _ => {}
        }
    }
    found
}

/// The text with `key` set. A key that is not there yet is added to the end of its
/// section, and a section that is not there yet to the end of the text.
pub fn set(text: &[u8], section: &str, key: &str, value: &str) -> Vec<u8> {
    if get(text, section, key).is_none() {
        let line = format!("{key}={value}");
        return insert(text, section, &[line.as_bytes()], &[]);
    }
    let (section, key) = (section.to_ascii_lowercase(), key.to_ascii_lowercase());
    let mut current = String::new();
    let mut out = Vec::with_capacity(text.len() + value.len());
    for line in lines(text) {
        match kind(line) {
            Line::Key(name) if current == section && name == key => {
                let range = value_range(line);
                out.extend_from_slice(&line[..range.start]);
                out.extend_from_slice(value.as_bytes());
                out.extend_from_slice(&line[range.end..]);
                continue;
            }
            Line::Section(name) => current = name,
            _ => {}
        }
        out.extend_from_slice(line);
    }
    out
}

/// Adds lines (without line endings) after the last key of a section, or as a new
/// section with `heading` above it.
fn insert(text: &[u8], section: &str, added: &[&[u8]], heading: &[&[u8]]) -> Vec<u8> {
    let newline = newline(text);
    let wanted = section.to_ascii_lowercase();
    let all = lines(text);
    let mut current = String::new();
    let mut after = None;
    for (i, line) in all.iter().enumerate() {
        match kind(line) {
            Line::Section(name) => {
                current = name;
                if current == wanted {
                    after = Some(i);
                }
            }
            Line::Key(_) if current == wanted => after = Some(i),
            _ => {}
        }
    }
    let mut out = Vec::new();
    let put = |out: &mut Vec<u8>, lines: &[&[u8]]| {
        end_line(out, newline);
        for line in lines {
            out.extend_from_slice(line);
            out.extend_from_slice(newline);
        }
    };
    for (i, line) in all.iter().enumerate() {
        out.extend_from_slice(line);
        if after == Some(i) {
            put(&mut out, added);
        }
    }
    if after.is_none() {
        if !out.trim_ascii().is_empty() {
            put(&mut out, &[b""]);
        }
        put(&mut out, heading);
        put(&mut out, &[format!("[{section}]").as_bytes()]);
        put(&mut out, added);
    }
    out
}

pub struct Merged {
    pub text: Vec<u8>,
    /// The options that were added.
    pub added: Vec<String>,
}

/// The user's text with every option of `defaults` that it does not have yet, each
/// with the comment lines above it.
pub fn merge(user: &[u8], defaults: &[u8]) -> Merged {
    let mut out = Merged { text: user.to_vec(), added: Vec::new() };
    let mut section = String::new();
    let mut comments: Vec<&[u8]> = Vec::new();
    let mut heading: Vec<&[u8]> = Vec::new();
    for line in lines(defaults) {
        let bare = line.trim_ascii_end();
        match kind(line) {
            Line::Comment => comments.push(bare),
            Line::Other => comments.clear(),
            Line::Section(name) => {
                section = name;
                heading = std::mem::take(&mut comments);
            }
            Line::Key(name) => {
                let mut added = std::mem::take(&mut comments);
                if get(&out.text, &section, &name).is_none() {
                    added.push(bare);
                    out.text = insert(&out.text, &section, &added, &heading);
                    out.added.push(name);
                }
            }
        }
    }
    out
}

/// A file that Notepad saved as "UTF-16 LE" as UTF-8; anything else unchanged. The
/// mod does not read UTF-16.
pub fn to_utf8(bytes: Vec<u8>) -> Vec<u8> {
    match bytes.strip_prefix(b"\xFF\xFE") {
        Some(rest) => {
            let units: Vec<u16> = rest.chunks_exact(2).map(|c| u16::from_le_bytes([c[0], c[1]])).collect();
            String::from_utf16_lossy(&units).into_bytes()
        }
        None => bytes,
    }
}
