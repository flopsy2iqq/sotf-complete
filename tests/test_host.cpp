// host.h: from a started thread to ticking features, in a process of its own
// that looks like the game: its window class, its GameAssembly.dll.
#include "host.h"

#include "../src/features/speed_read_ahead.h"
#include "child_process.h"
#include "clock.h"
#include "fake_game.h"
#include "probe_feature.h"
#include "runner.h"
#include "settings.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

int g_updates = 0, g_quits = 0;
// The game's own function: long enough to be hooked, and not shared.
#pragma optimize("", off)
void StudioUpdate(Obj* self, const void* method) {
    if (self && method) g_updates += 1;
}
void ApplicationQuit(const void* method) {
    if (method) g_quits += 1;
    g_quits += static_cast<int>(GetTickCount64() == 0);
}
#pragma optimize("", on)

template <class F>
bool Pump(double seconds, F&& done) {
    const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(seconds * 1000);
    while (GetTickCount64() < end) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        if (done()) return true;
        Sleep(5);
    }
    return false;
}

// The process as the mod finds it, up to the moment the mod is attached.
struct Process {
    FakeGame game{{"FMOD_StudioSystem::Update", "UnityEngine.Application::Internal_ApplicationQuit"}};
    Obj* studio = nullptr;
    HWND window = nullptr;
    std::filesystem::path dir;
    uint8_t before[8];

    explicit Process(const std::string& settings = {}) {
        Fake()->defineMethod(Fake()->findClass("FMOD_StudioSystem"), "Update", "System.Void", "", false,
                             reinterpret_cast<void*>(&StudioUpdate));
        Fake()->defineMethod(Fake()->findClass("UnityEngine.Application"), "Internal_ApplicationQuit", "System.Void",
                             "", true, reinterpret_cast<void*>(&ApplicationQuit));
        Fake()->setReady(false);  // the window is there before the scripting runtime
        game.EnterWorld();
        studio = game.New("FMOD_StudioSystem");
        g_probe.Clear();

        const std::wstring cls = L"ScTestWndClass";
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.lpszClassName = cls.c_str();
        RegisterClassW(&wc);
        window = CreateWindowW(cls.c_str(), L"", 0, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
        REQUIRE(window != nullptr);
        host::Config config;
        config.exe = L"sc_tests.exe";
        config.windowClass = cls.c_str();
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        dir = std::filesystem::path(exe).parent_path() / L"sotf-complete";
        std::error_code ignored;
        std::filesystem::create_directories(dir, ignored);
        WriteAll(dir / L"sotf-complete.ini", "[test]\ntest_probe=on\n" + settings);
        host::StartForTest(config);
        CHECK(dir == host::ModDir());

        std::memcpy(before, reinterpret_cast<const void*>(&StudioUpdate), 8);
        CHECK(!Pump(0.8, [this] { return Attached(); }));  // waits for the runtime
        Fake()->setReady(true);
        REQUIRE(Pump(10, [this] { return Attached(); }));
    }
    ~Process() {
        host::ForgetForTest();
        DestroyWindow(window);
    }
    bool Attached() const { return std::memcmp(before, reinterpret_cast<const void*>(&StudioUpdate), 8) != 0; }
    // The way every frame goes.
    void Update(int times = 1) {
        void (*volatile update)(Obj*, const void*) = &StudioUpdate;
        for (int i = 0; i < times; ++i) update(studio, &game);
    }
};

void RunChild(const char* name) {
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const auto dir = std::filesystem::path(exe).parent_path() / L"sotf-complete";
    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
    CHECK_EQ(RunChildTest(name), 0);
    std::filesystem::remove_all(dir, ignored);
}

double g_seconds = 0;

}  // namespace

TEST(Child_HostAttachesAndTicks) {
    Process p;
    FakeGame& game = p.game;
    p.Update(5);
    CHECK_EQ(g_updates, 5);
    CHECK_EQ(host::Ticks(), 5u);
    CHECK_EQ(g_probe.ticks, 5);
    CHECK(runner::StatusOf(g_probe).state == runner::State::kRunning);

    // The core meets something it does not know: the game goes on.
    game.On("TheForest.Utils.LocalPlayer::get_CurrentView", [](Call&) { *reinterpret_cast<volatile int*>(8) = 1; });
    p.Update(3);
    CHECK_EQ(g_updates, 8);
    CHECK_EQ(g_probe.ticks, 5);
    CHECK_EQ(g_probe.resets, 1);

    host::ForgetForTest();
    CHECK(!p.Attached());
    std::ifstream log(p.dir / L"sotf-complete.log");
    const std::string text((std::istreambuf_iterator<char>(log)), std::istreambuf_iterator<char>());
    CHECK(text.find("host: attached at") != text.npos);
    CHECK(text.find("test_probe: on") != text.npos);
    CHECK(text.find("switched off for this session") != text.npos);
}

