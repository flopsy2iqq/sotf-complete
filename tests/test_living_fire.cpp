#include "light_world.h"

using namespace sc_test;

namespace {

struct FireWorld : LightWorld {
    explicit FireWorld(std::vector<std::string> omit = {}) : LightWorld("living_fire", std::move(omit)) {
        // The engine's position of a child is its parent's plus its own.
        game.On("UnityEngine.Transform::set_localPosition", [this](Call& c) {
            const auto to = c.Arg<sc::Vec3>(0);
            game.Set(c.self, "position", game.Get<sc::Vec3>(c.self, "position") + to -
                                             game.Get<sc::Vec3>(c.self, "localPosition"));
            game.Set(c.self, "localPosition", to);
        });
        Option("shadows", "on");
    }
    // Returns the flicker.
    Obj* NewFire(sc::Vec3 at, float speed = 1, float min = 14, float max = 16) {
        const std::string cls = "Sons.Lighting.LightFlicker";
        // LightFlicker inherits its fields from LightFlickerBase.
        game.SetParent(cls, "Sons.Lighting.LightFlickerBase");
        Obj* light = NewLight("FireLight", 2048, 30, {cls});
        game.Set(light, "color", sc::Color{0.88f, 0.53f, 0.1f, 1});
        game.Set(DataOf(light), "shadowNearPlane", 0.1f);
        Obj* flicker = game.Component(light, cls);
        game.Field<Obj*>(flicker, "_light") = light;
        game.Field<float>(flicker, "_minIntensity") = min;
        game.Field<float>(flicker, "_maxIntensity") = max;
        game.Field<float>(flicker, "_flickerSpeed") = speed;
        game.Set(game.Component(light, "UnityEngine.Transform"), "position", at);
        return flicker;
    }
    Obj* LightOf(Obj* flicker) { return game.Field<Obj*>(flicker, "_light"); }
    float Min(Obj* flicker) { return game.Field<float>(flicker, "_minIntensity"); }
    sc::Vec3 Local(Obj* flicker) {
        return game.Get<sc::Vec3>(game.Component(LightOf(flicker), "UnityEngine.Transform"), "localPosition");
    }
    bool Shadow(Obj* flicker) { return game.Get<int32_t>(LightOf(flicker), "shadows") != 0; }
};

}  // namespace

TEST(LivingFire_DucksInTheWind) {
    FireWorld w;
    Obj* fire = w.NewFire({5, 0, 0});
    w.game.Ticks(20, 0.1f);
    CHECK(About(w.Min(fire), 14));  // calm
    w.game.frame.wind = 1;
    float lowest = 14;
    for (int i = 0; i < 100; ++i) {
        w.game.Ticks(1, 0.1f);
        lowest = std::min(lowest, w.Min(fire));
        CHECK(w.Min(fire) <= 14.001f && w.Min(fire) >= 12.8f);
    }
    CHECK(lowest < 13.5f);
}

TEST(LivingFire_TheLightOfACampfireStandsInItsFlames) {
    FireWorld w;
    Obj* fire = w.NewFire({5, 0.2f, 0});
    Obj* torch = w.NewFire({6, 1.5f, 0}, 4, 15, 16);
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.Local(fire).y, 0.5f, 0.03f));
    CHECK(std::fabs(w.Local(torch).y) < 0.03f);
    w.Option("height", "2");
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.Local(fire).y, 2, 0.03f));
    w.Switch(false);
    w.game.Ticks(1);
    CHECK(sc::Length(w.Local(fire)) < 1e-4f);
}

TEST(LivingFire_TheLightStaysBelowALowRoof) {
    FireWorld w;
    Obj* fire = w.NewFire({5, 0.2f, 0});
    w.Option("height", "0.8");
    const float roof = 1.0f;  // above the ground
    w.game.ray = [&](sc::Vec3 from, sc::Vec3, float distance, sc::RaycastHit* hit) {
        hit->distance = roof - from.y;
        return hit->distance > 0 && hit->distance < distance;
    };
    w.game.Ticks(60, 0.1f);
    CHECK(w.Local(fire).y > 0.4f && w.Local(fire).y < 0.55f);
}

TEST(LivingFire_StrongerFires) {
    FireWorld w;
    Obj* fire = w.NewFire({5, 0, 0});
    w.Option("strength", "1");
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.Min(fire), 15));
    w.Switch(false);
    w.game.Ticks(1);
    CHECK(About(w.Min(fire), 14));
}

TEST(LivingFire_SwaysAroundItsPlace) {
    FireWorld w;
    w.Option("height", "0");
    Obj* fire = w.NewFire({5, 0, 0});
    w.game.frame.wind = 1;
    float widest = 0;
    for (int i = 0; i < 200; ++i) {
        w.game.Ticks(1, 0.05f);
        widest = std::max(widest, sc::Length(w.Local(fire)));
    }
    CHECK(widest > 0.03f && widest < 0.2f);
}

