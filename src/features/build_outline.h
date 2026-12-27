#pragma once
// A thin line around one piece of a building, and a faint tint on it.
//
// How it is drawn. The game has a pass of its own for the pale plans of things
// not built yet (StructuresGhostPass on the player's camera, before the post
// effects). It draws every renderer whose material uses the shader
// Sons/Outline/StructuresGhostHLSL as a line around the shape. So the mod puts
// a copy of the piece's mesh, without shadow or collider, where the piece is,
// and lets the game's pass do the rest:
//  - one object with one mesh: only this piece, also when a hundred logs share
//    the mesh or are drawn in one go;
//  - the shader compares with the scene's depth, so walls hide the line;
//  - the pass keeps a depth buffer of its own and writes no motion vectors:
//    upscaling and frame generation see the unchanged log;
//  - its colours do not depend on the exposure, and a second, dark line lies
//    around the light one: readable at noon, at night and in snow.
//
// The copy stands a few centimetres nearer to the eye, and is smaller by as
// much: on the screen it is the same shape, but the line is not swallowed by
// the logs left and right of it in a wall.
#include <string>
#include <vector>

#include "frame.h"
#include "types.h"
#include "unity.h"

namespace sc::build {

bool OutlineReady(std::string* error);  // for FeatureInfo::needs

class PieceOutline {
public:
    // Takes over the visible meshes of a piece: a StructureElement, a finished
    // thing, any component or GameObject. Does nothing when it is the one shown
    // already. False when nothing of it can be drawn. Allocates when it changes.
    bool Set(Obj* piece);
    // Puts the copies where the piece is now and shows them. width is in
    // pixels of a 1080p screen, 0 hides the line; tint.a 0 hides the tint. When the piece is gone
    // it stays where it was last, for a fade out.
    void Draw(Vec3 camera, Color line, float width, Color tint);
    void Hide();     // keeps the objects for the next piece
    void Destroy();  // for Reset
    bool Shown() const { return shown_; }
    size_t Parts() const { return used_; }

private:
    struct Part {
        unity::OwnObject line, tint;
        ManagedRef lineFilter, lineRenderer, tintFilter, tintRenderer;
        ManagedRef source;  // the Transform of the visible mesh
        Vec3 position{}, scale{1, 1, 1};
        Quat rotation = kIdentity;
    };
    bool Materials();
    Obj* ArrayOf(std::vector<ManagedRef>& arrays, Obj* material, int32_t count);
    void Copy(Obj* renderer);

    ManagedRef line_, tint_;                       // the two materials
    std::vector<ManagedRef> lineArrays_, tintArrays_;  // Material[1], Material[2], ...
    std::vector<Part> parts_;
    size_t used_ = 0;
    int32_t id_ = 0;
    bool shown_ = false, lineOn_ = false, tintOn_ = false;
};

// Where the mesh of a piece hangs. For some walls and floors that is not under
// the piece itself: their logs are kept together under the first one.
Obj* VisibleRoot(Obj* piece);
bool SharesItsMesh(Obj* piece);  // such a piece

// The brightness of a line or tint that suits the picture: the pass knows no
// exposure, and what is calm at noon glares in a cave.
float Brightness(const Frame& frame);

}  // namespace sc::build
