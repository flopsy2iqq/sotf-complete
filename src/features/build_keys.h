#pragma once
// Input System's InputAction.CallbackContext: which key, and what it does. The
// functions the game calls for a key take one; they do not look into it where
// the mod calls them itself.
#include <cstdint>

#include "unity.h"

namespace sc {

struct KeyPress {
    void* state;
    int32_t action;
};
SC_VALUE_TYPE(KeyPress, "UnityEngine.InputSystem.InputAction.CallbackContext", 16);

}  // namespace sc
