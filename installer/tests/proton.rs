//! The game on Linux: the entry in the registry of its Wine prefix, and what the
//! program says and does there. Nothing here needs Linux or Wine.

mod support;

use std::cell::Cell;
use std::fs;
use std::path::{Path, PathBuf};
use std::rc::Rc;

use setup::app::{self, Env};
use setup::cli::{Action, Args};
use setup::manifest::Manifest;
use setup::proton::Written;
use setup::ui::Lang;
use setup::{linux_text, steam, wine_reg};
use support::*;

// ---- the text of user.reg

const KEY: &str = "Software\\Wine\\AppDefaults\\SonsOfTheForest.exe\\DllOverrides";
const OURS: &str = "\n[Software\\\\Wine\\\\AppDefaults\\\\SonsOfTheForest.exe\\\\DllOverrides]\n\"hid\"=\"native,builtin\"\n";

fn add(text: &str) -> (String, bool) {
    let (new, new_key) = wine_reg::add(text.as_bytes(), KEY, "hid", "native,builtin");
    (String::from_utf8(new).unwrap(), new_key)
}

fn remove(text: &str, and_key: bool) -> String {
    String::from_utf8(wine_reg::remove(text.as_bytes(), KEY, "hid", and_key)).unwrap()
}

fn get(text: &str) -> Option<String> {
    wine_reg::get(text.as_bytes(), KEY, "hid")
}

#[test]
fn a_new_key_goes_to_the_end_and_comes_out_without_a_trace() {
    assert_eq!(get(USER_REG), None);
    let (new, new_key) = add(USER_REG);
    assert!(new_key);
    assert_eq!(new, format!("{USER_REG}{OURS}"));
    assert_eq!(get(&new).as_deref(), Some("native,builtin"));
    assert_eq!(remove(&new, true), USER_REG);
}

#[test]
fn the_line_endings_of_the_file_are_kept() {
    let dos = USER_REG.replace('\n', "\r\n");
    let (new, _) = add(&dos);
    assert_eq!(new, format!("{dos}{}", OURS.replace('\n', "\r\n")));
    assert_eq!(get(&new).as_deref(), Some("native,builtin"));
    assert_eq!(remove(&new, true), dos);
}

#[test]
fn a_file_without_a_last_line_ending_gets_one() {
    let (new, _) = add(USER_REG.trim_end());
    assert_eq!(new, format!("{USER_REG}{OURS}"));
}

#[test]
fn a_key_that_is_there_gets_the_value_below_its_time() {
    // Neither the case nor the place of the key matters to Wine.
    let key = "\n[software\\\\wine\\\\AppDefaults\\\\sonsoftheforest.EXE\\\\DllOverrides] 1766800000\n#time=1dc76b0a1b2c3d4\n";
    let text = format!("{USER_REG}{key}\"dxgi\"=\"native,builtin\"\n\n[Volatile] 1\n\"hid\"=\"not this one\"\n");
    let (new, new_key) = add(&text);
    assert!(!new_key);
    assert_eq!(new, text.replace("\"dxgi\"", "\"hid\"=\"native,builtin\"\n\"dxgi\""));
    assert_eq!(remove(&new, false), text);
    // Another program put something in it since, so the key stays in any case.
    assert_eq!(remove(&new, true), text);
}

#[test]
fn what_wine_makes_of_the_entry_is_taken_out_as_well() {
    // wineserver writes the keys sorted and with their times.
    let before = "WINE REGISTRY Version 2\n;; All keys relative to \\\\User\n\n#arch=win64\n\n[Software\\\\Valve] 1\n#time=1\n\"x\"=\"1\"\n";
    let ours = "\n[Software\\\\Wine\\\\AppDefaults\\\\SonsOfTheForest.exe\\\\DllOverrides] 1766800000\n#time=1dc76b0a1b2c3d4\n\"hid\"=\"native,builtin\"\n";
    let after = "\n[Software\\\\Wine\\\\Drivers] 2\n#time=2\n\"Audio\"=\"\"\n";
    assert_eq!(remove(&format!("{before}{ours}{after}"), true), format!("{before}{after}"));
    let empty = ours.replace("\"hid\"=\"native,builtin\"\n", "");
    assert_eq!(remove(&format!("{before}{ours}{after}"), false), format!("{before}{empty}{after}"));
}

