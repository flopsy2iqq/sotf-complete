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
         {life::Shape::kDot, life::Shape::kPuff, life::Shape::kWisp, life::Shape::kCrown, life::Shape::kChip, life::Shape::kLeaf,
          life::Shape::kSeed, life::Shape::kMoth}) {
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

// The puff is a ball, and one alone looks like cotton. The wisp must not: it is
// torn in its middle and no brighter there than around it.
TEST(LifeFx_AWispIsNoBall) {
    const auto mean = [](life::Shape shape, float from, float to, float* thin) {
        float sum = 0, clear = 0, n = 0;
        for (int row = 0; row < 128; ++row)
            for (int column = 0; column < 128; ++column) {
                const float x = (static_cast<float>(column) + 0.5f) / 64 - 1, y = (static_cast<float>(row) + 0.5f) / 64 - 1;
                const float r = std::hypot(x, y);
                if (r < from || r >= to) continue;
                const float v = life::Draw(shape, x, y);
                sum += v;
                clear += v < 0.12f;
                ++n;
            }
        *thin = clear / n;
        return sum / n;
    };
    float thin = 0, unused = 0;
    CHECK(mean(life::Shape::kPuff, 0, 0.3f, &thin) > 1.25f * mean(life::Shape::kPuff, 0.3f, 0.6f, &unused));
    CHECK(thin < 0.02f);
    CHECK(mean(life::Shape::kWisp, 0, 0.3f, &unused) < 1.1f * mean(life::Shape::kWisp, 0.3f, 0.6f, &unused));
    mean(life::Shape::kWisp, 0, 0.5f, &thin);
    CHECK(thin > 0.25f);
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

TEST(LifeFx_TheGamesEffectsAreWalkedOnce) {
    LifeWorld w("rain_splash");
    std::string why;
    REQUIRE(life::Ready(&why));
    const char* const walk = "UnityEngine.GameObject::GetComponentsInChildren";
    const int before = w.game.Calls(walk);
    life::Recipe sparks = kRecipe;
    sparks.glows = true;
    life::Emitter lit, glowing, another;
    CHECK(lit.Make(kRecipe, 1) && glowing.Make(sparks, 1) && another.Make(kRecipe, 1));
    CHECK(w.game.Calls(walk) - before <= 3);  // there are three prefabs
    // Another world has other prefabs.
    Obj* old = w.manager;
    w.AddImpactEffects();
    w.game.Kill(old);
    lit.Destroy();
    CHECK(lit.Make(kRecipe, 2));
    CHECK(w.game.Calls(walk) - before <= 6);
    for (life::Emitter* emitter : {&lit, &glowing, &another}) emitter->Destroy();
}

// The first use of an effect costs up to 0.2 s: the walk through the prefabs,
// the material, the texture, and the shader when the first particle is drawn.
TEST(LifeFx_TheFirstUseOfEveryEffectIsBehindTheBlackScreen) {
    const std::pair<const char*, int> features[] = {{"rain_splash", 1}, {"fire_embers", 1}, {"roof_drips", 2},
                                                    {"breath_cold", 1}, {"dust_motes", 1},  {"hit_dust", 2},
                                                    {"log_weight", 2},
                                                    {"rain_steam", 1},  {"season_air", 2},  {"fire_smoke", 1},
                                                    {"moths", 1}};
    for (const auto& [id, systems] : features) {
        LifeWorld w(id);
        // It rains nowhere, nothing burns and nothing falls.
        w.game.Ticks(10, 0.1f);
        REQUIRE(w.game.frame.unseen);
        CHECK_EQ(w.game.Living("UnityEngine.ParticleSystem") - 3, systems);  // three are the game's prefabs
        CHECK_EQ(static_cast<int>(w.warmed.size()), systems);
        for (const Emitted& e : w.warmed) {
            const Vec3 away = e.position - w.game.frame.cameraPos;  // only what is in the picture is drawn
            CHECK(Dot(away, w.game.frame.cameraForward) > 0.99f * Length(away) && Length(away) > 0.5f);
        }
        const int made = w.game.Living("UnityEngine.Material");
        w.game.Ticks(20, 0.1f);
        CHECK(!w.game.frame.unseen);
        CHECK_EQ(w.game.Living("UnityEngine.Material"), made);
        CHECK(w.emitted.empty());
        w.Switch(false);
        CHECK_EQ(w.game.Living("UnityEngine.ParticleSystem"), 3);
    }
}

TEST(LifeFx_NothingIsWarmedUpDuringPlay) {
    LifeWorld w("rain_splash");
    w.Switch(false);
    w.game.Ticks(30, 0.1f);
    REQUIRE(!w.game.frame.unseen);
    w.Switch(true);
    w.game.Ticks(5, 0.1f);
    CHECK_EQ(w.game.Living("UnityEngine.ParticleSystem"), 3);
}

// Where the player switches the mod on: two systems, and not in one frame.
TEST(LifeFx_InThePauseMenuTheyAreWarmedUpOneAfterTheOther) {
    LifeWorld w("roof_drips");
    w.Switch(false);
    w.game.Ticks(30, 0.1f);
    w.Switch(true);
    w.game.frame.paused = true;
    w.game.Ticks(1, 0.02f);
    CHECK_EQ(w.game.Living("UnityEngine.ParticleSystem") - 3, 1);
    w.game.Ticks(2, 0.02f);
    CHECK_EQ(w.game.Living("UnityEngine.ParticleSystem") - 3, 1);
    w.game.Ticks(8, 0.02f);
    CHECK_EQ(w.game.Living("UnityEngine.ParticleSystem") - 3, 2);
}
