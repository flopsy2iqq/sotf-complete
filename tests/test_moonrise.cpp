#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

constexpr const char* kRing = "sotf-complete moon ring";

struct Moonlight {
    FakeGame game;
    FakeSky sky;
    DefaultOptions options{"moonrise"};

    explicit Moonlight(std::vector<std::string> omit = {}) : game(std::move(omit)), sky(game) {
        game.EnterWorld();
        game.Only("moonrise");
        sky.Sun(-40);
        sky.Moon(3);
        game.frame.night = true;
    }
    Obj* Data() { return game.Component(sky.moon, "UnityEngine.Rendering.HighDefinition.HDAdditionalLightData"); }
    sc::Color Disk() { return game.Get<sc::Color>(Data(), "surfaceTint"); }
    void Seconds(int s) { game.Ticks(s * 10, 0.1f); }
};

}  // namespace

TEST(Moonrise_TheLowMoonIsOrangeAndTheHighOneAsItWas) {
    Moonlight w;
    w.Seconds(1);
    const sc::Color low = w.Disk();
    CHECK(low.r > 0.98f && low.g < 0.65f && low.b < 0.4f && low.b < low.g);
    w.sky.Moon(10);
    w.Seconds(1);
    CHECK(w.Disk().b > low.b && w.Disk().b < 0.95f);
    w.sky.Moon(35);
    w.Seconds(1);
    CHECK_EQ(w.Disk().b, 1.0f);
    // The light on the ground is nobody's business here.
    CHECK_EQ(w.game.Calls("UnityEngine.Rendering.HighDefinition.HDAdditionalLightData::SetIntensity"), 0);
    CHECK_EQ(w.game.Calls("UnityEngine.Rendering.HighDefinition.HDAdditionalLightData::SetLightDimmer"), 0);
}

TEST(Moonrise_KeepsWhatAnotherModWrites) {
    Moonlight w;
    w.Seconds(1);
    w.game.Set(w.Data(), "surfaceTint", sc::Color{0.5f, 0.5f, 1, 1});
    w.Seconds(1);
    CHECK(std::fabs(w.Disk().r - 0.5f) < 1e-3f && w.Disk().g < 0.35f);
    Switch(w.game, "moonrise", false);
    CHECK_EQ(w.Disk().g, 0.5f);
    CHECK_EQ(w.Disk().b, 1.0f);
}

TEST(Moonrise_ARingInSomeNights) {
    Moonlight w;
    Option("moonrise", "ring_nights", "0");
    w.sky.Moon(35);
    w.Seconds(60);
    CHECK(!w.sky.Shown(kRing));
    Option("moonrise", "ring_nights", "100");
    w.Seconds(60);
    REQUIRE(w.sky.Shown(kRing));
    const sc::Color light = w.sky.Light(kRing);
    CHECK(light.g > 0.015f && light.g < 0.03f);  // less than the night sky itself
    // Around the moon, which stands in the direction of -z.
    const Vec3 to = Forward(sc::unity::Rotation(sc::unity::TransformOf(w.sky.Picture(kRing))));
    CHECK(std::fabs(to.y - std::sin(35 / 57.29578f)) < 1e-3f && to.z < 0);
    w.sky.Storm(0.7f);
    w.Seconds(60);
    CHECK(!w.sky.Shown(kRing));
    w.sky.Storm(0);
    w.Seconds(60);
    w.sky.Sun(10);  // morning
    w.Seconds(60);
    CHECK(!w.sky.Shown(kRing));
}

TEST(Moonrise_TheRingIsRedInsideAndClearAtItsEdges) {
    Moonlight w;
    w.Seconds(1);
    const auto& image = w.sky.Image(kRing);
    REQUIRE(image.size() == size_t{256 * 4});
    CHECK(image[0].r < 0.01f && image[255].r < 0.01f);
    size_t first = 0;
    while (first < 256 && image[first].r < 0.3f) ++first;
    CHECK(first > 5 && first < 60);
    CHECK(image[first].r > image[first].b * 1.3f);
}

TEST(Moonrise_AnotherWorldHasAnotherMoon) {
    Moonlight w;
    w.Seconds(1);
    w.game.Kill(sc::unity::GameObjectOf(w.sky.moon));
    w.Seconds(1);
    CHECK(StateOf("moonrise") == State::kRunning);
    FakeSky again(w.game);
    again.Sun(-40);
    again.Moon(2);
    w.Seconds(1);
    CHECK(w.game.Get<sc::Color>(w.game.Component(again.moon, "UnityEngine.Rendering.HighDefinition.HDAdditionalLightData"),
                                "surfaceTint")
              .b < 0.5f);
    Switch(w.game, "moonrise", false);
}

TEST(Moonrise_LeavesNothingBehind) {
    Moonlight w;
    Option("moonrise", "ring_nights", "100");
    w.sky.Moon(12);
    Switch(w.game, "moonrise", false);
    const int handles = Fake()->handles(), objects = w.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 10; ++i) {
        Switch(w.game, "moonrise", true);
        w.Seconds(30);
        CHECK(StateOf("moonrise") == State::kRunning);
        CHECK(w.sky.Shown(kRing));
        Switch(w.game, "moonrise", false);
        CHECK_EQ(w.Disk().b, 1.0f);
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(w.game.Living("UnityEngine.GameObject"), objects);
    CHECK_EQ(w.sky.Made(), 0);
}
