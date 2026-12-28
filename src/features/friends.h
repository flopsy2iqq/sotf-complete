#pragma once
// The other players of a co-op game, as this computer knows them.
//
// Everything here is read from what the game itself sends around for every
// player (its Bolt state), so it is there for the host and for guests alike,
// and nobody but the reader needs the mod.
#include <string>
#include <vector>

#include "frame.h"
#include "options.h"

namespace sc::friends {

bool Ready(std::string* error);  // for FeatureInfo::needs

struct Friend {
    int32_t id = 0;             // the same for as long as they are in the game
    Obj* entity = nullptr;      // for this tick
    std::string name;
    Vec3 position{};
    bool down = false;          // lies on the ground and can be helped up
    bool dead = false;          // gave up, or nobody came
    bool waitsToSleep = false;  // in a bed or a tent, until all the others are too
    int32_t area = 0;           // the game's AreaMask: 0 on the surface, else a cave or a bunker
};

struct Party {
    bool known = false;  // false: alone, or the game does not say
    Friend me;           // id 0 when the game does not say
    std::vector<Friend> others;
};
// Read anew at most four times a second, however many features ask.
const Party& Now(const Frame& frame);
void Forget();  // tests

// For the autopilot, which plays alone: friends who are not there, each with an
// object of the world as the entity. While there are any the features take the
// game for a co-op game. Gone with the world.
std::vector<Friend>& Pretended();
// The player's own state, also when nobody else is there. False without one.
bool ReadOwn(const Frame& frame, Friend* me);

// Whether a straight line between the two means anything: a friend in a cave
// may be right below one's feet and a long way off.
bool SameArea(const Friend& a, const Friend& b);

// Where to go: "85 m, behind you", "in a cave", "close by". In both languages,
// since a line is said through settings::Say.
struct Where {
    std::string en, ru;
};
Where WhereIs(const Frame& frame, const Party& party, const Friend& who);
// Whole metres as one says them: 7, 45, 120.
int Metres(float distance);

}  // namespace sc::friends
