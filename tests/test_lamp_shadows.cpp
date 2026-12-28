#include "look_world.h"

using namespace sc_test;

namespace {

constexpr const char* kContact = "ContactShadows";
constexpr const char* kVolume = "sotf-complete small shadows";

struct ShadowWorld : LampWorld {
    explicit ShadowWorld(std::vector<std::string> omit = {}) : LampWorld("lamp_shadows", std::move(omit)) {
        Obj* contact = NewComponent(kContact);
        Param(contact, "length", kRp + "ClampedFloatParameter", 0.255f);
        Param(contact, "thicknessScale", kRp + "ClampedFloatParameter", 0.1f);
        Look({contact});
        game.frame.night = true;
        Preset(sc::Tier::kHigh);
    }
    // Every light has its own setting: here the level of the pipeline, which is off.
    Obj* With(Obj* light) {
        game.Set(DataOf(light), "useContactShadow", game.New(kSetting));
        game.Set(DataOf(light), "shadowNearPlane", 0.1f);
        return light;
    }
    bool Small(Obj* light) {
        const auto* b = reinterpret_cast<const uint8_t*>(game.Get<Obj*>(DataOf(light), "useContactShadow"));
        CHECK_EQ(b[0x18], b[0x19]);
        return b[0x18] != 0;
    }
    bool Shadow(Obj* light) { return game.Get<int32_t>(light, "shadows") != 0; }
    float Dimmer(Obj* light) { return game.Get<float>(DataOf(light), "shadowDimmer"); }
    float Near(Obj* light) { return game.Get<float>(DataOf(light), "shadowNearPlane"); }
};

}  // namespace

TEST(LampShadows_TheNearestLampCastsThem) {
    ShadowWorld w;
    Obj* close = w.With(w.Bulb({3, 2, 0}));
    Obj* other = w.With(w.Bulb({-7, 2, 0}));
    Obj* fire = w.With(w.Campfire({2, 0.3f, 2}));
    w.game.Ticks(5, 0.1f);
    w.game.Ticks(5, 0.1f);
    CHECK(w.Shadow(close));
    CHECK(w.Dimmer(close) < 1.01f);
    w.game.Ticks(30, 0.1f);
    CHECK(About(w.Dimmer(close), 1));
    CHECK(About(w.Near(close), 0.22f));  // not the shadow of its own socket
    CHECK(!w.Shadow(other));
    CHECK(!w.Shadow(fire));  // that one is living_fire's
    CHECK(w.Small(close) && w.Small(other) && w.Small(fire));
    // The player walks over to the other one.
    w.game.frame.cameraPos = {-7, 1.7f, 0};
    w.game.Ticks(40, 0.1f);
    CHECK(!w.Shadow(close) && w.Shadow(other));
    CHECK(About(w.Near(close), 0.1f) && About(w.Dimmer(close), 1));
}

TEST(LampShadows_ByDayThereAreNone) {
    ShadowWorld w;
    Obj* lamp = w.With(w.Bulb({3, 2, 0}));
    w.game.Ticks(40, 0.1f);
    CHECK(w.Shadow(lamp) && w.Small(lamp));
    w.game.frame.night = false;
    w.game.Ticks(40, 0.1f);
    CHECK(!w.Shadow(lamp) && !w.Small(lamp));
    // In a dark house there are.
    w.game.frame.openness = 0.2f;
    w.game.Ticks(40, 0.1f);
    CHECK(w.Shadow(lamp));
}

// The game's ray is made for the sun: 25 cm close to the eye.
TEST(LampShadows_NearALampTheyAreLonger) {
    ShadowWorld w;
    w.game.Ticks(40, 0.1f);
    CHECK(w.OwnVolume(kVolume) == nullptr);  // without a lamp the night is the game's
    Obj* fire = w.With(w.Campfire({4, 1, 0}));
    w.game.Ticks(120, 0.1f);
    CHECK(About(w.Weight(kVolume), 1));
    CHECK(About(w.Value(kContact, "length"), 0.56f));
    CHECK(About(w.Value(kContact, "opacity"), 1));
    CHECK(w.Value<int32_t>(kContact, "m_SampleCount") >= 12);
    CHECK(!w.Overrides(kContact, "enable"));
    w.Place(fire, {13.5f, 1, 0});  // farther away there is less of it
    w.game.Ticks(60, 0.1f);
    CHECK(w.Weight(kVolume) > 0.2f && w.Weight(kVolume) < 0.8f);
    w.game.Set(fire, "enabled", false);
    w.game.Ticks(60, 0.1f);
    CHECK(w.OwnVolume(kVolume) == nullptr);
}

