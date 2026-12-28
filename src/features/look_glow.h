#pragma once
// A light of the mod's own that stands for what a surface gives back.
//
// It is an ordinary light of the pipeline, so its strength is that of a real lamp
// (candela, lumen), whatever the exposure of the picture is, and it falls on
// everything: trunks, leaves, faces, water. What tells it from a lamp is what it
// lacks: no shadow of its own, no highlight on wet or shiny things, no beam in the
// mist.
#include <string>

#include "types.h"
#include "unity.h"

namespace sc::look {

bool GlowReady(std::string* error);  // for FeatureInfo::needs

// "Use contact shadows" of a light is a small object: a value of its own, whether
// that one counts, and a level of the pipeline's settings, which are all off.
struct ContactSwitch {
    bool* value = nullptr;   // both nullptr when the light has no such setting
    bool* counts = nullptr;
};
ContactSwitch ContactSwitchOf(Obj* data);

class Glow {
public:
    // A ball shines all around. A sheet is a square that shines from one side only,
    // softly, like a wall with light on it: nothing behind it gets any.
    enum class Shape { kBall, kSheet };

    explicit operator bool() const { return static_cast<bool>(object_); }
    Shape Kind() const { return shape_; }
    // With small shadows stones and grass tie to the ground in its light, too.
    bool Create(Shape shape, bool smallShadows);
    // Every frame, one of them. The colour is linear, its largest part 1. Nothing
    // of it arrives farther away than range.
    void Ball(Vec3 at, float range, Color linear, float candela);
    // Shines to where normal points. lumen: of the whole square.
    void Sheet(Vec3 at, Vec3 normal, float side, float range, Color linear, float lumen);
    void Destroy();

private:
    void Common(float range, Color linear);

    unity::OwnObject object_;
    ManagedRef light_, data_;
    Shape shape_ = Shape::kBall;
    Vec3 at_{}, normal_{};
    Color color_{};
    float range_ = 0, side_ = 0, power_ = -1;
};

}  // namespace sc::look
