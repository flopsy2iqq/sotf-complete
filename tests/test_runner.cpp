// runner.h: which features run, how often, and what happens when one fails.
#include "runner.h"

#include <fstream>
#include <iterator>

#include "clock.h"
#include "fake_game.h"
#include "probe_feature.h"
#include "temp_dir.h"
#include "test_framework.h"
#include "world.h"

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
Probe g_keyProbe({.id = "test_keys", .section = "test", .mode = sc::Mode::kOff, .everyFrame = true, .hidden = true});
PresetProbe g_presetProbe({.id = "test_preset",
                           .section = "test",
                           .from = sc::Tier::kHigh,
                           .title = {"A probe of the presets", "Проба пресетов"},
                           .help = {"For the tests", "Для тестов"}});
Probe g_toolProbe({.id = "test_tool", .section = "test", .mode = sc::Mode::kOff, .always = true, .hidden = true,
                   .tool = true});
}  // namespace sc_test

using namespace sc;
using namespace sc_test;

namespace {

double g_clock = 0;

struct Setup {
    FakeGame game;
    explicit Setup(const char* only) {
        for (Probe* p : {&g_probe, &g_hostProbe, &g_menuProbe, &g_keyProbe, &g_toolProbe}) p->Clear();
        g_clock = 1000;
        runner::SetClockForTest([] { return g_clock; });
        game.Only(only);
    }
};
runner::State StateOf(const Feature& f) { return runner::StatusOf(f).state; }
float IntervalOf(const Feature& f) { return runner::StatusOf(f).interval; }

SC_BINDINGS("test: runner");
SC_CLASS(Script, "Sons.Lighting", "LightFlicker");

// Seconds of play at 100 frames per second.
void Play(Setup& s, int seconds) {
    for (int i = 0; i < seconds * 100; ++i) {
        g_clock += 0.01;
        s.game.Ticks(1, 0.01f);
    }
}
// A tick of this many milliseconds.
auto Takes(double ms) {
    return [ms](const Frame&) { g_clock += ms / 1000; };
}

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

TEST(Runner_OnGivesWayToAModThatDoesTheSameAndAlwaysDoesNot) {
    Setup s("test_probe");
    compat::SetModsForTest({"RealFog.dll"});
    s.game.EnterWorld();
    settings::SetMode(g_probe, Mode::kOn);
    s.game.Ticks(1);
    CHECK(StateOf(g_probe) == runner::State::kYields);
    CHECK(runner::StatusOf(g_probe).reason == "to RealFog");
    settings::SetMode(g_probe, Mode::kAlways);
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
    struct Case {
        bool black;
        double ms;
        int inTheFirstFrame;
    };
    // Nobody sees the black screen, so more of them fit into a frame there.
    for (const auto& [black, ms, inTheFirstFrame] : {Case{true, 25, 1}, Case{true, 5, 2}, Case{false, 5, 1}}) {
        Setup s("test_menu");
        s.game.EnterWorld();
        if (!black) s.game.Ticks(30, 0.1f);
        g_menuProbe.Clear();
        settings::SetMode(g_probe, Mode::kOn);
        settings::SetMode(g_hostProbe, Mode::kOn);
        runner::SettingsChanged();
        g_probe.onTick = g_hostProbe.onTick = g_menuProbe.onTick = Takes(ms);
        s.game.Ticks(1, 1);
        CHECK_EQ(g_probe.ticks + g_hostProbe.ticks, inTheFirstFrame);
        CHECK_EQ(g_menuProbe.ticks, 1);  // the one that always runs waits for nobody
        s.game.Ticks(1);
        CHECK_EQ(g_probe.ticks + g_hostProbe.ticks, inTheFirstFrame + 2);
    }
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

// The list of names in the log had three presets when there were four of them,
// and the whole mod fell over it after a minute.
TEST(Runner_TheLogKnowsTheNameOfEveryPreset) {
    TempDir dir(L"runner_tiers");
    LogOpen(dir.Str() + L"\\log.txt", LogLevel::Info);
    for (const Tier tier : {Tier::kLow, Tier::kMedium, Tier::kHigh, Tier::kUltra}) {
        Setup s("test_probe");
        s.game.EnterWorld();
        s.game.frame.tier = tier;
        Play(s, 61);
    }
    LogClose();
    std::ifstream file(dir.Path() / L"log.txt");
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    for (const char* name : {"low", "medium", "high", "ultra"})
        CHECK(text.find(std::string("quality ") + name + ";") != text.npos);
}

// ---- Who is run less often, and for how long

// As in the real game: the first frame of a world takes three seconds, and the
// features have their first ticks one after another.
TEST(Runner_ALongFirstFrameSlowsNobodyDown) {
    Setup s("test_probe");
    settings::SetMode(g_hostProbe, Mode::kOn);
    std::string why;
    REQUIRE(world::Ready(&why) && sc_bindings.Resolve(&why));
    SetRealSecondsForTest([] { return g_clock; });
    Obj* script = s.game.Component(s.game.NewGameObject("fire", {"Sons.Lighting.LightFlicker"}), "Sons.Lighting.LightFlicker");
    const auto frame = [](double seconds) {
        g_clock += seconds;
        Frame f;
        world::Fill(&f);
        runner::Tick(f);
        return f;
    };
    frame(0.016);
    s.game.EnterWorld();
    unity::ScriptSearch search{Script};
    Obj* found = nullptr;
    for (Probe* p : {&g_probe, &g_hostProbe})
        p->onTick = [&, p](const Frame&) {
            g_clock += p->ticks == 1 ? 0.060 : 0.00001;
            if (p->ticks == 1 && p == &g_hostProbe) search.First();
            if (p == &g_hostProbe && !found) found = search.First();
        };
    frame(0.016);
    frame(3);
    for (int i = 0; i < 400; ++i) frame(0.016);
    CHECK(g_probe.ticks > 300 && g_hostProbe.ticks > 300);
    CHECK_EQ(IntervalOf(g_probe), 0.0f);
    CHECK_EQ(IntervalOf(g_hostProbe), 0.0f);
    CHECK(found == script);
}

TEST(Runner_TheFirstTickIsNotACost) {
    Setup s("test_probe");
    s.game.EnterWorld();
    Play(s, 7);
    settings::Get().enabled.Set("off");
    runner::SettingsChanged();
    Play(s, 1);
    settings::Get().enabled.Set("on");  // "mod on" in the middle of the game
    runner::SettingsChanged();
    g_probe.ticks = 0;
    g_probe.onTick = [](const Frame&) { g_clock += g_probe.ticks == 1 ? 0.120 : 0.00001; };
    Play(s, 12);
    CHECK_EQ(IntervalOf(g_probe), 0.0f);
    CHECK(g_probe.ticks > 1150);
}

TEST(Runner_WhoBecomesCheapAgainRunsAtFullSpeedAgain) {
    for (const double ms : {0.001, 0.03, 0.06, 0.1, 0.13}) {
        Setup s("test_probe");
        s.game.EnterWorld();
        g_probe.onTick = Takes(2);
        Play(s, 8);
        CHECK(IntervalOf(g_probe) > 0.05f);
        g_probe.onTick = Takes(ms);
        Play(s, 11);
        if (ms > 0.12) Play(s, 40);  // close to the limit: in steps
        CHECK_EQ(IntervalOf(g_probe), 0.0f);
    }
}

TEST(Runner_WhoStaysDearStaysSlow) {
    Setup s("test_probe");
    s.game.EnterWorld();
    g_probe.onTick = Takes(0.5);
    Play(s, 8);
    for (int i = 0; i < 12; ++i) {
        Play(s, 5);
        CHECK(IntervalOf(g_probe) > 0.03f);
    }
}

TEST(Runner_NobodyIsSlowedDownWhoTakesNoTime) {
    Setup s("test_keys");
    settings::SetMode(g_probe, Mode::kOn);
    s.game.EnterWorld();
    g_keyProbe.onTick = Takes(2);  // over the budget, and it cannot give way
    Play(s, 12);
    for (const Feature* f : Feature::All()) CHECK_EQ(IntervalOf(*f), f->Info().interval);
    CHECK_EQ(g_probe.ticks, g_keyProbe.ticks);
}

// Once a minute the log says what the mod costs, and with which preset. The
// fourth preset once was not in the list of names there: the mod crashed.
TEST(Runner_TheReportOfTheMinuteKnowsEveryPreset) {
    for (const auto& [tier, name] : {std::pair{Tier::kLow, "low"}, {Tier::kMedium, "medium"}, {Tier::kHigh, "high"}, {Tier::kUltra, "ultra"}}) {
        TempDir dir{L"report"};
        LogOpen(dir.Str() + L"\\log.txt", LogLevel::Info);
        Setup s("test_probe");
        s.game.frame.tier = tier;
        s.game.EnterWorld();
        Play(s, 62);
        LogClose();
        std::ifstream file(dir.Path() / L"log.txt", std::ios::binary);
        const std::string log{std::istreambuf_iterator<char>(file), {}};
        CHECK(log.find(std::string("quality ") + name + ";") != std::string::npos);
    }
}

TEST(Runner_ADevelopersToolIsNoCostOfTheMod) {
    Setup s("test_tool");
    settings::SetMode(g_probe, Mode::kOn);
    s.game.EnterWorld();
    g_toolProbe.onTick = Takes(20);
    g_probe.onTick = Takes(0.02);
    Play(s, 12);
    CHECK(runner::TotalMs() < 0.03f);
    CHECK_EQ(IntervalOf(g_probe), 0.0f);
    CHECK_EQ(g_probe.ticks, g_toolProbe.ticks);
}

TEST(Runner_ANewWorldStartsAtFullSpeed) {
    Setup s("test_probe");
    s.game.EnterWorld();
    g_probe.onTick = Takes(2);
    Play(s, 10);
    CHECK(IntervalOf(g_probe) > 0.05f);
    s.game.LeaveWorld();
    s.game.Ticks(1);
    s.game.EnterWorld();
    s.game.Ticks(1);
    CHECK_EQ(IntervalOf(g_probe), 0.0f);
}

TEST(Runner_WhoReadsKeysIsNeverSkippedAndTheOthersGiveWay) {
    Setup s("test_keys");
    settings::SetMode(g_probe, Mode::kOn);
    settings::SetMode(g_hostProbe, Mode::kOn);
    s.game.EnterWorld();
    g_keyProbe.onTick = Takes(0.2);
    g_probe.onTick = g_hostProbe.onTick = Takes(0.09);
    Play(s, 40);
    CHECK_EQ(g_keyProbe.ticks, 4000);
    CHECK(runner::TotalMs() <= runner::kBudgetMs);
    // The budget holds for good, not every other window.
    const float slow = std::max(IntervalOf(g_probe), IntervalOf(g_hostProbe));
    CHECK(slow > 0);
    for (int i = 0; i < 6; ++i) {
        Play(s, 5);
        CHECK(runner::TotalMs() <= runner::kBudgetMs);
    }
}
