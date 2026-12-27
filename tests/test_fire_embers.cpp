#include "life_world.h"

using namespace sc_test;

namespace {

struct Camp : LifeWorld {
    std::vector<Obj*> fires;
    explicit Camp(const std::vector<std::string>& omit = {}) : LifeWorld("fire_embers", omit) {
        game.frame.tier = sc::Tier::kHigh;
    }
    Obj* Light(Vec3 at) {
        Obj* go = game.NewGameObject("fire", {"Rendering.FireParticle"});
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", at);
        fires.push_back(game.Component(go, "Rendering.FireParticle"));
        List();
        return go;
    }
    void List() {
        game.StaticField<Obj*>("Rendering.FireParticle", "FireParticles") = game.List(fires);
    }
};

}  // namespace

TEST(FireEmbers_RiseFromAFireNearby) {
    Camp w;
    w.Light({0, 0, 3});
    w.Light({0, 0, 60});
    w.game.Ticks(60 * 10, 1.0f / 60);
    CHECK(w.emitted.size() > 25 && w.emitted.size() < 120);
    for (const Emitted& e : w.emitted) {
        CHECK(std::hypot(e.position.x, e.position.z - 3) < 0.3f);
        CHECK(e.velocity.y > 0.5f);
    }
}

TEST(FireEmbers_GoOutUnderARoof) {
    Camp w;
    w.Light({0, 0, 3});
    w.roofs.push_back({-5, 5, -5, 5, 2.5f, 0});
    w.game.Ticks(60 * 20, 1.0f / 60);
    CHECK(!w.emitted.empty());
    for (const Emitted& e : w.emitted) CHECK(e.position.y + e.velocity.y * e.lifetime < 2.5f);
}

TEST(FireEmbers_OnlyTheNearestFires) {
    Camp w;
    w.game.frame.tier = sc::Tier::kLow;
    w.Light({0, 0, 8});
    w.Light({0, 0, 3});
    w.game.Ticks(60 * 5, 1.0f / 60);
    CHECK(!w.emitted.empty());
    for (const Emitted& e : w.emitted) CHECK(e.position.z < 4);
}

TEST(FireEmbers_AFireThatGoesOut) {
    Camp w;
    Obj* go = w.Light({0, 0, 3});
    w.game.Ticks(120, 1.0f / 60);
    CHECK(!w.emitted.empty());
    w.game.Kill(go);  // still in the list for a moment
    w.game.Ticks(60, 1.0f / 60);
    w.fires.clear();
    w.List();
    w.emitted.clear();
    w.game.Ticks(120, 1.0f / 60);
    CHECK(w.emitted.empty());
    CHECK(w.Status().state == sc::runner::State::kRunning);
}

TEST(FireEmbers_LeavesNothingBehind) {
    Camp w;
    w.Light({0, 0, 3});
    w.CheckLeavesNothing([&] { w.game.Ticks(60, 1.0f / 60); });
}

TEST(FireEmbers_StaysOffWithoutTheListOfFires) {
    Camp w({"Rendering.FireParticle::FireParticles"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}
