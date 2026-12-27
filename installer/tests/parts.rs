//! The parts that need no game folder: command line, ini, PE, Steam, checksums,
//! privacy, zip and the manifest.

mod support;

use std::ffi::OsString;
use std::fs;
use std::path::PathBuf;

use setup::cli::{self, Action};
use setup::ini::{self, Quality};
use setup::manifest::{self, Entry, Manifest};
use setup::privacy::Scrubber;
use setup::proton::Written;
use setup::ui::{ask, Lang};
use setup::{package, pe, steam, zip};
use support::*;

// ---- questions

/// What a key answers when Enter would say the opposite; `None` for a key that is ignored.
fn answer(lang: Lang, key: char) -> Option<bool> {
    let given = |default| {
        let mut ui = Script::new(&key.to_string());
        ui.lang = lang;
        ask(&mut ui, "?", default)
    };
    assert_eq!(given(true), given(false), "{key} depends on the default");
    given(true)
}

#[test]
fn a_question_is_answered_by_the_key_whatever_the_keyboard_layout_is() {
    // The question shows the letters of its language. The same key sends another
    // letter while the other layout is on: the key of "н" sends "y", that of "д" "l".
    for (lang, yes, no) in [(Lang::Ru, "дДlL", "нНyYnт\u{1b}"), (Lang::En, "yYнНд", "nNтТ\u{1b}")] {
        for key in yes.chars() {
            assert_eq!(answer(lang, key), Some(true), "{key} in {lang:?}");
        }
        for key in no.chars() {
            assert_eq!(answer(lang, key), Some(false), "{key} in {lang:?}");
        }
        assert_eq!(answer(lang, 'q'), None);
    }
}

// ---- command line

fn parse(args: &[&str]) -> Result<cli::Args, String> {
    cli::parse(args.iter().map(OsString::from))
}

#[test]
fn no_arguments_open_the_menu() {
    let args = parse(&[]).unwrap();
    assert_eq!(args.action, Action::Menu);
    assert_eq!(args.game, None);
    assert!(!args.yes);
}

#[test]
fn every_switch_is_understood() {
    let args = parse(&["--install", "--game", "D:\\Игры [1]\\Sons Of The Forest", "--quality", "HIGH", "--yes"]).unwrap();
    assert_eq!(args.action, Action::Install);
    assert_eq!(args.game, Some(PathBuf::from("D:\\Игры [1]\\Sons Of The Forest")));
    assert_eq!(args.quality, Some(Quality::High));
    assert!(args.yes);
    assert_eq!(parse(&["--uninstall"]).unwrap().action, Action::Uninstall);
    assert_eq!(parse(&["--collect-logs"]).unwrap().action, Action::CollectLogs);
    for help in ["--help", "-h", "/?"] {
        assert_eq!(parse(&[help]).unwrap().action, Action::Help);
    }
}

#[test]
fn every_quality_can_be_named_and_the_menu_goes_through_all_of_them() {
    let mut quality = Quality::Auto;
    for name in ["auto", "low", "medium", "high", "ultra"] {
        assert_eq!(quality.text(), name);
        assert_eq!(parse(&["--install", "--quality", name]).unwrap().quality, Some(quality));
        quality = quality.next();
    }
    assert_eq!(quality, Quality::Auto, "after the last one the first comes again");
}

#[test]
fn a_folder_dropped_on_the_program_is_the_game_folder() {
    let args = parse(&["D:\\Games\\Sons Of The Forest"]).unwrap();
    assert_eq!(args.action, Action::Menu);
    assert_eq!(args.game, Some(PathBuf::from("D:\\Games\\Sons Of The Forest")));
}

#[test]
fn a_quote_left_over_from_a_trailing_backslash_is_dropped() {
    // "D:\Games\" on a command line arrives as D:\Games" because \" is a quote.
    assert_eq!(parse(&["--game", "D:\\Games\""]).unwrap().game, Some(PathBuf::from("D:\\Games")));
}

#[test]
fn mistakes_on_the_command_line_are_refused_and_named() {
    for (args, named) in [
        (vec!["--instal"], "--instal"),
        (vec!["--quality", "extreme"], "extreme"),
        (vec!["--quality"], "--quality"),
        (vec!["--game"], "--game"),
        (vec!["--install", "--uninstall"], "--uninstall"),
        (vec!["C:\\a", "C:\\b"], "C:\\b"),
    ] {
        let error = parse(&args).unwrap_err();
        assert!(error.contains(named), "{args:?}: {error}");
    }
}

// ---- ini

