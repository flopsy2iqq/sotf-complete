//! The Windows functions the program needs, each behind a small safe function.
//! They are declared here so that no outside crate is needed.

use std::ffi::{c_void, OsStr, OsString};
use std::io;
use std::os::windows::ffi::{OsStrExt, OsStringExt};
use std::path::{Path, PathBuf};
use std::ptr::{null, null_mut};

pub type Handle = *mut c_void;

#[link(name = "kernel32")]
extern "system" {
    fn CloseHandle(handle: Handle) -> i32;
    fn CreateToolhelp32Snapshot(flags: u32, process: u32) -> Handle;
    fn Process32FirstW(snapshot: Handle, entry: *mut ProcessEntry) -> i32;
    fn Process32NextW(snapshot: Handle, entry: *mut ProcessEntry) -> i32;
    fn GetCurrentProcess() -> Handle;
    fn GetExitCodeProcess(process: Handle, code: *mut u32) -> i32;
    fn WaitForSingleObject(object: Handle, milliseconds: u32) -> u32;
    fn GetSystemDirectoryW(buffer: *mut u16, size: u32) -> u32;
    fn GetUserDefaultUILanguage() -> u16;
    fn GetLocalTime(time: *mut [u16; 8]);
    fn GlobalMemoryStatusEx(status: *mut MemoryStatus) -> i32;
    fn LocalFree(memory: *mut c_void) -> *mut c_void;
    fn SetDefaultDllDirectories(flags: u32) -> i32;
    fn GetStdHandle(which: u32) -> Handle;
    fn GetConsoleMode(console: Handle, mode: *mut u32) -> i32;
    fn SetConsoleMode(console: Handle, mode: u32) -> i32;
    fn FlushConsoleInputBuffer(console: Handle) -> i32;
    fn ReadConsoleW(console: Handle, buffer: *mut u16, count: u32, read: *mut u32, control: *const c_void) -> i32;
    fn GetConsoleProcessList(list: *mut u32, count: u32) -> u32;
    fn GetConsoleWindow() -> Handle;
}

#[link(name = "advapi32")]
extern "system" {
    fn RegGetValueW(key: Handle, sub_key: *const u16, value: *const u16, flags: u32, kind: *mut u32, data: *mut c_void, size: *mut u32) -> i32;
    fn OpenProcessToken(process: Handle, access: u32, token: *mut Handle) -> i32;
    fn GetTokenInformation(token: Handle, class: u32, data: *mut c_void, size: u32, needed: *mut u32) -> i32;
}

#[link(name = "bcrypt")]
extern "system" {
    fn BCryptHash(algorithm: Handle, secret: *const u8, secret_size: u32, input: *const u8, input_size: u32, output: *mut u8, output_size: u32) -> i32;
}

#[link(name = "version")]
extern "system" {
    fn GetFileVersionInfoSizeW(file: *const u16, handle: *mut u32) -> u32;
    fn GetFileVersionInfoW(file: *const u16, handle: u32, size: u32, data: *mut c_void) -> i32;
    fn VerQueryValueW(block: *const c_void, path: *const u16, value: *mut *mut c_void, size: *mut u32) -> i32;
}

#[link(name = "shell32")]
extern "system" {
    fn CommandLineToArgvW(line: *const u16, count: *mut i32) -> *mut *mut u16;
    fn SHGetKnownFolderPath(id: *const Guid, flags: u32, token: Handle, path: *mut *mut u16) -> i32;
    fn ShellExecuteExW(info: *mut ShellExecuteInfo) -> i32;
}

#[link(name = "ole32")]
extern "system" {
    fn CoTaskMemFree(memory: *mut c_void);
}

