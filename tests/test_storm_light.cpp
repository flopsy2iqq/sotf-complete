#include "light_world.h"

using namespace sc_test;

namespace {

struct StormWorld : LightWorld {
    Obj *clouds = nullptr, *moon = nullptr;
    StormWorld() : LightWorld("storm_light") {
        moon = NewLight("MoonLight", 45);
        clouds = Sky(sun, moon);
        game.Set(DataOf(sun), "volumetricDimmer", 3.0f);
    }
    void Storm(float factor) { game.Field<float>(clouds, "_currentCloudStormFactor") = factor; }
    float Dimmer() { return game.Get<float>(DataOf(sun), "lightDimmer"); }
};

const char* const kSky = "sotf-complete closed sky";

// The menu's clouds on LOW: a volume of the game switches to the flat layer.
struct LowWorld : StormWorld {
    Obj* low = nullptr;
    LowWorld() {
        Obj* layer = NewComponent("CloudLayer");
        Obj* map = game.New(kHd + "CloudLayer.CloudMap");
        Param(map, "opacityR", kRp + "ClampedFloatParameter", 0.632f);
        Param(map, "exposure", kRp + "FloatParameter", -1.0f);
        game.Field<Obj*>(layer, "layerA") = map;
        Look({Kind(0), layer});
        low = NewVolume("LowQualityCloudsOverride", 0, {Kind(1)});
        game.Set(DataOf(sun), "surfaceTint", sc::Color{1, 0.9f, 0.8f, 1});
        game.Set(DataOf(sun), "flareTint", sc::Color{1, 1, 1, 1});
    }
    Obj* Kind(int32_t type) {
        Obj* c = NewComponent("VisualEnvironment");
        Param(c, "cloudType", kRp + "NoInterpIntParameter", type);
        return c;
    }
    float Map(const char* parameter) {
        Obj* layer = Own("CloudLayer");
        Obj* p = layer ? game.Field<Obj*>(game.Field<Obj*>(layer, "layerA"), parameter) : nullptr;
        return p && game.Field<bool>(p, "m_OverrideState") ? game.Field<float>(p, "m_Value") : -100;
    }
    sc::Color Disk() { return game.Get<sc::Color>(DataOf(sun), "surfaceTint"); }
};

}  // namespace

TEST(StormLight_ClearDaysAreTheGames) {
    StormWorld w;
    w.game.Ticks(50, 0.1f);
    CHECK(w.Runs());
    CHECK_EQ(w.Dimmer(), 1.0f);
    CHECK_EQ(w.Weight("sotf-complete storm"), -1.0f);
}

TEST(StormLight_AHeavyStormTakesTheSun) {
    StormWorld w;
    w.Storm(0.7f);
    w.game.Ticks(110, 0.1f);
    CHECK(About(w.Dimmer(), 0.55f));
    CHECK_EQ(w.game.Get<float>(w.DataOf(w.sun), "volumetricDimmer"), 3.0f);
    CHECK(About(w.Weight("sotf-complete storm"), 1));
    CHECK(About(w.Value("Exposure", "compensation"), -0.35f));
    CHECK(w.Overrides("WhiteBalance", "temperature"));
}

TEST(StormLight_HeavyRainHidesTheDistance) {
    StormWorld w;
    w.Storm(0.7f);
    w.game.frame.playerPos = {0, 100, 0};
    w.game.Ticks(130, 0.1f);
    CHECK(About(w.Value("Fog", "meanFreePath"), 170, 0.1f));
    CHECK(About(w.Value("Fog", "baseHeight"), 130, 0.1f));  // not only in the valley
    CHECK(About(w.Value("VolumetricClouds", "sunLightDimmer"), 0.35f));
    CHECK(About(w.Value("VolumetricClouds", "ambientLightProbeDimmer"), 0.35f));
    w.game.frame.snowing = true;  // closer, under lighter clouds
    w.game.Ticks(15, 0.1f);
    CHECK(About(w.Value("Fog", "meanFreePath"), 110, 0.1f));
    CHECK(About(w.Value("VolumetricClouds", "sunLightDimmer"), 0.8f));
}

TEST(StormLight_ThickerFogOfTheGameStays) {
    StormWorld w;
    Obj* fog = w.NewComponent("Fog");
    w.Param(fog, "meanFreePath", kRp + "MinFloatParameter", 40.0f);
    w.Look({fog});
    w.Storm(0.7f);
    w.game.Ticks(130, 0.1f);
    CHECK(About(w.Value("Fog", "meanFreePath"), 40, 0.1f));
}

TEST(StormLight_NeverMoreColourfulThanTheGame) {
    StormWorld w;
    const auto colours = [&](float saturation) {
        Obj* c = w.NewComponent("ColorAdjustments");
        w.Param(c, "saturation", kRp + "ClampedFloatParameter", saturation);
        return c;
    };
    w.Look({colours(-8)});
    w.Storm(0.7f);
    w.game.Ticks(110, 0.1f);
    CHECK(About(w.Value("ColorAdjustments", "saturation"), -22));
    w.Grade({colours(-100)});  // black and white
    w.game.Ticks(400, 0.1f);
    CHECK(About(w.Value("ColorAdjustments", "saturation"), -100));
}

TEST(StormLight_LightRainHardlyChangesAnything) {
    StormWorld w;
    w.Storm(0.1f);
    w.game.Ticks(110, 0.1f);
    CHECK(w.Dimmer() > 0.98f);
}

