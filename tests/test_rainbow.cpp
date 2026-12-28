#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

constexpr const char* kBow = "sotf-complete rainbow";

struct Shower {
    FakeGame game;
    FakeSky sky;
    DefaultOptions options{"rainbow"};
    Obj *own = nullptr, *ownRenderer = nullptr;  // the game's rainbow

    explicit Shower(std::vector<std::string> omit = {}) : game(std::move(omit)), sky(game) {
        game.EnterWorld();
        game.Only("rainbow");
        sky.Sun(20);
        // As in the scene: both below one object.
        const std::string weather = "TheForest.World.WeatherSystem";
        Obj* around = game.NewGameObject("Atmosphere");
        Obj* system = game.NewGameObject("WeatherSystem", {weather});
        Obj* bow = game.NewGameObject("RainbowPF", {"UnityEngine.MeshRenderer", "Rainbow"});
        for (Obj* child : {system, bow}) sc::unity::SetParent(sc::unity::TransformOf(child), sc::unity::TransformOf(around));
        own = game.Component(bow, "Rainbow");
        ownRenderer = game.Component(bow, "UnityEngine.MeshRenderer");
        if (Fake()->fieldOffset(Fake()->findClass("Rainbow"), "_thisRend") >= 0) game.Field<Obj*>(own, "_thisRend") = ownRenderer;
        game.StaticField<Obj*>(weather, "Instance") = game.Component(system, weather);
    }
    void Seconds(int s) { game.Ticks(s * 10, 0.1f); }
    void Rains(sc::Rain rain, float storm) {
        game.frame.rain = rain;
        sky.Storm(storm);
    }
    // It has rained hard, and now the sky clears.
    void AfterTheRain() {
        Rains(sc::Rain::kHeavy, 0.7f);
        Seconds(20);
        CHECK(!sky.Shown(kBow));
        Rains(sc::Rain::kNone, 0);
        Seconds(20);
    }
};

}  // namespace

TEST(Rainbow_OppositeTheSunAfterTheRain) {
    Shower w;
    w.Seconds(30);
    CHECK(!w.sky.Shown(kBow));  // it has not rained
    w.game.frame.cameraPos = {10, 60, -5};
    w.AfterTheRain();
    REQUIRE(w.sky.Shown(kBow));
    Obj* t = sc::unity::TransformOf(w.sky.Picture(kBow));
    const Vec3 middle = Forward(sc::unity::Rotation(t));
    CHECK(std::fabs(middle.y + std::sin(20 / 57.29578f)) < 1e-3f);  // as far below the horizon as the sun is above
    CHECK_EQ(sc::unity::Position(t).x, 10.0f);
    CHECK_EQ(sc::unity::Position(t).y, 60.0f);
    // All rings together, against evening clouds of 0.4 to 1.4.
    const auto all = [&] { return w.sky.Light(kBow).g * static_cast<float>(ByTier(w.game.frame.tier, 1, 2, 3, 4)); };
    CHECK(all() > 0.4f && all() < 0.7f);
    w.Seconds(7 * 60);
    CHECK(!w.sky.Shown(kBow));
}

TEST(Rainbow_RedOutsideAndTheOtherWayRoundInTheSecond) {
    Shower w;
    w.AfterTheRain();
    const auto& image = w.sky.Image(kBow);
    REQUIRE(image.size() == size_t{512 * 4});
    // 36.5 to 54.4 degrees from left to right.
    const auto angle = [](size_t i) { return 36.5f + 17.9f * (static_cast<float>(i) + 0.5f) / 512; };
    const auto brightest = [&](float from, float to, float sc::Color::* channel) {
        size_t best = 0;
        float most = -1;
        for (size_t i = 0; i < 512; ++i)
            if (angle(i) > from && angle(i) < to && image[i].*channel > most) most = image[i].*channel, best = i;
        return angle(best);
    };
    const float red = brightest(36.5f, 43, &sc::Color::r), blue = brightest(36.5f, 43, &sc::Color::b);
    CHECK(std::fabs(red - 42.1f) < 0.4f);
    CHECK(std::fabs(blue - 40.9f) < 0.4f);
    CHECK(brightest(49, 54.4f, &sc::Color::r) + 1 < brightest(49, 54.4f, &sc::Color::b));
    // Nothing at the edges of the mesh, and the dark band between the bows.
    for (size_t i = 0; i < 512; ++i)
        if (angle(i) < 36.7f || angle(i) > 54.3f || (angle(i) > 42.95f && angle(i) < 49.6f))
            CHECK(image[i].r < 0.06f && image[i].b < 0.02f);
}

