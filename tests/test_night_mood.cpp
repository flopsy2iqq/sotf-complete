#include "light_world.h"

using namespace sc_test;

namespace {

struct NightWorld : LightWorld {
    Obj *moon = nullptr, *clouds = nullptr;
    NightWorld() : LightWorld("night_mood") {
        Obj* exposure = NewComponent("Exposure");
        Param(exposure, "limitMinCurveMap", kRp + "AnimationCurveParameter", Curve(4));
        Look({exposure, Indirect(0.4f)});
        NewVolume("NightLightingPostEffects", -9, {Indirect(0.002f)});
        moon = NewLight("MoonLight", 45);
        game.Set(DataOf(moon), "lightDimmer", 2.0f);
        game.Set(DataOf(moon), "volumetricDimmer", 8.0f);
        Turn(moon, 50);
        clouds = Sky(sun, moon);
        game.frame.night = true;
    }
    Obj* Indirect(float share) {
        Obj* c = NewComponent("IndirectLightingController");
        Param(c, "indirectDiffuseLightingMultiplier", kRp + "MinFloatParameter", share);
        return c;
    }
    float Steps() { return Overrides("Exposure", "compensation") ? Value("Exposure", "compensation") : 0; }
    float Ambient() { return Value("IndirectLightingController", "indirectDiffuseLightingMultiplier"); }
    float Moon() { return game.Get<float>(DataOf(moon), "lightDimmer"); }
    float Glow() { return EyeLight() ? game.Get<float>(EyeLight(), "intensity") : 0; }
};

}  // namespace

// The game's dark nights are liked; whoever cannot see in them switches this on.
TEST(NightMood_IsOffByDefault) {
    NightWorld w;
    CHECK(w.feature.Info().mode == sc::Mode::kOff);
}

TEST(NightMood_DaysAreTheGames) {
    NightWorld w;
    w.game.frame.night = false;
    w.game.Ticks(50, 0.1f);
    CHECK(w.Runs());
    CHECK_EQ(w.Weight("sotf-complete night"), -1.0f);
    CHECK_EQ(w.Moon(), 2.0f);
}

TEST(NightMood_AMoonlitNightGetsAllOfIt) {
    NightWorld w;
    w.game.Ticks(210, 0.1f);
    CHECK(About(w.Steps(), 1.7f));
    // The limit goes down with it, or it would hold the picture back.
    CHECK(About(w.Floor(), 2.3f));
    CHECK_EQ(w.Weight("sotf-complete night"), 1.0f);
    // The game's 0.002 and as little again twice: more than a hundredth turns
    // the forest into a green day under a black sky.
    CHECK(About(w.Ambient(), 0.006f, 0.0002f));
    CHECK(About(w.Moon(), 3.2f));
    CHECK_EQ(w.game.Get<float>(w.DataOf(w.moon), "volumetricDimmer"), 8.0f);
    CHECK(About(w.Glow(), 60, 2));
}

TEST(NightMood_OptionsWorkAtOnceInTheRunningGame) {
    NightWorld w;
    w.game.Ticks(210, 0.1f);
    w.Option("brightness", "2.5");
    w.Option("moon", "3");
    w.Option("ambient", "4");
    w.Option("glow", "0");
    w.game.Ticks(1, 0.1f);
    CHECK(About(w.Steps(), 2.5f));
    CHECK(About(w.Floor(), 1.5f));
    CHECK(About(w.Moon(), 6));
    CHECK(About(w.Ambient(), 0.018f, 0.0002f));
    CHECK(!sc::unity::IsActive(w.EyeLight()));
    w.Option("moon", "1");
    w.game.Ticks(1, 0.1f);
    CHECK(About(w.Moon(), 2));
}

