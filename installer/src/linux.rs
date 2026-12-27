//! What `win32` and `dialog` are on Windows: the functions of Linux the program
//! needs, under the same names. What can be tested without Linux is in `linux_text`.

use std::ffi::{OsStr, OsString};
use std::fs::{self, File};
use std::io::{self, BufRead, IsTerminal, Read, Write};
use std::mem::ManuallyDrop;
use std::os::fd::FromRawFd;
use std::os::unix::ffi::OsStrExt;
use std::os::unix::fs::{MetadataExt, PermissionsExt};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::Duration;

use crate::linux_text::{self, field};
use crate::pe::{self, FileVersion};
pub use crate::sha256::sha256;

// The C library, which Rust links anyway. The structures are those of 64-bit Linux,
// the same with musl and glibc.
extern "C" {
    fn geteuid() -> u32;
    fn time(seconds: *mut i64) -> i64;
    fn localtime_r(seconds: *const i64, time: *mut LocalTime) -> *mut LocalTime;
    fn tcgetattr(file: i32, mode: *mut Terminal) -> i32;
    fn tcsetattr(file: i32, when: i32, mode: *const Terminal) -> i32;
}

/// `struct tm`
#[repr(C)]
struct LocalTime {
    second: i32,
    minute: i32,
    hour: i32,
    day: i32,
    month: i32,
    year: i32,
    rest: [i32; 3],
    offset: i64,
    zone: usize,
}

/// `struct termios`
#[repr(C)]
#[derive(Clone, Copy)]
struct Terminal {
    input: u32,
    output: u32,
    control: u32,
    local: u32,
    line: u8,
    characters: [u8; 32],
    speeds: [u32; 2],
}

fn home() -> PathBuf {
    std::env::var_os("HOME").map(PathBuf::from).unwrap_or_default()
}

fn text(path: impl AsRef<Path>) -> String {
    fs::read(path).map(|bytes| String::from_utf8_lossy(&bytes).into_owned()).unwrap_or_default()
}

pub fn russian() -> bool {
    linux_text::russian(["LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"].map(|name| std::env::var(name).unwrap_or_default()))
}

/// Year, month, day, hour, minute, second.
pub type Time = (u16, u16, u16, u16, u16, u16);

pub fn local_time() -> Time {
    unsafe {
        let now = time(std::ptr::null_mut());
        let mut t: LocalTime = std::mem::zeroed();
        localtime_r(&now, &mut t);
        ((t.year + 1900) as u16, t.month as u16 + 1, t.day as u16, t.hour as u16, t.minute as u16, t.second as u16)
    }
}

pub fn computer_name() -> String {
    text("/proc/sys/kernel/hostname").trim().to_string()
}

// ---- processes

fn processes() -> impl Iterator<Item = PathBuf> {
    let entries = fs::read_dir("/proc").into_iter().flatten().flatten();
    entries.filter(|e| e.file_name().as_bytes().iter().all(u8::is_ascii_digit)).map(|e| e.path())
}

/// Whether a Windows program with this file name runs in some Wine.
pub fn process_running(exe: &str) -> bool {
    processes().any(|process| fs::read(process.join("cmdline")).is_ok_and(|line| linux_text::runs(&line, exe)))
}

/// Whether a wineserver runs for this prefix, after waiting for it a moment: it stays
/// for a few seconds when the game has ended. Its working folder is named after the
/// device and the number of the prefix's folder (server/request.c), which holds from
/// outside of a container too.
pub fn proton_busy(prefix: &Path) -> bool {
    let Ok(folder) = fs::metadata(prefix) else { return false };
    let server = OsString::from(format!("server-{:x}-{:x}", folder.dev(), folder.ino()));
    let runs = || processes().any(|p| fs::read_link(p.join("cwd")).is_ok_and(|dir| dir.file_name() == Some(&server)));
    for _ in 0..20 {
        if !runs() {
            return false;
        }
        std::thread::sleep(Duration::from_millis(500));
    }
    true
}

pub fn elevated() -> bool {
    unsafe { geteuid() == 0 }
}

