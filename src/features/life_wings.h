#pragma once
// Draws the animals of life_creatures.h: one mesh for everything a feature lets
// fly, written anew in every frame, in the lit material of the game's dust
// (life_fx.h). So sun, moon, lamps and fog fall on it as on anything else, and a
// bird against the sky is dark by itself. It writes neither depth nor motion.
#include "life_creatures.h"
#include "life_fx.h"

namespace sc::life {

bool WingsReady(std::string* error);  // for FeatureInfo::needs

struct Paint {
    const char* name = "";
    int most = 200;      // triangles
    float thick = 0.9f;  // 0.1: light shines through it, as through a butterfly's wing
};

class Painter {
public:
    // Makes it, once; returns at once when it is there. False while the game has
    // no material for it (that is logged, and asked again every few seconds).
    bool Make(const Paint& paint, double now);
    // On every tick, first of all. Behind the black screen it makes everything and
    // draws one invisible triangle, because the first use takes some milliseconds.
    void WarmUp(const Paint& paint, const Frame& frame);
    // This is all there is to see until the next call. An empty canvas costs nothing.
    void Show(const Canvas& canvas);
    void Hide();
    bool Shown() const { return shown_; }
    void Destroy();

private:
    unity::OwnObject object_;
    ManagedRef mesh_, material_, texture_;
    ManagedRef points_, normals_, colors_;  // the arrays the mesh is written from
    size_t room_ = 0, used_ = 0;            // triangles
    double nextTry_ = -1e9;
    bool shown_ = false, told_ = false, warming_ = false;
};

}  // namespace sc::life
