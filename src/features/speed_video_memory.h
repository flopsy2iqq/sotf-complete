#pragma once
// How full the graphics card is, as Windows sees it.

namespace sc::speed {

struct VideoMemory {
    float usedMb = 0;     // by the whole game, frame generation included
    float allowedMb = 0;  // what Windows lets it use now without moving things out
};
// False when the system does not say.
bool ReadVideoMemory(VideoMemory* out);
// Tests: another answer; nullptr for the real one.
void SetVideoMemoryForTest(bool (*read)(VideoMemory*));

}  // namespace sc::speed