TEST(NightMood_DarkerWithoutAMoonAndInAStorm) {
    NightWorld w;
    w.Turn(w.moon, -20);
    w.game.Ticks(210, 0.1f);
    const float moonless = w.Steps();
    CHECK(moonless > 0.8f && moonless < 1.1f);
    w.game.Field<float>(w.clouds, "_currentCloudStormFactor") = 0.7f;
    w.game.Ticks(210, 0.1f);
    CHECK(w.Steps() < 0.6f * moonless);
    CHECK(w.Ambient() < 0.0035f);
}

TEST(NightMood_BelowZeroTheyGetDarker) {
    NightWorld w;
    w.Option("brightness", "-1");
    w.game.Ticks(210, 0.1f);
    CHECK(About(w.Steps(), -1));
    CHECK(About(w.Floor(), 5));
}

TEST(NightMood_LessLightFromTheSkyUnderARoof) {
    NightWorld w;
    w.game.frame.openness = 0;
    w.game.Ticks(210, 0.1f);
    CHECK(About(w.Ambient(), 0.0028f, 0.0002f));
}

TEST(NightMood_TheInventoryIsAsBrightAsAlways) {
    NightWorld w;
    w.game.Ticks(210, 0.1f);
    w.game.frame.inInventory = true;
    w.game.Ticks(8, 0.1f);
    CHECK_EQ(w.Steps(), 0.0f);
    CHECK(About(w.Floor(), 4));
    w.game.frame.inInventory = false;
    w.game.Ticks(8, 0.1f);
    CHECK(About(w.Steps(), 1.7f));
}

TEST(NightMood_GivesWayInACave) {
    NightWorld w;
    w.game.Ticks(210, 0.1f);
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(25, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete night"), -1.0f);
    CHECK_EQ(w.Weight("sotf-complete night sky"), -1.0f);
    CHECK(!w.EyeLight());
    CHECK_EQ(w.Moon(), 2.0f);
}

// What a script does in the real game: the mod off, the mod on, and night at once.
TEST(NightMood_OffAndOnAtNight) {
    NightWorld w;
    w.game.Ticks(210, 0.1f);
    for (int i = 0; i < 3; ++i) {
        sc::runner::Suspend(true);
        w.game.Ticks(20, 0.1f);
        CHECK_EQ(w.Weight("sotf-complete night"), -1.0f);
        CHECK(!w.EyeLight());
        CHECK_EQ(w.Moon(), 2.0f);
        sc::runner::Suspend(false);
        w.game.Ticks(210, 0.1f);
        CHECK(w.Runs());
        CHECK(About(w.Steps(), 1.7f));
        CHECK(About(w.Moon(), 3.2f));
    }
}

TEST(NightMood_ALeapOfTheClockIsFollowedAtOnce) {
    NightWorld w;
    w.game.frame.night = false;
    w.game.frame.hour = 12;
    w.game.Ticks(5, 0.1f);
    w.game.frame.hour = 23;
    w.game.Ticks(2, 0.1f);
    w.game.frame.night = true;
    w.game.Ticks(2, 0.1f);
    CHECK(About(w.Steps(), 1.7f));
}

TEST(NightMood_LeavesNothingBehind) {
    NightWorld w;
    w.LeavesNothing();
    CHECK_EQ(w.Moon(), 2.0f);
}

TEST(NightMood_SurvivesTheLossOfMoonAndClouds) {
    NightWorld w;
    w.game.Ticks(210, 0.1f);
    w.game.Kill(sc::unity::GameObjectOf(w.moon));
    w.game.Kill(sc::unity::GameObjectOf(w.clouds));
    w.game.Kill(sc::unity::GameObjectOf(w.base));
    w.game.Ticks(400, 0.1f);
    CHECK(w.Runs());
}

TEST(NightMood_WithoutTheGamesVolumesItStillWorks) {
    LightWorld w("night_mood");
    w.game.frame.night = true;
    w.game.Ticks(210, 0.1f);
    CHECK(w.Runs());
    CHECK(w.Value("Exposure", "compensation") > 0.5f);
}

TEST(NightMood_StaysOffWithoutTheMoon) {
    LightWorld w("night_mood", {"Sons.Atmosphere.CloudManager::_moonLight"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
