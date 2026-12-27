#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

// On a hill of 50 m, for the sea stands at 14.
struct Hill : LifeWorld {
    struct One {
        Vec3 position;
        float rotation, alpha;
    };
    FakeSky sky;
    std::vector<One> shown;  // what SetParticles has last been given
    explicit Hill(sc::Season season, float wind = 0.35f, std::vector<std::string> omit = {})
        : LifeWorld("season_air", std::move(omit)), sky(game) {
        game.frame.tier = sc::Tier::kHigh;
        game.frame.season = season;
        Height(50);
        sky.Sun(35);
        sky.Wind(wind);
        game.On("UnityEngine.ParticleSystem::SetParticles", [this](Call& c) {
            shown.clear();
            const auto raw = sc::unity::RawArray(c.Arg<Obj*>(0), 0x84);
            const auto count = static_cast<size_t>(c.Arg<int32_t>(1));
            CHECK(count * 0x84 <= raw.size());
            for (size_t i = 0; i < count; ++i) {
                const uint8_t* p = raw.data() + i * 0x84;
                const auto at = [p](int offset) {
                    float v;
                    std::memcpy(&v, p + offset, 4);
                    return v;
                };
                CHECK(at(0x6C) > 0);  // or the engine takes it for dead
                shown.push_back({{at(0), at(4), at(8)}, at(0x44), static_cast<float>(p[0x63]) / 255});
            }
        });
    }
    void Height(float y) {
        roofs.assign(1, {-900, 900, -900, 900, y - 0.1f, 0});
        game.frame.playerPos = {0, y, 0};
        game.frame.cameraPos = {0, y + 1.7f, 0};
    }
    size_t In(int seconds) {
        emitted.clear();
        game.Ticks(seconds * 30, 1.0f / 30);
        return emitted.size();
    }
    // The most leaves at once.
    size_t Leaves(int seconds) {
        size_t most = 0;
        for (int i = 0; i < seconds * 30; ++i) {
            game.Ticks(1, 1.0f / 30);
            most = std::max(most, shown.size());
        }
        return most;
    }
};

}  // namespace

TEST(SeasonAir_PollenAndSeedsInTheSummerSun) {
    Hill w(sc::Season::kSummer);
    w.In(3);
    const size_t n = w.In(10);
    CHECK(n > 280 && n < 420);
    size_t large = 0;
    for (const Emitted& e : w.emitted) {
        CHECK(Length(e.position - w.game.frame.cameraPos) < 12);
        CHECK(e.velocity.x > 0);  // with the wind
        large += e.size > 0.025f;
    }
    CHECK(large > 5 && large < n / 5);
    CHECK_EQ(w.game.Living("UnityEngine.ParticleSystem") - 3, 2);
}

TEST(SeasonAir_NoPollenAtNightInTheRainOrInAHouse) {
    Hill w(sc::Season::kSpring);
    CHECK(w.In(5) > 0);
    w.sky.Sun(-10);
    CHECK_EQ(w.In(5), size_t{0});
    w.sky.Sun(35);
    w.game.frame.rain = sc::Rain::kLight;
    CHECK_EQ(w.In(5), size_t{0});
    w.game.frame.rain = sc::Rain::kNone;
    w.game.frame.openness = 0.1f;
    CHECK_EQ(w.In(5), size_t{0});
    w.game.frame.openness = 1;
    w.game.frame.underwater = true;
    CHECK_EQ(w.In(5), size_t{0});
}

TEST(SeasonAir_GustsDriveLeavesOverTheAutumnGround) {
    Hill w(sc::Season::kAutumn);
    size_t frames = 0, most = 0, airborne = 0;
    for (int i = 0; i < 60 * 30; ++i) {
        w.game.Ticks(1, 1.0f / 30);
        frames += !w.shown.empty();
        most = std::max(most, w.shown.size());
        for (const Hill::One& leaf : w.shown) {
            CHECK(leaf.position.y > 50 && leaf.position.y < 51.5f);
            airborne += leaf.position.y > 50.2f;
        }
    }
    CHECK(most >= 8 && most <= 58);
    CHECK(airborne > 100);
    CHECK(frames > 300 && frames < 60 * 30);  // there are pauses
}

TEST(SeasonAir_LeavesGoWithTheWindAndComeToRest) {
    Hill w(sc::Season::kAutumn, 0.5f);
    while (w.shown.empty() && w.game.frame.now < 300) w.game.Ticks(1, 1.0f / 30);
    REQUIRE(!w.shown.empty());
    const Vec3 from = w.shown[0].position;
    w.game.Ticks(60, 1.0f / 30);
    REQUIRE(!w.shown.empty());
    CHECK(w.shown[0].position.x > from.x + 2);
    // Rain: no more of them.
    w.game.frame.rain = sc::Rain::kMedium;
    w.Leaves(12);
    CHECK_EQ(w.Leaves(30), size_t{0});
}

TEST(SeasonAir_NoLeavesOnTheBeach) {
    Hill w(sc::Season::kAutumn);
    w.Height(15);
    CHECK_EQ(w.Leaves(60), size_t{0});
    w.Height(40);
    CHECK(w.Leaves(60) > 0);
    CHECK(w.emitted.empty());
}

TEST(SeasonAir_StrongWindBlowsSnowOffTheWinterGround) {
    Hill w(sc::Season::kWinter, 0.1f);
    CHECK_EQ(w.In(10), size_t{0});
    w.sky.Wind(0.3f);
    const size_t some = w.In(30);
    w.sky.Wind(0.65f);
    const size_t many = w.In(30);
    CHECK(some > 0 && many > some * 2);
    for (const Emitted& e : w.emitted) {
        CHECK(e.velocity.x > 2);
        CHECK(e.position.y > 49.9f && e.position.y < 50.5f);
    }
    w.Height(14.5f);
    CHECK_EQ(w.In(10), size_t{0});
}

TEST(SeasonAir_TheNextSeasonTakesOver) {
    Hill w(sc::Season::kSummer);
    CHECK(w.In(5) > 0);
    w.game.frame.season = sc::Season::kAutumn;
    CHECK_EQ(w.In(1), size_t{0});
    CHECK(w.Leaves(60) > 0);
    w.game.frame.season = sc::Season::kWinter;
    w.sky.Wind(0.6f);
    CHECK(w.In(10) > 0);
    CHECK(w.Status().state == State::kRunning);
}

TEST(SeasonAir_LeavesNothingBehind) {
    for (const auto season : {sc::Season::kSummer, sc::Season::kAutumn, sc::Season::kWinter}) {
        Hill w(season, 0.6f);
        w.CheckLeavesNothing([&] { w.game.Ticks(150, 0.1f); });
    }
}
