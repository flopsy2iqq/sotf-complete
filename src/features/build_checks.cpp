#include "build_checks.h"

#include <algorithm>
#include <cmath>

#include "bind.h"
#include "clock.h"
#include "events.h"
#include "guard.h"
#include "log.h"

namespace sc::build {
namespace {

SC_BINDINGS("building: checks");
SC_CLASS(Place, "TheForest.Player.Actions", "PlayerStructurePlaceAction.SinglePlaceOperation");
SC_METHOD(SpaceIsValid, Place,
          "System.Boolean CheckIfPlacementSpaceIsValid(Sons.Crafting.Structures.StructureCraftingNode, System.Single)",
          bool(Obj*, Obj*, float));
SC_METHOD(MayIgnore, Place,
          "System.Boolean <CheckIfPlacementSpaceIsValid>g__TryPassOverlappingCollidersFilter|75_0(UnityEngine.Collider, "
          "System.Boolean, System.Collections.Generic.IReadOnlyList<System.Int32>)",
          bool(Obj*, Obj*, bool, Obj*));
SC_FIELD(Threshold, Place, "System.Single _placementBoundsThreshold", float);
SC_FIELD(TargetRoot, Place, "UnityEngine.Transform _placementTargetRoot", Obj*);
SC_FIELD(TargetTree, Place, "UnityEngine.Transform <TargetTree>k__BackingField", Obj*);
SC_FIELD(DynamicParent, Place, "Construction.Utils.DynamicObject _dynamicParent", Obj*);
SC_FIELD(Recipe, Place, "Sons.Crafting.Structures.StructureRecipe _recipe", Obj*);
SC_FIELD(DynamicRecipe, Place, "Sons.Crafting.Structures.StructureRecipe _dynamicOverrideRecipe", Obj*);
SC_FIELD(ScrewRecipe, Place, "Sons.Crafting.Structures.StructureRecipe _screwOverrideRecipe", Obj*);
SC_FIELD(FreeRecipe, Place, "Sons.Crafting.Structures.StructureRecipe _freeformOverrideRecipe", Obj*);
SC_CLASS(RecipeClass, "Sons.Crafting.Structures", "StructureRecipe");
SC_FIELD(Anchor, RecipeClass, "Sons.Crafting.Structures.StructureRecipe.AnchorType _anchor", int32_t);
SC_ENUM(kStandsOnIt, "Sons.Crafting.Structures.StructureRecipe.AnchorType.Bottom", 0);
SC_CLASS(Node, "Sons.Crafting.Structures", "StructureCraftingNode");
SC_FIELD(OffsetProvider, Node, "Sons.Crafting.Structures.GroundOffsetProviderBase <GroundOffsetProvider>k__BackingField", Obj*);
SC_FIELD(PresenceProvider, Node, "Sons.Crafting.Structures.GroundOffsetProvider <GroundPresenceProvider>k__BackingField", Obj*);
SC_CLASS(GroundProvider, "Sons.Crafting.Structures", "GroundOffsetProvider");
SC_METHOD(GroundUnderAnchors, GroundProvider, "System.Boolean CheckGroundAtAnchors()", bool(Obj*));

SC_CLASS(OnGround, "Construction", "PlaceOnGroundModule");
SC_METHOD(SceneryOverlaps, OnGround,
          "static System.Boolean <CheckForInvalidPlacement>g__CheckForSceneryOverlaps|23_0(UnityEngine.Vector3, "
          "UnityEngine.Quaternion, UnityEngine.Vector3)",
          bool(Vec3, Quat, Vec3));
SC_METHOD(TooClose, OnGround,
          "System.Boolean <CheckForInvalidPlacement>g__CheckForStructureProximity|23_1(Construction.TargetInfo, "
          "UnityEngine.Vector3, UnityEngine.Quaternion, UnityEngine.Vector3)",
          bool(Obj*, Obj*, Vec3, Quat, Vec3));
SC_CLASS(TargetInfo, "Construction", "TargetInfo");
SC_METHOD(GetSupport, TargetInfo, "Construction.TargetInfo.Structures GetSupport(System.Int32)", Obj*(Obj*, int32_t));
SC_CLASS(Structures, "Construction", "TargetInfo.Structures");
SC_FIELD(StructureOf, Structures, "Construction.Structure <Structure>k__BackingField", Obj*);

SC_CLASS(Physics, "UnityEngine", "Physics");
SC_METHOD(OverlapBox, Physics,
          "static System.Int32 OverlapBoxNonAlloc(UnityEngine.Vector3, UnityEngine.Vector3, UnityEngine.Collider[], "
          "UnityEngine.Quaternion, System.Int32, UnityEngine.QueryTriggerInteraction)",
          int32_t(Vec3, Vec3, Obj*, Quat, int32_t, int32_t));
SC_ENUM(kNoTriggers, "UnityEngine.QueryTriggerInteraction.Ignore", 1);
SC_CLASS(Collider, "UnityEngine", "Collider");
SC_METHOD(BodyOf, Collider, "UnityEngine.Rigidbody get_attachedRigidbody()", Obj*(Obj*));
SC_METHOD(BoundsOf, Collider, "UnityEngine.Bounds get_bounds()", Bounds(Obj*));
SC_CLASS(Rigidbody, "UnityEngine", "Rigidbody");
SC_METHOD(IsKinematic, Rigidbody, "System.Boolean get_isKinematic()", bool(Obj*));
SC_CLASS(Component, "UnityEngine", "Component");
SC_METHOD(HasTag, Component, "System.Boolean CompareTag(System.String)", bool(Obj*, Obj*));

SC_CLASS(Structure, "Construction", "Structure");
SC_CLASS(ScrewStructure, "Sons.Crafting.Structures", "IScrewStructure");
SC_CLASS(Foliage, "Sons.Gameplay", "BurnableFoliage");
SC_CLASS(PickUp, "Sons.Gameplay", "PickUp");
SC_CLASS(GameTag, "Endnight.Physics", "GameObjectTag");

constexpr float kSmall = 0.35f;        // m, the longest side of a stone one may build over
constexpr float kLoose = 0.7f;         // of something that lies about and can be pushed
constexpr float kNear = 0.12f, kFar = 0.25f;  // m, the two rings of places next to the one aimed at
constexpr int kRing = 8;
constexpr int kTriesPerFrame = 3;
constexpr float kLevel = 0.06f;        // m the ground may differ there
constexpr float kSameSlope = 0.98f;    // cosine
constexpr int32_t kMostColliders = 32;
// Seconds an answer counts. The game asks on every frame; a feature may ask for
// the answer less often than that, so ticks alone are no measure. But when a frame
// takes longer than this, the answer of the last one still counts.
constexpr double kFresh = 0.2;

struct State {
    bool helping = false, watching = false;
    Help help;

