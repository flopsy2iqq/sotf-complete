#include "build_state.h"

#include "bind.h"
#include "guard.h"

namespace sc::build {
namespace {

SC_BINDINGS("building: state");
SC_CLASS(System, "Construction", "ConstructionSystem");
SC_METHOD(GetModule, System, "static Construction.IConstructionModule GetModule(System.Int32)", Obj*(int32_t));
SC_CLASS(Collect, "Construction", "CollectPlacedElementModule");
SC_CLASS(Module, "Construction", "ConstructionModule");
SC_FIELD(ModuleManager, Module, "Construction.ConstructionManager <Manager>k__BackingField", Obj*);
SC_CLASS(ManagerClass, "Construction", "ConstructionManager");
SC_FIELD(Active, ManagerClass, "Construction.ConstructionManager.ActiveModuleInfo _activeModule", Obj*);
SC_FIELD(Staged, ManagerClass, "Construction.ConstructionManager.StagedModuleInfo _staged", Obj*);
SC_CLASS(ActiveInfo, "Construction", "ConstructionManager.ActiveModuleInfo");
SC_FIELD(ActiveInfoModule, ActiveInfo, "Construction.IConstructionModule <Module>k__BackingField", Obj*);
SC_CLASS(StagedInfo, "Construction", "ConstructionManager.StagedModuleInfo");
SC_FIELD(StagedInfoModule, StagedInfo, "Construction.IConstructionModule <Module>k__BackingField", Obj*);
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(SpecialActions, LocalPlayer, "static UnityEngine.GameObject get_SpecialActions()", Obj*());
SC_CLASS(Relocate, "Construction", "PlayerRelocateScrewStructureAction");
SC_CLASS(Place, "TheForest.Player.Actions", "PlayerStructurePlaceAction");

constexpr double kAgain = 2.0;
constexpr int32_t kMostModules = 400;

struct Kept {
    ManagedRef ref;
    double next = 0;
    void Forget() {
        ref.Reset();
        next = 0;
    }
};
Kept collect, relocate, place;

template <class F>
Obj* Get(Kept& kept, double now, bool engineObject, F&& find) {
    Obj* have = kept.ref.Get();
    if (have && (!engineObject || unity::Alive(have))) return have;
    if (now < kept.next) return nullptr;
    kept.next = now + kAgain;
    have = find();
    kept.ref.Set(have);
    return have;
}

Obj* OnPlayer(const ClassRef& cls) {
    Obj* actions = unity::OrNull(SpecialActions());
    return actions ? unity::GetComponentInChildren(actions, cls, true) : nullptr;
}

}  // namespace

bool StateReady(std::string* error) { return unity::Ready(error) && sc_bindings.Resolve(error); }

Obj* CollectModule(double now) {
    return Get(collect, now, false, [] {
        Obj* found = nullptr;
        // Asking for the number after the last module is an exception.
        (void)Guarded([&] {
            for (int32_t i = 0; i < kMostModules && !found; ++i) {
                Obj* module = GetModule(i);
                if (!module) return;
                if (Collect.Is(module)) found = module;
            }
        });
        return found;
    });
}

Obj* Manager(double now) {
    Obj* module = CollectModule(now);
    Obj* manager = module ? unity::OrNull(ModuleManager.Get(module)) : nullptr;
    if (module && !manager) collect.Forget();  // of a world that is gone
    return manager;
}

Obj* RelocateAction(double now) {
    return Get(relocate, now, true, [] { return OnPlayer(Relocate); });
}
Obj* PlaceAction(double now) {
    return Get(place, now, true, [] { return OnPlayer(Place); });
}

Obj* ActiveModule(double now) {
    Obj* manager = Manager(now);
    Obj* info = manager ? Active.Get(manager) : nullptr;
    return info ? ActiveInfoModule.Get(info) : nullptr;
}
Obj* StagedModule(double now) {
    Obj* manager = Manager(now);
    Obj* info = manager ? Staged.Get(manager) : nullptr;
    return info ? StagedInfoModule.Get(info) : nullptr;
}

void ForgetState() {
    for (Kept* kept : {&collect, &relocate, &place}) kept->Forget();
}

}  // namespace sc::build
