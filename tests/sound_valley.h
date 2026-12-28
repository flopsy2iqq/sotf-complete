#pragma once
// Cliffs, trees and shots for the features that listen to loud sounds.
//
//     Valley v;
//     if (!v.Start("valley_echo")) return;
//     v.cliffs = {{{0, 0, 1}, 170}};         // one across the way, 170 m ahead
//     v.Run(1);                              // it has looked around
//     v.Play(kPistol, {0, 0, 1.5f});
#include "../src/features/sound_loud.h"

#include "sound_bench.h"

namespace sc_test {

inline constexpr const char* kPistol = "event:/SotF Events/player sounds/Weapons/PistolTactical/PistoltacticalFire";
inline constexpr const char* kBomb = "event:/combat/bombs/explosion";
inline constexpr const char* kExplosiveArrow =
    "event:/SotF Events/player sounds/Weapons/ArrowsUpgraded/ArrowExplosive_Explosion";
inline constexpr const char* kAxe = "event:/combat/weapons/axe/axe_hits_tree";
inline constexpr const char* kTreeLands = "event:/player/build/tree_ground";

struct Cliff {
    sc::Vec3 towards;  // level, of length 1, from the player to the cliff
    float metres;
    float wide = 50;   // to either side
};

struct Valley : SoundWorld {
    std::vector<Cliff> cliffs;
    int trees = 0;
    int rays = 0;
    bool roof = false;
    std::vector<sc::fmod::Instance> played;

    bool Start(const char* feature, std::initializer_list<const char*> preload = {}) {
        if (!Open()) return false;
        game.ray = [this](sc::Vec3 origin, sc::Vec3 way, float distance, sc::RaycastHit* hit) {
            ++rays;
            if (roof && way.y > 0.99f) {
                if (hit) *hit = {origin + way * 1.5f, {0, -1, 0}, 0, 1.5f, {}, 0};
                return distance > 1.5f;
            }
            bool any = false;
            for (const Cliff& c : cliffs) {
                const float speed = Dot(way, c.towards);
                if (speed < 0.05f) continue;
                const float t = (c.metres - Dot(origin, c.towards)) / speed;
                if (t < 0 || t > distance) continue;
                const sc::Vec3 at = origin + way * t;
                if (std::fabs(at.x * c.towards.z - at.z * c.towards.x) > c.wide) continue;
                distance = t;
                any = true;
                if (hit) *hit = {origin + way * t, c.towards * -1.0f, 0, t, {}, 0};
            }
            return any;
        };
        game.On("UnityEngine.Physics::OverlapSphereNonAlloc", [this](Call& c) {
            const auto out = sc::unity::ArrayItems(c.Arg<Obj*>(2));
            const int32_t n = std::min(trees, static_cast<int32_t>(out.size()));
            for (int32_t i = 0; i < n; ++i) out[static_cast<size_t>(i)] = game.frame.camera;
            c.Return(n);
        });
        for (const char* path : preload) Preload(path);
        game.Only(feature);
        Run(1.2f);
        return true;
    }
    // Starts it and lets one tick of the game go by before FMOD hears of it.
    sc::fmod::Instance Play(const char* path, sc::Vec3 at, float upgrade = 0) {
        const sc::fmod::Instance i = sc::fmod::Find(path).Create();
        REQUIRE(i);
        i.SetPosition(at);
        if (upgrade > 0) i.Set("upgrade", upgrade);
        i.Start();
        i.Release();
        game.Ticks(1, 0.001f);
        bench.Update(1);
        return i;
    }
    // Without what Preload holds.
    int Instances(const char* path) const { return sc::fmod::Find(path).InstanceCount() - 1; }
    void Switch(const char* id, bool on) {
        sc::settings::SetMode(*sc::Feature::Find(id), on ? sc::Mode::kOn : sc::Mode::kOff);
        sc::runner::SettingsChanged();
        game.Ticks(1, 0.001f);
    }
    bool Runs(const char* id) const {
        return sc::runner::StatusOf(*sc::Feature::Find(id)).state == sc::runner::State::kRunning;
    }
};

}  // namespace sc_test
