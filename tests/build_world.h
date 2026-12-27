#pragma once
// Pieces of buildings, and what lines and tubes meet, for the tests of the
// features about building.
#include <string>
#include <vector>

#include "bind.h"
#include "fake_game.h"
#include "test_framework.h"
#include "unity.h"

namespace sc_test {

struct BuildWorld {
    static constexpr const char* kModule = "Construction.CollectPlacedElementModule";
    static constexpr const char* kStructure = "Construction.Structure";
    static constexpr const char* kElement = "Construction.StructureElement";
    static constexpr const char* kRelocate = "Construction.PlayerRelocateScrewStructureAction";

    struct Hit {
        Obj* thing;       // its Collider is what is hit
        float distance;
        float aside = 0;  // metres to the right of the line
    };

    FakeGame game;
    std::vector<Hit> line;                  // on every ray that goes straight on
    std::vector<Hit> tube;                  // in the thick one
    std::vector<std::pair<Obj*, Obj*>> on;  // thing, what a ray aimed at it meets

    Obj* module = nullptr;
    Obj* manager = nullptr;
    Obj* target = nullptr;    // TargetInfo
    Obj* targeted = nullptr;  // TargetInfo.Structures
    Obj* editing = nullptr;
    Obj* active = nullptr;
    Obj* staged = nullptr;
    Obj* provider = nullptr;
    Obj* relocate = nullptr;

    explicit BuildWorld(std::vector<std::string> omit = {}) : game(std::move(omit)) {
        game.EnterWorld();
        const std::string ns = "Construction.";
        game.SetParent("UnityEngine.MeshRenderer", "UnityEngine.Renderer");
        game.SetParent(kModule, ns + "ConstructionModule");
        manager = game.Component(game.NewGameObject("ConstructionManager", {ns + "ConstructionManager"}),
                                 ns + "ConstructionManager");
        module = game.New(kModule);
        game.Field<Obj*>(module, "<Manager>k__BackingField") = manager;
        target = game.New(ns + "TargetInfo");
        targeted = game.New(ns + "TargetInfo.Structures");
        editing = game.New(ns + "TargetInfo.Structures");
        game.Field<Obj*>(target, "<Targeted>k__BackingField") = targeted;
        SetIfThere(target, "<Editing>k__BackingField", editing);
        game.Field<Obj*>(manager, "_currentTarget") = target;
        active = game.New(ns + "ConstructionManager.ActiveModuleInfo");
        staged = game.New(ns + "ConstructionManager.StagedModuleInfo");
        SetIfThere(manager, "_activeModule", active);
        SetIfThere(manager, "_staged", staged);
        provider = game.New("Sons.Gameplay.Grabber.GenericGrabberTargetProvider");
        SetIfThere(module, "_grabberTargetProvider", provider);
        Obj* actions = game.NewGameObject("SpecialActions", {kRelocate});
        relocate = game.Component(actions, kRelocate);
        game.SetStatic("TheForest.Utils.LocalPlayer", "SpecialActions", actions);
        game.On("Construction.ConstructionSystem::GetModule",
                [this](Call& c) { c.Return(c.Arg<int32_t>(0) == 0 ? manager : c.Arg<int32_t>(0) == 1 ? module : nullptr); });

        game.On("UnityEngine.Physics::RaycastNonAlloc", [this](Call& c) {
            const sc::Vec3 way = c.Arg<sc::Vec3>(1), ahead = game.frame.cameraForward;
            if (sc::Dot(way, ahead) > 0.99999f) return Put(c, 2, line, c.Arg<sc::Vec3>(0));
            std::vector<Hit> met;
            for (const Hit& h : tube)
                if (sc::Dot(sc::Normalized(PointOf(h, c.Arg<sc::Vec3>(0))- c.Arg<sc::Vec3>(0)), way) > 0.99999f) {
                    met.push_back(h);
                    for (const auto& [thing, first] : on)
                        if (thing == h.thing) met.push_back({first, h.distance - 0.1f, h.aside});
                }
            Put(c, 2, met, c.Arg<sc::Vec3>(0));
        });
        game.On("UnityEngine.Physics::SphereCastNonAlloc",
                [this](Call& c) { Put(c, 3, tube, game.frame.cameraPos); });
        // The last log of a structure comes off first.
        game.On("Construction.Structure::TryGetRemoveableElement", [this](Call& c) {
            Obj* last = Last(c.self);
            *c.Arg<Obj**>(1) = last;
            c.Return(last != nullptr);
        });
        game.On("Construction.TargetInfo::SetLookAtPoint",
                [this](Call& c) { game.Field<sc::Vec3>(c.self, "_lookAtPoint") = c.Arg<sc::Vec3>(0); });
    }

