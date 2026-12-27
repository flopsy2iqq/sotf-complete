#pragma once
// What the handy features share: a key of the mod's own, and a word to the
// player in the way of the game.
//
// The keys to choose from are those the game leaves free, so no choice takes a
// key away from it. They are read from the game's own input devices, as the
// game reads its own, so whatever presses keys for the game presses these too.
#include <string>
#include <vector>

#include "frame.h"
#include "options.h"

namespace sc::handy {

bool KeysReady(std::string* error);  // for FeatureInfo::needs

// The names for a Choice, and the index of one of them. "none" is the last.
std::vector<const char*> FreeKeys();
int FreeKey(const char* name);

// Whether a key means something in the world now, or belongs to a menu, a book,
// the chat, a sign one writes on. The game asks itself the same way. With
// `typing` the chat does not count: the body goes on while one types.
bool PlayerActs(const Frame& frame, bool typing = false);

// One key. Read it once in every frame of the feature (everyFrame = true).
class Hotkey {
public:
    // key: the value of the Choice.
    void Read(int key);
    bool Held() const { return held_; }
    bool Pressed() const { return pressed_; }  // went down since the last Read
    void Forget() { held_ = pressed_ = known_ = false; }

private:
    int key_ = -1;
    bool held_ = false, pressed_ = false, known_ = false;
};

// A line in the corner where the game tells the player things. False when the
// player has these messages, or the whole display, switched off.
bool Tell(const Frame& frame, const Text& text, float seconds);

}  // namespace sc::handy
