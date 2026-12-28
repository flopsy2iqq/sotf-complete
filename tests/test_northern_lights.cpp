#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

constexpr const char* kNames[] = {"sotf-complete northern lights", "sotf-complete northern lights 2",
                                  "sotf-complete northern lights 3"};

struct Winter {
    FakeGame game;
    FakeSky sky;
    DefaultOptions options{"northern_lights"};
    std::vector<Vec3> corners;  // of the last mesh

    explicit Winter(std::vector<std::string> omit = {}) : game(std::move(omit)), sky(game) {
        game.On("UnityEngine.Mesh::set_vertices", [this](Call& c) {
            const auto items = sc::unity::ArrayItems<Vec3>(c.Arg<Obj*>(0));
            corners.insert(corners.end(), items.begin(), items.end());
        });
        game.EnterWorld();
        game.Only("northern_lights");
        Option("northern_lights", "nights", "100");
        game.frame.season = sc::Season::kWinter;
        game.frame.tier = sc::Tier::kHigh;
        game.frame.night = true;
        sky.Sun(-40);
    }
    void Seconds(int s) { game.Ticks(s * 10, 0.1f); }
    int Curtains() const {
        int n = 0;
        for (const char* name : kNames) n += sky.Shown(name);
        return n;
    }
};

}  // namespace

TEST(NorthernLights_InAClearWinterNight) {
    Winter w;
    w.Seconds(60);
    CHECK_EQ(w.Curtains(), 3);
    CHECK(!w.corners.empty());
    float highest = 0;
    for (const Vec3 corner : w.corners) {
        const float height = std::asin(corner.y / Length(corner)) * 57.29578f;
        CHECK(height > 5 && height < 88);
        highest = std::max(highest, height);
        CHECK(corner.z > 0);                // in the north
        CHECK(Length(corner) < 24000);      // or the camera does not draw it
    }
    CHECK(highest > 70);  // over mountains and trees
    // They live, and are clearly brighter than the night sky, which has about 0.03.
    float least = 1, most = 0;
    for (int i = 0; i < 300; ++i) {
        w.Seconds(1);
        const float light = w.sky.Light(kNames[0]).g;
        least = std::min(least, light);
        most = std::max(most, light);
    }
    CHECK(least > 0.03f && most > 0.15f && most < 0.3f && most > least * 1.5f);
    w.sky.Sun(-3);  // dawn
    w.Seconds(60);
    CHECK_EQ(w.Curtains(), 0);
}

TEST(NorthernLights_ThePicturesAreClearAtTheirEdges) {
    Winter w;
    w.Seconds(2);
    for (const char* name : kNames) {
        const auto& image = w.sky.Image(name);
        REQUIRE(image.size() == size_t{384 * 96});
        float most = 0, sum = 0;
        for (size_t row = 0; row < 96; ++row)
            for (size_t column = 0; column < 384; ++column) {
                const sc::Color c = image[row * 384 + column];
                most = std::max({most, c.r, c.g, c.b});
                sum += c.g;
                if (row == 95 || column == 0 || column == 383) CHECK(c.g < 0.01f);
                if (row == 0) CHECK(c.g < 0.1f);
            }
        CHECK(most > 0.5f && most <= 1);
        CHECK(sum / (384 * 96) < 0.3f);
    }
}

TEST(NorthernLights_NotInSummerNorUnderCloudsNorInEveryNight) {
    Winter w;
    w.game.frame.season = sc::Season::kSummer;
    w.Seconds(60);
    CHECK_EQ(w.Curtains(), 0);
    w.game.frame.season = sc::Season::kWinter;
    w.sky.Storm(0.3f);
    w.Seconds(60);
    CHECK_EQ(w.Curtains(), 0);
    w.sky.Storm(0);
    Option("northern_lights", "nights", "0");
    w.Seconds(60);
    CHECK_EQ(w.Curtains(), 0);
    // Half of all nights.
    Option("northern_lights", "nights", "50");
    int nights = 0;
    for (int i = 0; i < 40; ++i) {
        w.sky.Sun(30);
        w.game.Ticks(3 + i % 5, 0.1f);
        w.sky.Sun(-40);
        w.Seconds(5);
        nights += w.Curtains() > 0;
        w.sky.Sun(-3);
        w.Seconds(50);
        CHECK_EQ(w.Curtains(), 0);
    }
    CHECK(nights > 8 && nights < 32);
}

TEST(NorthernLights_OneCurtainOnAWeakComputerAndNoneInACave) {
    Winter w;
    w.game.frame.tier = sc::Tier::kLow;
    w.Seconds(60);
    CHECK_EQ(w.Curtains(), 1);
    w.game.frame.inCave = true;
    w.Seconds(1);
    CHECK_EQ(w.Curtains(), 0);
}

TEST(NorthernLights_LeaveNothingBehind) {
    Winter w;
    Switch(w.game, "northern_lights", false);
    const int handles = Fake()->handles(), objects = w.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 10; ++i) {
        Switch(w.game, "northern_lights", true);
        w.Seconds(10);
        CHECK(StateOf("northern_lights") == State::kRunning);
        CHECK(w.Curtains() > 0);
        Switch(w.game, "northern_lights", false);
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(w.game.Living("UnityEngine.GameObject"), objects);
    CHECK_EQ(w.sky.Made(), 0);
}
