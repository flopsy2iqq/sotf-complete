#!/usr/bin/env python3
"""Makes Windows forget the game's files, for measuring how long a world loads.

Whatever was read since the computer was started comes from memory the second
time, so two loads in a row cannot be compared. Run this before each start of the
game, not while it runs: files that are open stay in memory.

    python tools/cold_files.py [GAME_FOLDER]

Then load the same world and read the line "loading: the world took ..." in
sotf-complete.log. It also says how much came from the disk: when that is far
less than what was read, the files were not cold.

It changes nothing on the disk. Opening a file without buffering makes Windows
drop its pages from the cache; that is all this does.
"""
import ctypes
import ctypes.wintypes as wintypes
import os
import sys

GAME = r"H:\SteamLibrary\steamapps\common\Sons Of The Forest"
GENERIC_READ, SHARE_ALL, OPEN_EXISTING, NO_BUFFERING = 0x80000000, 7, 3, 0x20000000


def main() -> int:
    game = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.environ.get("SC_GAME", GAME))
    data = os.path.join(game, "SonsOfTheForest_Data")
    if not os.path.isdir(data):
        print(f"no game in {game}")
        return 2
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateFileW.restype = wintypes.HANDLE
    kernel.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD,
                                   wintypes.DWORD, wintypes.HANDLE]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    files = failed = size = 0
    for folder, _, names in os.walk(data):
        for name in names:
            path = os.path.join(folder, name)
            handle = kernel.CreateFileW(path, GENERIC_READ, SHARE_ALL, None, OPEN_EXISTING, NO_BUFFERING, None)
            if handle in (None, wintypes.HANDLE(-1).value):
                failed += 1
                continue
            kernel.CloseHandle(handle)
            files += 1
            size += os.path.getsize(path)
    print(f"{files} files with {size >> 20} MB are cold" + (f", {failed} could not be opened" if failed else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
