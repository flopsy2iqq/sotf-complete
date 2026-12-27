"""Tests the finished package for Linux: unpacks it, installs and uninstalls the mod in
a made-up Steam, uses the menu in a terminal, and opens it the way a double click does.
Needs Linux and nothing else.

  python3 tools/test-linux-package.py build/package/sotf-complete-0.1.0-linux.tar.gz

With --wine <folder> it also needs Wine. The folder holds tools/wine-probe.rs, built for
Windows and named SonsOfTheForest.exe. It stands in for the game and shows that Wine
gives a program the mod's hid.dll because of the entry the setup program writes, and
only because of it. (The folder, and not the program: with that name among its own
arguments this script would look like the running game.)

Everything is written below --work, which has to be a new folder.
"""
import argparse
import os
import pathlib
import pty
import re
import select
import shutil
import subprocess
import sys
import time

REGISTRY = """WINE REGISTRY Version 2
;; All keys relative to \\\\User\\\\S-1-5-21-0-0-0-1000

#arch=win64

[Software\\\\Wine\\\\Drivers] 1766800000
#time=1dc76b0a1b2c3d4
"Audio"="pulse"
"""
ENTRY = """
[Software\\\\Wine\\\\AppDefaults\\\\SonsOfTheForest.exe\\\\DllOverrides]
"hid"="native,builtin"
"""
HID_GUID = "b2551e4d6ff1cf1188cb001111000030"

passed = []


def check(good, name, shown=""):
    if not good:
        sys.exit(f"  FAIL  {name}\n{shown}")
    passed.append(name)
    print(f"  ok    {name}")


def snapshot(folder):
    return {str(p.relative_to(folder)): p.read_bytes() for p in sorted(folder.rglob("*")) if p.is_file() and not p.is_symlink()}


class Pc:
    """A home folder with Steam in it, and a library with the game on another drive."""

    def __init__(self, work, package):
        self.work = work
        self.home = work / "home/somebody"
        steam = self.home / ".local/share/Steam"
        self.library = work / "Игры [2] & co"
        self.game = self.library / "steamapps/common/Sons Of The Forest"
        self.data = self.library / "steamapps/compatdata/1326470"
        self.prefix = self.data / "pfx"
        self.registry = self.prefix / "user.reg"
        self.desktop = self.home / "Рабочий стол"
        for folder in (steam / "steamapps", self.home / ".steam", self.home / ".config", self.game, self.desktop, work / "bin"):
            folder.mkdir(parents=True)
        (self.home / ".steam/steam").symlink_to(steam)
        (self.home / ".steam/root").symlink_to(steam)
        (self.home / ".config/user-dirs.dirs").write_text('XDG_DESKTOP_DIR="$HOME/Рабочий стол"\n')
        (steam / "steamapps/libraryfolders.vdf").write_text(
            '"libraryfolders"\n{\n' + "".join(f'\t"{i}"\n\t{{\n\t\t"path"\t\t"{path}"\n\t}}\n' for i, path in enumerate((steam, self.library))) + "}\n")
        (self.library / "steamapps/appmanifest_1326470.acf").write_text('"AppState"\n{\n\t"installdir"\t\t"Sons Of The Forest"\n}\n')
        (self.game / "SonsOfTheForest.exe").write_text("the game")
        subprocess.run(["tar", "-xzf", package, "-C", self.home], check=True)
        self.folder = self.home / package.name.removesuffix(".tar.gz")
        self.setup = self.folder / "sotf-complete-setup"
        self.installed = self.game / "sotf-complete/sotf-complete-setup"
        self.env = {"HOME": str(self.home), "PATH": f"{work / 'bin'}:/usr/local/bin:/usr/bin:/bin", "LANG": "C.UTF-8", "TERM": "xterm", "USER": "somebody"}

    def run(self, *args, program=None, keys="", expect=0, env=None):
        done = subprocess.run([program or self.setup, *args], input=keys, env=env or self.env, capture_output=True, text=True)
        check(done.returncode == expect, f"{' '.join(args)} ends with {expect}", done.stdout + done.stderr)
        return done.stdout


def test_package(pc):
    print("the package")
    check(os.access(pc.setup, os.X_OK), "the program can be started")
    others = [p for p in pc.folder.rglob("*") if p.is_file() and p != pc.setup]
    check(not any(os.access(p, os.X_OK) for p in others), "nothing else can")
    done = subprocess.run(["sha256sum", "--quiet", "-c", "SHA256SUMS.txt"], cwd=pc.folder)
    listed = len((pc.folder / "SHA256SUMS.txt").read_text().splitlines())
    check(done.returncode == 0 and listed == len(others), "the checksums are right and name every file but their own")