#[link(name = "user32")]
extern "system" {
    fn EnumDisplayDevicesW(device: *const u16, index: u32, info: *mut DisplayDevice, flags: u32) -> i32;
    fn EnumDisplaySettingsW(device: *const u16, mode: u32, info: *mut DisplayMode) -> i32;
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Guid(pub u32, pub u16, pub u16, pub [u8; 8]);

#[repr(C)]
struct ProcessEntry {
    size: u32,
    usage: u32,
    id: u32,
    heap: usize,
    module: u32,
    threads: u32,
    parent: u32,
    priority: i32,
    flags: u32,
    exe: [u16; 260],
}

#[repr(C)]
struct MemoryStatus {
    size: u32,
    load: u32,
    total: u64,
    rest: [u64; 6],
}

#[repr(C)]
struct ShellExecuteInfo {
    size: u32,
    mask: u32,
    window: Handle,
    verb: *const u16,
    file: *const u16,
    parameters: *const u16,
    directory: *const u16,
    show: i32,
    instance: Handle,
    id_list: *mut c_void,
    class: *const u16,
    class_key: Handle,
    hot_key: u32,
    icon: Handle,
    process: Handle,
}

#[repr(C)]
struct DisplayDevice {
    size: u32,
    name: [u16; 32],
    text: [u16; 128],
    state: u32,
    id: [u16; 128],
    key: [u16; 128],
}

/// DEVMODEW, with the parts that are not used as plain numbers.
#[repr(C)]
struct DisplayMode {
    name: [u16; 32],
    versions: [u16; 2],
    size: u16,
    extra: u16,
    fields: u32,
    position: [u32; 4],
    printer: [u16; 5],
    form: [u16; 32],
    log_pixels: u16,
    bits: u32,
    width: u32,
    height: u32,
    flags: u32,
    frequency: u32,
    rest: [u32; 8],
}

pub fn wide(text: impl AsRef<OsStr>) -> Vec<u16> {
    text.as_ref().encode_wide().chain([0]).collect()
}

fn until_nul(text: &[u16]) -> OsString {
    let end = text.iter().position(|c| *c == 0).unwrap_or(text.len());
    OsString::from_wide(&text[..end])
}

/// # Safety
/// `text` is null or points to a zero-terminated UTF-16 string.
pub unsafe fn from_pointer(text: *const u16) -> OsString {
    if text.is_null() {
        return OsString::new();
    }
    let mut length = 0;
    while *text.add(length) != 0 {
        length += 1;
    }
    OsString::from_wide(std::slice::from_raw_parts(text, length))
}

/// DLLs that are loaded later come from System32 only, never from the folder this
/// program lies in (often Downloads).
pub fn load_dlls_from_system32_only() {
    const SYSTEM32: u32 = 0x800;
    unsafe { SetDefaultDllDirectories(SYSTEM32) };
}

pub fn system_dir() -> PathBuf {
    let mut buffer = [0u16; 300];
    unsafe { GetSystemDirectoryW(buffer.as_mut_ptr(), buffer.len() as u32) };
    PathBuf::from(until_nul(&buffer))
}

pub fn russian() -> bool {
    const RUSSIAN: u16 = 0x19;
    unsafe { GetUserDefaultUILanguage() & 0x3FF == RUSSIAN }
}

/// Year, month, day, hour, minute, second.
pub type Time = (u16, u16, u16, u16, u16, u16);

pub fn local_time() -> Time {
    let mut t = [0u16; 8];
    unsafe { GetLocalTime(&mut t) };
    (t[0], t[1], t[3], t[4], t[5], t[6])
}

// ---- registry

#[derive(Clone, Copy)]
pub enum Root {
    User,
    Machine,
}

fn registry(root: Root, key: &str, name: &str) -> Option<Vec<u8>> {
    const ANY_TYPE: u32 = 0xFFFF;
    const DO_NOT_EXPAND: u32 = 0x1000_0000;
    let root = match root {
        Root::User => 0x8000_0001u32,
        Root::Machine => 0x8000_0002u32,
    } as i32 as isize as Handle;
    let (key, name) = (wide(key), wide(name));
    let mut data = vec![0u8; 2048];
    let mut size = data.len() as u32;
    let error = unsafe {
        RegGetValueW(root, key.as_ptr(), name.as_ptr(), ANY_TYPE | DO_NOT_EXPAND, null_mut(), data.as_mut_ptr().cast(), &mut size)
    };
    if error != 0 {
        return None;
    }
    data.truncate(size as usize);
    Some(data)
}

pub fn registry_text(root: Root, key: &str, name: &str) -> Option<String> {
    let data = registry(root, key, name)?;
    let text: Vec<u16> = data.chunks_exact(2).map(|c| u16::from_le_bytes([c[0], c[1]])).collect();
    let text = until_nul(&text).to_string_lossy().trim().to_string();
    (!text.is_empty()).then_some(text)
}

/// A REG_DWORD, a REG_QWORD or up to eight bytes of REG_BINARY.
pub fn registry_number(root: Root, key: &str, name: &str) -> Option<u64> {
    let data = registry(root, key, name)?;
    if data.is_empty() || data.len() > 8 {
        return None;
    }
    let mut bytes = [0u8; 8];
    bytes[..data.len()].copy_from_slice(&data);
    Some(u64::from_le_bytes(bytes))
}

// ---- processes

/// Whether a program with this file name runs, in any folder and for any user.
pub fn process_running(exe: &str) -> bool {
    const PROCESSES: u32 = 2;
    let wanted = exe.to_lowercase();
    unsafe {
        let snapshot = CreateToolhelp32Snapshot(PROCESSES, 0);
        if snapshot as isize == -1 {
            return false;
        }
        let mut entry: ProcessEntry = std::mem::zeroed();
        entry.size = size_of::<ProcessEntry>() as u32;
        let mut found = false;
        let mut more = Process32FirstW(snapshot, &mut entry) != 0;
        while more && !found {
            found = until_nul(&entry.exe).to_string_lossy().to_lowercase() == wanted;
            more = Process32NextW(snapshot, &mut entry) != 0;
        }
        CloseHandle(snapshot);
        found
    }
}

pub fn elevated() -> bool {
    const TOKEN_QUERY: u32 = 8;
    const TOKEN_ELEVATION: u32 = 20;
    unsafe {
        let mut token = null_mut();
        if OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &mut token) == 0 {
            return false;
        }
        let (mut elevated, mut size) = (0u32, 0u32);
        let ok = GetTokenInformation(token, TOKEN_ELEVATION, (&raw mut elevated).cast(), 4, &mut size);
        CloseHandle(token);
        ok != 0 && elevated != 0
    }
}

