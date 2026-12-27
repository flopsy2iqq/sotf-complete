//! The functions of Windows behind the program (win32.rs, dialog.rs).
#![cfg(windows)]

mod support;

use std::ffi::OsString;
use std::fs;
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::time::Duration;

use setup::{pe, sha256, win32};
use support::*;

/// Linux has no function for these two, so the program has its own there. Windows
/// says whether they are right.
#[test]
fn what_linux_gets_agrees_with_windows() {
    let bytes: Vec<u8> = (0..1000u32).map(|i| (i * i >> 3) as u8).collect();
    for length in (0..200).chain([255, 256, 1000]) {
        assert_eq!(sha256::sha256(&bytes[..length]), win32::sha256(&bytes[..length]), "{length} bytes");
    }
    for name in ["hid.dll", "version.dll", "dxgi.dll", "kernel32.dll"] {
        let path = win32::system_dir().join(name);
        let (ours, windows) = (pe::version(&fs::read(&path).unwrap()).unwrap(), win32::file_version(&path).unwrap());
        // Windows tells a program without a manifest, such as this test, 6.2 instead of 10.0.
        let tail = |version: &str| version.split('.').skip(2).map(String::from).collect::<Vec<_>>();
        assert_eq!(tail(&ours.version), tail(&windows.version), "{name}");
        // Windows reads the name in the user's language, from another file.
        assert!(ours.product.contains("Windows") && windows.product.contains("Windows"), "{name}: {ours:?}");
    }
}

#[test]
fn arguments_survive_the_way_through_a_windows_command_line() {
    let args: Vec<OsString> = ["--install", "", "D:\\Игры [1] & co\\", "a \"b\" c", "back\\\\\"slash", "x\\"].iter().map(OsString::from).collect();
    let line = win32::command_line(&args);
    assert_eq!(win32::split_command_line(&line), args);
}

#[test]
fn the_version_of_a_windows_dll_is_read() {
    let info = win32::file_version(&win32::system_dir().join("hid.dll")).unwrap();
    // Windows tells a program without a manifest, such as this test, 6.2 instead of 10.0.
    let parts: Vec<u32> = info.version.split('.').map(|p| p.parse().unwrap()).collect();
    assert!(parts.len() == 4 && parts[2] > 10000, "{}", info.version);
    assert!(info.product.contains("Windows"), "{}", info.product);
    let temp = Temp::new("no version");
    write(&temp.join("a.dll"), "nothing");
    assert!(win32::file_version(&temp.join("a.dll")).is_none());
}

#[test]
fn the_folder_window_can_be_prepared() {
    // Everything but showing it: a wrong place in the COM table would fail here.
    let temp = Temp::new("dialog");
    assert_eq!(setup::dialog::prepare_only("title", Some(temp.path())).unwrap(), temp.path());
}

/// Shows the real window for a moment and presses its buttons. Run it by hand after
/// a change in dialog.rs: cargo test --test parts -- --ignored
#[test]
#[ignore = "shows a window on the desktop"]
fn the_folder_window_opens_and_answers() {
    #[link(name = "user32")]
    extern "system" {
        fn FindWindowW(class: *const u16, title: *const u16) -> win32::Handle;
        fn GetDlgItem(window: win32::Handle, id: i32) -> win32::Handle;
        fn PostMessageW(window: win32::Handle, message: u32, wide: usize, long: isize) -> i32;
    }
    const COMMAND: u32 = 0x111;
    const OK: usize = 1;
    const CANCEL: usize = 2;
    let temp = Temp::new("window");
    let game = fake_game(&temp);
    for (button, answer) in [(CANCEL, None), (OK, Some(game.clone()))] {
        let title = format!("sotf-complete test {button}");
        let wide = win32::wide(&title);
        let answered = Arc::new(AtomicBool::new(false));
        let done = answered.clone();
        let press = std::thread::spawn(move || {
            // Again and again: the window takes a moment to be ready.
            while !done.load(Ordering::Relaxed) {
                std::thread::sleep(Duration::from_millis(300));
                unsafe {
                    let window = FindWindowW(std::ptr::null(), wide.as_ptr());
                    if !window.is_null() {
                        PostMessageW(window, COMMAND, button, GetDlgItem(window, button as i32) as isize);
                    }
                }
            }
        });
        let got = setup::dialog::pick_folder(&title, Some(&game));
        answered.store(true, Ordering::Relaxed);
        press.join().unwrap();
        assert_eq!(got.unwrap(), answer);
    }
}

/// The start with administrator rights, without the question of Windows.
#[test]
#[ignore = "shows a window on the desktop"]
fn a_second_program_is_started_and_its_exit_code_comes_back() {
    let args: Vec<OsString> = ["/d", "/c", "exit 7"].iter().map(OsString::from).collect();
    assert_eq!(win32::run_and_wait("open", &win32::system_dir().join("cmd.exe"), &args).unwrap(), 7);
    let missing = win32::run_and_wait("open", Path::new("C:\\no such program.exe"), &[]);
    assert!(missing.is_err());
}