def test_commands(pc):
    print("installing and uninstalling by command")
    pc.data.mkdir(parents=True)
    (pc.data / "version").write_text("10.0-1\n")
    (pc.data / "config_info").write_text(f"10.0-1\n{pc.home}/Proton 10.0/files/share/fonts/\n")
    before = snapshot(pc.library)
    said = pc.run("--install", expect=1)
    check("Start the game once through Steam" in said, "without a prefix it says what to do", said)
    pc.prefix.mkdir(parents=True)
    pc.registry.write_text(REGISTRY)

    said = pc.run("--install", "--quality", "ultra")
    version = pc.folder.name.split("-")[2]
    check(said.startswith(f"sotf-complete {version},"), "it is the version of the package", said)
    check((pc.game / "hid.dll").read_bytes() == (pc.folder / "files/hid.dll").read_bytes(), "hid.dll is beside the game")
    check(re.search(r"(?m)^quality=ultra\r?$", (pc.game / "sotf-complete/sotf-complete.ini").read_text()), "the quality is in the ini")
    check(pc.registry.read_text() == REGISTRY + ENTRY, "the entry is in the registry", pc.registry.read_text())
    check((pc.prefix / "user.reg.before-sotf-complete").read_text() == REGISTRY, "with a copy of how it was")
    pc.run("--install")
    check(pc.registry.read_text() == REGISTRY + ENTRY, "an update does not add it again")

    pc.run("--collect-logs", program=pc.installed)
    archives = list(pc.desktop.glob("sotf-complete-logs-*.zip"))
    check(len(archives) == 1, "the log archive is on the desktop")
    text = subprocess.run(["unzip", "-p", archives[0]], capture_output=True).stdout.decode()
    check("Proton: 10.0-1 (" in text and "kernel" in text, "it names the Proton and describes the computer", text)
    check("somebody" not in text, "but not whose it is", text)

    # The game as Wine shows it, and then the wineserver that stays for a moment.
    game = subprocess.Popen(["Z:\\games\\SonsOfTheForest.exe", "60"], executable="/bin/sleep")
    said = pc.run("--uninstall", "--yes", expect=1)
    game.kill()
    check("is running" in said, "nothing is done while the game runs", said)
    folder = pc.prefix.stat()
    server = pc.work / f"wine/server-{folder.st_dev:x}-{folder.st_ino:x}"
    server.mkdir(parents=True)
    wineserver = subprocess.Popen(["sleep", "60"], cwd=server)
    said = pc.run("--uninstall", "--yes", program=pc.installed, expect=1)
    wineserver.kill()
    wineserver.wait()
    game.wait()
    check("Proton is still running" in said and pc.registry.read_text() == REGISTRY + ENTRY, "nor while a wineserver does", said)

    pc.run("--uninstall", program=pc.installed, keys="n\n")
    after = snapshot(pc.library)
    after.pop(str(pc.registry.relative_to(pc.library)))
    check(after == before and pc.registry.read_text() == REGISTRY, "everything is as it was before", str(sorted(after)))
    check(not (pc.game / "sotf-complete").exists(), "without an empty folder")


def test_menu(pc):
    print("the menu in a terminal")
    child, terminal = pty.fork()
    if child == 0:
        os.execve(pc.setup, [str(pc.setup), "--in-window"], pc.env)

    def until(text):
        said, end = b"", time.time() + 20
        while text not in said.decode(errors="replace"):
            if time.time() > end:
                sys.exit(f"  FAIL  the menu never said {text!r}:\n{said.decode(errors='replace')}")
            if select.select([terminal], [], [], 1)[0]:
                said += os.read(terminal, 65536)
        # The program drops keys that were pressed before it asks.
        time.sleep(0.3)
        return said.decode()

    wiped = "\x1b[3J"
    check(wiped not in until("0  Exit"), "the first menu wipes nothing")
    os.write(terminal, b"\x1b[A")
    time.sleep(0.3)
    os.write(terminal, b"1")
    check("Installed." in until("Press any key"), "an arrow key does not leave it, and 1 installs")
    os.write(terminal, b" ")
    said = until("0  Exit")
    check(wiped in said and "The mod is installed" in said.split(wiped)[1], "the next menu comes to a clean window", said)
    os.write(terminal, b"3")
    until("[Y/n]")
    os.write(terminal, "т".encode())
    check("Removed." in until("Press any key"), "3 uninstalls, and a Russian key answers")
    os.write(terminal, b"\n")
    until("0  Exit")
    os.write(terminal, b"0")
    check(os.waitstatus_to_exitcode(os.waitpid(child, 0)[1]) == 0, "0 leaves")
    check(pc.registry.read_text() == REGISTRY, "the registry is as it was")


def test_double_click(pc):
    print("a double click")
    seen = pc.work / "terminal.txt"
    fake = pc.work / "bin/konsole"
    fake.write_text(f'#!/bin/sh\nprintf "%s\\n" "$@" > "{seen}"\n')
    fake.chmod(0o755)
    pc.run(env={**pc.env, "DISPLAY": ":0", "PATH": str(fake.parent)})
    check(seen.exists() and seen.read_text() == f"-e\n{pc.setup}\n--in-window\n", "the program opens a terminal for itself")
    seen.unlink()
    pc.run(keys="0\n")
    check(not seen.exists(), "but not without a desktop")


