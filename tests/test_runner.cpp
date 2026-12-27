// runner.h: which features run, how often, and what happens when one fails.
#include "runner.h"

#include <fstream>
#include <iterator>

#include "fake_game.h"
#include "probe_feature.h"
#include "temp_dir.h"
#include "test_framework.h"

namespace sc_test {
Probe g_probe({.id = "test_probe",
               .section = "test",
               .mode = sc::Mode::kOff,
               .title = {"A probe", "Проба"},
               .help = {"For the tests", "Для тестов"},
               .yields = {sc::compat::kRealFog}});
Probe g_hostProbe({.id = "test_host", .section = "test", .kind = sc::Kind::kHost, .mode = sc::Mode::kOff});
Probe g_menuProbe({.id = "test_menu", .section = "test", .mode = sc::Mode::kOff, .interval = 1, .inMenu = true,
                   .always = true, .hidden = true});
}  // namespace sc_test

using namespace sc;
using namespace sc_test;

namespace {

double g_clock = 0;

struct Setup {
    FakeGame game;
    explicit Setup(const char* only) {
        for (Probe* p : {&g_probe, &g_hostProbe, &g_menuProbe}) p->Clear();
        g_clock = 1000;
        runner::SetClockForTest([] { return g_clock; });
        game.Only(only);
    }
};
runner::State StateOf(const Feature& f) { return runner::StatusOf(f).state; }

}  // namespace

TEST(Runner_AFeatureRunsInAWorldAndIsResetWhenItEnds) {
    Setup s("test_probe");
    s.game.Ticks(3);
    CHECK_EQ(g_probe.ticks, 0);
    CHECK(StateOf(g_probe) == runner::State::kWaiting);
    s.game.EnterWorld();
    s.game.Ticks(3);
    CHECK_EQ(g_probe.ticks, 3);
    CHECK_EQ(g_probe.resolves, 1);
    CHECK_EQ(g_probe.resets, 0);
    CHECK(StateOf(g_probe) == runner::State::kRunning);
    CHECK(StateOf(g_hostProbe) == runner::State::kOff);
    s.game.LeaveWorld();
    s.game.Ticks(3);
    CHECK_EQ(g_probe.resets, 1);  // once
    s.game.EnterWorld();
    s.game.Ticks(1);
    CHECK_EQ(g_probe.ticks, 4);
    CHECK_EQ(g_probe.resolves, 1);
}

TEST(Runner_SwitchingOffResetsAndSwitchingOnGoesOn) {
    Setup s("test_probe");
    s.game.EnterWorld();
    s.game.Ticks(1);
    settings::SetMode(g_probe, Mode::kOff);
    runner::SettingsChanged();
    s.game.Ticks(2);
    CHECK_EQ(g_probe.resets, 1);
    CHECK_EQ(g_probe.ticks, 1);
    settings::SetMode(g_probe, Mode::kOn);
    runner::SettingsChanged();
    s.game.Ticks(1);
    CHECK_EQ(g_probe.ticks, 2);
    settings::Get().enabled.Set("off");  // the whole mod
    runner::SettingsChanged();
    s.game.Ticks(1);
    CHECK(StateOf(g_probe) == runner::State::kOff);
    CHECK_EQ(g_probe.resets, 2);
}

TEST(Runner_AutoGivesWayToAModThatDoesTheSameAndOnDoesNot) {
    Setup s("test_probe");
    compat::SetModsForTest({"RealFog.dll"});
    s.game.EnterWorld();
    settings::SetMode(g_probe, Mode::kAuto);
    s.game.Ticks(1);
    CHECK(StateOf(g_probe) == runner::State::kYields);
    CHECK(runner::StatusOf(g_probe).reason == "to RealFog");
    settings::SetMode(g_probe, Mode::kOn);
    runner::SettingsChanged();
    s.game.Ticks(1);
    CHECK(StateOf(g_probe) == runner::State::kRunning);
}

