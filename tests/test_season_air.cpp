#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

// On a hill of 50 m, for the sea stands at 14.
struct Hill : LifeWorld {
    struct One {
        Vec3 position;
        float rotation, alpha, size;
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
                shown.push_back({{at(0), at(4), at(8)}, at(0x44), static_cast<float>(p[0x63]) / 255, at(0x54)});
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
    CHECK(n > 300 && n < 450);
    size_t large = 0;
    for (const Emitted& e : w.emitted) {
        CHECK(Length(e.position - w.game.frame.cameraPos) < 14);
        CHECK(e.velocity.x > 0);  // with the wind
        CHECK(e.size > 0.0115f);  // or it is lost between the pixels
        large += e.size > 0.05f;
    }
    CHECK(large > 25 && large < n / 4);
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

TEST(SeasonAir_LeavesComeDownAllAutumn) {
    Hill w(sc::Season::kAutumn);
    w.Leaves(12);
    size_t frames = 0, few = 999, high = 0, all = 0;
    for (int i = 0; i < 60 * 30; ++i) {
        w.game.Ticks(1, 1.0f / 30);
        ++frames;
        few = std::min(few, w.shown.size());
        for (const Hill::One& leaf : w.shown) {
            CHECK(leaf.position.y > 50 && leaf.position.y < 58);
            CHECK(leaf.size > 0.085f && leaf.size < 0.24f);
            high += leaf.position.y > 50.5f;
            ++all;
        }
    }
    CHECK(few >= 25);                                        // at every moment
    CHECK(high / frames >= 15);                              // most of them in the air
    CHECK(all / frames <= 125);
}

// One that has come down lies still for a while, unless a gust takes it along.
TEST(SeasonAir_LeavesComeToRest) {
    Hill w(sc::Season::kAutumn, 0.2f);
    w.Leaves(12);
    size_t still = 0;
    for (int i = 0; i < 200; ++i) {
        const std::vector<Hill::One> before = w.shown;
        w.game.Ticks(1, 1.0f / 30);
        for (const Hill::One& leaf : w.shown)
            still += std::any_of(before.begin(), before.end(), [&](const Hill::One& was) {
                return Distance(leaf.position, was.position) < 1e-5f && leaf.rotation == was.rotation;
            });
    }
    CHECK(still > 200 * 5);
}

TEST(SeasonAir_LeavesLandOnTheGroundThatIsThere) {
    Hill w(sc::Season::kAutumn, 0.5f);
    // A cliff of 4 m a few steps downwind.
    w.roofs.assign(1, {-900, 900, -900, 900, 45.9f, 0});
    w.roofs.push_back({-900, 3, -900, 900, 49.9f, 0});
    w.Leaves(12);
    size_t above = 0, below = 0, wrong = 0;
    for (int i = 0; i < 900; ++i) {
        const std::vector<Hill::One> before = w.shown;
        w.game.Ticks(1, 1.0f / 30);
        for (const Hill::One& leaf : w.shown) {
            const bool still = std::any_of(before.begin(), before.end(), [&](const Hill::One& was) {
                return Distance(leaf.position, was.position) < 1e-5f && leaf.rotation == was.rotation;
            });
            if (!still) continue;
            if (std::fabs(leaf.position.y - 46.03f) < 0.02f && leaf.position.x > 2.9f) ++below;
            else if (std::fabs(leaf.position.y - 50.03f) < 0.02f && leaf.position.x < 3.1f) ++above;
            else ++wrong;
        }
    }
    CHECK(above > 100 && below > 100);
    CHECK_EQ(wrong, size_t{0});
}

TEST(SeasonAir_GustsDriveLeavesOverTheAutumnGround) {
    // Wet leaves fall as well, but stick to the ground; dry ones hop with the gusts.
    const auto hopping = [](sc::Rain rain) {
        Hill w(sc::Season::kAutumn, 0.5f);
        w.game.frame.rain = rain;
        size_t low = 0;
        for (int i = 0; i < 90 * 30; ++i) {
            w.game.Ticks(1, 1.0f / 30);
            for (const Hill::One& leaf : w.shown) low += leaf.position.y > 50.05f && leaf.position.y < 50.7f;
        }
        return low;
    };
    const size_t dry = hopping(sc::Rain::kNone), wet = hopping(sc::Rain::kMedium);
    CHECK(wet > 0 && dry > wet * 2);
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
