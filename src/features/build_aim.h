#pragma once
// What the crosshair is on, for the features about building.
//
// The game looks for pieces with a sphere 0.2 m thick, sorts what it meets by
// the way the sphere travelled, and goes on to the next one when the first
// cannot be used. So a log beside or behind the one in the crosshair gets its
// turn. This asks the plain question instead: which solid thing does the line
// through the crosshair meet first? The colliders of the pieces follow the
// visible logs to within some centimetres, so their surface is the visible one.
//
// When the line passes just beside a piece, within 10 cm, that piece still
// counts, as long as one can see it and no other is about as near.
#include <string>

#include "frame.h"
#include "types.h"

namespace sc::build {

bool AimReady(std::string* error);  // for FeatureInfo::needs

// Every feature that asks for the aim calls this first on each tick.
void NewFrame(const Frame& frame);

struct Aim {
    bool known = false;         // false: no camera; let the game decide
    Obj* collider = nullptr;    // the nearest thing one can see there, whatever it is
    Obj* structure = nullptr;   // Construction.Structure: a wall, a floor, a beam
    Obj* element = nullptr;     // Construction.StructureElement: one log of it
    Obj* crafted = nullptr;     // IScrewStructure: a finished thing out of the book
    Obj* zone = nullptr;        // IScrewStructure: one whose zone of use the line crosses before all this
    Vec3 point{};
    float distance = 0;
    bool beside = false;        // the crosshair is beside it, not on it
    bool Piece() const { return structure || crafted; }
};

// Where the camera looks right now. Worked out once per frame and direction;
// the objects are good for this frame.
const Aim& Look();

// The mod's features never keep an aim over a change of the world.
void ForgetAim();

}  // namespace sc::build
