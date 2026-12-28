#pragma once
// One short line below the crosshair, in the game's own lettering, on a dark
// ground as wide as the words: it can be read on snow and against the sun.
#include <string>

#include "types.h"
#include "unity.h"

namespace sc::build {

bool TextReady(std::string* error);  // for FeatureInfo::needs

class CrosshairText {
public:
    // row 0 is right below the crosshair, row 1 under it. When somebody else's
    // words stand there already, these go to the next free one below.
    explicit CrosshairText(int row = 0) : row_(row) {}
    // alpha 0 hides it. The text is only laid out again when it changes. Makes
    // the object when the game's interface is there, and tries again later
    // when it is not; false then.
    bool Show(const std::string& text, float alpha, double now);
    void Destroy();  // for Reset

private:
    // One copy of the words: the shadow, and the lettering in front of it.
    struct Copy {
        unity::OwnObject object;
        ManagedRef label;
    };
    bool Create();
    bool Whole();
    void LayGround();  // as wide as the words are now
    void TakeRow(double now);
    void LeaveRow();
    int row_;
    int at_ = -1;  // the row it stands in now
    Copy copies_[2];
    ManagedRef ground_;
    std::string shown_;
    float alpha_ = -1;
    double next_ = 0;
};

}  // namespace sc::build
