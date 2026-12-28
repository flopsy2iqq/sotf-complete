#include "light_world.h"

using namespace sc_test;

namespace {

const std::string kDecal = "UnityEngine.Rendering.HighDefinition.DecalProjector";

struct RainyWorld : LightWorld {
    std::function<float(sc::Vec3)> ground = [](sc::Vec3) { return 50.0f; };
    std::map<Obj*, float> fades;
    std::map<Obj*, sc::Vec3> sizes;
    int pictures = 0;
    explicit RainyWorld(bool material = true) : LightWorld("puddles") {
        Obj* terrain = game.Component(game.NewGameObject("Terrain", {"UnityEngine.Terrain"}), "UnityEngine.Terrain");
        game.On("UnityEngine.Terrain::get_activeTerrain", [terrain](Call& c) { c.Return(terrain); });
        game.On("UnityEngine.Terrain::GetPosition", [](Call& c) { c.Return(sc::Vec3{0, 0, 0}); });
        game.On("UnityEngine.Terrain::SampleHeight", [this](Call& c) { c.Return(ground(c.Arg<sc::Vec3>(0))); });
        game.On("UnityEngine.Texture2D::SetPixelDataImpl", [this](Call& c) {
            ++pictures;
            c.Return(true);
        });
        game.On(kDecal + "::set_fadeFactor", [this](Call& c) { fades[c.self] = c.Arg<float>(0); });
        game.On(kDecal + "::set_size", [this](Call& c) { sizes[c.self] = c.Arg<sc::Vec3>(0); });
        if (material) game.Set(game.New("UnityEngine.Material"), "name", game.String("PuddleA"));
        game.frame.tier = sc::Tier::kHigh;
        game.frame.season = sc::Season::kSpring;
        game.frame.playerPos = {0, 50, 0};
        game.frame.rain = sc::Rain::kHeavy;
        game.frame.wetness = 0.9f;
    }
    // The pictures are painted on a thread of their own; that takes a second or less.
    void Painted() {
        for (int i = 0; i < 2000 && pictures < 6; ++i) {
            game.Ticks(1, 0.01f);
            Sleep(2);
        }
    }
    int Count() { return game.Living(kDecal); }
    float MostVisible() {
        float most = 0;
        for (const auto& [decal, fade] : fades)
            if (game.Alive(decal)) most = std::max(most, fade);
        return most;
    }
};

}  // namespace

TEST(Puddles_StandOnFlatGroundInTheRain) {
    RainyWorld w;
    w.Painted();
    w.game.Ticks(400, 0.05f);
    CHECK(w.Count() > 15 && w.Count() <= 48);
    CHECK_EQ(w.pictures, 6);
    CHECK(w.MostVisible() > 0.95f);
    for (const auto& [decal, size] : w.sizes) CHECK(size.x > 1 && size.x < 7 && size.y <= size.x);
}

TEST(Puddles_TheSameOnesComeBack) {
    RainyWorld w;
    const auto places = [&] {
        std::vector<std::pair<int, int>> out;
        for (const auto& [decal, fade] : w.fades)
            if (w.game.Alive(decal)) {
                const sc::Vec3 p = sc::unity::Position(sc::unity::TransformOf(decal));
                out.push_back({static_cast<int>(p.x * 10), static_cast<int>(p.z * 10)});
            }
        std::sort(out.begin(), out.end());
        return out;
    };
    w.Painted();
    w.game.Ticks(400, 0.05f);
    const auto first = places();
    w.Switch(false);
    w.game.Ticks(2, 0.05f);
    CHECK_EQ(w.Count(), 0);
    w.Switch(true);
    w.pictures = 0;
    w.Painted();
    w.game.Ticks(400, 0.05f);
    CHECK(first == places());
}

TEST(Puddles_NoneOnASlopeOrUnderARoof) {
    RainyWorld w;
    w.ground = [](sc::Vec3 at) { return 50 + at.x * 0.3f; };
    w.Painted();
    CHECK_EQ(w.pictures, 6);
    w.game.Ticks(300, 0.05f);
    CHECK_EQ(w.Count(), 0);
    w.ground = [](sc::Vec3) { return 50.0f; };
    w.game.ray = [](sc::Vec3, sc::Vec3, float, sc::RaycastHit*) { return true; };
    w.game.Ticks(300, 0.05f);
    CHECK_EQ(w.Count(), 0);
}

TEST(Puddles_FillInTheRainAndDryUpAfterwards) {
    RainyWorld w;
    w.game.frame.rain = sc::Rain::kNone;
    w.game.frame.wetness = 0;
    w.game.Ticks(100, 0.05f);
    CHECK_EQ(w.Count(), 0);
    w.game.frame.rain = sc::Rain::kHeavy;
    w.game.frame.wetness = 0.9f;
    w.game.Ticks(20, 0.05f);  // enough water to start
    w.Painted();
    w.game.Ticks(80, 0.05f);
    CHECK(w.MostVisible() < 0.5f);  // the first five seconds
    w.game.Ticks(700, 0.1f);
    CHECK(w.MostVisible() > 0.95f);
    w.game.frame.rain = sc::Rain::kNone;
    w.game.frame.wetness = 0;
    w.game.Ticks(300, 0.1f);
    CHECK(w.Count() > 5);  // half a minute later they are still there
    w.game.Ticks(3200, 0.1f);
    CHECK_EQ(w.Count(), 0);
}

// The pictures and the search for the material took ticks of 14 ms when it
// began to rain.
TEST(Puddles_AreMadeReadyBehindTheBlackScreen) {
    RainyWorld w;
    w.game.frame.rain = sc::Rain::kNone;
    w.game.frame.wetness = 0;
    for (int i = 0; i < 180 && w.pictures < 6; ++i) {  // less than the two seconds of a world
        w.game.Ticks(1, 0.01f);
        Sleep(20);
    }
    REQUIRE(w.game.frame.unseen);
    CHECK_EQ(w.pictures, 6);
    CHECK_EQ(w.Count(), 0);
    const int searches = w.game.scriptSearches;
    w.game.Ticks(30, 0.1f);
    w.game.frame.rain = sc::Rain::kHeavy;
    w.game.frame.wetness = 0.9f;
    w.game.Ticks(400, 0.05f);
    CHECK(w.Count() > 5);
    CHECK_EQ(w.pictures, 6);
    CHECK_EQ(w.game.scriptSearches, searches);
}

TEST(Puddles_FewerOnASlowComputerAndNoneInWinter) {
    RainyWorld w;
    w.game.frame.tier = sc::Tier::kLow;
    w.Painted();
    w.game.Ticks(400, 0.05f);
    CHECK(w.Count() > 3 && w.Count() <= 10);
    w.game.frame.season = sc::Season::kWinter;
    w.game.Ticks(500, 0.05f);
    CHECK_EQ(w.Count(), 0);
}

TEST(Puddles_RestWithoutTheGamesMaterial) {
    RainyWorld w(false);
    w.game.Ticks(1);
    for (int i = 0; i < 2000 && w.Runs(); ++i) {
        w.game.Ticks(1);
        Sleep(2);
    }
    CHECK_EQ(w.Count(), 0);
    CHECK(!w.Runs());
}
