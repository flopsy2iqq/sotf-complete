#pragma once
// Reads the state of the game into a Frame (frame.h), once per tick.
#include <string>

#include "frame.h"

namespace sc::world {

// The names that tell a world from the menu; without them the mod cannot run.
bool Ready(std::string* error);

// Fills everything except tier. Each group (player, room, weather, time,
// network) is guarded on its own: when one keeps failing it goes back to its
// defaults, and the log says so once. The default of the role is kClient, so
// that nothing is changed for the others when nobody knows who is the host.
void Fill(Frame* frame);

// The player left the world, or the mod is switched off.
void Reset();

// Seconds of a film that every frame stands for from now on, as the game's own
// Time.captureDeltaTime; 0 when nothing is recorded.
void SetFilmStep(float seconds);

// Tests.
void ForgetForTest();
// Which of `count` directions over the upper half of the sphere ray i takes.
Vec3 SkyDirection(int i, int count);
// What a share of free rays (0..1) sounds and looks like: 0..1.
float OpennessOf(float freeShare);

}  // namespace sc::world
