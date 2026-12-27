#pragma once
// The numbers behind the speed features, without the game, for the tests.
//
// The rule for the quality presets: low must be faster than the game without
// the mod, also at the cost of looks; medium must not lose anything a player
// sees; high and ultra take only what cannot be seen.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "frame.h"

namespace sc::speed {

// ---- foliage

enum class PlantLevel { kGame, kLess, kLow, kMinimum };

// LodSettingsTypeEnum of the game.
constexpr int32_t kTrees = 0, kBush = 1, kSmallTree = 2, kPlant = 4, kSmallBush = 8, kSmallRocks = 9;

inline bool IsPlant(int32_t type) {
    return type == kTrees || type == kBush || type == kSmallTree || type == kPlant || type == kSmallBush;
}

inline const char* PlantLevelName(PlantLevel level) {
    constexpr const char* kNames[] = {"game", "less", "low", "minimum"};
    return kNames[static_cast<int>(level)];
}

struct PlantFactors {
    float tree;    // metres to which a tree is a model; the game: 70 to 95
    float plants;  // of the game's distance
    float grass;   // of the game's distance and density
};
inline PlantFactors FactorsOf(PlantLevel level) {
    switch (level) {
        case PlantLevel::kLess: return {45, 2.0f / 3, 2.0f / 3};
        case PlantLevel::kLow: return {30, 0.5f, 0.5f};
        case PlantLevel::kMinimum: return {20, 0.25f, 0};
        default: return {0, 1, 1};
    }
}

constexpr float kNearestPlant = 5;  // metres: a bush within reach is always there

// How far one step of detail reaches, in metres. step 0 is the full model, 1
// and 2 are simpler ones. Everything that is no plant keeps its distance, and
// so does the full model of a tree, which is what the player chops.
inline float PlantRange(int32_t type, int step, float game, PlantLevel level) {
    if (level == PlantLevel::kGame || !IsPlant(type)) return game;
    if (type == kTrees) return step == 0 ? game : std::min(game, FactorsOf(level).tree);
    return std::min(game, std::max(game * FactorsOf(level).plants, kNearestPlant));
}

// The arguments of GrassManager.RefreshGrassRenderingSettings in its order:
// density, distance, fade length, cache distance, then the start and length of
// four more fades. The cache is how far cells are kept in memory: not touched.
using GrassValues = std::array<float, 12>;
inline GrassValues ThinGrass(const GrassValues& game, PlantLevel level) {
    const float part = FactorsOf(level).grass;
    if (part <= 0) return game;
    GrassValues v = game;
    for (size_t i = 0; i < v.size(); ++i)
        if (i != 3) v[i] *= part;
    return v;
}

// ---- far_plants

// Trees and small trees leave a flat picture behind that is drawn to the
// horizon, and large rocks a simple model. These leave nothing: they appear out
// of thin air, a bush 30 m in front of the player.
inline bool Vanishes(int32_t type) {
    return type == kBush || type == kPlant || type == kSmallBush || type == kSmallRocks;
}

// Only the last and simplest step reaches further.
inline float FarReach(int32_t type, int step, float game, float times) {
    return step == 2 && Vanishes(type) ? game * times : game;
}

// Where it begins to dissolve, in metres before its end: where it did in the
// game. So it is as solid as ever as far as it was, and all that is added is
// a slow fade. game: 5 m before the end.
inline float FarFade(int32_t type, float gameReach, float reach, float game) {
    return Vanishes(type) ? game - (reach - gameReach) : game;
}

// ---- shadow_cache

// Every how many frames a part of the sun's shadow is drawn, from the nearest
// part to the farthest, and on which of these frames. 0: on every frame.
struct ShadowRates {
    std::array<int32_t, 4> rate{};
    std::array<int32_t, 4> offset{};
};
// The game does this itself with four parts (Ultra by day): the last two take
// turns. cascades: 2..4.
inline ShadowRates ShadowRatesFor(Tier tier, int32_t cascades) {
    if (tier == Tier::kLow) {
        // The offsets are chosen so that no two far parts fall on one frame.
        if (cascades == 2) return {{0, 3, 0, 0}, {0, 0, 0, 0}};
        if (cascades == 3) return {{0, 2, 4, 0}, {0, 0, 1, 0}};
        return {{0, 2, 4, 4}, {0, 0, 1, 3}};
    }
    if (cascades == 2) return {{0, 2, 0, 0}, {0, 0, 0, 0}};
    if (cascades == 3) return {{0, 0, 2, 0}, {0, 0, 0, 0}};
    return {{0, 0, 2, 2}, {0, 0, 0, 1}};
}

// Of the distance to which things that are neither trees nor terrain cast a
// shadow, on low.
constexpr float kLowShadowReach = 0.6f;

// ---- light_culling

struct LightReach {
    float light, shadow, volumetric;  // metres from the camera
};
// How far away a lamp still counts, from how far it shines. At the light
// distance the lit patch is a few pixels wide; shadows inside of it cannot be
// told apart much earlier.
inline LightReach LightReachFor(Tier tier, float range) {
    const auto reach = [range](float times, float atLeast) { return std::max(range * times, atLeast); };
    switch (tier) {
        case Tier::kLow: return {reach(12, 60), reach(3, 15), reach(5, 25)};
        case Tier::kMedium: return {reach(20, 100), reach(6, 30), reach(10, 50)};
        default: return {reach(30, 150), reach(8, 40), reach(14, 70)};
    }
}

// ---- gc_smooth

// What a frame may spend on cleaning up memory, in ms: the same share of every
// second at any frame rate. The game allows 3 ms.
inline float GcSliceMs(float frameMs) { return std::clamp(frameMs * 0.06f, 0.75f, 2.0f); }

// ---- low_vram

// Decides how much memory streamed textures may take, in MB, from what the
// whole game uses and what the system allows it to.
class TextureBudget {
public:
    static constexpr float kFull = 0.94f;    // of the allowance: textures give way
    static constexpr float kRoom = 0.80f;    // below it they get something back
    static constexpr float kFloor = 0.55f;   // of what the game asked for; less is a blur
    static constexpr float kStep = 0.12f;
    static constexpr double kHurry = 3, kPatience = 20;  // seconds between steps down and up

    // Returns the limit, or 0 while there is no need for one.
    // wanted: the budget the game would use.
    float Update(double now, float usedMb, float allowedMb, float wantedMb) {
        if (allowedMb <= 0 || wantedMb <= 0) return limit_;
        const float full = usedMb / allowedMb;
        if (full >= kRoom) roomSince_ = now;
        if (limit_ == 0) {
            wanted_ = wantedMb;
            if (full < kFull) return 0;
            limit_ = wanted_;
            changed_ = now - kHurry;
        }
        if (full >= kFull && now - changed_ >= kHurry) {
            limit_ = std::max(limit_ - wanted_ * kStep, wanted_ * kFloor);
            changed_ = now;
        } else if (now - roomSince_ >= kPatience && now - changed_ >= kPatience) {
            limit_ += wanted_ * kStep;
            changed_ = now;
            if (limit_ >= wanted_) limit_ = 0;
        }
        return limit_;
    }
    float Limit() const { return limit_; }

private:
    float limit_ = 0, wanted_ = 0;
    double changed_ = 0, roomSince_ = 0;
};

}  // namespace sc::speed
