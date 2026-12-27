//! Explorer's own folder window (IFileOpenDialog), called through its COM table.

use std::ffi::{c_void, OsString};
use std::io;
use std::path::{Path, PathBuf};
use std::ptr::null_mut;

use crate::win32::{self, Guid, Handle};

type Object = *mut c_void;
type Hresult = i32;

#[link(name = "ole32")]
extern "system" {
    fn CoInitializeEx(reserved: *mut c_void, mode: u32) -> Hresult;
    fn CoCreateInstance(class: *const Guid, outer: Object, context: u32, interface: *const Guid, object: *mut Object) -> Hresult;
    fn CoTaskMemFree(memory: *mut c_void);
}

#[link(name = "shell32")]
extern "system" {
    fn SHCreateItemFromParsingName(path: *const u16, context: Object, interface: *const Guid, item: *mut Object) -> Hresult;
}

const FILE_OPEN_DIALOG: Guid = Guid(0xDC1C_5A9C, 0xE88A, 0x4DDE, [0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7]);
const I_FILE_OPEN_DIALOG: Guid = Guid(0xD57C_7288, 0xD4AD, 0x4768, [0xBE, 0x02, 0x9D, 0x96, 0x95, 0x32, 0xD9, 0x60]);
const I_SHELL_ITEM: Guid = Guid(0x4382_6D1E, 0xE718, 0x42EE, [0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE]);
/// "This PC", where the window opens when there is no better place.
const THIS_PC: &str = "::{20D04FE0-3AEA-1069-A2D8-08002B30309D}";

// Places in the COM tables, counted from QueryInterface (ShObjIdl_core.h).
const RELEASE: usize = 2;
const SHOW: usize = 3;
const SET_OPTIONS: usize = 9;
const GET_OPTIONS: usize = 10;
const SET_FOLDER: usize = 12;
const GET_FOLDER: usize = 13;
const SET_FILE_NAME: usize = 15;
const GET_FILE_NAME: usize = 16;
const SET_TITLE: usize = 17;
const GET_RESULT: usize = 20;
const ITEM_GET_DISPLAY_NAME: usize = 5;

const NO_CHANGE_DIR: u32 = 0x8;
const PICK_FOLDERS: u32 = 0x20;
const FILE_SYSTEM_ONLY: u32 = 0x40;
const PATH_MUST_EXIST: u32 = 0x800;
const FILE_SYSTEM_PATH: u32 = 0x8005_8000;
const CANCELLED: Hresult = 0x8007_04C7u32 as Hresult;

fn check(result: Hresult) -> io::Result<()> {
    if result < 0 {
        return Err(io::Error::from_raw_os_error(result));
    }
    Ok(())
}

/// A COM object that is released when it goes out of scope.
struct Com(Object);

impl Com {
    /// # Safety
    /// `F` is the real type of the function at `place` in the object's table.
    unsafe fn method<F: Copy>(&self, place: usize) -> F {
        let table = *(self.0 as *const *const *const c_void);
        std::mem::transmute_copy::<*const c_void, F>(&*table.add(place))
    }
    fn set_text(&self, place: usize, text: &[u16]) -> io::Result<()> {
        unsafe { check(self.method::<unsafe extern "system" fn(Object, *const u16) -> Hresult>(place)(self.0, text.as_ptr())) }
    }
    fn item(&self, place: usize) -> io::Result<Com> {
        let mut item = null_mut();
        unsafe { check(self.method::<unsafe extern "system" fn(Object, *mut Object) -> Hresult>(place)(self.0, &mut item))? };
        Ok(Com(item))
    }
    fn display_name(&self) -> io::Result<OsString> {
        let mut text = null_mut();
        unsafe {
            let get = self.method::<unsafe extern "system" fn(Object, u32, *mut *mut u16) -> Hresult>(ITEM_GET_DISPLAY_NAME);
            check(get(self.0, FILE_SYSTEM_PATH, &mut text))?;
            Ok(take_text(text))
        }
    }
}

impl Drop for Com {
    fn drop(&mut self) {
        if !self.0.is_null() {
            unsafe { self.method::<unsafe extern "system" fn(Object) -> u32>(RELEASE)(self.0) };
        }
    }
}

unsafe fn take_text(text: *mut u16) -> OsString {
    let copy = win32::from_pointer(text);
    CoTaskMemFree(text.cast());
    copy
}

fn shell_item(path: impl AsRef<std::ffi::OsStr>) -> io::Result<Com> {
    let mut item = null_mut();
    unsafe { check(SHCreateItemFromParsingName(win32::wide(path).as_ptr(), null_mut(), &I_SHELL_ITEM, &mut item))? };
    Ok(Com(item))
}

/// The window, ready to be shown: it opens in the parent of `start` with the
/// folder's name filled in.
fn prepare(title: &str, start: Option<&Path>) -> io::Result<Com> {
    const APARTMENT: u32 = 2 | 4;
    const IN_PROCESS: u32 = 1;
    let mut object = null_mut();
    unsafe {
        CoInitializeEx(null_mut(), APARTMENT);
        check(CoCreateInstance(&FILE_OPEN_DIALOG, null_mut(), IN_PROCESS, &I_FILE_OPEN_DIALOG, &mut object))?;
    }
    let dialog = Com(object);
    let mut options = 0u32;
    unsafe {
        let get = dialog.method::<unsafe extern "system" fn(Object, *mut u32) -> Hresult>(GET_OPTIONS);
        let set = dialog.method::<unsafe extern "system" fn(Object, u32) -> Hresult>(SET_OPTIONS);
        check(get(dialog.0, &mut options))?;
        check(set(dialog.0, options | PICK_FOLDERS | FILE_SYSTEM_ONLY | PATH_MUST_EXIST | NO_CHANGE_DIR))?;
    }
    dialog.set_text(SET_TITLE, &win32::wide(title))?;
    let place = start.and_then(|s| Some((shell_item(s.parent()?).ok()?, s.file_name()?)));
    let (folder, name) = match place {
        Some((folder, name)) => (folder, Some(name)),
        None => (shell_item(THIS_PC)?, None),
    };
    unsafe { check(dialog.method::<unsafe extern "system" fn(Object, Object) -> Hresult>(SET_FOLDER)(dialog.0, folder.0))? };
    if let Some(name) = name {
        dialog.set_text(SET_FILE_NAME, &win32::wide(name))?;
    }
    Ok(dialog)
}

/// Shows the window. `None` when the user cancels.
pub fn pick_folder(title: &str, start: Option<&Path>) -> io::Result<Option<PathBuf>> {
    let dialog = prepare(title, start)?;
    let shown = unsafe { dialog.method::<unsafe extern "system" fn(Object, Handle) -> Hresult>(SHOW)(dialog.0, win32::console_window()) };
    if shown == CANCELLED {
        return Ok(None);
    }
    check(shown)?;
    Ok(Some(dialog.item(GET_RESULT)?.display_name()?.into()))
}

/// Everything but showing the window, for the tests: the folder it would offer.
pub fn prepare_only(title: &str, start: Option<&Path>) -> io::Result<PathBuf> {
    let dialog = prepare(title, start)?;
    let folder = PathBuf::from(dialog.item(GET_FOLDER)?.display_name()?);
    let mut name = null_mut();
    unsafe {
        check(dialog.method::<unsafe extern "system" fn(Object, *mut *mut u16) -> Hresult>(GET_FILE_NAME)(dialog.0, &mut name))?;
        Ok(folder.join(take_text(name)))
    }
}