    void SetIfThere(Obj* object, const char* field, Obj* value) {
        try {
            game.Field<Obj*>(object, field) = value;
        } catch (const std::exception&) {
        }
    }

    Obj* Under(Obj* parent, Obj* go) {
        if (parent) game.Set(game.Component(go, "UnityEngine.Transform"), "parent", game.Component(parent, "UnityEngine.Transform"));
        return go;
    }
    Obj* Solid(const char* name, Obj* parent, std::vector<std::string> also = {}, const char* layer = "Prop") {
        also.insert(also.end(), {"UnityEngine.Collider", "UnityEngine.MeshRenderer", "UnityEngine.MeshFilter"});
        Obj* go = Under(parent, game.NewGameObject(name, also));
        game.Set(go, "layer", sc::unity::LayerMaskOf({layer}) == 0 ? 0 : LayerNumber(layer));
        Obj* mesh = game.New("UnityEngine.Mesh");
        game.Set(mesh, "subMeshCount", 1);
        game.Set(game.Component(go, "UnityEngine.MeshFilter"), "sharedMesh", mesh);
        return go;
    }
    static int32_t LayerNumber(const char* name) {
        const auto mask = static_cast<uint32_t>(sc::unity::LayerMaskOf({name}));
        int32_t i = 0;
        while (i < 31 && !(mask >> i & 1)) ++i;
        return i;
    }
    // A wall, a floor, a beam, with this many logs. The GameObject; the logs
    // are its children.
    Obj* Building(const char* name, int logs, std::vector<Obj*>* out = nullptr) {
        Obj* go = game.NewGameObject(name, {kStructure});
        for (int i = 0; i < logs; ++i) {
            Obj* log = Solid((std::string(name) + " log").c_str(), go, {kElement});
            if (out) out->push_back(log);
        }
        return go;
    }
    Obj* StructureOf(Obj* go) { return game.Component(go, kStructure); }
    Obj* ElementOf(Obj* go) { return game.Component(go, kElement); }
    Obj* Last(Obj* structure) {
        Obj* found = nullptr;
        for (Obj* e : sc::unity::GetComponentsInChildren(structure, ElementClass())) found = e;
        return found;
    }

private:
    static const sc::ClassRef& ElementClass();
    sc::Vec3 PointOf(const Hit& h, sc::Vec3 origin) const {
        return origin + game.frame.cameraForward * h.distance + sc::Vec3{h.aside, 0, 0};
    }
    void Put(Call& c, int arrayAt, const std::vector<Hit>& hits, sc::Vec3 origin) {
        auto* out = reinterpret_cast<sc::RaycastHit*>(sc::Il2CppApi::Get().ArrayData(c.Arg<Obj*>(arrayAt)));
        int32_t n = 0;
        // Unsorted, as the engine gives them.
        for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
            sc::RaycastHit hit{};
            hit.point = PointOf(*it, origin);
            hit.distance = it->distance;
            hit.collider = sc::unity::InstanceId(game.Component(it->thing, "UnityEngine.Collider"));
            out[n++] = hit;
        }
        c.Return(n);
    }
};

inline const sc::ClassRef& BuildWorld::ElementClass() {
    static sc::BindTable table("test: build world");
    static sc::ClassRef cls(table, "Construction", "StructureElement");
    if (!table.Resolved()) (void)table.Resolve(nullptr);
    return cls;
}

}  // namespace sc_test
