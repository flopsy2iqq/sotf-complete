#include "light_world.h"

using namespace sc_test;

namespace {

struct ShadowWorld : LightWorld {
    Obj *twilight = nullptr, *night = nullptr;
    ShadowWorld() : LightWorld("soft_shadows") {
        // The game's settings for High.
        Look({Settings(150, 3, 0.1333f, 0.4f)});
        twilight = NewVolume("TwilightShadowSettings", -8, {Settings(180, 2, 0.1f, 0)}, 0);
        night = NewVolume("NightShadowSettings", -9, {Settings(200, 2, 0.1f, 0)}, 0);
        Obj* m = game.StaticField<Obj*>("Sons.PostProcessing.PostProcessingManager", "_instance");
        game.Field<Obj*>(m, "_shadowTwilightVolume") = twilight;
        game.Field<Obj*>(m, "_shadowNightVolume") = night;
        game.frame.tier = sc::Tier::kHigh;
    }
    Obj* Settings(float distance, int32_t cascades, float split0, float split1) {
        Obj* c = NewComponent("HDShadowSettings");
        Param(c, "maxShadowDistance", kRp + "NoInterpMinFloatParameter", distance);
        Param(c, "cascadeShadowSplitCount", kRp + "NoInterpClampedIntParameter", cascades);
        Param(c, "cascadeShadowSplit0", kHd + "CascadePartitionSplitParameter", split0);
        Param(c, "cascadeShadowSplit1", kHd + "CascadePartitionSplitParameter", split1);
        Param(c, "cascadeShadowSplit2", kHd + "CascadePartitionSplitParameter", 0.7f);
        return c;
    }
};

}  // namespace

TEST(SoftShadows_FurtherWithTheSameCloseCascades) {
    ShadowWorld w;
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.Value("HDShadowSettings", "maxShadowDistance"), 225));
    CHECK(About(225 * w.Value("HDShadowSettings", "cascadeShadowSplit0"), 20, 0.1f));
    CHECK(About(225 * w.Value("HDShadowSettings", "cascadeShadowSplit1"), 60, 0.1f));
    CHECK(!w.Overrides("HDShadowSettings", "cascadeShadowSplit2"));  // three cascades have two splits
    CHECK_EQ(w.Weight("sotf-complete shadows"), 1.0f);
}

TEST(SoftShadows_TakeTheSettingsOfTheHour) {
    ShadowWorld w;
    w.game.Field<float>(w.night, "weight") = 1;
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.Value("HDShadowSettings", "maxShadowDistance"), 300));
    CHECK(!w.Overrides("HDShadowSettings", "cascadeShadowSplit1"));
    w.game.Field<float>(w.twilight, "weight") = 0.3f;
    w.game.Ticks(10, 0.1f);
    CHECK(About(w.Value("HDShadowSettings", "maxShadowDistance"), 270));
}

TEST(SoftShadows_NothingOnASlowerComputer) {
    ShadowWorld w;
    w.game.frame.tier = sc::Tier::kMedium;
    w.game.Ticks(10, 0.1f);
    CHECK(w.Runs());
    CHECK_EQ(w.Weight("sotf-complete shadows"), -1.0f);
}

TEST(SoftShadows_NeverBeyondTheGamesFarthest) {
    LightWorld w("soft_shadows");
    Obj* c = w.NewComponent("HDShadowSettings");
    w.Param(c, "maxShadowDistance", kRp + "NoInterpMinFloatParameter", 400.0f);
    w.Look({c});
    w.game.frame.tier = sc::Tier::kHigh;
    w.game.Ticks(10, 0.1f);
    CHECK(w.Runs());
    CHECK_EQ(w.Weight("sotf-complete shadows"), -1.0f);
}

TEST(SoftShadows_LeaveNothingBehind) {
    ShadowWorld w;
    w.LeavesNothing();
}

TEST(SoftShadows_StayOffWithoutTheSettings) {
    LightWorld w("soft_shadows", {"UnityEngine.Rendering.HighDefinition.HDShadowSettings::cascadeShadowSplit0"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