#[test]
fn a_setting_is_read_as_wine_reads_it() {
    let with = |lines: &str| format!("{USER_REG}\n[{}]\n{lines}", KEY.replace('\\', "\\\\"));
    for (lines, value) in [
        ("\"hid\"=\"builtin\"\n", Some("builtin")),
        ("  \"HID\" = \"n,b\" \n", Some("n,b")),
        ("\"hid\"=\"\"\n", Some("")),
        // Of two the last one counts.
        ("\"hid\"=\"builtin\"\n\"hid\"=\"native\"\n", Some("native")),
        ("\"hid\"=hex:01,\\\n  02,03\n", Some("hex:01,\\")),
        ("; \"hid\"=\"native\"\n\"hid \"=\"native\"\n\"*hid\"=\"native\"\n@=\"native\"\n", None),
        ("\"a\\\"\\\\\"=\"x\"\n\"hid\"=\"a\\\"b\"\n", Some("a\"b")),
        ("\n[Software\\\\Wine\\\\DllOverrides]\n\"hid\"=\"native\"\n", None),
        ("\n[Software\\\\\\[Wine\\]\\\\DllOverrides]\n\"hid\"=\"native\"\n", None),
        ("broken\n\"hid\n[\n\"hid\"=\n", Some("")),
    ] {
        assert_eq!(get(&with(lines)).as_deref(), value, "{lines}");
    }
    // The key may come twice; Wine puts both together.
    assert_eq!(get(&format!("{}\n[x]\n{}", with("\"hid\"=\"native\"\n"), OURS)).as_deref(), Some("native,builtin"));
}

#[test]
fn only_a_registry_file_is_taken_for_one() {
    assert!(wine_reg::is_registry(USER_REG.as_bytes()));
    assert!(wine_reg::is_registry(b"WINE REGISTRY Version 2\r\n"));
    for text in ["", "\n", "WINE REGISTRY Version 1\n", "REGEDIT4\n", "\nWINE REGISTRY Version 2\n"] {
        assert!(!wine_reg::is_registry(text.as_bytes()), "{text:?}");
    }
}

// ---- installing and uninstalling

const BACKUP: &str = "user.reg.before-sotf-complete";

struct Pc {
    temp: Temp,
    game: PathBuf,
    /// The registry file of the game's prefix.
    reg: PathBuf,
    env: Env,
}

/// A Linux PC whose Proton has ended.
fn linux(test: &str) -> Pc {
    let temp = Temp::new(&format!("proton {test}"));
    let game = fake_game(&temp);
    let reg = fake_prefix(&temp);
    let mut env = env(&temp, &package_v1(&temp).exe);
    env.proton_busy = Some(Box::new(|_| false));
    Pc { temp, game, reg, env }
}

impl Pc {
    fn run(&self, action: Action, ui: &mut Script) -> i32 {
        app::run(&Args { action, game: Some(self.game.clone()), quality: None, yes: false }, &self.env, ui)
    }
    #[track_caller]
    fn does(&self, action: Action) -> Script {
        let mut ui = Script::silent();
        assert_eq!(self.run(action, &mut ui), 0, "{}", ui.said);
        ui
    }
    /// What is in the folder of the prefix.
    fn prefix(&self) -> Vec<String> {
        names(self.reg.parent().unwrap())
    }
    fn record(&self) -> Option<Written> {
        Manifest::load(&self.game).unwrap().unwrap().proton
    }
}

#[test]
fn installing_tells_proton_and_uninstalling_takes_it_back() {
    let pc = linux("whole");
    let ui = pc.does(Action::Install);
    ui.heard("Installed. Start the game as usual.");
    ui.heard("no launch options");
    assert_eq!(read(&pc.reg), format!("{USER_REG}{OURS}"));
    assert_eq!(read(&pc.reg.with_file_name(BACKUP)), USER_REG);
    assert_eq!(pc.record(), Some(Written::Key));

    // An update finds it done, and still knows whose entry it is.
    pc.does(Action::Install);
    assert_eq!(read(&pc.reg), format!("{USER_REG}{OURS}"));
    assert_eq!(pc.record(), Some(Written::Key));

    pc.does(Action::Uninstall);
    assert_eq!(read(&pc.reg), USER_REG);
    assert_eq!(pc.prefix(), ["user.reg"]);
    assert!(!pc.game.join("hid.dll").exists());
}

