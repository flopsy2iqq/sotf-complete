// wet_rock: the wetness of the game's shaders is raised in a cave, whoever writes it
// last, and is the game's own again outside.
#include "cave_world.h"

using namespace sc_test;
using sc::Vec4;

namespace {

struct Rock : CaveWorld {
    Vec4 global{0, 1, 0, 0};  // as the game has it in dry weather
    Obj *weather = nullptr, *terrain = nullptr;
    float now = 0;            // of the weather

    explicit Rock(const std::vector<std::string>& omit = {}) : CaveWorld("wet_rock", omit) {
        game.On("UnityEngine.Shader::SetGlobalVectorImpl", [this](Call& c) { global = c.Arg<Vec4>(1); });
        game.On("UnityEngine.Shader::GetGlobalVectorImpl", [this](Call& c) { c.Return(global); });
        weather = game.Component(game.NewGameObject("Weather", {"TheForest.World.WeatherSystem"}), "TheForest.World.WeatherSystem");
        terrain = game.Component(game.NewGameObject("Terrain", {"TheForest.World.TerrainEnvironmentWetness"}),
                                 "TheForest.World.TerrainEnvironmentWetness");
        game.Field<float>(terrain, "_wetnessOn") = 1;
        game.Field<float>(terrain, "_staticWaterAmount") = 1;
        game.Field<Obj*>(weather, "_wetnessAndRainReceivers") = game.List({game.New("TheForest.World.WeatherSystem"), terrain});
        game.StaticField<Obj*>("TheForest.World.WeatherSystem", "Instance") = weather;
    }
    float& Off() { return game.Field<float>(terrain, "_wetnessOff"); }
    // The game writes only while the weather changes.
    void Weather(float wet) {
        now = wet;
        game.Field<float>(weather, "_wetnessCurrent") = wet;
        GameWrites();
    }
    void GameWrites() {
        const float x = Off() + (1 - Off()) * now;
        global = {x, std::max(x, 1.0f), 0, 0};
    }
    void Seconds(float s) { game.Ticks(static_cast<int>(s * 20), 0.05f); }
};

}  // namespace

TEST(WetRock_DampInDryWeather) {
    Rock w;
    w.Seconds(0.5f);
    CHECK(w.global.x > 0 && w.global.x < 0.2f);  // slowly
    w.Seconds(10);
    CHECK(std::fabs(w.global.x - 0.6f) < 1e-3f);
    CHECK_EQ(w.global.y, 1.0f);
}

TEST(WetRock_TheRainMakesItWetterAndNobodyFlickers) {
    Rock w;
    w.Seconds(10);
    for (int i = 0; i <= 100; ++i) {
        w.Weather(static_cast<float>(i) / 100);
        const float games = w.global.x;
        w.game.Ticks(1, 0.05f);
        CHECK(std::fabs(w.global.x - games) < 1e-3f);  // both write the same
        CHECK(w.global.x >= 0.599f);
    }
    CHECK(std::fabs(w.global.x - 1) < 1e-3f);
}

TEST(WetRock_TheGamesOwnOutside) {
    Rock w;
    w.Weather(0.3f);
    w.Seconds(10);
    CHECK(w.global.x > 0.6f);
    w.Outside();
    w.Seconds(5);
    CHECK_EQ(w.Off(), 0.0f);
    CHECK(std::fabs(w.global.x - 0.3f) < 1e-3f);
    // Carried away and awake somewhere else: at once.
    w.Area(2);
    w.game.frame.inCave = true;
    w.Seconds(10);
    w.Outside();
    w.game.frame.playerPos = {300, 0, 0};
    w.game.Ticks(1, 0.05f);
    CHECK(std::fabs(w.global.x - 0.3f) < 1e-3f);
}

TEST(WetRock_NoneAtTheMouth) {
    Rock w;
    w.Mouth({0, 0, 0});
    w.game.frame.cameraPos = {0, 1.7f, 2};
    w.Seconds(10);
    CHECK_EQ(w.global.x, 0.0f);
    w.game.frame.cameraPos = {0, 1.7f, 11};
    w.Seconds(10);
    CHECK(w.global.x > 0.1f && w.global.x < 0.5f);
    w.game.frame.cameraPos = {0, 1.7f, 30};
    w.Seconds(10);
    CHECK(std::fabs(w.global.x - 0.6f) < 1e-3f);
}

TEST(WetRock_BunkersStayDry) {
    Rock w;
    w.Area(32);
    w.Seconds(10);
    CHECK_EQ(w.global.x, 0.0f);
    CHECK_EQ(w.Off(), 0.0f);
}

TEST(WetRock_TenTimesOnAndOff) {
    Rock w;
    w.Weather(0.25f);
    for (int i = 0; i < 10; ++i) {
        w.Switch(true);
        w.Seconds(6);
        CHECK(w.global.x > 0.6f);
        w.Switch(false);
        CHECK_EQ(w.Off(), 0.0f);
        CHECK(std::fabs(w.global.x - 0.25f) < 1e-3f);
    }
}

TEST(WetRock_TheWorldEndsInACave) {
    Rock w;
    w.Seconds(10);
    w.game.Kill(w.terrain);
    w.game.LeaveWorld();
    w.game.Ticks(5);
    CHECK(std::fabs(w.global.x) < 1e-3f);
}

TEST(WetRock_StaysOffWithoutTheField) {
    Rock w({"TheForest.World.TerrainEnvironmentWetness::_wetnessOff"});
    w.game.Ticks(3);
    CHECK(w.Status().state == sc::runner::State::kUnavailable);
}
