//! Fake game folders, a fake package and a scripted user for the tests.
//!
//! Everything lives in Cargo's own temporary folder below the target folder, in a
//! path with spaces, Cyrillic letters, brackets and an ampersand, and is deleted
//! when the test ends. No test looks at the real game.
//!
//! Paths in the game folder are written with backslashes here, as the program itself
//! does it; `within` and `snapshot` translate them on Linux.
#![allow(dead_code)]

use std::collections::{BTreeMap, VecDeque};
use std::ffi::OsString;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::{Arc, Mutex};

use setup::app::Env;
pub use setup::os;
pub use setup::paths::within;
use setup::ui::{Lang, Tone, Ui};

/// What the game's UnityPlayer.dll takes from hid.dll (build of 2026-09-10).
pub const HID_IMPORTS: &[&str] = &[
    "HidP_GetData", "HidP_MaxDataListLength", "HidD_GetSerialNumberString", "HidD_GetManufacturerString",
    "HidD_GetProductString", "HidD_FreePreparsedData", "HidD_GetPreparsedData", "HidD_GetHidGuid", "HidP_SetUsages",
    "HidP_SetUsageValue", "HidP_GetButtonCaps", "HidP_GetValueCaps", "HidD_GetAttributes", "HidP_GetCaps",
];

pub struct Temp(PathBuf);

impl Temp {
    pub fn new(test: &str) -> Temp {
        let dir = std::path::absolute(env!("CARGO_TARGET_TMPDIR")).unwrap().join(format!("{test} Игры [x64] & co"));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();
        Temp(dir)
    }
    pub fn path(&self) -> &Path {
        &self.0
    }
    pub fn join(&self, rel: &str) -> PathBuf {
        within(&self.0, rel)
    }
}

