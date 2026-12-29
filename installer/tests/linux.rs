//! The program on Linux, where Steam's Proton runs the game: what it does, says and
//! reads there. Most of it does not need Linux.

mod support;

use std::fs;
use std::path::{Path, PathBuf};

use setup::app::{self, Env};
use setup::cli::{Action, Args};
use setup::ui::Lang;
use setup::{linux_text, steam};
use support::*;

struct Pc {
    temp: Temp,
    game: PathBuf,
    env: Env,
}

fn linux(test: &str) -> Pc {
    let temp = Temp::new(&format!("linux {test}"));
    let game = fake_game(&temp);
    let mut env = env(&temp, &package_v1(&temp).exe);
    env.linux = true;
    Pc { temp, game, env }
}

impl Pc {
    fn run(&self, action: Action, ui: &mut Script) -> i32 {
        app::run(&Args { action, game: Some(self.game.clone()), quality: None, yes: false, offline: false, updating: false }, &self.env, ui)
    }
    #[track_caller]
    fn does(&self, action: Action) -> Script {
        let mut ui = Script::silent();
        assert_eq!(self.run(action, &mut ui), 0, "{}", ui.said);
        ui
    }
    /// Where Proton keeps what belongs to the game.
    fn data(&self) -> PathBuf {
        self.temp.join("SteamLibrary\\steamapps\\compatdata\\1326470")
    }
}

#[test]
fn nothing_but_the_game_folder_is_changed() {
    let pc = linux("whole");
    let library = pc.temp.join("SteamLibrary");
    // Once before the first start of the game, and once after it.
    for started in [false, true] {
        if started {
            write(&pc.data().join("pfx").join("user.reg"), "WINE REGISTRY Version 2\n");
        }
        let before = snapshot(&library);
        let ui = pc.does(Action::Install);
        ui.heard("Installed. Start the game as usual.");
        ui.heard("no launch options");
        assert_eq!(fs::read(pc.game.join("hid.dll")).unwrap(), our_dll("v1"));
        let after = snapshot(&library);
        let elsewhere = after.iter().filter(|(name, _)| !name.starts_with("steamapps\\common\\Sons Of The Forest\\"));
        assert!(elsewhere.eq(before.iter().filter(|(name, _)| !name.starts_with("steamapps\\common\\Sons Of The Forest\\"))));
        assert_eq!(pc.run(Action::Uninstall, &mut Script::new("n")), 0);
        assert_eq!(snapshot(&library), before);
    }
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
    write(&pc.data().join("version"), "10.0-1\n");
    write(&pc.data().join("config_info"), "10.0-1\n/home/somebody/Steam/steamapps/common/Proton 10.0/files/share/fonts/\nx\n");
    pc.does(Action::CollectLogs);
    let desktop = pc.temp.join("Desktop");
    let out = pc.temp.join("unpacked");
    unzip(&desktop.join(&names(&desktop)[0]), &out);
    let versions = read(&out.join("versions.txt"));
    assert!(versions.contains("Proton: 10.0-1 (") && versions.contains("Proton 10.0/files"), "{versions}");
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