/// Proton does this when the game is set to an older Proton than before (it counts
/// user.reg among its own files then), or when its folder was deleted.
#[test]
fn a_registry_that_proton_made_anew_gets_the_entry_again() {
    let pc = linux("anew");
    pc.does(Action::Install);
    fs::write(&pc.reg, USER_REG).unwrap();
    pc.does(Action::Install);
    assert_eq!(read(&pc.reg), format!("{USER_REG}{OURS}"));
    assert_eq!(pc.record(), Some(Written::Key));
    // Without a second install there is nothing left to take out.
    fs::write(&pc.reg, USER_REG).unwrap();
    pc.does(Action::Uninstall);
    assert_eq!(read(&pc.reg), USER_REG);
    assert_eq!(pc.prefix(), ["user.reg"]);
}

#[test]
fn an_entry_of_the_player_stays() {
    let pc = linux("theirs");
    for own in ["native,builtin", "n,b", "Native, Builtin"] {
        let text = format!("{USER_REG}{}", OURS.replace("native,builtin", own));
        fs::write(&pc.reg, &text).unwrap();
        pc.does(Action::Install);
        assert_eq!(pc.record(), None);
        pc.does(Action::Uninstall);
        assert_eq!(read(&pc.reg), text);
        assert_eq!(pc.prefix(), ["user.reg"]);
    }
}

#[test]
fn a_key_with_other_entries_of_the_player_keeps_them() {
    let pc = linux("key");
    let text = format!("{USER_REG}{}", OURS.replace("hid", "winmm"));
    fs::write(&pc.reg, &text).unwrap();
    pc.does(Action::Install);
    assert_eq!(pc.record(), Some(Written::Value));
    assert!(read(&pc.reg).contains("\"hid\"=\"native,builtin\"\n\"winmm\"="));
    pc.does(Action::Uninstall);
    assert_eq!(read(&pc.reg), text);
}

#[test]
fn a_setting_that_keeps_the_mod_out_is_named_and_not_changed() {
    let pc = linux("against");
    for own in ["builtin", "native", "b,n", ""] {
        let text = format!("{USER_REG}{}", OURS.replace("native,builtin", own));
        fs::write(&pc.reg, &text).unwrap();
        let mut ui = Script::silent();
        assert_eq!(pc.run(Action::Install, &mut ui), 1, "{own}");
        ui.heard(&format!("\"{own}\""));
        ui.heard("only after that change");
        ui.not_heard("Installed.");
        assert_eq!(read(&pc.reg), text);
        assert_eq!(pc.prefix(), ["user.reg"]);
    }
}

#[test]
fn an_entry_the_player_changed_later_stays_as_well() {
    let pc = linux("changed");
    pc.does(Action::Install);
    let text = read(&pc.reg).replace("native,builtin", "builtin");
    fs::write(&pc.reg, &text).unwrap();
    pc.does(Action::Uninstall);
    assert_eq!(read(&pc.reg), text);
}

#[test]
fn before_the_first_start_of_the_game_the_program_says_what_to_do() {
    let pc = linux("no prefix");
    fs::remove_dir_all(pc.temp.join("SteamLibrary\\steamapps\\compatdata")).unwrap();
    let mut ui = Script::silent();
    assert_eq!(pc.run(Action::Install, &mut ui), 1);
    ui.heard("Start the game once through Steam");
    ui.heard("run this program again");
    ui.not_heard("Installed.");
    // Whoever sits in front of it can go on right there. Enter too early asks again.
    let mut ui = Script::new("x\r\u{1b}");
    assert_eq!(pc.run(Action::Install, &mut ui), 1);
    assert_eq!(ui.said.matches("press Enter here").count(), 2, "{}", ui.said);
    // Steam has made the folder now.
    fake_prefix(&pc.temp);
    pc.does(Action::Install);
    assert_eq!(read(&pc.reg), format!("{USER_REG}{OURS}"));
    // Without it again, there is nothing to take back.
    fs::remove_dir_all(pc.temp.join("SteamLibrary\\steamapps\\compatdata")).unwrap();
    pc.does(Action::Uninstall);
}

#[test]
fn while_proton_runs_its_registry_is_left_alone() {
    let mut pc = linux("busy");
    let asked = Rc::new(Cell::new(0));
    let counter = asked.clone();
    let folder = pc.reg.parent().unwrap().canonicalize().unwrap();
    pc.env.proton_busy = Some(Box::new(move |prefix| {
        assert_eq!(prefix, folder);
        counter.set(counter.get() + 1);
        counter.get() < 3
    }));
    let mut ui = Script::silent();
    assert_eq!(pc.run(Action::Install, &mut ui), 1);
    ui.heard("Proton is still running");
    assert_eq!(read(&pc.reg), USER_REG);
    // The second question comes while it still runs, the third after it has ended.
    let mut ui = Script::new("\r");
    assert_eq!(pc.run(Action::Install, &mut ui), 0, "{}", ui.said);
    ui.heard("Installed.");
    assert_eq!(asked.get(), 3);

    pc.env.proton_busy = Some(Box::new(|_| true));
    let before = snapshot(&pc.game);
    let mut ui = Script::silent();
    assert_eq!(pc.run(Action::Uninstall, &mut ui), 1);
    ui.heard("Nothing was changed");
    assert_eq!(snapshot(&pc.game), before);
    assert_eq!(read(&pc.reg), format!("{USER_REG}{OURS}"));
}

