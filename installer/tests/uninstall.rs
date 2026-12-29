//! Uninstalling, in fake game folders.

mod support;

use std::fs;
use std::path::{Path, PathBuf};

use setup::app::{self, Env};
use setup::cli::{Action, Args};
use setup::manifest::Manifest;
use support::*;

fn args(action: Action, game: &Path) -> Args {
    Args { action, game: Some(game.to_path_buf()), quality: None, yes: true, offline: false, updating: false }
}

/// Installs, lets the "game" write its log, and returns the surroundings.
fn installed(temp: &Temp, game: &Path) -> Env {
    let env = env(temp, &package_v1(temp).exe);
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(Action::Install, game), &env, &mut ui), 0, "{}", ui.said);
    write(&within(&game, "sotf-complete\\logs\\sotf-complete.log"), "a log line");
    write(&within(&game, "sotf-complete\\sotf-complete.log"), "a log line");
    env
}

fn uninstall(env: &Env, game: &Path, keys: &str) -> (i32, Script) {
    let mut ui = Script::new(keys);
    let code = app::run(&Args { yes: false, ..args(Action::Uninstall, game) }, env, &mut ui);
    (code, ui)
}

/// Another program holds the file and lets others read it only. Linux has no such thing.
#[cfg(windows)]
fn hold(path: &Path) -> fs::File {
    use std::os::windows::fs::OpenOptionsExt;
    fs::OpenOptions::new().read(true).share_mode(1).open(path).unwrap()
}

/// What an uninstall names: the paths as this system writes them.
#[track_caller]
fn heard_path(ui: &Script, path: &str) {
    ui.heard(&setup::paths::local(path));
}

#[test]
fn the_game_folder_is_as_it_was_before() {
    let temp = Temp::new("whole");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    let env = installed(&temp, &game);
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 0, "{}", ui.said);
    assert_eq!(snapshot(&game), before);
    assert!(!game.join("sotf-complete").exists());
    ui.heard("Keep your settings");
    ui.heard("Removed");
}

#[test]
fn settings_and_logs_stay_unless_the_user_says_otherwise() {
    for keys in ["y", "\r", ""] {
        let temp = Temp::new("keep");
        let game = fake_game(&temp);
        let env = installed(&temp, &game);
        fs::write(within(&game, setup::INI), "[general]\r\nquality=high\r\n").unwrap();
        let (code, _) = uninstall(&env, &game, keys);
        assert_eq!(code, 0);
        assert_eq!(names(&game.join("sotf-complete")), ["logs\\sotf-complete.log", "sotf-complete.ini", "sotf-complete.log"]);
        assert!(!game.join("hid.dll").exists());
    }
}

#[test]
fn the_switch_yes_keeps_the_settings() {
    let temp = Temp::new("switch");
    let game = fake_game(&temp);
    let env = installed(&temp, &game);
    assert_eq!(app::run(&args(Action::Uninstall, &game), &env, &mut Script::silent()), 0);
    assert!(within(&game, setup::INI).exists());
    assert!(!game.join("hid.dll").exists());
}

#[test]
fn settings_that_were_kept_are_used_by_the_next_install() {
    let temp = Temp::new("again");
    let game = fake_game(&temp);
    let env = installed(&temp, &game);
    let mine = "[general]\r\nquality=high\r\nlog_level=warn\r\n";
    fs::write(within(&game, setup::INI), mine).unwrap();
    assert_eq!(uninstall(&env, &game, "y").0, 0);
    assert_eq!(app::run(&args(Action::Install, &game), &env, &mut Script::silent()), 0);
    assert_eq!(read(&within(&game, setup::INI)), mine);
}

#[test]
fn a_file_the_user_changed_stays() {
    let temp = Temp::new("changed");
    let game = fake_game(&temp);
    let env = installed(&temp, &game);
    fs::write(within(&game, "sotf-complete\\texts\\ru.txt"), "my text").unwrap();
    write(&within(&game, "sotf-complete\\mine.txt"), "not from the installer");
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 0);
    assert_eq!(names(&game.join("sotf-complete")), ["mine.txt", "texts\\ru.txt"]);
    heard_path(&ui, "sotf-complete\\texts\\ru.txt");
    heard_path(&ui, "sotf-complete\\mine.txt");
}

