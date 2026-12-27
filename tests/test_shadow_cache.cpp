// shadow_cache: the sun of the fake game.
#include "speed_test.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

constexpr const char* kUpdater = "Sons.PostProcessing.UpdateShadowCascades";
constexpr const char* kData = "UnityEngine.Rendering.HighDefinition.HDAdditionalLightData";
constexpr int32_t kEveryFrame = 0, kOnDemand = 2;

struct SunWorld {
    FakeGame game;
    sc::Feature* feature;
    Obj *updater, *data, *light, *rates, *offsets, *bush, *tree;

    explicit SunWorld(int32_t cascades) {
        game.EnterWorld();
        feature = &game.Only("shadow_cache");
        Obj* sun = game.NewGameObject("SunLight", {"UnityEngine.Light", kData, kUpdater});
        updater = game.Component(sun, kUpdater);
        data = game.Component(sun, kData);
        light = game.Component(sun, "UnityEngine.Light");
        game.Set<int32_t>(light, "shadows", 2);
        rates = Numbers({0, 0, 2, 2});
        offsets = Numbers({0, 0, 0, 1});
        game.Field<Obj*>(updater, "_updateRate") = rates;
        game.Field<Obj*>(updater, "_updateOffset") = offsets;
        game.Field<Obj*>(updater, "_hdAdditionalLightData") = data;
        GameChooses(cascades);
        const std::string post = "Sons.PostProcessing.PostProcessingManager";
        Obj* p = game.Component(game.NewGameObject("PostProcessing", {post}), post);
        game.Field<Obj*>(p, "_sunUpdateShadowCascades") = updater;
        game.StaticField<Obj*>(post, "_instance") = p;

        bush = Layer(9, 60);
        tree = Layer(7, 1200);
        Obj* asset = game.New("CullDistanceSettings");
        game.Field<Obj*>(asset, "_settings") = game.List({bush, tree});
        Obj* manager = game.New("CullDistanceManager");
        game.Field<Obj*>(manager, "_settingsAsset") = asset;
        game.StaticField<Obj*>("CullDistanceManager", "Instance") = manager;
    }
    // A List<int>, laid out as the list of objects of the fake game.
    Obj* Numbers(const std::vector<int32_t>& v) {
        std::vector<Obj*> slots(v.size());  // twice the room it needs
        std::memcpy(slots.data(), v.data(), v.size() * sizeof(int32_t));
        return game.List(slots);
    }
    Obj* Layer(int32_t index, float shadows) {
        Obj* layer = game.New("LayerCullDistanceSetting");
        game.Field<int32_t>(layer, "LayerIndex") = index;
        game.Field<float>(layer, "Shadows") = shadows;
        return layer;
    }
    // What UpdateShadowCascades.Update does when the time of day changes.
    void GameChooses(int32_t cascades) {
        game.Field<int32_t>(updater, "_currentCascadeCount") = cascades;
        game.Field<bool>(updater, "_controlSubShadowMapRendering") = cascades > 3;
        game.Set<int32_t>(data, "shadowUpdateMode", cascades > 3 ? kOnDemand : kEveryFrame);
    }
    bool TakesTurns() {
        return game.Field<bool>(updater, "_controlSubShadowMapRendering") &&
               game.Get<int32_t>(data, "shadowUpdateMode") == kOnDemand;
    }
    std::vector<int32_t> Rates() { return Read(rates); }
    std::vector<int32_t> Offsets() { return Read(offsets); }
    static std::vector<int32_t> Read(Obj* list) {
        const auto s = sc::unity::ListItems<int32_t>(list);
        return {s.begin(), s.end()};
    }
};

}  // namespace

TEST(ShadowCache_TheFarMapTakesTurnsWithTwoAndThreeMaps) {
    SunWorld w(3);
    w.game.Ticks(5);
    CHECK(w.TakesTurns());
    CHECK((w.Rates() == std::vector<int32_t>{0, 0, 2, 0}));
    w.GameChooses(2);  // night falls
    w.game.Ticks(2);
    CHECK(w.TakesTurns());
    CHECK((w.Rates() == std::vector<int32_t>{0, 2, 0, 0}));
    CHECK_EQ(w.game.Field<float>(w.bush, "Shadows"), 60.0f);
}

TEST(ShadowCache_LeavesWhatTheGameDoesItself) {
    SunWorld one(1);
    one.game.Ticks(5);
    CHECK(!one.TakesTurns());
    CHECK((one.Rates() == std::vector<int32_t>{0, 0, 2, 2}));
    SunWorld four(4);
    four.game.Ticks(5);
    CHECK(four.TakesTurns());
    CHECK((four.Rates() == std::vector<int32_t>{0, 0, 2, 2}));
    CHECK((four.Offsets() == std::vector<int32_t>{0, 0, 0, 1}));
    four.feature->Reset();
    CHECK(four.TakesTurns());  // still the game's own wish
}

TEST(ShadowCache_ALightWithoutShadowsIsNotTouched) {
    SunWorld w(2);
    w.game.Set<int32_t>(w.light, "shadows", 0);
    w.game.Ticks(5);
    CHECK(!w.TakesTurns());
    w.game.Set<int32_t>(w.light, "shadows", 2);
    w.game.Ticks(1);
    CHECK(w.TakesTurns());
    w.game.Set<int32_t>(w.light, "shadows", 0);
    w.game.Ticks(1);
    CHECK_EQ(w.game.Get<int32_t>(w.data, "shadowUpdateMode"), kEveryFrame);
}

TEST(ShadowCache_LowCutsSmallShadowsAndOffPutsAllBack) {
    SunWorld w(3);
    const int handles = Fake()->handles();
    w.game.frame.tier = sc::Tier::kLow;
    for (int round = 0; round < 10; ++round) {
        w.game.Ticks(3);
        CHECK((w.Rates() == std::vector<int32_t>{0, 2, 4, 0}));
        CHECK_EQ(w.game.Field<float>(w.bush, "Shadows"), 36.0f);
        CHECK_EQ(w.game.Field<float>(w.tree, "Shadows"), 1200.0f);
        Switch(w.game, *w.feature, false);
        CHECK(!w.TakesTurns());
        CHECK_EQ(w.game.Get<int32_t>(w.data, "shadowUpdateMode"), kEveryFrame);
        CHECK((w.Rates() == std::vector<int32_t>{0, 0, 2, 2}));
        CHECK((w.Offsets() == std::vector<int32_t>{0, 0, 0, 1}));
        CHECK_EQ(w.game.Field<float>(w.bush, "Shadows"), 60.0f);
        Switch(w.game, *w.feature, true);
    }
    w.feature->Reset();
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(ShadowCache_LivesWithoutTheSun) {
    {
        SunWorld w(3);
        w.game.Ticks(3);
        w.game.Kill(w.data);
        w.game.Ticks(3);
        w.game.Kill(w.updater);
        w.game.StaticField<Obj*>("CullDistanceManager", "Instance") = nullptr;
        w.game.Ticks(3);
        CHECK(StateOf(*w.feature) == sc::runner::State::kRunning);
        w.feature->Reset();
    }
    FakeGame older({"Sons.PostProcessing.UpdateShadowCascades::_updateRate"});
    older.EnterWorld();
    const sc::Feature& f = older.Only("shadow_cache");
    older.Ticks(3);
    CHECK(StateOf(f) == sc::runner::State::kUnavailable);
}

TEST(ShadowCache_NeverSearchesForScriptsDuringPlay) {
    SunWorld w(3);
    w.game.CheckPlaysWithoutSearching();
}
