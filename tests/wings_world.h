#pragma once
// A fake game for the animals the mod draws: a lake, trees and caves around flat
// ground, and a look at the triangles of a mesh.
#include <map>
#include <string>
#include <vector>

#include "sky_world.h"

namespace sc_test {
namespace {

struct Seen {  // a triangle in the world
    Vec3 at[3];
    float alpha;
    Vec3 Middle() const { return (at[0] + at[1] + at[2]) * (1.0f / 3); }
};

struct WingsWorld : LifeWorld {
    FakeSky sky;
    struct Lake {
        float x0, x1, z0, z1, height;
    };
    std::vector<Lake> lakes;
    std::vector<Vec3> splashes;
    Obj* trees = nullptr;
    std::vector<Obj*> grown;
    float bottom = 0;  // of the lakes, below the ground around them

    // The ground of LifeWorld lies at 0, the sea of the game at 14: here it is raised.
    static constexpr float kGround = 20;

    explicit WingsWorld(const char* feature, const std::vector<std::string>& omit = {}) : LifeWorld(feature, omit), sky(game) {
        game.frame.tier = sc::Tier::kHigh;
        game.frame.playerPos = {0, kGround, 0};
        game.frame.cameraPos = {0, kGround + 1.7f, 0};
        game.frame.wind = 0.2f;
        game.ray = [this](Vec3 from, Vec3 direction, float distance, sc::RaycastHit* hit) {
            ++rays;
            if (!land && !InLake(from)) return false;
            const float lift = kGround - (InLake(from) ? 3.0f : 0.0f);
            if (!Ray(from - Vec3{0, lift, 0}, direction, distance, hit)) return false;
            hit->point.y += lift;
            return true;
        };
        game.On("Sons.Physics.WaterUtilities::CastForWaterHeight", [this](Call& c) {
            const Vec3 at = c.Arg<Vec3>(0);
            const Lake* lake = InLake(at);
            c.Return(lake && lake->height > at.y ? lake->height : at.y);
        });
        game.On("Sons.Physics.WaterUtilities::IsPointInWaterZone", [this](Call& c) {
            const Vec3 at = c.Arg<Vec3>(0);
            const Lake* lake = InLake(at);
            c.Return(lake && at.y < lake->height);
        });
        game.On("Sons.Weapon.ImpactEffectManager::SpawnSplash", [this](Call& c) {
            CHECK_EQ(c.Arg<int32_t>(0), 3);
            CHECK(!c.Arg<bool>(3));  // never to the other players
            splashes.push_back(c.Arg<Vec3>(1));
        });
        const std::string manager_class = "Sons.TerrainDetail.TreeManager";
        if (Fake()->findClass(manager_class.c_str())) {
            trees = game.Component(game.NewGameObject("TreeManager", {manager_class}), manager_class);
            game.StaticField<Obj*>(manager_class, "_instance") = trees;
            game.On(manager_class + "::GetTreeCountInSphere", [this](Call& c) {
                std::vector<Obj*> found;
                for (Obj* tree : grown)
                    if (Distance(game.Field<Vec3>(tree, "_position"), c.Arg<Vec3>(0)) < c.Arg<float>(1)) found.push_back(tree);
                game.Field<Obj*>(trees, "_tempTreeList") = game.List(found);
                c.Return(static_cast<int32_t>(found.size()));
            });
        }
    }

