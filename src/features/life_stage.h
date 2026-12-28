#pragma once
// Animals on demand, for pictures and tests: the autopilot's "animal FEATURE [KIND]"
// (autopilot_life.cpp) asks for one, and on its next tick the feature lets it appear
// in front of the camera, whatever the hour, the season and the weather. Nobody
// asks in an ordinary game.
//
// And the size of things on the screen, which decides whether an animal is seen.
#include <algorithm>
#include <string>
#include <vector>

#include "types.h"

namespace sc::life {

// How many pixels wide something is, seen from the side: on a screen of 1080 lines
// with a field of view of 85 degrees from its bottom to its top, 540 / tan(42.5).
constexpr float kFocal = 589;
constexpr float PixelsWide(float metres, float distance) { return metres * kFocal / std::max(distance, 0.1f); }

class Stage {
public:
    // One for each feature that has animals, for as long as the mod is loaded.
    Stage(const char* feature, std::vector<const char*> kinds);
    Stage(const Stage&) = delete;
    Stage& operator=(const Stage&) = delete;

    // ---- For the feature
    // The number of the kind somebody asks for, -1 when nobody does. It is asked
    // until one of the two below answers.
    int Asked() const { return asked_; }
    void Shown(int count, const char* what, float distance, float span);
    void Refuse(const char* why);

    // ---- For the autopilot
    static Stage* Find(const std::string& feature);
    static const std::vector<Stage*>& All();
    const char* Feature() const { return feature_; }
    const std::vector<const char*>& Kinds() const { return kinds_; }
    bool Ask(const std::string& kind);  // "": the first kind; false: there is no such kind
    void Drop() { asked_ = -1; }        // nobody asks any more
    bool Refused() const { return refused_; }
    const std::string& Answer() const { return answer_; }

private:
    const char* feature_;
    std::vector<const char*> kinds_;
    std::string answer_;
    int asked_ = -1;
    bool refused_ = false;
};

// A spot in the middle of the view, so far away; the camera looks up or down, but
// the spot lies at least `lift` above the level of the eye for every metre.
Vec3 InView(Vec3 eye, Vec3 forward, float distance, float lift);

}  // namespace sc::life
