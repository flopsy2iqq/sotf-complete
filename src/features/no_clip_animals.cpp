// Animals no longer walk through the walls of a base.
//
// Enemies and companions carry a CharacterController, so walls stop them.
// Deer, moose, rabbits, squirrels, raccoons and skunks have none: the game adds
// their movement to their position and nothing checks what is in between. They
// plan their way around buildings, but an animal that flees runs straight on.
//
// This feature does for them what the controller does for the others. When the
// step an animal has just made crosses a part of a building, the step is taken
// back, or led along the wall, and the actor's own "something is in my way"
// flag is set, after which the game itself makes the animal choose another way.
// A position is only ever corrected by the length of one step. Nothing else in
// the world is touched, and only the server moves animals, so guests see the
// same without the mod.
#include <algorithm>
#include <array>
#include <vector>

#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("no_clip_animals");
SC_CLASS(ActorManager, "Sons.Ai.Vail", "VailActorManager");
SC_FIELD(ManagerInstance, ActorManager, "static Sons.Ai.Vail.VailActorManager _instance", Obj*);
SC_FIELD(ActiveActors, ActorManager, "System.Collections.Generic.List<Sons.Ai.Vail.VailActor> _activeActors", Obj*);
SC_CLASS(Types, "Sons.Ai.Vail", "VailTypes");
SC_METHOD(ClassOf, Types, "static Sons.Ai.Vail.VailActorClassId GetActorClass(Sons.Ai.Vail.VailActorTypeId)",
          int32_t(int32_t));
SC_ENUM(kAnimal, "Sons.Ai.Vail.VailActorClassId.Animal", 3);
SC_CLASS(Actor, "Sons.Ai.Vail", "VailActor");
SC_FIELD(TypeOf, Actor, "Sons.Ai.Vail.VailActorTypeId _id", int32_t);
SC_FIELD(MoveStateOf, Actor, "Sons.Ai.Vail.VailActor.MoveState _moveState", Obj*);
SC_FIELD(Controller, Actor, "UnityEngine.CharacterController _characterController", Obj*);
SC_FIELD(UsesNavMesh, Actor, "System.Boolean _useNavMesh", bool);
SC_FIELD(CarriedAsPrey, Actor, "System.Boolean <IsAttachedPrey>k__BackingField", bool);
SC_CLASS(MoveState, "Sons.Ai.Vail", "VailActor.MoveState");
SC_FIELD(PositionOf, MoveState, "UnityEngine.Vector3 _position", Vec3);
SC_FIELD(MoveMode, MoveState, "Sons.Ai.Vail.VailActor.VailMoveMode _moveMode", int32_t);
SC_FIELD(SideCollision, MoveState, "System.Boolean _sideCollision", bool);
SC_ENUM(kOnFoot, "Sons.Ai.Vail.VailActor.VailMoveMode.Ground", 1);

SC_CLASS(Structures, "Construction", "SuperStructureManager");
SC_FIELD(StructuresInstance, Structures, "static Construction.SuperStructureManager _instance", Obj*);
SC_FIELD(AllStructures, Structures,
         "System.Collections.Generic.List<Construction.SuperStructure> _allSuperStructures", Obj*);
SC_CLASS(SuperStructure, "Construction", "SuperStructure");
SC_FIELD(StructureBounds, SuperStructure, "UnityEngine.Bounds <AABBBounds>k__BackingField", Bounds);
SC_METHOD(IsWithinAnyRoom, SuperStructure,
          "System.Boolean IsWithinAnyRoom(UnityEngine.Vector3, Construction.SuperStructure.Room&)",
          bool(Obj*, Vec3, Obj**));
SC_CLASS(StructureElement, "Construction", "StructureElement");

constexpr float kLongestStep = 1.5f;  // metres: further than this in one frame is no walking
constexpr float kMargin = 2.0f;       // metres around a building in which animals are watched

// How big an animal is where it would touch a wall, in metres.
struct Size {
    float height, nose;
};
Size SizeOf(int32_t type) {
    switch (type) {
        case 17: return {1.1f, 1.1f};  // moose
        case 33: return {0.8f, 0.8f};  // deer
        default: return {0.2f, 0.25f};
    }
}
// Checked against the game when the feature starts.
SC_ENUM(kMoose, "Sons.Ai.Vail.VailActorTypeId.Moose", 17);
SC_ENUM(kDeer, "Sons.Ai.Vail.VailActorTypeId.Deer", 33);

class NoClipAnimals final : public Feature {
public:
    NoClipAnimals()
        : Feature({.id = "no_clip_animals",
                   .section = "world",
                   .kind = Kind::kHost,
                   .mode = Mode::kOn,
                   .title = {"Walls stop animals", "Стены останавливают зверей"},
                   .help = {"Deer and other animals no longer run through the walls of a base",
                            "Олени и другие звери больше не пробегают сквозь стены базы"},
                   .bindings = &sc_bindings}) {
        class_.fill(-1);
    }

    bool Resolve(std::string*) override {
        // The parts of buildings are on this layer (their prefabs say so).
        mask_ = unity::LayerMaskOf({"Prop"});
        return true;
    }