TEST(StormLight_NotAtNightAndNotInACave) {
    StormWorld w;
    w.Storm(0.7f);
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(110, 0.1f);
    CHECK(w.Weight("sotf-complete storm") <= 0);
    w.game.frame.inCave = false;
    w.game.frame.inOutsideWorld = true;
    w.game.frame.night = true;
    w.game.Ticks(110, 0.1f);
    CHECK(w.Weight("sotf-complete storm") <= 0);
    CHECK(About(w.Dimmer(), 1, 1e-3f));
}

TEST(StormLight_LeavesTheMoonToTheNight) {
    StormWorld w;
    w.Storm(0.7f);
    w.game.Ticks(110, 0.1f);
    w.game.On("Sons.Atmosphere.SunLightManager::GetLight", [&](Call& c) { c.Return(w.moon); });
    w.game.frame.night = true;
    w.game.Ticks(110, 0.1f);
    CHECK_EQ(w.game.Get<float>(w.DataOf(w.moon), "lightDimmer"), 1.0f);
    CHECK(About(w.Dimmer(), 1, 1e-3f));
}

TEST(StormLight_OnLowAStormClosesTheSky) {
    LowWorld w;
    w.game.Ticks(30, 0.1f);
    CHECK_EQ(w.Weight(kSky), -1.0f);  // nothing on a clear day
    w.Storm(0.7f);
    w.game.Ticks(120, 0.1f);
    CHECK_EQ(w.Weight(kSky), 1.0f);
    CHECK_EQ(w.Map("opacityR"), 0.0f);
    CHECK_EQ(w.Map("opacityA"), 1.0f);
    CHECK(About(w.Map("exposure"), -2.2f));
    CHECK(About(w.Value("PhysicallyBasedSky", "colorSaturation"), 0.1f));
    CHECK(About(w.Dimmer(), 0.55f * 0.4f));
    CHECK(About(w.Disk().r, 0));
    w.Storm(0);
    w.game.Ticks(120, 0.1f);
    CHECK_EQ(w.Weight(kSky), 0.0f);
    CHECK(About(w.Dimmer(), 1, 1e-3f));
    CHECK(About(w.Disk().g, 0.9f, 1e-3f));
}

TEST(StormLight_OnHighTheGamesCloudsDoIt) {
    LowWorld w;
    w.game.Set(w.low, "enabled", false);
    w.Storm(0.7f);
    w.game.Ticks(120, 0.1f);
    CHECK_EQ(w.Weight(kSky), -1.0f);
    CHECK(About(w.Dimmer(), 0.55f));
    CHECK_EQ(w.Disk().r, 1.0f);
}

TEST(StormLight_FromLowToHighInAStorm) {
    LowWorld w;
    w.Storm(0.7f);
    w.game.Ticks(120, 0.1f);
    w.game.Set(w.low, "enabled", false);
    w.game.Ticks(130, 0.1f);
    CHECK_EQ(w.Weight(kSky), 0.0f);
    CHECK(About(w.Dimmer(), 0.55f));
    CHECK(About(w.Disk().r, 1, 1e-3f));
}

TEST(StormLight_MediumRainClosesMostOfTheSkyAndNightsToo) {
    LowWorld w;
    w.game.frame.night = true;
    w.Storm(0.25f);
    w.game.Ticks(120, 0.1f);
    CHECK(w.Weight(kSky) > 0.7f && w.Weight(kSky) < 0.9f);
}

// Every other weight is a new picture for HDRP to bake.
TEST(StormLight_TheSkyChangesInSteps) {
    LowWorld w;
    w.Storm(0.7f);
    int steps = 0;
    float before = 0;
    for (int i = 0; i < 700; ++i) {
        w.game.Ticks(1, 1 / 60.0f);
        const float now = std::max(w.Weight(kSky), 0.0f);
        if (now != before) ++steps;
        before = now;
    }
    CHECK_EQ(before, 1.0f);
    CHECK(steps >= 20 && steps <= 41);
}

TEST(StormLight_TheOptionsOfTheClosedSkyWorkAtOnce) {
    LowWorld w;
    w.Storm(0.7f);
    w.game.Ticks(120, 0.1f);
    w.Option("clouds_darker", "2.5");
    w.Option("clouds_hide_sun", "0");
    w.game.Ticks(1, 0.1f);
    CHECK(About(w.Map("exposure"), -3.5f));
    CHECK(About(w.Dimmer(), 0.55f));
    w.Option("overcast", "0.5");
    w.game.Ticks(80, 0.1f);
    CHECK(About(w.Weight(kSky), 0.5f));
}

TEST(StormLight_LeavesTheSkyOfLowAsItWas) {
    LowWorld w;
    w.Storm(0.7f);
    w.LeavesNothing();
    CHECK_EQ(w.Dimmer(), 1.0f);
    CHECK(About(w.Disk().g, 0.9f, 1e-3f));
}

TEST(StormLight_PutsEverythingBack) {
    StormWorld w;
    w.Storm(0.7f);
    w.LeavesNothing();
    CHECK_EQ(w.Dimmer(), 1.0f);
}

TEST(StormLight_SurvivesWithoutCloudsAndSun) {
    StormWorld w;
    w.Storm(0.7f);
    w.game.Ticks(50, 0.1f);
    w.game.Kill(sc::unity::GameObjectOf(w.clouds));
    w.game.Kill(sc::unity::GameObjectOf(w.sun));
    w.game.Ticks(150, 0.1f);
    CHECK(w.Runs());
    CHECK(w.Weight("sotf-complete storm") <= 0);
}

TEST(StormLight_StaysOffWithoutTheStormFactor) {
    LightWorld w("storm_light", {"Sons.Atmosphere.CloudManager::_currentCloudStormFactor"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
