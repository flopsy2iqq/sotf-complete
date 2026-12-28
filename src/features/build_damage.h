#pragma once
// Which pieces of buildings are damaged, and how badly, for the features about
// repairing.
//
// The game keeps a list of the structures that need repair, and takes a
// structure off it when it is whole again. On somebody else's server only the
// list of the visibly bent ones is known.
#include <functional>
#include <string>

#include "types.h"
#include "unity.h"

namespace sc::build {

bool DamageReady(std::string* error);  // for FeatureInfo::needs

// Whether the tool that mends is in the right hand. Keep one per feature.
class RepairTool {
public:
    bool Held();
    void Forget() {
        object_ = nullptr;
        is_ = false;
    }

private:
    Obj* object_ = nullptr;  // only compared
    bool is_ = false;
};

struct Health {
    float left = 0, whole = 0;
    bool Damaged() const { return whole > 0 && left < whole; }
    float Share() const { return whole > 0 ? Clamp01(left / whole) : 1; }
};
// Every structure with less than its full health, and every bent one. The
// objects may be dead; ask unity::Alive.
void EachDamaged(const std::function<void(Obj* structure, Health)>& visit);
void EachBent(const std::function<void(Obj* structure)>& visit);
// The health of one; whole = 0 when the game has no notes about it.
Health HealthOf(Obj* structure);

}  // namespace sc::build
