// Taking a building apart takes the piece in the crosshair.
//
// Why the game sometimes takes another one (Construction.ConstructionManager,
// Construction.CollectPlacedElementModule):
//  - it looks with a sphere 0.2 m thick, 2.25 m far, and puts what it meets in
//    the order in which the sphere touched it. A log that sticks out beside the
//    crosshair comes before the log in it;
//  - it asks every hit in turn whether it can come off. When the one in front
//    cannot, because something rests on it, the one behind it is next;
//  - finished things out of the book have a search of their own, a ray that
//    knows neither logs nor the ground, so it finds a shelf behind a wall. It
//    listens to the same key.
//
// So both are told no for everything but the piece the crosshair is on
// (build_aim.h). All rules about whether that piece may come off stay the
// game's, and so does the request to the host: the same call with the same
// piece another player could have picked by standing better. The game keeps the
// piece it chose while the key is held; that part always worked.
#include "build_aim.h"
#include "events.h"
#include "feature.h"
#include "guard.h"

namespace sc {
namespace {

SC_BINDINGS("exact_dismantle");
SC_CLASS(Module, "Construction", "ConstructionModule");
SC_FIELD(ModuleManager, Module, "Construction.ConstructionManager <Manager>k__BackingField", Obj*);
SC_CLASS(Collect, "Construction", "CollectPlacedElementModule");
SC_METHOD(TryStage, Collect, "System.Boolean TryStage(Construction.ModuleState)", bool(Obj*, Obj*));
SC_CLASS(Manager, "Construction", "ConstructionManager");
SC_FIELD(CurrentTarget, Manager, "Construction.TargetInfo _currentTarget", Obj*);
SC_FIELD(TargetOverride, Manager, "Construction.TargetInfo _currentTargetOverride", Obj*);
SC_CLASS(TargetInfo, "Construction", "TargetInfo");
SC_FIELD(Targeted, TargetInfo, "Construction.TargetInfo.Structures <Targeted>k__BackingField", Obj*);
SC_FIELD(LookAtPoint, TargetInfo, "UnityEngine.Vector3 _lookAtPoint", Vec3);
SC_METHOD(SetLookAtPoint, TargetInfo, "System.Void SetLookAtPoint(UnityEngine.Vector3)", void(Obj*, Vec3));
SC_CLASS(Structures, "Construction", "TargetInfo.Structures");
SC_FIELD(StructureOf, Structures, "Construction.Structure <Structure>k__BackingField", Obj*);
SC_CLASS(Structure, "Construction", "Structure");
SC_VIRTUAL(TryGetRemoveable, Structure,
           "System.Boolean TryGetRemoveableElement(UnityEngine.Vector3, Construction.StructureElement&)",
           bool(Obj*, Vec3, Obj**));
SC_CLASS(Relocate, "Construction", "PlayerRelocateScrewStructureAction");
SC_FIELD(IsDismantling, Relocate, "System.Boolean _isDismantling", bool);
SC_FIELD(MaxDistance, Relocate, "System.Single _maxDistance", float);
SC_METHOD(CanBeDismantled, Relocate,
          "System.Boolean CanBeDismantled(Sons.Crafting.Structures.IScrewStructure)", bool(Obj*, Obj*));
SC_METHOD(SetTargetStructure, Relocate,
          "System.Void SetTargetStructure(Sons.Crafting.Structures.IScrewStructure)", void(Obj*, Obj*));

class ExactDismantle final : public Feature {
public:
    ExactDismantle()
        : Feature({.id = "exact_dismantle",
                   .section = "building",
                   .kind = Kind::kSelf,
                   .title = {"Take off what you look at", "Снимать то, на что смотришь"},
                   .help = {"Only the piece in the crosshair comes off, never one behind or beside it",
                            "Снимается только деталь под прицелом, а не та, что за ней или рядом"},
                   .bindings = &sc_bindings,
                   .needs = {build::AimReady}}) {
        instance = this;
    }

    bool Resolve(std::string* error) override {
        // Hooks, because the choice is made and used within one call of the
        // game: before it there is nothing to correct, and after it the wrong
        // piece is already locked, or its key already heard. Remove first: the
        // tests resolve a feature once per game.
        stage_.Remove();
        crafted_.Remove();
        return stage_.Place(TryStage, &OnTryStage, "the piece to take off is chosen inside this call", error) &&
               crafted_.Place(SetTargetStructure, &OnSetTarget, "the thing to take down is handed over here", error);
    }

