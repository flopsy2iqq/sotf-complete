//! The menu, finding the game, and the log archive.

mod support;

use std::collections::BTreeMap;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

use setup::app::{self, Env};
use setup::cli::{Action, Args};
use setup::ui::Lang;
use setup::{ini, logs, win32};
use support::*;

const MENU: Args = Args { action: Action::Menu, game: None, quality: None, yes: false };

fn at(game: &Path) -> Args {
    Args { game: Some(game.to_path_buf()), ..MENU }
}

#[test]
fn enter_installs_and_zero_leaves() {
    let temp = Temp::new("enter");
    let game = fake_game(&temp);
    let mut ui = Script::new("\r 0");
    assert_eq!(app::run(&at(&game), &env(&temp, &package_v1(&temp).exe), &mut ui), 0, "{}", ui.said);
    assert!(game.join("hid.dll").exists());
    ui.heard("1  Install");
    ui.heard("1  Update");
    ui.heard(&game.display().to_string());
}

#[test]
fn the_quality_goes_round_and_is_installed() {
    let temp = Temp::new("round");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let quality = || ini::get(&fs::read(game.join(setup::INI)).unwrap(), "general", "quality").unwrap();
    assert_eq!(app::run(&at(&game), &env, &mut Script::new("221 0")), 0);
    assert_eq!(quality(), "medium");
    // The next start shows what is set, and goes on from there.
    let mut ui = Script::new("21 0");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    ui.heard("medium");
    assert_eq!(quality(), "high");
    // Without a choice an update leaves it alone.
    assert_eq!(app::run(&at(&game), &env, &mut Script::new("1 0")), 0);
    assert_eq!(quality(), "high");
}

#[test]
fn the_menu_says_what_auto_means() {
    let temp = Temp::new("auto");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    for (lang, said) in [(Lang::En, "auto, chosen by your graphics card, processor and memory"), (Lang::Ru, "auto, по компьютеру")] {
        let mut ui = Script::new("0");
        ui.lang = lang;
        assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
        ui.heard(said);
        ui.heard("ultra");
    }
}

#[test]
fn whoever_comes_back_finds_the_menu_alone_on_the_screen() {
    let temp = Temp::new("clean");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let mut ui = Script::new("1 4 20");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0, "{}", ui.said);
    // Every result was on the screen, with the question for a key below it, until
    // that key was pressed.
    assert_eq!(ui.wiped.len(), 3, "{:?}", ui.wiped);
    for (screen, result) in ui.wiped.iter().zip(["Installed.", "Attach this file"]) {
        assert!(screen.contains(result), "{result} in:\n{screen}");
        assert!(screen.trim_end().ends_with("Press any key for the menu."), "{screen}");
    }
    // The last menu: only itself, with the name of the program above it.
    assert!(ui.screen.starts_with("sotf-complete "), "{}", ui.screen);
    assert_eq!(ui.screen.matches("Exit").count(), 1);
    assert!(ui.screen.contains("2  Quality: low"), "{}", ui.screen);
    for old in ["Installed.", "Attach this file", "Press any key"] {
        assert!(!ui.screen.contains(old), "{old} in:\n{}", ui.screen);
    }
}

#[test]
fn cancelling_the_folder_window_can_be_read_before_the_menu_comes_back() {
    let temp = Temp::new("clean cancel");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let mut ui = Script::new("5 0");
    ui.folders = [None].into();
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    assert_eq!(ui.wiped.len(), 1);
    assert!(ui.wiped[0].contains("No game folder was chosen"), "{}", ui.wiped[0]);
    assert!(ui.wiped[0].trim_end().ends_with("Press any key for the menu."), "{}", ui.wiped[0]);
}

