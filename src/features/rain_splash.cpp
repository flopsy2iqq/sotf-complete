// Drops splash where rain hits the ground. The game's rain is a curtain around
// the player that ends nowhere: nothing marks the ground, a log or a roof.
//
// Each splash has a ray of its own, straight down from high above, so it sits on
// whatever the rain really reaches: under a roof there is none, on the roof
// there is. Some hundred rays a second, spread over the frames.
#include "life_fx.h"

namespace sc {
namespace {

constexpr float kNearest = 1.2f, kFarthest = 9.0f;  // metres from the eye; beyond, a splash is a pixel
constexpr float kAbove = 25, kReach = 45;
constexpr int kMostPerTick = 4;

const life::Recipe kSplash{.look = {.name = "sotf-complete rain splashes",
                                    .maxParticles = 120,
                                    .rate = 0,
                                    .fade = 0.1f,
                                    .fadeOut = 0.6f},
                           .shape = life::Shape::kCrown,
                           .tint = {1, 1, 1, 0.5f},
                           .nearFrom = 0.4f,
                           .nearTo = 1.0f,
                           .growFrom = 0.4f,
                           .growTo = 1.2f};

class RainSplash final : public Feature {
public:
    RainSplash()
        : Feature({.id = "rain_splash",
                   .section = "particles",
                   .title = {"Rain splashes", "Брызги от дождя"},
                   .help = {"Drops splash where the rain hits the ground, logs and roofs around you",
                            "Капли разбиваются о землю, брёвна и крыши вокруг вас"},
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How many splashes", "Сколько брызг"}, 0.25f};

    void Tick(const Frame& frame) override {
        if (!mask_) mask_ = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
        if (splashes_.WarmUp(kSplash, frame)) {
            // The first ray and the first question for water are slow too.
            RaycastHit hit{};
            if (unity::Raycast(frame.cameraPos + Vec3{0, kAbove, 0}, {0, -1, 0}, kReach, mask_, &hit))
                life::InWater(hit.point);
        }
        const float rate = PerSecond(frame) * amount;
        if (rate <= 0 || frame.gameDt <= 0) {
            owed_ = 0;
            return;
        }
        if (!splashes_.Make(kSplash, frame.now)) return;
        owed_ = std::min(owed_ + rate * frame.gameDt, static_cast<float>(kMostPerTick));
        for (; owed_ >= 1; owed_ -= 1) Splash(frame);
    }

    void Reset() override {
        splashes_.Destroy();
        owed_ = 0;
    }

private:
    static float PerSecond(const Frame& frame) {
        if (frame.snowing || frame.inCave || !frame.inOutsideWorld || frame.underwater || frame.inInventory) return 0;
        const float share = frame.tier == Tier::kLow ? 0.15f : frame.tier == Tier::kMedium ? 0.65f : 1.0f;
        switch (frame.rain) {
            case Rain::kNone: return 0;
            case Rain::kLight: return 45 * share;
            case Rain::kMedium: return 100 * share;
            case Rain::kHeavy: return 170 * share;
        }
        return 0;
    }

    void Splash(const Frame& frame) {
        // Where the player looks, give or take: the rest would not be seen.
        const float yaw = std::atan2(frame.cameraForward.x, frame.cameraForward.z) + dice_.Around(0.95f);
        const float distance = Lerp(kNearest, kFarthest, dice_.Next());
        const Vec3 from = frame.cameraPos + Vec3{std::sin(yaw) * distance, kAbove, std::cos(yaw) * distance};
        RaycastHit hit{};
        if (!unity::Raycast(from, {0, -1, 0}, kReach, mask_, &hit)) return;
        if (hit.normal.y < 0.35f || life::InWater(hit.point)) return;
        const float size = dice_.In(0.045f, 0.085f);
        const float shade = dice_.In(0.8f, 1.0f);
        splashes_.Put({.position = hit.point + Vec3{0, size * 0.36f, 0},  // the ring of the picture lies at its foot
                       .velocity = {0, 0, 0},
                       .size = size,
                       .lifetime = dice_.In(0.10f, 0.17f),
                       .color = {0.82f * shade, 0.88f * shade, 0.94f * shade, dice_.In(0.6f, 1.0f)}});
    }

    life::Emitter splashes_;
    life::Dice dice_;
    int32_t mask_ = 0;
    float owed_ = 0;  // splashes, as a fraction
};

SC_FEATURE(RainSplash);

}  // namespace
}  // namespace sc
