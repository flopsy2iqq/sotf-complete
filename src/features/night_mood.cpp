// Nights that are dark and can still be read.
//
// Under trees at night the game has moonlight in the gaps and nothing at all
// between them: indirect light is multiplied by 0.002, and the exposure stops
// adapting at EV 4. Here it adapts a little further, and very faint light shows
// the ground a few steps ahead. Moonlit places are above the limit and do not
// change. With a negative brightness nights get darker than the game's.
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("night_mood");

class NightMood final : public Feature {
public:
    NightMood()
        : Feature({.id = "night_mood",
                   .section = "light",
                   // Off until it has been seen to work in the real game.
                   .mode = Mode::kOff,
                   .title = {"Readable nights", "Читаемые ночи"},
                   .help = {"The forest at night is dark, but no longer a black wall.",
                            "Ночной лес тёмный, но уже не чёрная стена."},
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady}}) {}

    Option<float> brightness{this, "brightness", 0.7f, -1.5f, 2.5f,
                             {"Brighter nights, in exposure steps; below 0 darker",
                              "Насколько светлее ночь, ступеней; меньше 0 — темнее"}, 0.1f};
    Option<float> glow{this, "glow", 12, 0, 80,
                       {"Faint light around you, 0 is none", "Слабый свет вокруг вас, 0 — без него"}, 2};

    void Tick(const Frame& frame) override {
        const bool night = frame.night && frame.inOutsideWorld && !frame.inCave;
        // Into a cave quickly, because cave_eyes takes over there; into the
        // night as slowly as it comes.
        amount_ = MoveTowards(amount_, night ? 1.0f : 0.0f, frame.dt / (frame.inOutsideWorld ? 20.0f : 2.0f));
        if (leap_.Happened(frame)) amount_ = night ? 1.0f : 0.0f;
        if (amount_ <= 0) {
            if (floor_) Reset();
            return;
        }
        if (!floor_ && (frame.now < retry_ || !Start(frame))) return;
        const float t = SmoothStep(amount_);
        floor_.Set(floor_.GameFloor() - brightness * t);
        const bool shine = !frame.inInventory && !frame.underwater;
        light_.Follow(frame, shine ? glow * t : 0, {0.72f, 0.84f, 1.0f, 1});
    }

    void Reset() override {
        floor_.Destroy();
        light_.Destroy();
        amount_ = 0;
        retry_ = 0;
    }

private:
    bool Start(const Frame& frame) {
        retry_ = frame.now + 5;  // when it fails, not every frame
        if (!floor_.Create("sotf-complete night", 2.4f, frame.camera)) return false;
        if (!told_) {
            told_ = true;
            LOGI("night_mood: the darkest exposure goes from EV %.1f to %.1f at night, light %.0f cd",
                 floor_.GameFloor(), floor_.GameFloor() - brightness, static_cast<float>(glow));
        }
        return true;
    }

    light::ExposureFloor floor_;
    light::EyeLight light_;
    light::Leap leap_;
    float amount_ = 0;
    double retry_ = 0;
    bool told_ = false;
};
SC_FEATURE(NightMood);

}  // namespace
}  // namespace sc
