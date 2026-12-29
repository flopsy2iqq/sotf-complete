"""Builds the package for Thunderstore, flopsy2iq-SOTF_Complete-<version>.zip.

The mod is the hid.dll of the finished release zip, byte for byte, under the name
sotf-complete.dll, next to the small loader (thunderstore/) that BepInEx starts.

  python tools/make-thunderstore.py --zip build/package/sotf-complete-1.0.1.zip \\
      --loader build/thunderstore/bin/SotfComplete.Loader.dll --out build/thunderstore

Checks what Thunderstore refuses, so that it fails here and not in the upload form.
"""
import argparse
import importlib.util
import io
import json
import pathlib
import re
import sys
import zipfile

from PIL import Image

REPO = pathlib.Path(__file__).resolve().parent.parent
TEAM, NAME = "flopsy2iq", "SOTF_Complete"
SITE = "https://sotf-complete.flopsy2iq.love/"
DEPENDS_ON = ["BepInEx-BepInExPack_IL2CPP-6.0.794"]
DESCRIPTION = (
    "One mod instead of dozens: over 100 fixes and improvements for the whole game, nearly each with "
    "its own switch. Bug fixes, more FPS on low, easier building, better sound, weather and light. "
    "Co-op: made to work when only you have it."
)
LONGEST_DESCRIPTION = 250


def linux_packer():
    """make-linux-package.py already reads and checks a release zip."""
    spec = importlib.util.spec_from_file_location("linux_packer", REPO / "tools" / "make-linux-package.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def icon():
    mark = Image.open(REPO / "docs" / "logo" / "sotf-complete-mark-512.png").convert("RGBA")
    out = io.BytesIO()
    mark.resize((256, 256), Image.LANCZOS).save(out, "PNG", optimize=True)
    return out.getvalue()


def build(zip_path, loader_path, out_dir):
    match = re.fullmatch(r"sotf-complete-(\d+\.\d+\.\d+)", pathlib.Path(zip_path).stem)
    if not match:
        raise ValueError(f"{zip_path} is not named sotf-complete-<version>.zip")
    version = match[1]
    released, time = linux_packer().read_zip(zip_path)
    loader = pathlib.Path(loader_path).read_bytes()
    # The version is an argument of its attribute for BepInEx, and those are UTF-8.
    if loader[:2] != b"MZ" or bytes([len(version)]) + version.encode() not in loader:
        raise ValueError(f"{loader_path} is not the loader of version {version}")
    if len(DESCRIPTION) > LONGEST_DESCRIPTION:
        raise ValueError(f"the description has {len(DESCRIPTION)} characters, {LONGEST_DESCRIPTION} are allowed")
    # Its own changelog: the one of the repository also tells about the setup program.
    changelog = (REPO / "thunderstore" / "CHANGELOG.md").read_text(encoding="utf-8")
    if f"\n## {version}\n" not in changelog:
        raise ValueError(f"thunderstore/CHANGELOG.md does not know {version}")
    manifest = {
        "name": NAME,
        "version_number": version,
        "website_url": SITE,
        "description": DESCRIPTION,
        "dependencies": DEPENDS_ON,
    }
    files = {
        "manifest.json": json.dumps(manifest, indent=4).encode(),
        "icon.png": icon(),
        "README.md": (REPO / "thunderstore" / "README.md").read_text(encoding="utf-8").encode(),
        "CHANGELOG.md": changelog.encode(),
        "LICENSE": released["docs/LICENSE"],
        "THIRD_PARTY_NOTICES.txt": released["docs/THIRD_PARTY_NOTICES.txt"],
        "plugins/sotf-complete.dll": released["files/hid.dll"],
        "plugins/SotfComplete.Loader.dll": loader,
    }
    package = pathlib.Path(out_dir) / f"{TEAM}-{NAME}-{version}.zip"
    package.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, data in files.items():
            archive.writestr(name, data)
    return package


def main():
    parser = argparse.ArgumentParser(description="Builds the package for Thunderstore")
    parser.add_argument("--zip", required=True, help="the finished package for Windows")
    parser.add_argument("--loader", required=True, help="SotfComplete.Loader.dll")
    parser.add_argument("--out", required=True, help="the folder for the package")
    args = parser.parse_args()
    try:
        package = build(args.zip, args.loader, args.out)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        print(f"make-thunderstore: FAILED: {error}")
        return 1
    print(f"make-thunderstore: {package} ({package.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
