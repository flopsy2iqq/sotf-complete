#pragma once
// The quality preset for all features.
//
// [general] quality fixes it. "auto" starts with the one that suits the
// computer (hardware.h) and then watches two times: what the graphics card
// needs for a frame and what the busier of the game's two threads needs, both
// without waiting. So neither a frame limit nor generated frames mislead it.
// When the computer turns out slower than its name it goes down, by one step
// at a time and at most every 30 seconds; with plenty of room it goes up, to
// one step above the start and never beyond what the memory allows. After a
// step down it stays there for at least five minutes, so that it never swings
// back and forth.
#include "frame.h"
#include "hardware.h"

namespace sc::quality {

// The decision alone, without the game, for the tests.
class Governor {
public:
    // Where to start, and the best preset there is room for.
    explicit Governor(Tier start = Tier::kMedium, Tier limit = Tier::kUltra);
    // What one frame costs the graphics card and the processor now. Returns the
    // tier to use.
    Tier Update(double now, float gpuMs, float cpuMs);
    Tier Current() const { return tier_; }
    Tier Start() const { return start_; }

private:
    Tier start_, most_;
    Tier tier_;
    float gpu_ = 0, cpu_ = 0;  // averages
    double last_ = -1, changed_ = -1, notUpBefore_ = 0, goodSince_ = -1;
};

// The card alone cannot do 60 frames per second: a step down. It could do more
// than 95: room for the 5 % that a step up may cost.
constexpr float kGpuSlowMs = 17.0f, kGpuPlentyMs = 10.5f;
// The effects cost the processor little, so its limits are wider: 45 and 57
// frames per second.
constexpr float kCpuSlowMs = 22.0f, kCpuPlentyMs = 17.5f;
// Without a word from the driver: the card's usual part of the whole frame.
constexpr float kGpuPart = 0.85f;
constexpr double kHoldSeconds = 30;
constexpr double kAfterStepDown = 300;

// Once per tick, after world::Fill.
Tier Update(const Frame& frame);
// The last measured time of the graphics card and of the busier thread in ms,
// 0 when nobody says.
float GpuMs();
float CpuMs();
// What the computer is made of, and the preset that "auto" gives it now.
const hardware::Computer& Machine();
Tier Automatic();
void ForgetForTest();

}  // namespace sc::quality
