#include "light_world.h"

using namespace sc_test;

namespace {

struct GradeWorld : LightWorld {
    explicit GradeWorld(std::vector<std::string> omit = {}) : LightWorld("color_grade", std::move(omit)) {
        Obj* colors = NewComponent("ColorAdjustments");
        Param(colors, "contrast", kRp + "ClampedFloatParameter", -30.0f);
        Param(colors, "saturation", kRp + "ClampedFloatParameter", -5.0f);
        Look({}, {colors});
    }
    float Contrast() { return Value("ColorAdjustments", "contrast"); }
    float Saturation() { return Value("ColorAdjustments", "saturation"); }
    sc::Color Highlights() { return Value<sc::Color>("SplitToning", "highlights"); }
};

}  // namespace

TEST(ColorGrade_StepsOnTopOfTheGamesGrade) {
    GradeWorld w;
    w.game.Ticks(50, 0.1f);
    CHECK(About(w.Contrast(), -24));
    CHECK(About(w.Saturation(), 0));
    CHECK_EQ(w.Weight("sotf-complete colours"), 1.0f);
}

TEST(ColorGrade_LowSunIsWarmAndNightIsNot) {
    GradeWorld w;
    w.Sun(3);
    w.game.Ticks(50, 0.1f);
    CHECK(w.Highlights().r > 0.53f && w.Highlights().b < 0.47f);
    w.game.frame.night = true;
    w.game.Ticks(300, 0.1f);
    CHECK(w.Highlights().r < 0.5f && w.Highlights().b > 0.5f);
}

TEST(ColorGrade_NoTintIsStrong) {
    GradeWorld w;
    w.Option("strength", "2");
    for (const float height : {1.0f, 10.0f, 60.0f}) {
        w.Sun(height);
        w.game.Ticks(300, 0.1f);
        const sc::Color c = w.Highlights();
        for (const float v : {c.r, c.g, c.b}) CHECK(v > 0.4f && v < 0.6f);
    }
}

TEST(ColorGrade_AnotherGradeOfTheMenuStaysAsItIs) {
    GradeWorld w;
    w.game.Ticks(50, 0.1f);
    w.Grade("FilmNoir");
    w.game.Ticks(50, 0.1f);
    CHECK_EQ(w.Weight("sotf-complete colours"), 0.0f);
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

TEST(ColorGrade_WithoutTheGamesVolumesItWaits) {
    LightWorld w("color_grade");
    w.game.Ticks(50, 0.1f);
    CHECK(w.Runs());
    CHECK_EQ(w.Weight("sotf-complete colours"), -1.0f);
}

TEST(ColorGrade_StaysOffWithoutSplitToning) {
    GradeWorld w({"UnityEngine.Rendering.HighDefinition.SplitToning"});
    w.game.Ticks(5, 0.1f);
    CHECK(w.State() == sc::runner::State::kUnavailable);
}
