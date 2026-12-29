//! Installing and updating, in fake game folders.

mod support;

use std::fs;
use std::io;
use std::path::Path;

use setup::app::{self, Env};
use setup::cli::{Action, Args};
use setup::ini::{self, Quality};
use setup::install::{Request, Stop};
use setup::manifest::Manifest;
use setup::ui::Lang;
use support::*;

fn args(game: &Path) -> Args {
    Args { action: Action::Install, game: Some(game.to_path_buf()), quality: None, yes: false, offline: false, updating: false }
}

fn install(env: &Env, game: &Path) -> Script {
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(game), env, &mut ui), 0, "{}", ui.said);
    ui
}

#[test]
fn a_first_install_adds_the_mod_and_nothing_else() {
    let temp = Temp::new("first");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    let package = package_v1(&temp);
    let ui = install(&env(&temp, &package.exe), &game);

    let mut after = snapshot(&game);
    assert_eq!(after["hid.dll"], our_dll("v1"));
    assert_eq!(after["sotf-complete\\sotf-complete.ini"], DEFAULT_INI.as_bytes());
    assert_eq!(after[setup::SETUP], fs::read(&package.exe).unwrap());
    let manifest = Manifest::load(&game).unwrap().unwrap();
    assert_eq!(manifest.version, setup::VERSION);
    assert!(manifest.backups.is_empty());
    // Every added file but the manifest itself is in the manifest, with its hash.
    after.remove("sotf-complete\\install-manifest.txt").unwrap();
    let added: Vec<_> = after.iter().filter(|(name, _)| !before.contains_key(*name)).collect();
    assert_eq!(added.len(), 5);
    assert_eq!(manifest.files.len(), 5);
    for (name, bytes) in added {
        assert_eq!(manifest.hash_of(name), Some(os::sha256(bytes).as_str()), "{name}");
    }
    for (name, bytes) in &before {
        assert_eq!(&after[name], bytes, "{name} of the game changed");
    }
    ui.heard("Installed");
    ui.heard(setup::PROGRAM);
}

#[test]
fn the_chosen_quality_is_there_at_the_first_start() {
    let temp = Temp::new("quality");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let mut chosen = args(&game);
    chosen.quality = Some(Quality::Low);
    assert_eq!(app::run(&chosen, &env, &mut Script::silent()), 0);
    let text = fs::read(within(&game, setup::INI)).unwrap();
    assert_eq!(ini::get(&text, "general", "quality").as_deref(), Some("low"));
    assert_eq!(ini::get(&text, "general", "log_level").as_deref(), Some("info"));
}

#[test]
fn an_update_keeps_the_settings_and_adds_new_options() {
    let temp = Temp::new("update");
    let game = fake_game(&temp);
    install(&env(&temp, &package_v1(&temp).exe), &game);
    let mine = "; моя заметка\r\n[general]\r\nquality=high\r\nlog_level=debug\r\n";
    fs::write(within(&game, setup::INI), mine).unwrap();

    let ui = install(&env(&temp, &package_v2(&temp).exe), &game);
    let text = read(&within(&game, setup::INI));
    assert!(text.starts_with(mine), "{text}");
    assert!(text.contains("; new in version 2\r\nlanguage=auto"), "{text}");
    assert!(text.contains("[sound]\r\n; rain on the roof\r\nroof_rain=1"), "{text}");
    ui.heard("language, roof_rain");

    assert_eq!(fs::read(game.join("hid.dll")).unwrap(), our_dll("v2"));
    assert!(!within(&game, "sotf-complete\\old.txt").exists(), "a file only the old version had is gone");
    assert_eq!(Manifest::load(&game).unwrap().unwrap().files.len(), 4);
}

#[test]
fn an_update_changes_the_quality_only_when_asked_to() {
    let temp = Temp::new("update quality");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let quality = || ini::get(&fs::read(within(&game, setup::INI)).unwrap(), "general", "quality").unwrap();
    let mut chosen = args(&game);
    chosen.quality = Some(Quality::High);
    assert_eq!(app::run(&chosen, &env, &mut Script::silent()), 0);
    install(&env, &game);
    assert_eq!(quality(), "high");
    chosen.quality = Some(Quality::Medium);
    assert_eq!(app::run(&chosen, &env, &mut Script::silent()), 0);
    assert_eq!(quality(), "medium");
}

#[test]
fn an_update_leaves_a_dropped_file_that_the_user_changed() {
    let temp = Temp::new("dropped");
    let game = fake_game(&temp);
    install(&env(&temp, &package_v1(&temp).exe), &game);
    fs::write(within(&game, "sotf-complete\\old.txt"), "my own text").unwrap();
    install(&env(&temp, &package_v2(&temp).exe), &game);
    assert_eq!(read(&within(&game, "sotf-complete\\old.txt")), "my own text");
}