/// The arguments as one command line, quoted the way every Windows program reads it.
pub fn command_line(args: &[OsString]) -> OsString {
    const QUOTE: u16 = b'"' as u16;
    const BACKSLASH: u16 = b'\\' as u16;
    let mut line: Vec<u16> = Vec::new();
    for arg in args {
        if !line.is_empty() {
            line.push(b' ' as u16);
        }
        let arg: Vec<u16> = arg.encode_wide().collect();
        if !arg.is_empty() && !arg.iter().any(|c| [b' ' as u16, b'\t' as u16, QUOTE].contains(c)) {
            line.extend(arg);
            continue;
        }
        line.push(QUOTE);
        let mut backslashes = 0;
        for c in arg {
            if c == QUOTE {
                // Backslashes before a quote count double, and the quote needs one more.
                line.extend(std::iter::repeat_n(BACKSLASH, backslashes + 1));
            }
            backslashes = if c == BACKSLASH { backslashes + 1 } else { 0 };
            line.push(c);
        }
        line.extend(std::iter::repeat_n(BACKSLASH, backslashes));
        line.push(QUOTE);
    }
    OsString::from_wide(&line)
}

/// The reverse of `command_line`, by Windows itself.
pub fn split_command_line(line: &OsStr) -> Vec<OsString> {
    // The first word is read by other rules, as the program's own name.
    let mut full = OsString::from("program ");
    full.push(line);
    let full = wide(full);
    unsafe {
        let mut count = 0;
        let list = CommandLineToArgvW(full.as_ptr(), &mut count);
        if list.is_null() {
            return Vec::new();
        }
        let args = (1..count as usize).map(|i| from_pointer(*list.add(i))).collect();
        LocalFree(list.cast());
        args
    }
}

/// Starts a program with administrator rights (Windows asks the user) in a window
/// of its own, waits for it, and returns its exit code.
pub fn run_as_administrator(exe: &Path, args: &[OsString]) -> io::Result<i32> {
    run_and_wait("runas", exe, args)
}

