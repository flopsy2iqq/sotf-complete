#include "light_world.h"

using namespace sc_test;

namespace {

struct StormWorld : LightWorld {
    Obj* clouds = nullptr;
    StormWorld() : LightWorld("storm_light") {
        const std::string cls = "Sons.Atmosphere.CloudManager";
        clouds = game.Component(game.NewGameObject("CloudsSystem", {cls}), cls);
        game.StaticField<Obj*>(cls, "_instance") = clouds;
        game.Set(DataOf(sun), "volumetricDimmer", 3.0f);
    }
    void Storm(float factor) { game.Field<float>(clouds, "_currentCloudStormFactor") = factor; }
    float Dimmer() { return game.Get<float>(DataOf(sun), "lightDimmer"); }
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
    CHECK(About(w.Value("ColorAdjustments", "saturation"), -16));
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

TEST(StormLight_TheSunGetsItsStrengthBackWhenTheMoonRises) {
    StormWorld w;
    w.Storm(0.7f);
    w.game.Ticks(110, 0.1f);
    Obj* sunData = w.DataOf(w.sun);
    w.sun = w.NewLight("MoonLight", 45);
    w.game.Ticks(1, 0.1f);
    CHECK_EQ(w.game.Get<float>(sunData, "lightDimmer"), 1.0f);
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
