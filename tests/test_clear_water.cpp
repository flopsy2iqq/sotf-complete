#include "light_world.h"

using namespace sc_test;

namespace {

struct WaterWorld : LightWorld {
    std::map<std::pair<Obj*, int32_t>, float> floats;  // of the materials
    std::vector<Obj*> lakes;
    int32_t density, least, net, refraction, netSwitch;

    explicit WaterWorld(int count = 30, std::vector<std::string> omit = {})
        : LightWorld("clear_water", std::move(omit)) {
        density = sc::unity::PropertyId("_UnderwaterFogDensity");
        least = sc::unity::PropertyId("_UnderwaterFogBoost");
        net = sc::unity::PropertyId("_CausticsStrength");
        refraction = sc::unity::PropertyId("_Sons_EnableRefractionOnWater");
        netSwitch = sc::unity::PropertyId("_Sons_EnableCausticsOnWater");
        game.On("UnityEngine.Material::HasProperty",
                [this](Call& c) { c.Return(floats.contains({c.self, c.Arg<int32_t>(0)})); });
        game.On("UnityEngine.Material::GetFloat",
                [this](Call& c) { c.Return(floats[{c.self, c.Arg<int32_t>(0)}]); });
        game.On("UnityEngine.Material::SetFloat",
                [this](Call& c) { floats[{c.self, c.Arg<int32_t>(0)}] = c.Arg<float>(1); });
        Menu(1);
        Preset(sc::Tier::kHigh);
        game.New("UnityEngine.Material");  // one that is no water
        for (int i = 0; i < count; ++i) NewLake();
    }
    Obj* NewLake() {
        Obj* m = lakes.emplace_back(game.New("UnityEngine.Material"));
        floats[{m, density}] = 0.6f;
        floats[{m, least}] = 1;
        floats[{m, net}] = 1.3f;
        return m;
    }
    // WATER QUALITY: 1 is HIGH, 0 is LOW.
    void Menu(float high) { globals[refraction] = globals[netSwitch] = high; }
    float Of(Obj* lake, int32_t what) { return floats[{lake, what}]; }
    bool AsTheGameHadIt(Obj* lake) {
        return About(Of(lake, density), 0.6f, 1e-3f) && About(Of(lake, least), 1, 1e-3f) && About(Of(lake, net), 1.3f, 1e-3f);
    }
};

}  // namespace

// The shader's own rule: this much of the bottom is left after so many metres.
TEST(ClearWater_TheBottomShowsDownToThreeMetres) {
    WaterWorld w;
    Obj* murky = w.NewLake();
    w.floats[{murky, w.density}] = 1;
    Obj* swamp = w.NewLake();
    w.floats[{swamp, w.density}] = 3;
    Obj* clear = w.NewLake();
    w.floats[{clear, w.density}] = 0.2f;
    w.game.Ticks(10, 0.2f);
    const auto left = [&](Obj* lake, float metres) {
        return std::exp(-std::max(metres, w.Of(lake, w.least)) * w.Of(lake, w.density));
    };
    // Looking down at 45 degrees the way is 1.41 times the depth.
    for (Obj* lake : {w.lakes[0], murky}) {
        CHECK(left(lake, 0.3f) > 0.88f);
        CHECK(left(lake, 2 * 1.41f) > 0.4f);
        CHECK(left(lake, 3 * 1.41f) > 0.25f);
        CHECK(left(lake, 10 * 1.41f) < 0.06f);  // the middle of a lake stays dark
    }
    CHECK(left(swamp, 2 * 1.41f) < 0.15f);
    CHECK(About(w.Of(clear, w.density), 0.2f));
}

TEST(ClearWater_TheBottomShowsAtTheShore) {
    WaterWorld w;
    w.game.Ticks(10, 0.2f);
    CHECK(w.Runs());
    for (Obj* lake : w.lakes) {
        CHECK(About(w.Of(lake, w.density), 0.22f));
        CHECK(About(w.Of(lake, w.least), 0.25f));
        CHECK(About(w.Of(lake, w.net), 1.3f * 2));
    }
    w.Option("clarity", "0");
    w.Option("sun_net", "1");
    w.game.Ticks(3, 0.2f);
    CHECK(w.AsTheGameHadIt(w.lakes[0]));
}