TEST(Rainbow_NotAfterSnow) {
    Shower w;
    w.game.frame.snowing = true;
    w.AfterTheRain();
    CHECK(!w.sky.Shown(kBow));
}

TEST(Rainbow_NotWithAHighSunNorInAStorm) {
    Shower w;
    w.sky.Sun(60);
    w.AfterTheRain();
    CHECK(!w.sky.Shown(kBow));
    w.sky.Sun(-5);
    w.Seconds(20);
    CHECK(!w.sky.Shown(kBow));
    w.sky.Sun(15);
    w.Seconds(20);
    CHECK(w.sky.Shown(kBow));
    const float after = w.sky.Light(kBow).r;
    w.Rains(sc::Rain::kLight, 0.1f);  // sunshine and rain
    w.Seconds(20);
    CHECK(w.sky.Shown(kBow) && w.sky.Light(kBow).r < after);
    w.Rains(sc::Rain::kHeavy, 0.7f);
    w.Seconds(20);
    CHECK(!w.sky.Shown(kBow));
}

TEST(Rainbow_HiddenInACaveAndUnderWater) {
    Shower w;
    w.AfterTheRain();
    CHECK(w.sky.Shown(kBow));
    w.game.frame.inCave = true;
    w.Seconds(1);
    CHECK(!w.sky.Shown(kBow));
    w.game.frame.inCave = false;
    w.Seconds(1);
    CHECK(w.sky.Shown(kBow));
}

TEST(Rainbow_TakesThePlaceOfTheGamesAndGivesItBack) {
    Shower w;
    w.Seconds(1);
    CHECK(!sc::unity::Enabled(w.own));
    CHECK(!w.game.Get<bool>(w.ownRenderer, "enabled"));
    Switch(w.game, "rainbow", false);
    CHECK(sc::unity::Enabled(w.own));
    CHECK(w.game.Get<bool>(w.ownRenderer, "enabled"));
    // Not shown at that moment: it stays like that.
    w.game.Set(w.ownRenderer, "enabled", false);
    Switch(w.game, "rainbow", true);
    w.Seconds(1);
    Switch(w.game, "rainbow", false);
    CHECK(sc::unity::Enabled(w.own));
    CHECK(!w.game.Get<bool>(w.ownRenderer, "enabled"));
}

TEST(Rainbow_AnotherPresetMakesAnotherOne) {
    Shower w;
    w.game.frame.tier = sc::Tier::kLow;
    w.AfterTheRain();
    const float one = w.sky.Light(kBow).g;
    w.game.frame.tier = sc::Tier::kUltra;
    w.Seconds(1);
    CHECK(w.sky.Shown(kBow));
    CHECK(std::fabs(w.sky.Light(kBow).g * 4 - one) < 0.02f);  // four rings with a quarter each
    CHECK_EQ(w.sky.Made(), 2);
}

TEST(Rainbow_LeavesNothingBehind) {
    Shower w;
    w.AfterTheRain();
    Switch(w.game, "rainbow", false);
    const int handles = Fake()->handles(), objects = w.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 10; ++i) {
        Switch(w.game, "rainbow", true);
        w.AfterTheRain();
        CHECK(StateOf("rainbow") == State::kRunning);
        Switch(w.game, "rainbow", false);
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(w.game.Living("UnityEngine.GameObject"), objects);
    CHECK_EQ(w.sky.Made(), 0);
}

TEST(Rainbow_WithoutTheGamesOwn) {
    Shower w;
    w.game.Kill(sc::unity::GameObjectOf(w.own));
    w.AfterTheRain();
    CHECK(w.sky.Shown(kBow));
}

TEST(Rainbow_StaysOffWhenTheGamesOwnIsAnother) {
    Shower w({"Rainbow::_thisRend"});
    w.Seconds(3);
    CHECK(StateOf("rainbow") == State::kUnavailable);
}