TEST(Runner_AHostFeatureIsOffForAGuest) {
    Setup s("test_host");
    s.game.EnterWorld();
    s.game.frame.role = Role::kClient;
    s.game.Ticks(2);
    CHECK(StateOf(g_hostProbe) == runner::State::kNotHost);
    CHECK_EQ(g_hostProbe.ticks, 0);
    s.game.frame.role = Role::kServer;
    s.game.Ticks(2);
    CHECK_EQ(g_hostProbe.ticks, 2);
    s.game.frame.role = Role::kClient;
    s.game.Ticks(1);
    CHECK_EQ(g_hostProbe.resets, 1);
}

TEST(Runner_WhatCannotBeResolvedSaysWhyAndStaysOff) {
    Setup s("test_probe");
    g_probe.refuse = "Fog.tint not found";
    s.game.EnterWorld();
    s.game.Ticks(5);
    CHECK(StateOf(g_probe) == runner::State::kUnavailable);
    CHECK(runner::StatusOf(g_probe).reason == "Fog.tint not found");
    CHECK_EQ(g_probe.ticks, 0);
    CHECK_EQ(g_probe.resolves, 1);
}

TEST(Runner_AnExceptionRestsThreeAreTheEnd) {
    Setup s("test_probe");
    s.game.EnterWorld();
    g_probe.onTick = [&](const Frame&) { s.game.Throw("NullReferenceException"); };
    s.game.Ticks(1);
    CHECK(StateOf(g_probe) == runner::State::kResting);
    CHECK_EQ(g_probe.resets, 1);
    s.game.Ticks(3, 1);
    CHECK_EQ(g_probe.ticks, 1);  // resting
    s.game.Ticks(1, 3);
    CHECK_EQ(g_probe.ticks, 2);
    s.game.Ticks(1, 6);
    CHECK_EQ(g_probe.ticks, 3);
    CHECK(StateOf(g_probe) == runner::State::kFailed);
    s.game.Ticks(5, 6);
    CHECK_EQ(g_probe.ticks, 3);
    CHECK(runner::StatusOf(g_probe).reason == "NullReferenceException");
    // Off and on again is a new chance.
    g_probe.onTick = nullptr;
    settings::SetMode(g_probe, Mode::kOff);
    runner::SettingsChanged();
    s.game.Ticks(1);
    settings::SetMode(g_probe, Mode::kOn);
    runner::SettingsChanged();
    s.game.Ticks(1);
    CHECK(StateOf(g_probe) == runner::State::kRunning);
}

TEST(Runner_ACrashSwitchesOffAtOnceAndLeavesTheOthersAlone) {
    Setup s("test_probe");
    settings::SetMode(g_hostProbe, Mode::kOn);
    s.game.EnterWorld();
    g_probe.onTick = [](const Frame&) { *reinterpret_cast<volatile int*>(8) = 1; };
    g_probe.onReset = [&] { s.game.Throw("reset fails too"); };
    s.game.Ticks(4);
    CHECK(StateOf(g_probe) == runner::State::kFailed);
    CHECK_EQ(g_probe.ticks, 1);
    CHECK_EQ(g_probe.resets, 1);
    CHECK_EQ(g_hostProbe.ticks, 4);
}

TEST(Runner_AnIntervalIsKeptAndTheMenuOnlyForThoseWhoWantIt) {
    Setup s("test_menu");
    s.game.Ticks(100, 0.1f);  // ten seconds in the menu
    CHECK(g_menuProbe.ticks >= 9 && g_menuProbe.ticks <= 11);
}

// A feature that moves something by frame.dt must not become slower because it
// runs less often.
TEST(Runner_DtIsTheTimeSinceTheFeaturesOwnLastTick) {
    Setup s("test_menu");
    float sum = 0, game = 0;
    g_menuProbe.onTick = [&](const Frame& f) { sum += f.dt, game += f.gameDt; };
    s.game.Ticks(101, 0.1f);
    CHECK(sum > 8.9f && sum < 10.2f);
    CHECK_EQ(sum, game);
    s.game.Only("test_probe");
    s.game.EnterWorld();
    float first = 0;
    g_probe.onTick = [&](const Frame& f) { first = f.dt; };
    s.game.Ticks(1, 0.02f);
    CHECK_EQ(first, 0.02f);  // not the time it was off
}

