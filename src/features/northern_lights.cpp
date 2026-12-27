// Northern lights in some winter nights.
//
// Up to three curtains of light hang one behind the other in the northern sky,
// from 11 degrees over the horizon upwards. Each is a folded band 7 to 10 km away
// with a picture of its own: thin rays, green below and fading into violet above.
// They sway a few degrees against each other, and each one brightens and fades at
// its own pace, so the whole never looks the same twice.
//
// Like everything in the sky of this mod it is only something to look at: a few
// hundredths of white in the image, no light on the ground.
#include "life_fx.h"
#include "sky_fx.h"

namespace sc {
namespace {

constexpr int kMostCurtains = 3;
constexpr float kBrightest = 0.17f;  // of the finished image, where 1 is about white; most of a curtain has a third of it
constexpr float kComes = 45;         // seconds
constexpr float kHalfWidth = 62;     // degrees to either side of the north
constexpr float kTurn = 6.2831853f;

struct Curtain {
    const char* name;
    float folds, bottom, height, distance;  // folds: where they lie; degrees, degrees, metres
    float sway, pace, phase;                // degrees; how fast it sways and breathes, radians a second
    Color low, high;
};
constexpr Curtain kCurtains[kMostCurtains] = {
    {"sotf-complete northern lights", 0, 12, 24, 7000, 5, 0.041f, 0, {0.24f, 1, 0.42f, 1}, {0.42f, 0.2f, 0.75f, 1}},
    {"sotf-complete northern lights 2", 2.1f, 16, 30, 8500, 7, 0.029f, 2, {0.2f, 0.95f, 0.55f, 1}, {0.55f, 0.16f, 0.6f, 1}},
    {"sotf-complete northern lights 3", 4.4f, 11, 17, 10000, 4, 0.057f, 4.1f, {0.3f, 1, 0.36f, 1}, {0.2f, 0.4f, 0.7f, 1}},
};

// One picture: u along the band, v upwards.
template <int N>
Color Rays(float u, float v) {
    const Curtain& c = kCurtains[N];
    // Broad patches times fine rays, which are clearer above than below.
    const auto wave = [&](float times, float shift) { return std::sin(kTurn * (times * u + shift + c.folds * 0.31f * times)); };
    const float patches = SmoothStep(0.5f + 0.32f * wave(1.7f, 0.1f) + 0.26f * wave(3.9f, 0.7f) + 0.16f * wave(7.3f, 0.4f));
    const float fine = 0.5f + 0.2f * wave(19, 0.2f) + 0.17f * wave(31, 0.9f) + 0.15f * wave(47, 0.5f) + 0.12f * wave(71, 0.3f);
    const float rays = Lerp(1, 2 * fine * fine, 0.35f + 0.5f * v);
    // A clear edge below, and a long way out above; higher where it is brighter.
    const float top = 0.3f + 0.7f * patches;
    const float body = SmoothStep(v * 9) * std::exp(-v * 3.2f / top) * SmoothStep((1 - v) * 4);
    const float ends = SmoothStep(u * 5) * SmoothStep((1 - u) * 5);
    const float light = Clamp01((0.15f + 0.85f * patches) * rays * body * ends * 1.35f);
    const Color tint = Lerp(c.low, c.high, SmoothStep(v * 1.7f - 0.1f));
    return {tint.r * light, tint.g * light, tint.b * light, 1};
}
constexpr sky::Picture::Paint kPaints[kMostCurtains] = {Rays<0>, Rays<1>, Rays<2>};

// A band around the eye, in folds; z is the north.
sky::Shape Band(const Curtain& c) {
    constexpr int kColumns = 120, kRows = 4;
    sky::Shape s;
    for (int i = 0; i <= kColumns; ++i) {
        const float u = static_cast<float>(i) / kColumns;
        const float yaw = (2 * u - 1) * kHalfWidth + 7 * std::sin(kTurn * 1.6f * u + c.folds) +
                          3.2f * std::sin(kTurn * 4.3f * u + 2 * c.folds);
        const float bottom = c.bottom + 3.5f * std::sin(kTurn * 0.9f * u + c.folds) + 1.2f * std::sin(kTurn * 3.1f * u);
        for (int row = 0; row <= kRows; ++row) {
            const float v = static_cast<float>(row) / kRows;
            s.points.push_back(sky::Direction(yaw, bottom + c.height * v) * c.distance);
            s.places.push_back({u, v});
        }
    }
    for (int32_t i = 0; i < kColumns; ++i)
        for (int32_t row = 0; row < kRows; ++row) {
            const int32_t at = i * (kRows + 1) + row;
            for (const int32_t corner : {0, 1, kRows + 1, kRows + 1, 1, kRows + 2}) s.triangles.push_back(at + corner);
        }
    return s;
}

class NorthernLights final : public Feature {
public:
    NorthernLights()
        : Feature({.id = "northern_lights",
                   .section = "light",
                   .title = {"Northern lights", "Северное сияние"},
                   .help = {"In some clear winter nights green and violet curtains of light hang in the northern sky, rarely "
                            "also in spring and autumn. The night gets no brighter.",
                            "В иные ясные зимние ночи на севере неба висят зелёные и лиловые полосы света, изредка — и "
                            "весной, и осенью. Ночь от этого не светлее."},
                   .needs = {sky::Ready}}) {}

