//! Stands in for the game in tools/test-linux-package.py: a Windows program that
//! imports hid.dll as the game's UnityPlayer.dll does. It says which hid.dll it got,
//! and calls it. The mod's one has to hand the call on to the system's.
//!
//! rustc -C target-feature=+crt-static -o build/wine-probe/SonsOfTheForest.exe tools/wine-probe.rs

use std::ffi::{c_void, OsString};
use std::os::windows::ffi::OsStringExt;

#[link(name = "hid", kind = "raw-dylib")]
extern "system" {
    fn HidD_GetHidGuid(guid: *mut [u8; 16]);
}

#[link(name = "kernel32")]
extern "system" {
    fn GetModuleHandleW(name: *const u16) -> *mut c_void;
    fn GetModuleFileNameW(module: *mut c_void, name: *mut u16, size: u32) -> u32;
}

fn main() {
    // Before the call, which makes the mod's hid.dll load the system's one as well.
    let name: Vec<u16> = "hid.dll\0".encode_utf16().collect();
    let mut path = [0u16; 1024];
    let length = unsafe { GetModuleFileNameW(GetModuleHandleW(name.as_ptr()), path.as_mut_ptr(), path.len() as u32) };
    println!("hid.dll: {}", OsString::from_wide(&path[..length as usize]).to_string_lossy());

    let mut guid = [0u8; 16];
    unsafe { HidD_GetHidGuid(&mut guid) };
    println!("guid: {}", guid.map(|byte| format!("{byte:02x}")).concat());

    if std::env::args().nth(1).as_deref() == Some("wait") {
        std::thread::sleep(std::time::Duration::from_secs(60));
    }
}
