#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

struct Camp : LifeWorld {
    FakeSky sky;
    std::vector<Obj*> fires;
    explicit Camp(std::vector<std::string> omit = {}) : LifeWorld("fire_smoke", std::move(omit)), sky(game) {
        game.frame.tier = sc::Tier::kHigh;
        sky.Wind(0);
    }
    // A piece of a building with a place to cook and a fire.
    Obj* Build(const char* name, Vec3 at, bool cooks = true) {
        Obj* piece = game.NewGameObject(name, {"Construction.StructureElement"});
        Obj* fire = game.NewGameObject("FireSphere", {"Rendering.FireParticle"});
        Obj* hearth = game.NewGameObject("CookingSystem");
        if (cooks) hearth = game.NewGameObject("CookingSystem", {"Construction.CookingFireNew"});
        for (Obj* part : {fire, hearth}) sc::unity::SetParent(sc::unity::TransformOf(part), sc::unity::TransformOf(piece));
        game.Set(game.Component(fire, "UnityEngine.Transform"), "position", at);
        fires.push_back(game.Component(fire, "Rendering.FireParticle"));
        List();
        return fires.back();
    }
    void List() { game.StaticField<Obj*>("Rendering.FireParticle", "FireParticles") = game.List(fires); }
    size_t In(int seconds) {
        emitted.clear();
        game.Ticks(seconds * 20, 0.05f);
        return emitted.size();
    }
    // Whether the game's camera draws it. It leaves out what is too far away, by the
    // layer, and measures to the middle of all the particles of a system (its
    // CullDistanceSettings, with Radial).
    bool Drawn() {
        if (emitted.empty()) return false;
        const int32_t layer = sc::unity::Layer(emitted[0].system);
        CHECK(layer == 0 || layer == 13);
        if (layer == 13) return true;  // CullingNone
        Vec3 low = emitted[0].position, high = low;
        for (const Emitted& e : emitted) {
            low = {std::min(low.x, e.position.x), std::min(low.y, e.position.y), std::min(low.z, e.position.z)};
            high = {std::max(high.x, e.position.x), std::max(high.y, e.position.y), std::max(high.z, e.position.z)};
        }
        return Distance((low + high) * 0.5f, game.frame.cameraPos) < 150;  // Default
    }
};

// What the picture makes of white in the sun, of the wood and of the haze over the
// sea on a clear morning, in linear light: read from pictures of the game.
constexpr float kSunlit = 1.6f, kWood = 0.19f, kHaze = 1.7f;

}  // namespace

TEST(FireSmoke_StandsHighInCalmAirAndLeansWithTheWind) {
    Camp w;
    w.Build("FireElement(Clone)", {0, 0, 30});
    CHECK(w.In(30) > 50);
    CHECK(w.emitted.size() < 75);
    float calm = 0, leans = 0;
    for (const Emitted& e : w.emitted) {
        CHECK(std::hypot(e.position.x, e.position.z - 30) < 0.4f);
        CHECK(std::fabs(e.position.y - 5) < 0.1f);
        CHECK(std::fabs(e.velocity.x) < 0.2f);
        calm += e.velocity.y * e.lifetime / static_cast<float>(w.emitted.size());
    }
    CHECK(calm > 42 && calm < 60);
    w.sky.Wind(0.6f);
    CHECK(w.In(30) > 0);
    float high = 0;
    for (const Emitted& e : w.emitted) {
        CHECK(e.velocity.x > 1);
        high += e.velocity.y * e.lifetime / static_cast<float>(w.emitted.size());
        leans += e.velocity.x * e.lifetime / static_cast<float>(w.emitted.size());
    }
    CHECK(high < calm * 0.75f && leans > 20);
}

// A landmark from afar, and next to the fire not much more than the game's own.
TEST(FireSmoke_ThickFromAfarAndThinFromNear) {
    Camp w;
    w.Build("FireElement(Clone)", {0, 0, 6});
    const auto thick = [&](float z) {
        w.game.frame.cameraPos = {0, 1.7f, z};
        w.In(3);
        float sum = 0;
        CHECK(w.In(20) > 0);
        for (const Emitted& e : w.emitted) sum += static_cast<float>(e.alpha) / 255 / static_cast<float>(w.emitted.size());
        return sum;
    };
    const float close = thick(0), away = thick(-60), farther = thick(-300);
    CHECK(close < away * 0.4f);
    CHECK(std::fabs(away - farther) < 0.08f);
    CHECK(away > 0.5f);
}

