//! Stands in for the game in tools/test-linux-package.py: a Windows program that
//! imports hid.dll as the game's UnityPlayer.dll does. It says whose hid.dll it got,
//! and calls it. The mod's one has to hand the call on to the system's.
//!
//! rustc --edition 2021 -C target-feature=+crt-static -o build/wine-probe/SonsOfTheForest.exe tools/wine-probe.rs

use std::ffi::c_void;

#[link(name = "hid", kind = "raw-dylib")]
extern "system" {
    fn HidD_GetHidGuid(guid: *mut [u8; 16]);
}

#[link(name = "kernel32")]
extern "system" {
    fn GetModuleHandleW(name: *const u16) -> *const u8;
    fn GetCurrentProcess() -> *mut c_void;
    fn ReadProcessMemory(process: *mut c_void, from: *const c_void, to: *mut c_void, size: usize, read: *mut usize) -> i32;
}

/// Whose DLL this is, by its code in memory. Its path does not tell: where Wine takes
/// its own hid.dll instead of the one it found, the module keeps the path of the one
/// it found (load_native_dll in dlls/ntdll/loader.c).
fn owner(module: *const u8) -> &'static str {
    const PAGE: usize = 4096;
    // The size of the module in memory, from its own headers.
    let number = |at: usize| unsafe { module.add(at).cast::<u32>().read_unaligned() } as usize;
    let mut image = vec![0u8; number(number(0x3C) + 24 + 56)];
    for (i, page) in image.chunks_mut(PAGE).enumerate() {
        // A page that cannot be read stays empty.
        unsafe { ReadProcessMemory(GetCurrentProcess(), module.add(i * PAGE).cast(), page.as_mut_ptr().cast(), page.len(), std::ptr::null_mut()) };
    }
    let holds = |text: &str| image.windows(text.len()).any(|part| part == text.as_bytes());
    if holds("sotf-complete") {
        "the mod's"
    } else if holds("Wine builtin DLL") {
        "Wine's"
    } else {
        "another"
    }
}

fn main() {
    // Before the call, which makes the mod's hid.dll load the system's one as well.
    let name: Vec<u16> = "hid.dll\0".encode_utf16().collect();
    println!("hid.dll: {}", owner(unsafe { GetModuleHandleW(name.as_ptr()) }));

    let mut guid = [0u8; 16];
    unsafe { HidD_GetHidGuid(&mut guid) };
    println!("guid: {}", guid.map(|byte| format!("{byte:02x}")).concat());

    if std::env::args().nth(1).as_deref() == Some("wait") {
        std::thread::sleep(std::time::Duration::from_secs(60));
    }
}
