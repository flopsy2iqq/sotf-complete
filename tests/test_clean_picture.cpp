#include "light_world.h"
#include "runner.h"
#include "settings.h"

using namespace sc_test;

namespace {

struct PictureWorld : LightWorld {
    Obj *grain = nullptr, *vignette = nullptr, *fringes = nullptr;
    PictureWorld() : LightWorld("clean_picture") {
        grain = Strength("FilmGrain", 0.42f);
        vignette = Strength("Vignette", 0.413f);
        fringes = Strength("ChromaticAberration", 0.02f);
        Look({grain, vignette, fringes});
    }
    Obj* Strength(const char* cls, float value) {
        Obj* c = NewComponent(cls);
        Param(c, "intensity", kRp + "ClampedFloatParameter", value);
        return c;
    }
};

void SwitchOff() {
    for (sc::Feature* f : sc::Feature::All())
        if (std::string(f->Id()) == "clean_picture") sc::settings::SetMode(*f, sc::Mode::kOff);
    sc::runner::SettingsChanged();
}

}  // namespace

TEST(CleanPicture_KeepsAShareOfEach) {
    PictureWorld w;
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.Value("FilmGrain", "intensity"), 0.21f, 0.001f));
    CHECK(About(w.Value("Vignette", "intensity"), 0.289f, 0.001f));
    CHECK_EQ(w.Value("ChromaticAberration", "intensity"), 0.0f);
    CHECK(w.Overrides("ChromaticAberration", "intensity"));
    CHECK_EQ(w.Weight("sotf-complete clean picture"), 1.0f);
}

// Lighter corners are a good part of a dark picture, and nights stay dark.
TEST(CleanPicture_AtNightTheCornersAreTheGames) {
    PictureWorld w;
    w.game.frame.night = true;
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.Value("Vignette", "intensity"), 0.413f, 0.001f));
    CHECK(About(w.Value("FilmGrain", "intensity"), 0.21f, 0.001f));
    w.game.frame.night = false;
    w.game.Ticks(100, 0.1f);  // the morning comes slowly
    const float half = w.Value("Vignette", "intensity");
    CHECK(half > 0.31f && half < 0.39f);
    w.game.Ticks(150, 0.1f);
    CHECK(About(w.Value("Vignette", "intensity"), 0.289f, 0.001f));
}

TEST(CleanPicture_WhatTheMenuSwitchedOffStaysOff) {
    PictureWorld w;
    w.game.Field<bool>(w.grain, "active") = false;
    w.game.Ticks(10, 0.1f);
    CHECK(!w.Overrides("FilmGrain", "intensity"));
    CHECK(w.Overrides("Vignette", "intensity"));
    w.game.Field<bool>(w.grain, "active") = true;  // and on again
    w.game.Ticks(10, 0.1f);
    CHECK(w.Overrides("FilmGrain", "intensity"));
}

TEST(CleanPicture_TakesTheStrengthOfAGradeThatHasOne) {
    LightWorld w("clean_picture");
    const auto vignette = [&](float value) {
        Obj* c = w.NewComponent("Vignette");
        w.Param(c, "intensity", kRp + "ClampedFloatParameter", value);
        return c;
    };
    w.Look({vignette(0.4f)}, {vignette(0.1f)});
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.Value("Vignette", "intensity"), 0.07f, 0.001f));
}

TEST(CleanPicture_WithoutTheGamesVolumeNothingIsOverridden) {
    LightWorld w("clean_picture");
    w.game.Ticks(10, 0.1f);
    CHECK(w.Runs());
    CHECK(!w.Overrides("FilmGrain", "intensity"));
}

TEST(CleanPicture_LeavesNothingBehind) {
    PictureWorld w;
    w.LeavesNothing();
    CHECK(About(w.game.Field<float>(w.game.Field<Obj*>(w.grain, "intensity"), "m_Value"), 0.42f, 1e-5f));
}

TEST(CleanPicture_StaysOffWhenTheSwitchesCannotBeRead) {
    LightWorld w("clean_picture", {"UnityEngine.Rendering.VolumeComponent::active"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}

TEST(CleanPicture_ABrokenPixelCannotTurnTheScreenBlack) {
    PictureWorld w;
    Obj* data = w.game.Component(w.game.frame.camera, kHd + "HDAdditionalCameraData");
    const auto guarded = [&] { return w.game.Field<bool>(data, "stopNaNs"); };
    CHECK(!guarded());
    w.game.Ticks(10, 0.1f);
    CHECK(guarded());
    SwitchOff();
    w.game.Ticks(1, 0.1f);
    CHECK(!guarded());  // as the game had it
}

TEST(CleanPicture_AGuardOfTheGamesOwnStays) {
    PictureWorld w;
    Obj* data = w.game.Component(w.game.frame.camera, kHd + "HDAdditionalCameraData");
    w.game.Field<bool>(data, "stopNaNs") = true;
    w.game.Ticks(10, 0.1f);
    SwitchOff();
    w.game.Ticks(1, 0.1f);
    CHECK(w.game.Field<bool>(data, "stopNaNs"));
}
