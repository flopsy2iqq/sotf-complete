// The example of docs/DEVELOPING.md, and how a feature is tested without the
// game: build the objects it looks for, run ticks, look at the objects.
#include "example_feature.cpp"  // a shipped feature is linked in by itself

#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

struct LampWorld {
    FakeGame game;
    sc::Obj* lamp = nullptr;
    LampWorld() {
        game.EnterWorld();
        game.Only("example_lamps");
        lamp = NewLamp("lamp", 100);
    }
    sc::Obj* NewLamp(const char* name, float intensity) {
        sc::Obj* light = game.Component(game.NewGameObject(name, {"UnityEngine.Light"}), "UnityEngine.Light");
        game.Set(light, "intensity", intensity);
        return light;
    }
    float Intensity(sc::Obj* light) { return game.Get<float>(light, "intensity"); }
};

}  // namespace

TEST(Example_DimsALampByDayAndNotByNight) {
    LampWorld w;
    w.game.Ticks(50, 0.1f);
    CHECK_EQ(w.Intensity(w.lamp), 50.0f);
    w.game.frame.night = true;
    w.game.Ticks(50, 0.1f);
    CHECK_EQ(w.Intensity(w.lamp), 100.0f);
}

TEST(Example_TheGameKeepsItsSay) {
    LampWorld w;
    w.game.Ticks(50, 0.1f);
    w.game.Set(w.lamp, "intensity", 40.0f);  // the game changes the lamp
    w.game.Ticks(3, 0.1f);
    CHECK_EQ(w.Intensity(w.lamp), 20.0f);
    w.game.Kill(sc::unity::GameObjectOf(w.lamp));  // and destroys it
    w.game.Ticks(3, 0.1f);
    CHECK(sc::runner::StatusOf(*sc::Feature::Find("example_lamps")).state == sc::runner::State::kRunning);
}

TEST(Example_LeavesNothingBehind) {
    LampWorld w;
    const int handles = Fake()->handles();
    w.game.Ticks(50, 0.1f);
    sc::settings::SetMode(*sc::Feature::Find("example_lamps"), sc::Mode::kOff);
    sc::runner::SettingsChanged();
    w.game.Ticks(1);
    CHECK_EQ(w.Intensity(w.lamp), 100.0f);
    CHECK_EQ(Fake()->handles(), handles);
}