#[test]
fn ini_values_are_read_as_the_mod_reads_them() {
    let text = b"\xEF\xBB\xBF; quality=low\r\n[ General ]\r\n Quality = medium ; comment\r\nquality=high\r\n[other]\r\nquality=low\r\n";
    assert_eq!(ini::get(text, "general", "quality").as_deref(), Some("high"));
    assert_eq!(ini::get(text, "general", "missing"), None);
}

#[test]
fn setting_a_value_changes_nothing_else() {
    let text = b"[general]\r\n; my note\r\nQuality = auto   ; keep me\r\nx=1\r\n";
    let new = ini::set(text, "general", "quality", "low");
    assert_eq!(String::from_utf8(new).unwrap(), "[general]\r\n; my note\r\nQuality = low   ; keep me\r\nx=1\r\n");
}

#[test]
fn setting_a_missing_value_adds_it_to_its_section() {
    assert_eq!(ini::set(b"[a]\nx=1\n\n[b]\ny=1\n", "a", "z", "2"), b"[a]\nx=1\nz=2\n\n[b]\ny=1\n");
    assert_eq!(ini::set(b"[a]\nx=1", "b", "z", "2"), b"[a]\nx=1\n\n[b]\nz=2\n");
    assert_eq!(ini::set(b"", "b", "z", "2"), b"[b]\r\nz=2\r\n");
}

#[test]
fn merging_keeps_the_users_file_and_adds_new_options_with_their_comments() {
    let user = "; моё\r\n[general]\r\nquality=high\r\nremoved_long_ago=1\r\n\r\n[sound]\r\nroof_rain=0\r\n";
    let defaults = "; header\r\n[general]\r\n; how much\r\nquality=auto\r\n; two lines\r\n; of help\r\nlanguage=auto\r\n\r\n[sound]\r\nroof_rain=1\r\nthunder=1\r\n\r\n; the picture\r\n[picture]\r\n; fog\r\nfog=1\r\n";
    let merged = ini::merge(user.as_bytes(), defaults.as_bytes());
    assert_eq!(
        String::from_utf8(merged.text).unwrap(),
        "; моё\r\n[general]\r\nquality=high\r\nremoved_long_ago=1\r\n; two lines\r\n; of help\r\nlanguage=auto\r\n\r\n[sound]\r\nroof_rain=0\r\nthunder=1\r\n\r\n; the picture\r\n[picture]\r\n; fog\r\nfog=1\r\n"
    );
    assert_eq!(merged.added, ["language", "thunder", "fog"]);
}

#[test]
fn an_update_keeps_the_first_line_by_which_the_mod_knows_an_old_file() {
    // The mod renews a file whose first line names another version (Renew in
    // src\core\settings.cpp). So that line has to survive an update.
    let user = "; Settings of sotf-complete 0.1.0. Some words.\r\n\r\n[general]\r\nquality=high\r\n";
    let defaults = "; Settings of sotf-complete 0.1.1. Other words.\r\n\r\n[general]\r\nquality=auto\r\nlanguage=auto\r\n";
    let merged = ini::merge(user.as_bytes(), defaults.as_bytes());
    let text = ini::set(&merged.text, "general", "quality", "ultra");
    assert_eq!(
        String::from_utf8(text).unwrap(),
        "; Settings of sotf-complete 0.1.0. Some words.\r\n\r\n[general]\r\nquality=ultra\r\nlanguage=auto\r\n"
    );
}

#[test]
fn merging_a_complete_file_changes_no_byte_of_it() {
    // Comments in the old Russian code page are not UTF-8 and stay as they are.
    let user = b"[general]\n; \xEC\xEE\xB8\nquality=high\nlog_level=debug";
    let merged = ini::merge(user, DEFAULT_INI.as_bytes());
    assert_eq!(merged.text, user);
    assert!(merged.added.is_empty());
}

#[test]
fn an_ini_saved_as_utf16_becomes_utf8() {
    let text = "[general]\r\nquality=low ; тихо\r\n";
    let mut bytes = vec![0xFF, 0xFE];
    bytes.extend(text.encode_utf16().flat_map(u16::to_le_bytes));
    assert_eq!(ini::to_utf8(bytes), text.as_bytes());
    assert_eq!(ini::to_utf8(text.as_bytes().to_vec()), text.as_bytes());
}

// ---- PE

