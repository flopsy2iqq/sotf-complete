#include "light_world.h"

using namespace sc_test;

namespace {

struct CloudWorld : LightWorld {
    Obj* clouds = nullptr;
    Obj* kind = nullptr;  // VisualEnvironment
    std::vector<uint8_t> picture;  // the red of the last one that was handed over
    int pictures = 0;
    std::vector<Obj*> made;  // textures of the mod

    explicit CloudWorld(int32_t cloudType = 1, std::vector<std::string> omit = {}, bool omitted = false)
        : LightWorld("cloud_shadows", std::move(omit)) {
        game.On("UnityEngine.Texture2D::SetPixelDataImpl", [this](Call& c) {
            const auto* p = c.Arg<const uint8_t*>(0);
            picture.resize(256 * 256);
            for (size_t i = 0; i < picture.size(); ++i) picture[i] = p[i * 4];
            ++pictures;
            c.Return(true);
        });
        game.SetParent("UnityEngine.Texture2D", "UnityEngine.Texture");
        // The engine gives an object that the mod makes its other half.
        game.On("UnityEngine.Texture2D::.ctor", [this](Call& c) {
            static char native;
            game.Field<void*>(c.self, "m_CachedPtr") = &native;
            made.push_back(c.self);
        });
        kind = NewComponent("VisualEnvironment");
        Param(kind, "cloudType", kRp + "NoInterpIntParameter", cloudType);
        Look({kind});
        clouds = Sky(sun, NewLight("MoonLight", 1000));
        game.Set(DataOf(sun), "shapeWidth", 30000.0f);
        game.Set(DataOf(sun), "shapeHeight", 30000.0f);
        game.Set(TransformOfSun(), "localPosition", kHome);
        if (omitted) return;
        game.Ticks(130, 0.01f);  // in which the pattern is painted
    }
    static constexpr sc::Vec3 kHome{-1039, 132, -33};
    Obj* TransformOfSun() { return game.Component(sun, "UnityEngine.Transform"); }
    Obj* Cookie() { return game.Get<Obj*>(sun, "cookie"); }
    float Width() { return game.Get<float>(DataOf(sun), "shapeWidth"); }
    // Where a place on the land is in the pattern, as the pipeline works it out:
    // 0..1, and it repeats.
    sc::Vec2 On(sc::Vec3 place) {
        const sc::Quat turn = sc::unity::Rotation(TransformOfSun());
        const sc::Vec3 d = place - sc::unity::Position(TransformOfSun());
        const auto part = [&](sc::Vec3 axis) {
            const float v = sc::Dot(d, axis) / Width() + 0.5f;
            return v - std::floor(v);
        };
        return {part(sc::Right(turn)), part(sc::Up(turn))};
    }
    static bool Near(sc::Vec2 a, sc::Vec2 b, float tolerance = 0.002f) {
        const auto off = [](float x, float y) {
            const float d = std::fabs(x - y);
            return std::min(d, 1 - d);
        };
        return off(a.x, b.x) < tolerance && off(a.y, b.y) < tolerance;
    }
    bool AsTheGameHadIt() {
        return !Cookie() && Width() == 30000 && game.Get<float>(DataOf(sun), "shapeHeight") == 30000 &&
               sc::Distance(game.Get<sc::Vec3>(TransformOfSun(), "localPosition"), kHome) < 0.01f;
    }
};

}  // namespace

TEST(CloudShadows_LieOnTheLandOnABrightDay) {
    CloudWorld w;
    w.game.Ticks(120, 0.1f);
    CHECK(w.Runs());
    CHECK(w.Cookie() != nullptr);
    CHECK_EQ(w.Width(), 1500.0f);
    // Sun between the clouds, and under a cloud three quarters less of it.
    const auto [least, most] = std::minmax_element(w.picture.begin(), w.picture.end());
    CHECK(std::abs(*least - 64) < 16);
    CHECK_EQ(static_cast<int>(*most), 255);
    const auto shade = std::count_if(w.picture.begin(), w.picture.end(), [](uint8_t v) { return v < 200; });
    CHECK(shade > 256 * 256 / 8 && shade < 256 * 256 / 2);
    // The tile fits together at its edges, and has no hard ones inside.
    int seam = 0, step = 0;
    for (size_t i = 0; i < 256; ++i) {
        seam = std::max(seam, std::abs(w.picture[i * 256] - w.picture[i * 256 + 255]));
        seam = std::max(seam, std::abs(w.picture[i] - w.picture[255 * 256 + i]));
        for (size_t x = 1; x < 256; ++x) step = std::max(step, std::abs(w.picture[i * 256 + x] - w.picture[i * 256 + x - 1]));
    }
    CHECK(seam <= step + 1);
    CHECK(step < 56);
}

TEST(CloudShadows_StayOnTheLandWhenTheCameraMoves) {
    CloudWorld w;
    w.Option("speed", "0");
    w.game.Ticks(120, 0.1f);
    const sc::Vec3 place{40, 3, -70};
    const sc::Vec2 before = w.On(place);
    for (int i = 0; i < 50; ++i) {
        w.game.frame.cameraPos = w.game.frame.cameraPos + sc::Vec3{37, 1, -19};
        w.game.Ticks(1, 0.02f);
    }
    CHECK(CloudWorld::Near(w.On(place), before));
    // The free camera jumps to the other end of the island.
    w.game.frame.cameraPos = {-1400, 300, 1200};
    w.game.Ticks(1, 0.02f);
    CHECK(CloudWorld::Near(w.On(place), before, 0.004f));
}

