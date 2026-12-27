// sky_update, light_culling, ripple_sim, background_fps, low_vram and
// gc_smooth on the fake game.
#include "../src/features/speed_video_memory.h"

#include "speed_test.h"
#include "temp_dir.h"
#include "test_framework.h"

#include <fstream>
#include <sstream>

using namespace sc_test;

// ---- sky_update

TEST(SkyUpdate_HasAVolumeOfItsOwnAndTakesItAway) {
    FakeGame game;
    game.EnterWorld();
    const std::string hd = "UnityEngine.Rendering.HighDefinition.";
    game.SetParent(hd + "PhysicallyBasedSky", hd + "SkySettings");
    Obj* sky = nullptr;
    game.On("UnityEngine.Rendering.VolumeProfile::Add", [&](Call& c) {
        sky = game.New(hd + "PhysicallyBasedSky");
        game.Field<Obj*>(sky, "updateMode") = game.New(hd + "EnvUpdateParameter");
        game.Field<Obj*>(sky, "updatePeriod") = game.New("UnityEngine.Rendering.MinFloatParameter");
        c.Return(sky);
    });
    Obj* camera = game.Component(game.frame.camera, "UnityEngine.Rendering.HighDefinition.HDAdditionalCameraData");
    game.Field<int32_t>(camera, "volumeLayerMask") = 1;
    sc::Feature& feature = game.Only("sky_update");
    SetOption(feature, "seconds", "0.2");
    const int handles = Fake()->handles();
    const auto parameter = [&](const char* name) { return game.Field<Obj*>(sky, name); };
    game.Ticks(20, 0.25f);
    CHECK(StateOf(feature) == sc::runner::State::kRunning);
    REQUIRE(sky != nullptr);
    CHECK_EQ(game.Field<int32_t>(parameter("updateMode"), "m_Value"), 2);  // realtime
    CHECK_EQ(game.Field<float>(parameter("updatePeriod"), "m_Value"), 0.2f);
    game.frame.tier = sc::Tier::kLow;
    game.Ticks(3, 0.25f);
    CHECK_EQ(game.Field<float>(parameter("updatePeriod"), "m_Value"), 0.5f);
    for (int round = 0; round < 10; ++round) {
        game.Ticks(3, 0.25f);
        CHECK_EQ(game.Living("UnityEngine.Rendering.Volume"), 1);
        Switch(game, feature, false);
        CHECK_EQ(game.Living("UnityEngine.Rendering.Volume"), 0);
        CHECK_EQ(game.Living("UnityEngine.Rendering.VolumeProfile"), 0);
        Switch(game, feature, true);
    }
    feature.Reset();
    CHECK_EQ(Fake()->handles(), handles);
}

// The log tells the truth about the sky the player's camera computes its light
// from, and is silent where that is not the physical one.
TEST(SkyUpdate_LooksAtTheSkyOfThePlayersCamera) {
    const std::string hd = "UnityEngine.Rendering.HighDefinition.";
    for (const bool taken : {true, false}) {
        TempDir dir{L"sky"};
        const auto logged = [&](const char* text) {
            std::ifstream file(dir.Path() / L"log.txt", std::ios::binary);
            std::ostringstream all;
            all << file.rdbuf();
            return all.str().find(text) != std::string::npos;
        };
        sc::LogOpen(dir.Str() + L"\\log.txt", sc::LogLevel::Info);
        FakeGame game;
        game.EnterWorld();
        game.SetParent(hd + "PhysicallyBasedSky", hd + "SkySettings");
        const auto makeSky = [&](const char* cls) {
            Obj* sky = game.New(hd + cls);
            game.Field<Obj*>(sky, "updateMode") = game.New(hd + "EnvUpdateParameter");
            game.Field<Obj*>(sky, "updatePeriod") = game.New("UnityEngine.Rendering.MinFloatParameter");
            return sky;
        };
        game.On("UnityEngine.Rendering.VolumeProfile::Add",
                [&](Call& c) { c.Return(makeSky("PhysicallyBasedSky")); });
        Obj* camera = game.Component(game.frame.camera, hd + "HDAdditionalCameraData");
        game.Field<int32_t>(camera, "volumeLayerMask") = 1;
        Obj* outside = makeSky("PhysicallyBasedSky");
        game.Field<int32_t>(game.Field<Obj*>(outside, "updateMode"), "m_Value") = taken ? 2 : 0;
        game.Field<float>(game.Field<Obj*>(outside, "updatePeriod"), "m_Value") = 0.2f;
        Obj* context = game.New(hd + "SkyUpdateContext");
        game.Field<Obj*>(context, "m_SkySettings") = makeSky("SkySettings");  // of another kind
        Obj* hdCamera = game.New(hd + "HDCamera");
        game.On(hd + "HDCamera::GetOrCreate", [&](Call& c) { c.Return(hdCamera); });
        game.On(hd + "HDCamera::get_lightingSky", [&](Call& c) { c.Return(context); });

        sc::Feature& feature = game.Only("sky_update");
        game.Ticks(240, 0.25f);
        CHECK(StateOf(feature) == sc::runner::State::kRunning);
        CHECK(!logged("sky_update: the"));
        game.Field<Obj*>(context, "m_SkySettings") = outside;
        game.Ticks(160, 0.25f);
        CHECK_EQ(logged("is computed every 0.20 s"), taken);
        CHECK_EQ(logged("does not take the setting"), !taken);
        feature.Reset();
        sc::LogClose();
    }
}

