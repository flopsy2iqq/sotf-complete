#pragma once
// Frames that took much longer than the ones around them, and whether the mod,
// a load or a memory clean-up was the cause. One line per minute with any.
#include "frame.h"

namespace sc::hitches {

// Once per tick. busyMs: what the whole mod took in the tick before, which is
// part of the frame that has just ended.
void Update(const Frame& frame, double busyMs);

void ForgetForTest();

}  // namespace sc::hitches
