// A canvas for films: the camera draws into a texture of any size instead of the
// screen, and "record" hands every picture on as it is, without packing it.
//
//   canvas W H, canvas window W H, canvas off
//
// The pictures go to the pipe \\\\.\\pipe\\sotf-complete-film, where
// tools/film_server.py passes them to ffmpeg. A line comes first:
// NAME WIDTH HEIGHT RATE, then RGBA, from the bottom row to the top one.
//
// "canvas window" leaves the camera alone and copies what the window shows, with
// the interface: as fast, where a PNG in 4K takes most of a second and the game
// no longer notices that a key is held.
#include <windows.h>

#include <cstring>
#include <future>
#include <vector>

#include "autopilot_tools.h"
#include "bind.h"
#include "log.h"
#include "unity.h"

namespace sc::autopilot {
namespace {

SC_BINDINGS("autopilot film");
SC_CLASS(Camera, "UnityEngine", "Camera");
SC_METHOD(SetTarget, Camera, "System.Void set_targetTexture(UnityEngine.RenderTexture)", void(Obj*, Obj*));
SC_CLASS(RenderTexture, "UnityEngine", "RenderTexture");
SC_METHOD(CanvasCtor, RenderTexture,
          "System.Void .ctor(System.Int32, System.Int32, System.Int32, UnityEngine.RenderTextureFormat, "
          "UnityEngine.RenderTextureReadWrite)",
          void(Obj*, int32_t, int32_t, int32_t, int32_t, int32_t));
SC_METHOD(CreateCanvas, RenderTexture, "System.Boolean Create()", bool(Obj*));
SC_METHOD(ReleaseCanvas, RenderTexture, "System.Void Release()", void(Obj*));
SC_METHOD(Active, RenderTexture, "static UnityEngine.RenderTexture get_active()", Obj*());
SC_METHOD(SetActive, RenderTexture, "static System.Void set_active(UnityEngine.RenderTexture)", void(Obj*));
SC_ENUM(kArgb32, "UnityEngine.RenderTextureFormat.ARGB32", 0);
SC_ENUM(kSrgb, "UnityEngine.RenderTextureReadWrite.sRGB", 2);
SC_CLASS(Texture2D, "UnityEngine", "Texture2D");
SC_METHOD(TextureCtor, Texture2D,
          "System.Void .ctor(System.Int32, System.Int32, UnityEngine.TextureFormat, System.Boolean, System.Boolean)",
          void(Obj*, int32_t, int32_t, int32_t, bool, bool));
SC_METHOD(ReadPixels, Texture2D,
          "System.Void ReadPixels(UnityEngine.Rect, System.Int32, System.Int32, System.Boolean)",
          void(Obj*, Rect, int32_t, int32_t, bool));
SC_METHOD(Pixels, Texture2D, "System.IntPtr GetWritableImageData(System.Int32)", const uint8_t*(Obj*, int32_t));
SC_ENUM(kRgba32, "UnityEngine.TextureFormat.RGBA32", 4);
SC_CLASS(ScreenCapture, "UnityEngine", "ScreenCapture");
SC_METHOD(CopyWindow, ScreenCapture,
          "static System.Void CaptureScreenshotIntoRenderTexture(UnityEngine.RenderTexture)", void(Obj*));

struct Film {
    ManagedRef camera, canvas, copy;
    int32_t width = 0, height = 0;
    bool window = false;  // what the window shows, not what the camera draws
    HANDLE pipe = INVALID_HANDLE_VALUE;
    std::vector<uint8_t> picture;  // on its way
    std::future<bool> sent;
};
Film& F() {
    static Film film;
    return film;
}

bool Send(HANDLE pipe, const void* data, size_t size) {
    const auto* at = static_cast<const uint8_t*>(data);
    while (size) {
        DWORD done = 0;
        if (!WriteFile(pipe, at, static_cast<DWORD>(std::min<size_t>(size, 1 << 24)), &done, nullptr) || !done) return false;
        at += done;
        size -= done;
    }
    return true;
}

bool Canvas(const Args& a, const Frame& f, const Step&) {
    if (Same(a[0], "off")) {
        ForgetFilm();
        return true;
    }
    const bool window = Same(a[0], "window");
    const size_t at = window ? 1 : 0;
    if (a.size() < at + 2) Fail("a width and a height");
    ForgetFilm();
    Film& film = F();
    film.width = static_cast<int32_t>(Number(a[at]));
    film.height = static_cast<int32_t>(Number(a[at + 1]));
    film.window = window;
    if (film.width < 640 || film.height < 360 || film.width > 7680 || film.height > 4320) Fail("640 x 360 to 7680 x 4320");
    Obj* canvas = Il2CppApi::Get().NewObject(RenderTexture.Get());
    CanvasCtor(canvas, film.width, film.height, 0, kArgb32, kSrgb);
    unity::Keep(canvas);
    film.canvas.Set(canvas);
    if (!CreateCanvas(canvas)) Fail("no canvas of this size");
    Obj* copy = Il2CppApi::Get().NewObject(Texture2D.Get());
    TextureCtor(copy, film.width, film.height, kRgba32, false, false);
    unity::Keep(copy);
    film.copy.Set(copy);
    if (window) return true;
    film.camera.Set(f.camera);
    SetTarget(f.camera, canvas);
    return true;
}

}  // namespace

bool FilmReady(std::string* error) { return sc_bindings.Resolve(error); }

std::vector<MoreCommand> FilmCommands() {
    return {{"canvas", 1, 3, 10, true, &Canvas, "canvas W H, canvas window W H, canvas off"}};
}

bool HasCanvas() { return static_cast<bool>(F().canvas.Get()); }

void StartFilm(const std::string& name, float rate) {
    Film& film = F();
    // The program on the other end may see who we are, but not act in our name.
    film.pipe = CreateFileW(L"\\\\.\\pipe\\sotf-complete-film", GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
    if (film.pipe == INVALID_HANDLE_VALUE) Fail("nobody takes the pictures: start tools/film_server.py");
    const std::string line = name + " " + std::to_string(film.width) + " " + std::to_string(film.height) + " " +
                             std::to_string(static_cast<int>(rate)) + "\n";
    if (!Send(film.pipe, line.data(), line.size())) Fail("the pipe is closed");
}

// The picture the camera drew last.
void FilmPicture() {
    Film& film = F();
    Obj* canvas = film.canvas.Get();
    Obj* copy = film.copy.Get();
    if (!canvas || !copy || film.pipe == INVALID_HANDLE_VALUE) return;
    if (film.window) CopyWindow(canvas);
    Obj* before = Active();
    SetActive(canvas);
    ReadPixels(copy, Rect{0, 0, static_cast<float>(film.width), static_cast<float>(film.height)}, 0, 0, false);
    SetActive(before);
    const uint8_t* pixels = Pixels(copy, 0);
    if (!pixels) Fail("the picture cannot be read");
    if (film.sent.valid() && !film.sent.get()) Fail("the pipe was closed");
    const size_t row = static_cast<size_t>(film.width) * 4, rows = static_cast<size_t>(film.height);
    film.picture.resize(row * rows);
    if (!film.window)
        memcpy(film.picture.data(), pixels, row * rows);
    else  // this one comes with the top row first
        for (size_t y = 0; y < rows; ++y) memcpy(film.picture.data() + y * row, pixels + (rows - 1 - y) * row, row);
    film.sent = std::async(std::launch::async, [&film] { return Send(film.pipe, film.picture.data(), film.picture.size()); });
}

void EndFilm() {
    Film& film = F();
    if (film.sent.valid()) film.sent.get();
    if (film.pipe != INVALID_HANDLE_VALUE) CloseHandle(film.pipe);
    film.pipe = INVALID_HANDLE_VALUE;
}

void ForgetFilm() {
    EndFilm();
    Film& film = F();
    if (Obj* camera = film.camera.Get(); camera && unity::Alive(camera)) SetTarget(camera, nullptr);
    if (Obj* canvas = film.canvas.Get(); canvas && unity::Alive(canvas)) {
        ReleaseCanvas(canvas);
        unity::Destroy(canvas);
    }
    if (Obj* copy = film.copy.Get(); copy && unity::Alive(copy)) unity::Destroy(copy);
    film.camera.Reset();
    film.canvas.Reset();
    film.copy.Reset();
    std::vector<uint8_t>().swap(film.picture);
}

}  // namespace sc::autopilot
