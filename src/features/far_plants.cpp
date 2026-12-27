// Bushes, plants and stones no longer appear out of thin air.
//
// With the draw distance on Ultra a bush is there from 30 m on, a small one from
// 25 m, a fern from 15 m, and it dissolves within the last 5 m: whoever runs sees
// them pop up all the time. Here they reach further, with their simplest model,
// and dissolve over everything that is added: a bush begins to show at 42 m and
// is solid at 25 m, as before. What the game has as a flat picture at a distance,
// the trees, stays as it is.
//
// More plants are more work for the graphics card, so this belongs to the high
// presets. On low the opposite is done (foliage.cpp); never both.
#include "feature.h"

#include "settings.h"
#include "speed_plants.h"
#include "speed_rules.h"

namespace sc {
namespace {

class FarPlants final : public Feature {
public:
    FarPlants()
        : Feature({.id = "far_plants",
                   .section = "world",
                   .kind = Kind::kLocal,
                   .from = Tier::kHigh,
                   .title = {"Plants appear softly", "Растения появляются плавно"},
                   .help = {"Bushes, plants and stones are visible from further away and fade in slowly, instead of "
                            "popping up in front of you",
                            "Кусты, растения и камни видны издалека и проявляются постепенно, а не возникают перед "
                            "вами из ниоткуда"},
                   .interval = 0.5f,
                   .needs = {speed::PlantsReady}}) {}

    Option<float> distance{this, "distance", {1.4f, 1.4f, 1.4f, 1.8f}, 1, 2.5f,
                           {"How much further than the game's setting", "Во сколько раз дальше, чем в настройках игры"}, 0.1f};

    void Tick(const Frame& frame) override {
        const Feature* fewer = Feature::Find("foliage");
        if (other_.Thinned(frame.now) || (fewer && settings::ModeOf(*fewer) != Mode::kOff)) {
            table_.Restore();
            told_ = 0;
            return;
        }
        const float times = distance;
        const int kinds = table_.Apply(
            [&](int32_t type, int step, float game) { return speed::FarReach(type, step, game, times); },
            &speed::FarFade);
        if (kinds == 0 || SameValue(times, told_)) return;
        told_ = times;
        LOGI("far_plants: %d kinds of plants and stones reach %.1f times as far", kinds, times);
    }

    void Reset() override {
        table_.Restore();
        other_.Reset();
        told_ = 0;
    }

private:
    speed::PlantTable table_;
    speed::OtherModsPlants other_{"far_plants"};
    float told_ = 0;  // the factor the log has
};
SC_FEATURE(FarPlants);

}  // namespace
}  // namespace sc
