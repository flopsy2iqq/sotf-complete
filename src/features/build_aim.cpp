#include "build_aim.h"

#include <algorithm>
#include <vector>

#include "bind.h"
#include "unity.h"

namespace sc::build {
namespace {

SC_BINDINGS("building: aim");
SC_CLASS(Physics, "UnityEngine", "Physics");
SC_METHOD(CastAll, Physics,
          "static System.Int32 RaycastNonAlloc(UnityEngine.Vector3, UnityEngine.Vector3, UnityEngine.RaycastHit[], "
          "System.Single, System.Int32, UnityEngine.QueryTriggerInteraction)",
          int32_t(Vec3, Vec3, Obj*, float, int32_t, int32_t));
SC_METHOD(CastTube, Physics,
          "static System.Int32 SphereCastNonAlloc(UnityEngine.Vector3, System.Single, UnityEngine.Vector3, "
          "UnityEngine.RaycastHit[], System.Single, System.Int32, UnityEngine.QueryTriggerInteraction)",
          int32_t(Vec3, float, Vec3, Obj*, float, int32_t, int32_t));
SC_ENUM(kCollide, "UnityEngine.QueryTriggerInteraction.Collide", 2);
SC_CLASS(HitClass, "UnityEngine", "RaycastHit");
SC_CLASS(Collider, "UnityEngine", "Collider");
SC_METHOD(IsTrigger, Collider, "System.Boolean get_isTrigger()", bool(Obj*));
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_CLASS(Structure, "Construction", "Structure");
SC_CLASS(StructureElement, "Construction", "StructureElement");
SC_CLASS(ScrewStructure, "Sons.Crafting.Structures", "IScrewStructure");
SC_CLASS(CraftingNode, "Sons.Crafting.Structures", "StructureCraftingNode");

constexpr float kReach = 4.0f;   // farther than the game reaches: what matters is who comes first
constexpr int32_t kMostHits = 48;
constexpr float kTube = 0.1f;          // metres beside the line; the game takes 0.2
constexpr float kNotBehind = 0.3f;     // beside means at the same depth, not on something farther back
constexpr float kClearly = 0.5f;       // of two, one has to be at half the distance of the other

struct State {
    uint64_t frame = 0;
    bool cave = false;
    ManagedRef camera;
    int32_t mask = 0, caveMask = 0, terrain = -1;

    ManagedRef hits;
    bool cached = false;
    uint64_t cachedFrame = 0;
    Vec3 origin{}, forward{};
    Aim aim;