impl Drop for Temp {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

pub fn write(path: &Path, bytes: impl AsRef<[u8]>) {
    fs::create_dir_all(path.parent().unwrap()).unwrap();
    fs::write(path, bytes).unwrap();
}

pub fn read(path: &Path) -> String {
    String::from_utf8_lossy(&fs::read(path).unwrap_or_else(|e| panic!("{}: {e}", path.display()))).into_owned()
}

/// Every file below `dir` with its content, by relative path.
pub fn snapshot(dir: &Path) -> BTreeMap<String, Vec<u8>> {
    fn walk(base: &Path, dir: &Path, out: &mut BTreeMap<String, Vec<u8>>) {
        for entry in fs::read_dir(dir).unwrap() {
            let path = entry.unwrap().path();
            if path.is_dir() {
                walk(base, &path, out);
            } else {
                out.insert(path.strip_prefix(base).unwrap().display().to_string().replace('/', "\\"), fs::read(&path).unwrap());
            }
        }
    }
    let mut out = BTreeMap::new();
    walk(dir, dir, &mut out);
    out
}

pub fn names(dir: &Path) -> Vec<String> {
    snapshot(dir).into_keys().collect()
}

/// A folder that looks like the game's, inside a Steam library.
pub fn fake_game(temp: &Temp) -> PathBuf {
    let game = temp.join("SteamLibrary\\steamapps\\common\\Sons Of The Forest");
    write(&game.join("SonsOfTheForest.exe"), "the game");
    write(&game.join("GameAssembly.dll"), "the game's code");
    write(&game.join("UnityPlayer.dll"), dll("Unity", &[], &[("KERNEL32.dll", &["Sleep"]), ("HID.DLL", HID_IMPORTS)]));
    write(&within(&game, "SonsOfTheForest_Data\\globalgamemanagers"), "data");
    game
}

/// A registry file the way wineserver writes it.
pub const USER_REG: &str = "WINE REGISTRY Version 2
;; All keys relative to \\\\User\\\\S-1-5-21-0-0-0-1000

#arch=win64

[Control Panel\\\\Desktop] 1766800000
#time=1dc76b0a1b2c3d4
\"FontSmoothing\"=\"2\"
\"UserPreferencesMask\"=hex:10,00,02,80,10,00,02,80,10,00,02,80,10,00,02,80,10,\\
  00,02,80

[Software\\\\Wine\\\\DllOverrides] 1766800000
#time=1dc76b0a1b2c3d4
\"*d3dcompiler_47\"=\"native\"
@=\"\\x43f\\x440\"
";

/// The Wine prefix that Steam makes for `fake_game`; returns its registry file.
pub fn fake_prefix(temp: &Temp) -> PathBuf {
    let file = temp.join("SteamLibrary\\steamapps\\compatdata\\1326470\\pfx\\user.reg");
    write(&file, USER_REG);
    file
}

/// The mod's DLL: it exports what the game imports and carries the mod's name.
pub fn our_dll(salt: &str) -> Vec<u8> {
    dll(&format!("sotf-complete {salt}"), HID_IMPORTS, &[("KERNEL32.dll", &["Sleep"])])
}

pub const DEFAULT_INI: &str = "; sotf-complete settings\r\n[general]\r\n; how much the mod may cost\r\nquality=auto\r\nlog_level=info\r\n";

pub struct FakePackage {
    pub dir: PathBuf,
    pub exe: PathBuf,
}

/// An unpacked release zip. `files` are paths in the game folder.
pub fn fake_package(temp: &Temp, name: &str, files: &[(&str, &[u8])]) -> FakePackage {
    let dir = temp.join(name);
    let exe = dir.join(setup::PROGRAM);
    write(&exe, format!("the setup program of {name}"));
    let mut sums = String::new();
    for (rel, bytes) in files {
        let path = within(&dir.join("files"), rel);
        write(&path, bytes);
        sums += &format!("{}  files/{}\n", os::sha256(bytes), rel.replace('\\', "/"));
    }
    write(&dir.join("SHA256SUMS.txt"), sums);
    FakePackage { dir, exe }
}

pub fn package_v1(temp: &Temp) -> FakePackage {
    fake_package(
        temp,
        "sotf-complete-0.1.0",
        &[
            ("hid.dll", &our_dll("v1")),
            ("sotf-complete\\sotf-complete.ini", DEFAULT_INI.as_bytes()),
            ("sotf-complete\\texts\\ru.txt", "привет".as_bytes()),
            ("sotf-complete\\old.txt", b"only in version 1"),
        ],
    )
}

pub fn package_v2(temp: &Temp) -> FakePackage {
    let ini = format!("{DEFAULT_INI}; new in version 2\r\nlanguage=auto\r\n\r\n[sound]\r\n; rain on the roof\r\nroof_rain=1\r\n");
    fake_package(
        temp,
        "sotf-complete-0.2.0",
        &[
            ("hid.dll", &our_dll("v2")),
            ("sotf-complete\\sotf-complete.ini", ini.as_bytes()),
            ("sotf-complete\\texts\\ru.txt", "привет, версия 2".as_bytes()),
        ],
    )
}

/// The surroundings the program sees; nothing here reaches the real PC.
pub fn env(temp: &Temp, exe: &Path) -> Env {
    let desktop = temp.join("Desktop");
    fs::create_dir_all(&desktop).unwrap();
    Env {
        exe: exe.to_path_buf(),
        steam_roots: Vec::new(),
        archive_dirs: vec![desktop],
        game_running: Box::new(|| false),
        writable: Box::new(|_| Ok(true)),
        elevated: false,
        elevate: Box::new(|_| panic!("asked for administrator rights")),
        proton_busy: None,
    }
}

/// The hid.dll of Windows, or on Linux a DLL that says the same about itself.
pub fn windows_hid() -> Vec<u8> {
    #[cfg(windows)]
    return fs::read(os::system_dir().join("hid.dll")).unwrap();
    #[cfg(unix)]
    return versioned("hid.dll of Windows", [10, 0, 19041, 1], "Microsoft® Windows® Operating System");
}

/// A DLL with a version resource, as far as `pe::version` reads one.
pub fn versioned(marker: &str, numbers: [u16; 4], product: &str) -> Vec<u8> {
    let wide = |text: &str| -> Vec<u8> { text.encode_utf16().chain([0]).flat_map(u16::to_le_bytes).collect() };
    let mut bytes = dll(marker, HID_IMPORTS, &[]);
    bytes.extend([0xBD, 0x04, 0xEF, 0xFE, 0, 0, 1, 0]);
    for i in [1, 0, 3, 2] {
        bytes.extend(numbers[i].to_le_bytes());
    }
    for text in ["FileVersion", "x", "ProductName", "", product] {
        bytes.extend(wide(text));
    }
    bytes
}

/// Unpacks an archive with a program of the system.
pub fn unzip(archive: &Path, out: &Path) {
    fs::create_dir_all(out).unwrap();
    // tar.exe takes its arguments in the ANSI code page, so on an English Windows it
    // cannot open a path with Cyrillic letters. A relative name avoids the path.
    fs::copy(archive, out.join("a.zip")).unwrap();
    #[cfg(windows)]
    let mut program = Command::new(os::system_dir().join("tar.exe"));
    #[cfg(windows)]
    program.arg("-xf");
    #[cfg(unix)]
    let mut program = Command::new("unzip");
    let done = program.arg("a.zip").current_dir(out).output().unwrap();
    assert!(done.status.success(), "{}", String::from_utf8_lossy(&done.stderr));
    fs::remove_file(out.join("a.zip")).unwrap();
}

/// Records the command line the program would start with administrator rights.
pub fn record_elevation(env: &mut Env, code: i32) -> Arc<Mutex<Vec<OsString>>> {
    let calls = Arc::new(Mutex::new(Vec::new()));
    let seen = calls.clone();
    env.writable = Box::new(|_| Ok(false));
    env.elevate = Box::new(move |args| {
        seen.lock().unwrap().extend(args.iter().cloned());
        Ok(code)
    });
    calls
}

/// A user who presses these keys and picks these folders.
pub struct Script {
    pub lang: Lang,
    pub interactive: bool,
    pub keys: VecDeque<char>,
    pub folders: VecDeque<Option<PathBuf>>,
    pub offered: Vec<Option<PathBuf>>,
    /// Everything that was said.
    pub said: String,
    /// What was said since the window was last wiped.
    pub screen: String,
    /// What each wipe took away.
    pub wiped: Vec<String>,
}

impl Script {
    pub fn new(keys: &str) -> Script {
        Script {
            lang: Lang::En,
            interactive: true,
            keys: keys.chars().collect(),
            folders: VecDeque::new(),
            offered: Vec::new(),
            said: String::new(),
            screen: String::new(),
            wiped: Vec::new(),
        }
    }
    pub fn silent() -> Script {
        let mut script = Script::new("");
        script.interactive = false;
        script
    }
    #[track_caller]
    pub fn heard(&self, text: &str) {
        assert!(self.said.contains(text), "expected {text:?} in:\n{}", self.said);
    }
    #[track_caller]
    pub fn not_heard(&self, text: &str) {
        assert!(!self.said.contains(text), "did not expect {text:?} in:\n{}", self.said);
    }
}

impl Ui for Script {
    fn lang(&self) -> Lang {
        self.lang
    }
    fn interactive(&self) -> bool {
        self.interactive
    }
    fn say(&mut self, _tone: Tone, text: &str) {
        for part in [text, "\n"] {
            self.said.push_str(part);
            self.screen.push_str(part);
        }
    }
    fn clear(&mut self) -> bool {
        self.wiped.push(std::mem::take(&mut self.screen));
        self.interactive
    }
    fn key(&mut self) -> Option<char> {
        self.keys.pop_front()
    }
    fn pick_folder(&mut self, _title: &str, start: Option<&Path>) -> Option<PathBuf> {
        self.offered.push(start.map(Path::to_path_buf));
        self.folders.pop_front().expect("the folder window opened without a scripted answer")
    }
}

/// A small but valid x64 DLL image with named exports and imports by name. It is
/// only ever read, never loaded.
pub fn dll(marker: &str, exports: &[&str], imports: &[(&str, &[&str])]) -> Vec<u8> {
    const RVA: u32 = 0x1000;
    let mut body: Vec<u8> = vec![0; 40 + 20 * (imports.len() + 1)];
    fn put32(b: &mut [u8], at: usize, v: u32) {
        b[at..at + 4].copy_from_slice(&v.to_le_bytes());
    }
    fn text(body: &mut Vec<u8>, s: &str) -> u32 {
        let at = body.len() as u32 + RVA;
        body.extend_from_slice(s.as_bytes());
        body.push(0);
        at
    }
    fn align(body: &mut Vec<u8>) {
        while body.len() % 8 != 0 {
            body.push(0);
        }
    }
    let marker_rva = text(&mut body, marker);
    let mut sorted = exports.to_vec();
    sorted.sort_unstable();
    let names: Vec<u32> = sorted.iter().map(|n| text(&mut body, n)).collect();
    align(&mut body);
    let functions = body.len();
    body.resize(functions + 10 * names.len(), 0);
    for (i, rva) in names.iter().enumerate() {
        put32(&mut body, functions + 4 * i, RVA);
        put32(&mut body, functions + 4 * (names.len() + i), *rva);
        let ordinal = functions + 8 * names.len() + 2 * i;
        body[ordinal..ordinal + 2].copy_from_slice(&(i as u16).to_le_bytes());
    }
    put32(&mut body, 12, marker_rva);
    put32(&mut body, 16, 1);
    put32(&mut body, 20, names.len() as u32);
    put32(&mut body, 24, names.len() as u32);
    put32(&mut body, 28, RVA + functions as u32);
    put32(&mut body, 32, RVA + (functions + 4 * names.len()) as u32);
    put32(&mut body, 36, RVA + (functions + 8 * names.len()) as u32);
    for (d, (module, functions)) in imports.iter().enumerate() {
        let module_rva = text(&mut body, module);
        let hints: Vec<u32> = functions
            .iter()
            .map(|f| {
                if body.len() % 2 != 0 {
                    body.push(0);
                }
                let at = body.len() as u32 + RVA;
                body.extend_from_slice(&[0, 0]);
                text(&mut body, f);
                at
            })
            .collect();
        align(&mut body);
        let thunks = body.len();
        for hint in &hints {
            body.extend_from_slice(&u64::from(*hint).to_le_bytes());
        }
        body.extend_from_slice(&[0; 8]);
        put32(&mut body, 40 + 20 * d, RVA + thunks as u32);
        put32(&mut body, 40 + 20 * d + 12, module_rva);
        put32(&mut body, 40 + 20 * d + 16, RVA + thunks as u32);
    }
    let raw = body.len().div_ceil(512) * 512;
    let mut b = vec![0u8; 0x200];
    b[..2].copy_from_slice(b"MZ");
    put32(&mut b, 0x3C, 0x80);
    b[0x80..0x84].copy_from_slice(b"PE\0\0");
    b[0x84..0x86].copy_from_slice(&0x8664u16.to_le_bytes());
    b[0x86] = 1;
    b[0x94] = 0xF0;
    b[0x96..0x98].copy_from_slice(&0x2022u16.to_le_bytes());
    let opt = 0x98;
    b[opt..opt + 2].copy_from_slice(&0x20Bu16.to_le_bytes());
    put32(&mut b, opt + 108, 16);
    put32(&mut b, opt + 112, RVA);
    put32(&mut b, opt + 116, 40);
    put32(&mut b, opt + 120, RVA + 40);
    put32(&mut b, opt + 124, 20 * (imports.len() as u32 + 1));
    let section = opt + 0xF0;
    b[section..section + 5].copy_from_slice(b".data");
    put32(&mut b, section + 8, body.len() as u32);
    put32(&mut b, section + 12, RVA);
    put32(&mut b, section + 16, raw as u32);
    put32(&mut b, section + 20, 0x200);
    body.resize(raw, 0);
    b.extend(body);
    b
}