    void Tick(const Frame& frame) override {
        for (Watched& w : watched_) w.seen = false;
        Obj* manager = ManagerInstance.Get();
        Obj* structures = StructuresInstance.Get();
        if (!unity::Alive(manager) || !unity::Alive(structures)) return Forget();
        const auto buildings = unity::ListItems(AllStructures.Get(structures));
        if (buildings.empty()) return Forget();
        for (Obj* actor : unity::ListItems(ActiveActors.Get(manager))) {
            if (!actor || !IsAnimal(TypeOf.Get(actor))) continue;
            Obj* move = MoveStateOf.Get(actor);
            if (!move || MoveMode.Get(move) != kOnFoot || !UsesNavMesh.Get(actor) || CarriedAsPrey.Get(actor)) continue;
            if (Obj* building = BuildingAt(buildings, PositionOf.Get(move))) Follow(frame, actor, move, building);
        }
        Forget();
    }

    void Reset() override {
        for (Watched& w : watched_) Release(w);
        watched_.clear();
        said_ = false;
    }

private:
    struct Watched {
        ManagedRef actor;
        Vec3 last;           // where it stood after the last tick
        double blockedAt;
        bool blocked, free, seen;
    };

    bool IsAnimal(int32_t type) {
        if (type < 0 || type >= static_cast<int32_t>(class_.size())) return false;
        if (class_[type] < 0) class_[type] = static_cast<int8_t>(ClassOf(type));
        return class_[type] == kAnimal;
    }

    static Obj* BuildingAt(std::span<Obj*> buildings, Vec3 at) {
        for (Obj* building : buildings) {
            if (!building) continue;
            const Bounds& b = *StructureBounds.In(building);
            if (std::fabs(at.x - b.center.x) <= b.extents.x + kMargin &&
                std::fabs(at.z - b.center.z) <= b.extents.z + kMargin &&
                std::fabs(at.y - b.center.y) <= b.extents.y + kMargin)
                return building;
        }
        return nullptr;
    }

    // The part of a building between two points at the height of the body.
    bool Wall(Vec3 from, Vec3 to, Size size, Vec3* normal) const {
        Vec3 way{to.x - from.x, 0, to.z - from.z};
        const float length = Length(way);
        if (length < 1e-4f) return false;
        RaycastHit hit{};
        if (!unity::Raycast(from + Vec3{0, size.height, 0}, way * (1 / length), length + size.nose, mask_, &hit))
            return false;
        // Floors, ramps and roofs are to be walked on, trees and boxes are none of ours.
        if (std::fabs(hit.normal.y) > 0.6f) return false;
        if (!unity::GetComponentInParent(unity::HitCollider(hit), StructureElement)) return false;
        *normal = Normalized({hit.normal.x, 0, hit.normal.z});
        return true;
    }

    void Follow(const Frame& frame, Obj* actor, Obj* move, Obj* building) {
        const Vec3 at = PositionOf.Get(move);
        auto known = std::find_if(watched_.begin(), watched_.end(), [&](const Watched& w) { return w.actor.Get() == actor; });
        if (known == watched_.end()) {
            if (unity::Alive(Controller.Get(actor))) return;  // walls stop this one already
            // One that is inside already has to get out again, through the wall if need be.
            Obj* room = nullptr;
            Watched w{{}, at, 0, false, IsWithinAnyRoom(building, at + Vec3{0, 0.5f, 0}, &room), true};
            w.actor.Set(actor);
            watched_.push_back(std::move(w));
            return;
        }
        Watched& w = *known;
        w.seen = true;
        if (w.free) return;
        const float step = Distance(at, w.last);
        if (step > kLongestStep) {  // the game has put it somewhere else
            w.last = at;
            return;
        }
        const Size size = SizeOf(TypeOf.Get(actor));
        Vec3 normal{};
        if (!Wall(w.last, at, size, &normal)) {
            w.last = at;
            if (w.blocked && frame.now > w.blockedAt + 0.5) Release(w);
            return;
        }
        // Along the wall, if that way is clear; else not at all.
        const Vec3 way = at - w.last;
        const float into = Dot(way, normal);
        Vec3 allowed = into < 0 ? at - normal * into : at;
        Vec3 corner{};
        if (into >= 0 || Wall(w.last, allowed, size, &corner)) allowed = {w.last.x, at.y, w.last.z};
        PositionOf.Set(move, allowed);
        SideCollision.Set(move, true);
        w.last = allowed;
        w.blocked = true;
        w.blockedAt = frame.now;
        if (said_) return;
        LOGI("%s: a wall stopped an animal (type %d) at %.0f %.0f %.0f", Id(), TypeOf.Get(actor), at.x, at.y, at.z);
        said_ = true;
    }

    // The game never clears the flag for an actor without a controller.
    static void Release(Watched& w) {
        if (Obj* actor = w.actor.Get(); w.blocked && unity::Alive(actor)) SideCollision.Set(MoveStateOf.Get(actor), false);
        w.blocked = false;
    }

    void Forget() {
        for (size_t i = 0; i < watched_.size();) {
            if (watched_[i].seen) {
                ++i;
                continue;
            }
            Release(watched_[i]);
            watched_[i] = std::move(watched_.back());
            watched_.pop_back();
        }
    }

    std::vector<Watched> watched_;
    std::array<int8_t, 128> class_;  // of a type of actor; -1 not asked yet
    int32_t mask_ = 0;
    bool said_ = false;
};
SC_FEATURE(NoClipAnimals);

}  // namespace
}  // namespace sc
