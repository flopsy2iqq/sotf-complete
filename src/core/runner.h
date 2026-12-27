#pragma once
// Runs the features: decides which are on, guards every stage, measures what
// they cost. host.cpp calls it once per tick; the settings page and the tests
// read it.
#include <string>

#include "feature.h"

namespace sc::runner {

enum class State {
    kOff,        // switched off
    kYields,     // auto, and a mod that does the same is installed
    kNotHost,    // a host feature in somebody else's game
    kUnavailable,// a name it needs is not in this version of the game
    kWaiting,    // on, but there is no world
    kRunning,
    kResting,    // had a fault, tries again in a few seconds
    kFailed,     // switched off after a fault
};

struct Status {
    State state = State::kOff;
    std::string reason;       // for kUnavailable, kResting, kFailed: what was wrong
    float averageMs = 0;      // per frame, over the last seconds
    float interval = 0;       // seconds between ticks as it is now, throttling included
};

void Tick(const Frame& frame);
Status StatusOf(const Feature& feature);
const char* StateText(State state);
// Something of the settings changed: decide anew which features are on.
void SettingsChanged();
// Switches all features but those with FeatureInfo::always off at once, and on
// again: "before and after". The settings stay as they are.
void Suspend(bool suspended);
bool Suspended();
// Resets every running feature: the mod is switched off or cannot go on.
void ResetAll(const char* why);
float TotalMs();  // average of all features together per frame
// What reading the state of the game took this frame; only for the log.
void NoteCoreCost(double milliseconds);

// Tests: a clock in seconds instead of the real one, and a clean slate.
void SetClockForTest(double (*seconds)());
void ForgetForTest();

// The limits; the tests use them by name.
constexpr float kThrottleMs = 0.15f;   // a feature above this average is slowed down
constexpr float kBudgetMs = 0.30f;     // of all features together
constexpr double kWindow = 5;          // seconds over which the average is taken
constexpr double kRestSeconds = 5;     // after a C# exception
constexpr int kStrikes = 3;            // exceptions until a feature stays off
constexpr double kStatsEvery = 60;
constexpr double kSlowTickMs = 2;      // a tick above this is counted in the log
// First ticks look for things and make objects. When they have taken this long
// in one frame the others wait for the next.
constexpr double kFirstTicksMs = 2, kUnseenFirstTicksMs = 20;

}  // namespace sc::runner