    void Tick(const Frame& frame) override {
        build::NewFrame(frame);
        if (faults_ > kMostFaults) return;
        if (!said_) LOGI("exact_dismantle: only the piece in the crosshair comes off");
        said_ = on_ = true;
    }

    void Reset() override {
        on_ = false;
        faults_ = 0;
        build::ForgetAim();
    }

private:
    // The piece the game is asking about, called for every hit of a frame.
    static bool OnTryStage(Obj* self, Obj* state, const void* method) {
        ExactDismantle& me = *instance;
        const auto original = me.stage_.Original();
        if (!me.on_) return original(self, state, method);
        bool refuse = false, moved = false;
        Obj* target = nullptr;
        Vec3 before{};
        me.Checked([&] {
            const build::Aim& aim = build::Look();
            if (!aim.known) return;
            Obj* manager = ModuleManager.Get(self);
            if (!manager) return;
            target = TargetOverride.Get(manager);
            if (!target) target = CurrentTarget.Get(manager);
            Obj* targeted = target ? Targeted.Get(target) : nullptr;
            Obj* structure = targeted ? unity::OrNull(StructureOf.Get(targeted)) : nullptr;
            if (!structure) return;
            refuse = structure != aim.structure;
            if (refuse) return;
            before = LookAtPoint.Get(target);
            moved = Aimed(structure, target, before, aim);
        });
        if (refuse) return false;
        const bool staged = original(self, state, method);
        // Not taken: the next module to be asked about this hit gets the
        // target as the game made it.
        if (moved && !staged) me.Checked([&] { SetLookAtPoint(target, before); });
        return staged;
    }

    // Floors and palisades give the log nearest to a point in the view, which
    // the game puts a tenth in front of what the sphere touched. When that
    // names another log than the one in the crosshair, the point moves onto
    // that one. Walls and stacks give their last log whatever the point is.
    static bool Aimed(Obj* structure, Obj* target, Vec3 before, const build::Aim& aim) {
        if (!aim.element) return false;
        const auto gives = [&](Vec3 at) {
            Obj* element = nullptr;
            return TryGetRemoveable(structure, at, &element) && element == aim.element;
        };
        if (gives(before)) return false;
        for (const Vec3 at : {aim.point, unity::Position(unity::TransformOf(aim.element))}) {
            if (!gives(at)) continue;
            SetLookAtPoint(target, at);
            return true;
        }
        return false;
    }

    // The ray of the game also stops at the zones around things, which are
    // larger than the things. A zone alone is good enough where nothing else is.
    static Obj* Meant(Obj* action, Obj* found, const build::Aim& aim) {
        if (!aim.known || aim.crafted == found) return found;
        if (aim.crafted)
            return aim.distance <= MaxDistance.Get(action) && CanBeDismantled(action, aim.crafted) ? aim.crafted : nullptr;
        return !aim.structure && aim.zone == found ? found : nullptr;
    }

    static void OnSetTarget(Obj* self, Obj* thing, const void* method) {
        ExactDismantle& me = *instance;
        if (me.on_ && thing)
            me.Checked([&] {
                if (IsDismantling.Get(self)) return;  // the key is down: it stays the one that was chosen
                thing = Meant(self, thing, build::Look());
            });
        me.crafted_.Original()(self, thing, method);
    }

    template <class F>
    void Checked(F&& work) {
        const GuardResult result = Guarded(work);
        if (result) return;
        on_ = false;  // until the next tick: one bad moment is not the end, many are
        if (result.fault == Fault::kCrash || ++faults_ > kMostFaults) faults_ = kMostFaults + 1;
        LOG_LIMITED(Warn, 3, "exact_dismantle: left a choice to the game: %s", result.what.c_str());
    }

    static inline ExactDismantle* instance = nullptr;
    events::Hook<bool(Obj*, Obj*)> stage_;
    events::Hook<void(Obj*, Obj*)> crafted_;
    bool on_ = false, said_ = false;
    static constexpr int kMostFaults = 5;
    int faults_ = 0;
};
SC_FEATURE(ExactDismantle);

}  // namespace
}  // namespace sc
