#include "light_world.h"

using namespace sc_test;

namespace {

constexpr const char* kSsao = "ScreenSpaceAmbientOcclusion";
constexpr const char* kContact = "ContactShadows";
constexpr const char* kVolume = "sotf-complete corners";

struct CornerWorld : LightWorld {
    Obj* games = nullptr;
    explicit CornerWorld(float intensity = 1, float radius = 0.818f, std::vector<std::string> omit = {})
        : LightWorld("deep_corners", std::move(omit)) {
        games = NewComponent(kSsao);
        Param(games, "intensity", kRp + "ClampedFloatParameter", intensity);
        Param(games, "radius", kRp + "ClampedFloatParameter", radius);
        Param(games, "directLightingStrength", kRp + "ClampedFloatParameter", 0.3f);
        Obj* contact = NewComponent(kContact);
        Param(contact, "length", kRp + "ClampedFloatParameter", 0.255f);
        Param(contact, "thicknessScale", kRp + "ClampedFloatParameter", 0.1f);
        Look({games, contact});
        Preset(sc::Tier::kHigh);
    }
};

}  // namespace

TEST(DeepCorners_ByDayTheOcclusionReachesFurther) {
    CornerWorld w;
    w.game.Ticks(60, 0.1f);
    CHECK(About(w.Weight(kVolume), 1));
    CHECK(About(w.Value(kSsao, "intensity"), 2));
    CHECK(About(w.Value(kSsao, "radius"), 2));
    CHECK(About(w.Value(kSsao, "directLightingStrength"), 0.6f));
    CHECK_EQ(w.Value<int32_t>(kSsao, "m_MaximumRadiusInPixels"), 128);
    // Grass and stones throw shadows in the sun, twice as long as before.
    CHECK(About(w.Value(kContact, "length"), 0.51f));
    CHECK(About(w.Value(kContact, "thicknessScale"), 0.15f));
    CHECK_EQ(w.Value<int32_t>(kContact, "m_SampleCount"), 12);
    // Whether there are any at all is the menu's business.
    CHECK(!w.Overrides(kContact, "enable"));
    CHECK(!w.Value<bool>(kSsao, "m_FullResolution"));
    w.Option("strength", "2");
    w.game.Ticks(20, 0.1f);
    CHECK(About(w.Value(kSsao, "intensity"), 3));
}

// The numbers count only without a level of the pipeline's own settings. The level
// belongs to the base class, which the fake game does not fill.
TEST(DeepCorners_WithNumbersOfItsOwn) {
    CornerWorld w;
    Fake()->defineClass("UnityEngine.Rendering.HighDefinition", kSsao, (kHd + "VolumeComponentWithQuality").c_str(), -1);
    w.game.Ticks(5, 0.1f);
    w.Param(w.Own(kSsao), "quality", kHd + "ScalableSettingLevelParameter", 1);
    w.game.Ticks(20, 0.1f);
    CHECK_EQ(w.Value<int32_t>(kSsao, "quality"), 3);
}

// It darkens what is dark, and a night is dark everywhere.
TEST(DeepCorners_ANightIsAsTheGameMakesIt) {
    CornerWorld w;
    w.game.frame.night = true;
    w.Sun(-30);
    w.game.Ticks(60, 0.1f);
    CHECK(w.Weight(kVolume) <= 0);
    // Dusk comes slowly, and at the end there is nothing left.
    w.game.frame.night = false;
    w.Sun(40);
    w.game.Ticks(60, 0.1f);
    CHECK(About(w.Weight(kVolume), 1));
    w.Sun(3);
    w.game.Ticks(60, 0.1f);
    CHECK(w.Weight(kVolume) > 0.2f && w.Weight(kVolume) < 0.8f);
    w.game.frame.night = true;
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Weight(kVolume), 0.0f);
}

TEST(DeepCorners_CavesKeepTheirOwn) {
    CornerWorld w;
    w.game.Ticks(60, 0.1f);
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(60, 0.1f);
    CHECK_EQ(w.Weight(kVolume), 0.0f);
}

TEST(DeepCorners_WhatTheMenuSwitchesOffStaysOff) {
    CornerWorld off(1, 0.818f);
    off.game.Field<bool>(off.games, "active") = false;
    off.game.Ticks(60, 0.1f);
    CHECK(off.Runs());
    CHECK(off.OwnVolume(kVolume) == nullptr);
    // LOW is 25 cm small.
    off.game.Field<bool>(off.games, "active") = true;
    off.game.Field<float>(off.game.Field<Obj*>(off.games, "radius"), "m_Value") = 0.25f;
    off.game.Ticks(60, 0.1f);
    CHECK(off.OwnVolume(kVolume) == nullptr);
    // And on again in the middle of the game.
    off.game.Field<float>(off.game.Field<Obj*>(off.games, "radius"), "m_Value") = 1.25f;
    off.game.Ticks(60, 0.1f);
    CHECK(About(off.Weight(kVolume), 1));
}

TEST(DeepCorners_WithoutTheOcclusionOfThePipeline) {
    CornerWorld w(1, 1, {kHd + kSsao + "::m_StepCount"});
    w.game.Ticks(5, 0.1f);
    CHECK(!w.Runs());
}

TEST(DeepCorners_LeavesNothing) {
    CornerWorld w;
    w.LeavesNothing();
    CHECK(w.OwnVolume(kVolume) == nullptr);
}
