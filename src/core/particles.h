#pragma once
// Particle systems of the mod's own.
//
// The build of the game left out most of the C# setters of Unity's particle
// modules, but the engine still has them; particles.cpp calls those directly.
#include <string>

#include "unity.h"

namespace sc::particles {

bool Ready(std::string* error);  // for FeatureInfo::needs

// Everything a system is made with. min == max gives a constant.
struct Look {
    const char* name = "sotf-complete particles";
    Obj* material = nullptr;   // needed: take one the game renders particles with (docs/DEVELOPING.md)
    int32_t maxParticles = 300;
    float rate = 30;           // per second
    float lifetimeMin = 4, lifetimeMax = 6;
    float speedMin = 0, speedMax = 0.1f;  // along the shape's normals
    float sizeMin = 0.02f, sizeMax = 0.04f;
    Color colorMin{1, 1, 1, 1}, colorMax{1, 1, 1, 1};
    float gravity = 0;         // 1 falls like a stone, below 0 rises
    Vec3 box{8, 4, 8};         // they appear anywhere in this box around the transform
    float turbulence = 0, turbulenceScale = 0.5f;  // strength in m/s and frequency of the noise
    float fade = 0.2f;         // share of the life spent fading in, and again fading out
    float fadeOut = -1;        // when fading out takes another share; below 0: the same
    bool worldSpace = true;    // stay where they are when the transform moves
    float stretch = 0;         // above 0: streaks this many times their size, along the movement
};

class OwnParticles {
public:
    bool Create(const Look& look, Obj* parentTransform = nullptr);
    explicit operator bool() const { return static_cast<bool>(object_); }
    Obj* Transform() const { return object_.Transform(); }
    Obj* System() const { return object_ ? system_.Get() : nullptr; }
    void SetRate(float perSecond);
    void SetBox(Vec3 size);
    void SetColor(Color min, Color max);
    void Emit(int32_t count);
    void Play();
    void Stop();   // the living ones finish
    void Clear();
    int32_t Alive() const;
    void Destroy();

private:
    unity::OwnObject object_;
    ManagedRef system_;
};

// Materials the game's own particle systems use, by name; for finding one that
// fits. Allocates and is slow.
std::vector<std::string> MaterialNames();
// The material of the first loaded particle renderer whose name contains text.
Obj* FindMaterial(const char* text);

}  // namespace sc::particles
