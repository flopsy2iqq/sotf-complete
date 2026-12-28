#pragma once
// What the features of the caves have in common: whether the player is in one of
// the natural caves, how far its entrance is, and places in the open air of a
// tunnel, found so that nothing can hang inside the rock.
#include "life_fx.h"

namespace sc::cave {

// For FeatureInfo::needs: everything below, and the first alone for InRock and ToMouth.
bool AreaReady(std::string* error);
bool Ready(std::string* error);

// In a cave of wet rock: A, B, C, D, F or G. The bunkers are not, and neither is
// cave H, the place of the artifact. True for a guest of a co-op game as well: the
// game keeps the area of this player for itself.
bool InRock(const Frame& frame);

// Metres to the nearest entrance or exit, at most `most`.
float ToMouth(Vec3 at, float most);

// A place in a cave that can be seen from the eye.
struct Spot {
    Vec3 air{};      // about at the height of the eye
    Vec3 floor{};    // below it: the rock, or the water that covers it
    bool water = false;
    float room = 0;  // metres from `air` to the wall behind it, at most kRoom
};
constexpr float kRoom = 4;
// Tries one place, `from` to `to` metres away, twice as often in front of the
// player as elsewhere. Two rays; false when there is none.
bool Look(const Frame& frame, life::Dice& dice, float from, float to, Spot* spot);

// What is above a point, at most so high. False under the sky.
bool Ceiling(Vec3 from, float most, Vec3* at);

}  // namespace sc::cave
