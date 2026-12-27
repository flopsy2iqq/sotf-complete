#pragma once
// Real time for everything in the mod that has to wait, to forget or to measure.

namespace sc {

// Seconds since some moment before the mod started; goes on in the pause menu.
double RealSeconds();

// Tests: another clock; nullptr is the real one.
void SetRealSecondsForTest(double (*seconds)());

}  // namespace sc
