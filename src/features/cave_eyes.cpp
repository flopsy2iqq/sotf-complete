// Eyes that get used to the dark of a cave.
//
// In a cave the game switches all indirect light off and stops adapting the
// exposure at EV 4, the same limit as outdoors by day. So where no lamp
// reaches, the picture is exactly black. Three things change that:
//  - the limit goes down slowly, as eyes adapt, and comes back quickly outside;
//  - the grade of the caves darkens the shadows by another 40 %; half of that
//    is taken back;
//  - a faint light around the player gives shape to what is close, because no
//    exposure can brighten what no light touches.
// With a lamp in the hand the metered brightness is above the limit anyway, and
// the picture stays as the game makes it.
#include "feature.h"
#include "light_look.h"

namespace sc {
namespace {

SC_BINDINGS("cave_eyes");
SC_CLASS(Tones, "UnityEngine.Rendering.HighDefinition", "ShadowsMidtonesHighlights");
SC_FIELD(ToneShadows, Tones, "UnityEngine.Rendering.Vector4Parameter shadows", Obj*);

class CaveEyes final : public Feature {
public:
    CaveEyes()
        : Feature({.id = "cave_eyes",
                   .section = "light",
                   // The caves of the game are dark, and that is how most like them.
                   .mode = Mode::kOff,
                   .title = {"Eyes adapt in caves", "Глаза привыкают к пещерам"},
                   .help = {"After a few seconds in a cave you can make out what is close, even without a lamp. "
                            "Caves stay dark.",
                            "Через несколько секунд в пещере становится видно то, что рядом, даже без фонаря. "
                            "Пещеры остаются тёмными."},
                   .bindings = &sc_bindings,
                   .needs = {light::LookReady}}) {}

    Option<float> brightness{this, "brightness", 1.6f, 0, 3,
                             {"How far the eyes adapt, in exposure steps", "Насколько привыкают глаза, ступеней"}, 0.1f};
    Option<float> exposure{this, "exposure", 0.5f, -1, 3,
                           {"Brighter also where a lamp shines, in exposure steps",
                            "Светлее и там, где светит фонарь, ступеней"}, 0.1f};
    Option<float> glow{this, "glow", 45, 0, 600,
                       {"Faint light around you, 0 is none", "Слабый свет вокруг вас, 0 — без него"}, 5};
    Option<float> seconds{this, "adapt_seconds", 12, 1, 60,
                          {"Seconds until the eyes have adapted", "За сколько секунд глаза привыкают"}, 1};

    void Tick(const Frame& frame) override {
        const bool dark = frame.inCave || !frame.inOutsideWorld;
        adapted_ = MoveTowards(adapted_, dark ? 1.0f : 0.0f, frame.dt / (dark ? static_cast<float>(seconds) : 2.0f));
        if (adapted_ <= 0) {
            if (floor_) Reset();
            return;
        }
        if (!floor_ && (frame.now < retry_ || !Start(frame))) return;
        const float eyes = SmoothStep(adapted_);
        // The inventory lies in front of the camera and has its own lamp.
        lamp_ = MoveTowards(lamp_, frame.inInventory ? 0.0f : 1.0f, frame.dt / 0.6f);
        floor_.Set(floor_.GameFloor() - brightness * eyes, exposure * eyes * lamp_);
        tones_.SetWeight(frame.inCave ? kLift * eyes : 0);
        const bool shine = frame.inCave && !frame.inInventory;
        light_.Follow(frame, shine ? glow * eyes : 0, {0.86f, 0.93f, 1.0f, 1});
    }

    void Reset() override {
        floor_.Destroy();
        tones_.Destroy();
        light_.Destroy();
        adapted_ = 0;
        retry_ = 0;
    }

private:
    static constexpr float kLift = 0.5f;

    bool Start(const Frame& frame) {
        retry_ = frame.now + 5;  // when it fails, not every frame
        // Above the volumes of the caves (0 to 2), below the menus (10).
        if (!floor_.Create("sotf-complete cave eyes", 2.5f, frame.camera)) return false;
        if (tones_.Create("sotf-complete cave shadows", 2.5f, frame.camera))
            hdrp::Override(ToneShadows.Get(tones_.Add(Tones)), Vec4{1, 1, 1, 0});
        if (!told_) {
            told_ = true;
            LOGI("cave_eyes: the darkest exposure goes from EV %.1f to %.1f within %.0f s, light %.0f cd",
                 floor_.GameFloor(), floor_.GameFloor() - brightness, static_cast<float>(seconds),
                 static_cast<float>(glow));
        }
        return true;
    }

    light::ExposureFloor floor_;
    hdrp::OwnVolume tones_;
    light::EyeLight light_;
    float adapted_ = 0, lamp_ = 1;
    double retry_ = 0;
    bool told_ = false;
};
SC_FEATURE(CaveEyes);

}  // namespace
}  // namespace sc