#[test]
fn nothing_happens_while_the_game_runs() {
    let temp = Temp::new("running");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    let mut env = env(&temp, &package_v1(&temp).exe);
    env.game_running = Box::new(|| true);
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(&game), &env, &mut ui), 1);
    ui.heard("Close the game first");
    assert_eq!(snapshot(&game), before);
}

#[test]
fn folders_that_are_not_the_games_are_refused() {
    let temp = Temp::new("wrong folder");
    let env = env(&temp, &package_v1(&temp).exe);
    let server = temp.join("server");
    write(&server.join("SonsOfTheForestDS.exe"), "server");
    write(&server.join("SonsOfTheForest.exe"), "x");
    let empty = temp.join("empty");
    fs::create_dir_all(&empty).unwrap();
    for (dir, said) in [(&server, "dedicated server"), (&empty, "no SonsOfTheForest.exe"), (&temp.join("nowhere"), "no such folder")] {
        let mut ui = Script::silent();
        assert_eq!(app::run(&args(dir), &env, &mut ui), 1);
        ui.heard(said);
    }
    assert_eq!(names(&server), ["SonsOfTheForest.exe", "SonsOfTheForestDS.exe"]);
    assert!(names(&empty).is_empty());
}

// ---- another program's hid.dll

fn with_foreign_hid(temp: &Temp) -> (std::path::PathBuf, Vec<u8>) {
    let game = fake_game(temp);
    // It carries a version resource that names its product.
    let foreign = windows_hid();
    fs::write(game.join("hid.dll"), &foreign).unwrap();
    (game, foreign)
}

#[test]
fn a_foreign_hid_dll_stays_when_the_user_says_no_or_nobody_answers() {
    let temp = Temp::new("foreign no");
    let (game, _) = with_foreign_hid(&temp);
    let before = snapshot(&game);
    let env = env(&temp, &package_v1(&temp).exe);
    for keys in ["n", "\r", "xn", ""] {
        let mut ui = Script::new(keys);
        assert_eq!(app::run(&args(&game), &env, &mut ui), 1, "{keys:?}");
        ui.heard("hid.dll of another program");
        ui.heard("Windows");
        ui.heard("Nothing was changed");
        assert_eq!(snapshot(&game), before);
    }
}