    bool land = true;  // false: the open sea, with a bottom out of reach
    const Lake* InLake(Vec3 at) const {
        for (const Lake& l : lakes)
            if (at.x >= l.x0 && at.x <= l.x1 && at.z >= l.z0 && at.z <= l.z1) return &l;
        return nullptr;
    }
    Obj* Tree(float x, float z, int32_t state = 0) {
        Obj* tree = game.New("Sons.TerrainDetail.WorldObjectLocator");
        game.Field<Vec3>(tree, "_position") = {x, kGround, z};
        game.Field<Vec3>(tree, "_scale") = {1, 1, 1};
        game.Field<int32_t>(tree, "_worldObjectState") = state;
        grown.push_back(tree);
        return tree;
    }
    void Cave(Vec3 at) {
        Obj* entrance = game.Component(game.NewGameObject("CaveEntrance", {"Sons.Areas.CaveEntrance"}), "Sons.Areas.CaveEntrance");
        game.Set(sc::unity::TransformOf(entrance), "position", at);
        Obj* system = game.Component(game.NewGameObject("CaveSystem", {"Sons.Areas.CaveSystem"}), "Sons.Areas.CaveSystem");
        game.Field<Obj*>(system, "_entrances") = game.List({entrance});
        game.StaticField<Obj*>("Sons.Areas.CaveEntranceManager", "_caveSystems") = game.List({system});
    }

    // What the mesh of this name shows now: nothing while it is hidden.
    std::vector<Seen> Show(const char* name) {
        std::vector<Seen> out;
        Obj* renderer = sky.Picture(name);
        if (!renderer || !sc::unity::IsActive(renderer)) return out;
        const Vec3 origin = sc::unity::Position(sc::unity::TransformOf(renderer));
        Obj* mesh = game.Get<Obj*>(game.Component(sc::unity::GameObjectOf(renderer), "UnityEngine.MeshFilter"), "sharedMesh");
        const auto points = sc::unity::ArrayItems<Vec3>(game.Get<Obj*>(mesh, "vertices"));
        const auto normals = sc::unity::ArrayItems<Vec3>(game.Get<Obj*>(mesh, "normals"));
        const auto colors = sc::unity::ArrayItems<sc::Color>(game.Get<Obj*>(mesh, "colors"));
        REQUIRE(points.size() == colors.size() && points.size() == normals.size() && points.size() > 3);
        for (size_t i = 3; i + 2 < points.size(); i += 3) {
            const float alpha = std::max({colors[i].a, colors[i + 1].a, colors[i + 2].a});
            if (alpha <= 0) continue;
            CHECK(Length(normals[i]) > 0.99f || Length(Cross(points[i + 1] - points[i], points[i + 2] - points[i])) < 1e-6f);
            CHECK(Dot(normals[i], points[i]) < 1e-3f);  // the eye is in the middle, and sees the front
            out.push_back({{origin + points[i], origin + points[i + 1], origin + points[i + 2]}, alpha});
        }
        return out;
    }
    static Vec3 Middle(const std::vector<Seen>& all) {
        Vec3 sum{0, 0, 0};
        for (const Seen& s : all) sum = sum + s.Middle() * (1.0f / static_cast<float>(all.size()));
        return sum;
    }
    // Until something is shown, at most so many seconds.
    bool Wait(const char* name, float seconds, float dt = 1.0f / 30) {
        for (float t = 0; t < seconds; t += dt) {
            game.Ticks(1, dt);
            if (!game.frame.unseen && !Show(name).empty()) return true;
        }
        return false;
    }
    void Seconds(float seconds, float dt = 1.0f / 30) { game.Ticks(static_cast<int>(seconds / dt), dt); }

    // Ten times on and off, with `work` in between: no object, handle or picture of the mod is left.
    void LeavesNothing(const std::function<void()>& work) {
        Switch(false);
        const int handles = Fake()->handles(), made = sky.Made();
        const int objects = game.Living("UnityEngine.GameObject"), materials = game.Living("UnityEngine.Material");
        for (int i = 0; i < 10; ++i) {
            Switch(true);
            work();
            CHECK(Status().state == sc::runner::State::kRunning);
            CHECK(game.Living("UnityEngine.GameObject") > objects);
            Switch(false);
            CHECK_EQ(Fake()->handles(), handles);
            CHECK_EQ(sky.Made(), made);
            CHECK_EQ(game.Living("UnityEngine.GameObject"), objects);
            CHECK_EQ(game.Living("UnityEngine.Material"), materials);
        }
    }
};

}  // namespace
}  // namespace sc_test
