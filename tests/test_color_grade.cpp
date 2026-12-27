#include "light_world.h"

using namespace sc_test;

namespace {

struct GradeWorld : LightWorld {
    // The game's base look, and what it has by day.
    GradeWorld() : LightWorld("color_grade") { Look({Colors(30, -8), Tones(-0.4f)}); }
    Obj* Colors(float contrast, float saturation) {
        Obj* c = NewComponent("ColorAdjustments");
        Param(c, "contrast", kRp + "ClampedFloatParameter", contrast);
        Param(c, "saturation", kRp + "ClampedFloatParameter", saturation);
        return c;
    }
    Obj* Tones(float shadows) {
        Obj* c = NewComponent("ShadowsMidtonesHighlights");
        Param(c, "shadows", kRp + "Vector4Parameter", sc::Vec4{1, 0.95f, 0.91f, shadows});
        return c;
    }
    float Contrast() { return Value("ColorAdjustments", "contrast"); }
    float Saturation() { return Value("ColorAdjustments", "saturation"); }
    float Shade() { return Value<sc::Vec4>("ShadowsMidtonesHighlights", "shadows").w; }
    sc::Color Highlights() { return Value<sc::Color>("SplitToning", "highlights"); }
};

}  // namespace

TEST(ColorGrade_WorksWithTheNormalSettings) {
    GradeWorld w;  // no grade of the menu
    w.game.Ticks(50, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete colours"), 1.0f);
    CHECK(About(w.Contrast(), 38));
    CHECK(About(w.Saturation(), -1));
    CHECK(w.Shade() > -0.37f && w.Shade() < -0.33f);
    CHECK(About(w.Value<sc::Vec4>("ShadowsMidtonesHighlights", "shadows").y, 0.95f));  // the game's tint stays
}

TEST(ColorGrade_FollowsTheGamesVolumesOfTheHour) {
    GradeWorld w;
    Obj* dusk = w.NewVolume("SunDownToOffBalancePostEffects", -9, {w.Colors(10, -5)}, 0);
    w.game.Ticks(50, 0.1f);
    CHECK(About(w.Contrast(), 38));
    w.game.Field<float>(dusk, "weight") = 0.5f;
    w.game.Ticks(20, 0.1f);
    CHECK(About(w.Contrast(), 28));
}

// A night is as dark as the game makes it: that is what makes it one.
TEST(ColorGrade_NightsAreTheGamesAlsoInTheRain) {
    GradeWorld w;
    w.game.frame.night = true;
    for (const sc::Rain rain : {sc::Rain::kNone, sc::Rain::kHeavy}) {
        w.game.frame.rain = rain;
        w.game.Ticks(300, 0.1f);
        CHECK(About(w.Contrast(), 30));
        CHECK(About(w.Saturation(), -8));
        CHECK(About(w.Shade(), -0.4f, 0.001f));
        CHECK(About(w.Highlights().r, 0.5f, 0.001f) && About(w.Highlights().b, 0.5f, 0.001f));
    }
}

TEST(ColorGrade_LowSunIsWarmAndNightIsNot) {
    GradeWorld w;
    w.Sun(3);
    w.game.Ticks(50, 0.1f);
    CHECK(w.Highlights().r > 0.53f && w.Highlights().b < 0.47f);
    w.game.frame.night = true;
    w.game.Ticks(300, 0.1f);
    CHECK(w.Highlights().r < 0.501f && w.Highlights().b > 0.499f);
}

TEST(ColorGrade_NoTintIsStrong) {
    GradeWorld w;
    w.Option("strength", "2");
    for (const float height : {1.0f, 10.0f, 60.0f}) {
        w.Sun(height);
        w.game.Ticks(300, 0.1f);
        const sc::Color c = w.Highlights();
        for (const float v : {c.r, c.g, c.b}) CHECK(v > 0.4f && v < 0.6f);
        CHECK(w.Shade() <= 0);
    }
}

TEST(ColorGrade_AGradeOfTheMenuMovesHalfAsFar) {
    GradeWorld w;
    w.Grade({w.Colors(-30, -8), w.Tones(-0.3f)});
    w.game.Ticks(50, 0.1f);
    CHECK(About(w.Contrast(), -26));
    CHECK(About(w.Saturation(), -4.5f));
}

TEST(ColorGrade_BlackAndWhiteStaysBlackAndWhite) {
    GradeWorld w;
    w.Sun(3);
    w.Grade({w.Colors(100, -100)});
    w.game.Ticks(50, 0.1f);
    CHECK(About(w.Saturation(), -100));
    CHECK(About(w.Contrast(), 100));
    CHECK(!w.Overrides("SplitToning", "highlights"));
}

TEST(ColorGrade_AGradeThatBendsColoursKeepsThem) {
    GradeWorld w;
    w.Grade({w.Colors(0, 12), w.NewComponent("ColorCurves")});
    w.game.Ticks(50, 0.1f);
    CHECK(About(w.Saturation(), 12));
    CHECK(!w.Overrides("SplitToning", "shadows"));
    CHECK(About(w.Contrast(), 4));
}

TEST(ColorGrade_NotInACave) {
    GradeWorld w;
    w.game.frame.inCave = true;
    w.game.frame.inOutsideWorld = false;
    w.game.Ticks(50, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete colours"), -1.0f);
}

TEST(ColorGrade_LeavesNothingBehind) {
    GradeWorld w;
    w.LeavesNothing();
}

TEST(ColorGrade_SurvivesTheLossOfTheGamesVolumes) {
    GradeWorld w;
    Obj* dusk = w.NewVolume("SunDownToOffBalancePostEffects", -9, {w.Colors(10, -5)});
    w.game.Ticks(50, 0.1f);
    w.game.Kill(sc::unity::GameObjectOf(dusk));
    w.game.Kill(sc::unity::GameObjectOf(w.base));
    w.game.Ticks(400, 0.1f);
    CHECK(w.Runs());
}

TEST(ColorGrade_StaysOffWithoutSplitToning) {
    LightWorld w("color_grade", {"UnityEngine.Rendering.HighDefinition.SplitToning"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
