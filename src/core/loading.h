#pragma once
// What the game is loading, and how long that took.
//
// The log says it for every world and for the menu, with the numbers that tell
// what it waited for: the frames, what was read from the files and from the
// disk itself, and how busy the disk was. So two starts can be compared, one of
// them with a feature that wants to be faster and one without.
#include <string>

#include "frame.h"

namespace sc::loading {

enum class What {
    kNothing,
    kMenu,   // the title, or the short way from there to the loading screen
    kWorld,  // from the click until the world is on the screen
};

void Update(const Frame& frame);  // once per tick, after world::Fill
What Now();
// The game's loader is at work, also on a cave or a bunker in the world.
bool Busy();

// What a feature did to make this one faster, for the line in the log.
void Note(const std::string& text);

void ForgetForTest();

}  // namespace sc::loading
