// fish_jump: only on a calm lake, up and down and a splash, never sent to others;
// and a frozen lake, a wind that gets up and a dam that is gone in the middle of it.
#include "wings_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {
constexpr const char* kMesh = "sotf-complete fish";

struct Shore : WingsWorld {
    explicit Shore(float height = 19.5f) : WingsWorld("fish_jump") {
        lakes.push_back({-60, 60, 5, 120, height});
        sky.Sun(8);
    }
};
}  // namespace

TEST(FishJump_LeapsAndFallsBackWithASplash) {
    Shore w;
    REQUIRE(w.Wait(kMesh, 120));
    float high = 0;
    int frames = 0;
    Vec3 last{};
    while (true) {
        const auto shown = w.Show(kMesh);
        if (shown.empty()) break;
        last = WingsWorld::Middle(shown);
        high = std::max(high, last.y);
        CHECK(std::hypot(last.x, last.z) > 3.5f && std::hypot(last.x, last.z) < 25);
        REQUIRE(++frames < 90);
        w.game.Ticks(1, 1.0f / 30);
    }
    CHECK(frames > 8);
    CHECK(high > 19.7f && high < 21.5f);
    REQUIRE(w.splashes.size() == 1);
    CHECK(std::fabs(w.splashes[0].y - 19.5f) < 1e-3f);
    CHECK(Distance(w.splashes[0], last) < 0.6f);
}

TEST(FishJump_SomeInAnEveningAndMoreOftenWhenTheSunIsLow) {
    size_t jumps[2] = {};
    for (int i = 0; i < 2; ++i) {
        Shore w;
        w.sky.Sun(i ? 50.0f : 8.0f);
        w.Seconds(600);
        jumps[i] = w.splashes.size();
    }
    CHECK(jumps[0] > 30 && jumps[0] < 120);
    CHECK(jumps[1] > 5 && jumps[1] < jumps[0]);
}

TEST(FishJump_OnlyOnACalmLakeInTheWarmSeasons) {
    struct Case {
        sc::Season season;
        float wind;
        sc::Rain rain;
        float height;
        bool jumps;
    };
    using S = sc::Season;
    using R = sc::Rain;
    for (const Case& c : {Case{S::kSummer, 0.2f, R::kNone, 19.5f, true}, Case{S::kWinter, 0.2f, R::kNone, 19.5f, false},
                          Case{S::kSummer, 0.7f, R::kNone, 19.5f, false}, Case{S::kSummer, 0.2f, R::kMedium, 19.5f, false},
                          Case{S::kSummer, 0.2f, R::kNone, 14.0f, false}}) {  // the last is the sea
        Shore w(c.height);
        w.game.frame.season = c.season;
        w.game.frame.wind = c.wind;
        w.game.frame.rain = c.rain;
        w.Seconds(180);
        CHECK_EQ(!w.splashes.empty(), c.jumps);
    }
    WingsWorld dry("fish_jump");
    dry.Seconds(120);
    CHECK(dry.splashes.empty());
    CHECK(dry.rays < 200);  // no lake: hardly a look
}

TEST(FishJump_TheLakeIsGoneTheWindGetsUpThePlayerDives) {
    Shore w;
    REQUIRE(w.Wait(kMesh, 120));
    w.game.Ticks(20, 0);  // the pause menu
    CHECK(!w.Show(kMesh).empty());
    w.lakes.clear();
    w.game.frame.wind = 1;
    w.Seconds(5);
    CHECK(w.Show(kMesh).empty());
    w.lakes.push_back({-60, 60, 5, 120, 19.5f});
    w.game.frame.wind = 0.1f;
    REQUIRE(w.Wait(kMesh, 120));
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(1);
    CHECK(w.Show(kMesh).empty());
    CHECK(w.Status().state == State::kRunning);
}

TEST(FishJump_LeavesNothingBehind) {
    Shore w;
    w.LeavesNothing([&] { w.Seconds(40); });
    CHECK(!w.splashes.empty());
}

TEST(FishJump_StaysOffWithoutTheSplash) {
    LifeWorld w("fish_jump", {"Sons.Weapon.ImpactEffectManager::SpawnSplash"});
    w.game.Ticks(3);
    CHECK(w.Status().state == State::kUnavailable);
}
