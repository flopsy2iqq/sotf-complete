// dusk_bats: at dusk over a clearing, a stream out of a cave once an evening; and
// the player who walks into that cave, a roof, and rain.
#include "wings_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {
constexpr const char* kMesh = "sotf-complete bats";

struct Dusk : WingsWorld {
    Dusk() : WingsWorld("dusk_bats") {
        sky.Sun(2);
        game.frame.hour = 18;
    }
    size_t Bats() { return (Show(kMesh).size() + 19) / 20; }
};
}  // namespace

TEST(DuskBats_HuntOverTheClearing) {
    Dusk w;
    w.Seconds(60);
    CHECK_EQ(w.Bats(), size_t{6});
    float nearest = 99, farthest = 0;
    for (int i = 0; i < 1200; ++i) {
        const auto before = w.Show(kMesh);
        w.game.Ticks(1, 1.0f / 30);
        const auto after = w.Show(kMesh);
        REQUIRE(before.size() == after.size());
        for (size_t t = 0; t < after.size(); t += 20) {
            const Vec3 at = after[t].Middle();
            CHECK(Distance(at, before[t].Middle()) < 0.65f);  // fast, but no jumps
            nearest = std::min(nearest, Distance(at, w.game.frame.cameraPos));
            farthest = std::max(farthest, Distance(at, w.game.frame.cameraPos));
        }
    }
    CHECK(nearest > 1.2f);
    CHECK(farthest < 40);
    w.sky.Sun(-5);  // the sky is black by now
    w.Seconds(20);
    CHECK_EQ(w.Bats(), size_t{0});
    CHECK(!w.sky.Shown(kMesh));
}

TEST(DuskBats_NotByDayInRainInWinterOrUnderARoof) {
    for (int c = 0; c < 7; ++c) {
        Dusk w;
        if (c == 0) w.sky.Sun(20);
        if (c == 1) w.game.frame.rain = sc::Rain::kLight;
        if (c == 2) w.game.frame.season = sc::Season::kWinter;
        if (c == 3) w.game.frame.openness = 0.1f;
        if (c == 4) w.land = false;
        if (c == 5) w.game.frame.wind = 0.9f;
        if (c == 6) w.sky.Sun(-8);
        w.Seconds(40);
        CHECK_EQ(w.Bats(), size_t{0});
    }
}

TEST(DuskBats_AStreamLeavesTheCaveOnce) {
    Dusk w;
    w.land = false;  // no others
    w.Cave({5, WingsWorld::kGround, 30});
    w.game.frame.cameraForward = {0, 0, -1};
    w.Seconds(20);
    CHECK_EQ(w.Bats(), size_t{0});  // the player looks the other way
    w.game.frame.cameraForward = {0, 0, 1};
    w.Seconds(3);
    REQUIRE(w.Bats() > 3);
    CHECK(Distance(WingsWorld::Middle(w.Show(kMesh)), {5, WingsWorld::kGround, 30}) < 22);
    size_t most = 0;
    for (int i = 0; i < 40; ++i) {
        w.Seconds(0.5f);
        most = std::max(most, w.Bats());
    }
    CHECK(most > 20);
    w.Seconds(30);
    CHECK_EQ(w.Bats(), size_t{0});
    w.Seconds(60);
    CHECK_EQ(w.Bats(), size_t{0});  // not again this evening
    w.sky.Sun(40);
    w.Seconds(10);
    w.sky.Sun(1);
    w.Seconds(12);
    CHECK(w.Bats() > 3);  // the next one
    w.game.frame.inCave = true;  // into the cave they came from
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(1);
    CHECK(!w.sky.Shown(kMesh));
}

TEST(DuskBats_LeaveNothingBehind) {
    Dusk w;
    w.LeavesNothing([&] { w.Seconds(25); });
}

TEST(DuskBats_StayOffWithoutTheCaves) {
    LifeWorld w("dusk_bats", {"Sons.Areas.CaveEntranceManager::_caveSystems"});
    w.game.Ticks(3);
    CHECK(w.Status().state == State::kUnavailable);
}