// ---- light_culling

namespace {

constexpr const char* kData = "UnityEngine.Rendering.HighDefinition.HDAdditionalLightData";

struct LampWorld {
    FakeGame game;
    sc::Feature* feature;
    LampWorld() {
        game.EnterWorld();
        feature = &game.Only("light_culling");
    }
    Obj* Lamp(int32_t type, float range, float fade = 10000) {
        Obj* object = game.NewGameObject("lamp", {"UnityEngine.Light", kData});
        Obj* light = game.Component(object, "UnityEngine.Light");
        game.Set<int32_t>(light, "type", type);
        game.Set<float>(light, "range", range);
        Obj* data = game.Component(object, kData);
        for (const char* p : {"fadeDistance", "shadowFadeDistance", "volumetricFadeDistance"}) game.Set<float>(data, p, fade);
        return data;
    }
    float Of(Obj* data, const char* property) { return game.Get<float>(data, property); }
};
constexpr int32_t kSun = 1, kPointLight = 2;

}  // namespace

TEST(LightCulling_LampsEndInTheDistanceAndTheSunDoesNot) {
    LampWorld w;
    Obj* lamp = w.Lamp(kPointLight, 10);
    Obj* sun = w.Lamp(kSun, 10);
    Obj* shortLamp = w.Lamp(kPointLight, 10, 5);  // the game wants it shorter already
    w.game.Ticks(20, 0.1f);
    CHECK_EQ(w.Of(lamp, "fadeDistance"), 200.0f);
    CHECK_EQ(w.Of(lamp, "shadowFadeDistance"), 60.0f);
    CHECK_EQ(w.Of(lamp, "volumetricFadeDistance"), 100.0f);
    CHECK_EQ(w.Of(sun, "fadeDistance"), 10000.0f);
    CHECK_EQ(w.Of(shortLamp, "fadeDistance"), 5.0f);
    w.game.frame.tier = sc::Tier::kLow;
    w.game.Ticks(120, 0.1f);
    CHECK_EQ(w.Of(lamp, "shadowFadeDistance"), 30.0f);
    w.game.Set<float>(lamp, "fadeDistance", 50);  // the game changes it
    w.game.Ticks(120, 0.1f);
    CHECK_EQ(w.Of(lamp, "fadeDistance"), 50.0f);
    w.game.CheckPlaysWithoutSearching();
}

TEST(LightCulling_LeavesNoTrace) {
    LampWorld w;
    Obj* lamp = w.Lamp(kPointLight, 10);
    Obj* gone = w.Lamp(kPointLight, 10);
    const int handles = Fake()->handles();
    for (int round = 0; round < 10; ++round) {
        w.game.Ticks(20, 0.1f);
        CHECK_EQ(w.Of(lamp, "shadowFadeDistance"), 60.0f);
        if (round == 5) w.game.Kill(gone);
        Switch(w.game, *w.feature, false);
        for (const char* p : {"fadeDistance", "shadowFadeDistance", "volumetricFadeDistance"})
            CHECK_EQ(w.Of(lamp, p), 10000.0f);
        Switch(w.game, *w.feature, true);
    }
    w.feature->Reset();
    CHECK_EQ(Fake()->handles(), handles);
    CHECK(StateOf(*w.feature) != sc::runner::State::kFailed);
}

// ---- ripple_sim

TEST(RippleSim_FewerStepsHighAboveTheSea) {
    FakeGame game;
    game.EnterWorld();
    sc::Feature& feature = game.Only("ripple_sim");
    Obj* ocean = game.New("Crest.OceanRenderer");
    Obj* settings = game.New("Crest.SimSettingsWave");
    int32_t& steps = game.Field<int32_t>(settings, "_maxSimStepsPerFrame");
    float& height = game.Field<float>(ocean, "<ViewerHeightAboveWater>k__BackingField");
    steps = 3;
    game.Field<Obj*>(ocean, "_simSettingsDynamicWaves") = settings;
    game.Ticks(3, 0.5f);  // no sea yet
    game.StaticField<Obj*>("Crest.OceanRenderer", "<Instance>k__BackingField") = ocean;
    height = 2;
    game.Ticks(3, 0.5f);
    CHECK_EQ(steps, 3);
    height = 40;
    game.Ticks(3, 0.5f);
    CHECK_EQ(steps, 1);
    height = 10;  // not back and forth at the edge
    game.Ticks(3, 0.5f);
    CHECK_EQ(steps, 1);
    height = 8;
    game.Ticks(3, 0.5f);
    CHECK_EQ(steps, 3);
    height = 40;
    game.Ticks(3, 0.5f);
    game.Kill(ocean);
    game.LeaveWorld();
    game.Ticks(2);
    CHECK_EQ(steps, 3);  // the asset outlives the world
    CHECK(StateOf(feature) == sc::runner::State::kWaiting);
}

