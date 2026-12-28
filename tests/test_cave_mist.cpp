// cave_mist: low and thin wisps in the open air of a cave, nowhere else.
#include "cave_world.h"

using namespace sc_test;

namespace {
struct Mist : CaveWorld {
    explicit Mist(const std::vector<std::string>& omit = {}) : CaveWorld("cave_mist", omit) {}
};
}  // namespace

TEST(CaveMist_LiesLowAndFitsTheTunnel) {
    Mist w;
    w.game.Ticks(20 * 60, 0.05f);
    std::printf("  %zu wisps in a minute\n", w.emitted.size());
    CHECK(w.emitted.size() > 90 && w.emitted.size() < 260);
    for (const Emitted& e : w.emitted) {
        CHECK(w.Inside(e.position));
        CHECK(e.position.y < 0.5f);
        CHECK(e.size <= 3.2f && e.size > 0.5f);
        CHECK(e.alpha < 220);  // times the 0.1 of the material: 9 % at most
        CHECK(sc::Distance({e.position.x, 1.7f, e.position.z}, w.game.frame.cameraPos) > 2);
    }
}

TEST(CaveMist_OnTheWater) {
    Mist w;
    w.water = 0.9f;
    w.game.Ticks(20 * 20, 0.05f);
    REQUIRE(!w.emitted.empty());
    for (const Emitted& e : w.emitted) CHECK(e.position.y > 0.9f && e.position.y < 1.4f);
}

TEST(CaveMist_NarrowPlacesStayClear) {
    Mist w;
    w.half = 0.6f;
    w.long_ = 2;
    w.game.Ticks(20 * 20, 0.05f);
    CHECK(w.emitted.empty());
}

TEST(CaveMist_InNaturalCavesOnly) {
    Mist w;
    w.Area(32);
    w.game.Ticks(200, 0.05f);
    CHECK(w.emitted.empty());
    w.Outside();
    w.game.Ticks(200, 0.05f);
    CHECK(w.emitted.empty());
}

TEST(CaveMist_TheInventoryDoesNotMakeItThicker) {
    Mist w;
    w.game.Ticks(20 * 15, 0.05f);
    for (int i = 0; i < 20; ++i) {
        w.game.frame.inInventory = true;
        w.game.Ticks(2, 0.05f);
        w.emitted.clear();
        w.game.frame.inInventory = false;
        w.game.Ticks(2, 0.05f);
        CHECK(w.emitted.size() <= 2);
    }
}

TEST(CaveMist_LeavesNothingBehind) {
    Mist w;
    w.CheckLeavesNothing([&] { w.game.Ticks(40, 0.05f); });
}

TEST(CaveMist_StaysOffWithoutTheMaterials) {
    Mist w({"Sons.Weapon.ImpactEffectManager"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}
