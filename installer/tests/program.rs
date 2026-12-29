//! The real program, started as a script would start it. It only ever gets fake
//! game folders, and it refuses to work while the real game runs.

mod support;

use std::fs;
use std::io::Write;
use std::path::Path;
use std::process::{Command, Output, Stdio};

#[cfg(windows)]
use setup::pe;
use support::*;

const EXE: &str = env!("CARGO_BIN_EXE_sotf-complete-setup");

fn run(exe: &Path, args: &[&str], input: &str) -> Output {
    assert!(!os::process_running(setup::GAME_EXE), "close the game first: the program refuses to work while it runs");
    let mut child = Command::new(exe)
        .args(args)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .unwrap();
    child.stdin.take().unwrap().write_all(input.as_bytes()).unwrap();
    child.wait_with_output().unwrap()
}

#[track_caller]
fn code(output: &Output, expected: i32) {
    assert_eq!(output.status.code(), Some(expected), "{}{}", String::from_utf8_lossy(&output.stdout), String::from_utf8_lossy(&output.stderr));
}

#[test]
fn it_installs_and_the_installed_copy_uninstalls() {
    let temp = Temp::new("program");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    let package = package_v1(&temp);
    fs::copy(EXE, &package.exe).unwrap();
    let folder = game.display().to_string();
    code(&run(&package.exe, &["--install", "--game", &folder, "--quality", "high"], ""), 0);
    assert_eq!(fs::read(game.join("hid.dll")).unwrap(), our_dll("v1"));
    assert!(read(&within(&game, setup::INI)).contains("quality=high"));

    // "n": do not keep the settings.
    code(&run(&within(&game, setup::SETUP), &["--uninstall"], "n\n"), 0);
    if cfg!(windows) {
        fs::remove_file(within(&game, setup::SETUP)).unwrap();
        fs::remove_dir(game.join("sotf-complete")).unwrap();
    }
    assert!(!game.join("sotf-complete").exists());
    assert_eq!(snapshot(&game), before);
}

/// The installed program fetches a newer version, whose own program then puts itself
/// in its place, while the old one still waits for it.
#[test]
fn a_running_installed_copy_is_replaced() {
    let temp = Temp::new("replaced");
    let game = fake_game(&temp);
    let folder = game.display().to_string();
    let old = package_v1(&temp);
    fs::copy(EXE, &old.exe).unwrap();
    code(&run(&old.exe, &["--install", "--game", &folder], ""), 0);
    let new = package_v2(&temp);
    let bytes = [fs::read(EXE).unwrap(), b"a later version".to_vec()].concat();
    fs::write(&new.exe, &bytes).unwrap();
    os::make_executable(&new.exe);

    let installed = within(&game, setup::SETUP);
    let mut running = Command::new(&installed).arg("--offline").stdin(Stdio::piped()).stdout(Stdio::null()).spawn().unwrap();
    std::thread::sleep(std::time::Duration::from_millis(300));
    code(&run(&new.exe, &["--install", "--updating", "--game", &folder], ""), 0);
    assert!(running.try_wait().unwrap().is_none(), "it was to run meanwhile");
    assert_eq!(fs::read(&installed).unwrap(), bytes);
    assert_eq!(within(&game, setup::SETUP_OLD).exists(), cfg!(windows));
    drop(running.stdin.take());
    running.wait().unwrap();
    // The next start finds what was left, and an uninstall leaves nothing.
    code(&run(&new.exe, &["--uninstall", "--game", &folder], "n\n"), 0);
    assert!(!game.join("sotf-complete").exists(), "{:?}", names(&game.join("sotf-complete")));
}

