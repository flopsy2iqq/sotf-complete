#include "sky_world.h"

using namespace sc_test;
using sc::runner::State;

namespace {

namespace season_test {
SC_BINDINGS("test: season");
SC_CLASS(MeshRenderer, "UnityEngine", "MeshRenderer");
}  // namespace season_test

// On a hill of 50 m, for the sea stands at 14.
struct Hill : LifeWorld {
    // A leaf as it is drawn: triangles that hang together.
    struct One {
        std::vector<Vec3> points;  // three for each triangle
        Vec3 position;             // its middle
        sc::Color color;           // of its edges, linear
        float size = 0;            // from one end to the other
        size_t Triangles() const { return points.size() / 3; }
        bool Same(const One& was) const {
            if (points.size() != was.points.size()) return false;
            for (size_t i = 0; i < points.size(); ++i)
                if (Distance(points[i], was.points[i]) > 1e-4f) return false;
            return true;
        }
    };
    FakeSky sky;
    std::vector<One> shown;
    explicit Hill(sc::Season season, float wind = 0.35f, std::vector<std::string> omit = {})
        : LifeWorld("season_air", std::move(omit)), sky(game) {
        std::string why;
        REQUIRE(season_test::sc_bindings.Resolve(&why));
        game.frame.tier = sc::Tier::kHigh;
        game.frame.season = season;
        Height(50);
        sky.Sun(35);
        sky.Wind(wind);
    }
    // Reads the mesh of the leaves.
    void Look() {
        shown.clear();
        Obj* leaves = sky.Picture("sotf-complete leaves");
        if (!leaves || !sc::unity::IsActive(leaves)) return;
        const Vec3 origin = sc::unity::Position(sc::unity::TransformOf(leaves));
        Obj* mesh = game.Get<Obj*>(game.Component(sc::unity::GameObjectOf(leaves), "UnityEngine.MeshFilter"), "sharedMesh");
        const auto points = sc::unity::ArrayItems<Vec3>(game.Get<Obj*>(mesh, "vertices"));
        const auto colors = sc::unity::ArrayItems<sc::Color>(game.Get<Obj*>(mesh, "colors"));
        for (size_t i = 3; i + 2 < points.size(); i += 3) {  // the first one only holds the bounds
            const Vec3 at[] = {origin + points[i], origin + points[i + 1], origin + points[i + 2]};
            if (std::max({colors[i].a, colors[i + 1].a, colors[i + 2].a}) <= 0) continue;
            const auto touches = [&](const One& leaf) {
                return std::any_of(leaf.points.begin(), leaf.points.end(), [&](Vec3 p) {
                    return Distance(p, at[0]) < 1e-4f || Distance(p, at[1]) < 1e-4f || Distance(p, at[2]) < 1e-4f;
                });
            };
            if (shown.empty() || !touches(shown.back())) shown.emplace_back();
            One& leaf = shown.back();
            leaf.points.insert(leaf.points.end(), std::begin(at), std::end(at));
            for (size_t c = i; c < i + 3; ++c)
                if (colors[c].r > leaf.color.r) leaf.color = colors[c];
        }
        for (One& leaf : shown) {
            for (const Vec3 p : leaf.points) {
                leaf.position = leaf.position + p * (1.0f / static_cast<float>(leaf.points.size()));
                for (const Vec3 q : leaf.points) leaf.size = std::max(leaf.size, Distance(p, q));
            }
        }
    }
    void Tick() {
        game.Ticks(1, 1.0f / 30);
        Look();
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
            Tick();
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
        w.Tick();
        ++frames;
        few = std::min(few, w.shown.size());
        for (const Hill::One& leaf : w.shown) {
            CHECK(leaf.position.y > 50 && leaf.position.y < 58);
            CHECK(leaf.size > 0.1f && leaf.size < 0.28f);
            high += leaf.position.y > 50.5f;
            ++all;
        }
    }
    CHECK(few >= 25);                                        // at every moment
    CHECK(high / frames >= 15);                              // most of them in the air
    CHECK(all / frames <= 125);
}

// So near that one sees what it is: at 1080 lines and 589 pixels to the radian (the
// game's 85 degrees) a leaf of 15 cm is 15 to 45 pixels long.
TEST(SeasonAir_SomeLeavesPassCloseToTheEye) {
    Hill w(sc::Season::kAutumn);
    w.Leaves(12);
    size_t close = 0, frames = 0, none = 0, plain = 0;
    for (int i = 0; i < 60 * 30; ++i) {
        w.Tick();
        size_t now = 0;
        for (const Hill::One& leaf : w.shown) {
            const Vec3 to = leaf.position - w.game.frame.cameraPos;
            const float away = Length(to);
            if (away < 2 || away > 6 || to.z < 0) continue;
            if (std::fabs(to.x) > 1.63f * to.z || std::fabs(to.y) > 0.92f * to.z) continue;  // outside the image
            CHECK(leaf.size / away * 589 > 9);
            plain += leaf.Triangles() < 9;  // when a gust brings very many
            ++now;
        }
        close += now;
        none += now == 0;
        ++frames;
    }
    CHECK(close > 5 * frames && close < 16 * frames);
    CHECK(none < frames / 50);
    CHECK(plain < close / 100);
}

// They turn over: from the same place some are seen from above and some edge on.
TEST(SeasonAir_LeavesTurnInTheAir) {
    Hill w(sc::Season::kAutumn);
    w.Leaves(15);
    size_t broad = 0, narrow = 0;
    for (int i = 0; i < 300; ++i) {
        w.Tick();
        for (const Hill::One& leaf : w.shown) {
            if (leaf.position.y < 50.5f) continue;
            const Vec3 to = Normalized(leaf.position - w.game.frame.cameraPos);
            const float facing = std::fabs(Dot(to, Normalized(Cross(leaf.points[1] - leaf.points[0], leaf.points[2] - leaf.points[0]))));
            broad += facing > 0.7f;
            narrow += facing < 0.3f;
        }
    }
    CHECK(broad > 1000 && narrow > 1000);
}

// In a picture of the game's autumn the foliage has a green of 0.55 to 0.65 of its
// red, and a blue of 0.13 to 0.35. The leaves in the air were pure red once: as the
// colours of particles their numbers had been squared.
TEST(SeasonAir_LeavesHaveTheColoursOfTheTrees) {
    Hill w(sc::Season::kAutumn);
    w.Leaves(20);
    CHECK(w.shown.size() > 25);
    float green = 0;
    for (const Hill::One& leaf : w.shown) {
        const sc::Color c = leaf.color;
        CHECK(c.r > 0.35f && c.r <= 1);
        CHECK(c.g > 0.3f * c.r && c.g < 0.7f * c.r);
        CHECK(c.b < 0.35f * c.g);
        green += c.g / c.r / static_cast<float>(w.shown.size());
    }
    CHECK(green > 0.4f && green < 0.6f);
}

// One that has come down lies still for a while, unless a gust takes it along.
TEST(SeasonAir_LeavesComeToRest) {
    Hill w(sc::Season::kAutumn, 0.2f);
    w.Leaves(12);
    size_t still = 0;
    for (int i = 0; i < 200; ++i) {
        const std::vector<Hill::One> before = w.shown;
        w.Tick();
        for (const Hill::One& leaf : w.shown)
            still += std::any_of(before.begin(), before.end(), [&](const Hill::One& was) { return leaf.Same(was); });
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
        w.Tick();
        for (const Hill::One& leaf : w.shown) {
            const bool still = std::any_of(before.begin(), before.end(), [&](const Hill::One& was) { return leaf.Same(was); });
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
            w.Tick();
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