TEST(ClearWater_AtNightTheNetIsTheGames) {
    WaterWorld w;
    w.game.Ticks(10, 0.2f);
    w.game.frame.night = true;
    w.Sun(-20);
    w.game.Ticks(3, 0.2f);
    CHECK(About(w.Of(w.lakes[3], w.net), 1.3f));
}

// The pools of a cave get no sun, whatever the hour is above.
TEST(ClearWater_InACaveTheNetIsTheGames) {
    WaterWorld w;
    w.game.Ticks(10, 0.2f);
    CHECK(About(w.Of(w.lakes[3], w.net), 1.3f * 2));
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(3, 0.2f);
    CHECK(About(w.Of(w.lakes[3], w.net), 1.3f));
}

// With LOW there is no net at all, so by night there must be none of the mod's.
TEST(ClearWater_LowInTheMenuStaysLowBelowUltra) {
    WaterWorld w;
    w.Menu(0);
    w.game.Ticks(10, 0.2f);
    CHECK_EQ(w.globals[w.refraction], 0.0f);
    CHECK_EQ(w.globals[w.netSwitch], 0.0f);
    w.Option("even_on_low", "on");
    w.game.Ticks(3, 0.2f);
    CHECK(w.globals[w.refraction] > 0);
    CHECK(w.globals[w.netSwitch] > 0);
    CHECK(About(w.Of(w.lakes[0], w.net), 1.3f * 2));
    w.game.frame.night = true;
    w.Sun(-20);
    w.game.Ticks(3, 0.2f);
    CHECK(About(w.Of(w.lakes[0], w.net), 0));
    // The player changes the menu while it runs, and then the mod goes.
    w.Menu(1);
    w.game.Ticks(3, 0.2f);
    CHECK(About(w.Of(w.lakes[0], w.net), 1.3f));
    w.Menu(0);
    w.game.Ticks(3, 0.2f);
    w.Switch(false);
    w.game.Ticks(1);
    CHECK_EQ(w.globals[w.refraction], 0.0f);
    CHECK_EQ(w.globals[w.netSwitch], 0.0f);
    CHECK(w.AsTheGameHadIt(w.lakes[0]));
}

TEST(ClearWater_LakesThatComeLate) {
    WaterWorld w(0);
    w.game.Ticks(10, 0.2f);
    CHECK(w.Runs());
    for (int i = 0; i < 30; ++i) w.NewLake();
    w.game.Ticks(60, 0.2f);
    CHECK(About(w.Of(w.lakes[29], w.least), 0.25f));
    w.game.ForgetCalls();
    w.game.Ticks(400, 0.2f);  // and then nobody searches any more
    CHECK_EQ(w.game.Calls("UnityEngine.Resources::FindObjectsOfTypeAll"), 0);
}

TEST(ClearWater_WithoutAnyItGivesUp) {
    WaterWorld w(0);
    w.game.Ticks(2000, 0.2f);
    CHECK(w.Runs());
    CHECK_EQ(w.game.Calls("UnityEngine.Resources::FindObjectsOfTypeAll"), 3);
}

TEST(ClearWater_ALakeThatIsUnloaded) {
    WaterWorld w;
    w.game.Ticks(10, 0.2f);
    w.game.Kill(w.lakes[0]);
    w.Option("clarity", "0.5");
    w.game.Ticks(3, 0.2f);
    CHECK(w.Runs());
    CHECK(About(w.Of(w.lakes[1], w.density), 0.41f));
}

TEST(ClearWater_LeavesNothing) {
    WaterWorld w;
    w.LeavesNothing();
    for (Obj* lake : w.lakes) CHECK(w.AsTheGameHadIt(lake));
}
