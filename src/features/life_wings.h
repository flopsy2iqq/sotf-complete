#pragma once
// Draws the animals of life_creatures.h: one mesh for everything a feature lets
// fly, written anew in every frame, in the lit material of the game's dust
// (life_fx.h). So sun, moon, lamps and fog fall on it as on anything else, and a
// bird against the sky is dark by itself.
//
// It writes no depth and no motion: of the game's shader the build only holds the
// ways to draw the game itself uses, and none of them writes the motion of
// something transparent. The upscalers would so mix small quick things with the
// sky of the last frames until little is left. Instead it marks its pixels as the
// render pipeline provides for that (StencilUsage.ExcludeFromTAA): there the
// smoothing over time takes the new picture alone, and DLSS is told to trust it.
// FSR finds everything transparent by itself.
#include "life_creatures.h"
#include "life_fx.h"

namespace sc::life {

bool WingsReady(std::string* error);  // for FeatureInfo::needs

struct Paint {
    const char* name = "";
    int most = 200;      // triangles
    int usual = 0;       // room for so many at first, for all when more are shown; 0: for all at once
    float thick = 0.9f;  // 0.1: light shines through it, as through a butterfly's wing
    bool fog = true;     // false: the haze of the air leaves it as dark as it is
    float shine = 0.2f;  // how much of the sky it mirrors; 0: nothing, black stays black
    float lean = 0;      // 1: lit as the ground is, whichever way it is turned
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
    // Triangles there is room for: with every picture all of it goes to the engine.
    size_t Room() const { return room_; }
    bool Shown() const { return shown_; }
    void Destroy();

private:
    unity::OwnObject object_;
    ManagedRef mesh_, material_, texture_;
    ManagedRef points_, normals_, colors_;  // the arrays the mesh is written from
    size_t room_ = 0, used_ = 0;            // triangles
    Paint paint_;
    double nextTry_ = -1e9;
    bool wide_ = false;  // the usual room was not enough once
    bool shown_ = false, told_ = false, warming_ = false;
};

}  // namespace sc::life
