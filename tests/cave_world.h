#pragma once
// A cave for tests: a tunnel along z, 6 m wide and 4.5 m high, with a mouth at one
// end and, when asked for, a lake in it. The eye of the player is in its middle.
#include "life_world.h"

namespace sc_test {

struct CaveWorld : LifeWorld {
    float half = 3, high = 4.5f, long_ = 60;  // metres; the ceiling is over the floor at y = 0
    bool open = false;                        // no ceiling: the sky
    float water = -1;                         // the height of a lake on the floor; below 0: none
    std::vector<Obj*> entrances;

    explicit CaveWorld(const char* feature, const std::vector<std::string>& omit = {}) : LifeWorld(feature, omit) {
        game.frame.tier = sc::Tier::kHigh;
        game.frame.inCave = true;
        game.frame.inOutsideWorld = false;
        game.frame.openness = 0;
        game.ray = [this](Vec3 from, Vec3 way, float distance, sc::RaycastHit* hit) {
            ++rays;
            return Tunnel(from, way, distance, hit);
        };
        game.On("Sons.Physics.WaterUtilities::IsPointInWaterZone",
                [this](Call& c) { c.Return(c.Arg<Vec3>(0).y < water); });
        game.On("Sons.Physics.WaterUtilities::CastForWaterHeight", [this](Call& c) {
            const Vec3 at = c.Arg<Vec3>(0);
            c.Return(std::max(at.y, water));
        });
        Area(2);
    }
    // Sons.Areas.AreaMask: 2 is cave A, 32 a bunker.
    void Area(int32_t mask) { game.StaticField<int32_t>("Sons.Areas.CaveEntranceManager", "_currentAreaLocal") = mask; }
    void Outside() {
        Area(0);
        game.frame.inCave = false;
        game.frame.inOutsideWorld = true;
    }
    void Mouth(Vec3 at) {
        Obj* go = game.NewGameObject("CaveEntrance", {"Sons.Areas.CaveEntrance"});
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", at);
        entrances.push_back(game.Component(go, "Sons.Areas.CaveEntrance"));
        Obj* system = game.Component(game.NewGameObject("Cave", {"Sons.Areas.CaveSystem"}), "Sons.Areas.CaveSystem");
        game.Field<Obj*>(system, "_entrances") = game.List(entrances);
        game.StaticField<Obj*>("Sons.Areas.CaveEntranceManager", "_caveSystems") = game.List({system});
    }

    bool Tunnel(Vec3 from, Vec3 way, float distance, sc::RaycastHit* hit) const {
        float best = distance;
        bool found = false;
        const auto plane = [&](float at, float origin, float along, Vec3 normal) {
            if (std::fabs(along) < 1e-5f) return;
            const float d = (at - origin) / along;
            if (d <= 0 || d >= best) return;
            best = d;
            found = true;
            hit->normal = normal;
        };
        if (way.y < 0) plane(0, from.y, way.y, {0, 1, 0});
        if (way.y > 0 && !open) plane(high, from.y, way.y, {0, -1, 0});
        plane(way.x > 0 ? half : -half, from.x, way.x, {way.x > 0 ? -1.0f : 1.0f, 0, 0});
        plane(way.z > 0 ? long_ : -long_, from.z, way.z, {0, 0, way.z > 0 ? -1.0f : 1.0f});
        if (!found) return false;
        hit->point = from + way * best;
        hit->distance = best;
        return true;
    }
    bool Inside(Vec3 p, float margin = 0) const {
        return std::fabs(p.x) < half - margin && p.y > -0.01f && p.y < high + 0.01f;
    }
};

}  // namespace sc_test
