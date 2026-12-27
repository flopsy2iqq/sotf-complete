#pragma once
// The parts of cinema.cpp the tests need by themselves.
#include <optional>
#include <string>

#include "unity.h"

namespace sc::cinema {

// The game reads Unity's older input too, and that one knows nothing of the
// game's own key maps: it works while they are off.
struct Key {
    int32_t code = 0;  // UnityEngine.KeyCode; 0 = none
    bool ctrl = false, shift = false, alt = false;
};
// "F9", "Ctrl+K", "Shift+Insert". Empty or "none" is no key; nothing for a
// name that is none.
std::optional<Key> ParseKey(const std::string& text);

// Another folder than <game>\sotf-complete for the points; empty: that one.
void SetFolderForTest(const std::wstring& folder);

}  // namespace sc::cinema
