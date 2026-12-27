#include "life_world.h"

using namespace sc_test;

namespace {
struct Snowing : LifeWorld {
    explicit Snowing(std::vector<std::string> omit = {}) : LifeWorld("thick_snow", std::move(omit)) {
        game.frame.rain = sc::Rain::kHeavy;
        game.frame.snowing = true;
        game.frame.tier = sc::Tier::kHigh;
    }
    size_t InASecond() {
        emitted.clear();
        game.Ticks(60, 1.0f / 60);
        return emitted.size();
    }
};
}  // namespace

TEST(ThickSnow_FallsAroundWhereThePlayerLooks) {
    Snowing w;
    w.game.Ticks(120, 1.0f / 60);
    CHECK(w.emitted.size() > 1400 && w.emitted.size() < 1900);  // 900 a second
    CHECK(w.rays * 4 <= static_cast<int>(w.emitted.size()) + 4);
    int ahead = 0;
    for (const Emitted& e : w.emitted) {
        CHECK(e.velocity.y < -1);
        CHECK(e.position.y > 0);
        CHECK(e.position.y + e.velocity.y * e.lifetime > -0.05f);  // ends on the ground
        CHECK(e.lifetime <= 5);
        ahead += e.position.z > 0;
    }
    CHECK(ahead > static_cast<int>(w.emitted.size()) * 3 / 4);
}

TEST(ThickSnow_NotThroughARoof) {
    Snowing w;
    w.roofs.push_back({-50, 50, -50, 50, 3, 0});
    w.game.Ticks(60, 1.0f / 60);
    CHECK(!w.emitted.empty());
    for (const Emitted& e : w.emitted) CHECK(e.position.y + e.velocity.y * e.lifetime > 2.95f);
}

TEST(ThickSnow_MoreTheHarderItSnows) {
    Snowing w;
    const size_t heavy = w.InASecond();
    w.game.frame.rain = sc::Rain::kMedium;
    const size_t medium = w.InASecond();
    w.game.frame.rain = sc::Rain::kLight;
    const size_t light = w.InASecond();
    CHECK(heavy > medium && medium > light && light > 0);
    w.game.frame.tier = sc::Tier::kMedium;
    CHECK(w.InASecond() < light);
}

TEST(ThickSnow_NotInRainCavesWaterOrOnAWeakComputer) {
    Snowing w;
    w.game.frame.snowing = false;
    CHECK_EQ(w.InASecond(), size_t{0});
    w.game.frame.snowing = true;
    w.game.frame.inCave = true;
    CHECK_EQ(w.InASecond(), size_t{0});
    w.game.frame.inCave = false;
    w.game.frame.underwater = true;
    CHECK_EQ(w.InASecond(), size_t{0});
    w.game.frame.underwater = false;
    w.game.frame.tier = sc::Tier::kLow;
    CHECK_EQ(w.InASecond(), size_t{0});
    w.game.frame.tier = sc::Tier::kHigh;
    CHECK(w.InASecond() > 0);
}

TEST(ThickSnow_AHitchIsNotCaughtUp) {
    Snowing w;
    w.game.Ticks(1, 0.1f);
    w.emitted.clear();
    w.game.Ticks(1, 0.1f);
    CHECK(w.emitted.size() <= 24);
}

TEST(ThickSnow_LeavesNothingBehind) {
    Snowing w;
    w.CheckLeavesNothing([&] { w.game.Ticks(20, 1.0f / 60); });
}
