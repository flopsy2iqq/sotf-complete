#include "life_places.h"

#include "sky_fx.h"

namespace sc::life {
namespace {

SC_BINDINGS("places for animals");
SC_CLASS(WaterUtilities, "Sons.Physics", "WaterUtilities");
// The height of the water under a point, from so many metres above it down; the
// height of the point itself where there is none.
SC_METHOD(CastForWater, WaterUtilities, "static System.Single CastForWaterHeight(UnityEngine.Vector3, System.Single)",
          float(Vec3, float));

SC_CLASS(TreeManager, "Sons.TerrainDetail", "TreeManager");
SC_FIELD(TreesInstance, TreeManager, "static Sons.TerrainDetail.TreeManager _instance", Obj*);
SC_FIELD(TreesFound, TreeManager,
         "System.Collections.Generic.List<Sons.TerrainDetail.WorldObjectLocator> _tempTreeList", Obj*);
SC_METHOD(CountTrees, TreeManager, "System.Int32 GetTreeCountInSphere(UnityEngine.Vector3, System.Single)",
          int32_t(Obj*, Vec3, float));
SC_CLASS(Locator, "Sons.TerrainDetail", "WorldObjectLocator");
SC_FIELD(LocatorPosition, Locator, "UnityEngine.Vector3 _position", Vec3);
SC_FIELD(LocatorScale, Locator, "UnityEngine.Vector3 _scale", Vec3);
SC_FIELD(LocatorState, Locator, "Sons.TerrainDetail.WorldObjectState _worldObjectState", int32_t);
SC_FIELD(LocatorTransform, Locator, "UnityEngine.Transform _currentLodTransform", Obj*);
SC_ENUM(kWhole, "Sons.TerrainDetail.WorldObjectState.Default", 0);
SC_ENUM(kDamaged, "Sons.TerrainDetail.WorldObjectState.Damaged", 2);

SC_CLASS(Entrances, "Sons.Areas", "CaveEntranceManager");
SC_FIELD(CaveSystems, Entrances, "static System.Collections.Generic.List<Sons.Areas.CaveSystem> _caveSystems", Obj*);
SC_CLASS(CaveSystem, "Sons.Areas", "CaveSystem");
SC_FIELD(EntrancesOf, CaveSystem, "System.Collections.Generic.List<Sons.Areas.CaveEntrance> _entrances", Obj*);

}  // namespace

bool PlacesReady(std::string* error) { return Ready(error) && sky::Ready(error) && sc_bindings.Resolve(error); }

float GroundAt(Vec3 at, float other) {
    RaycastHit hit;
    return sky::Below({at.x, at.y, at.z}, 150, 500, &hit) ? hit.point.y : other;
}

bool LandNear(Vec3 at) {
    constexpr Vec3 kLook[] = {{0, 0, 0}, {140, 0, 0}, {-140, 0, 0}, {0, 0, 140}, {0, 0, -140}};
    for (const Vec3 look : kLook)
        if (GroundAt(at + look, -1e9f) > sky::kSea + 0.5f) return true;
    return false;
}

bool WaterAt(Vec3 spot, Water* water) {
    RaycastHit hit;
    if (!sky::Below(spot, 40, 120, &hit)) return false;
    const float height = CastForWater({spot.x, hit.point.y, spot.z}, 40);
    *water = {height, height - hit.point.y};
    return water->depth > 0.1f && height > sky::kSea + 0.5f && InWater({spot.x, height - 0.1f, spot.z});
}

void Treetops(Vec3 around, float radius, size_t most, std::vector<Treetop>* out) {
    out->clear();
    Obj* manager = unity::OrNull(TreesInstance.Get());
    if (!manager || CountTrees(manager, around, radius) <= 0) return;
    for (Obj* tree : unity::ListItems(TreesFound.Get(manager))) {
        if (out->size() >= most) return;
        if (!tree) continue;
        const int32_t state = LocatorState.Get(tree);
        if (state != kWhole && state != kDamaged) continue;
        const Vec3 foot = LocatorPosition.Get(tree);
        if (SqrDistance(foot, around) > radius * radius) continue;
        // One that is only a picture has no mesh to measure.
        float height = 14 * LocatorScale.Get(tree).y;
        Box box;
        if (Obj* shown = unity::OrNull(LocatorTransform.Get(tree)); shown && BoxOf(shown, &box))
            height = box.center.y + std::fabs(box.half[0].y) + std::fabs(box.half[1].y) + std::fabs(box.half[2].y) - foot.y;
        if (height > 6 && height < 60) out->push_back({foot + Vec3{0, height, 0}, height});
    }
}

bool CaveMouth(Vec3 around, float radius, Vec3* at, Vec3* out) {
    float nearest = radius * radius;
    bool found = false;
    for (Obj* system : unity::ListItems(CaveSystems.Get())) {
        if (!unity::Alive(system)) continue;
        for (Obj* entrance : unity::ListItems(EntrancesOf.Get(system))) {
            if (!unity::Alive(entrance)) continue;
            const Vec3 place = unity::Position(unity::TransformOf(entrance));
            const float distance = SqrDistance(place, around);
            if (distance >= nearest) continue;
            nearest = distance;
            found = true;
            *at = place;
        }
    }
    if (!found) return false;
    float lowest = 1e9f;
    for (int i = 0; i < 8; ++i) {
        const Vec3 way = sky::Direction(45.0f * static_cast<float>(i), 0);
        const float ground = GroundAt(*at + way * 12.0f, at->y);
        if (ground < lowest) {
            lowest = ground;
            *out = way;
        }
    }
    return true;
}

}  // namespace sc::life