// The openness of a doorway goes up and down with every step.
TEST(LampShadows_InADoorwayTheyDoNotFlicker) {
    ShadowWorld w;
    w.game.frame.night = false;
    w.game.frame.openness = 0.4f;
    Obj* lamp = w.With(w.Bulb({3, 2, 0}));
    w.game.Ticks(40, 0.1f);
    CHECK(w.Small(lamp));
    for (int i = 0; i < 30; ++i) {
        w.game.frame.openness = i % 2 ? 0.48f : 0.56f;
        w.game.Ticks(6, 0.1f);
        CHECK(w.Small(lamp));
    }
    w.game.frame.openness = 0.7f;
    w.game.Ticks(10, 0.1f);
    CHECK(!w.Small(lamp));
    for (int i = 0; i < 30; ++i) {
        w.game.frame.openness = i % 2 ? 0.48f : 0.56f;
        w.game.Ticks(6, 0.1f);
        CHECK(!w.Small(lamp));
    }
    w.game.frame.openness = 0.4f;
    w.game.Ticks(10, 0.1f);
    CHECK(w.Small(lamp));
}

TEST(LampShadows_TheLighterInTheHand) {
    ShadowWorld w;
    Obj* holder = w.LighterHolder();
    w.game.Ticks(20, 0.1f);
    Obj* lighter = w.With(w.LoadLighter(holder, {0, 1.4f, 0.3f}));
    w.game.Ticks(20, 0.1f);
    CHECK(w.Small(lighter));
    CHECK(!w.Shadow(lighter));
    w.game.Set(lighter, "enabled", false);  // put away
    w.game.Ticks(20, 0.1f);
    CHECK(!w.Small(lighter));
}

TEST(LampShadows_ALampOfTheGameWithShadowsKeepsIts) {
    ShadowWorld w;
    Obj* own = w.With(w.Bulb({3, 2, 0}));
    w.game.Set(own, "shadows", int32_t{2});
    Obj* once = w.With(w.Bulb({4, 2, 3}));
    w.game.Set(w.DataOf(once), "shadowUpdateMode", int32_t{1});
    w.game.Ticks(40, 0.1f);
    w.Switch(false);
    w.game.Ticks(1);
    CHECK(w.Shadow(own));
    CHECK(About(w.Near(own), 0.1f));
    CHECK(!w.Shadow(once));
}

TEST(LampShadows_ALampThatIsTornDown) {
    ShadowWorld w;
    Obj* lamp = w.With(w.Bulb({3, 2, 0}));
    w.game.Ticks(40, 0.1f);
    w.game.Kill(sc::unity::GameObjectOf(lamp));
    w.game.Kill(w.DataOf(lamp));
    w.game.Ticks(40, 0.1f);
    CHECK(w.Runs());
}

TEST(LampShadows_LowAndMediumPayNothing) {
    ShadowWorld w;
    CHECK(w.feature.Info().from == sc::Tier::kHigh);
}

TEST(LampShadows_WithoutTheSetting) {
    ShadowWorld w({kHd + "HDAdditionalLightData::get_useContactShadow"});
    w.game.Ticks(5, 0.1f);
    CHECK(!w.Runs());
}

TEST(LampShadows_LeavesNothing) {
    ShadowWorld w;
    Obj* lamp = w.With(w.Bulb({3, 2, 0}));
    Obj* fire = w.With(w.Campfire({2, 0.3f, 2}));
    w.LeavesNothing();
    CHECK(!w.Shadow(lamp) && !w.Small(lamp) && !w.Small(fire));
    CHECK(About(w.Near(lamp), 0.1f) && About(w.Dimmer(lamp), 1));
}
