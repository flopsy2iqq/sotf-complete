#include "loading.h"

#include <windows.h>

#include <winioctl.h>

#include <algorithm>
#include <cstdio>

#include "bind.h"
#include "log.h"

namespace sc {

struct LoadedScene {
    int32_t handle;  // 0: no such scene is there
};
SC_VALUE_TYPE(LoadedScene, "UnityEngine.SceneManagement.Scene", 4);

namespace loading {
namespace {

SC_BINDINGS("core: loading");
SC_CLASS(LoadScene, "Sons.Loading", "LoadScene");
SC_METHOD(IsLoading, LoadScene, "static System.Boolean get_IsLoading()", bool());
SC_CLASS(SceneManager, "UnityEngine.SceneManagement", "SceneManager");
SC_METHOD(SceneByName, SceneManager, "static UnityEngine.SceneManagement.Scene GetSceneByName(System.String)",
          LoadedScene(Obj*));

// The scene with the loading screen of a world. The title has none.
constexpr const char* kLoadingScreen = "SonsMainLoading";
// The title's loader ends before the one of the loading screen begins.
constexpr double kHandOver = 1;
// Seconds after the loader is done in which the world has to be seen.
constexpr double kPatience = 300;

// What has been read so far, by this process and from the disk the game is on.
struct Counters {
    uint64_t process = 0;             // bytes, whether from memory or from the disk
    bool known = false;               // the disk tells what follows
    int64_t disk = 0;                 // bytes, by anybody
    int64_t idle = 0, time = 0;       // units of 100 ns
};

HANDLE OpenDisk() {
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (exe[1] != L':') return INVALID_HANDLE_VALUE;
    const wchar_t name[] = {L'\\', L'\\', L'.', L'\\', exe[0], L':', 0};
    // Without any right to its contents: that needs no administrator.
    return CreateFileW(name, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
}

Counters Count() {
    Counters c;
    IO_COUNTERS io{};
    if (GetProcessIoCounters(GetCurrentProcess(), &io)) c.process = io.ReadTransferCount;
    static const HANDLE disk = OpenDisk();
    DISK_PERFORMANCE p{};
    DWORD n = 0;
    if (disk != INVALID_HANDLE_VALUE &&
        DeviceIoControl(disk, IOCTL_DISK_PERFORMANCE, nullptr, 0, &p, sizeof(p), &n, nullptr)) {
        c.known = true;
        c.disk = p.BytesRead.QuadPart;
        c.idle = p.IdleTime.QuadPart;
        c.time = p.QueryTime.QuadPart;
    }
    return c;
}

struct State {
    int known = 0;  // 0 not looked up, 1 fine, -1 this version of the game has another loader
    What now = What::kNothing;
    double since = 0, done = -1;  // done: when the loader said so, the world may not be seen yet
    bool busy = false;
    uint64_t firstFrame = 0;
    Counters before;
    std::string notes;
    ManagedRef name;
};
State& S() {
    static auto* s = new State();
    return *s;
}

bool LoadingScreen() {
    State& s = S();
    if (!s.name.Get()) s.name.Set(Il2CppApi::Get().NewString(kLoadingScreen));
    return SceneByName(s.name.Get()).handle != 0;
}

void Tell(const Frame& f) {
    const State& s = S();
    const Counters c = Count();
    const auto mb = [](uint64_t bytes) { return static_cast<unsigned long long>(bytes >> 20); };
    char disk[128] = "";
    const int64_t time = c.time - s.before.time;
    if (c.known && s.before.known && time > 0)
        std::snprintf(disk, sizeof(disk), ", %llu MB from the disk, which was busy for %.0f %% of the time",
                      mb(static_cast<uint64_t>(std::max<int64_t>(c.disk - s.before.disk, 0))),
                      std::clamp(100 - 100 * static_cast<double>(c.idle - s.before.idle) / static_cast<double>(time), 0.0,
                                 100.0));
    const double loader = s.done - s.since;
    if (s.now == What::kWorld)
        LOGI("loading: the world took %.1f s and was seen %.1f s later; %llu frames, %llu MB read%s; %s", loader,
             f.now - s.done, static_cast<unsigned long long>(f.number - s.firstFrame), mb(c.process - s.before.process),
             disk, s.notes.empty() ? "as the game does it" : s.notes.c_str());
    else
        LOGI("loading: the menu took %.1f s; %llu MB read%s%s%s", loader, mb(c.process - s.before.process), disk,
             s.notes.empty() ? "" : "; ", s.notes.c_str());
}

}  // namespace

void Update(const Frame& f) {
    State& s = S();
    if (s.known == 0) {
        std::string why;
        s.known = sc_bindings.Resolve(&why) ? 1 : -1;
        if (s.known < 0) LOGW("loading: the loader is not known in this version of the game: %s", why.c_str());
    }
    if (s.known < 0) return;
    const bool busy = s.busy = IsLoading();
    if (s.now == What::kNothing) {
        // In a world it loads caves and bunkers, and nobody waits for them.
        if (!busy || f.place != Place::kMenu) return;
        s.now = What::kMenu;
        s.since = f.now;
        s.done = -1;
        s.firstFrame = f.number;
        s.before = Count();
        s.notes.clear();
    }
    if (busy) s.done = -1;
    else if (s.done < 0) s.done = f.now;
    if (s.now == What::kMenu && busy && f.place == Place::kMenu && LoadingScreen()) s.now = What::kWorld;
    if (busy) return;
    if (s.now == What::kWorld) {
        if (f.InWorld() && !f.unseen) Tell(f);
        else if (f.now - s.done < kPatience) return;
        else LOGW("loading: %.0f s after the loader was done there is no world", kPatience);
    } else {
        if (f.now - s.done < kHandOver) return;
        Tell(f);
    }
    s.now = What::kNothing;
}

What Now() { return S().now; }
bool Busy() { return S().busy; }

void Note(const std::string& text) {
    std::string& notes = S().notes;
    if (!notes.empty()) notes += ", ";
    notes += text;
}

void ForgetForTest() { S() = State(); }

}  // namespace loading
}  // namespace sc