TEST(Runner_ADearFeatureRunsLessOften) {
    Setup s("test_probe");
    s.game.EnterWorld();
    g_probe.onTick = [](const Frame&) { g_clock += 0.0005; };  // half a millisecond
    const auto seconds = [&](int count) {
        g_probe.ticks = 0;
        for (int i = 0; i < count * 100; ++i) {
            g_clock += 0.0095;
            s.game.Ticks(1, 0.01f);
        }
    };
    seconds(8);  // two of them while the world comes up, which nobody sees and nobody counts
    CHECK(g_probe.ticks > 700);
    CHECK(runner::StatusOf(g_probe).averageMs > 0.4f);
    seconds(10);
    CHECK(g_probe.ticks < 300);
    seconds(6);
    CHECK(runner::StatusOf(g_probe).averageMs < runner::kThrottleMs);
    CHECK(runner::TotalMs() < runner::kBudgetMs);
}

TEST(Runner_SuspendStopsAllButThoseThatGoOnAlways) {
    Setup s("test_probe");
    settings::SetMode(g_menuProbe, Mode::kOn);
    s.game.EnterWorld();
    s.game.Ticks(2, 1);
    runner::Suspend(true);
    s.game.Ticks(3, 1.1f);
    CHECK_EQ(g_probe.ticks, 2);
    CHECK_EQ(g_probe.resets, 1);
    CHECK_EQ(g_menuProbe.ticks, 5);
    runner::Suspend(false);
    s.game.Ticks(1, 1);
    CHECK_EQ(g_probe.ticks, 3);
}

TEST(Runner_WhatGoesOnAlwaysIsNeverSlowedDown) {
    Setup s("test_menu");
    g_menuProbe.onTick = [](const Frame&) { g_clock += 0.002; };  // it moves the camera; a skipped frame would show
    s.game.EnterWorld();
    for (int i = 0; i < 1000; ++i) {
        g_clock += 0.01;
        s.game.Ticks(1, 1.01f);
    }
    CHECK_EQ(g_menuProbe.ticks, 1000);
    CHECK(runner::StatusOf(g_menuProbe).averageMs > runner::kThrottleMs);
}

TEST(Runner_DearFirstTicksTakeTurns) {
    Setup s("test_probe");
    settings::SetMode(g_hostProbe, Mode::kOn);
    settings::SetMode(g_menuProbe, Mode::kOn);
    const auto dear = [](const Frame&) { g_clock += 0.005; };
    g_probe.onTick = g_hostProbe.onTick = g_menuProbe.onTick = dear;
    s.game.EnterWorld();
    s.game.Ticks(1);
    CHECK_EQ(g_probe.ticks + g_hostProbe.ticks, 1);
    CHECK_EQ(g_menuProbe.ticks, 1);  // the one that always runs waits for nobody
    s.game.Ticks(1);
    CHECK_EQ(g_probe.ticks + g_hostProbe.ticks, 3);
}

TEST(Runner_TheLogCountsTheSlowTicksOfAMinute) {
    TempDir dir(L"runner");
    LogOpen(dir.Str() + L"\\log.txt", LogLevel::Info);
    {
        Setup s("test_probe");
        s.game.EnterWorld();
        g_probe.onTick = [](const Frame&) { g_clock += g_probe.ticks % 100 == 5 ? 0.0031 : 0.00001; };
        for (int i = 0; i < 700; ++i) {
            g_clock += 0.1;
            s.game.Ticks(1, 0.1f);
        }
    }
    LogClose();
    std::ifstream file(dir.Path() / L"log.txt");
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    // The fifth tick was behind the black screen.
    CHECK(text.find("ticks above 2 ms: test_probe 5 (worst 3.1); behind the black screen: test_probe 1 (worst 3.1)") !=
          std::string::npos);
}
