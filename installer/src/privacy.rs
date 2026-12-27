//! Takes personal data out of every text that goes into the log archive: the user's
//! folder and name, the computer's name, Steam IDs, e-mail and network addresses.

use std::path::Path;

pub struct Scrubber {
    names: Vec<(Vec<char>, &'static str)>,
    /// Whether `/home/<name>` is a user's folder, as on Linux.
    homes: bool,
}

/// A replacement and how many characters it takes the place of.
type Hit = Option<(usize, &'static str)>;

impl Scrubber {
    /// Names with fewer than three letters are left out: they would match all over
    /// an ordinary text.
    pub fn new(users: &[&str], computer: &str) -> Scrubber {
        let names = users
            .iter()
            .map(|name| (*name, "<user>"))
            .chain([(computer, "<computer>")])
            .map(|(name, mark)| (lower(name), mark))
            .filter(|(name, _)| name.len() >= 3)
            .collect();
        Scrubber { names, homes: false }
    }

    /// The same for texts from Linux, where a user's folder is `/home/<name>`. Wine
    /// shows it to the game as `Z:\home\<name>`.
    pub fn with_homes(self) -> Scrubber {
        Scrubber { homes: true, ..self }
    }

    #[cfg(unix)]
    pub fn of_this_pc() -> Scrubber {
        let var = |name| std::env::var(name).unwrap_or_default();
        let home = var("HOME");
        let folder = Path::new(&home).file_name().map(|f| f.to_string_lossy().into_owned()).unwrap_or_default();
        Scrubber::new(&[&var("USER"), &var("LOGNAME"), &folder], &crate::linux::computer_name()).with_homes()
    }

    #[cfg(windows)]
    pub fn of_this_pc() -> Scrubber {
        let var = |name| std::env::var(name).unwrap_or_default();
        let profile = var("USERPROFILE");
        // The folder keeps its first name when the account is renamed.
        let folder = Path::new(&profile).file_name().map(|f| f.to_string_lossy().into_owned()).unwrap_or_default();
        Scrubber::new(&[&var("USERNAME"), &folder], &var("COMPUTERNAME"))
    }

    pub fn scrub(&self, text: &str) -> String {
        let chars: Vec<char> = text.chars().collect();
        let mut out = String::with_capacity(text.len());
        let mut at = 0;
        while at < chars.len() {
            let hit = users_folder(&chars, at)
                .or_else(|| mail(&chars, at))
                .or_else(|| self.name(&chars, at))
                .or_else(|| steam_id(&chars, at))
                .or_else(|| account_folder(&chars, at))
                .or_else(|| self.homes.then(|| home_folder(&chars, at)).flatten())
                .or_else(|| network_address(&chars, at));
            match hit {
                Some((length, mark)) => {
                    out.push_str(mark);
                    at += length;
                }
                None => {
                    out.push(chars[at]);
                    at += 1;
                }
            }
        }
        out
    }

    fn name(&self, text: &[char], at: usize) -> Hit {
        if at > 0 && in_name(text[at - 1]) {
            return None;
        }
        self.names.iter().find_map(|(name, mark)| {
            let part = text.get(at..at + name.len())?;
            let same = part.iter().zip(name).all(|(a, b)| a == b || a.to_lowercase().eq([*b]));
            let ends = text.get(at + name.len()).is_none_or(|c| !in_name(*c));
            (same && ends).then_some((name.len(), *mark))
        })
    }
}

fn lower(text: &str) -> Vec<char> {
    text.chars().flat_map(char::to_lowercase).collect()
}

fn in_word(c: char) -> bool {
    c.is_alphanumeric() || c == '_'
}

fn in_name(c: char) -> bool {
    in_word(c) || c == '-'
}

fn starts(text: &[char], at: usize, what: &str) -> bool {
    what.chars().enumerate().all(|(i, c)| text.get(at + i).is_some_and(|t| t.eq_ignore_ascii_case(&c)))
}

fn run(text: &[char], at: usize, accept: impl Fn(char) -> bool) -> usize {
    text[at.min(text.len())..].iter().take_while(|c| accept(**c)).count()
}

fn digits(text: &[char], at: usize) -> usize {
    run(text, at, |c| c.is_ascii_digit())
}

/// `C:\Users\<name>`, with `/` or the `\\` of a JSON text as well.
fn users_folder(text: &[char], at: usize) -> Hit {
    if !text[at].is_ascii_alphabetic() || text.get(at + 1) != Some(&':') || (at > 0 && in_word(text[at - 1])) {
        return None;
    }
    let slash = ["\\\\", "\\", "/"].into_iter().find(|s| starts(text, at + 2, s))?;
    let users = at + 2 + slash.len();
    let name = users + "users".len() + slash.len();
    if !starts(text, users, "users") || !starts(text, users + "users".len(), slash) {
        return None;
    }
    let length = run(text, name, |c| !"\\/:*?\"<>|\r\n".contains(c));
    (length > 0).then_some((name + length - at, "%USERPROFILE%"))
}

fn mail(text: &[char], at: usize) -> Hit {
    let in_mail = |c: char| in_word(c) || ".+-".contains(c);
    if at > 0 && in_mail(text[at - 1]) {
        return None;
    }
    let local = run(text, at, in_mail);
    if local == 0 || text.get(at + local) != Some(&'@') {
        return None;
    }
    let mut end = at + local + 1 + run(text, at + local + 1, in_name);
    let mut dots = 0;
    while text.get(end) == Some(&'.') {
        let label = run(text, end + 1, in_name);
        if label == 0 {
            break;
        }
        end += 1 + label;
        dots += 1;
    }
    (dots > 0).then_some((end - at, "<e-mail>"))
}

/// 76561198000000000, STEAM_0:1:123 or [U:1:123]. Lobbies have numbers of the same
/// length as accounts.
fn steam_id(text: &[char], at: usize) -> Hit {
    if at > 0 && in_word(text[at - 1]) {
        return None;
    }
    let plain = digits(text, at);
    if (17..=19).contains(&plain) && text.get(at + plain).is_none_or(|c| !in_word(*c)) {
        return Some((plain, "<id>"));
    }
    if starts(text, at, "STEAM_") {
        let first = at + 6 + digits(text, at + 6);
        let second = first + 1 + digits(text, first + 1);
        let last = digits(text, second + 1);
        let shaped = text.get(first) == Some(&':') && text.get(second) == Some(&':') && last > 0;
        return shaped.then_some((second + 1 + last - at, "<id>"));
    }
    if starts(text, at, "[U:") {
        let first = at + 3 + digits(text, at + 3);
        let last = digits(text, first + 1);
        let end = first + 1 + last;
        let shaped = text.get(first) == Some(&':') && last > 0 && text.get(end) == Some(&']');
        return shaped.then_some((end + 1 - at, "<id>"));
    }
    None
}

/// The account number in Steam's `userdata\<number>`.
fn account_folder(text: &[char], at: usize) -> Hit {
    let slashes = text[..at].iter().rev().take_while(|c| "\\/".contains(**c)).count();
    let length = digits(text, at);
    let name = (at - slashes).checked_sub("userdata".len())?;
    (slashes > 0 && length > 0 && starts(text, name, "userdata")).then_some((length, "<id>"))
}

/// The name in `/home/<name>`, also when it is too short to be looked for alone.
fn home_folder(text: &[char], at: usize) -> Hit {
    let slashes = text[..at].iter().rev().take_while(|c| "\\/".contains(**c)).count();
    let home = (at - slashes).checked_sub("home".len())?;
    let below_root = home > 0 && "\\/".contains(text[home - 1]);
    let length = run(text, at, |c| in_name(c) || c == '.');
    (slashes > 0 && length > 0 && below_root && starts(text, home, "home")).then_some((length, "<user>"))
}

/// 192.168.1.20:27015. Without a port it may as well be a version number.
fn network_address(text: &[char], at: usize) -> Hit {
    if at > 0 && (text[at - 1].is_ascii_digit() || text[at - 1] == '.') {
        return None;
    }
    let mut end = at;
    for part in 0..4 {
        let length = digits(text, end);
        let mark = if part < 3 { '.' } else { ':' };
        if !(1..=3).contains(&length) || text.get(end + length) != Some(&mark) {
            return None;
        }
        end += length + 1;
    }
    let port = digits(text, end);
    (2..=5).contains(&port).then_some((end + port - at, "<address>"))
}