/// The same with another verb of Windows' shell: "open" asks for nothing.
pub fn run_and_wait(verb: &str, exe: &Path, args: &[OsString]) -> io::Result<i32> {
    const KEEP_PROCESS: u32 = 0x40;
    // An error comes back as a value and not as a message box. The question for
    // administrator rights is not an error.
    const NO_MESSAGE_BOX: u32 = 0x400;
    const SHOW_NORMAL: i32 = 1;
    const FOREVER: u32 = u32::MAX;
    let (verb, file, parameters) = (wide(verb), wide(exe), wide(command_line(args)));
    unsafe {
        let mut info: ShellExecuteInfo = std::mem::zeroed();
        info.size = size_of::<ShellExecuteInfo>() as u32;
        info.mask = KEEP_PROCESS | NO_MESSAGE_BOX;
        info.window = GetConsoleWindow();
        info.verb = verb.as_ptr();
        info.file = file.as_ptr();
        info.parameters = parameters.as_ptr();
        info.show = SHOW_NORMAL;
        if ShellExecuteExW(&mut info) == 0 {
            return Err(io::Error::last_os_error());
        }
        if info.process.is_null() {
            return Err(io::Error::other("no process handle"));
        }
        WaitForSingleObject(info.process, FOREVER);
        let mut code = 1u32;
        GetExitCodeProcess(info.process, &mut code);
        CloseHandle(info.process);
        Ok(code as i32)
    }
}

// ---- files

