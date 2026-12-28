#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

constexpr const char* kStar = "sotf-complete shooting star";

struct Night {
    FakeGame game;
    FakeSky sky;
    DefaultOptions options{"shooting_stars"};

    explicit Night(std::vector<std::string> omit = {}) : game(std::move(omit)), sky(game) {
        game.EnterWorld();
        game.Only("shooting_stars");
        sky.Sun(-40);
        game.frame.night = true;
        Option("shooting_stars", "minutes", "0.1");
    }
    // How many cross the sky in this time; with a look at each of its frames.
    int Count(int seconds, const std::function<void(Obj*)>& look = {}) {
        int stars = 0;
        bool before = sky.Shown(kStar);
        for (int i = 0; i < seconds * 30; ++i) {
            game.Ticks(1, 1.0f / 30);
            const bool now = sky.Shown(kStar);
            stars += now && !before;
            if (now && look) look(sky.Picture(kStar));
            before = now;
        }
        return stars;
    }
};

}  // namespace

TEST(ShootingStars_CrossTheSkyThePlayerLooksAt) {
    Night w;
    const Vec3 eye = w.game.frame.cameraPos;
    const int stars = w.Count(180, [&](Obj* star) {
        const Vec3 way = sc::unity::Position(sc::unity::TransformOf(star)) - eye;
        CHECK(std::fabs(Length(way) - 2600) < 1);
        const Vec3 to = Normalized(way);
        CHECK(to.y > 0.05f);   // never below the horizon, where a mountain top would see it over the sea
        CHECK(to.z > 0.1f);    // ahead
        // White after the night's grading, which takes the more from red, then from green.
        const sc::Color light = w.sky.Light(kStar);
        CHECK(light.r == 0 || (light.r > light.g && light.g > light.b));
        // Flat against the sky, and longer than wide or just begun.
        CHECK(Dot(Forward(sc::unity::Rotation(sc::unity::TransformOf(star))), to) > 0.999f);
        CHECK(sc::unity::LocalScale(sc::unity::TransformOf(star)).x < 2600 * 0.7f);
    });
    CHECK(stars >= 15 && stars <= 45);  // one in six seconds on average
}

TEST(ShootingStars_AreRareByDefault) {
    Night w;
    Option("shooting_stars", "minutes", "1.4");
    const int stars = w.Count(20 * 60);
    CHECK(stars >= 9 && stars <= 21);
}

TEST(ShootingStars_NotByDayNorUnderCloudsNorUnderARoof) {
    Night w;
    w.sky.Sun(5);
    CHECK_EQ(w.Count(40), 0);
    w.sky.Sun(-40);
    w.sky.Storm(0.5f);
    CHECK_EQ(w.Count(40), 0);
    w.sky.Storm(0);
    w.game.frame.room = sc::Room::kSealed;
    CHECK_EQ(w.Count(40), 0);
    w.game.frame.room = sc::Room::kNone;
    w.game.frame.inCave = true;
    CHECK_EQ(w.Count(40), 0);
    w.game.frame.inCave = false;
    CHECK(w.Count(40) > 0);
}

TEST(ShootingStars_StandStillInThePauseMenu) {
    Night w;
    for (int i = 0; i < 3000 && !w.sky.Shown(kStar); ++i) w.game.Ticks(1, 1.0f / 30);
    REQUIRE(w.sky.Shown(kStar));
    const float at = sc::unity::Position(sc::unity::TransformOf(w.sky.Picture(kStar))).x;
    for (int i = 0; i < 60; ++i) {
        w.game.frame.now += 0.03;
        w.game.frame.gameDt = 0;
        ++w.game.frame.number;
        sc::runner::Tick(w.game.frame);
    }
    CHECK(w.sky.Shown(kStar));
    CHECK_EQ(sc::unity::Position(sc::unity::TransformOf(w.sky.Picture(kStar))).x, at);
}

TEST(ShootingStars_LeaveNothingBehind) {
    Night w;
    Switch(w.game, "shooting_stars", false);
    const int handles = Fake()->handles(), objects = w.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 10; ++i) {
        Switch(w.game, "shooting_stars", true);
        CHECK(w.Count(15) > 0);
        CHECK(StateOf("shooting_stars") == State::kRunning);
        Switch(w.game, "shooting_stars", false);
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(w.game.Living("UnityEngine.GameObject"), objects);
    CHECK_EQ(w.sky.Made(), 0);
}

TEST(ShootingStars_StayOffWithoutTheClouds) {
    FakeGame game({"Sons.Atmosphere.CloudManager::_moonLight"});
    game.EnterWorld();
    game.Only("shooting_stars");
    game.Ticks(3);
    CHECK(StateOf("shooting_stars") == State::kUnavailable);
}