#[test]
fn exports_and_imports_of_a_dll_are_read() {
    let image = dll("x", &["B", "A"], &[("KERNEL32.dll", &["Sleep"]), ("HID.DLL", &["HidD_GetHidGuid", "HidP_GetCaps"])]);
    assert_eq!(pe::exports(&image).unwrap(), ["A", "B"]);
    assert_eq!(pe::imports_from(&image, "hid.dll").unwrap(), ["HidD_GetHidGuid", "HidP_GetCaps"]);
    assert!(pe::imports_from(&image, "dxgi.dll").unwrap().is_empty());
}

#[test]
fn the_hid_dll_of_windows_has_what_the_game_needs() {
    let exports = pe::exports(&windows_hid()).unwrap();
    for name in HID_IMPORTS {
        assert!(exports.iter().any(|e| e == name), "{name}");
    }
}

#[test]
fn the_version_of_a_dll_is_read_without_windows() {
    let info = pe::version(&versioned("x", [1, 2, 3, 40000], "Чужой мод")).unwrap();
    assert_eq!((info.version.as_str(), info.product.as_str()), ("1.2.3.40000", "Чужой мод"));
    assert_eq!(pe::version(&dll("x", &["A"], &[])), None);
    let whole = versioned("x", [1, 2, 3, 4], "mod");
    for cut in 0..whole.len() {
        let _ = pe::version(&whole[..cut]);
    }
}

#[test]
fn a_damaged_dll_is_no_reason_to_crash() {
    assert_eq!(pe::exports(b"MZ"), None);
    assert_eq!(pe::exports(&[]), None);
    let good = dll("x", &["A", "B"], &[("HID.DLL", &["HidP_GetCaps"])]);
    for cut in (0..good.len()).step_by(7) {
        let _ = pe::exports(&good[..cut]);
        let _ = pe::imports_from(&good[..cut], "hid.dll");
    }
    for at in 0..good.len() {
        let mut bad = good.clone();
        bad[at] = 0xFF;
        let _ = pe::exports(&bad);
        let _ = pe::imports_from(&bad, "hid.dll");
    }
}

// ---- Steam

#[test]
fn library_folders_of_both_formats_are_found() {
    let new = "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n\t\t\"apps\"\n\t\t{\n\t\t\t\"228980\"\t\t\"1\"\n\t\t}\n\t}\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"H:\\\\Игры [2]\"\n\t}\n}\n";
    assert_eq!(steam::library_folders(new), [PathBuf::from("C:\\Program Files (x86)\\Steam"), PathBuf::from("H:\\Игры [2]")]);
    let old = "\"LibraryFolders\"\n{\n\t\"TimeNextStatsReport\"\t\t\"1\"\n\t\"1\"\t\t\"D:\\\\SteamLibrary\"\n}\n";
    assert_eq!(steam::library_folders(old), [PathBuf::from("D:\\SteamLibrary")]);
}

fn acf(installdir: &str) -> String {
    format!("\"AppState\"\n{{\n\t\"appid\"\t\t\"1326470\"\n\t\"installdir\"\t\t\"{installdir}\"\n\t\"buildid\"\t\t\"20260910\"\n\t\"LastOwner\"\t\t\"76561190000000001\"\n}}\n")
}

#[test]
fn the_game_is_found_in_another_steam_library() {
    let temp = Temp::new("steam");
    let game = fake_game(&temp);
    let library = temp.join("SteamLibrary");
    write(&within(&library, "steamapps\\appmanifest_1326470.acf"), acf("Sons Of The Forest"));
    let root = temp.join("Steam");
    let vdf = format!("\"libraryfolders\"\n{{\n\"0\"\n{{\n\"path\" \"Q:\\\\gone\"\n}}\n\"1\"\n{{\n\"path\" \"{}\"\n}}\n}}\n", library.display().to_string().replace('\\', "\\\\"));
    write(&within(&root, "steamapps\\libraryfolders.vdf"), vdf);
    assert_eq!(steam::find_game(&[temp.join("no such Steam"), root]), Some(game.clone()));
    assert_eq!(steam::build_id(&game).as_deref(), Some("20260910"));
}

#[test]
fn no_steam_means_no_game() {
    let temp = Temp::new("no steam");
    assert_eq!(steam::find_game(&[]), None);
    assert_eq!(steam::find_game(&[temp.path().to_path_buf()]), None);
}

// ---- the system