/// Nothing here needs administrator rights, so nobody is asked for them.
pub fn run_as_administrator(_exe: &Path, _args: &[OsString]) -> io::Result<i32> {
    Err(io::ErrorKind::Unsupported.into())
}

// ---- files

pub fn file_version(path: &Path) -> Option<FileVersion> {
    pe::version(&fs::read(path).ok()?)
}

/// A program needs this mark to start. Where the file system has none, none is needed.
pub fn make_executable(path: &Path) {
    let _ = fs::set_permissions(path, fs::Permissions::from_mode(0o755));
}

pub fn desktop() -> Option<PathBuf> {
    let home = home();
    let settings = std::env::var_os("XDG_CONFIG_HOME").map_or_else(|| home.join(".config"), PathBuf::from);
    let named = linux_text::desktop(&text(settings.join("user-dirs.dirs")), &home);
    named.into_iter().chain([home.join("Desktop")]).find(|dir| dir.is_dir())
}

// ---- hardware

/// The computer as the log archive describes it.
pub fn hardware() -> String {
    let or = |value: Option<String>| value.unwrap_or_else(|| "?".into());
    let var = |name| std::env::var(name).unwrap_or_else(|_| "?".into());
    let gigabytes = |bytes: f64| format!("{:.1} GB", bytes / f64::from(1 << 30));
    let memory = field(&text("/proc/meminfo"), "MemTotal", ':').and_then(|m| m.split(' ').next()?.parse::<f64>().ok());
    let threads = std::thread::available_parallelism().map_or(0, usize::from);
    let mut out = vec![
        format!("{}, kernel {}", or(field(&text("/etc/os-release"), "PRETTY_NAME", '=')), text("/proc/sys/kernel/osrelease").trim()),
        format!("desktop: {} on {}", var("XDG_CURRENT_DESKTOP"), var("XDG_SESSION_TYPE")),
        format!("CPU: {}, {threads} threads", or(field(&text("/proc/cpuinfo"), "model name", ':'))),
        format!("memory: {}", memory.map_or("? GB".into(), |kilobytes| gigabytes(kilobytes * 1024.0))),
    ];
    let below = |dir: &str| {
        let mut all: Vec<PathBuf> = fs::read_dir(dir).into_iter().flatten().flatten().map(|e| e.path()).collect();
        all.sort();
        all
    };
    // card0, but not card0-HDMI-A-1.
    for card in below("/sys/class/drm").iter().filter(|c| c.file_name().is_some_and(|name| !name.as_bytes().contains(&b'-'))) {
        let device = card.join("device");
        if let Ok(event) = fs::read_to_string(device.join("uevent")) {
            let memory = text(device.join("mem_info_vram_total")).trim().parse::<f64>().map_or("? GB".into(), gigabytes);
            out.push(format!("graphics: PCI {}, {memory}, driver {}", or(field(&event, "PCI_ID", '=')), or(field(&event, "DRIVER", '='))));
        }
    }
    for card in below("/proc/driver/nvidia/gpus") {
        out.push(format!("graphics: {}", or(field(&text(card.join("information")), "Model", ':'))));
    }
    out.extend(text("/proc/driver/nvidia/version").lines().next().map(|line| line.trim().to_string()));
    out.join("\r\n") + "\r\n"
}

// ---- terminal

/// The switch the program gives itself when it opens a terminal.
pub const IN_WINDOW: &str = "--in-window";

const STDIN: i32 = 0;

pub fn keyboard_attached() -> bool {
    io::stdin().is_terminal()
}

/// False when the output is no terminal, or one without colours.
pub fn enable_colours() -> bool {
    io::stdout().is_terminal() && std::env::var("TERM").is_ok_and(|name| name != "dumb")
}