TEST(CloudShadows_WanderWithTheWindAndStandStillInThePause) {
    CloudWorld w;
    w.game.Ticks(120, 0.1f);
    const sc::Vec3 place{0, 0, 0};
    const sc::Vec2 before = w.On(place);
    w.game.Ticks(100, 0.1f);
    const sc::Vec2 after = w.On(place);
    // 6 metres a second for ten seconds.
    const float moved = std::hypot(after.x - before.x, after.y - before.y) * 1500;
    CHECK(moved > 35 && moved < 70);
}

TEST(CloudShadows_TheNightHasNone) {
    CloudWorld w;
    w.game.Ticks(120, 0.1f);
    CHECK(w.Cookie() != nullptr);
    w.Sun(1);
    w.game.Ticks(120, 0.1f);
    CHECK(w.AsTheGameHadIt());
    w.game.frame.night = true;
    w.Sun(-30);
    const int before = w.pictures;
    w.game.Ticks(100, 0.1f);
    CHECK(w.AsTheGameHadIt());
    CHECK_EQ(w.pictures, before);
    // And in the morning they are back.
    w.game.frame.night = false;
    w.Sun(30);
    w.game.Ticks(120, 0.1f);
    CHECK(w.Cookie() != nullptr);
}

TEST(CloudShadows_AClosedSkyHasNoSingleOnes) {
    CloudWorld w;
    w.game.Ticks(120, 0.1f);
    w.game.Field<float>(w.clouds, "_currentCloudStormFactor") = 0.7f;
    w.game.Ticks(120, 0.1f);
    CHECK(w.AsTheGameHadIt());
}

TEST(CloudShadows_TheThickCloudsOfTheGameHaveTheirOwn) {
    CloudWorld w(0);
    w.game.Ticks(120, 0.1f);
    CHECK(w.Runs());
    CHECK(w.AsTheGameHadIt());
    CHECK_EQ(w.pictures, 0);
    // The player goes to LOW in the middle of the day.
    w.game.Field<int32_t>(w.game.Field<Obj*>(w.kind, "cloudType"), "m_Value") = 1;
    w.game.Ticks(120, 0.1f);
    CHECK(w.Cookie() != nullptr);
}

TEST(CloudShadows_AnotherPictureInFrontOfTheSunStays) {
    CloudWorld w;
    w.game.Ticks(120, 0.1f);
    CHECK_EQ(w.Width(), 1500.0f);
    Obj* theirs = w.game.New("UnityEngine.Texture2D");
    w.game.Set(w.sun, "cookie", theirs);
    w.game.Ticks(120, 0.1f);
    CHECK(w.Cookie() == theirs);
    CHECK_EQ(w.Width(), 30000.0f);
    // It goes away again, and later the mod is switched off while one is there.
    w.game.Set(w.sun, "cookie", static_cast<Obj*>(nullptr));
    w.game.Ticks(5, 0.1f);
    CHECK_EQ(w.Width(), 1500.0f);
    CHECK_EQ(w.made.size(), size_t{1});
    w.game.Set(w.sun, "cookie", theirs);
    w.Switch(false);
    w.game.Ticks(1);
    CHECK(w.Cookie() == theirs);
    CHECK_EQ(w.Width(), 30000.0f);
}

TEST(CloudShadows_AnotherWorldHasAnotherSun) {
    CloudWorld w;
    w.game.Ticks(120, 0.1f);
    w.game.Kill(sc::unity::GameObjectOf(w.sun));
    w.game.Ticks(5, 0.1f);
    CHECK(w.Runs());
    w.sun = w.NewLight("SunLight", 100000);
    w.Sun(50);
    w.game.Field<Obj*>(w.clouds, "_sunLight") = w.sun;
    w.game.Ticks(120, 0.1f);
    CHECK(w.Cookie() != nullptr);
}

TEST(CloudShadows_WithoutAPictureInFrontOfTheSun) {
    CloudWorld w(1, {"UnityEngine.Light::set_cookie"}, true);
    w.game.Ticks(5, 0.1f);
    CHECK(!w.Runs());
}

TEST(CloudShadows_LeaveNothing) {
    CloudWorld w;
    w.LeavesNothing();
    CHECK(w.AsTheGameHadIt());
    CHECK(w.made.size() > 1);
    for (Obj* picture : w.made) CHECK(!w.game.Alive(picture));
}

// The second layer of the flat clouds, which the game has set up and never uses.
TEST(CloudShadows_MoreCloudsThrowThem) {
    CloudWorld w;
    const auto share = [&w] {
        Obj* layer = w.Own("CloudLayer");
        return layer ? w.game.Field<float>(w.game.Field<Obj*>(w.game.Field<Obj*>(layer, "layerB"), "opacityR"), "m_Value")
                     : -1;
    };
    w.game.Ticks(120, 0.1f);
    CHECK(About(share(), 0.7f));
    CHECK(About(w.Weight("sotf-complete clouds"), 1));
    // How many layers there are: a class the fake game cannot make by itself.
    w.Param(w.Own("CloudLayer"), "layers", kRp + "ClampedIntParameter", 0);
    w.Option("more_clouds", "0.4");
    w.game.Ticks(20, 0.1f);
    CHECK(About(share(), 0.4f, 0.02f));
    CHECK_EQ(w.Value<int32_t>("CloudLayer", "layers"), 1);
    // At night the stars have the sky to themselves.
    w.game.frame.night = true;
    w.Sun(-20);
    w.game.Ticks(120, 0.1f);
    CHECK(w.OwnVolume("sotf-complete clouds") == nullptr);
    w.game.frame.night = false;
    w.Sun(50);
    w.Option("more_clouds", "0");
    w.game.Ticks(120, 0.1f);
    CHECK(w.OwnVolume("sotf-complete clouds") == nullptr);
    CHECK(w.Cookie() != nullptr);
}
