"""film_server.py <ffmpeg.exe> <folder> [codec options...]

Takes the pictures of the autopilot's "record" while the camera draws on a canvas, and makes NAME.mkv of each
recording in the folder. Runs until it is stopped or a recording is named "end".
The pipe carries one line, NAME WIDTH HEIGHT RATE, then RGBA pictures from the bottom row to the top one."""
import ctypes
import os
import re
import subprocess
import sys
import threading
from ctypes import wintypes

PIPE = r"\\.\pipe\sotf-complete-film"
CODEC = ["-c:v", "hevc_nvenc", "-preset", "p5", "-rc", "constqp", "-qp", "14", "-pix_fmt", "yuv420p"]
PART = 1 << 22

kernel = ctypes.WinDLL("kernel32", use_last_error=True)
kernel.CreateNamedPipeW.restype = wintypes.HANDLE
kernel.CreateNamedPipeW.argtypes = [wintypes.LPCWSTR] + [wintypes.DWORD] * 6 + [wintypes.LPVOID]
for f in (kernel.ConnectNamedPipe, kernel.DisconnectNamedPipe, kernel.CloseHandle):
    f.argtypes = [wintypes.HANDLE] + ([wintypes.LPVOID] if f is kernel.ConnectNamedPipe else [])
kernel.ReadFile.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]


def take(pipe, ffmpeg, folder, codec):
    """One recording. Returns its name."""
    room = ctypes.create_string_buffer(PART)
    got = wintypes.DWORD()

    def read(size):
        return bytes(memoryview(room)[: got.value]) if kernel.ReadFile(pipe, room, size, ctypes.byref(got), None) else b""

    head = b""
    while not head.endswith(b"\n"):
        c = read(1)
        if not c or len(head) > 200:
            return None
        head += c
    name, width, height, rate = head.decode().split()
    if not re.fullmatch(r"[\w-]+", name):
        raise SystemExit("a strange name: " + name)
    out = os.path.join(folder, name + ".mkv")
    run = subprocess.Popen(
        [ffmpeg, "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgba", "-s", f"{width}x{height}", "-r", rate, "-i", "-",
         "-vf", "vflip,scale=out_color_matrix=bt709:out_range=tv", "-colorspace", "bt709", "-color_primaries", "bt709",
         "-color_trc", "bt709", *codec, out], stdin=subprocess.PIPE, bufsize=0)
    size = 0
    while part := read(PART):
        view = memoryview(part)
        while view:
            view = view[run.stdin.write(view):]
        size += len(part)
    run.stdin.close()

    def finish():  # the disk may need a while, and the next recording does not wait
        bad = run.wait()
        print(f"{name}: {size // (int(width) * int(height) * 4)} pictures{' FAILED' if bad else ''}", flush=True)

    threading.Thread(target=finish).start()
    return name


def main():
    ffmpeg, folder, codec = sys.argv[1], sys.argv[2], sys.argv[3:] or CODEC
    os.makedirs(folder, exist_ok=True)
    pipe = kernel.CreateNamedPipeW(PIPE, 1, 0, 1, 0, 1 << 26, 0, None)  # in, bytes, one at a time
    if pipe in (None, wintypes.HANDLE(-1).value):
        raise SystemExit("the pipe is there already")
    print("ready", flush=True)
    name = ""
    while name != "end":
        if not kernel.ConnectNamedPipe(pipe, None) and ctypes.get_last_error() != 535:
            raise SystemExit("no connection")
        name = take(pipe, ffmpeg, folder, codec)
        kernel.DisconnectNamedPipe(pipe)


if __name__ == "__main__":
    main()