// ---- background_fps

TEST(BackgroundFps_OnlyWhileAnotherWindowIsInFront) {
    FakeGame game;
    game.EnterWorld();
    sc::Feature& feature = game.Only("background_fps");
    int32_t& locked = game.StaticField<int32_t>("Sons.FpsLimiter", "_lockedTargetFps");
    locked = -1;
    const auto focus = [&](bool on) { game.SetStatic<bool>("UnityEngine.Application", "isFocused", on); };
    focus(true);
    game.Ticks(50, 0.1f);
    CHECK_EQ(locked, -1);
    focus(false);
    game.Ticks(10, 0.1f);  // a glance at another window
    CHECK_EQ(locked, -1);
    game.Ticks(40, 0.1f);
    CHECK_EQ(locked, 30);
    game.frame.role = sc::Role::kServer;  // others joined: they need the whole rate
    game.Ticks(2, 0.1f);
    CHECK_EQ(locked, -1);
    game.frame.role = sc::Role::kSingle;
    game.Ticks(50, 0.1f);
    CHECK_EQ(locked, 30);
    focus(true);
    game.Ticks(2, 0.1f);
    CHECK_EQ(locked, -1);
    focus(false);
    game.Ticks(50, 0.1f);
    Switch(game, feature, false);
    CHECK_EQ(locked, -1);
}

// ---- low_vram

namespace {
sc::speed::VideoMemory g_card;
bool ReadCard(sc::speed::VideoMemory* out) {
    *out = g_card;
    return g_card.allowedMb > 0;
}
struct Card {
    Card() { sc::speed::SetVideoMemoryForTest(&ReadCard); }
    ~Card() { sc::speed::SetVideoMemoryForTest(nullptr); }
};
}  // namespace

TEST(LowVram_LowersTheBudgetOnlyWhenTheCardIsFull) {
    const Card card;
    FakeGame game;
    game.EnterWorld();
    sc::Feature& feature = game.Only("low_vram");
    constexpr const char* kQuality = "UnityEngine.QualitySettings";
    const auto budget = [&] { return game.GetStatic<float>(kQuality, "streamingMipmapsMemoryBudget"); };
    game.SetStatic<float>(kQuality, "streamingMipmapsMemoryBudget", 1500);
    Obj* monitor = game.Component(game.NewGameObject("textures", {"Sons.Settings.TextureMemoryMonitor"}),
                                  "Sons.Settings.TextureMemoryMonitor");
    game.Set<bool>(monitor, "enabled", true);

    g_card = {};  // Windows says nothing
    game.Ticks(5, 1);
    g_card = {2400, 3370};
    game.Ticks(30, 1);
    CHECK_EQ(budget(), 1500.0f);
    CHECK(game.Get<bool>(monitor, "enabled"));

    g_card = {3300, 3370};
    game.Ticks(3, 1);
    CHECK(budget() < 1500);
    CHECK(!game.Get<bool>(monitor, "enabled"));
    game.SetStatic<float>(kQuality, "streamingMipmapsMemoryBudget", 900);  // the player chose half the texture size
    game.Ticks(3, 1);
    CHECK(budget() < 900);

    Switch(game, feature, false);
    CHECK_EQ(budget(), 900.0f);
    CHECK(game.Get<bool>(monitor, "enabled"));

    Switch(game, feature, true);
    game.Ticks(3, 1);
    CHECK(budget() < 900);
    g_card = {1500, 3370};
    game.Ticks(200, 1);
    CHECK_EQ(budget(), 900.0f);
    CHECK(game.Get<bool>(monitor, "enabled"));
}

// ---- gc_smooth: an engine call answers nothing in the fake game, so all that
// can be seen here is that the feature stays off when the game does not clean
// up in steps. Its numbers are in test_speed_rules.cpp.

TEST(GcSmooth_StaysOffWithoutStepwiseCleanUp) {
    FakeGame game;
    game.EnterWorld();
    sc::Feature& feature = game.Only("gc_smooth");
    game.Ticks(5, 1);
    CHECK(StateOf(feature) == sc::runner::State::kUnavailable);
    feature.Reset();
}

TEST(LowVram_LooksForTheMonitorOnceWhileTheWorldComesUp) {
    const Card card;
    g_card = {3300, 3370};
    FakeGame game;
    game.EnterWorld();
    game.Only("low_vram");
    game.NewGameObject("textures", {"Sons.Settings.TextureMemoryMonitor"});
    game.CheckPlaysWithoutSearching();
    CHECK_EQ(game.scriptSearches, 1);
    game.LeaveWorld();
    game.Ticks(1);
    game.EnterWorld();
    game.CheckPlaysWithoutSearching();
    CHECK_EQ(game.scriptSearches, 2);
}