/// When the rest of the update fails, the running copy has its name back.
#[cfg(windows)]
#[test]
fn a_running_copy_gets_its_name_back_when_the_install_fails() {
    let temp = Temp::new("name back");
    let game = fake_game(&temp);
    let folder = game.display().to_string();
    let old = package_v1(&temp);
    fs::copy(EXE, &old.exe).unwrap();
    code(&run(&old.exe, &["--install", "--game", &folder], ""), 0);
    let before = snapshot(&game);
    let new = package_v2(&temp);
    fs::write(&new.exe, [fs::read(EXE).unwrap(), b"a later version".to_vec()].concat()).unwrap();

    let mut running = Command::new(within(&game, setup::SETUP)).arg("--offline").stdin(Stdio::piped()).stdout(Stdio::null()).spawn().unwrap();
    std::thread::sleep(std::time::Duration::from_millis(300));
    // hid.dll comes last, and somebody holds it open.
    let held = fs::File::open(game.join("hid.dll")).unwrap();
    let mut permissions = held.metadata().unwrap().permissions();
    permissions.set_readonly(true);
    fs::set_permissions(game.join("hid.dll"), permissions.clone()).unwrap();
    code(&run(&new.exe, &["--install", "--updating", "--game", &folder], ""), 1);
    #[allow(clippy::permissions_set_readonly_false)]
    permissions.set_readonly(false);
    fs::set_permissions(game.join("hid.dll"), permissions).unwrap();
    drop(running.stdin.take());
    running.wait().unwrap();
    assert_eq!(snapshot(&game), before);
}

/// Nexus Mods takes no program that goes online to update itself.
#[cfg(windows)]
#[test]
fn only_the_build_with_the_update_can_go_online() {
    let bytes = fs::read(EXE).unwrap();
    let online = !pe::imports_from(&bytes, "WINHTTP.dll").unwrap().is_empty();
    assert_eq!(online, cfg!(feature = "update"));
}

/// PowerShell 5.1 with a UTF-8 console puts a byte order mark before what it pipes.
#[test]
fn an_answer_after_a_byte_order_mark_counts() {
    let temp = Temp::new("bom");
    let game = fake_game(&temp);
    let before = snapshot(&game);
    let package = package_v1(&temp);
    fs::copy(EXE, &package.exe).unwrap();
    let folder = game.display().to_string();
    code(&run(&package.exe, &["--install", "--game", &folder], ""), 0);
    code(&run(&package.exe, &["--uninstall", "--game", &folder], "\u{feff}n\r\n"), 0);
    assert_eq!(snapshot(&game), before);
}

#[test]
fn a_menu_without_a_keyboard_ends_with_its_input() {
    let temp = Temp::new("piped");
    let game = fake_game(&temp);
    let package = package_v1(&temp);
    fs::copy(EXE, &package.exe).unwrap();
    code(&run(&package.exe, &[&game.display().to_string()], "0\n"), 0);
    code(&run(&package.exe, &[&game.display().to_string()], ""), 0);
    assert!(!game.join("hid.dll").exists());
}

#[test]
fn a_wrong_command_line_has_its_own_exit_code() {
    let output = run(Path::new(EXE), &["--instal"], "");
    code(&output, 2);
    assert!(String::from_utf8_lossy(&output.stdout).contains("--instal"));
    code(&run(Path::new(EXE), &["--help"], ""), 0);
}

#[cfg(windows)]
#[test]
fn it_says_who_it_is_and_asks_for_no_rights() {
    let info = os::file_version(Path::new(EXE)).expect("a version resource; the build needs rc.exe of the Windows SDK");
    assert_eq!(info.product, "sotf-complete");
    assert_eq!(info.version, format!("{}.0", setup::VERSION));
    let bytes = fs::read(EXE).unwrap();
    let holds = |text: &str| bytes.windows(text.len()).any(|w| w == text.as_bytes());
    assert!(holds("level=\"asInvoker\""));
    assert!(holds("longPathAware"));
}

#[cfg(windows)]
#[test]
fn it_runs_without_the_visual_cpp_redistributable() {
    let bytes = fs::read(EXE).unwrap();
    for dll in ["VCRUNTIME140.dll", "MSVCP140.dll", "api-ms-win-crt-runtime-l1-1-0.dll", "ucrtbase.dll"] {
        assert!(pe::imports_from(&bytes, dll).unwrap().is_empty(), "{dll}");
    }
    assert!(!pe::imports_from(&bytes, "KERNEL32.dll").unwrap().is_empty());
}