TEST(Child_HostForgivesExceptionsThatAreFarApart) {
    Process p;
    g_seconds = 1000;
    SetRealSecondsForTest([] { return g_seconds; });
    p.Update();
    bool bad = false;
    p.game.On("TheForest.Utils.LocalPlayer::get_CurrentView", [&](Call& c) {
        if (bad) p.game.Throw("NullReferenceException");
        c.Return<int32_t>(2);
    });
    const auto frames = [&](int count, bool fail) {
        bad = fail;
        const int before = g_probe.ticks;
        for (int i = 0; i < count; ++i) {
            g_seconds += 0.02;
            p.Update();
        }
        return g_probe.ticks - before;
    };
    for (int i = 0; i < 15; ++i) {  // a long evening
        frames(1, true);
        CHECK_EQ(frames(10, false), 10);
        g_seconds += 12;
    }
    CHECK_EQ(frames(9, true), 0);
    CHECK_EQ(frames(5, false), 5);
    CHECK_EQ(frames(1, true), 0);  // the tenth in a short time
    CHECK_EQ(frames(5, false), 0);
}

// Alt+F4 right after a click on the settings page.
TEST(Child_HostWritesTheSettingsWhenTheGameQuits) {
    Process p;
    p.Update(3);
    settings::SetOption(g_probe.amount, 0.3);
    p.Update(1);
    void (*volatile quit)(const void*) = &ApplicationQuit;
    quit(&p);
    CHECK_EQ(g_quits, 1);
    CHECK(ReadAll(p.dir / L"sotf-complete.ini").find("test_probe.amount=0.3") != std::string::npos);
}

namespace {
// Whether read_ahead has begun before the game has called the mod for the first
// time, and whether its first tick goes on with that.
void ReadsEarly(const std::string& settings, bool wanted) {
    TempDir temp(L"host_early");
    const auto data = temp.Write(L"a.assets", std::string(1 << 20, 'a'));
    WIN32_FILE_ATTRIBUTE_DATA d;
    REQUIRE(GetFileAttributesExW(data.c_str(), GetFileExInfoStandard, &d));
    speed::FileRead file;
    file.path = data.wstring();
    file.size = 1 << 20;
    file.written = static_cast<uint64_t>(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime;
    speed::ReadPlan plan;
    plan.files.push_back(file);
    plan.parts.push_back({0, 0, 1 << 20});
    speed::Surroundings around;
    around.plan = temp.Write(L"plan.txt", speed::PlanText(plan)).wstring();
    around.game = temp.Str();
    around.movingHead = true;
    around.leave = 0;
    speed::SetSurroundingsForTest(&around);
    Process p(settings);
    const auto lines = [&] {
        const std::string log = ReadAll(p.dir / L"sotf-complete.log");
        int n = 0;
        for (size_t at = 0; (at = log.find("read_ahead: a world reads", at)) != log.npos; ++at) ++n;
        return n;
    };
    CHECK_EQ(lines(), wanted ? 1 : 0);
    p.game.LeaveWorld();
    for (int i = 0; i < 40; ++i) {
        p.Update();
        Sleep(50);  // the menu rests for a second, and then it would begin anew
    }
    CHECK_EQ(lines(), wanted ? 1 : 0);
    speed::SetSurroundingsForTest(nullptr);
}
}  // namespace
TEST(Child_HostReadsAheadBeforeTheFirstTick) { ReadsEarly("", true); }
TEST(Child_HostReadsNothingAheadWhenThatIsOff) { ReadsEarly("[speed]\nread_ahead=off\n", false); }
TEST(Host_ReadsAheadBeforeTheFirstTick) {
    RunChild("Child_HostReadsAheadBeforeTheFirstTick");
    RunChild("Child_HostReadsNothingAheadWhenThatIsOff");
}

TEST(Host_AttachesAndTicksInAProcessLikeTheGame) {RunChild("Child_HostAttachesAndTicks"); }
TEST(Host_WritesTheSettingsWhenTheGameQuits) { RunChild("Child_HostWritesTheSettingsWhenTheGameQuits"); }
TEST(Host_IsOnlySwitchedOffByManyExceptionsInAShortTime) { RunChild("Child_HostForgivesExceptionsThatAreFarApart"); }

TEST(Host_DoesNothingInAnotherProgram) {
    host::StartForTest({});  // this is not SonsOfTheForest.exe
    CHECK(host::GameDir().empty());
    CHECK_EQ(host::Ticks(), 0u);
}