    ManagedRef blocker;
    InTheWay what = InTheWay::kNothing;
    double blockedAt = -1e9;  // RealSeconds
    uint32_t ticks = 0, blockedOn = 0;  // of the feature that watches

    ManagedRef found;  // Collider[]
    int32_t water = 0, blockerLayer = 0, terrain = 0, tree = 0, pickUp = 0;
    int32_t scenery = 0, forbidden = 0, prop = 0, ground = 0;

    // The place next to the one aimed at.
    Vec3 aimed{}, shift{};
    int32_t node = 0;
    int next = 0, left = 0;
    bool shifted = false;
    float by = 0;
    double shiftedAt = -1e9;
};
State& S() {
    static State state;
    return state;
}

events::Hook<bool(Obj*, Obj*, float)> space;
events::Hook<bool(Obj*, Obj*, bool, Obj*)> filter;
events::Hook<bool(Vec3, Quat, Vec3)> scenery;
events::Hook<bool(Obj*, Obj*, Vec3, Quat, Vec3)> proximity;

// ---- What counts as in the way

bool IsBuilding(Obj* collider) {
    return unity::GetComponentInParent(collider, Structure) || unity::GetComponentInParent(collider, ScrewStructure) ||
           unity::GetComponentInParent(collider, Node);
}

// Something a person would brush aside, or build over without a thought.
bool Trifle(Obj* collider) {
    const State& s = S();
    const int32_t layer = unity::Layer(collider);
    if (layer == s.water || layer == s.blockerLayer || layer == s.terrain || layer == s.tree) return false;
    if (IsBuilding(collider)) return false;
    if (unity::GetComponentInParent(collider, Foliage)) return true;
    const Bounds box = BoundsOf(collider);
    const float longest = 2 * std::max({box.extents.x, box.extents.y, box.extents.z});
    if (longest <= kSmall) return true;
    Obj* body = unity::OrNull(BodyOf(collider));
    if (body && IsKinematic(body)) return false;
    // A log that was thrown down weighs much, but it is there to be taken.
    if (body && unity::GetComponentInParent(collider, PickUp)) return true;
    return longest <= kLoose && (body || layer == s.pickUp);
}

void Remember(Obj* collider) {
    State& s = S();
    if (!s.watching) return;
    s.blocker.Set(collider);
    s.blockedAt = RealSeconds();
    s.blockedOn = s.ticks;
    const int32_t layer = collider ? unity::Layer(collider) : -1;
    s.what = layer == s.blockerLayer ? InTheWay::kForbidden
             : collider && IsBuilding(collider) ? InTheWay::kBuilding
                                                : InTheWay::kThing;
}

std::span<Obj* const> InBox(Vec3 centre, Quat rotation, Vec3 size, int32_t mask) {
    State& s = S();
    if (!s.found) s.found.Set(Il2CppApi::Get().NewArray(Collider.Get(), kMostColliders));
    Obj* array = s.found.Get();
    const int32_t n = OverlapBox(centre, size * 0.5f, array, rotation, mask, kNoTriggers);
    return unity::ArrayItems<Obj*>(array).first(static_cast<size_t>(std::clamp(n, 0, kMostColliders)));
}

template <class F>
void Checked(F&& work) {
    const GuardResult result = Guarded(work);
    if (!result) LOG_LIMITED(Warn, 3, "building: a check was left to the game: %s", result.what.c_str());
}

// ---- Crafted things

bool OnFilter(Obj* self, Obj* collider, bool foundation, Obj* tags, const void* method) {
    bool passes = filter.Original()(self, collider, foundation, tags, method);
    const State& s = S();
    if (passes || !(s.helping || s.watching)) return passes;
    Checked([&] {
        // A recipe that names what it must not touch means it.
        const bool named = tags && unity::GetComponentInParent(collider, GameTag);
        if (s.helping && s.help.looseThings && !foundation && !named && Trifle(collider)) passes = true;
        else Remember(collider);
    });
    return passes;
}

struct Ground {
    bool there = false;
    Vec3 point{}, normal{};
    Obj* owner = nullptr;  // the building one stands on; nullptr: the earth, a rock
};
Ground Under(Vec3 at) {
    RaycastHit hit{};
    Ground g;
    if (!unity::Raycast(at + Vec3{0, 0.4f, 0}, {0, -1, 0}, 0.8f, S().ground, &hit)) return g;
    Obj* collider = unity::HitCollider(hit);
    if (!collider || unity::GetComponentInParent(collider, Node)) return g;
    g.there = true;
    g.point = hit.point;
    g.normal = hit.normal;
    g.owner = unity::GetComponentInParent(collider, Structure);
    if (!g.owner) g.owner = unity::GetComponentInParent(collider, ScrewStructure);
    return g;
}

// Whether the thing may stand a little to the side: same height, same slope,
// same floor, and the ground the game wants under its corners is there too.
bool Fits(Obj* operation, Obj* node, float height, Vec3 aimed, const Ground& here, Vec3 shift, const void* method) {
    const Ground there = Under(aimed + shift);
    if (!there.there || there.owner != here.owner || std::fabs(there.point.y - here.point.y) > kLevel ||
        Dot(there.normal, here.normal) < kSameSlope)
        return false;
    Vec3 to = aimed + shift;
    // Without feet that find the ground themselves it is put on it here.
    if (!unity::OrNull(OffsetProvider.Get(node))) to.y += there.point.y - here.point.y;
    Obj* root = TargetRoot.Get(operation);
    unity::SetPose(root, to, unity::Rotation(root));
    Obj* anchors = unity::OrNull(PresenceProvider.Get(node));
    return (!anchors || GroundUnderAnchors(anchors)) && space.Original()(operation, node, height, method);
}

bool FindPlace(Obj* operation, Obj* node, float height, const void* method) {
    State& s = S();
    Obj* recipe = nullptr;
    for (const auto* field : {&DynamicRecipe, &ScrewRecipe, &FreeRecipe, &Recipe})
        if (!recipe) recipe = unity::OrNull(field->Get(operation));
    Obj* root = unity::OrNull(TargetRoot.Get(operation));
    // What hangs on a wall or a tree, or rides on a raft, stays where it is.
    if (!recipe || !root || Anchor.Get(recipe) != kStandsOnIt || unity::OrNull(TargetTree.Get(operation)) ||
        unity::OrNull(DynamicParent.Get(operation)))
        return false;
    const Vec3 aimed = unity::Position(root);
    const Ground here = Under(aimed);
    if (!here.there) return false;

    const int32_t id = unity::InstanceId(node);
    if (id != s.node || Distance(aimed, s.aimed) > 0.05f) {
        s.node = id;
        s.aimed = aimed;
        s.next = 0;
        s.left = 2 * kRing;  // a new spot: every place gets one try
    }
    if (s.shifted && Fits(operation, node, height, aimed, here, s.shift, method)) return true;
    s.shifted = false;
    for (int i = 0; i < kTriesPerFrame && s.left > 0; ++i, --s.left, ++s.next) {
        const float angle = 6.2831853f * static_cast<float>(s.next % kRing) / kRing;
        const float reach = s.next < kRing ? kNear : kFar;
        const Vec3 shift{std::sin(angle) * reach, 0, std::cos(angle) * reach};
        if (!Fits(operation, node, height, aimed, here, shift, method)) continue;
        s.shift = shift;
        s.shifted = true;
        s.left = 2 * kRing;
        s.next = 0;
        return true;
    }
    unity::SetPose(root, aimed, unity::Rotation(root));
    return false;
}

bool OnSpace(Obj* self, Obj* node, float height, const void* method) {
    State& s = S();
    if (space.Original()(self, node, height, method)) {
        s.shifted = false;
        return true;
    }
    if (!s.helping) return false;
    // What is in the way is what was in the way here, not next to it.
    const InTheWay what = s.what;
    const double at = s.blockedAt;
    ManagedRef blocker;
    blocker.Set(s.blocker.Get());

    bool fits = false;
    const float threshold = Threshold.Get(self);
    Obj* root = unity::OrNull(TargetRoot.Get(self));
    const Vec3 aimed = root ? unity::Position(root) : Vec3{};
    const GuardResult result = Guarded([&] {
        Threshold.Set(self, std::min(threshold + s.help.slimmer, 0.3f));
        fits = space.Original()(self, node, height, method);
        if (fits) s.shifted = false;
        else if (s.help.shift) fits = FindPlace(self, node, height, method);
    });
    Threshold.Set(self, threshold);
    if (!result) {
        fits = s.shifted = false;
        if (unity::Alive(root)) unity::SetPose(root, aimed, unity::Rotation(root));
        LOG_LIMITED(Warn, 3, "building: a check was left to the game: %s", result.what.c_str());
    }
    if (fits) {
        s.what = InTheWay::kNothing;
        s.by = s.shifted ? Length(s.shift) : 0;
        s.shiftedAt = RealSeconds();
        LOG_LIMITED(Info, 1, "build_help: the first thing that would not have fitted does, %.0f cm aside", s.by * 100);
    } else {
        s.what = what;
        s.blockedAt = at;
        s.blocker.Set(blocker.Get());
    }
    return fits;
}

// ---- Logs on the ground

bool OnScenery(Vec3 at, Quat rotation, Vec3 size, const void* method) {
    bool blocked = scenery.Original()(at, rotation, size, method);
    const State& s = S();
    if (!blocked || !(s.helping || s.watching)) return blocked;
    Checked([&] {
        Obj* first = nullptr;
        // Zones where the game forbids building are asked in full.
        for (Obj* c : InBox(at, rotation, size, s.forbidden))
            if (!first) first = c;
        if (!first) {
            const Vec3 box = s.helping ? size * (1 - s.help.slimmer) : size;
            Obj* tag = Il2CppApi::Get().NewString("UnderfootRock");
            for (Obj* c : InBox(at, rotation, box, s.scenery)) {
                if (first || HasTag(c, tag) || (s.helping && s.help.looseThings && Trifle(c))) continue;
                first = c;
            }
        }
        if (first) Remember(first);
        else if (s.helping) blocked = false;
    });
    return blocked;
}

bool OnProximity(Obj* self, Obj* target, Vec3 at, Quat rotation, Vec3 size, const void* method) {
    const State& s = S();
    if (!proximity.Original()(self, target, at, rotation, size, method)) return false;
    if (s.helping && !proximity.Original()(self, target, at, rotation, size * (1 - s.help.slimmer), method)) return false;
    if (s.watching)
        Checked([&] {
            Obj* first = nullptr;
            for (Obj* c : InBox(at, rotation, size, s.prop)) {
                Obj* structure = first ? nullptr : unity::GetComponentInParent(c, Structure);
                if (!structure) continue;
                bool support = false;
                for (int32_t i = 1; i <= 4; ++i) {
                    Obj* side = GetSupport(target, i);
                    support |= side && StructureOf.Get(side) == structure;
                }
                if (!support) first = c;
            }
            Remember(first);
            S().what = InTheWay::kBuilding;
        });
    return true;
}

}  // namespace

bool ChecksReady(std::string* error) {
    if (!unity::Ready(error) || !sc_bindings.Resolve(error)) return false;
    State& s = S();
    const auto number = [](const char* name) {
        const auto mask = static_cast<uint32_t>(unity::LayerMaskOf({name}));
        for (int32_t i = 0; i < 32; ++i)
            if (mask == 1u << i) return i;
        return -1;
    };
    s.water = number("Water");
    s.blockerLayer = number("Blocker");
    s.terrain = number("Terrain");
    s.tree = number("TreeWS");
    s.pickUp = number("PickUp");
    s.scenery = unity::LayerMaskOf({"Default", "BasicCollider"});
    s.forbidden = unity::LayerMaskOf({"Blocker"});
    s.prop = unity::LayerMaskOf({"Prop"});
    s.ground = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
    return true;
}

bool PlaceChecks(std::string* error) {
    static void* placedOn = nullptr;
    if (space.Placed() && placedOn == SpaceIsValid.Address()) return true;
    // Another game: only in the tests.
    space.Remove();
    filter.Remove();
    scenery.Remove();
    proximity.Remove();
    // Hooks, because the answers are used at once, to colour the preview and to
    // take or refuse the key, and are kept nowhere with their reason.
    if (!space.Place(SpaceIsValid, &OnSpace, "a second look when a crafted thing does not fit", error) ||
        !filter.Place(MayIgnore, &OnFilter, "which collider is in the way is known only here", error) ||
        !scenery.Place(SceneryOverlaps, &OnScenery, "a second look when a log does not fit", error) ||
        !proximity.Place(TooClose, &OnProximity, "a second look when a log is too close to a building", error))
        return false;
    placedOn = SpaceIsValid.Address();
    return true;
}

void SetHelp(const Help* help) {
    State& s = S();
    s.helping = help != nullptr;
    if (help) s.help = *help;
    else s.shifted = false;
}
void SetWatching(bool on) {
    S().watching = on;
    ++S().ticks;
}

Refusal LastRefusal() {
    const State& s = S();
    if (s.what == InTheWay::kNothing) return {};
    if (RealSeconds() - s.blockedAt > kFresh && s.ticks - s.blockedOn > 1) return {};
    return {s.what, unity::OrNull(s.blocker.Get())};
}
float ShiftedBy() {
    const State& s = S();
    return RealSeconds() - s.shiftedAt <= kFresh ? s.by : 0;
}

void ForgetChecks() {
    State& s = S();
    s.blocker.Reset();
    s.found.Reset();
    s.what = InTheWay::kNothing;
    s.shifted = false;
    s.node = 0;
    s.by = 0;
}

}  // namespace sc::build