#[test]
fn nothing_is_wiped_by_a_command_at_the_first_menu_or_with_yes() {
    let temp = Temp::new("not wiped");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let run = |args: Args, keys: &str| {
        let mut ui = Script::new(keys);
        assert_eq!(app::run(&args, &env, &mut ui), 0, "{}", ui.said);
        assert!(ui.wiped.is_empty(), "{:?}", ui.wiped);
    };
    run(at(&game), "0");
    run(Args { yes: true, ..at(&game) }, "1 0");
    for action in [Action::Install, Action::CollectLogs, Action::Help, Action::Uninstall] {
        run(Args { action, ..at(&game) }, "n");
    }
}

#[test]
fn uninstall_and_logs_are_one_key_away() {
    let temp = Temp::new("keys");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let mut ui = Script::new("1 4 3n 0");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0, "{}", ui.said);
    assert!(!game.join("hid.dll").exists());
    assert!(!game.join("sotf-complete").exists());
    assert_eq!(names(&temp.join("Desktop")).len(), 1);
}

#[test]
fn unknown_keys_do_nothing_and_escape_leaves() {
    let temp = Temp::new("unknown");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    // 3 is no choice while nothing is installed.
    for keys in ["q9x3\u{1b}", "0", ""] {
        assert_eq!(app::run(&at(&game), &env(&temp, &package_v1(&temp).exe), &mut Script::new(keys)), 0);
    }
    assert_eq!(snapshot(&game), before);
}

#[test]
fn the_installed_copy_offers_no_install() {
    let temp = Temp::new("copy");
    let game = fake_game(&temp);
    let package = package_v1(&temp);
    assert_eq!(app::run(&at(&game), &env(&temp, &package.exe), &mut Script::new("1 0")), 0);
    let before = snapshot(&game);
    let mut ui = Script::new("10");
    assert_eq!(app::run(&MENU, &env(&temp, &game.join(setup::SETUP)), &mut ui), 0);
    ui.not_heard("1  ");
    ui.heard("3  Uninstall");
    ui.heard("4  Collect logs");
    assert_eq!(snapshot(&game), before);
}

// ---- finding the game

fn with_steam(temp: &Temp) -> (PathBuf, Env) {
    let game = fake_game(temp);
    let mut env = env(temp, &package_v1(temp).exe);
    env.steam_roots = vec![temp.join("SteamLibrary")];
    (game, env)
}

#[test]
fn the_game_found_through_steam_needs_no_window() {
    let temp = Temp::new("found");
    let (game, env) = with_steam(&temp);
    let mut ui = Script::new("0");
    assert_eq!(app::run(&MENU, &env, &mut ui), 0);
    ui.heard(&game.display().to_string());
    assert!(ui.offered.is_empty());
    assert_eq!(app::run(&Args { action: Action::Install, ..MENU }, &env, &mut Script::silent()), 0);
    assert!(game.join("hid.dll").exists());
}

#[test]
fn without_steam_the_folder_window_asks_until_the_folder_is_right() {
    let temp = Temp::new("window");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let wrong = temp.join("Desktop");
    let mut ui = Script::new("1 0");
    ui.folders = [Some(wrong.clone()), Some(game.clone())].into();
    assert_eq!(app::run(&MENU, &env, &mut ui), 0, "{}", ui.said);
    assert_eq!(ui.offered, [None, Some(wrong)]);
    ui.heard("no SonsOfTheForest.exe");
    assert!(game.join("hid.dll").exists());
}

#[test]
fn a_folder_inside_the_game_or_its_program_leads_to_the_game() {
    let temp = Temp::new("inside");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let slashes = PathBuf::from(game.display().to_string().replace('\\', "/") + "/");
    for dropped in [game.join("SonsOfTheForest.exe"), game.join("SonsOfTheForest_Data"), slashes] {
        let mut ui = Script::new("0");
        assert_eq!(app::run(&at(&dropped), &env, &mut ui), 0, "{}", ui.said);
        ui.heard(&format!("{}\n", game.display()));
    }
}

