#pragma once
// The game's table of distances to which plants are drawn
// (LodManager._lodSettings), for the two features that change it: foliage makes
// it shorter for weak computers, far_plants longer for strong ones.
#include <array>
#include <functional>
#include <string>
#include <vector>

#include "borrow.h"
#include "frame.h"
#include "il2cpp_api.h"

namespace sc::speed {

bool PlantsReady(std::string* error);  // for FeatureInfo::needs

class PlantTable {
public:
    // For every kind of plant, and small rocks, and each of its steps, 0 the
    // full model to 2 the simplest: the metres to which it is drawn, from the
    // game's metres. Returns how many kinds have other distances than the game's.
    using Reach = std::function<float(int32_t type, int step, float game)>;
    // fade: where it begins to dissolve, in metres from its end and so below
    // zero, from the end's old and new value and the game's own; may be empty.
    using Fade = std::function<float(int32_t type, float gameReach, float reach, float game)>;
    int Apply(const Reach& reach, const Fade& fade = {});
    void Restore();

private:
    struct Step {
        ManagedRef object;  // a LodRangeDefinition: plain C#, it lives as long as this does
        std::array<Borrowed<float>, 5> ranges;
    };
    struct Edge {
        ManagedRef object;  // the LodSettings
        Borrowed<float> fade;
    };
    template <class T>
    static T& Find(std::vector<T>& list, Obj* object);
    std::vector<Step> steps_;
    std::vector<Edge> edges_;
};

// sotf-dlssg has test builds that thin the plants too; when that is in use there
// both features leave the plants to it. Looks every half a minute whether its
// settings have changed: reading them takes some 17 ms.
class OtherModsPlants {
public:
    explicit OtherModsPlants(const char* who) : who_(who) {}
    bool Thinned(double now);
    void Reset();

private:
    const char* who_;
    bool other_ = false;
    double askAt_ = 0;
    uint64_t written_ = 0;
};

}  // namespace sc::speed
