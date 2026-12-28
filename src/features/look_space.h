#pragma once
// What is around a lamp: the ground, a ceiling, and the walls on all sides.
//
// A light without shadows shines through walls and floors. So before the mod puts
// one somewhere it looks where the free space ends. That takes eleven rays: all at
// once for a lamp that is new or has moved, and after that one now and then, for a
// wall that is built or torn down later. The fire in a fireplace has stones close on
// all sides but one: for it everything is looked at from in front of the opening.
#include "types.h"

namespace sc::look {

class Space {
public:
    static constexpr float kOpen = 100;  // metres: there is nothing to be hit

    bool Known() const { return known_; }
    // The lamp has moved so far that everything has to be looked at again.
    bool Moved(Vec3 lamp) const { return SqrDistance(lamp, seenFrom_) > 0.5f * 0.5f; }
    void LookAll(Vec3 lamp);
    void LookOnce(Vec3 lamp);  // the next of the rays

    // All places are relative to the lamp, because it may be in somebody's hand.
    bool room = false;                  // a ceiling, and walls on most sides
    float below = kOpen, above = kOpen;  // metres to the ground and to the ceiling
    Vec3 middle{};       // level, towards the middle of the free space
    float wall = kOpen;  // from there to the nearest wall; kOpen when most sides are open
    // The large surface that gets the light and gives it back: the ceiling over a
    // fire in a room, the floor or the ground under a hanging lamp.
    bool hasSurface = false;
    Vec3 surface{}, normal{0, 1, 0};

private:
    static constexpr int kWays = 8, kLooks = kWays + 3;
    void LookRound(Vec3 lamp);
    void Look(Vec3 lamp, int what);
    void Judge();

    Vec3 seat_{};  // from where it looks, seen from the lamp
    float free_[kWays] = {};
    int next_ = 0;
    bool known_ = false;
    Vec3 seenFrom_{};
};

int32_t SolidMask();  // the layers of the ground, of buildings and of large things

}  // namespace sc::look