#[test]
fn a_game_outside_of_a_steam_library_gets_the_launch_options_to_copy() {
    let mut pc = linux("elsewhere");
    let game = pc.temp.join("Games\\Sons Of The Forest");
    write(&game.join("SonsOfTheForest.exe"), "the game");
    pc.game = game;
    let mut ui = Script::silent();
    assert_eq!(pc.run(Action::Install, &mut ui), 1);
    ui.heard("WINEDLLOVERRIDES=\"hid=n,b\" %command%");
    assert_eq!(read(&pc.reg), USER_REG);
    pc.does(Action::Uninstall);
}

#[test]
fn a_file_that_is_no_registry_is_left_alone() {
    let pc = linux("damaged");
    fs::write(&pc.reg, "something else").unwrap();
    let mut ui = Script::silent();
    assert_eq!(pc.run(Action::Install, &mut ui), 1);
    ui.heard("user.reg");
    assert_eq!(read(&pc.reg), "something else");
}

#[test]
fn sudo_is_refused_before_anything_is_written() {
    let mut pc = linux("sudo");
    pc.env.elevated = true;
    let before = snapshot(&pc.game);
    let mut ui = Script::silent();
    assert_eq!(pc.run(Action::Install, &mut ui), 1);
    ui.heard("without sudo");
    assert_eq!(snapshot(&pc.game), before);
}

#[test]
fn a_folder_this_account_may_not_write_into_is_no_question_of_administrators() {
    let mut pc = linux("read only");
    pc.env.writable = Box::new(|_| Ok(false));
    let mut ui = Script::silent();
    assert_eq!(pc.run(Action::Install, &mut ui), 1);
    ui.heard("who owns that folder");
    ui.heard("Nothing was changed");
    ui.not_heard("administrator");
}

#[test]
fn nothing_on_linux_talks_about_windows() {
    let mut pc = linux("words");
    for lang in [Lang::En, Lang::Ru] {
        let mut said = String::new();
        let mut run = |pc: &Pc, action, keys: &str| {
            let mut ui = Script::new(keys);
            ui.lang = lang;
            pc.run(action, &mut ui);
            said += &ui.said;
        };
        run(&pc, Action::Menu, "1 4 3n 0");
        run(&pc, Action::Install, "");
        run(&pc, Action::Uninstall, "n");
        let whole = std::mem::replace(&mut pc.env.exe, pc.temp.join("alone").join(setup::PROGRAM));
        run(&pc, Action::Install, "");
        pc.env.exe = whole;
        let dll = pc.env.exe.with_file_name("files").join("hid.dll");
        let bytes = fs::read(&dll).unwrap();
        fs::write(&dll, "damaged").unwrap();
        run(&pc, Action::Install, "");
        fs::write(&dll, bytes).unwrap();
        for word in ["Windows", "antivirus", "антивирус", " zip", "administrator", "администратор"] {
            assert!(!said.contains(word), "{word} in:\n{said}");
        }
    }
}

#[test]
fn the_log_archive_says_which_proton_it_was() {
    let pc = linux("logs");
    let data = pc.reg.parent().unwrap().parent().unwrap().to_path_buf();
    write(&data.join("version"), "10.0-1\n");
    write(&data.join("config_info"), "10.0-1\n/home/somebody/Steam/steamapps/common/Proton 10.0/files/share/fonts/\nx\n");
    pc.does(Action::Install);
    pc.does(Action::CollectLogs);
    let desktop = pc.temp.join("Desktop");
    let out = pc.temp.join("unpacked");
    unzip(&desktop.join(&names(&desktop)[0]), &out);
    let versions = read(&out.join("versions.txt"));
    assert!(versions.contains("Proton: 10.0-1 (") && versions.contains("Proton 10.0/files"), "{versions}");
    assert!(versions.contains("hid.dll in Proton: native,builtin"), "{versions}");
}