TEST(LivingFire_LeavesLampsAndSparksAlone) {
    FireWorld w;
    Obj* spark = w.NewFire({4, 0, 0}, 80, 1, 12);
    Obj* lamp = w.NewFire({5, 0, 0});
    w.game.Set(w.LightOf(lamp), "useColorTemperature", true);
    w.game.Set(w.LightOf(lamp), "colorTemperature", 6500.0f);
    w.game.frame.wind = 1;
    w.game.Ticks(50, 0.1f);
    CHECK_EQ(w.Min(spark), 1.0f);
    CHECK_EQ(w.Min(lamp), 14.0f);
}

TEST(LivingFire_TheNearestFireCastsShadowsAtNight) {
    FireWorld w;
    Obj* close = w.NewFire({5, 0, 0});
    Obj* further = w.NewFire({9, 0, 0});
    w.game.Ticks(30, 0.1f);
    CHECK(!w.Shadow(close));  // by day
    w.game.frame.night = true;
    w.game.Ticks(30, 0.1f);
    CHECK(w.Shadow(close));
    CHECK(!w.Shadow(further));
    CHECK(About(w.game.Get<float>(w.DataOf(w.LightOf(close)), "shadowDimmer"), 1));
    CHECK(About(w.game.Get<float>(w.DataOf(w.LightOf(close)), "shadowNearPlane"), 0.5f));
    w.game.frame.night = false;
    w.game.Ticks(30, 0.1f);
    CHECK(!w.Shadow(close));
    CHECK(About(w.game.Get<float>(w.DataOf(w.LightOf(close)), "shadowNearPlane"), 0.1f));
}

TEST(LivingFire_NoShadowsInTheHandOrBelowTheHighPreset) {
    FireWorld w;
    Obj* fire = w.NewFire({5, 0, 0});
    Obj* torch = w.NewFire({0.4f, 1.5f, 0.5f});
    w.game.frame.night = true;
    w.game.Ticks(30, 0.1f);
    CHECK(!w.Shadow(torch));
    CHECK(w.Shadow(fire));
    w.Option("shadows", "preset");
    w.game.Ticks(30, 0.1f);
    CHECK(!w.Shadow(fire));
    sc::settings::UsePreset(sc::Tier::kHigh);
    w.game.Ticks(30, 0.1f);
    CHECK(w.Shadow(fire));
}

TEST(LivingFire_KeepsTheGamesOwnShadows) {
    FireWorld w;
    Obj* skull = w.NewFire({5, 0, 0});
    w.game.Set(w.LightOf(skull), "shadows", 2);
    w.game.frame.night = true;
    w.game.Ticks(30, 0.1f);
    CHECK_EQ(w.game.Get<float>(w.DataOf(w.LightOf(skull)), "shadowDimmer"), 1.0f);
    w.Switch(false);
    w.game.Ticks(1);
    CHECK(w.Shadow(skull));
}

TEST(LivingFire_NoShadowsForLightsWithACachedMap) {
    FireWorld w;
    Obj* skull = w.NewFire({5, 0, 0});
    w.game.Set(w.DataOf(w.LightOf(skull)), "shadowUpdateMode", 1);
    w.game.frame.night = true;
    w.game.Ticks(30, 0.1f);
    CHECK(!w.Shadow(skull));
}

TEST(LivingFire_FarFiresAndDeadFires) {
    FireWorld w;
    Obj* fire = w.NewFire({5, 0, 0});
    w.game.frame.wind = 1;
    w.game.Ticks(20, 0.1f);
    w.game.frame.cameraPos = {500, 0, 0};
    w.game.Ticks(20, 0.1f);
    CHECK(About(w.Min(fire), 14));  // put back when it is out of sight
    w.game.Kill(sc::unity::GameObjectOf(fire));
    w.game.Ticks(80, 0.1f);
    CHECK(w.Runs());
}

TEST(LivingFire_PutsEverythingBack) {
    FireWorld w;
    Obj* fire = w.NewFire({5, 0, 0});
    w.game.frame.wind = 1;
    w.game.frame.night = true;
    w.LeavesNothing();
    CHECK(About(w.Min(fire), 14));
    CHECK(sc::Length(w.Local(fire)) < 1e-4f);
    CHECK(!w.Shadow(fire));
}

TEST(LivingFire_StaysOffWithoutTheFlicker) {
    FireWorld w({"Sons.Lighting.LightFlicker::_light"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}

TEST(LivingFire_AFireBuiltDuringPlayIsFoundWithinSeconds) {
    FireWorld w;
    w.NewFire({5, 0, 0});
    w.game.frame.wind = 1;
    w.game.Ticks(300, 0.1f);
    Obj* fire = w.NewFire({7, 0, 0});
    w.game.Ticks(50, 0.1f);
    CHECK(sc::Length(w.Local(fire)) > 0);
}

TEST(LivingFire_NeverSearchesForScriptsDuringPlay) {
    FireWorld w;
    w.NewFire({5, 0, 0});
    w.game.CheckPlaysWithoutSearching();
}
