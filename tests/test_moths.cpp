#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

struct Evening : LifeWorld {
    std::vector<Vec3> shown;
    explicit Evening(std::vector<std::string> omit = {}) : LifeWorld("moths", std::move(omit)) {
        game.frame.tier = sc::Tier::kHigh;
        game.frame.night = true;
        game.frame.wind = 0.2f;
        game.On("UnityEngine.ParticleSystem::SetParticles", [this](Call& c) {
            shown.clear();
            const auto raw = sc::unity::RawArray(c.Arg<Obj*>(0), 0x84);
            for (int32_t i = 0; i < c.Arg<int32_t>(1); ++i) {
                Vec3 at;
                std::memcpy(&at, raw.data() + i * 0x84, sizeof(at));
                shown.push_back(at);
            }
        });
    }
    Obj* Lamp(Vec3 at, Obj* parent = nullptr) {
        Obj* go = game.NewGameObject("Lamp", {"UnityEngine.Light"});
        Obj* light = game.Component(go, "UnityEngine.Light");
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", at);
        game.Set(light, "type", int32_t{2});
        game.Set(light, "intensity", 300.0f);
        game.Set(light, "range", 8.0f);
        if (parent) sc::unity::SetParent(sc::unity::TransformOf(go), parent);
        return light;
    }
    size_t After(int seconds) {
        game.Ticks(seconds * 30, 1.0f / 30);
        return shown.size();
    }
};

}  // namespace

TEST(Moths_CircleAroundALampAtNight) {
    Evening w;
    const Vec3 lamp{1, 2, 5};
    w.Lamp(lamp);
    w.Lamp({0, 2, 60});
    CHECK_EQ(w.After(30), size_t{7});
    for (int i = 0; i < 300; ++i) {
        const auto before = w.shown;
        w.game.Ticks(1, 1.0f / 30);
        REQUIRE(w.shown.size() == before.size());
        for (size_t m = 0; m < before.size(); ++m) {
            CHECK(Distance(w.shown[m], lamp) < 1.6f);
            CHECK(Distance(w.shown[m], before[m]) < 0.09f);  // no jumps
        }
    }
}

TEST(Moths_NotAroundALightInAHand) {
    Evening w;
    Obj* carried = w.Lamp({1, 2, 5});
    for (int i = 0; i < 600; ++i) {
        w.game.Set(sc::unity::TransformOf(carried), "position", Vec3{1 + static_cast<float>(i) * 0.02f, 2, 5});
        w.game.Ticks(1, 1.0f / 30);
        CHECK(w.shown.empty());
    }
    w.game.Kill(sc::unity::GameObjectOf(carried));
    w.Lamp({0, 1.5f, 0.4f}, w.game.frame.player);  // the player's own, and nobody moves
    w.Lamp({0, 1.9f, -0.4f}, w.game.frame.cameraTransform);
    CHECK_EQ(w.After(30), size_t{0});
}

TEST(Moths_LeaveWhenTheLampGoesOut) {
    Evening w;
    Obj* lamp = w.Lamp({1, 2, 5});
    CHECK(w.After(20) > 0);
    w.game.Set(lamp, "enabled", false);
    CHECK_EQ(w.After(4), size_t{0});
    w.game.Set(lamp, "enabled", true);
    CHECK(w.After(20) > 0);
    w.game.Kill(sc::unity::GameObjectOf(lamp));
    CHECK_EQ(w.After(4), size_t{0});
    CHECK(w.Status().state == State::kRunning);
}

TEST(Moths_OnlyInMildDryNights) {
    Evening w;
    w.Lamp({1, 2, 5});
    w.game.frame.night = false;
    CHECK_EQ(w.After(20), size_t{0});
    w.game.frame.night = true;
    w.game.frame.season = sc::Season::kWinter;
    CHECK_EQ(w.After(20), size_t{0});
    w.game.frame.season = sc::Season::kAutumn;
    const size_t autumn = w.After(30);
    CHECK(autumn > 0 && autumn < 7);
    w.game.frame.rain = sc::Rain::kMedium;
    CHECK_EQ(w.After(4), size_t{0});
}

TEST(Moths_KeepTheirDistanceFromAFire) {
    Evening w;
    w.Lamp({1, 0.3f, 5});
    Obj* fire = w.game.NewGameObject("fire", {"Rendering.FireParticle"});
    w.game.Set(w.game.Component(fire, "UnityEngine.Transform"), "position", Vec3{1, 0.1f, 5});
    w.game.StaticField<Obj*>("Rendering.FireParticle", "FireParticles") =
        w.game.List({w.game.Component(fire, "Rendering.FireParticle")});
    REQUIRE(w.After(30) > 0);
    float height = 0;
    for (const Vec3 at : w.shown) height += at.y / static_cast<float>(w.shown.size());
    CHECK(height > 0.8f);
}

TEST(Moths_NeverMoreThanThereIsRoomFor) {
    Evening w;
    Option("moths", "amount", "3");
    w.Lamp({1, 2, 5});
    w.Lamp({-4, 2, 5});
    CHECK_EQ(w.After(90), size_t{24});
    Option("moths", "amount", "1");
}

TEST(Moths_LeaveNothingBehind) {
    Evening w;
    w.Lamp({1, 2, 5});
    w.CheckLeavesNothing([&] { w.game.Ticks(200, 0.1f); });
}

TEST(Moths_StayOffWithoutAFieldTheyNeed) {
    LifeWorld w("moths", {"Rendering.FireParticle::FireParticles"});
    w.game.Ticks(3);
    CHECK(w.Status().state == State::kUnavailable);
}
