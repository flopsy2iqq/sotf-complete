//! Edits the text of a Wine registry file such as `user.reg`, by the rules
//! wineserver reads it with (server/registry.c, and parse_strW in server/unicode.c):
//! a line `[Software\\Wine] 1700000000` starts a key, `"name"="text"` is a value,
//! `#` starts an option such as the time of the key and `;` a comment. Case does not
//! count in names, a key may come more than once, and the last of repeated values
//! wins.
//!
//! Everything works on bytes, so what is not touched stays exactly as it is.

use std::ops::Range;

use crate::ini::{end_line, lines, newline};

/// Whether the text is a registry file at all: Wine refuses one without this line.
pub fn is_registry(text: &[u8]) -> bool {
    lines(text).first().is_some_and(|line| line.trim_ascii_end() == b"WINE REGISTRY Version 2")
}

/// The text before an unescaped `end`, and what follows it. `\\` is read as `\`.
/// Letters that Wine writes as `\x43b` are not translated: no name here has any.
fn until(bytes: &[u8], end: u8) -> Option<(String, &[u8])> {
    let mut text = Vec::new();
    let mut at = 0;
    while *bytes.get(at)? != end {
        if bytes[at] == b'\\' {
            at += 1;
        }
        text.push(*bytes.get(at)?);
        at += 1;
    }
    Some((String::from_utf8_lossy(&text).into_owned(), &bytes[at + 1..]))
}

fn escaped(text: &str) -> String {
    let mut out = String::new();
    for c in text.chars() {
        if "\\\"[]".contains(c) {
            out.push('\\');
        }
        out.push(c);
    }
    out
}

/// The key a line starts: `[Software\\Wine] 1700000000` is `Software\Wine`.
fn key_of(line: &[u8]) -> Option<String> {
    Some(until(line.trim_ascii_start().strip_prefix(b"[")?, b']')?.0)
}

/// Name and value of a value line. What is no plain text comes as it is written.
fn value_of(line: &[u8]) -> Option<(String, String)> {
    let (name, rest) = until(line.trim_ascii_start().strip_prefix(b"\"")?, b'"')?;
    let value = rest.trim_ascii().strip_prefix(b"=")?.trim_ascii_start();
    let text = match value.strip_prefix(b"\"").and_then(|text| until(text, b'"')) {
        Some((text, _)) => text,
        None => String::from_utf8_lossy(value).into_owned(),
    };
    Some((name, text))
}

/// The line numbers of each block of `key`: from its `[key]` line to the next one.
fn blocks(lines: &[&[u8]], key: &str) -> Vec<Range<usize>> {
    let starts: Vec<(usize, String)> = lines.iter().enumerate().filter_map(|(i, line)| Some((i, key_of(line)?))).collect();
    let ends = starts.iter().skip(1).map(|(i, _)| *i).chain([lines.len()]);
    starts.iter().zip(ends).filter(|((_, name), _)| name.eq_ignore_ascii_case(key)).map(|((start, _), end)| *start..end).collect()
}

pub fn get(text: &[u8], key: &str, name: &str) -> Option<String> {
    let lines = lines(text);
    let values = blocks(&lines, key).into_iter().flatten().filter_map(|i| value_of(lines[i]));
    values.filter(|(n, _)| n.eq_ignore_ascii_case(name)).last().map(|(_, value)| value)
}

/// The text with a value that is not there yet, and whether its key is new as well.
pub fn add(text: &[u8], key: &str, name: &str, value: &str) -> (Vec<u8>, bool) {
    let newline = newline(text);
    let lines = lines(text);
    let value = format!("\"{}\"=\"{}\"", escaped(name), escaped(value));
    // Right below the line of the key and its options.
    let below = blocks(&lines, key).pop().map(|block| {
        let options = lines[block.start + 1..block.end].iter().take_while(|l| l.trim_ascii_start().starts_with(b"#")).count();
        block.start + options
    });
    let mut out = Vec::with_capacity(text.len() + 200);
    let put = |out: &mut Vec<u8>, line: &str| {
        end_line(out, newline);
        out.extend_from_slice(line.as_bytes());
        out.extend_from_slice(newline);
    };
    for (i, line) in lines.iter().enumerate() {
        out.extend_from_slice(line);
        if below == Some(i) {
            put(&mut out, &value);
        }
    }
    if below.is_none() {
        // Without a time, which wineserver then takes from the clock.
        put(&mut out, "");
        put(&mut out, &format!("[{}]", escaped(key)));
        put(&mut out, &value);
    }
    (out, below.is_none())
}

/// The text without the value; with `and_key` also without its key, if nothing else
/// is in it.
pub fn remove(text: &[u8], key: &str, name: &str, and_key: bool) -> Vec<u8> {
    let lines = lines(text);
    let blank = |i: usize| lines[i].trim_ascii().is_empty();
    let mut keep = vec![true; lines.len()];
    for block in blocks(&lines, key) {
        let mut others = false;
        for i in block.start + 1..block.end {
            if value_of(lines[i]).is_some_and(|(n, _)| n.eq_ignore_ascii_case(name)) {
                keep[i] = false;
            } else {
                others |= !blank(i) && !lines[i].trim_ascii_start().starts_with(b"#");
            }
        }
        if and_key && !others {
            // The empty line above goes with it; those below belong to the next key.
            if block.start > 0 && blank(block.start - 1) {
                keep[block.start - 1] = false;
            }
            block.filter(|i| !blank(*i)).for_each(|i| keep[i] = false);
        }
    }
    lines.iter().zip(keep).filter(|(_, keep)| *keep).flat_map(|(line, _)| line.iter().copied()).collect()
}