    // Answers that take a search and stay true for the same object.
    int32_t seenId = 0;
    bool seen = false;
    int32_t solidId = 0;
    bool solid = false;
};
State& S() {
    static State state;
    return state;
}

// Something without any picture is no obstacle for the eye: the game has
// invisible walls and helpers on the same layers.
bool CanBeSeen(Obj* collider) {
    State& s = S();
    const int32_t id = unity::InstanceId(collider);
    if (id != s.seenId) {
        s.seenId = id;
        s.seen = unity::GetComponentInParent(collider, Renderer) != nullptr;
        if (!s.seen) {
            Obj* parent = unity::Parent(unity::TransformOf(collider));
            s.seen = unity::GetComponentInChildren(parent ? parent : collider, Renderer) != nullptr;
        }
    }
    return s.seen;
}

// A few things have no solid collider, only the zone that makes them usable.
// For all others that zone is air.
bool HasSolid(Obj* thing) {
    State& s = S();
    const int32_t id = unity::InstanceId(thing);
    if (id != s.solidId) {
        s.solidId = id;
        s.solid = false;
        for (Obj* c : unity::GetComponentsInChildren(thing, Collider))
            if (!IsTrigger(c)) s.solid = true;
    }
    return s.solid;
}

// Whether the hit counts, and what it is. When not, *zone may get the thing
// whose zone it was.
bool Judge(const RaycastHit& hit, Aim* out, Obj** zone = nullptr) {
    Obj* collider = unity::HitCollider(hit);
    if (!collider) return false;
    Aim a;
    a.known = true;
    a.collider = collider;
    a.point = hit.point;
    a.distance = hit.distance;
    if (unity::Layer(collider) == S().terrain) {
        *out = a;
        return true;
    }
    const bool trigger = IsTrigger(collider);
    a.structure = unity::GetComponentInParent(collider, Structure);
    if (a.structure) {
        // Pieces as thin as a stick carry a trigger instead of a solid
        // collider, on the piece itself.
        a.element = trigger ? unity::GetComponent(collider, StructureElement)
                            : unity::GetComponentInParent(collider, StructureElement);
        if (trigger && HasSolid(a.element ? a.element : a.structure)) return false;
    } else {
        a.crafted = unity::GetComponentInParent(collider, ScrewStructure);
        if (trigger && (!a.crafted || HasSolid(a.crafted))) {
            if (zone && !*zone) *zone = a.crafted;
            return false;
        }
    }
    // The pale plan of something not built yet is looked through.
    if (!a.Piece() && (unity::GetComponentInParent(collider, CraftingNode) || !CanBeSeen(collider))) return false;
    *out = a;
    return true;
}

std::span<RaycastHit> Sorted(int32_t count) {
    auto hits = unity::ArrayItems<RaycastHit>(S().hits.Get());
    hits = hits.first(static_cast<size_t>(std::clamp(count, 0, static_cast<int32_t>(hits.size()))));
    std::sort(hits.begin(), hits.end(),
              [](const RaycastHit& a, const RaycastHit& b) { return a.distance < b.distance; });
    return hits;
}
int32_t Mask() { return S().cave ? S().caveMask : S().mask; }

// The first thing on the line that counts.
Aim First(Vec3 origin, Vec3 direction) {
    State& s = S();
    if (!s.hits) s.hits.Set(Il2CppApi::Get().NewArray(HitClass.Get(), kMostHits));
    Aim best;
    best.known = true;
    Obj* zone = nullptr;
    for (const RaycastHit& hit : Sorted(CastAll(origin, direction, s.hits.Get(), kReach, Mask(), kCollide)))
        if (Judge(hit, &best, &zone)) break;
    best.zone = zone;
    return best;
}

// The one piece beside the crosshair, when it is clear which. centre is what
// lies in the crosshair itself: nothing, or something that is no piece.
Aim Beside(Vec3 origin, Vec3 forward, const Aim& centre) {
    const float reach = (centre.collider ? std::min(centre.distance + kNotBehind, kReach) : kReach) + kTube;
    struct Near {
        Aim aim;
        float off;
    };
    std::vector<Near> pieces;
    // From a little behind, or what touches the sphere at the start is lost.
    for (const RaycastHit& hit :
         Sorted(CastTube(origin - forward * kTube, kTube, forward, S().hits.Get(), reach, Mask(), kCollide))) {
        Near n;
        if (hit.distance <= 0 || !Judge(hit, &n.aim) || !n.aim.Piece()) continue;
        const Vec3 to = hit.point - origin;
        const float along = Dot(to, forward);
        if (along <= 0) continue;
        n.off = Length(to - forward * along);
        const auto same = [&](const Near& o) {
            return o.aim.structure == n.aim.structure && o.aim.crafted == n.aim.crafted;
        };
        const auto known = std::find_if(pieces.begin(), pieces.end(), same);
        if (known == pieces.end()) pieces.push_back(n);
        else if (n.off < known->off) *known = n;
    }
    std::sort(pieces.begin(), pieces.end(), [](const Near& a, const Near& b) { return a.off < b.off; });
    if (pieces.empty() || (pieces.size() > 1 && pieces[0].off > pieces[1].off * kClearly)) return centre;
    // Seen from here, and not only touched around a corner.
    const Aim& nearest = pieces[0].aim;
    Aim seen = First(origin, Normalized(nearest.point - origin));
    if (seen.structure != nearest.structure || seen.crafted != nearest.crafted) return centre;
    seen.beside = true;
    return seen;
}

}  // namespace

bool AimReady(std::string* error) {
    if (!unity::Ready(error) || !sc_bindings.Resolve(error)) return false;
    State& s = S();
    s.mask = unity::LayerMaskOf({"Default", "Prop", "BasicCollider", "Terrain"});
    // Under the ground the terrain is overhead, and the rock has a layer of its own.
    s.caveMask = unity::LayerMaskOf({"Default", "Prop", "BasicCollider", "CullingFar"});
    const auto ground = static_cast<uint32_t>(unity::LayerMaskOf({"Terrain"}));
    for (int32_t i = 0; i < 32; ++i)
        if (ground == 1u << i) s.terrain = i;
    return true;
}

void NewFrame(const Frame& frame) {
    State& s = S();
    if (s.frame == frame.number && s.camera) return;
    s.frame = frame.number;
    s.cave = frame.inCave;
    if (s.camera.Get() != frame.cameraTransform) s.camera.Set(frame.cameraTransform);
}

const Aim& Look() {
    State& s = S();
    Obj* camera = unity::OrNull(s.camera.Get());
    if (!camera) {
        s.aim = {};
        s.cached = false;
        return s.aim;
    }
    // The picture is drawn from the camera, not from the head without its
    // sway, which is where the game's own search starts.
    const Vec3 origin = unity::Position(camera);
    const Vec3 forward = Forward(unity::Rotation(camera));
    const auto same = [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
    if (s.cached && s.cachedFrame == s.frame && same(origin, s.origin) && same(forward, s.forward)) return s.aim;
    s.cached = true;
    s.cachedFrame = s.frame;
    s.origin = origin;
    s.forward = forward;
    s.aim = First(origin, forward);
    if (!s.aim.Piece()) s.aim = Beside(origin, forward, s.aim);
    return s.aim;
}

void ForgetAim() {
    State& s = S();
    s.camera.Reset();
    s.hits.Reset();
    s.aim = {};
    s.cached = false;
    s.seenId = s.solidId = 0;
}

}  // namespace sc::build
