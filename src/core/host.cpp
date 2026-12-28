#include "host.h"

#include <atomic>

#include "clock.h"
#include "compat.h"
#include "diag_util.h"
#include "events.h"
#include "guard.h"
#include "hitches.h"
#include "loading.h"
#include "log.h"
#include "module_version.h"
#include "quality.h"
#include "runner.h"
#include "settings.h"
#include "unity.h"
#include "warm.h"
#include "world.h"

namespace sc::host {
namespace {

SC_BINDINGS("core: tick");
SC_CLASS(StudioSystem, "", "FMOD_StudioSystem");
SC_METHOD(StudioUpdate, StudioSystem, "System.Void Update()", void(Obj*));
SC_CLASS(Application, "UnityEngine", "Application");
SC_OPTIONAL_METHOD(ApplicationQuit, Application, "static System.Void Internal_ApplicationQuit()", void());

constexpr DWORD kPollMs = 250;
constexpr DWORD kGiveUpMs = 15 * 60 * 1000;    // a first start from a slow disk takes minutes
constexpr DWORD kFirstTickMs = 3 * 60 * 1000;  // after attaching
constexpr int kMostStrikes = 10;
constexpr double kForgiven = 10;  // seconds without an exception, and the ones before do not count

struct State {
    Config config;
    std::wstring gameDir;
    std::atomic<int> attach{static_cast<int>(Attach::kNotYet)};
    std::atomic<uint64_t> ticks{0};
    InlineHook hook;
    events::Hook<void()> quit;
    bool started = false;   // the first tick has been
    bool broken = false;    // the core itself failed; pass everything through
    bool inside = false;
    bool wasInWorld = false;
    DWORD thread = 0;
    int strikes = 0;         // exceptions of the core, each soon after the one before
    double faultAt = -1e9;   // the last one, in RealSeconds
    double busyMs = 0;       // what all of the mod took in the last tick
};
State& S() {
    static auto* s = new State();  // never destroyed: the hook may outlive the statics
    return *s;
}

std::wstring PathOf(HMODULE module) {
    wchar_t path[1024] = {};
    const DWORD n = GetModuleFileNameW(module, path, static_cast<DWORD>(std::size(path)));
    return n && n < std::size(path) ? std::wstring(path, n) : std::wstring();
}

void FirstTick() {
    State& s = S();
    s.started = true;
    s.thread = GetCurrentThreadId();
    settings::Open(ModDir() + L"\\sotf-complete.ini");
    compat::Detect(s.gameDir);
    std::string mods;
    for (const std::string& m : compat::Mods()) mods += (mods.empty() ? "" : ", ") + m;
    LOGI("other mods: %s%s", mods.empty() ? "none" : mods.c_str(),
         compat::SotfDlssgLoaded() ? "; sotf-dlssg is installed" : "");
    std::string why;
    if (!unity::Ready(&why) || !world::Ready(&why)) {
        s.broken = true;
        LOGE("this version of the game is not known to the mod, nothing is changed: %s", why.c_str());
        return;
    }
    LOGI("%zu features", Feature::All().size());
}

void Frame_() {
    State& s = S();
    if (!s.started) FirstTick();
    if (s.broken) return;
    LARGE_INTEGER before, after, perSecond;
    QueryPerformanceFrequency(&perSecond);
    QueryPerformanceCounter(&before);
    Frame frame;
    world::Fill(&frame);
    loading::Update(frame);
    // Whoever looks at a loading screen sees no hitch.
    if (loading::Now() == loading::What::kWorld) frame.unseen = true;
    hitches::Update(frame, s.busyMs);
    if (settings::Poll(frame.now)) runner::SettingsChanged();
    if (s.wasInWorld && frame.place == Place::kMenu) {
        LOGI("left the world");
        world::Reset();
    } else if (!s.wasInWorld && frame.InWorld()) {
        LOGI("entered a world as %s", frame.role == Role::kSingle   ? "a single player"
                                      : frame.role == Role::kServer ? "the host"
                                                                    : "a guest");
        // Not in the menu: the gigabytes that a world reads would push it out again.
        warm::Start();
    }
    if (frame.place != Place::kLoading) s.wasInWorld = frame.InWorld();
    frame.tier = quality::Update(frame);
    if (settings::UsePreset(frame.tier)) runner::SettingsChanged();
    const auto taken = [&] {
        QueryPerformanceCounter(&after);
        return static_cast<double>(after.QuadPart - before.QuadPart) * 1000 / static_cast<double>(perSecond.QuadPart);
    };
    runner::NoteCoreCost(taken());
    runner::Tick(frame);
    s.busyMs = taken();
}

void Tick() {
    State& s = S();
    ++s.ticks;
    if (s.broken || s.inside || (s.thread && s.thread != GetCurrentThreadId())) return;
    s.inside = true;
    const GuardResult r = Guarded(&Frame_);
    s.inside = false;
    if (r) return;
    // Features are guarded one by one, so this is the core. One C# exception
    // may be a bad moment; a crash, or the tenth in short order, is a game we do
    // not know.
    LOG_LIMITED(Error, 10, "core: %s", r.what.c_str());
    const double now = RealSeconds();
    if (now - s.faultAt > kForgiven) s.strikes = 0;
    s.faultAt = now;
    if (r.fault != Fault::kCrash && ++s.strikes < kMostStrikes) return;
    s.broken = true;
    LOGE("the mod is switched off for this session");
    Guarded([] { runner::ResetAll("the core failed"); });
}

void DetourUpdate(Obj* self, const void* method) {
    // Before the game's own update: what features tell FMOD goes out with it.
    Tick();
    reinterpret_cast<void (*)(Obj*, const void*)>(S().hook.Original())(self, method);
}

// The engine calls this once, when it is certain that the game ends, whichever
// way the player went. No tick comes after it.
void DetourQuit(const void* method) {
    S().quit.Original()(method);
    Guarded([] { settings::Flush(); });
}

// ---- Getting onto the main thread

LRESULT CALLBACK OnMessage(int code, WPARAM w, LPARAM l) {
    State& s = S();
    if (code >= 0 && s.attach == static_cast<int>(Attach::kNotYet)) {
        if (const HMODULE game = GetModuleHandleW(L"GameAssembly.dll")) s.attach = static_cast<int>(TryAttach(game));
    }
    return CallNextHookEx(nullptr, code, w, l);
}

struct FindWindowJob {
    const wchar_t* cls;
    HWND found;
};
BOOL CALLBACK OnWindow(HWND window, LPARAM l) {
    auto* job = reinterpret_cast<FindWindowJob*>(l);
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    wchar_t cls[64] = {};
    if (process != GetCurrentProcessId() || !GetClassNameW(window, cls, 64) || wcscmp(cls, job->cls) != 0) return TRUE;
    job->found = window;
    return FALSE;
}

void WaitAndAttach() {
    State& s = S();
    const ULONGLONG start = GetTickCount64();
    HWND window = nullptr;
    HHOOK hook = nullptr;
    while (s.attach == static_cast<int>(Attach::kNotYet)) {
        if (GetTickCount64() - start > kGiveUpMs) {
            LOGE("host: the game's scripting runtime did not come up; the mod stays out");
            break;
        }
        Sleep(kPollMs);
        if (!GetModuleHandleW(L"GameAssembly.dll")) continue;
        if (window && !IsWindow(window)) {  // Unity makes its window anew when the display changes
            if (hook) UnhookWindowsHookEx(hook);
            hook = nullptr;
            window = nullptr;
        }
        if (!window) {
            FindWindowJob job{s.config.windowClass, nullptr};
            EnumWindows(&OnWindow, reinterpret_cast<LPARAM>(&job));
            window = job.found;
            if (!window) continue;
        }
        if (!hook) {
            hook = SetWindowsHookExW(WH_GETMESSAGE, &OnMessage, nullptr, GetWindowThreadProcessId(window, nullptr));
            if (!hook) {
                LOGE("host: the message hook was refused, error %lu; the mod stays out", GetLastError());
                break;
            }
        }
        PostMessageW(window, WM_NULL, 0, 0);
    }
    if (hook) UnhookWindowsHookEx(hook);
    if (s.attach != static_cast<int>(Attach::kDone)) return;
    for (DWORD waited = 0; waited < kFirstTickMs; waited += kPollMs) {
        if (s.ticks != 0) return;
        Sleep(kPollMs);
    }
    LOGW("host: attached, but the game has not called FMOD_StudioSystem.Update for %lu s: features do not run",
         kFirstTickMs / 1000);
}

DWORD WINAPI HostThread(void*) {
    try {
        const std::wstring log = ModDir() + L"\\sotf-complete.log";
        LogKeep(log, 5);
        LogOpen(log, LogLevel::Info);
        LOGI("sotf-complete %s, game %s", SC_VERSION, ModuleVersionText(GetModuleHandleW(L"UnityPlayer.dll")).c_str());
        for (void (*work)() : Early::All()) {
            const GuardResult r = Guarded(work);
            if (!r) LOGW("host: %s", r.what.c_str());
        }
        WaitAndAttach();
    } catch (...) {
        // Out of memory, say. The game goes on without the mod.
    }
    return 0;
}

void StartWith(const Config& config) {
    const std::wstring exe = PathOf(nullptr);
    const size_t sep = exe.find_last_of(L'\\');
    if (sep == std::wstring::npos || _wcsicmp(exe.c_str() + sep + 1, config.exe) != 0) return;
    State& s = S();
    s.config = config;
    s.gameDir = exe.substr(0, sep);
    if (const HANDLE t = CreateThread(nullptr, 0, &HostThread, nullptr, 0, nullptr)) CloseHandle(t);
}

}  // namespace

Early::Early(void (*work)()) { All().push_back(work); }
std::vector<void (*)()>& Early::All() {
    static auto* list = new std::vector<void (*)()>();
    return *list;
}

void Start(HMODULE self) {
    DisableThreadLibraryCalls(self);
    StartWith(Config{});
}

Attach TryAttach(HMODULE gameAssembly) {
    State& s = S();
    Attach result = Attach::kFailed;
    std::string why;
    const GuardResult r = Guarded([&] {
        Il2CppApi& api = Il2CppApi::Get();
        if (!api.Bind(gameAssembly, &why)) return;
        if (!api.RuntimeReady()) {
            result = Attach::kNotYet;
            return;
        }
        if (!sc_bindings.Resolve(&why)) return;
        void* target = StudioUpdate.Address();
        if (!s.hook.Install(target, reinterpret_cast<void*>(&DetourUpdate), &why)) return;
        LOGI("host: attached at %s%s", ShortAddressText(target).c_str(),
             s.hook.Chained() ? ", chained before another mod" : "");
        result = Attach::kDone;
        std::string noQuit;
        if (!s.quit.Place(ApplicationQuit, &DetourQuit, "a setting changed just before has to reach the file", &noQuit))
            LOGW("host: a setting changed in the last half second before the game quits may be lost: %s", noQuit.c_str());
    });
    if (!r) why = r.what;
    if (result == Attach::kFailed) LOGE("host: cannot attach, the mod stays out: %s", why.c_str());
    return result;
}

const std::wstring& GameDir() { return S().gameDir; }
std::wstring ModDir() { return S().gameDir + L"\\sotf-complete"; }
uint64_t Ticks() { return S().ticks; }

void StartForTest(const Config& config) { StartWith(config); }

void ForgetForTest() {
    State& s = S();
    s.hook.Remove();
    s.quit.Remove();
    s.attach = static_cast<int>(Attach::kNotYet);
    s.ticks = 0;
    s.started = s.broken = s.inside = s.wasInWorld = false;
    s.thread = 0;
    s.strikes = 0;
    s.faultAt = -1e9;
}

}  // namespace sc::host
