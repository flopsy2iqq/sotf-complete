#include "life_world.h"

using namespace sc_test;

namespace {
struct Raining : LifeWorld {
    explicit Raining(std::vector<std::string> omit = {}) : LifeWorld("rain_splash", std::move(omit)) {
        game.frame.rain = sc::Rain::kHeavy;
        game.frame.tier = sc::Tier::kHigh;
    }
};
}  // namespace

TEST(RainSplash_SplashesOnTheGroundWhereThePlayerLooks) {
    Raining w;
    w.game.Ticks(120, 1.0f / 60);
    CHECK(w.emitted.size() > 200 && w.emitted.size() < 400);  // 170 a second
    CHECK(w.rays <= static_cast<int>(w.emitted.size()) + 1);
    for (const Emitted& e : w.emitted) {
        CHECK(e.position.y > 0 && e.position.y < 0.05f);
        CHECK(e.position.z > 0);  // the camera looks along z
        CHECK(std::hypot(e.position.x, e.position.z) < 9.1f);
        CHECK(e.lifetime < 0.2f);
    }
}

TEST(RainSplash_OnTheRoofAndNotUnderIt) {
    Raining w;
    w.roofs.push_back({-50, 50, -50, 50, 3, 0});
    w.game.Ticks(60, 1.0f / 60);
    CHECK(!w.emitted.empty());
    for (const Emitted& e : w.emitted) CHECK(e.position.y > 3);
}

TEST(RainSplash_NotInSnowCavesWaterOrWithoutRain) {
    Raining w;
    const auto none = [&] {
        w.emitted.clear();
        w.game.Ticks(30, 1.0f / 60);
        return w.emitted.empty();
    };
    w.game.frame.snowing = true;
    CHECK(none());
    w.game.frame.snowing = false;
    w.game.frame.inCave = true;
    CHECK(none());
    w.game.frame.inCave = false;
    w.game.frame.rain = sc::Rain::kNone;
    CHECK(none());
    w.game.frame.rain = sc::Rain::kLight;
    w.game.On("Sons.Physics.WaterUtilities::IsPointInWaterZone", [](Call& c) { c.Return(true); });
    CHECK(none());
    w.game.On("Sons.Physics.WaterUtilities::IsPointInWaterZone", [](Call& c) { c.Return(false); });
    CHECK(!none());
}

TEST(RainSplash_AlmostNothingOnAWeakComputer) {
    Raining w;
    w.game.frame.tier = sc::Tier::kLow;
    w.game.Ticks(60, 1.0f / 60);
    CHECK(w.emitted.size() < 30);
}

TEST(RainSplash_AHitchIsNotCaughtUp) {
    Raining w;
    w.game.Ticks(1, 0.1f);
    w.emitted.clear();
    w.game.Ticks(1, 0.1f);
    CHECK(w.emitted.size() <= 4);
}

TEST(RainSplash_LeavesNothingBehind) {
    Raining w;
    w.CheckLeavesNothing([&] { w.game.Ticks(20, 1.0f / 60); });
}

TEST(RainSplash_StaysOffWithoutTheEngineCall) {
    Raining w({"UnityEngine.ParticleSystem::Emit_Injected"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}

TEST(RainSplash_TheWayOfADropIsTriedBehindTheBlackScreen) {
    Raining w;
    w.game.frame.rain = sc::Rain::kNone;
    w.game.Ticks(10, 0.1f);
    CHECK_EQ(w.rays, 1);
    CHECK_EQ(w.game.Calls("Sons.Physics.WaterUtilities::IsPointInWaterZone"), 1);
    CHECK(w.emitted.empty());
}
