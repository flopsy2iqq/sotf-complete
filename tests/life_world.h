#pragma once
// A fake game for the particle features: it has the two materials they copy,
// flat ground at height 0, textures, and it writes down every particle that a
// feature emits.
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

namespace sc_test {

using sc::Quat;
using sc::Vec3;

struct Emitted {
    Obj* system;
    Vec3 position, velocity;
    float rotation, size, lifetime;
    uint8_t alpha, red;
};

struct LifeWorld {
    FakeGame game;
    const char* id;
    std::vector<Emitted> emitted;
    std::vector<Emitted> warmed;  // invisible ones behind the black screen, for the graphics card only
    std::vector<Obj*> textures;
    Obj* manager = nullptr;
    // Roofs: x and z from..to at a height, 0.1 m thick; sloping by `slope` metres
    // per metre along x (positive: lower towards positive x).
    struct Roof {
        float x0, x1, z0, z1, height, slope;
    };
    std::vector<Roof> roofs;
    bool ground = true;
    int rays = 0;

    explicit LifeWorld(const char* feature, const std::vector<std::string>& omit = {}) : game(omit), id(feature) {
        game.SetParent("UnityEngine.Texture2D", "UnityEngine.Texture");
        for (const char* component : {"UnityEngine.MeshFilter", "UnityEngine.WindZone", "UnityEngine.CapsuleCollider"})
            if (Fake()->findClass(component)) game.SetParent(component, "UnityEngine.Component");
        game.On("UnityEngine.Texture2D::.ctor", [this](Call& c) {
            static char native;
            game.Field<void*>(c.self, "m_CachedPtr") = &native;
            textures.push_back(c.self);
        });
        game.On("UnityEngine.LayerMask::NameToLayer", [](Call& c) {
            const std::string name = sc::Il2CppApi::Get().StringText(c.Arg<Obj*>(0));
            c.Return(name == "Default" ? 0 : name == "BasicTrigger" ? 3 : name == "Prop" ? 21 : name == "BasicCollider" ? 22
                     : name == "Terrain" ? 26 : name == "PickUp" ? 28 : -1);
        });
        // EmitParams as the engine lays it out (0x90 bytes).
        game.On("UnityEngine.ParticleSystem::Emit_Injected", [this](Call& c) {
            const auto* raw = c.Arg<const uint8_t*>(0);
            const auto at = [raw](int offset) {
                float v;
                std::memcpy(&v, raw + offset, 4);
                return v;
            };
            CHECK(raw[0x84] && raw[0x85] && raw[0x87] && raw[0x89] && raw[0x8A] && raw[0x8C]);
            auto& list = game.frame.unseen && raw[0x63] == 0 ? warmed : emitted;
            list.push_back({c.self, {at(0), at(4), at(8)}, {at(0xC), at(0x10), at(0x14)}, at(0x44), at(0x54), at(0x70),
                            raw[0x63], raw[0x60]});
        });
        game.ray = [this](Vec3 from, Vec3 direction, float distance, sc::RaycastHit* hit) {
            ++rays;
            return Ray(from, direction, distance, hit);
        };
        game.EnterWorld();
        if (std::find(omit.begin(), omit.end(), "Sons.Weapon.ImpactEffectManager") == omit.end()) AddImpactEffects();
        game.Only(feature);
    }

    Obj* Array(const std::vector<Obj*>& items) {
        const sc::Il2CppApi& api = sc::Il2CppApi::Get();
        Obj* a = api.NewArray(reinterpret_cast<sc::Il2CppClass*>(Fake()->findClass("UnityEngine.Object")), items.size());
        std::copy(items.begin(), items.end(), reinterpret_cast<Obj**>(api.ArrayData(a)));
        return a;
    }

    void AddImpactEffects() {
        std::vector<Obj*> prefabs;
        for (const char* name : {"SomethingElse", "TreeTrunkImpactDustA", "EmberBillboard"}) {
            Obj* material = game.New("UnityEngine.Material");
            game.Set(material, "name", game.String(name));
            Obj* prefab = game.NewGameObject("prefab", {"UnityEngine.ParticleSystem"});
            game.Set(game.Component(prefab, "UnityEngine.ParticleSystemRenderer"), "sharedMaterial", material);
            prefabs.push_back(prefab);
        }
        Obj* kind = game.New("Sons.Weapon.ImpactEffectManager.ParticleTypeDefinition");
        game.Field<Obj*>(kind, "_prefabs") = Array(prefabs);
        Obj* go = game.NewGameObject("ImpactEffectManager", {"Sons.Weapon.ImpactEffectManager"});
        manager = game.Component(go, "Sons.Weapon.ImpactEffectManager");
        game.Field<Obj*>(manager, "_particleTypeDefinitions") = Array({kind});
        game.StaticField<Obj*>("Sons.Weapon.ImpactEffectManager", "_instance") = manager;
    }

    bool Ray(Vec3 from, Vec3 direction, float distance, sc::RaycastHit* hit) const {
        if (std::fabs(direction.y) < 0.99f) return false;
        const float sign = direction.y > 0 ? 1.0f : -1.0f;
        float best = distance;
        bool found = false;
        const auto take = [&](float height, Vec3 normal) {
            const float d = (height - from.y) * sign;
            if (d < 0 || d > best) return;
            best = d;
            found = true;
            hit->point = {from.x, height, from.z};
            hit->normal = normal;
            hit->distance = d;
        };
        if (ground && sign < 0) take(0, {0, 1, 0});
        for (const Roof& r : roofs) {
            if (from.x < r.x0 || from.x > r.x1 || from.z < r.z0 || from.z > r.z1) continue;
            const float under = r.height - r.slope * (from.x - r.x0);
            const float length = std::sqrt(1 + r.slope * r.slope);
            const Vec3 normal{r.slope / length, 1 / length, 0};
            if (sign > 0) take(under, normal * -1.0f);
            else take(under + 0.1f, normal);
        }
        return found;
    }

    sc::Feature& Feature() { return *sc::Feature::Find(id); }
    sc::runner::Status Status() { return sc::runner::StatusOf(Feature()); }
    void Switch(bool on) {
        sc::settings::SetMode(Feature(), on ? sc::Mode::kOn : sc::Mode::kOff);
        sc::runner::SettingsChanged();
        game.Ticks(1);
    }
    int Textures() const {
        int living = 0;
        for (Obj* t : textures) living += game.Alive(t);
        return living;
    }

    // Ten times on and off again, with `work` in between: nothing may be left.
    void CheckLeavesNothing(const std::function<void()>& work) {
        Switch(false);
        const int handles = Fake()->handles();
        const int objects = game.Living("UnityEngine.GameObject"), materials = game.Living("UnityEngine.Material");
        for (int i = 0; i < 10; ++i) {
            Switch(true);
            work();
            CHECK(Status().state == sc::runner::State::kRunning);
            Switch(false);
        }
        CHECK(!emitted.empty() || game.Living("UnityEngine.ParticleSystem") > 0);
        CHECK_EQ(Fake()->handles(), handles);
        CHECK_EQ(game.Living("UnityEngine.GameObject"), objects);
        CHECK_EQ(game.Living("UnityEngine.Material"), materials);
        CHECK_EQ(Textures(), 0);
    }
};

}  // namespace sc_test
