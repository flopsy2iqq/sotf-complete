#include "child_process.h"
#include "light_world.h"

using namespace sc_test;

namespace {

struct CaveWorld : LightWorld {
    explicit CaveWorld(std::vector<std::string> omit = {}) : LightWorld("cave_eyes", std::move(omit)) {
        Obj* exposure = NewComponent("Exposure");
        Param(exposure, "limitMinCurveMap", kRp + "AnimationCurveParameter", Curve(4));
        Look({exposure});
    }
    void Enter(bool cave) {
        game.frame.inCave = cave;
        game.frame.inOutsideWorld = !cave;
    }
};

}  // namespace

TEST(CaveEyes_DoesNothingOutside) {
    CaveWorld w;
    const int volumes = w.game.Living("UnityEngine.Rendering.Volume");
    w.game.Ticks(50, 0.1f);
    CHECK(w.Runs());
    CHECK_EQ(w.game.Living("UnityEngine.Rendering.Volume"), volumes);
    CHECK(!w.EyeLight());
}

TEST(CaveEyes_AdaptSlowlyInACave) {
    CaveWorld w;
    w.Enter(true);
    w.game.Ticks(20, 0.1f);
    const float early = w.Floor();
    CHECK(early < 4 && early > 3.5f);
    w.game.Ticks(130, 0.1f);
    CHECK(About(w.Floor(), 2.4f));
    CHECK(About(w.Weight("sotf-complete cave eyes"), 1));
    CHECK(About(w.Weight("sotf-complete cave shadows"), 0.5f));
    CHECK(w.Overrides("ShadowsMidtonesHighlights", "shadows"));
}

TEST(CaveEyes_BrighterUnderALampButNotInTheInventory) {
    CaveWorld w;
    w.Enter(true);
    w.game.Ticks(150, 0.1f);
    CHECK(About(w.Value("Exposure", "compensation"), 0.5f));
    w.game.frame.inInventory = true;
    w.game.Ticks(10, 0.1f);
    CHECK(!w.Overrides("Exposure", "compensation"));
    CHECK(About(w.Floor(), 2.4f));
}

TEST(CaveEyes_TheLightStandsBehindTheHead) {
    CaveWorld w;
    w.Enter(true);
    w.game.Ticks(150, 0.1f);
    Obj* light = w.EyeLight();
    REQUIRE(light);
    CHECK(About(w.game.Get<float>(light, "intensity"), 45, 0.3f));
    CHECK_EQ(w.game.Get<int32_t>(light, "shadows"), 0);
    CHECK_EQ(w.game.Get<float>(w.DataOf(light), "volumetricDimmer"), 0.0f);
    const auto at = w.game.Get<sc::Vec3>(w.game.Component(light, "UnityEngine.Transform"), "position");
    CHECK(at.z < w.game.frame.cameraPos.z - 2 && at.y > w.game.frame.cameraPos.y + 1);
    w.game.frame.inInventory = true;
    w.game.Ticks(1);
    CHECK(!sc::unity::IsActive(light));
    w.game.frame.inInventory = false;
    w.game.Ticks(1);
    CHECK(sc::unity::IsActive(light));
}

TEST(CaveEyes_BunkersGetTheEyesButNoLight) {
    CaveWorld w;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(150, 0.1f);
    CHECK(About(w.Floor(), 2.4f));
    CHECK_EQ(w.Weight("sotf-complete cave shadows"), 0.0f);
    CHECK(!w.EyeLight());
}

TEST(CaveEyes_GoBackQuicklyOutside) {
    CaveWorld w;
    w.Enter(true);
    w.game.Ticks(150, 0.1f);
    w.Enter(false);
    w.game.Ticks(25, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete cave eyes"), -1.0f);
    CHECK(!w.EyeLight());
}

TEST(CaveEyes_FollowTheGamesOwnLimit) {
    LightWorld w("cave_eyes");
    Obj* exposure = w.NewComponent("Exposure");
    w.Param(exposure, "limitMinCurveMap", kRp + "AnimationCurveParameter", w.Curve(5));
    w.Look({exposure});
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(150, 0.1f);
    CHECK(About(w.Floor(), 3.4f));
}

TEST(CaveEyes_SurviveTheLossOfTheirObjects) {
    CaveWorld w;
    w.Enter(true);
    w.game.Ticks(150, 0.1f);
    w.game.Kill(sc::unity::GameObjectOf(w.OwnVolume("sotf-complete cave eyes")));
    w.game.Kill(sc::unity::GameObjectOf(w.EyeLight()));
    w.game.Ticks(100, 0.1f);
    CHECK(w.Runs());
    CHECK(About(w.Floor(), 2.4f));
    CHECK(w.EyeLight() != nullptr);
}

// In the game nothing was ever bound before. Whatever is remembered about the
// game's classes must not take that for "already looked up".
TEST(Child_CaveEyesInAFreshProcess) {
    CaveWorld w;
    w.Enter(true);
    w.game.Ticks(150, 0.1f);
    CHECK(w.Runs());
    CHECK(About(w.Floor(), 2.4f));
    // The parameter is still an object of its class.
    Obj* limit = w.game.Field<Obj*>(w.Own("Exposure"), "limitMinCurveMap");
    CHECK(sc::Il2CppApi::Get().ClassName(sc::Il2CppApi::Get().ClassOf(limit)) == "AnimationCurveParameter");
}
TEST(CaveEyes_WorkInAFreshProcess) { CHECK_EQ(RunChildTest("Child_CaveEyesInAFreshProcess"), 0); }

TEST(CaveEyes_LeavesNothingBehind) {
    CaveWorld w;
    w.Enter(true);
    w.LeavesNothing();
}

TEST(CaveEyes_StaysOffWithoutTheCurve) {
    CaveWorld w({"UnityEngine.AnimationCurve::MoveKey"});
    w.Enter(true);
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
