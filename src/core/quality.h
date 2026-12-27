#pragma once
// How much the computer can afford, as one of three tiers for all features.
//
// [general] quality fixes it. "auto" starts at medium, or lower with little
// video memory, and then goes by the time the graphics card needs for a frame
// (the time of the whole frame when the driver does not say). It changes at
// most every 30 seconds, by one step, and after a step down it stays there for
// at least five minutes, so that it never swings back and forth.
#include "frame.h"

namespace sc::quality {

// The decision alone, without the game, for the tests.
class Governor {
public:
    // The most the video memory allows, in MB; 0 = not known.
    explicit Governor(int videoMemoryMb = 0);
    // frameMs: what one frame costs now. Returns the tier to use.
    Tier Update(double now, float frameMs);
    Tier Current() const { return tier_; }

private:
    Tier most_;
    Tier tier_;
    float average_ = 0;
    double last_ = -1, changed_ = -1, notUpBefore_ = 0, goodSince_ = -1;
};

constexpr float kTooSlowMs = 21.0f;   // under 48 frames per second
constexpr float kPlentyMs = 12.0f;    // over 83
constexpr double kHoldSeconds = 30;
constexpr double kAfterStepDown = 300;

// Once per tick, after world::Fill.
Tier Update(const Frame& frame);
// The last measured GPU time in ms, 0 when the driver gives none.
float GpuMs();
void ForgetForTest();

}  // namespace sc::quality
