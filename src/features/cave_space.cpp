#include "cave_space.h"

namespace sc::cave {
namespace {

SC_BINDINGS("places in caves");
SC_CLASS(Entrances, "Sons.Areas", "CaveEntranceManager");
SC_FIELD(AreaNow, Entrances, "static Sons.Areas.AreaMask _currentAreaLocal", int32_t);
SC_FIELD(CaveSystems, Entrances, "static System.Collections.Generic.List<Sons.Areas.CaveSystem> _caveSystems", Obj*);
SC_CLASS(CaveSystem, "Sons.Areas", "CaveSystem");
SC_FIELD(EntrancesOf, CaveSystem, "System.Collections.Generic.List<Sons.Areas.CaveEntrance> _entrances", Obj*);
SC_ENUM(kCaveA, "Sons.Areas.AreaMask.CaveA", 2);
SC_ENUM(kCaveB, "Sons.Areas.AreaMask.CaveB", 4);
SC_ENUM(kCaveC, "Sons.Areas.AreaMask.CaveC", 8);
SC_ENUM(kCaveD, "Sons.Areas.AreaMask.CaveD", 16);
SC_ENUM(kCaveF, "Sons.Areas.AreaMask.CaveF", 64);
SC_ENUM(kCaveG, "Sons.Areas.AreaMask.CaveG", 128);

SC_CLASS(WaterUtilities, "Sons.Physics", "WaterUtilities");
// The height of the water under a point, from so many metres above it down; the
// height of the point itself where there is none.
SC_METHOD(CastForWater, WaterUtilities, "static System.Single CastForWaterHeight(UnityEngine.Vector3, System.Single)",
          float(Vec3, float));

constexpr int32_t kRock = kCaveA | kCaveB | kCaveC | kCaveD | kCaveF | kCaveG;

// The walls of the caves are colliders of the layer BasicCollider. Animals and
// people are on others, so nobody can be looked up by where drops fall.
int32_t Walls() {
    static const int32_t mask = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
    return mask;
}

}  // namespace

bool AreaReady(std::string* error) { return sc_bindings.Resolve(error); }
bool Ready(std::string* error) { return life::Ready(error) && AreaReady(error); }

bool InRock(const Frame& frame) {
    if (!frame.InWorld() || !frame.inCave) return false;
    const int32_t area = AreaNow.Get();
    return (area & kRock) != 0 && (area & ~kRock) == 0;
}

float ToMouth(Vec3 at, float most) {
    float nearest = most * most;
    for (Obj* system : unity::ListItems(CaveSystems.Get())) {
        if (!unity::Alive(system)) continue;
        for (Obj* entrance : unity::ListItems(EntrancesOf.Get(system)))
            if (unity::Alive(entrance))
                nearest = std::min(nearest, SqrDistance(unity::Position(unity::TransformOf(entrance)), at));
    }
    return std::sqrt(nearest);
}

bool Look(const Frame& frame, life::Dice& dice, float from, float to, Spot* spot) {
    Vec3 way = dice.Sideways();
    const Vec3 level{frame.cameraForward.x, 0, frame.cameraForward.z};
    if (dice.Next() < 0.5f && Length(level) > 0.2f) {
        const float turn = dice.Around(0.8f), c = std::cos(turn), s = std::sin(turn);
        const Vec3 ahead = Normalized(level);
        way = {ahead.x * c + ahead.z * s, 0, ahead.z * c - ahead.x * s};
    }
    way = Normalized(way + Vec3{0, dice.Around(0.14f), 0});
    RaycastHit hit{};
    const bool wall = unity::Raycast(frame.cameraPos, way, to + kRoom, Walls(), &hit);
    const float free = wall ? hit.distance : to + kRoom;
    const float away = std::min(dice.In(from, to), free - 0.25f);
    if (away < from) return false;
    spot->air = frame.cameraPos + way * away;
    spot->room = std::min(free - away, kRoom);
    if (!unity::Raycast(spot->air, {0, -1, 0}, 12, Walls(), &hit) || hit.normal.y < 0.35f) return false;
    spot->floor = hit.point;
    spot->water = life::InWater(hit.point);
    if (spot->water) {
        const float height = CastForWater(hit.point, spot->air.y - hit.point.y);
        if (height > spot->air.y - 0.2f) return false;  // the eye is all but in it
        spot->floor.y = std::max(height, hit.point.y);
    }
    return true;
}

bool Ceiling(Vec3 from, float most, Vec3* at) {
    RaycastHit hit{};
    if (!unity::Raycast(from, {0, 1, 0}, most, Walls(), &hit)) return false;
    *at = hit.point;
    return true;
}

}  // namespace sc::cave