/// Waits for one key. Keys pressed before the call do not count, so that a double
/// press never answers the next question.
pub fn read_key() -> Option<char> {
    const NOW: i32 = 0;
    const WITHOUT_OLD_INPUT: i32 = 2;
    const SIGNALS: u32 = 0o1;
    const WHOLE_LINES: u32 = 0o2;
    const ECHO: u32 = 0o10;
    const TIME: usize = 5;
    const LEAST: usize = 6;
    const CONTROL_C: u8 = 3;
    let mut keys = [0u8; 64];
    let read = unsafe {
        let mut before: Terminal = std::mem::zeroed();
        if tcgetattr(STDIN, &mut before) != 0 {
            return None;
        }
        let mut raw = before;
        raw.local &= !(SIGNALS | WHOLE_LINES | ECHO);
        raw.characters[TIME] = 0;
        raw.characters[LEAST] = 1;
        tcsetattr(STDIN, WITHOUT_OLD_INPUT, &raw);
        // Not std's stdin, which would keep the rest of a long key for the next call.
        let read = ManuallyDrop::new(File::from_raw_fd(STDIN)).read(&mut keys);
        tcsetattr(STDIN, NOW, &before);
        read
    };
    let keys = &keys[..read.ok()?];
    if keys.first() == Some(&CONTROL_C) {
        // It arrives as a key, because the terminal must not stay as it is meanwhile.
        std::process::exit(130);
    }
    linux_text::key(keys)
}

/// True when the terminal closes together with this program.
pub fn owns_console() -> bool {
    std::env::args_os().any(|arg| arg == IN_WINDOW)
}

fn has_desktop() -> bool {
    ["WAYLAND_DISPLAY", "DISPLAY"].iter().any(|name| std::env::var_os(name).is_some_and(|value| !value.is_empty()))
}

/// Terminal programs, each with what comes before the command it is to run.
const TERMINALS: [(&str, &[&str]); 13] = [
    ("xdg-terminal-exec", &[]),
    ("konsole", &["-e"]),
    ("gnome-terminal", &["--"]),
    ("ptyxis", &["--"]),
    ("kgx", &["-e"]),
    ("xfce4-terminal", &["-x"]),
    ("mate-terminal", &["-x"]),
    ("alacritty", &["-e"]),
    ("kitty", &[]),
    ("foot", &[]),
    ("wezterm", &["start", "--"]),
    ("x-terminal-emulator", &["-e"]),
    ("xterm", &["-e"]),
];

/// On Linux a double click starts a program without a window. This runs it once more
/// in the first terminal program there is; true when that has happened.
pub fn reopened_in_a_terminal() -> bool {
    let by_double_click = std::env::args_os().len() < 2 && !keyboard_attached() && !io::stdout().is_terminal() && has_desktop();
    let Ok(exe) = std::env::current_exe() else { return false };
    // It waits for the window: some desktops end what a program started with it.
    by_double_click
        && TERMINALS.iter().any(|(terminal, before)| {
            Command::new(terminal).args(*before).arg(&exe).arg(IN_WINDOW).stdin(Stdio::null()).status().is_ok()
        })
}

/// The folder window of KDE or GNOME, or a line to type where there is neither.
/// `None` when the user cancels.
pub fn pick_folder(title: &str, start: Option<&Path>) -> io::Result<Option<PathBuf>> {
    let home = home();
    let start = start.filter(|dir| dir.is_dir()).unwrap_or(&home).as_os_str();
    let kde: [&OsStr; 4] = ["--title".as_ref(), title.as_ref(), "--getexistingdirectory".as_ref(), start];
    let gnome: [&OsStr; 4] = ["--title".as_ref(), title.as_ref(), "--file-selection".as_ref(), "--directory".as_ref()];
    for (window, args) in [("kdialog", kde), ("zenity", gnome)].into_iter().filter(|_| has_desktop()) {
        let Ok(done) = Command::new(window).args(args).stderr(Stdio::null()).output() else { continue };
        match done.status.code() {
            Some(0) => return Ok(Some(Path::new(OsStr::from_bytes(done.stdout.trim_ascii_end())).to_path_buf())),
            Some(1) => return Ok(None),
            // It could not open. Some other program may.
            _ => {}
        }
    }
    print!("{title}:\n> ");
    io::stdout().flush()?;
    let mut line = String::new();
    io::stdin().lock().read_line(&mut line)?;
    Ok(linux_text::typed_folder(&line, &home))
}