#[test]
fn a_foreign_hid_dll_is_moved_aside_after_a_yes() {
    let temp = Temp::new("foreign yes");
    let (game, foreign) = with_foreign_hid(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    let mut ui = Script::new("y");
    assert_eq!(app::run(&args(&game), &env, &mut ui), 0, "{}", ui.said);
    let backups = Manifest::load(&game).unwrap().unwrap().backups;
    assert_eq!(backups.len(), 1);
    assert_eq!(fs::read(within(&game, &backups[0].path)).unwrap(), foreign);
    assert_eq!(fs::read(game.join("hid.dll")).unwrap(), our_dll("v1"));
    ui.heard(&setup::paths::local(&backups[0].path));
    // The next update asks nothing and keeps the record.
    let ui = install(&env, &game);
    ui.not_heard("another program");
    assert_eq!(Manifest::load(&game).unwrap().unwrap().backups, backups);
}

#[test]
fn copying_itself_refuses_a_foreign_hid_dll_that_nobody_agreed_to() {
    let temp = Temp::new("foreign guard");
    let (game, _) = with_foreign_hid(&temp);
    let before = snapshot(&game);
    let package = package_v1(&temp);
    let files = setup::package::open(&package.dir).unwrap().unwrap();
    let request = Request { game: &game, package: &files, exe: &package.exe, quality: None, replace_foreign: false };
    assert!(matches!(setup::install::install(&request), Err(Stop::Foreign)));
    assert_eq!(snapshot(&game), before);
}

#[test]
fn the_switch_yes_answers_the_question() {
    let temp = Temp::new("foreign switch");
    let (game, _) = with_foreign_hid(&temp);
    let mut yes = args(&game);
    yes.yes = true;
    assert_eq!(app::run(&yes, &env(&temp, &package_v1(&temp).exe), &mut Script::silent()), 0);
    assert_eq!(Manifest::load(&game).unwrap().unwrap().backups.len(), 1);
}

#[test]
fn a_hid_dll_that_replaced_ours_later_counts_as_foreign() {
    let temp = Temp::new("replaced");
    let (game, first) = with_foreign_hid(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    assert_eq!(app::run(&args(&game), &env, &mut Script::new("y")), 0);
    let second = dll("another mod", HID_IMPORTS, &[]);
    fs::write(game.join("hid.dll"), &second).unwrap();
    assert_eq!(app::run(&args(&game), &env, &mut Script::new("n")), 1);
    assert_eq!(fs::read(game.join("hid.dll")).unwrap(), second);
    assert_eq!(app::run(&args(&game), &env, &mut Script::new("y")), 0);
    let backups = Manifest::load(&game).unwrap().unwrap().backups;
    let kept: Vec<_> = backups.iter().map(|b| fs::read(within(&game, &b.path)).unwrap()).collect();
    assert_eq!(kept, [first, second]);
}

#[test]
fn a_copy_installed_by_hand_is_updated_without_a_question() {
    let temp = Temp::new("by hand");
    let game = fake_game(&temp);
    write(&game.join("hid.dll"), our_dll("v0"));
    write(&within(&game, setup::INI), "[general]\r\nquality=low\r\n");
    let ui = install(&env(&temp, &package_v1(&temp).exe), &game);
    ui.not_heard("another program");
    assert!(read(&within(&game, setup::INI)).starts_with("[general]\r\nquality=low\r\n"));
    assert!(Manifest::load(&game).unwrap().unwrap().backups.is_empty());
}

#[test]
fn a_damaged_manifest_does_not_block_an_install() {
    let temp = Temp::new("damaged manifest");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    install(&env, &game);
    fs::write(within(&game, setup::MANIFEST), "?").unwrap();
    install(&env, &game);
    assert_eq!(Manifest::load(&game).unwrap().unwrap().files.len(), 5);
}

// ---- things that go wrong

/// Another program holds the file and lets others read it only. Linux has no such thing.
#[cfg(windows)]
fn hold(path: &Path) -> fs::File {
    use std::os::windows::fs::OpenOptionsExt;
    fs::OpenOptions::new().read(true).share_mode(1).open(path).unwrap()
}

#[cfg(windows)]
#[test]
fn a_failure_half_way_puts_everything_back() {
    let temp = Temp::new("rollback");
    let game = fake_game(&temp);
    install(&env(&temp, &package_v1(&temp).exe), &game);
    let before = snapshot(&game);
    let package = package_v2(&temp);
    for locked in ["hid.dll", "sotf-complete\\texts\\ru.txt", "sotf-complete\\install-manifest.txt"] {
        let hold = hold(&game.join(locked));
        let mut ui = Script::silent();
        assert_eq!(app::run(&args(&game), &env(&temp, &package.exe), &mut ui), 1, "{locked}");
        ui.heard(locked);
        ui.heard("as it was before");
        drop(hold);
        assert_eq!(snapshot(&game), before, "{locked}");
    }
    install(&env(&temp, &package.exe), &game);
}

#[cfg(windows)]
#[test]
fn a_failed_first_install_leaves_no_folder_behind() {
    let temp = Temp::new("rollback first");
    let (game, _) = with_foreign_hid(&temp);
    let before = snapshot(&game);
    let hold = hold(&game.join("hid.dll"));
    let mut ui = Script::new("y");
    assert_eq!(app::run(&args(&game), &env(&temp, &package_v1(&temp).exe), &mut ui), 1);
    drop(hold);
    assert_eq!(snapshot(&game), before);
    assert!(!game.join("sotf-complete").exists());
}

#[test]
fn a_damaged_package_changes_nothing() {
    let temp = Temp::new("damaged package");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    let package = package_v1(&temp);
    fs::remove_file(within(&package.dir, "files\\hid.dll")).unwrap();
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(&game), &env(&temp, &package.exe), &mut ui), 1);
    ui.heard("hid.dll");
    ui.heard("antivirus");
    assert_eq!(snapshot(&game), before);
}

#[test]
fn the_program_alone_asks_to_unpack_the_whole_zip() {
    let temp = Temp::new("alone");
    let game = fake_game(&temp);
    let exe = temp.join("Temp1_sotf-complete.zip").join(setup::PROGRAM);
    write(&exe, "setup");
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(&game), &env(&temp, &exe), &mut ui), 1);
    ui.heard("Unpack the whole zip");
}

#[test]
fn a_game_that_needs_more_than_our_hid_dll_offers_is_left_alone() {
    let temp = Temp::new("newer game");
    let game = fake_game(&temp);
    let unity = dll("Unity", &[], &[("hid.dll", &["HidD_GetHidGuid", "HidD_NewFunction"])]);
    fs::write(game.join("UnityPlayer.dll"), unity).unwrap();
    let before = snapshot(&game);
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(&game), &env(&temp, &package_v1(&temp).exe), &mut ui), 1);
    ui.heard("HidD_NewFunction");
    assert_eq!(snapshot(&game), before);
}