// ---- finding Steam

#[test]
fn the_steam_folders_of_every_kind_of_package_are_known() {
    let temp = Temp::new("linux roots");
    let home = temp.join("home");
    assert!(steam::linux_roots(&home).is_empty());
    let places = [".local/share/Steam", ".var/app/com.valvesoftware.Steam/.local/share/Steam", "snap/steam/common/.local/share/Steam"];
    for place in places {
        fs::create_dir_all(home.join(place)).unwrap();
    }
    assert_eq!(steam::linux_roots(&home), places.map(|place| home.join(place)));
}

fn library(dir: &Path, others: &[&Path]) {
    let mut vdf = "\"libraryfolders\"\n{\n".to_string();
    for (i, other) in others.iter().enumerate() {
        vdf += &format!("\t\"{i}\"\n\t{{\n\t\t\"path\"\t\t\"{}\"\n\t}}\n", other.display().to_string().replace('\\', "\\\\"));
    }
    write(&dir.join("steamapps").join("libraryfolders.vdf"), vdf + "}\n");
}

#[test]
fn every_library_is_listed_once() {
    let temp = Temp::new("libraries");
    let (steam, games) = (temp.join("Steam"), temp.join("games"));
    fs::create_dir_all(&games).unwrap();
    // The first entry is the Steam folder itself.
    library(&steam, &[&steam, &games, &temp.join("gone")]);
    assert_eq!(steam::libraries(&[steam.clone(), steam.join("steamapps").join("..")]), [steam, games, temp.join("gone")]);
}

#[test]
fn paths_of_linux_are_libraries_too() {
    let text = "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"/home/a b/.local/share/Steam\"\n\t\t\"label\"\t\t\"\"\n\t\t\"totalsize\"\t\t\"0\"\n\t}\n\t\"1\"\t\t\"/mnt/Игры\"\n}\n";
    assert_eq!(steam::library_folders(text), [PathBuf::from("/home/a b/.local/share/Steam"), PathBuf::from("/mnt/Игры")]);
}

/// `~/.steam/steam` and `~/.steam/root` lead to the same folder on most systems.
#[cfg(unix)]
#[test]
fn links_to_a_steam_folder_are_not_a_second_one() {
    use std::os::unix::fs::symlink;
    let temp = Temp::new("links");
    let home = temp.join("home");
    let steam = home.join(".local/share/Steam");
    fs::create_dir_all(&steam).unwrap();
    fs::create_dir_all(home.join(".steam")).unwrap();
    symlink(&steam, home.join(".steam/steam")).unwrap();
    symlink(&steam, home.join(".steam/root")).unwrap();
    assert_eq!(steam::linux_roots(&home), [steam.clone()]);
    library(&steam, &[&home.join(".steam/steam")]);
    assert_eq!(steam::libraries(&steam::linux_roots(&home)), [steam]);
}

/// Wine finds a file whatever the case of its name is, so the program has to.
#[cfg(unix)]
#[test]
fn a_file_is_the_same_file_in_capital_letters() {
    let pc = linux("case");
    write(&pc.game.join("HID.dll"), dll("another mod", HID_IMPORTS, &[]));
    let before = snapshot(&pc.game);
    let mut ui = Script::new("n");
    assert_eq!(pc.run(Action::Install, &mut ui), 1);
    ui.heard("hid.dll of another program");
    assert_eq!(snapshot(&pc.game), before);
    assert_eq!(pc.run(Action::Install, &mut Script::new("y")), 0);
    assert!(!pc.game.join("hid.dll").exists(), "Wine would find two");
    assert_eq!(fs::read(pc.game.join("HID.dll")).unwrap(), our_dll("v1"));
}

/// KDE's file manager puts such a file into a folder whose view the player changed.
#[cfg(unix)]
#[test]
fn a_file_of_the_file_manager_does_not_spoil_the_package() {
    let pc = linux("dolphin");
    let files = pc.env.exe.with_file_name("files");
    write(&files.join(".directory"), "[Dolphin]\nViewMode=1\n");
    pc.does(Action::Install);
    assert!(!pc.game.join(".directory").exists());
    write(&files.join("readme.txt"), "not listed");
    assert_eq!(pc.run(Action::Install, &mut Script::silent()), 1);
}