/// The SHA-256 of `bytes` in lower-case hex.
pub fn sha256(bytes: &[u8]) -> String {
    const SHA256: Handle = 0x41 as Handle;
    let size = u32::try_from(bytes.len()).expect("files here are far below 4 GB");
    let mut hash = [0u8; 32];
    let status = unsafe { BCryptHash(SHA256, null(), 0, bytes.as_ptr(), size, hash.as_mut_ptr(), 32) };
    assert_eq!(status, 0, "Windows could not compute a SHA-256");
    hash.iter().map(|b| format!("{b:02x}")).collect()
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct FileVersion {
    /// Four numbers, such as 6.8.0.2155.
    pub version: String,
    /// ProductName, or an empty text.
    pub product: String,
}

/// The version resource of a DLL or program; `None` without one.
pub fn file_version(path: &Path) -> Option<FileVersion> {
    let path = wide(path);
    unsafe {
        let size = GetFileVersionInfoSizeW(path.as_ptr(), null_mut());
        if size == 0 {
            return None;
        }
        let mut block = vec![0u8; size as usize];
        if GetFileVersionInfoW(path.as_ptr(), 0, size, block.as_mut_ptr().cast()) == 0 {
            return None;
        }
        let query = |what: &str| -> Option<(*const u16, usize)> {
            let (mut value, mut size) = (null_mut(), 0u32);
            let found = VerQueryValueW(block.as_ptr().cast(), wide(what).as_ptr(), &mut value, &mut size) != 0;
            (found && size > 0 && !value.is_null()).then_some((value as *const u16, size as usize))
        };
        // VS_FIXEDFILEINFO: the file version is its third and fourth number.
        let (fixed, bytes) = query("\\")?;
        if bytes < 16 {
            return None;
        }
        let part = |i: usize| fixed.add(i).read_unaligned();
        let version = format!("{}.{}.{}.{}", part(5), part(4), part(7), part(6));
        let mut product = String::new();
        if let Some((languages, bytes)) = query("\\VarFileInfo\\Translation") {
            for i in 0..bytes / 4 {
                let (language, page) = (languages.add(2 * i).read_unaligned(), languages.add(2 * i + 1).read_unaligned());
                if let Some((text, length)) = query(&format!("\\StringFileInfo\\{language:04x}{page:04x}\\ProductName")) {
                    product = until_nul(std::slice::from_raw_parts(text, length)).to_string_lossy().trim().to_string();
                    break;
                }
            }
        }
        Some(FileVersion { version, product })
    }
}

/// Whether this account may create files in `dir`: tried with an empty file.
pub fn writable(dir: &Path) -> io::Result<bool> {
    let probe = dir.join(format!(".sotf-complete-write-test-{}.tmp", std::process::id()));
    match std::fs::write(&probe, b"") {
        Ok(()) => {
            std::fs::remove_file(&probe)?;
            Ok(true)
        }
        Err(e) if e.kind() == io::ErrorKind::PermissionDenied => Ok(false),
        Err(e) => Err(e),
    }
}

pub fn desktop() -> Option<PathBuf> {
    const DESKTOP: Guid = Guid(0xB4BF_CC3A, 0xDB2C, 0x424C, [0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41]);
    unsafe {
        let mut text = null_mut();
        let result = SHGetKnownFolderPath(&DESKTOP, 0, null_mut(), &mut text);
        let path = PathBuf::from(from_pointer(text));
        CoTaskMemFree(text.cast());
        (result == 0 && path.is_absolute()).then_some(path)
    }
}

// ---- hardware

/// The memory Windows can use, in bytes.
pub fn memory() -> u64 {
    unsafe {
        let mut status: MemoryStatus = std::mem::zeroed();
        status.size = size_of::<MemoryStatus>() as u32;
        GlobalMemoryStatusEx(&mut status);
        status.total
    }
}

/// "NVIDIA GeForce RTX 3080: 1920x1080 at 144 Hz" for every monitor in use.
pub fn displays() -> Vec<String> {
    const ATTACHED: u32 = 1;
    const CURRENT: u32 = u32::MAX;
    let mut out = Vec::new();
    for index in 0..64 {
        unsafe {
            let mut device: DisplayDevice = std::mem::zeroed();
            device.size = size_of::<DisplayDevice>() as u32;
            if EnumDisplayDevicesW(null(), index, &mut device, 0) == 0 {
                break;
            }
            let mut mode: DisplayMode = std::mem::zeroed();
            mode.size = size_of::<DisplayMode>() as u16;
            if device.state & ATTACHED != 0 && EnumDisplaySettingsW(device.name.as_ptr(), CURRENT, &mut mode) != 0 {
                let card = until_nul(&device.text).to_string_lossy().into_owned();
                out.push(format!("{card}: {}x{} at {} Hz", mode.width, mode.height, mode.frequency));
            }
        }
    }
    out
}

// ---- console

const STDIN: u32 = -10i32 as u32;
const STDOUT: u32 = -11i32 as u32;

fn console_mode(which: u32) -> Option<(Handle, u32)> {
    unsafe {
        let handle = GetStdHandle(which);
        let mut mode = 0;
        (GetConsoleMode(handle, &mut mode) != 0).then_some((handle, mode))
    }
}

pub fn keyboard_attached() -> bool {
    console_mode(STDIN).is_some()
}

/// Turns on colours in the console; false when the output is no console.
pub fn enable_colours() -> bool {
    const ESCAPE_SEQUENCES: u32 = 4;
    console_mode(STDOUT).is_some_and(|(handle, mode)| unsafe { SetConsoleMode(handle, mode | ESCAPE_SEQUENCES) != 0 })
}

/// Waits for one key. Keys pressed before the call do not count, so that a double
/// press never answers the next question.
pub fn read_key() -> Option<char> {
    const LINE_INPUT: u32 = 2;
    const ECHO_INPUT: u32 = 4;
    let (handle, mode) = console_mode(STDIN)?;
    unsafe {
        FlushConsoleInputBuffer(handle);
        SetConsoleMode(handle, mode & !(LINE_INPUT | ECHO_INPUT));
        let (mut unit, mut read) = (0u16, 0u32);
        let ok = ReadConsoleW(handle, &mut unit, 1, &mut read, null());
        SetConsoleMode(handle, mode);
        (ok != 0 && read == 1).then(|| char::from_u32(u32::from(unit)).unwrap_or('\0'))
    }
}

/// True when the console window closes together with this program: it was started
/// by a double click and not from a command prompt.
pub fn owns_console() -> bool {
    let mut list = [0u32; 2];
    unsafe { GetConsoleProcessList(list.as_mut_ptr(), 2) == 1 }
}

pub fn console_window() -> Handle {
    unsafe { GetConsoleWindow() }
}
