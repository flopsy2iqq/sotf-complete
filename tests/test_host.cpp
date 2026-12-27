// host.h: from a started thread to ticking features, in a process of its own
// that looks like the game: its window class, its GameAssembly.dll.
#include "host.h"

#include "child_process.h"
#include "fake_game.h"
#include "probe_feature.h"
#include "runner.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

int g_updates = 0;
// The game's own function: long enough to be hooked, and not shared.
#pragma optimize("", off)
void StudioUpdate(Obj* self, const void* method) {
    if (self && method) g_updates += 1;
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

}  // namespace

TEST(Child_HostAttachesAndTicks) {
    FakeGame game({"FMOD_StudioSystem::Update"});
    Fake()->defineMethod(Fake()->findClass("FMOD_StudioSystem"), "Update", "System.Void", "", false,
                         reinterpret_cast<void*>(&StudioUpdate));
    Fake()->setReady(false);  // the window is there before the scripting runtime
    game.EnterWorld();
    Obj* studio = game.New("FMOD_StudioSystem");
    g_probe.Clear();

    const std::wstring cls = L"ScTestWndClass";
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = cls.c_str();
    RegisterClassW(&wc);
    const HWND window = CreateWindowW(cls.c_str(), L"", 0, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
    REQUIRE(window != nullptr);
    host::Config config;
    config.exe = L"sc_tests.exe";
    config.windowClass = cls.c_str();
    host::StartForTest(config);
    const std::filesystem::path dir = host::ModDir();
    std::error_code ignored;
    std::filesystem::create_directories(dir, ignored);
    WriteAll(dir / L"sotf-complete.ini", "[test]\ntest_probe=on\n");

    uint8_t before[8];
    std::memcpy(before, reinterpret_cast<const void*>(&StudioUpdate), 8);
    const auto attached = [&] { return std::memcmp(before, reinterpret_cast<const void*>(&StudioUpdate), 8) != 0; };
    CHECK(!Pump(0.8, attached));  // waits for the runtime
    Fake()->setReady(true);
    REQUIRE(Pump(10, attached));

    // The way every frame goes.
    void (*volatile update)(Obj*, const void*) = &StudioUpdate;
    for (int i = 0; i < 5; ++i) update(studio, &game);
    CHECK_EQ(g_updates, 5);
    CHECK_EQ(host::Ticks(), 5u);
    CHECK_EQ(g_probe.ticks, 5);
    CHECK(runner::StatusOf(g_probe).state == runner::State::kRunning);

    // The core meets something it does not know: the game goes on.
    game.On("TheForest.Utils.LocalPlayer::get_CurrentView", [](Call&) { *reinterpret_cast<volatile int*>(8) = 1; });
    for (int i = 0; i < 3; ++i) update(studio, &game);
    CHECK_EQ(g_updates, 8);
    CHECK_EQ(g_probe.ticks, 5);
    CHECK_EQ(g_probe.resets, 1);

    host::ForgetForTest();
    CHECK(!attached());
    DestroyWindow(window);
    std::ifstream log(dir / L"sotf-complete.log");
    const std::string text((std::istreambuf_iterator<char>(log)), std::istreambuf_iterator<char>());
    CHECK(text.find("host: attached at") != text.npos);
    CHECK(text.find("test_probe: on") != text.npos);
    CHECK(text.find("switched off for this session") != text.npos);
}

TEST(Host_AttachesAndTicksInAProcessLikeTheGame) {
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const auto dir = std::filesystem::path(exe).parent_path() / L"sotf-complete";
    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
    CHECK_EQ(RunChildTest("Child_HostAttachesAndTicks"), 0);
    std::filesystem::remove_all(dir, ignored);
}

TEST(Host_DoesNothingInAnotherProgram) {
    host::StartForTest({});  // this is not SonsOfTheForest.exe
    CHECK(host::GameDir().empty());
    CHECK_EQ(host::Ticks(), 0u);
}
