// The numbers of the speed features (src/features/speed_rules.h), without a game.
#include "../src/features/speed_rules.h"

#include "test_framework.h"

using namespace sc;
using namespace sc::speed;

static bool Near(float a, float b) { return std::fabs(a - b) <= 0.01f * (1 + std::fabs(b)); }

TEST(SpeedRules_PlantsAreOnlyEverCut) {
    for (const PlantLevel level : {PlantLevel::kLess, PlantLevel::kLow, PlantLevel::kMinimum}) {
        for (const int32_t type : {kTrees, kBush, kSmallTree, kPlant, kSmallBush, 3, 5, 9})
            for (int step = 0; step < 3; ++step)
                for (const float game : {0.0f, 2.0f, 8.0f, 30.0f, 95.0f})
                    CHECK(PlantRange(type, step, game, level) <= game);
        CHECK_EQ(PlantRange(kTrees, 0, 15, level), 15.0f);  // the tree one chops
        CHECK_EQ(PlantRange(kPlant, 1, 4, level), 4.0f);    // within reach
        CHECK_EQ(PlantRange(5, 1, 50, level), 50.0f);       // no plant
    }
    CHECK_EQ(PlantRange(kTrees, 2, 75, PlantLevel::kLow), 30.0f);
    CHECK_EQ(PlantRange(kBush, 2, 20, PlantLevel::kLow), 10.0f);
    CHECK_EQ(PlantRange(kBush, 2, 20, PlantLevel::kGame), 20.0f);
}

TEST(SpeedRules_OnlyLowThinsPlantsByItself) {
    CHECK(PlantLevelFor(0, Tier::kHigh) == PlantLevel::kGame);
    CHECK(PlantLevelFor(0, Tier::kMedium) == PlantLevel::kGame);
    CHECK(PlantLevelFor(0, Tier::kLow) == PlantLevel::kLow);
    CHECK(PlantLevelFor(4, Tier::kHigh) == PlantLevel::kMinimum);
}

TEST(SpeedRules_TheNearestShadowIsAlwaysDrawnAndFarOnesTakeTurns) {
    for (const Tier tier : {Tier::kLow, Tier::kMedium, Tier::kHigh}) {
        for (int32_t cascades = 2; cascades <= 4; ++cascades) {
            const ShadowRates r = ShadowRatesFor(tier, cascades);
            CHECK_EQ(r.rate[0], 0);
            CHECK(r.rate[static_cast<size_t>(cascades - 1)] >= 2);
            // No two slow parts on the same frame, as the game counts them.
            for (int frame = 0; frame < 24; ++frame) {
                int slow = 0;
                for (size_t i = 0; i < 4; ++i)
                    if (r.rate[i] > 0 && (r.offset[i] + frame) % r.rate[i] == 0) ++slow;
                CHECK(slow <= 1);
            }
        }
    }
}

TEST(SpeedRules_LampsReachFurtherWithMoreQuality) {
    for (const float range : {0.5f, 5.0f, 12.0f, 60.0f}) {
        const LightReach low = LightReachFor(Tier::kLow, range), medium = LightReachFor(Tier::kMedium, range),
                         high = LightReachFor(Tier::kHigh, range);
        CHECK(low.light < medium.light && medium.light < high.light);
        CHECK(low.shadow < medium.shadow && medium.shadow < high.shadow);
        CHECK(low.shadow < low.light && medium.volumetric < medium.light);
        CHECK(low.light > range);  // never dark while it still lights the player
        CHECK(low.shadow > range);
    }
}

TEST(SpeedRules_TheCleanUpGetsTheSameShareOfEverySecond) {
    CHECK(Near(GcSliceMs(16.7f), 1.0f));
    CHECK(Near(GcSliceMs(25), 1.5f));
    CHECK_EQ(GcSliceMs(5), 0.75f);
    CHECK_EQ(GcSliceMs(100), 2.0f);
}

TEST(SpeedRules_TexturesGiveWayOnlyWhenTheCardIsFull) {
    TextureBudget b;
    for (double t = 0; t < 60; ++t) CHECK_EQ(b.Update(t, 2400, 3370, 1500), 0.0f);
    float limit = b.Update(60, 3300, 3370, 1500);  // 98 %
    CHECK(limit > 0 && limit < 1500);
    const float first = limit;
    CHECK_EQ(b.Update(61, 3300, 3370, 1500), first);  // not at once again
    for (double t = 62; t < 120; ++t) limit = b.Update(t, 3300, 3370, 1500);
    CHECK(Near(limit, 1500 * TextureBudget::kFloor));  // and never to a blur
    // In between nothing moves.
    for (double t = 120; t < 200; ++t) CHECK_EQ(b.Update(t, 2900, 3370, 1500), limit);
    // Room again: back in steps, and then no limit at all.
    CHECK_EQ(b.Update(200, 2000, 3370, 1500), limit);
    double t = 201;
    for (; t < 600 && b.Limit() > 0; ++t) b.Update(t, 2000, 3370, 1500);
    CHECK_EQ(b.Limit(), 0.0f);
    CHECK(t > 200 + 2 * TextureBudget::kPatience);
}
