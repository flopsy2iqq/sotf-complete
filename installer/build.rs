//! Gives the program for Windows its version resource and its manifest, with the resource
//! compiler of the Windows SDK (the linker of the same Visual Studio installation is
//! needed anyway). `RC` names another rc.exe.

use std::path::{Path, PathBuf};
use std::process::Command;
use std::{env, fs};

const MANIFEST: &str = r#"<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">
  <assemblyIdentity type="win32" name="flopsy2iqq.sotf-complete.setup" version="@VERSION@" processorArchitecture="amd64"/>
  <description>sotf-complete setup</description>
  <trustInfo xmlns="urn:schemas-microsoft-com:asm.v3">
    <security><requestedPrivileges><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security>
  </trustInfo>
  <compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1">
    <application><supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application>
  </compatibility>
  <application xmlns="urn:schemas-microsoft-com:asm.v3">
    <windowsSettings>
      <longPathAware xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">true</longPathAware>
      <activeCodePage xmlns="http://schemas.microsoft.com/SMI/2019/WindowsSettings">UTF-8</activeCodePage>
      <dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness>
    </windowsSettings>
  </application>
  <dependency>
    <dependentAssembly>
      <assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" version="6.0.0.0" processorArchitecture="amd64" publicKeyToken="6595b64144ccf1df" language="*"/>
    </dependentAssembly>
  </dependency>
</assembly>
"#;

const RESOURCES: &str = r#"#pragma code_page(65001)
1 24 "setup.manifest"
@ICON@
1 VERSIONINFO
FILEVERSION @COMMAS@
PRODUCTVERSION @COMMAS@
FILEFLAGSMASK 0x3F
FILEOS 0x40004
FILETYPE 0x1
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904B0"
    BEGIN
      VALUE "CompanyName", "flopsy2iqq"
      VALUE "FileDescription", "sotf-complete setup"
      VALUE "FileVersion", "@VERSION@"
      VALUE "InternalName", "sotf-complete-setup"
      VALUE "LegalCopyright", "GPL-3.0, https://github.com/flopsy2iqq/sotf-complete"
      VALUE "OriginalFilename", "sotf-complete-setup.exe"
      VALUE "ProductName", "sotf-complete"
      VALUE "ProductVersion", "@VERSION@"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x409, 1200
  END
END
"#;

/// rc.exe of the newest installed Windows SDK.
fn resource_compiler() -> Option<PathBuf> {
    if let Some(path) = env::var_os("RC") {
        return Some(path.into());
    }
    let kits = Path::new(&env::var_os("ProgramFiles(x86)")?).join("Windows Kits\\10\\bin");
    let number = |path: &Path| -> Vec<u32> {
        path.file_name().map(|n| n.to_string_lossy().split('.').filter_map(|p| p.parse().ok()).collect()).unwrap_or_default()
    };
    let mut versions: Vec<PathBuf> = fs::read_dir(kits).ok()?.filter_map(|e| Some(e.ok()?.path())).collect();
    versions.sort_by_key(|path| number(path));
    versions.into_iter().rev().map(|v| v.join("x64\\rc.exe")).find(|rc| rc.is_file())
}

fn main() {
    println!("cargo:rerun-if-changed=build.rs");
    println!("cargo:rerun-if-env-changed=RC");
    if env::var("CARGO_CFG_TARGET_OS").unwrap_or_default() != "windows" {
        return;
    }
    if !env::var("CARGO_CFG_TARGET_FEATURE").unwrap_or_default().contains("crt-static") {
        println!("cargo:warning=without crt-static (.cargo\\config.toml) the program needs the Visual C++ redistributable");
    }
    // The DLLs the program is linked to come from System32, never from its own folder.
    println!("cargo:rustc-link-arg-bins=/DEPENDENTLOADFLAG:0x800");

    let out = PathBuf::from(env::var_os("OUT_DIR").unwrap());
    let version = format!("{}.0", env::var("CARGO_PKG_VERSION").unwrap());
    let icon = Path::new(&env::var_os("CARGO_MANIFEST_DIR").unwrap()).join("..\\docs\\logo\\sotf-complete.ico");
    println!("cargo:rerun-if-changed={}", icon.display());
    let icon = if icon.is_file() { format!("1 ICON \"{}\"", icon.display().to_string().replace('\\', "\\\\")) } else { String::new() };
    fs::write(out.join("setup.manifest"), MANIFEST.replace("@VERSION@", &version)).unwrap();
    let script = RESOURCES.replace("@ICON@", &icon).replace("@COMMAS@", &version.replace('.', ",")).replace("@VERSION@", &version);
    fs::write(out.join("setup.rc"), script).unwrap();

    let Some(rc) = resource_compiler() else {
        println!("cargo:warning=no rc.exe of the Windows SDK: the program gets no version resource and no manifest");
        return;
    };
    let done = Command::new(&rc).args(["/nologo", "/fo", "setup.res", "setup.rc"]).current_dir(&out).output();
    match done {
        Ok(result) if result.status.success() => println!("cargo:rustc-link-arg-bins={}", out.join("setup.res").display()),
        Ok(result) => panic!("{} failed: {}", rc.display(), String::from_utf8_lossy(&result.stdout)),
        Err(e) => panic!("{} did not start: {e}", rc.display()),
    }
}