#[test]
fn a_package_unpacked_into_the_mods_own_folder_still_installs() {
    let temp = Temp::new("inside");
    let game = fake_game(&temp);
    let package = package_v1(&temp);
    let inside = game.join("sotf-complete");
    fs::rename(&package.dir, &inside).unwrap();
    let exe = inside.join(setup::PROGRAM);
    // A running program cannot be replaced.
    #[cfg(windows)]
    let _running = hold(&exe);
    install(&env(&temp, &exe), &game);
    assert_eq!(fs::read(game.join("hid.dll")).unwrap(), our_dll("v1"));
}

// ---- neighbours, administrator rights, language

#[test]
fn other_mods_are_named_in_one_line_and_left_alone() {
    let temp = Temp::new("neighbours");
    let game = fake_game(&temp);
    write(&game.join("dxgi.dll"), "sotf-dlssg");
    write(&within(&game, "sotf-dlssg\\sotf-dlssg.ini"), "x");
    write(&game.join("version.dll"), "red");
    write(&within(&game, "_RedLoader\\net6\\RedLoader.dll"), "red");
    write(&game.join("winhttp.dll"), "bep");
    write(&within(&game, "BepInEx\\core\\x.dll"), "bep");
    let before = snapshot(&game);
    let ui = install(&env(&temp, &package_v1(&temp).exe), &game);
    let line = ui.said.lines().find(|l| l.contains("sotf-dlssg (dxgi.dll)")).expect("one line about the neighbours");
    assert!(line.contains("RedLoader (version.dll)") && line.contains("BepInEx (winhttp.dll)"), "{line}");
    let after = snapshot(&game);
    assert!(before.iter().all(|(name, bytes)| after[name] == *bytes));
}

#[test]
fn a_folder_without_neighbours_gets_no_line_about_them() {
    let temp = Temp::new("no neighbours");
    let game = fake_game(&temp);
    let ui = install(&env(&temp, &package_v1(&temp).exe), &game);
    ui.not_heard("RedLoader");
}

#[test]
fn a_protected_folder_is_handed_to_a_run_with_administrator_rights() {
    let temp = Temp::new("protected");
    let (game, _) = with_foreign_hid(&temp);
    let before = snapshot(&game);
    let mut env = env(&temp, &package_v1(&temp).exe);
    let calls = record_elevation(&mut env, 0);
    let mut chosen = args(&game);
    chosen.quality = Some(Quality::High);
    // The question about the foreign hid.dll comes first, in this window.
    let mut ui = Script::new("y");
    assert_eq!(app::run(&chosen, &env, &mut ui), 0, "{}", ui.said);
    let passed = setup::cli::parse(calls.lock().unwrap().iter().cloned()).unwrap();
    assert_eq!(passed, Args { action: Action::Install, game: Some(game.clone()), quality: Some(Quality::High), yes: true, offline: false, updating: false });
    assert_eq!(snapshot(&game), before, "this run itself changes nothing");
    ui.heard("administrator");
    // The game runs without those rights, so its settings page cannot write there.
    ui.heard("write-protected");
    ui.heard(&setup::paths::local(setup::INI));
}

#[test]
fn a_run_with_administrator_rights_warns_that_the_game_may_not_save_settings() {
    let temp = Temp::new("as administrator");
    let game = fake_game(&temp);
    let mut env = env(&temp, &package_v1(&temp).exe);
    install(&env, &game).not_heard("write-protected");
    env.elevated = true;
    install(&env, &game).heard("write-protected");
}

#[test]
fn a_second_window_that_failed_promises_nothing_about_settings() {
    let temp = Temp::new("second failed");
    let game = fake_game(&temp);
    let mut env = env(&temp, &package_v1(&temp).exe);
    record_elevation(&mut env, 1);
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(&game), &env, &mut ui), 1);
    ui.not_heard("write-protected");
}

#[test]
fn declining_administrator_rights_changes_nothing() {
    let temp = Temp::new("declined");
    let game = fake_game(&temp);
    let mut env = env(&temp, &package_v1(&temp).exe);
    env.writable = Box::new(|_| Ok(false));
    env.elevate = Box::new(|_| Err(io::Error::from_raw_os_error(1223)));
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(&game), &env, &mut ui), 1);
    ui.heard("Nothing was changed");

    // With administrator rights already, asking again would go round in circles.
    env.elevated = true;
    env.elevate = Box::new(|_| panic!("asked again"));
    let mut ui = Script::silent();
    assert_eq!(app::run(&args(&game), &env, &mut ui), 1);
    ui.heard("not even an administrator");
}

#[test]
fn it_speaks_russian() {
    let temp = Temp::new("russian");
    let (game, _) = with_foreign_hid(&temp);
    let mut ui = Script::new("д");
    ui.lang = Lang::Ru;
    assert_eq!(app::run(&args(&game), &env(&temp, &package_v1(&temp).exe), &mut ui), 0);
    ui.heard("hid.dll другой программы");
    ui.heard("Установлено");
}