def test_wine(pc, probe):
    print("Wine")
    # Debian and Ubuntu name the programs wine-stable and wineserver-stable, and give
    # them their usual names by a link that may be missing.
    wine, wineserver = (shutil.which(name) or shutil.which(f"{name}-stable") for name in ("wine", "wineserver"))
    check(wine and wineserver, "Wine is installed", f"wine: {wine}, wineserver: {wineserver}")
    env = {**pc.env, "WINEPREFIX": str(pc.prefix), "WINEDEBUG": "-all", "WINEARCH": "win64"}

    def run(*args, **extra):
        return subprocess.run([wine, *args], env={**env, **extra}, capture_output=True, text=True, timeout=300)

    def ended():
        subprocess.run([wineserver, "-w"], env=env, check=True, timeout=120)

    def loads(whose, name):
        done = run(str(pc.game / "SonsOfTheForest.exe"))
        ended()
        said = done.stdout.splitlines() + ["", ""]
        check(said[0] == f"hid.dll: {whose}", name, done.stdout + done.stderr)
        check(said[1] == f"guid: {HID_GUID}", "and a call into it gets the right answer", done.stdout + done.stderr)

    print("  " + run("--version").stdout.strip())
    pc.prefix.parent.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(pc.prefix, ignore_errors=True)
    # Without the questions for Mono and Gecko.
    done = run("wineboot", "--init", WINEDLLOVERRIDES="mscoree,mshtml=")
    ended()
    check(pc.registry.exists(), "there is a prefix", done.stderr)
    shutil.copy(probe / "SonsOfTheForest.exe", pc.game)

    shutil.copy(pc.folder / "files/hid.dll", pc.game)
    loads("Wine's", "without the entry Wine takes its own hid.dll")
    (pc.game / "hid.dll").unlink()

    pc.run("--install")
    loads("the mod's", "with the entry it takes the mod's")
    # A change makes wineserver write the file anew, in its own way.
    run("reg", "add", "HKCU\\Software\\sotf-complete-test", "/v", "x", "/d", "y", "/f")
    ended()
    text = pc.registry.read_text()
    check("sotf-complete-test" in text and ENTRY.strip() not in text and '"hid"="native,builtin"' in text, "Wine keeps the entry", text)
    loads("the mod's", "and still goes by it")

    log = pc.game / "sotf-complete/sotf-complete.log"
    log.unlink(missing_ok=True)
    game = subprocess.Popen([wine, str(pc.game / "SonsOfTheForest.exe"), "wait"], env=env, stdout=subprocess.PIPE, text=True)
    end = time.time() + 30
    while not (log.exists() and log.stat().st_size) and time.time() < end:
        time.sleep(0.2)
    version = pc.folder.name.split("-")[2]
    check(log.exists() and f"sotf-complete {version}" in log.read_text(), "the mod itself runs in Wine: it writes its log")
    said = pc.run("--uninstall", "--yes", expect=1)
    check("is running" in said, "a program in Wine is seen by its name", said)
    subprocess.run([wineserver, "-k"], env=env)
    game.wait()
    ended()
    # After the game a wineserver stays for a moment; this one stays until it is told to go.
    subprocess.run([wineserver, "-p"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    said = pc.run("--uninstall", "--yes", expect=1)
    subprocess.run([wineserver, "-k"], env=env)
    ended()
    check("Proton is still running" in said, "and a wineserver without a program by its folder", said)

    pc.run("--uninstall", keys="n\n")
    text = pc.registry.read_text()
    check("SonsOfTheForest" not in text, "the entry is gone from what Wine wrote", text)
    check("sotf-complete-test" in text, "and nothing else")
    shutil.copy(pc.folder / "files/hid.dll", pc.game)
    loads("Wine's", "Wine takes its own hid.dll again")


def main():
    parser = argparse.ArgumentParser(description="Tests sotf-complete-<version>-linux.tar.gz")
    parser.add_argument("package", type=pathlib.Path)
    parser.add_argument("--wine", type=pathlib.Path, metavar="FOLDER", help="also test with Wine; the folder with tools/wine-probe.rs built as SonsOfTheForest.exe")
    parser.add_argument("--work", type=pathlib.Path, default=pathlib.Path("build/linux-test"))
    args = parser.parse_args()
    work = args.work.resolve()
    if work.exists():
        sys.exit(f"{work} exists already; delete it or name another folder with --work")
    work.mkdir(parents=True)
    package = args.package.resolve()
    if args.wine:
        test_wine(Pc(work, package), args.wine)
    else:
        pc = Pc(work, package)
        for test in (test_package, test_commands, test_menu, test_double_click):
            test(pc)
    shutil.rmtree(work)
    print(f"test-linux-package: {len(passed)} passed")


if __name__ == "__main__":
    main()
