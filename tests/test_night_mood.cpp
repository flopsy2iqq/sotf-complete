#include "light_world.h"

using namespace sc_test;

namespace {

struct NightWorld : LightWorld {
    NightWorld() : LightWorld("night_mood") {
        Obj* exposure = NewComponent("Exposure");
        Param(exposure, "limitMinCurveMap", kRp + "AnimationCurveParameter", Curve(4));
        Look({exposure});
        game.frame.night = true;
    }
};

}  // namespace

TEST(NightMood_DaysAreTheGames) {
    NightWorld w;
    w.game.frame.night = false;
    w.game.Ticks(50, 0.1f);
    CHECK(w.Runs());
    CHECK_EQ(w.Weight("sotf-complete night"), -1.0f);
}

TEST(NightMood_NightsGetALittleLighter) {
    NightWorld w;
    w.game.Ticks(210, 0.1f);
    CHECK(About(w.Floor(), 3.3f));
    CHECK_EQ(w.Weight("sotf-complete night"), 1.0f);
    REQUIRE(w.EyeLight());
    CHECK(About(w.game.Get<float>(w.EyeLight(), "intensity"), 12, 0.3f));
}

TEST(NightMood_BelowZeroTheyGetDarker) {
    NightWorld w;
    w.Option("brightness", "-1");
    w.Option("glow", "0");
    w.game.Ticks(210, 0.1f);
    CHECK(About(w.Floor(), 5));
    CHECK(!w.EyeLight());
}

TEST(NightMood_GivesWayInACave) {
    NightWorld w;
    w.game.Ticks(210, 0.1f);
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(25, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete night"), -1.0f);
    CHECK(!w.EyeLight());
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
        sc::runner::Suspend(false);
        w.game.Ticks(210, 0.1f);
        CHECK(w.Runs());
        CHECK(About(w.Floor(), 3.3f));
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
    CHECK(About(w.Floor(), 3.3f));
}

TEST(NightMood_LeavesNothingBehind) {
    NightWorld w;
    w.LeavesNothing();
}

TEST(NightMood_WithoutTheGamesVolumesItStillWorks) {
    LightWorld w("night_mood");
    w.game.frame.night = true;
    w.game.Ticks(210, 0.1f);
    CHECK(w.Runs());
    CHECK(About(w.Floor(), 3.3f));
}

TEST(NightMood_StaysOffWithoutTheExposure) {
    LightWorld w("night_mood", {"UnityEngine.Rendering.HighDefinition.Exposure::limitMinCurveMap"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
