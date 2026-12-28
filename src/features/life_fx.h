#pragma once
// What the particle features have in common: materials that the game lights and
// exposes correctly, textures drawn by code, and systems that put one particle
// exactly where it is wanted.
//
// The materials are copies of two the game always has loaded, because its table
// of impact effects (Sons.Weapon.ImpactEffectManager) holds their prefabs:
//  - TreeTrunkImpactDustA, the dust of a hit tree: lit, so a particle is as
//    bright as its surroundings by day, at night and in a cave;
//  - EmberBillboard, the sparks of a hit on metal: its colour is not exposed,
//    so it is only for things that really glow.
// Everything that differs between the copies is a number or a texture. The
// keywords stay as they are, because the build only has the shader variants the
// game itself uses. Both write neither depth nor motion vectors, so upscalers
// and frame generation see the scene behind the particle.
#include <string>
#include <vector>

#include "feature.h"
#include "particles.h"

namespace sc::life {

bool Ready(std::string* error);  // for FeatureInfo::needs

// The game's own material of the two, never to be changed: make a copy. nullptr
// while it is not loaded.
Obj* GameMaterial(bool glows);

// Random numbers that need no quality, only no pattern.
class Dice {
public:
    float Next() {  // 0 <= x < 1
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return static_cast<float>(state_ >> 8) * (1.0f / 16777216.0f);
    }
    float In(float a, float b) { return a + (b - a) * Next(); }
    float Around(float half) { return In(-half, half); }
    // A direction in the horizontal plane.
    Vec3 Sideways() {
        const float a = In(0, 6.2831853f);
        return {std::cos(a), 0, std::sin(a)};
    }

private:
    uint32_t state_ = 0x9E3779B9u;
};

enum class Shape {
    kDot,    // round and soft: drops, embers, motes
    kPuff,   // a ragged little cloud
    kWisp,   // torn streaks of a thin mist, longer than high
    kCrown,  // water thrown up by a drop, seen from the side
    kChip,   // a splinter with a hard edge
    kLeaf,   // a small leaf with its stem
    kSeed,   // a seed that hangs from a tuft of fine hairs
    kMoth,   // two pairs of wings, seen from above
};

// How opaque the shape is at x, y, both -1..1, y upwards; for the texture.
float Draw(Shape shape, float x, float y);

struct Recipe {
    particles::Look look;  // material is filled in; rate 0 for a system that is only fed by Put
    Shape shape = Shape::kDot;
    bool glows = false;            // EmberBillboard instead of the lit dust
    Color tint{1, 1, 1, 1};        // times the colour of a particle; above 1 blooms, for glowing ones
    float soft = 0;                // metres in which it melts into a surface behind it
    float nearFrom = 0, nearTo = 0;  // invisible closer to the eye than the first, whole from the second on
    float growFrom = 1, growTo = 1;  // size at birth and at death, times its size
    float brake = 0;               // 0..1: share of its speed a particle loses in 1/30 s
    float speedStretch = 0;        // with look.stretch: metres longer for every m/s
    float largest = 0.2f;          // of the screen's height
    // Something that is to be seen from far away. The game's camera leaves out
    // everything else beyond 150 m, measured to the middle of all the particles of
    // the system: two of them at the ends of the island, and neither is drawn.
    bool landmark = false;
};

struct Particle {
    Vec3 position, velocity;
    float size, lifetime;
    float rotation = 0;  // radians
    Color color{1, 1, 1, 1};  // sRGB, as in a paint program: the engine turns it into light (ToGamma)
};

class Emitter {
public:
    // Makes the system, once. Call it before every use: it returns at once when
    // the system is there. False while the game has no material for it (that is
    // logged, and asked again every few seconds).
    bool Make(const Recipe& recipe, double now);
    // Call it on every tick, also when there is nothing to show. Behind the
    // black screen or the pause menu it makes the system and draws one invisible
    // particle, because the first use of an effect takes up to 0.2 s: the game's
    // materials, the texture, the shader. True when that has just been done.
    bool WarmUp(const Recipe& recipe, const Frame& frame);
    explicit operator bool() const { return static_cast<bool>(system_); }
    void Put(const Particle& particle) const;
    // For things the feature moves by itself: these are all particles of the
    // system from now until the next call. Every frame; velocity and lifetime do
    // not count, and no more than look.maxParticles are shown.
    void Show(const std::vector<Particle>& particles);
    particles::OwnParticles& System() { return system_; }
    void Destroy();

private:
    particles::OwnParticles system_;
    ManagedRef material_, texture_;
    ManagedRef shown_;  // the array for Show
    int32_t most_ = 0;
    double nextTry_ = -1e9;
    bool told_ = false;
};

// The wind as a speed near the ground, m/s: none at frame.wind 0, about 4 in a storm.
Vec3 Wind(const Frame& frame);

// The point lies in a lake, a river or the sea.
bool InWater(Vec3 point);

// An object's mesh as a box: its middle, and the half edges as vectors.
struct Box {
    Vec3 center{};
    Vec3 half[3]{};
    int Longest() const;
    // A point on its underside; u and v -1..1 go along the two sides that are
    // not up.
    Vec3 Below(float u, float v) const;
};
// False when there is no mesh on the object or below it.
bool BoxOf(Obj* of, Box* box);

// How much dust there is to raise: 1 on dry ground or under a roof, near 0 in
// the rain.
float Dryness(const Frame& frame);

// Dust along the underside of something heavy that has just come down, with a
// few chips. Used by hit_dust and log_weight.
class Dust {
public:
    // strength 1 is a full log dropped from the shoulder.
    void Burst(const Box& box, float strength, bool chips, bool stone, const Frame& frame);
    void WarmUp(const Frame& frame);  // as the one of Emitter
    void Destroy();

private:
    Emitter puffs_, chips_;
    Dice dice_;
};

}  // namespace sc::life
