#include "life_world.h"

using namespace sc_test;

namespace {
struct Indoors : LifeWorld {
    explicit Indoors(std::vector<std::string> omit = {}) : LifeWorld("dust_motes", std::move(omit)) {
        game.frame.room = sc::Room::kWalls;
    }
    int Systems() const { return game.Living("UnityEngine.ParticleSystem") - 3; }  // without the prefabs
};
}  // namespace

TEST(DustMotes_OnlyInARoomAndNotInACave) {
    Indoors w;
    w.game.frame.room = sc::Room::kOpenRoof;
    w.Switch(false);
    w.game.Ticks(25, 0.1f);  // past the black screen, behind which the system is made anyway
    w.Switch(true);
    w.game.Ticks(10, 0.1f);
    CHECK_EQ(w.Systems(), 0);
    w.game.frame.room = sc::Room::kWalls;
    w.game.frame.inCave = true;
    w.game.Ticks(10, 0.1f);
    CHECK_EQ(w.Systems(), 0);
    w.game.frame.inCave = false;
    w.game.Ticks(10, 0.1f);
    CHECK_EQ(w.Systems(), 1);
}

TEST(DustMotes_TheBoxFollowsTheEye) {
    Indoors w;
    Vec3 at{};
    w.game.On("UnityEngine.Transform::set_position", [&](Call& c) { at = c.Arg<Vec3>(0); });
    w.game.Ticks(2, 0.1f);
    w.game.frame.cameraPos = {5, 2, 5};
    w.game.Ticks(1, 0.1f);
    CHECK(sc::Distance(at, {5, 2, 6.2f}) < 0.01f);
}

TEST(DustMotes_LeavesNothingBehind) {
    Indoors w;
    w.CheckLeavesNothing([&] {
        w.game.Ticks(5, 0.1f);
        CHECK_EQ(w.Systems(), 1);
    });
}

TEST(DustMotes_StaysOffWithoutTheMaterialClass) {
    Indoors w({"Sons.Weapon.ImpactEffectManager"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}
