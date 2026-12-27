#pragma once
// An outline around things in the world, drawn the way the game draws the
// outline of a planned building: same shader, same pass, another colour.
//
// The player's camera has a pass that draws whatever wears the shader
// "Sons/Outline/StructuresGhostHLSL". So an outline is an object of the mod's
// own with the thing's mesh and that shader; the thing itself, its materials
// and its children stay untouched. It has no collider, casts no shadow and is
// not saved.
//
//     ui::Outlines marked_{{10, 4, 0.4f, 1}};
//     marked_.Only({piece});  // now and then: this one is outlined, no other
//     marked_.Clear();        // in Reset
//
// Only and Follow are meant for a few times a second. Each outlined mesh is
// drawn three times more by the game; kMostMeshes limits that.
#include <initializer_list>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "bind.h"
#include "types.h"
#include "unity.h"

namespace sc::ui {

// Every name was found, for FeatureInfo::needs. Whether the shader is there
// shows with the first outline: Outlines::Failed.
bool OutlineReady(std::string* error);

class Outlines {
public:
    static constexpr size_t kMostMeshes = 96;

    // The colour is one of light: 1 is white paper, the game's red one has 16.
    // pixels: the least width of the line, however far away.
    explicit Outlines(Color color, float pixels = 1.5f) : color_(color), pixels_(pixels) {}

    // Outlines exactly these objects (GameObjects or components) with
    // everything below them. New ones are added `atOnce` per call at most.
    void Only(std::span<Obj* const> things, int atOnce = 8);
    void Only(std::initializer_list<Obj*> things) { Only(std::span<Obj* const>(things.begin(), things.size())); }
    // Moves the outlines to where their things are now, and drops those whose
    // thing is gone. Only does it too.
    void Follow();
    void SetColor(Color color);
    void Clear();  // from any state; also gives the material back

    size_t Things() const { return things_.size(); }
    size_t Meshes() const;
    bool Failed() const { return failed_; }  // the game has no such shader

private:
    struct Mesh {
        ManagedRef from;  // the thing's Transform
        unity::OwnObject own;
    };
    using Meshes_ = std::vector<Mesh>;

    Obj* Material();
    void Add(Obj* thing, Meshes_* out);
    static bool Place(Mesh& mesh);
    static void Drop(Meshes_* meshes);

    Color color_;
    float pixels_;
    ManagedRef material_;
    std::map<int32_t, Meshes_> things_;  // by instance id
    bool failed_ = false;
};

}  // namespace sc::ui
