// While the repair tool is in the hand, the damaged pieces of buildings nearby
// have an outline: amber, or red for those that are about to break.
//
// On somebody else's server only the visibly bent ones are known; they are amber
// then.
#include <algorithm>
#include <vector>

#include "build_damage.h"
#include "feature.h"
#include "ui_outline.h"

namespace sc {
namespace {

constexpr float kBreaking = 0.34f;  // of its health
constexpr size_t kMost = 24;

class DamagedStructures final : public Feature {
public:
    DamagedStructures()
        : Feature({.id = "damaged_structures",
                   .section = "interface",
                   .title = {"Damaged pieces stand out", "Повреждённое видно"},
                   .help = {"With the repair tool in hand, damaged pieces of buildings have an outline; red ones are close to breaking",
                            "С ремонтным инструментом в руках у повреждённых частей построек есть контур; красный: вот-вот сломается"},
                   .interval = 0.1f,
                   .needs = {ui::OutlineReady, build::DamageReady}}) {}

    Option<int> range{this, "range_m", 25, 5, 60, {"How far, metres", "Как далеко, метров"}, 5};

    void Tick(const Frame& frame) override {
        if (!tool_.Held()) {
            worn_.Clear();
            breaking_.Clear();
            next_ = 0;
            return;
        }
        if (frame.now < next_) return;
        next_ = frame.now + 0.5;
        near_.clear();
        build::EachDamaged([&](Obj* structure, build::Health health) {
            Consider(structure, frame.playerPos, health.Share() < kBreaking);
        });
        build::EachBent([&](Obj* structure) {
            if (std::none_of(near_.begin(), near_.end(), [&](const Found& f) { return f.what == structure; }))
                Consider(structure, frame.playerPos, false);
        });
        std::sort(near_.begin(), near_.end(), [](const Found& a, const Found& b) { return a.distance < b.distance; });
        if (near_.size() > kMost) near_.resize(kMost);

        std::vector<Obj*> worn, breaking;
        for (const Found& f : near_) (f.breaking ? breaking : worn).push_back(f.what);
        breaking_.Only(breaking, 4);
        worn_.Only(worn, 4);
        if (!said_ && !near_.empty()) {
            said_ = true;
            LOGI("damaged_structures: %zu damaged within %d m, %zu close to breaking; %zu meshes outlined",
                 near_.size(), static_cast<int>(range), breaking.size(), worn_.Meshes() + breaking_.Meshes());
        }
    }

    void Reset() override {
        worn_.Clear();
        breaking_.Clear();
        next_ = 0;
        tool_.Forget();
        said_ = false;
    }

private:
    struct Found {
        Obj* what;
        float distance;
        bool breaking;
    };

    void Consider(Obj* structure, Vec3 from, bool breaking) {
        if (!unity::Alive(structure)) return;
        const float d = Length(unity::Position(unity::TransformOf(structure)) - from);
        if (d <= static_cast<float>(range)) near_.push_back({structure, d, breaking});
    }

    ui::Outlines worn_{{10, 4, 0.4f, 1}};
    ui::Outlines breaking_{{16, 0.6f, 0.2f, 1}, 2};
    std::vector<Found> near_;
    build::RepairTool tool_;
    double next_ = 0;
    bool said_ = false;
};

SC_FEATURE(DamagedStructures);

}  // namespace
}  // namespace sc
