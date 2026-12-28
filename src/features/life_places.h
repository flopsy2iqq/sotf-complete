#pragma once
// Places for animals: water, land, treetops and the mouths of caves.
#include "life_fx.h"

namespace sc::life {

bool PlacesReady(std::string* error);  // for FeatureInfo::needs

// Whether there is land within about 150 m: nothing of the island lives over the
// open sea. Five rays; ask when something begins, not on every tick.
bool LandNear(Vec3 at);
// The height of the ground or of what stands on it, seen from high above; `other`
// where the game has nothing to hit.
float GroundAt(Vec3 at, float other);

struct Water {
    float height = 0, depth = 0;
};
// Water of the island under a spot, not the sea: a lake, a pond or a river.
bool WaterAt(Vec3 spot, Water* water);
// Deep enough for fish.
inline bool LakeAt(Vec3 spot, Water* water) { return WaterAt(spot, water) && water->depth > 0.7f; }

struct Treetop {
    Vec3 at;       // of the highest branches
    float height;  // of the tree
};
// The living trees within radius of a point, at most `most`. Allocates nothing.
void Treetops(Vec3 around, float radius, size_t most, std::vector<Treetop>* out);

// The entrance to a cave that is nearest, or false when there is none within radius.
// out: the level direction in which the ground lies lowest, so away from the rock.
bool CaveMouth(Vec3 around, float radius, Vec3* at, Vec3* out);

}  // namespace sc::life
