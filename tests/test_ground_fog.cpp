#include "light_world.h"

using namespace sc_test;

namespace {

struct FogWorld : LightWorld {
    int32_t density, falloff, top;
    Obj* sunrise = nullptr;
    explicit FogWorld(std::vector<std::string> omit = {}) : LightWorld("ground_fog", std::move(omit)) {
        density = sc::unity::PropertyId("_HeightBasedFogIntensity");
        falloff = sc::unity::PropertyId("_HeightBasedFogElevation");
        top = sc::unity::PropertyId("_HeightBasedFogMaxHeight");
        globals = {{density, 0.6f}, {falloff, 1 / 7.1f}, {top, 170.8f}};
        game.frame.season = sc::Season::kSpring;
        game.frame.tier = sc::Tier::kHigh;
    }
    // The game's own fog: 2000 m, and thinner at sunrise.
    void Air() {
        Look({Fog(2000)});
        sunrise = NewVolume("SunUpToDownBalancePostEffects", -8, {Fog(5000)}, 0);
    }
    // Ground of this height at a place; the terrain itself lies at y = 10.
    void Ground(std::function<float(sc::Vec3)> height) {
        Obj* terrain = game.Component(game.NewGameObject("Terrain", {"UnityEngine.Terrain"}), "UnityEngine.Terrain");
        game.On("UnityEngine.Terrain::get_activeTerrain", [terrain](Call& c) { c.Return(terrain); });
        game.On("UnityEngine.Terrain::GetPosition", [](Call& c) { c.Return(sc::Vec3{0, 10, 0}); });
        game.On("UnityEngine.Terrain::SampleHeight", [height](Call& c) { c.Return(height(c.Arg<sc::Vec3>(0)) - 10); });
    }
    Obj* Fog(float distance) {
        Obj* c = NewComponent("Fog");
        Param(c, "meanFreePath", kRp + "MinFloatParameter", distance);
        Param(c, "depthExtent", kRp + "MinFloatParameter", 36.0f);
        Param(c, "baseHeight", kRp + "FloatParameter", 0.0f);
        Param(c, "maximumHeight", kRp + "FloatParameter", 400.0f);
        return c;
    }
};

}  // namespace

TEST(GroundFog_LiesInTheValleysInTheMorning) {
    FogWorld w;
    w.Air();
    w.game.frame.hour = 6.5f;
    w.game.Ticks(5, 0.1f);
    CHECK(About(w.globals[w.density], 0.6f * 2.8f));
    CHECK(About(1 / w.globals[w.falloff], 7.1f * 2.1f, 0.05f));
    CHECK(About(w.globals[w.top], 170.8f * 1.4f, 0.1f));
}

TEST(GroundFog_AMorningLayerLiesOnTheBottomOfTheValley) {
    FogWorld w;
    w.Air();
    w.Ground([](sc::Vec3 at) { return at.x > 0 ? 130.0f : 90.0f; });  // a slope to one side
    w.game.frame.playerPos = {0, 100, 0};
    w.game.frame.hour = 7;
    w.game.Ticks(30, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete haze"), 1.0f);
    CHECK(About(w.Value("Fog", "meanFreePath"), 50, 0.1f));
    CHECK(About(w.Value("Fog", "baseHeight"), 90, 0.1f));
    CHECK(About(w.Value("Fog", "maximumHeight"), 180, 0.1f));
    CHECK(About(w.Value("Fog", "depthExtent"), 120));  // light shafts further away
}

TEST(GroundFog_OnAMountainTheMistStaysBelow) {
    FogWorld w;
    w.Air();
    w.Ground([](sc::Vec3) { return 100.0f; });
    w.game.frame.playerPos = {0, 400, 0};
    w.game.frame.hour = 7;
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.Value("Fog", "baseHeight"), 243, 0.1f));
}

TEST(GroundFog_WithoutATerrainTheLayerIsAtTheFeet) {
    FogWorld w;
    w.Air();
    w.game.frame.playerPos = {0, 100, 0};
    w.game.frame.hour = 7;
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.Value("Fog", "baseHeight"), 98, 0.1f));
}

TEST(GroundFog_NoLongShaftsOnASlowComputer) {
    FogWorld w;
    w.Air();
    w.game.frame.tier = sc::Tier::kLow;
    w.game.frame.hour = 7;
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.Value("Fog", "meanFreePath"), 50, 0.1f));
    CHECK(!w.Overrides("Fog", "depthExtent"));
}

TEST(GroundFog_HardlyAnyLayerIsLeftAtNoon) {
    FogWorld w;
    w.Air();
    w.game.frame.hour = 6.5f;
    w.game.Ticks(30, 0.1f);
    w.game.frame.hour = 12;  // the player slept, or a console changed the hour
    w.game.frame.wetness = 0.25f;
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.globals[w.density], 0.6f, 1e-4f));  // the valley's is the game's again
    CHECK(w.Value("Fog", "meanFreePath") > 500);
}

TEST(GroundFog_TheSeaStaysInSight) {
    FogWorld w;
    w.Air();
    w.Ground([](sc::Vec3 at) { return at.x > 0 ? -20.0f : 8.0f; });  // a beach
    w.game.frame.playerPos = {0, 4, 0};
    w.game.frame.hour = 7;
    w.game.Ticks(900, 0.1f);
    CHECK(w.Value("Fog", "meanFreePath") > 150);
}

TEST(GroundFog_TheNightHasNoLayer) {
    FogWorld w;
    w.Air();
    for (float hour : {21.5f, 0.0f, 3.0f}) {
        w.game.frame.hour = hour;
        w.game.Ticks(30, 0.1f);
        CHECK_EQ(w.Weight("sotf-complete haze"), -1.0f);
    }
}

TEST(GroundFog_RainAndSnowHaveTheGamesFog) {
    FogWorld w;
    w.Air();
    w.game.frame.hour = 7;
    w.game.frame.snowing = true;
    w.game.Ticks(5, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete haze"), -1.0f);
}

TEST(GroundFog_TheGamesHazeTurnsIntoTheLayerWithoutAJump) {
    FogWorld w;
    w.Air();
    w.game.frame.hour = 3.4f;
    w.game.Ticks(3, 0.1f);
    float before = 1000 / 2000.0f, most = 0;
    for (int i = 0; i < 900; ++i) {
        w.game.frame.hour += 0.003f;
        w.game.Ticks(1, 0.1f);
        if (w.Weight("sotf-complete haze") != 1.0f) continue;
        const float now = 1000 / w.Value("Fog", "meanFreePath");
        most = std::max(most, std::fabs(now - before));
        before = now;
    }
    CHECK(before > 14 && most < 0.35f);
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
    CHECK(w.globals[w.density] > 0.7f && w.globals[w.density] < 0.9f);
    w.game.Ticks(20, 0.1f);
    CHECK(w.Value("Fog", "meanFreePath") < 50 / 0.4f);  // more than on a dry day
}

TEST(GroundFog_ChangesSlowly) {
    FogWorld w;
    w.game.frame.hour = 3;
    w.game.Ticks(5, 0.1f);
    for (int i = 0; i < 25; ++i) {  // the clock runs, it does not leap
        w.game.frame.hour += 0.1f;
        w.game.Ticks(2, 0.1f);
    }
    CHECK(w.globals[w.density] < 0.75f);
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
