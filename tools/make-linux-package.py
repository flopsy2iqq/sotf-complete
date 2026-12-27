"""Builds the release package for Linux, sotf-complete-<version>-linux.tar.gz.

It takes the finished zip for Windows (make-package.ps1) and changes one thing: the
setup program is the one built for Linux. The mod's files and the guides are the same
bytes. The package is a tar.gz, because that keeps the mark that lets a program start.

  python tools/make-linux-package.py --zip build/package/sotf-complete-0.1.0.zip \\
      --setup build/installer/x86_64-unknown-linux-musl/release/sotf-complete-setup \\
      --out build/package

It fails when a file in the zip is not what its SHA256SUMS.txt says, or when the setup
program would not start everywhere: it has to be for x86-64, need no library of the
system, and be a plain program, because file managers take a position-independent one
for a library and then do not start it by a double click.
"""
import argparse
import calendar
import gzip
import hashlib
import io
import pathlib
import re
import struct
import sys
import tarfile
import zipfile

SUMS = "SHA256SUMS.txt"
WINDOWS_SETUP = "sotf-complete-setup.exe"
SETUP = "sotf-complete-setup"


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def check_program(data):
    """Raises ValueError unless this is a static x86-64 program for Linux."""
    if data[:6] != b"\x7fELF\x02\x01":
        raise ValueError("the setup program is no 64-bit program for Linux")
    kind, machine = struct.unpack_from("<HH", data, 16)
    if machine != 62:
        raise ValueError("the setup program is not for x86-64")
    if kind != 2:
        raise ValueError("the setup program is position-independent; build it in installer/, whose .cargo/config.toml says how")
    start, = struct.unpack_from("<Q", data, 32)
    size, count = struct.unpack_from("<HH", data, 54)
    needs_loader = 3
    if any(struct.unpack_from("<I", data, start + i * size)[0] == needs_loader for i in range(count)):
        raise ValueError("the setup program is not static: it needs the C library of the system")


def read_zip(path):
    """The files of the zip below its top folder, by name, and the time it was made."""
    with zipfile.ZipFile(path) as archive:
        entries = [entry for entry in archive.infolist() if not entry.is_dir()]
        tops = {entry.filename.split("/")[0] for entry in entries}
        if tops != {pathlib.Path(path).stem}:
            raise ValueError(f"{path} holds {sorted(tops)} instead of one folder of its own name")
        files = {entry.filename.split("/", 1)[1]: archive.read(entry) for entry in entries}
        time = max(calendar.timegm(entry.date_time + (0, 0, 0)) for entry in entries)
    listed = dict(reversed(line.split("  ", 1)) for line in files.pop(SUMS).decode().splitlines() if line)
    if listed != {name: sha256(data) for name, data in files.items()}:
        raise ValueError(f"the files in {path} are not those its {SUMS} names")
    return files, time


def build(zip_path, setup_path, out_dir):
    match = re.fullmatch(r"sotf-complete-\d+\.\d+\.\d+", pathlib.Path(zip_path).stem)
    if not match:
        raise ValueError(f"{zip_path} is not named sotf-complete-<version>.zip")
    program = pathlib.Path(setup_path).read_bytes()
    check_program(program)
    files, time = read_zip(zip_path)
    del files[WINDOWS_SETUP]
    files[SETUP] = program
    files[SUMS] = "".join(f"{sha256(files[name])}  {name}\n" for name in sorted(files)).encode()

    name = f"{match[0]}-linux"
    packed = io.BytesIO()
    with tarfile.open(fileobj=packed, mode="w", format=tarfile.PAX_FORMAT) as tar:
        for path in sorted(files):
            entry = tarfile.TarInfo(f"{name}/{path}")
            entry.size, entry.mtime = len(files[path]), time
            entry.mode = 0o755 if path == SETUP else 0o644
            tar.addfile(entry, io.BytesIO(files[path]))
    archive = pathlib.Path(out_dir) / f"{name}.tar.gz"
    archive.parent.mkdir(parents=True, exist_ok=True)
    data = gzip.compress(packed.getvalue(), mtime=time)
    archive.write_bytes(data)
    pathlib.Path(f"{archive}.sha256").write_bytes(f"{sha256(data)}  {archive.name}\n".encode())
    return archive


def main():
    parser = argparse.ArgumentParser(description="Builds sotf-complete-<version>-linux.tar.gz")
    parser.add_argument("--zip", required=True, help="the finished package for Windows")
    parser.add_argument("--setup", required=True, help="the setup program built for Linux")
    parser.add_argument("--out", required=True, help="the folder for the tar.gz and its .sha256")
    args = parser.parse_args()
    try:
        archive = build(args.zip, args.setup, args.out)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        print(f"make-linux-package: FAILED: {error}")
        return 1
    print(f"make-linux-package: {archive} ({archive.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