#[test]
fn without_the_settings_the_hints_go_too_and_the_players_flight_points_are_named() {
    let temp = Temp::new("points");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    let env = installed(&temp, &game);
    write(&within(&game, "sotf-complete\\hints_seen.txt"), "energy\r\n");
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 0, "{}", ui.said);
    assert_eq!(snapshot(&game), before);
    assert!(!game.join("sotf-complete").exists());

    installed(&temp, &game);
    write(&within(&game, "sotf-complete\\hints_seen.txt"), "energy\r\n");
    write(&within(&game, "sotf-complete\\camera.txt"), "1 2 3");
    let own = within(&game, setup::SETUP);
    #[cfg(windows)]
    let _running = hold(&own);
    let mut ui = Script::new("n");
    assert_eq!(app::run(&Args { yes: false, ..args(Action::Uninstall, &game) }, &support::env(&temp, &own), &mut ui), 0);
    let left: &[&str] = if cfg!(windows) { &["camera.txt", setup::PROGRAM] } else { &["camera.txt"] };
    assert_eq!(names(&game.join("sotf-complete")), left);
    heard_path(&ui, "\n  sotf-complete\\camera.txt");
    // Whoever follows the advice at the end must not lose them.
    ui.not_heard("Only this program is left");
    ui.not_heard("delete the folder");
}

#[test]
fn kept_settings_include_the_hints_and_the_flight_points() {
    let temp = Temp::new("kept hints");
    let game = fake_game(&temp);
    let env = installed(&temp, &game);
    fs::remove_file(within(&game, setup::INI)).unwrap();
    fs::remove_dir_all(within(&game, "sotf-complete\\logs")).unwrap();
    fs::remove_file(within(&game, "sotf-complete\\sotf-complete.log")).unwrap();
    write(&within(&game, "sotf-complete\\hints_seen.txt"), "energy\r\n");
    let (code, ui) = uninstall(&env, &game, "y");
    assert_eq!(code, 0);
    ui.heard("Keep your settings");
    assert_eq!(names(&game.join("sotf-complete")), ["hints_seen.txt"]);
}

fn with_backup(temp: &Temp) -> (PathBuf, Env, Vec<u8>) {
    let game = fake_game(temp);
    let foreign = dll("another mod", HID_IMPORTS, &[]);
    fs::write(game.join("hid.dll"), &foreign).unwrap();
    let env = installed(temp, &game);
    (game, env, foreign)
}

#[test]
fn the_other_programs_hid_dll_comes_back() {
    let temp = Temp::new("backup");
    let (game, _, foreign) = with_backup(&temp);
    // An update in between does not forget it.
    let env = env(&temp, &package_v2(&temp).exe);
    assert_eq!(app::run(&args(Action::Install, &game), &env, &mut Script::silent()), 0);
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 0, "{}", ui.said);
    assert_eq!(fs::read(game.join("hid.dll")).unwrap(), foreign);
    assert!(!game.join("sotf-complete").exists());
    ui.heard("put back");
}

#[test]
fn a_hid_dll_of_ours_that_was_updated_by_hand_goes_as_well() {
    let temp = Temp::new("by hand");
    let (game, env, foreign) = with_backup(&temp);
    // docs/INSTALL.md: to update by hand, copy the new files over the old ones.
    fs::write(game.join("hid.dll"), our_dll("v2")).unwrap();
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 0, "{}", ui.said);
    assert_eq!(fs::read(game.join("hid.dll")).unwrap(), foreign);
    assert!(!game.join("sotf-complete").exists());
    ui.heard("put back");
    ui.not_heard("were changed");
}

#[test]
fn a_hid_dll_that_replaced_ours_is_not_touched() {
    let temp = Temp::new("replaced");
    let (game, env, foreign) = with_backup(&temp);
    let old = Manifest::load(&game).unwrap().unwrap();
    let backup = old.backups[0].path.clone();
    fs::write(game.join("hid.dll"), "a third program").unwrap();
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 1, "hid.dll is still there");
    assert_eq!(read(&game.join("hid.dll")), "a third program");
    assert_eq!(fs::read(within(&game, &backup)).unwrap(), foreign, "the only copy is never deleted");
    heard_path(&ui, &backup);
    ui.heard("hid.dll");
    ui.not_heard("Removed.");
    ui.not_heard("already runs without the mod");
    let record = Manifest::load(&game).unwrap().expect("the record stays");
    assert_eq!(record.hash_of("hid.dll"), old.hash_of("hid.dll"));
    assert_eq!(record.backups, old.backups);

    // Without the third program the next try finishes.
    fs::remove_file(game.join("hid.dll")).unwrap();
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 0, "{}", ui.said);
    assert_eq!(fs::read(game.join("hid.dll")).unwrap(), foreign);
    assert!(!game.join("sotf-complete").exists());
}

