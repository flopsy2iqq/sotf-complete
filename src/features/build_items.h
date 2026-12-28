#pragma once
// Things and where they are kept, for the features about building and storing:
// what a thing is called, how many of it the player carries, what a holder
// holds, and every finished thing out of the book.
#include <span>
#include <string>

#include "types.h"
#include "unity.h"

namespace sc::build {

bool ItemsReady(std::string* error);  // for FeatureInfo::needs

// The name in the language of the game; empty when there is none. Allocates.
std::string ItemName(int32_t id);

// PlayerInventory of this player, or nullptr.
Obj* Inventory();
// How many the player has in the bag (logs and stones: in the arms), without the
// one in a hand or on the body.
int32_t InBag(Obj* inventory, int32_t id);
// The same with it.
int32_t Carried(Obj* inventory, int32_t id);
// Whether something is in the arms that fits in no bag: logs, stones, a barrel.
bool ArmsFull(double now);

// Every finished thing out of the book in this world, in the order of the
// game's own list. Valid for this tick.
std::span<Obj* const> CraftedThings();

// A holder of one kind of thing that shows what is in it: a stick rack, a stone
// rack, a log rack, a place on a shelf (Sons.Inventory.InWorldLayoutItemGroup).
extern const ClassRef& HolderClass();
struct Holding {
    int32_t item = 0;
    int32_t count = 0;
    int32_t most = 0;
    Obj* store = nullptr;  // two groups can show one store
};
int32_t ItemOf(Obj* holder);  // the kind of thing it is for
// False for one that is not set up.
bool Read(Obj* holder, Holding* out);

}  // namespace sc::build