/// The installed copy has to start by a double click.
#[cfg(unix)]
#[test]
fn the_installed_program_can_be_started() {
    use std::os::unix::fs::PermissionsExt;
    let pc = linux("mode");
    pc.does(Action::Install);
    let mode = |name| fs::metadata(within(&pc.game, name)).unwrap().permissions().mode();
    assert_eq!(mode(setup::SETUP) & 0o111, 0o111);
    assert_eq!(mode(setup::INI) & 0o111, 0);
}

// ---- the texts of Linux

#[test]
fn the_language_is_the_first_one_that_is_set() {
    let russian = |values: [&str; 4]| linux_text::russian(values.map(String::from));
    assert!(russian(["", "", "", "ru_RU.UTF-8"]));
    assert!(russian(["ru:en_US", "", "", "en_US.UTF-8"]));
    assert!(!russian(["en_US", "", "", "ru_RU.UTF-8"]));
    assert!(!russian(["", "", "", ""]));
}

#[test]
fn the_desktop_folder_is_read_from_the_users_settings() {
    let home = Path::new("/home/a");
    let text = "# This file is written by xdg-user-dirs-update\nXDG_DOWNLOAD_DIR=\"$HOME/Downloads\"\nXDG_DESKTOP_DIR=\"$HOME/Рабочий стол\"\n";
    assert_eq!(linux_text::desktop(text, home), Some(home.join("Рабочий стол")));
    assert_eq!(linux_text::desktop("XDG_DESKTOP_DIR=\"/data/desk\"\n", home), Some(PathBuf::from("/data/desk")));
    assert_eq!(linux_text::desktop("#XDG_DESKTOP_DIR=\"$HOME/x\"\n", home), None);
    assert_eq!(linux_text::desktop("", home), None);
}

#[test]
fn the_values_of_proc_and_os_release_are_found() {
    let cpu = "processor\t: 0\nvendor_id\t: AuthenticAMD\nmodel name\t: AMD Ryzen 7 5800X 8-Core Processor\nprocessor\t: 1\nmodel name\t: another\n";
    assert_eq!(linux_text::field(cpu, "model name", ':').as_deref(), Some("AMD Ryzen 7 5800X 8-Core Processor"));
    assert_eq!(linux_text::field("NAME=\"CachyOS Linux\"\nPRETTY_NAME=\"CachyOS\"\n", "PRETTY_NAME", '=').as_deref(), Some("CachyOS"));
    assert_eq!(linux_text::field(cpu, "model", ':'), None);
}

#[test]
fn the_game_is_known_by_its_command_line() {
    let runs = |line: &str| linux_text::runs(line.as_bytes(), "SonsOfTheForest.exe");
    // Wine itself, and Steam's helpers around it.
    assert!(runs("Z:\\games\\steamapps\\common\\Sons Of The Forest\\SonsOfTheForest.exe\0"));
    assert!(runs("/home/a/.local/share/Steam/ubuntu12_32/reaper\0SteamLaunch\0AppId=1326470\0--\0/g/Sons Of The Forest/SonsOfTheForest.exe\0"));
    assert!(runs("sonsoftheforest.exe"));
    assert!(!runs(""));
    assert!(!runs("/usr/bin/dolphin\0/g/common/Sons Of The Forest\0"));
    assert!(!runs("C:\\SonsOfTheForestDS.exe\0"));
    // This program may have been given the game's program, and so may its terminal.
    assert!(!runs("/dl/sotf-complete-setup\0--game\0/g/SonsOfTheForest.exe\0"));
}

#[test]
fn a_key_of_several_bytes_is_one_key() {
    assert_eq!(linux_text::key(b"1"), Some('1'));
    assert_eq!(linux_text::key("д".as_bytes()), Some('д'));
    assert_eq!(linux_text::key(b"\n"), Some('\n'));
    assert_eq!(linux_text::key(b"\x1b"), Some('\u{1b}'));
    // An arrow is not Escape, which leaves the menu.
    assert_eq!(linux_text::key(b"\x1b[A"), Some('\0'));
    assert_eq!(linux_text::key(b""), None);
}

#[test]
fn a_typed_folder_may_come_in_quotes_or_from_home() {
    let home = Path::new("/home/a");
    for (line, folder) in [("/g/Sons Of The Forest\n", "/g/Sons Of The Forest"), ("'/g/x y' \n", "/g/x y"), ("\"/g/x\"\n", "/g/x")] {
        assert_eq!(linux_text::typed_folder(line, home), Some(PathBuf::from(folder)), "{line}");
    }
    assert_eq!(linux_text::typed_folder("~/games\n", home), Some(home.join("games")));
    assert_eq!(linux_text::typed_folder("\n", home), None);
}
