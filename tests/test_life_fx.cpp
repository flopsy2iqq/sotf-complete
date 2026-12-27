// The helpers the particle features share (src/features/life_fx.h).
#include "../src/features/life_fx.h"

#include "life_world.h"

using namespace sc_test;
using namespace sc;

namespace {
const life::Recipe kRecipe{.look = {.name = "test", .rate = 0}, .growTo = 2, .brake = 0.1f};
}

TEST(LifeFx_ACopyOfTheGamesMaterialWithATextureOfItsOwn) {
    LifeWorld w("rain_splash");
    std::string why;
    REQUIRE(life::Ready(&why));
    life::Emitter emitter;
    CHECK(emitter.Make(kRecipe, 1));
    CHECK_EQ(w.Textures(), 1);
    Obj* renderer = w.game.Component(emitter.System().System(), "UnityEngine.ParticleSystemRenderer");
    Obj* material = unity::SharedMaterial(renderer);
    REQUIRE(material);
    CHECK_EQ(unity::GetFloat(material, unity::PropertyId("_RisAlpha")), 1.0f);
    CHECK_EQ(unity::GetTexture(material, unity::PropertyId("_BaseColorMap")), w.textures[0]);
    CHECK_EQ(unity::RenderQueue(material), 3000);  // small things need the full resolution
    const int made = w.game.Living("UnityEngine.Material");
    CHECK(emitter.Make(kRecipe, 2));  // it is there
    CHECK_EQ(w.game.Living("UnityEngine.Material"), made);
    emitter.Destroy();
    emitter.Destroy();
    CHECK_EQ(w.game.Living("UnityEngine.Material"), made - 1);
    CHECK_EQ(w.Textures(), 0);
}

TEST(LifeFx_AsksAgainWhenTheMaterialIsNotLoadedYet) {
    LifeWorld w("rain_splash");
    std::string why;
    REQUIRE(life::Ready(&why));
    w.game.StaticField<Obj*>("Sons.Weapon.ImpactEffectManager", "_instance") = nullptr;
    life::Emitter emitter;
    CHECK(!emitter.Make(kRecipe, 1));
    w.game.StaticField<Obj*>("Sons.Weapon.ImpactEffectManager", "_instance") = w.manager;
    CHECK(!emitter.Make(kRecipe, 2));  // not on every tick
    CHECK(emitter.Make(kRecipe, 7));
    emitter.Destroy();
}

TEST(LifeFx_PicturesAreOpaqueInsideAndClearAtTheEdge) {
    for (const life::Shape shape :
         {life::Shape::kDot, life::Shape::kPuff, life::Shape::kCrown, life::Shape::kChip}) {
        float most = 0, sum = 0;
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                const float v = life::Draw(shape, (static_cast<float>(x) + 0.5f) / 32 - 1, (static_cast<float>(y) + 0.5f) / 32 - 1);
                CHECK(v >= 0 && v <= 1);
                most = std::max(most, v);
                sum += v;
                if (x == 0 || y == 0 || x == 63 || y == 63) CHECK(v < 0.02f);
            }
        CHECK(most > 0.4f);
        CHECK(sum > 64 * 64 * 0.02f && sum < 64 * 64 * 0.6f);
    }
}

TEST(LifeFx_TheUndersideOfABox) {
    // A log along x, on its side: the second axis is up.
    const life::Box log{{0, 1, 0}, {{2.2f, 0, 0}, {0, 0.2f, 0}, {0, 0, 0.2f}}};
    CHECK_EQ(log.Longest(), 0);
    for (const float u : {-1.0f, 0.0f, 1.0f}) CHECK(std::fabs(log.Below(u, -u).y - 0.8f) < 1e-4f);
    // A pillar upside down.
    const life::Box pillar{{0, 1, 0}, {{0.2f, 0, 0}, {0, 0, 0.2f}, {0, -2, 0}}};
    CHECK(std::fabs(pillar.Below(0.5f, 0.5f).y + 1) < 1e-4f);
}

TEST(LifeFx_NoDustInTheRainAndAlwaysSomeUnderARoof) {
    Frame frame;
    CHECK_EQ(life::Dryness(frame), 1.0f);
    frame.rain = Rain::kHeavy;
    CHECK(life::Dryness(frame) < 0.2f);
    frame.room = Room::kWalls;
    CHECK_EQ(life::Dryness(frame), 1.0f);
}