#[test]
fn cancelling_the_window_changes_nothing() {
    let temp = Temp::new("cancel");
    let env = env(&temp, &package_v1(&temp).exe);
    let mut ui = Script::new("");
    ui.folders = [None].into();
    assert_eq!(app::run(&MENU, &env, &mut ui), 1);
    ui.heard("No game folder was chosen");
}

#[test]
fn a_script_is_never_shown_a_window() {
    let temp = Temp::new("script");
    let env = env(&temp, &package_v1(&temp).exe);
    let mut ui = Script::silent();
    assert_eq!(app::run(&Args { action: Action::Install, ..MENU }, &env, &mut ui), 1);
    ui.heard("--game");
}

#[test]
fn another_folder_can_be_chosen_from_the_menu() {
    let temp = Temp::new("another");
    let (first, env) = with_steam(&temp);
    let second = temp.join("second");
    write(&second.join("SonsOfTheForest.exe"), "the game");
    // Whoever cancels the window reads so, presses a key and is back in the menu.
    let mut ui = Script::new("5 51 0");
    ui.folders = [None, Some(second.clone())].into();
    assert_eq!(app::run(&MENU, &env, &mut ui), 0, "{}", ui.said);
    assert_eq!(ui.offered, [Some(first.clone()), Some(first.clone())]);
    assert!(second.join("hid.dll").exists());
    assert!(!first.join("hid.dll").exists());
}

#[test]
fn help_names_every_switch() {
    let temp = Temp::new("help");
    let mut ui = Script::silent();
    assert_eq!(app::run(&Args { action: Action::Help, ..MENU }, &env(&temp, &temp.join("x.exe")), &mut ui), 0);
    for switch in ["--install", "--uninstall", "--collect-logs", "--game", "--quality", "--yes", "--help"] {
        ui.heard(switch);
    }
}

// ---- the log archive

/// The files of the only archive in `dir`, unpacked by the tar of Windows.
fn unpack(temp: &Temp, dir: &Path) -> BTreeMap<String, String> {
    let archives = names(dir);
    assert_eq!(archives.len(), 1, "{archives:?}");
    assert!(archives[0].starts_with("sotf-complete-logs-") && archives[0].ends_with(".zip"), "{archives:?}");
    let out = temp.join("unpacked");
    fs::create_dir_all(&out).unwrap();
    let tar = win32::system_dir().join("tar.exe");
    // tar.exe takes its arguments in the ANSI code page, so on an English Windows it
    // cannot open a path with Cyrillic letters. A relative name avoids the path.
    fs::copy(dir.join(&archives[0]), out.join("logs.zip")).unwrap();
    assert!(Command::new(tar).args(["-xf", "logs.zip"]).current_dir(&out).status().unwrap().success());
    fs::remove_file(out.join("logs.zip")).unwrap();
    snapshot(&out).into_iter().map(|(name, bytes)| (name, String::from_utf8(bytes).unwrap())).collect()
}

