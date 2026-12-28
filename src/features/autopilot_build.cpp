// The autopilot's commands for buildings made of logs, and for the plan that
// the player holds in front of them after a choice in the book.
//
// A log is put up through the door the game itself uses when the player lets
// go of it: ConstructionSystem.PlaceAction with the module of the building
// system that knows this kind of place. The game's own check of the place runs
// first; when it refuses, the log drops to the ground and the command fails.
// Nothing is taken from the player. A gate is made of five logs in the same way.
//
// And two commands for scripts about building: "clearing" finds flat, empty
// ground, because every new game begins somewhere else, and "expect" lets a
// script judge by itself what has happened.
#include <algorithm>
#include <cmath>
#include <memory>

#include "autopilot_script.h"
#include "autopilot_tools.h"
#include "bind.h"
#include "build_state.h"
#include "guard.h"
#include "log.h"

namespace sc::autopilot {
namespace {

SC_BINDINGS("autopilot: building");

constexpr const char* kExpect = "expect logs AMOUNT, expect plan on|off, expect usable NAME|nothing";

// ---- Logs
SC_CLASS(System, "Construction", "ConstructionSystem");
SC_METHOD(GetModule, System, "static Construction.IConstructionModule GetModule(System.Int32)", Obj*(int32_t));
SC_METHOD(PlaceAction, System,
          "static System.Void PlaceAction(Construction.IConstructionModule, Construction.ModulePlaceData)",
          void(Obj*, Obj*));
SC_CLASS(Module, "Construction", "ConstructionModule");
SC_VIRTUAL(ProfileFor, Module,
           "System.Boolean TryGetValidProfile(Sons.Items.Core.ItemData, System.Int32, Construction.ModuleProfile&)",
           bool(Obj*, Obj*, int32_t, Obj**));
SC_CLASS(BeamModule, "Construction", "PlaceBeamOnGroundModule");
SC_CLASS(WallModule, "Construction", "PlaceWallStructureModule");
SC_CLASS(PostModule, "Construction", "PlacePilarOnGroundModule");
SC_CLASS(PalisadeModule, "Construction", "PlaceDefensiveWallStructureModule");
SC_CLASS(GateModule, "Construction", "PlaceDefensiveWallGateStructureModule");
SC_CLASS(Target, "Construction", "TargetInfo");
SC_METHOD(InitTarget, Target, "System.Void .ctor()", void(Obj*));
SC_METHOD(SetPosition, Target, "System.Void SetPlacePosition(UnityEngine.Vector3)", void(Obj*, Vec3));
SC_METHOD(SetAxis, Target, "System.Void SetPlaceAxis(UnityEngine.Vector3)", void(Obj*, Vec3));
SC_FIELD(Editing, Target, "Construction.TargetInfo.Structures <Editing>k__BackingField", Obj*);
SC_FIELD(Support, Target, "Construction.TargetInfo.Structures <Support1>k__BackingField", Obj*);
SC_FIELD(Support2, Target, "Construction.TargetInfo.Structures <Support2>k__BackingField", Obj*);
SC_CLASS(Structures, "Construction", "TargetInfo.Structures");
SC_FIELD(StructureOf, Structures, "Construction.Structure <Structure>k__BackingField", Obj*);
SC_METHOD(SetStructure, Structures, "System.Void Set(Construction.IStructure)", void(Obj*, Obj*));
SC_METHOD(SetDirection, Structures, "System.Void Set(Construction.Directions)", void(Obj*, int32_t));
SC_CLASS(PlaceData, "Construction", "ModulePlaceData");
SC_METHOD(InitPlaceData, PlaceData,
          "System.Void .ctor(Construction.TargetInfo, Construction.ModuleProfile, System.Int32, System.Int32)",
          void(Obj*, Obj*, Obj*, int32_t, int32_t));
SC_CLASS(Beam, "Construction", "BeamStructure");
SC_METHOD(WallDirections, Beam,
          "Construction.Directions[] Construction.IWallSupport.GetAllWallSnapPointsDirs()", Obj*(Obj*));
SC_METHOD(HasWall, Beam, "System.Boolean Construction.IWallSupport.HasWallAtDir(Construction.Directions)",
          bool(Obj*, int32_t));
SC_CLASS(Structure, "Construction", "Structure");
SC_VIRTUAL(IsCompleted, Structure, "System.Boolean IsCompleted()", bool(Obj*));
SC_METHOD(LastElement, Structure, "Construction.StructureElement GetLastElement()", Obj*(Obj*));
SC_CLASS(Element, "Construction", "StructureElement");
SC_METHOD(SizeOf, Element, "UnityEngine.Vector3 get_Size()", Vec3(Obj*));
SC_ENUM(kBack, "Construction.Directions.Back", 0);
SC_ENUM(kLeft, "Construction.Directions.Left", 2);
SC_CLASS(Grid, "Construction", "GridSnapSize");
SC_METHOD(HalfLog, Grid, "static System.Single get_HalfLength()", float());
SC_CLASS(Items, "Sons.Items.Core", "ItemDatabaseManager");
SC_METHOD(ItemById, Items, "static Sons.Items.Core.ItemData ItemById(System.Int32)", Obj*(int32_t));
SC_CLASS(Grabber, "Sons.Gameplay.Grabber", "Grabber");
SC_METHOD(FocusedThing, Grabber, "static UnityEngine.GameObject get_FocusedItemGO()", Obj*());
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_METHOD(BoundsOf, Renderer, "UnityEngine.Bounds get_bounds()", Bounds(Obj*));

SC_CLASS(Teleport, "TheForest.Utils", "PlayerTeleportUtil");
SC_METHOD(GotoPosition, Teleport, "static System.Void GotoPosition(UnityEngine.Vector3)", void(Vec3));

// ---- Plans
SC_CLASS(PlanAction, "TheForest.Player.Actions", "PlayerStructurePlaceAction");
SC_FIELD(CraftingSystem, PlanAction,
         "Sons.Crafting.Structures.StructureCraftingSystem _structureCraftingSystem", Obj*);
SC_METHOD(PlanInHand, PlanAction, "System.Boolean get_InPlacementMode()", bool(Obj*));
SC_METHOD(TakePlan, PlanAction,
          "System.Void EnterPlacementMode(Sons.Crafting.Structures.StructureRecipe, System.Boolean, "
          "System.Boolean, UnityEngine.Vector3)",
          void(Obj*, Obj*, bool, bool, Vec3));
SC_METHOD(DropPlan, PlanAction, "System.Void ExitPlacementMode()", void(Obj*));

// "Log_Legacy", shown as "Log": the only wood in the lists of the two modules.
constexpr int32_t kLog = 78;
// How a module numbers its lists: 1 is the plain way to place, 2 the other one.
constexpr int32_t kPlain = 1, kOther = 2;
constexpr int32_t kItemsEnd = 800;  // the numbers of the things end before that
constexpr int32_t kMostModules = 400;
constexpr double kBetweenLogs = 0.25;  // seconds; it also looks like building

// The logs put up so far, the first one first.
std::vector<std::unique_ptr<ManagedRef>>& Built() {
    static auto* logs = new std::vector<std::unique_ptr<ManagedRef>>();
    return *logs;
}
void Remember(Obj* structure) {
    Obj* log = LastElement(structure);
    if (!unity::Alive(log)) return;
    Built().push_back(std::make_unique<ManagedRef>());
    Built().back()->Set(log);
}

// Leaves the list to those that still stand.
size_t Standing() {
    std::erase_if(Built(), [](const auto& log) {
        return !unity::Alive(log->Get()) || !unity::IsActive(log->Get());
    });
    return Built().size();
}

// Of exactly this class: the module for walls of stone is derived from ours.
Obj* ModuleOf(const ClassRef& cls) {
    Obj* found = nullptr;
    // Asking for the number after the last module is an exception.
    (void)Guarded([&] {
        for (int32_t i = 0; i < kMostModules && !found; ++i) {
            Obj* module = GetModule(i);
            if (!module) return;
            if (Il2CppApi::Get().ClassOf(module) == cls.Get()) found = module;
        }
    });
    if (!found) Fail("the game's building system is not there");
    return found;
}

// One piece for this place. What it became is in the target's Editing.
Obj* PlaceWith(Obj* module, Obj* profile, int32_t way, Obj* target) {
    ManagedRef data;
    data.Set(Il2CppApi::Get().NewObject(PlaceData.Get()));
    InitPlaceData(data.Get(), target, profile, way, 1);
    PlaceAction(module, data.Get());
    return unity::OrNull(StructureOf.Get(Editing.Get(target)));
}
Obj* PlaceLog(const ClassRef& moduleClass, Obj* target) {
    Obj* module = ModuleOf(moduleClass);
    Obj* profile = nullptr;
    if (!ProfileFor(module, ItemById(kLog), kPlain, &profile) || !profile) Fail("the game builds nothing there with a log");
    return PlaceWith(module, profile, kPlain, target);
}
// The same with a log in either way, or with the first thing that will do.
Obj* PlaceAny(const ClassRef& moduleClass, Obj* target) {
    Obj* module = ModuleOf(moduleClass);
    for (int32_t item = kLog; item < kItemsEnd; ++item) {
        Obj* data = ItemById(item);
        for (const int32_t way : {kPlain, kOther}) {
            Obj* profile = nullptr;
            if (!data || !ProfileFor(module, data, way, &profile) || !profile) continue;
            LOGI("autopilot:   with item %d, way %d", item, way);
            return PlaceWith(module, profile, way, target);
        }
    }
    Fail("the game has nothing to build that with");
}

struct Spot {
    Vec3 middle;
    float yaw;  // the way the log points
};

// The game wants a log on the ground to lie on the highest of three points: the
// ground under its middle and under both ends.
float Bed(const Spot& spot, bool anyHeight) {
    const float turn = spot.yaw / 57.29578f;
    const Vec3 half = Vec3{std::sin(turn), 0, std::cos(turn)} * HalfLog();
    return std::max({Ground(spot.middle, anyHeight).y, Ground(spot.middle + half, anyHeight).y,
                     Ground(spot.middle - half, anyHeight).y});
}

// "X Y|ground Z YAW", or "here [METRES] [SIDEWAYS]" with the log across the
// view. *next is the first word after it.
Spot ReadSpot(const Args& a, const Frame& f, size_t* next) {
    if (a.size() > 1 && Same(a[1], "here")) {
        const float away = a.size() > 2 ? Number(a[2]) : 2, aside = a.size() > 3 ? Number(a[3]) : 0;
        const Vec3 forward = Normalized({f.cameraForward.x, 0, f.cameraForward.z});
        const Vec3 right{forward.z, 0, -forward.x};
        Spot spot{f.playerPos + forward * away + right * aside, std::atan2(right.x, right.z) * 57.29578f};
        spot.middle.y = Bed(spot, false);
        *next = 4;
        return spot;
    }
    if (a.size() < 5) Fail("build beam|wall X Y|ground Z YAW [LOGS], or build beam|wall here [METRES] [SIDEWAYS] [LOGS]");
    const bool ground = Same(a[2], "ground");
    Spot spot{{Number(a[1]), ground ? 0 : Number(a[2]), Number(a[3])}, Number(a[4])};
    if (ground) spot.middle.y = Bed(spot, true);
    *next = 5;
    return spot;
}

Obj* PlaceBeam(const Spot& spot) {
    ManagedRef target;
    target.Set(Il2CppApi::Get().NewObject(Target.Get()));
    InitTarget(target.Get());
    const float turn = spot.yaw / 57.29578f;
    SetPosition(target.Get(), spot.middle);
    SetAxis(target.Get(), {std::sin(turn), 0, std::cos(turn)});
    Obj* beam = PlaceLog(BeamModule, target.Get());
    if (!beam) Fail("the game refused the log: both its ends need ground, at most 2 m below and 0.1 m above it");
    Remember(beam);
    LOGI("autopilot:   a log at %s, pointing %.0f", At(spot.middle).c_str(), spot.yaw);
    return beam;
}

// The wall under way: a log on the ground, and the others on top of it.
struct Wall {
    ManagedRef target;
    int left = 0;
};
Wall& TheWall() {
    static auto* wall = new Wall();
    return *wall;
}

void StartWall(Obj* beam, int logs) {
    Wall& wall = TheWall();
    wall.left = logs;
    wall.target.Set(Il2CppApi::Get().NewObject(Target.Get()));
    InitTarget(wall.target.Get());
    Obj* support = Support.Get(wall.target.Get());
    Obj* directions = WallDirections(beam);
    const auto* list = reinterpret_cast<const int32_t*>(Il2CppApi::Get().ArrayData(directions));
    for (size_t i = 0; i < Il2CppApi::Get().ArrayLength(directions); ++i) {
        if (HasWall(beam, list[i])) continue;
        SetStructure(support, beam);
        SetDirection(support, list[i]);
        return;
    }
    Fail("nothing can stand on this log");
}

bool KnownPlan(Obj* action, const std::string& name, Obj** recipe) {
    std::vector<Obj*> objects;
    const std::vector<Named> recipes = RecipeList(CraftingSystem.Get(action), &objects);
    if (recipes.empty()) return false;
    const Named& r = Pick(recipes, name, "building");
    LOGI("autopilot:   %s (%d)", r.name.c_str(), r.id);
    *recipe = objects[static_cast<size_t>(&r - recipes.data())];
    return true;
}

// The action whose plan a script has taken in hand.
ManagedRef& Holding() {
    static auto* action = new ManagedRef();
    return *action;
}

bool Plan(const Args& a, const Frame& f, const Step& s) {
    Obj* action = build::PlaceAction(f.now);
    s.note = "the player cannot build now";
    if (!action || !unity::Alive(CraftingSystem.Get(action))) return false;
    if (Same(a[0], "off")) {
        if (PlanInHand(action)) DropPlan(action);
        Holding().Reset();
        return true;
    }
    if (s.step++ > 0) {
        if (PlanInHand(action)) return true;
        Fail("the game put the plan away at once");
    }
    Obj* recipe = nullptr;
    if (!KnownPlan(action, a[0], &recipe)) Fail("the game has no plans");
    if (PlanInHand(action)) DropPlan(action);
    Holding().Set(action);
    // As the book does it: to be filled with material, not finished; more than
    // one if the player wants; turned the way the player looks.
    TakePlan(action, recipe, false, true, Vec3{0, 0, 0});
    return false;
}

// ---- For scripts that judge by themselves

// What the key E would take or use now, as the game has chosen it; empty when
// there is nothing.
std::string Usable() {
    Obj* thing = unity::OrNull(FocusedThing());
    return thing ? unity::Name(thing) : std::string{};
}

// Waits a moment for it; what is not so by then is a failure.
bool Expect(const Args& a, const Frame& f, const Step& s) {
    if (Same(a[0], "usable")) {
        const std::string thing = Usable();
        s.note = thing.empty() ? "there is nothing for the key E" : "the key E would take " + thing;
        if (Same(a[1], "nothing")) return thing.empty();
        return Lower(thing).find(Lower(a[1])) != std::string::npos;
    }
    if (Same(a[0], "logs")) {
        const size_t there = Standing();
        s.note = std::to_string(there) + " of the logs stand, not " + a[1];
        return there == static_cast<size_t>(std::max(0.0f, Number(a[1])));
    }
    if (!Same(a[0], "plan") || (!Same(a[1], "on") && !Same(a[1], "off"))) Fail(kExpect);
    Obj* action = build::PlaceAction(f.now);
    const bool held = action && PlanInHand(action);
    s.note = held ? "the plan is still in the hand" : "no plan is in the hand";
    return held == Same(a[1], "on");
}

// Flat ground with nothing on it, this far around a point. *at gets the height
// of the ground.
bool IsClear(Vec3* at, float radius) {
    static const int32_t ground = unity::LayerMaskOf({"Terrain"});
    static const int32_t things = unity::LayerMaskOf(
        {"Default", "Water", "TreeWS", "BushWS", "Prop", "BasicCollider", "Blocker", "PickUp", "SmallDynamic"});
    static auto* overlap = new unity::Overlap(4);
    const auto height = [&](float x, float z, float* y) {
        RaycastHit hit{};
        if (!unity::Raycast({x, 1500, z}, {0, -1, 0}, 3000, ground, &hit)) return false;
        *y = hit.point.y;
        return true;
    };
    if (!height(at->x, at->z, &at->y)) return false;
    for (int i = 0; i < 16; ++i) {
        const float turn = static_cast<float>(i) * 0.7853982f, out = i < 8 ? radius : radius / 2;
        const Vec3 p{at->x + std::sin(turn) * out, at->y, at->z + std::cos(turn) * out};
        float y = 0;
        if (!height(p.x, p.z, &y) || std::abs(y - at->y) > 0.1f + radius * 0.03f) return false;
        // Low things, which the sphere below does not reach.
        if (unity::Raycast({p.x, y + 3, p.z}, {0, -1, 0}, 2.7f, things)) return false;
    }
    return overlap->Sphere({at->x, at->y + radius + 0.4f, at->z}, radius, things).empty();
}

// The nearest clearing, in rings around the player. The things of a far place
// may appear only after the player has: so it is looked at again from there.
struct Search {
    Vec3 from, at;
    int ring, spot;
};
constexpr float kRing = 6;  // metres between the rings
constexpr int kMostRings = 60, kSpotsAtOnce = 6;

bool Clearing(const Args& a, const Frame& f, const Step& s) {
    static Search search;
    const float radius = std::clamp(a.empty() ? 5.0f : Number(a[0]), 2.0f, 15.0f);
    if (s.first) {
        search = {f.playerPos, f.playerPos, 0, 0};
        Built().clear();  // a new site: logs are counted from here
    }
    if (f.now < s.retryAt) return false;
    if (s.step == 1) {
        Vec3 here = search.at;
        const bool landed = Distance(f.playerPos, search.at) < 3 && !f.inWater;
        if (landed && IsClear(&here, radius)) {
            LOGI("autopilot:   a clearing at %s, %.0f m away", At(here).c_str(), Distance(here, search.from));
            return true;
        }
        s.step = 0;
    }
    s.note = "no clearing found so far";
    for (int i = 0; i < kSpotsAtOnce; ++i) {
        const int spots = search.ring ? search.ring * 6 : 1;
        const float turn = 6.2831853f * static_cast<float>(search.spot) / static_cast<float>(spots);
        const float out = kRing * static_cast<float>(search.ring);
        search.at = search.from + Vec3{std::sin(turn) * out, 0, std::cos(turn) * out};
        if (++search.spot >= spots) {
            search.spot = 0;
            if (++search.ring > kMostRings) Fail("there is no clearing within " + Fixed(kRing * kMostRings, 0) + " m");
        }
        if (!IsClear(&search.at, radius)) continue;
        GotoPosition(search.at + Vec3{0, 0.3f, 0});
        s.step = 1;
        s.retryAt = f.now + 1.5;
        return false;
    }
    return false;
}

// ---- A gate. The game makes one out of a whole piece of palisade, five logs
// side by side, when the player holds the bar against its upper part
// (PlaceDefensiveWallGateStructureModule.TryStage). So: a post, four logs next
// to it, the bar.
struct GateWork {
    ManagedRef target;
    Vec3 first{}, along{};
    int logs = 0;
};
GateWork& TheGate() {
    static auto* gate = new GateWork();
    return *gate;
}
constexpr int kPalisade = 5;

bool BuildGate(const Args& a, const Frame& f, const Step& s) {
    GateWork& work = TheGate();
    if (s.first) {
        size_t next = 0;
        const Spot spot = ReadSpot(a, f, &next);
        const float turn = spot.yaw / 57.29578f;
        work = {};
        work.along = {std::sin(turn), 0, std::cos(turn)};
        work.first = spot.middle - work.along * 0.8f;
        work.target.Set(Il2CppApi::Get().NewObject(Target.Get()));
        InitTarget(work.target.Get());
        SetPosition(work.target.Get(), work.first);
        SetAxis(work.target.Get(), {work.along.z, 0, -work.along.x});
        Obj* post = PlaceAny(PostModule, work.target.Get());
        if (!post) Fail("the game refused the first log of the palisade");
        Remember(post);
        work.logs = 1;
        return false;
    }
    Obj* target = work.target.Get();
    Obj* standing = unity::OrNull(StructureOf.Get(Editing.Get(target)));
    if (!standing) Fail("the palisade is gone");
    if (work.logs < kPalisade) {
        Obj* last = LastElement(standing);
        if (!last) Fail("the last log of the palisade is gone");
        SetPosition(target, work.first + work.along * (SizeOf(last).x * static_cast<float>(work.logs)));
        Obj* made = PlaceAny(PalisadeModule, target);
        if (!made) Fail("the game refused a log of the palisade");
        Remember(made);
        ++work.logs;
        return false;
    }
    if (!IsCompleted(standing)) Fail("the palisade is not whole after five logs");
    // Seen from in front of its left half, nearer to its last log.
    SetDirection(Editing.Get(target), kBack);
    SetDirection(Support.Get(target), kLeft);
    SetDirection(Support2.Get(target), kLeft);
    SetPosition(target, work.first + work.along * (SizeOf(LastElement(standing)).x * 2));
    Obj* gate = PlaceAny(GateModule, target);
    if (!gate) Fail("the game made no gate of it");
    LOGI("autopilot:   a gate at %s; its handle: look at Construction.DefensiveWallGateInteraction", At(work.first).c_str());
    work = {};
    return true;
}

}  // namespace

bool BuildReady(std::string* error) { return build::StateReady(error) && sc_bindings.Resolve(error); }

std::vector<MoreCommand> BuildCommands() {
    return {
        {"plan", 1, 1, 10, true, &Plan, "plan NAME, plan off"},
        {"clearing", 0, 1, 60, true, &Clearing, "clearing [METRES]"},
        {"expect", 2, 2, 3, true, &Expect, kExpect},
    };
}

bool IsLogWork(const std::string& word) { return Same(word, "beam") || Same(word, "wall") || Same(word, "gate"); }

bool BuildLogs(const Args& a, const Frame& f, const Step& s) {
    if (f.now < s.retryAt) return false;
    s.retryAt = f.now + kBetweenLogs;
    if (Same(a[0], "gate")) return BuildGate(a, f, s);
    if (s.first) {
        size_t next = 0;
        const Spot spot = ReadSpot(a, f, &next);
        const bool wall = Same(a[0], "wall");
        const int logs = !wall ? 0 : a.size() > next ? std::clamp(static_cast<int>(Number(a[next])), 1, 12) : 4;
        Obj* beam = PlaceBeam(spot);
        if (logs) StartWall(beam, logs);
        return !wall;
    }
    Wall& wall = TheWall();
    Obj* target = wall.target.Get();
    Obj* standing = unity::OrNull(StructureOf.Get(Editing.Get(target)));
    if (wall.left > 0 && standing && IsCompleted(standing)) {
        LOGI("autopilot:   the wall is as high as it gets; %d logs less than asked for", wall.left);
        wall.left = 0;
    }
    if (wall.left > 0) {
        Obj* made = PlaceLog(WallModule, target);
        if (!made) Fail("the game refused a log of the wall");
        Remember(made);
        --wall.left;
        return false;
    }
    wall.target.Reset();
    return true;
}

bool BuiltPoint(size_t number, Vec3 eyes, Vec3* point) {
    if (number < 1 || number > Standing()) return false;
    Obj* log = Built()[Built().size() - number]->Get();
    Obj* renderer = unity::GetComponentInChildren(log, Renderer);
    if (!renderer) {
        *point = unity::Position(unity::TransformOf(log));
        return true;
    }
    // Its middle may be behind a log on top of it; its side is not. A lying log
    // is as thick as it is high.
    const Bounds bounds = BoundsOf(renderer);
    const Vec3 to = eyes - bounds.center;
    *point = bounds.center + Normalized({to.x, 0, to.z}) * bounds.extents.y;
    return true;
}

void ForgetBuilding() {
    Built().clear();
    TheWall().target.Reset();
    TheGate() = {};
    Obj* action = unity::OrNull(Holding().Get());
    Holding().Reset();
    if (action && PlanInHand(action)) DropPlan(action);
    build::ForgetState();
}

}  // namespace sc::autopilot
