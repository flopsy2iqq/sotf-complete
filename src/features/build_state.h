#pragma once
// The parts of the game that build, for the features about building. Nothing
// here searches the scene: the game's own system and the player's body lead to
// everything.
#include <string>

#include "types.h"
#include "unity.h"

namespace sc::build {

bool StateReady(std::string* error);  // for FeatureInfo::needs

// Each is nullptr while there is none. Kept between calls and looked for again
// at most every two seconds; now is Frame::now.
Obj* CollectModule(double now);   // Construction.CollectPlacedElementModule: takes logs off
Obj* Manager(double now);         // Construction.ConstructionManager
Obj* RelocateAction(double now);  // PlayerRelocateScrewStructureAction: takes crafted things down
Obj* PlaceAction(double now);     // PlayerStructurePlaceAction: puts crafted things up

Obj* ActiveModule(double now);    // the module whose work is under way, e.g. while a key is held
Obj* StagedModule(double now);    // the module that shows its preview

void ForgetState();  // from Reset

}  // namespace sc::build
