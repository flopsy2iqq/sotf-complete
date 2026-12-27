#include "life_world.h"

using namespace sc_test;

namespace {

struct Hut : LifeWorld {
    explicit Hut(const std::vector<std::string>& omit = {}) : LifeWorld("roof_drips", omit) {
        game.frame.rain = sc::Rain::kHeavy;
        game.frame.tier = sc::Tier::kHigh;
        // 6 by 6 metres over the player, the low side towards x = 3.
        roofs.push_back({-3, 3, -3, 3, 4, 0.3f});
    }
    // Drops are the ones that take a while to fall; splashes last a blink.
    std::vector<Emitted> Drops() const {
        std::vector<Emitted> out;
        for (const Emitted& e : emitted)
            if (e.lifetime > 0.25f) out.push_back(e);
        return out;
    }
};

}  // namespace

TEST(RoofDrips_FromTheLowEdgeOnly) {
    Hut w;
    w.game.Ticks(60 * 30, 1.0f / 60);
    const auto drops = w.Drops();
    CHECK(drops.size() > 40);
    for (const Emitted& e : drops) {
        CHECK(std::fabs(e.position.x - 3) < 0.08f);     // the edge, to a few centimetres
        CHECK(std::fabs(e.position.y - 2.2f) < 0.05f);  // its underside
        CHECK(std::fabs(e.lifetime - std::sqrt(2 * e.position.y / 9.81f)) < 0.02f);
    }
}

TEST(RoofDrips_NotThroughAGapIntoTheRoom) {
    Hut w;
    w.roofs.clear();
    w.roofs.push_back({-3, 0, -3, 3, 4, 0.3f});  // the same roof, half a metre of it missing
    w.roofs.push_back({0.5f, 3, -3, 3, 2.95f, 0.3f});
    w.game.Ticks(60 * 30, 1.0f / 60);
    CHECK(!w.Drops().empty());
    for (const Emitted& e : w.Drops()) CHECK(e.position.x > 2.8f);
}

TEST(RoofDrips_NotFromTheMiddleOfALeanTo) {
    Hut w;
    w.roofs.clear();
    w.roofs.push_back({-3, 3, -3, 3, 2.6f, 0.4f});  // comes down to 20 cm above the ground
    w.game.Ticks(60 * 30, 1.0f / 60);
    CHECK(w.Drops().empty());
}

TEST(RoofDrips_EveryDropEndsInASplash) {
    Hut w;
    w.game.Ticks(60 * 20, 1.0f / 60);
    w.game.frame.rain = sc::Rain::kNone;
    w.game.Ticks(60, 1.0f / 60);
    const size_t drops = w.Drops().size();
    CHECK(drops > 10);
    CHECK_EQ(w.emitted.size(), 2 * drops);
    for (const Emitted& e : w.emitted)
        if (e.lifetime <= 0.25f) CHECK(e.position.y > 0 && e.position.y < 0.05f);
}

TEST(RoofDrips_AFewRaysAtATime) {
    Hut w;
    int all = 0;
    for (int i = 0; i < 600; ++i) {
        w.rays = 0;
        w.game.Ticks(1, 1.0f / 60);
        CHECK(w.rays <= 3);
        all += w.rays;
    }
    CHECK(all < 600);
}

TEST(RoofDrips_GoesOnAfterTheRainUntilTheWorldIsDry) {
    Hut w;
    w.game.Ticks(60 * 20, 1.0f / 60);
    w.game.frame.rain = sc::Rain::kNone;
    w.game.frame.wetness = 0.8f;
    w.emitted.clear();
    w.game.Ticks(60 * 20, 1.0f / 60);
    CHECK(!w.emitted.empty());
    w.game.frame.wetness = 0;
    w.game.Ticks(60, 1.0f / 60);
    w.emitted.clear();
    w.game.Ticks(60 * 5, 1.0f / 60);
    CHECK(w.emitted.empty());
}

TEST(RoofDrips_NotInACaveInSnowOrInTheOpen) {
    Hut w;
    w.game.frame.inCave = true;
    w.game.Ticks(600, 1.0f / 60);
    CHECK(w.emitted.empty());
    w.game.frame.inCave = false;
    w.game.frame.snowing = true;
    w.game.Ticks(600, 1.0f / 60);
    CHECK(w.emitted.empty());
    w.game.frame.snowing = false;
    w.roofs.clear();
    w.game.Ticks(600, 1.0f / 60);
    CHECK(w.emitted.empty());
}

TEST(RoofDrips_AHouseLeftBehindStops) {
    Hut w;
    w.game.Ticks(60 * 20, 1.0f / 60);
    CHECK(!w.emitted.empty());
    w.game.frame.playerPos = {100, 0, 0};
    w.game.Ticks(60, 1.0f / 60);
    w.emitted.clear();
    w.game.Ticks(60 * 5, 1.0f / 60);
    CHECK(w.emitted.empty());
}

TEST(RoofDrips_LeavesNothingBehind) {
    Hut w;
    w.CheckLeavesNothing([&] { w.game.Ticks(60 * 5, 1.0f / 60); });
}

TEST(RoofDrips_StaysOffWithoutTheEngineCall) {
    Hut w({"UnityEngine.ParticleSystem/LimitVelocityOverLifetimeModule::set_dampen_Injected"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}
