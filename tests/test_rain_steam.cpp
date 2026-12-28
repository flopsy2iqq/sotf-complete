#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

struct Wet : LifeWorld {
    FakeSky sky;
    explicit Wet(std::vector<std::string> omit = {}) : LifeWorld("rain_steam", std::move(omit)), sky(game) {
        game.frame.tier = sc::Tier::kHigh;
        sky.Sun(35);
    }
    void AfterTheRain() {
        game.frame.rain = sc::Rain::kHeavy;
        game.frame.wetness = 0.9f;
        sky.Storm(0.7f);
        game.Ticks(30, 0.1f);
        game.frame.rain = sc::Rain::kNone;
        sky.Storm(0);
    }
    size_t In(int seconds) {
        emitted.clear();
        game.Ticks(seconds * 20, 0.05f);
        return emitted.size();
    }
};

}  // namespace

TEST(RainSteam_RisesWhenTheSunComesOut) {
    Wet w;
    CHECK_EQ(w.In(10), size_t{0});  // it has not rained
    w.AfterTheRain();
    CHECK(w.In(10) > 0);
    const size_t full = w.In(20);
    CHECK(full > 250 && full < 450);  // 20 a second
    for (const Emitted& e : w.emitted) {
        CHECK(e.position.y > 0 && e.position.y < 0.5f);  // at the ground
        CHECK(e.velocity.y > 0.04f && e.velocity.y < 0.3f);
        const float away = std::hypot(e.position.x, e.position.z);
        CHECK(away > 6.5f && away < 41);  // nothing next to the eye
        // Large and thin: no single one may be seen as a thing.
        CHECK(e.size > 2);
    }
    CHECK(w.In(6 * 60) > 0);
    CHECK_EQ(w.In(10), size_t{0});
}

TEST(RainSteam_FromTheRoofAndNotFromTheShade) {
    Wet w;
    w.roofs.push_back({-60, 60, 0, 60, 4, 0});
    w.AfterTheRain();
    CHECK(w.In(20) > 0);
    for (const Emitted& e : w.emitted) CHECK(e.position.y > 4);
    // Something stands between everything and the sun.
    w.game.ray = [&w](Vec3 from, Vec3 direction, float distance, sc::RaycastHit* hit) {
        return std::fabs(direction.y) < 0.99f || w.Ray(from, direction, distance, hit);
    };
    CHECK_EQ(w.In(20), size_t{0});
}

TEST(RainSteam_OnlyInWarmSunnyWeather) {
    Wet w;
    w.AfterTheRain();
    CHECK(w.In(15) > 0);
    w.sky.Sun(-3);
    w.In(12);
    CHECK_EQ(w.In(5), size_t{0});
    w.sky.Sun(35);
    CHECK(w.In(12) > 0);
    w.game.frame.season = sc::Season::kWinter;
    w.In(12);
    CHECK_EQ(w.In(5), size_t{0});
    w.game.frame.season = sc::Season::kSpring;
    w.game.frame.wetness = 0;
    CHECK_EQ(w.In(12), size_t{0});
    w.game.frame.wetness = 1;
    w.game.frame.inCave = true;
    CHECK_EQ(w.In(12), size_t{0});
}

TEST(RainSteam_NotAfterSnow) {
    Wet w;
    w.game.frame.snowing = true;
    w.AfterTheRain();
    w.game.frame.snowing = false;
    CHECK_EQ(w.In(15), size_t{0});
}

TEST(RainSteam_LessOnAWeakComputer) {
    Wet w;
    w.AfterTheRain();
    w.In(15);
    const size_t high = w.In(10);
    w.game.frame.tier = sc::Tier::kLow;
    CHECK(w.In(10) * 3 < high);
}

TEST(RainSteam_LeavesNothingBehind) {
    Wet w;
    w.CheckLeavesNothing([&] {
        w.AfterTheRain();
        w.game.Ticks(200, 0.1f);
    });
    CHECK(!w.emitted.empty());
}

TEST(RainSteam_StaysOffWithoutTheClouds) {
    LifeWorld w("rain_steam", {"Sons.Atmosphere.CloudManager"});
    w.game.Ticks(3);
    CHECK(w.Status().state == State::kUnavailable);
}