#[test]
fn sha256_matches_the_published_test_vectors() {
    assert_eq!(os::sha256(b""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    assert_eq!(os::sha256(b"abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

#[test]
fn a_running_program_is_seen_by_its_name() {
    let own = std::env::current_exe().unwrap().file_name().unwrap().to_string_lossy().to_uppercase();
    assert!(os::process_running(&own));
    assert!(!os::process_running("sotf-complete-no-such-program.exe"));
}

// ---- manifest

fn sample() -> Manifest {
    Manifest {
        version: "0.1.0".into(),
        files: vec![
            Entry { path: "hid.dll".into(), sha256: "a".repeat(64) },
            Entry { path: "sotf-complete\\texts\\ru [1].txt".into(), sha256: "b".repeat(64) },
        ],
        backups: vec![Entry { path: "sotf-complete\\backup\\hid.dll.cccccccc".into(), sha256: "c".repeat(64) }],
        proton: None,
    }
}

#[test]
fn the_manifest_reads_back_what_it_wrote() {
    for proton in [None, Some(Written::Key), Some(Written::Value)] {
        let manifest = Manifest { proton, ..sample() };
        assert_eq!(Manifest::parse(&manifest.to_text()).unwrap(), manifest);
    }
}

#[test]
fn a_manifest_that_points_outside_is_refused() {
    for path in ["..\\x", "C:\\Windows\\x", "\\x", "SonsOfTheForest.exe", "UnityPlayer.dll", "sotf-complete\\..\\GameAssembly.dll",
        "sotf-complete/../x", "sotf-complete\\a:b", "sotf-complete", "sotf-complete\\", "sotf-complete\\.\\x", "sotf-dlssg\\x"] {
        assert!(!manifest::allowed(path), "{path}");
        let text = format!("sotf-complete install manifest 1\nversion=0.1.0\nfile={} {path}\n", "a".repeat(64));
        assert!(Manifest::parse(&text).is_err(), "{path}");
    }
    assert!(manifest::allowed("HID.dll"));
    assert!(manifest::allowed("sotf-complete\\texts\\ru.txt"));
}

#[test]
fn a_damaged_manifest_is_refused() {
    for text in ["", "something else", "sotf-complete install manifest 2\nversion=1\n", "sotf-complete install manifest 1\nversion=1\nfile=xyz hid.dll\n"] {
        assert!(Manifest::parse(text).is_err(), "{text:?}");
    }
}

// ---- package

#[test]
fn a_whole_package_opens_and_a_damaged_one_does_not() {
    let temp = Temp::new("package");
    let good = package_v1(&temp);
    let files = package::open(&good.dir).unwrap().unwrap().files;
    assert_eq!(files.iter().map(|f| f.path.as_str()).collect::<Vec<_>>(),
        ["hid.dll", "sotf-complete\\old.txt", "sotf-complete\\sotf-complete.ini", "sotf-complete\\texts\\ru.txt"]);

    fs::write(within(&good.dir, "files\\hid.dll"), "damaged").unwrap();
    assert_eq!(package::open(&good.dir).unwrap_err(), package::Problem::Changed("files\\hid.dll".into()));
    fs::remove_file(within(&good.dir, "files\\hid.dll")).unwrap();
    assert_eq!(package::open(&good.dir).unwrap_err(), package::Problem::Missing("files\\hid.dll".into()));
    fs::remove_file(good.dir.join("SHA256SUMS.txt")).unwrap();
    assert_eq!(package::open(&good.dir).unwrap_err(), package::Problem::Missing("SHA256SUMS.txt".into()));
}

#[test]
fn a_file_the_checksums_do_not_name_is_refused() {
    let temp = Temp::new("extra");
    let good = package_v1(&temp);
    write(&within(&good.dir, "files\\sotf-complete\\extra.dll"), "who put this here");
    assert_eq!(package::open(&good.dir).unwrap_err(), package::Problem::Unknown("files\\sotf-complete\\extra.dll".into()));
}

#[test]
fn checksums_that_point_outside_the_mods_places_are_refused() {
    let temp = Temp::new("outside");
    let bad = fake_package(&temp, "p", &[("hid.dll", &our_dll("v1")), ("GameAssembly.dll", b"no")]);
    assert_eq!(package::open(&bad.dir).unwrap_err(), package::Problem::Unknown("files\\GameAssembly.dll".into()));
}

#[test]
fn without_a_files_folder_there_is_no_package() {
    let temp = Temp::new("alone");
    assert!(package::open(temp.path()).unwrap().is_none());
}

// ---- privacy

fn scrubber() -> Scrubber {
    Scrubber::new(&["Иван Петров", "ivan"], "DESKTOP-7QX1")
}

#[test]
fn personal_data_is_replaced() {
    for (text, clean) in [
        ("load C:\\Users\\Иван Петров\\AppData\\x.dll", "load %USERPROFILE%\\AppData\\x.dll"),
        ("load c:/users/Someone Else/x", "load %USERPROFILE%/x"),
        ("{\"p\":\"C:\\\\Users\\\\ivan\\\\x\"}", "{\"p\":\"%USERPROFILE%\\\\x\"}"),
        ("C:\\Users\\IVANPE~1\\AppData", "%USERPROFILE%\\AppData"),
        ("C:\\Users\\bob", "%USERPROFILE%"),
        ("D:\\Ivan\\Games", "D:\\<user>\\Games"),
        ("dir ИВАН ПЕТРОВ!", "dir <user>!"),
        ("host desktop-7qx1 up", "host <computer> up"),
        ("id 76561190000000001, lobby 109775240000000001", "id <id>, lobby <id>"),
        ("[U:1:12345678] STEAM_0:1:1234567", "<id> <id>"),
        ("Steam\\userdata\\123456789\\config", "Steam\\userdata\\<id>\\config"),
        ("mail a.b+c@mail.example.com now", "mail <e-mail> now"),
        ("join 192.168.1.20:27015 ok", "join <address> ok"),
    ] {
        assert_eq!(scrubber().scrub(text), clean);
    }
}

#[test]
fn a_home_folder_of_linux_is_personal_too() {
    // "ab" is too short to be looked for everywhere.
    let scrubber = Scrubber::new(&["ab"], "cachyos-pc").with_homes();
    for (text, clean) in [
        ("load /home/ab/.local/share/Steam", "load /home/<user>/.local/share/Steam"),
        ("load Z:\\home\\ab\\x.dll", "load Z:\\home\\<user>\\x.dll"),
        ("{\"p\":\"Z:\\\\home\\\\ab\\\\x\"}", "{\"p\":\"Z:\\\\home\\\\<user>\\\\x\"}"),
        ("/home/first.last-1", "/home/<user>"),
        ("C:\\users\\steamuser\\AppData", "%USERPROFILE%\\AppData"),
        ("at cachyos-pc", "at <computer>"),
        ("home/ab, /homes/ab, /home/ and /ab", "home/ab, /homes/ab, /home/ and /ab"),
    ] {
        assert_eq!(scrubber.scrub(text), clean);
    }
    // On Windows a folder named home is nobody's.
    assert_eq!(Scrubber::new(&[], "").scrub("D:\\home\\games"), "D:\\home\\games");
}

#[test]
fn ordinary_log_text_stays() {
    for text in [
        "12:00:00.123 [1234] INFO sotf-complete 0.1.0 on Windows 10.0.19045.6466",
        "driver 32.0.15.6094, ivanhoe, address 0x00007FF712345678, H:\\SteamLibrary\\steamapps\\common",
        "sha 01234567890123456789012345678901234567890123456789012345678901ab",
        "", "@", "a@b", "C:\\Users\\",
    ] {
        assert_eq!(scrubber().scrub(text), text);
    }
}

#[test]
fn short_or_empty_names_do_not_shred_the_text() {
    assert_eq!(Scrubber::new(&["", "ab"], "").scrub("ab about"), "ab about");
}

#[test]
fn the_scrubber_of_this_pc_knows_this_user() {
    #[cfg(windows)]
    let (user, computer) = (std::env::var("USERNAME").unwrap(), std::env::var("COMPUTERNAME").unwrap());
    #[cfg(unix)]
    let (user, computer) = (PathBuf::from(std::env::var("HOME").unwrap()).file_name().unwrap().to_string_lossy().into_owned(), os::computer_name());
    let clean = Scrubber::of_this_pc().scrub(&format!("x {user} y {computer}"));
    assert_eq!(clean, "x <user> y <computer>");
}

// ---- zip

#[test]
fn the_archive_opens_with_a_program_of_the_system() {
    let temp = Temp::new("zip");
    let mut archive = zip::Archive::new((2026, 12, 27, 10, 15, 30));
    archive.add("sotf-complete/sotf-complete.log", "строка\r\n".repeat(1000).as_bytes());
    archive.add("empty.txt", b"");
    let path = temp.join("a.zip");
    write(&path, archive.finish());
    let out = temp.join("out");
    unzip(&path, &out);
    assert_eq!(names(&out), ["empty.txt", "sotf-complete\\sotf-complete.log"]);
    assert_eq!(read(&within(&out, "sotf-complete\\sotf-complete.log")), "строка\r\n".repeat(1000));
}

#[test]
fn crc32_matches_the_standard_check_value() {
    assert_eq!(zip::crc32(b"123456789"), 0xCBF4_3926);
}