    Option<float> strength{this, "strength", 1, 0.25f, 3, {"How bright they are", "Яркость"}, 0.25f};
    Option<float> nights{this, "nights", 50, 0, 100,
                         {"In how many of 100 winter nights they come; a fifth of that in spring and autumn",
                          "В скольких зимних ночах из 100 они бывают; весной и осенью впятеро реже"}, 5};

    void Tick(const Frame& frame) override {
        const sky::State sky = sky::Look();
        if (!sky.known) return;
        if (sky.sunHeight > 0) night_ = dice_.Next();  // by day the next night is chosen
        const float chance = nights * 0.01f *
                             (frame.season == Season::kWinter ? 1.0f : frame.season == Season::kSummer ? 0.0f : 0.2f);
        const bool clear = night_ < chance && frame.rain == Rain::kNone;
        const float wanted = clear ? SmoothStep(InverseLerp(-7, -13, sky.sunHeight)) *
                                         (1 - SmoothStep(InverseLerp(0.05f, 0.16f, sky.storm)))
                                   : 0;
        shown_ = MoveTowards(shown_, wanted, frame.gameDt / kComes);
        const bool open = frame.inOutsideWorld && !frame.inCave && !frame.underwater;
        const int count = ByTier(frame.tier, 1, 2, 3, 3);
        // One in a tick, for each picture takes a few milliseconds.
        if (shown_ > 0 || (frame.unseen && chance > 0))
            for (int i = 0; i < count; ++i)
                if (!curtains_[i]) {
                    curtains_[i].Make(kCurtains[i].name, Band(kCurtains[i]), 384, 64, kPaints[i], frame.now);
                    break;
                }
        time_ += frame.gameDt;
        for (int i = 0; i < kMostCurtains; ++i) {
            if (shown_ <= 0 || !open || i >= count || !curtains_[i]) {
                curtains_[i].Hide();
                continue;
            }
            const Curtain& c = kCurtains[i];
            const float t = static_cast<float>(std::fmod(time_ * c.pace, 1000.0 * kTurn)) + c.phase;
            // A single one must never go out.
            const float least = count == 1 ? 0.55f : 0.25f;
            const float breath = least + (1 - least) * SmoothStep(0.5f + 0.35f * std::sin(t * 1.7f) + 0.25f * std::sin(t * 4.1f));
            const float light = kBrightest * strength * SmoothStep(shown_) * breath;
            const float yaw = c.sway * std::sin(t) * 0.5f / 57.29578f;
            curtains_[i].Show(frame.cameraPos, {0, std::sin(yaw), 0, std::cos(yaw)}, {1, 1, 1}, {light, light, light, 1});
        }
        if (!told_ && shown_ > 0.5f) LOGI("northern_lights: up, %d curtains", count);
        told_ |= shown_ > 0.5f;
    }

    void Reset() override {
        for (sky::Picture& curtain : curtains_) curtain.Destroy();
        shown_ = 0;
        told_ = false;
    }

private:
    sky::Picture curtains_[kMostCurtains];
    life::Dice dice_;
    float night_ = 0.3f;  // of the dice; the first night of a session has them
    float shown_ = 0;
    double time_ = 0;
    bool told_ = false;
};
SC_FEATURE(NorthernLights);

}  // namespace
}  // namespace sc