#[test]
fn the_archive_holds_what_a_report_needs_and_nobodys_name() {
    let temp = Temp::new("logs");
    let game = fake_game(&temp);
    let library = temp.join("SteamLibrary\\steamapps\\appmanifest_1326470.acf");
    write(&library, "\"AppState\"\n{\n\"buildid\" \"20260910\"\n\"LastOwner\" \"76561190000000001\"\n}\n");
    let user = std::env::var("USERNAME").unwrap();
    let env = env(&temp, &package_v1(&temp).exe);
    assert_eq!(app::run(&Args { action: Action::Install, ..at(&game) }, &env, &mut Script::silent()), 0);
    let private = format!("loaded C:\\Users\\{user}\\x.dll for {user}, 76561190000000001, me@example.com");
    write(&game.join("sotf-complete\\logs\\sotf-complete.log"), format!("tick 0.12 ms\r\n{private}\r\n"));
    write(&game.join("sotf-complete\\logs\\sotf-complete.prev.log"), "yesterday");
    write(&game.join("sotf-complete\\logs\\crash.dmp"), "memory may hold anything");
    fs::copy(win32::system_dir().join("version.dll"), game.join("dxgi.dll")).unwrap();
    write(&game.join("sotf-dlssg\\logs\\bridge.log"), "02:49:43.111 [1] INFO sotf-dlssg 0.1.0 (DLSS)\r\n02:49:43.112 [1] INFO other\r\n");
    write(&game.join("_RedLoader\\net6\\RedLoader.dll"), "red");
    write(&game.join("Mods\\SomeMod.dll"), "mod");

    let mut ui = Script::silent();
    assert_eq!(app::run(&Args { action: Action::CollectLogs, ..at(&game) }, &env, &mut ui), 0, "{}", ui.said);
    let desktop = temp.join("Desktop");
    ui.heard(&names(&desktop)[0]);
    let files = unpack(&temp, &desktop);
    assert_eq!(
        files.keys().map(String::as_str).collect::<Vec<_>>(),
        ["hardware.txt", "sotf-complete\\install-manifest.txt", "sotf-complete\\logs\\sotf-complete.log",
         "sotf-complete\\logs\\sotf-complete.prev.log", "sotf-complete\\sotf-complete.ini", "versions.txt"]
    );
    let log = &files["sotf-complete\\logs\\sotf-complete.log"];
    assert_eq!(log, "tick 0.12 ms\r\nloaded %USERPROFILE%\\x.dll for <user>, <id>, <e-mail>\r\n");
    let versions = &files["versions.txt"];
    for part in ["20260910", "GameAssembly.dll", "hid.dll", "sotf-dlssg 0.1.0", "RedLoader", "SomeMod.dll"] {
        assert!(versions.contains(part), "{part} in:\n{versions}");
    }
    for (name, text) in &files {
        for secret in [user.as_str(), "76561190000000001"] {
            assert!(!text.to_lowercase().contains(&secret.to_lowercase()), "{secret} in {name}:\n{text}");
        }
    }
}

#[test]
fn logs_can_be_collected_before_the_first_start() {
    let temp = Temp::new("no logs");
    let game = fake_game(&temp);
    let mut ui = Script::silent();
    let env = env(&temp, &package_v1(&temp).exe);
    assert_eq!(app::run(&Args { action: Action::CollectLogs, ..at(&game) }, &env, &mut ui), 0);
    ui.heard("no log of the mod");
    assert_eq!(unpack(&temp, &temp.join("Desktop")).into_keys().collect::<Vec<_>>(), ["hardware.txt", "versions.txt"]);
}

#[test]
fn the_archive_goes_beside_the_program_when_there_is_no_desktop() {
    let temp = Temp::new("no desktop");
    let game = fake_game(&temp);
    let mut env = env(&temp, &package_v1(&temp).exe);
    let beside = temp.join("beside");
    fs::create_dir_all(&beside).unwrap();
    env.archive_dirs = vec![temp.join("no such folder"), beside.clone()];
    assert_eq!(app::run(&Args { action: Action::CollectLogs, ..at(&game) }, &env, &mut Script::silent()), 0);
    assert_eq!(names(&beside).len(), 1);
}

#[test]
fn of_a_huge_log_the_beginning_and_the_end_are_taken() {
    let line = "0123456789abcde\n";
    let text = format!("first line\n{}last line\n", line.repeat(logs::LIMIT / line.len() + 10));
    let cut = logs::shorten(text.into_bytes());
    assert!(cut.len() < logs::LIMIT + 200);
    let cut = String::from_utf8(cut).unwrap();
    assert!(cut.starts_with("first line\n") && cut.ends_with("last line\n") && cut.contains("left out"));
    assert_eq!(logs::shorten(b"short".to_vec()), b"short");
}

#[test]
fn the_hardware_of_this_pc_is_described() {
    let text = logs::hardware();
    for part in ["Windows", "CPU: ", "memory: ", "graphics: "] {
        assert!(text.contains(part), "{part} in:\n{text}");
    }
}
