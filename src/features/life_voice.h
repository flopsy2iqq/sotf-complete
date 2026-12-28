#pragma once
// The voices of the animals: events of the game's own banks, found when they are
// first needed.
#include <string>

#include "feature.h"
#include "fmod.h"

namespace sc::life {

// For FeatureInfo::needs of what is there to be seen first of all: without the
// sound engine it is silent, not off.
inline bool SoundIfAny(std::string*) {
    std::string why;
    fmod::Ready(&why);
    return true;
}

class Voice {
public:
    explicit Voice(const char* path) : path_(path) {}
    const fmod::Event& Event(double now) {
        if (event_ || now < next_ || !fmod::System()) return event_;
        next_ = now + 20;
        event_ = fmod::Find(path_);
        if (!event_ && !told_) {
            told_ = true;
            LOGW("the game has no sound %s", path_);
        }
        return event_;
    }
    // Played once at a place. The game lets such calls end after 30 to 60 m; with
    // `ear` the sound comes from so many metres away, from the side of the place.
    void Once(const Frame& frame, Vec3 from, float gain, float ear = 0) {
        if (gain > 0.02f && Event(frame.now))
            fmod::PlayOnce(event_, ear > 0 ? frame.cameraPos + Normalized(from - frame.cameraPos) * ear : from, gain);
    }
    void Forget() {
        event_ = {};
        next_ = -1e9;
    }

private:
    const char* path_;
    fmod::Event event_;
    double next_ = -1e9;
    bool told_ = false;
};

}  // namespace sc::life
