#include "light_world.h"

using namespace sc_test;

namespace {

struct FogWorld : LightWorld {
    int32_t density, falloff, top;
    explicit FogWorld(std::vector<std::string> omit = {}) : LightWorld("ground_fog", std::move(omit)) {
        density = sc::unity::PropertyId("_HeightBasedFogIntensity");
        falloff = sc::unity::PropertyId("_HeightBasedFogElevation");
        top = sc::unity::PropertyId("_HeightBasedFogMaxHeight");
        globals = {{density, 0.6f}, {falloff, 1 / 7.1f}, {top, 170.8f}};
        game.frame.season = sc::Season::kSpring;
    }
};

}  // namespace

TEST(GroundFog_LiesInTheValleysInTheMorning) {
    FogWorld w;
    w.game.frame.hour = 6.5f;
    w.game.Ticks(5, 0.1f);
    CHECK(About(w.globals[w.density], 0.6f * 2.8f));
    CHECK(About(1 / w.globals[w.falloff], 7.1f * 2.1f, 0.05f));
    CHECK(About(w.globals[w.top], 170.8f * 1.4f, 0.1f));
    CHECK(About(w.Weight("sotf-complete haze"), 0.5f));
    CHECK(About(w.Value("Fog", "meanFreePath"), 450));
}

TEST(GroundFog_NoonIsTheGames) {
    FogWorld w;
    w.game.Ticks(5, 0.1f);
    CHECK(About(w.globals[w.density], 0.6f, 0.001f));
    CHECK_EQ(w.Weight("sotf-complete haze"), -1.0f);
}

TEST(GroundFog_WindDrivesItAway) {
    FogWorld w;
    w.game.frame.hour = 6.5f;
    w.game.frame.wind = 1;
    w.game.Ticks(5, 0.1f);
    CHECK(w.globals[w.density] < 1.2f);
}

TEST(GroundFog_WetGroundSteams) {
    FogWorld w;
    w.game.frame.wetness = 1;
    w.game.frame.hour = 13;
    w.game.Ticks(5, 0.1f);
    CHECK(w.globals[w.density] > 0.7f && w.globals[w.density] < 1.0f);
}

TEST(GroundFog_ChangesSlowly) {
    FogWorld w;
    w.game.Ticks(5, 0.1f);
    w.game.frame.hour = 6.5f;
    w.game.Ticks(10, 0.1f);
    CHECK(w.globals[w.density] < 0.65f);
    w.game.Ticks(900, 0.1f);
    CHECK(About(w.globals[w.density], 0.6f * 2.8f));
}

TEST(GroundFog_NoHazeInACave) {
    FogWorld w;
    w.game.frame.hour = 6.5f;
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(5, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete haze"), -1.0f);
}

TEST(GroundFog_FollowsTheGameWhenItSetsItsValues) {
    FogWorld w;
    w.game.frame.hour = 6.5f;
    w.game.Ticks(5, 0.1f);
    w.globals[w.density] = 1;  // the game applies its values again
    w.game.Ticks(3, 0.1f);
    CHECK(About(w.globals[w.density], 2.8f));
}

TEST(GroundFog_GivesWayToRealFog) {
    FogWorld w;
    sc::compat::SetModsForTest({"RealFog.dll"});
    sc::settings::SetMode(w.feature, sc::Mode::kAuto);
    sc::runner::SettingsChanged();
    w.game.frame.hour = 6.5f;
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kYields);
    CHECK_EQ(w.globals[w.density], 0.6f);
}

TEST(GroundFog_PutsEverythingBack) {
    FogWorld w;
    w.game.frame.hour = 6.5f;
    w.LeavesNothing();
    CHECK(About(w.globals[w.density], 0.6f, 1e-4f));
    CHECK(About(w.globals[w.falloff], 1 / 7.1f, 1e-4f));
    CHECK(About(w.globals[w.top], 170.8f, 1e-2f));
}

TEST(GroundFog_StaysOffWithoutTheFog) {
    FogWorld w({"UnityEngine.Rendering.HighDefinition.Fog::meanFreePath"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
