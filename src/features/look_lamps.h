#pragma once
// What shines near the player: fires, lamps that somebody built, and what this
// player holds in the hand. For the features that give such a light something the
// game leaves out (light_bounce, lamp_shadows).
//
// Only lights the player knows as lamps. The lights that the designers of a cave
// or a bunker placed are set up as a whole and are left alone, and so are sparks,
// lightning and the lights of single effects.
#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

#include "frame.h"
#include "unity.h"

namespace sc::look {

bool LampsReady(std::string* error);  // for FeatureInfo::needs

enum class LampKind { kFire, kElectric, kInHand };

struct Lamp {
    ManagedRef light, data, transform;
    int32_t id = 0;
    LampKind kind = LampKind::kFire;
    bool spot = false;
    float range = 0;
    Color color{1, 1, 1, 1};  // linear, with its colour temperature; the largest part is 1
    bool on = false;          // shines, and is close enough
    float away = 0;           // metres from the camera
    Vec3 at{};
    float candela = 0;        // now: fires flicker
};

class Lamps {
public:
    Lamps();
    // Every tick. reach: lamps farther from the camera than this are not `on`.
    void Step(const Frame& frame, float reach);
    // All that are known, the nearest first; look at `on`.
    std::vector<Lamp>& All() { return lamps_; }
    void Reset();

private:
    void Take(Obj* light, LampKind kind);
    void LookInHands();
    void Sort(const Frame& frame, float reach);

    std::vector<Lamp> lamps_;
    std::unordered_set<int32_t> others_;  // lights that are no lamps: asked only once
    unity::Scan scan_;
    double handsAt_ = 0, sortAt_ = 0;
};

// Roughly the exposure of the picture (EV at ISO 100) at this place and hour. The
// real one is only known to the graphics card.
float ExposureHere(const Frame& frame);

// How bright a surface one metre from the lamp is on the screen, 0..1: 1 is as
// bright as it gets.
float OnScreen(float candela, float exposure);

}  // namespace sc::look
