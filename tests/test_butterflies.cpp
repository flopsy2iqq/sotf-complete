// butterflies and dragonflies: where and when, how they give way to the player, and
// what an evening does to them: a shower, nightfall, the player who runs away.
#include "wings_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {
constexpr const char* kButterflies = "sotf-complete butterflies";
constexpr const char* kDragonflies = "sotf-complete dragonflies";

// Middle of each animal: `each` triangles belong to one, but they are sorted by
// distance. So by what lies together.
std::vector<Vec3> Animals(const std::vector<Seen>& shown, float size) {
    std::vector<Vec3> out;
    for (const Seen& s : shown)
        if (std::none_of(out.begin(), out.end(), [&](Vec3 o) { return Distance(o, s.Middle()) < size * 2.5f; }))
            out.push_back(s.Middle());
    return out;
}
}  // namespace

TEST(Butterflies_FlutterOverAMeadowInTheSun) {
    WingsWorld w("butterflies");
    w.Seconds(40);
    const auto all = Animals(w.Show(kButterflies), 0.04f);
    CHECK(all.size() >= 3 && all.size() <= 4);
    for (int i = 0; i < 900; ++i) {
        w.game.Ticks(1, 1.0f / 30);
        for (const Vec3 at : Animals(w.Show(kButterflies), 0.04f)) {
            CHECK(at.y > WingsWorld::kGround - 0.05f && at.y < WingsWorld::kGround + 4);
            CHECK(Distance(at, w.game.frame.cameraPos) < 17);
        }
    }
}

TEST(Butterflies_NotInTheWetTheColdTheDarkOrTheForest) {
    for (int c = 0; c < 7; ++c) {
        WingsWorld w("butterflies");
        if (c == 0) w.sky.Sun(5);
        if (c == 1) w.game.frame.rain = sc::Rain::kLight;
        if (c == 2) w.game.frame.season = sc::Season::kWinter;
        if (c == 3) w.game.frame.wetness = 0.8f;
        if (c == 4) w.game.frame.wind = 0.8f;
        if (c == 5)
            for (int i = 0; i < 12; ++i) w.Tree(static_cast<float>(i) - 6, 7);
        if (c == 6) w.game.frame.openness = 0.2f;
        w.Seconds(30);
        CHECK(w.Show(kButterflies).empty());
    }
}

TEST(Butterflies_AShowerAndAPlayerWhoRunsAway) {
    WingsWorld w("butterflies");
    w.Seconds(40);
    REQUIRE(!w.Show(kButterflies).empty());
    w.game.frame.rain = sc::Rain::kMedium;
    w.Seconds(12);
    CHECK(w.Show(kButterflies).empty());
    w.game.frame.rain = sc::Rain::kNone;
    w.Seconds(40);
    REQUIRE(!w.Show(kButterflies).empty());
    w.game.frame.cameraPos.x += 200;
    w.game.frame.playerPos.x += 200;
    w.Seconds(2);
    for (const Vec3 at : Animals(w.Show(kButterflies), 0.04f)) CHECK(at.x > 180);
    w.Seconds(30);
    CHECK(!w.Show(kButterflies).empty());
}

TEST(Butterflies_LeaveNothingBehind) {
    WingsWorld w("butterflies");
    w.LeavesNothing([&] { w.Seconds(15); });
}

TEST(Dragonflies_OverTheWaterAndAwayFromThePlayer) {
    WingsWorld w("dragonflies");
    w.lakes.push_back({-30, 30, 3, 40, 19.4f});
    w.Seconds(60);
    auto all = Animals(w.Show(kDragonflies), 0.08f);
    CHECK(all.size() >= 3 && all.size() <= 4);
    for (int i = 0; i < 900; ++i) {
        w.game.Ticks(1, 1.0f / 30);
        for (const Vec3 at : Animals(w.Show(kDragonflies), 0.08f)) CHECK(at.y > 19.4f && at.y < 21.5f && at.z > 2);
    }
    all = Animals(w.Show(kDragonflies), 0.08f);
    REQUIRE(!all.empty());
    // The player steps up to one.
    w.game.frame.cameraPos = all[0] + Vec3{0.6f, 0.3f, 0};
    w.game.frame.playerPos = w.game.frame.cameraPos - Vec3{0, 1.7f, 0};
    w.Seconds(1.5f);
    for (const Vec3 at : Animals(w.Show(kDragonflies), 0.08f)) CHECK(Distance(at, w.game.frame.cameraPos) > 0.9f);
}

TEST(Dragonflies_OnlyAtWaterOnWarmDryDays) {
    for (int c = 0; c < 6; ++c) {
        WingsWorld w("dragonflies");
        w.lakes.push_back({-30, 30, 3, 40, c == 5 ? 14.0f : 19.4f});
        if (c == 0) w.lakes.clear();
        if (c == 1) w.sky.Sun(-3);
        if (c == 2) w.game.frame.season = sc::Season::kWinter;
        if (c == 3) w.game.frame.rain = sc::Rain::kLight;
        if (c == 4) w.game.frame.inCave = true;
        w.Seconds(30);
        CHECK(w.Show(kDragonflies).empty());
    }
}

TEST(Dragonflies_NightfallAndNothingLeft) {
    WingsWorld w("dragonflies");
    w.lakes.push_back({-30, 30, 3, 40, 19.4f});
    w.Seconds(30);
    REQUIRE(!w.Show(kDragonflies).empty());
    w.sky.Sun(-3);
    w.Seconds(6);
    CHECK(!w.sky.Shown(kDragonflies));
    w.sky.Sun(40);
    w.LeavesNothing([&] { w.Seconds(15); });
}

TEST(Butterflies_StayOffWithoutTheTrees) {
    for (const char* id : {"butterflies", "dragonflies"}) {
        LifeWorld w(id, {"Sons.TerrainDetail.TreeManager::GetTreeCountInSphere"});
        w.game.Ticks(3);
        CHECK(w.Status().state == State::kUnavailable);
    }
}