#[test]
fn a_backup_that_changed_is_not_put_back() {
    let temp = Temp::new("backup changed");
    let (game, env, _) = with_backup(&temp);
    let backup = Manifest::load(&game).unwrap().unwrap().backups[0].path.clone();
    fs::write(within(&game, &backup), "tampered with").unwrap();
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 0);
    assert!(!game.join("hid.dll").exists());
    assert!(within(&game, &backup).exists());
    heard_path(&ui, &backup);
}

#[test]
fn started_from_the_game_folder_it_knows_the_game_and_leaves_only_itself() {
    let temp = Temp::new("own copy");
    let game = fake_game(&temp);
    installed(&temp, &game);
    let own = within(&game, setup::SETUP);
    // On Windows a running program cannot be deleted.
    #[cfg(windows)]
    let _running = hold(&own);
    let mut ui = Script::new("n");
    let args = Args { action: Action::Uninstall, game: None, quality: None, yes: false, offline: false, updating: false };
    assert_eq!(app::run(&args, &env(&temp, &own), &mut ui), 0, "{}", ui.said);
    assert!(!game.join("hid.dll").exists());
    if cfg!(windows) {
        assert_eq!(names(&game.join("sotf-complete")), [setup::PROGRAM]);
        ui.heard("delete the folder");
    } else {
        assert!(!game.join("sotf-complete").exists());
        ui.not_heard("delete the folder");
    }
}

#[test]
fn without_an_install_there_is_nothing_to_remove() {
    let temp = Temp::new("nothing");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let (code, ui) = uninstall(&env, &game, "");
    assert_eq!(code, 1);
    ui.heard("not installed");

    // Copied by hand: say what to delete, and touch nothing.
    write(&game.join("hid.dll"), our_dll("v1"));
    let before = snapshot(&game);
    let (code, ui) = uninstall(&env, &game, "");
    assert_eq!(code, 1);
    ui.heard("by hand");
    assert_eq!(snapshot(&game), before);
}

#[test]
fn a_manifest_that_names_the_games_files_is_not_followed() {
    let temp = Temp::new("evil");
    let game = fake_game(&temp);
    let env = installed(&temp, &game);
    let hash = os::sha256(&fs::read(game.join("GameAssembly.dll")).unwrap());
    let text = format!("{}file={hash} sotf-complete\\..\\GameAssembly.dll\r\n", read(&within(&game, setup::MANIFEST)));
    fs::write(within(&game, setup::MANIFEST), text).unwrap();
    let before = snapshot(&game);
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 1);
    ui.heard("install-manifest.txt");
    assert_eq!(snapshot(&game), before);
}

#[test]
fn nothing_happens_while_the_game_runs_or_holds_the_dll() {
    let temp = Temp::new("busy");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let before = snapshot(&game);
    #[cfg(windows)]
    {
        let _held = hold(&game.join("hid.dll"));
        let (code, ui) = uninstall(&env, &game, "n");
        assert_eq!(code, 1);
        ui.heard("hid.dll");
        ui.heard("Nothing was changed");
    }
    assert_eq!(snapshot(&game), before);
    env.game_running = Box::new(|| true);
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 1);
    ui.heard("Close the game first");
    assert_eq!(snapshot(&game), before);
}

#[cfg(windows)]
#[test]
fn what_could_not_be_removed_can_be_removed_later() {
    let temp = Temp::new("later");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    let env = installed(&temp, &game);
    {
        let _held = hold(&within(&game, "sotf-complete\\old.txt"));
        let (code, ui) = uninstall(&env, &game, "n");
        assert_eq!(code, 1);
        ui.heard("sotf-complete\\old.txt");
        assert!(!game.join("hid.dll").exists(), "the game already runs without the mod");
    }
    let (code, ui) = uninstall(&env, &game, "n");
    assert_eq!(code, 0, "{}", ui.said);
    assert_eq!(snapshot(&game), before);
}

#[test]
fn a_protected_folder_is_handed_to_a_run_with_administrator_rights() {
    let temp = Temp::new("protected");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let calls = record_elevation(&mut env, 0);
    let (code, ui) = uninstall(&env, &game, "");
    assert_eq!(code, 0);
    ui.not_heard("write-protected");
    let passed = setup::cli::parse(calls.lock().unwrap().iter().cloned()).unwrap();
    assert_eq!(passed, Args { action: Action::Uninstall, game: Some(game.clone()), quality: None, yes: false, offline: false, updating: false });
}
