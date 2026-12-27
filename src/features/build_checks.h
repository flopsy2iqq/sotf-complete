#pragma once
// The four questions the game asks before something may be put down, for the
// two features that listen in: build_help answers some of them more kindly,
// build_reason remembers what was in the way. One hook each, shared by both,
// placed by whichever comes first; with both features off the game's answer
// passes through untouched.
//
//  crafted things (PlayerStructurePlaceAction.SinglePlaceOperation):
//   - is the space free?  CheckIfPlacementSpaceIsValid: a box for every box
//     collider of the thing, against almost every layer
//   - may this collider be ignored?  its local TryPassOverlappingCollidersFilter
//  logs on the ground (PlaceOnGroundModule.CheckForInvalidPlacement):
//   - CheckForSceneryOverlaps: rocks, trees, anything solid, and the zones where
//     building is forbidden
//   - CheckForStructureProximity: other buildings
//
// All four run on the machine of the player who builds, before anything is
// sent. The host asks none of them again; what it does check (distance,
// supports, an occupied side) is untouched, so a request that leaves here is
// one that a player without the mod sends from a slightly better spot.
#include <cstdint>
#include <string>

#include "types.h"
#include "unity.h"

namespace sc::build {

bool ChecksReady(std::string* error);   // the bindings, for FeatureInfo::needs
bool PlaceChecks(std::string* error);   // the hooks, from Feature::Resolve

struct Help {
    bool looseThings = true;  // lying items, foliage and small stones do not count
    float slimmer = 0.08f;    // the share taken off the boxes
    bool shift = true;        // look for a free place next to the one aimed at
};
void SetHelp(const Help* help);  // nullptr: none. Copied.
void SetWatching(bool on);
// Both features call this first on each tick.
void NewTick(uint64_t number);

enum class InTheWay { kNothing, kThing, kBuilding, kForbidden };
struct Refusal {
    InTheWay what = InTheWay::kNothing;
    Obj* collider = nullptr;
};
// What the last check since the previous tick stumbled over.
Refusal LastRefusal();
// How far the thing in the hand was moved to make it fit, metres.
float ShiftedBy();

void ForgetChecks();  // from Reset

}  // namespace sc::build