TEST(FireSmoke_IsDrawnFromFarAway) {
    Camp w;
    w.Build("FireElement(Clone)", {0, 0, 80});
    w.In(10);
    CHECK(w.Drawn());
    w.game.frame.cameraPos = {0, 60, -300};
    w.In(10);
    CHECK(w.Drawn());
}

// The camp at the lake and the cabin at the other end of the island: the smoke of
// both is one system, and its middle lies far from either.
TEST(FireSmoke_IsDrawnWithAnotherFireFarAway) {
    Camp w;
    w.Build("FireElement(Clone)", {0, 0, 80});
    w.Build("FireElement(Clone)", {590, 0, -640});
    w.In(10);
    CHECK(w.Drawn());
}

TEST(FireSmoke_DarkerThanTheHazeAndLighterThanTheWood) {
    Camp w;
    w.Build("FireElement(Clone)", {0, 0, 80});
    CHECK(w.In(30) > 50);
    for (const Emitted& e : w.emitted) {
        const float light = sc::ToLinear(static_cast<float>(e.red) / 255) * kSunlit;  // as the engine does
        CHECK(light > 3 * kWood && light < 0.65f * kHaze);
        CHECK(e.size >= 2);  // the trunk of the column, as wide as a crown of a tree in the end
    }
}

TEST(FireSmoke_NotFromTorchesAndBurningGround) {
    Camp w;
    w.Build("StandingFireElement(Clone)", {0, 0, 5});
    w.Build("Something", {3, 0, 5}, false);
    Obj* ground = w.game.NewGameObject("fire", {"Rendering.FireParticle"});
    w.fires.push_back(w.game.Component(ground, "Rendering.FireParticle"));
    w.List();
    CHECK_EQ(w.In(20), size_t{0});
}

TEST(FireSmoke_ComesOutAboveTheRoofAndNotOfACave) {
    Camp w;
    w.Build("BonFireElement(Clone)", {0, 0, 20});
    w.roofs.push_back({-5, 5, 15, 25, 7, 0});
    CHECK(w.In(10) > 0);
    for (const Emitted& e : w.emitted) CHECK(e.position.y > 7.5f && e.position.y < 8.5f);
    w.roofs[0].height = 30;  // a mountain
    w.In(2);
    CHECK_EQ(w.In(10), size_t{0});
}

TEST(FireSmoke_GoesOnWhileItsFireIsOnlyUnloaded) {
    Camp w;
    w.Build("FireElement(Clone)", {0, 0, 300});
    CHECK(w.In(10) > 0);
    w.fires.clear();
    w.List();
    CHECK(w.In(10) > 0);
    // From near one sees that it is out.
    w.game.frame.cameraPos = {0, 1.7f, 250};
    w.In(2);
    CHECK_EQ(w.In(10), size_t{0});
}

TEST(FireSmoke_TheNearestFiresOnAWeakComputer) {
    Camp w;
    w.game.frame.tier = sc::Tier::kLow;
    w.Build("FireElement(Clone)", {0, 0, 80});
    w.Build("FireElement(Clone)", {0, 0, 20});
    CHECK(w.In(20) > 0);
    for (const Emitted& e : w.emitted) CHECK(e.position.z < 21);
}

TEST(FireSmoke_AFireThatDiesInTheList) {
    Camp w;
    Obj* fire = w.Build("FireElement(Clone)", {0, 0, 20});
    CHECK(w.In(10) > 0);
    w.game.Kill(sc::unity::GameObjectOf(fire));
    w.In(2);
    CHECK_EQ(w.In(10), size_t{0});
    CHECK(w.Status().state == State::kRunning);
}

TEST(FireSmoke_LeavesNothingBehind) {
    Camp w;
    w.Build("FireElement(Clone)", {0, 0, 20});
    w.CheckLeavesNothing([&] { w.game.Ticks(60, 0.1f); });
}

TEST(FireSmoke_StaysOffWithoutTheListOfFires) {
    LifeWorld w("fire_smoke", {"Rendering.FireParticle::FireParticles"});
    w.game.Ticks(3);
    CHECK(w.Status().state == State::kUnavailable);
}
