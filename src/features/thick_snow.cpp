// A snowfall that looks like one.
//
// The game's snow is a thin curtain that travels with the player: a flake here
// and there, the same in a flurry and in a storm. This feature adds flakes of
// its own, more of them the harder it snows, which drift with the wind.
//
// Each group of flakes has a ray straight down from high above. They live above
// what the ray hits and end there, so none falls through a roof, and one sees it
// snow through the window of a warm room.
#include "life_fx.h"

namespace sc {
namespace {

constexpr float kNearest = 1.3f, kFarthest = 24;  // metres from the eye; beyond, a flake is less than a pixel,
                                                   // because the soft dot is bright in its middle third only
constexpr float kAbove = 30, kReach = 60;
constexpr float kHighest = 11;   // metres above the ground at birth
constexpr float kLongest = 5;    // seconds
constexpr int kInAGroup = 4;     // flakes that share a ray
constexpr int kMostGroups = 6;   // in a tick

const life::Recipe kFlake{.look = {.name = "sotf-complete snowfall",
                                   .maxParticles = 4500,
                                   .rate = 0,
                                   .turbulence = 0.35f,
                                   .turbulenceScale = 0.35f,
                                   .fade = 0.08f,
                                   .fadeOut = 0.12f},
                          .shape = life::Shape::kDot,
                          .tint = {1.15f, 1.18f, 1.25f, 1},
                          .nearFrom = 0.5f,
                          .nearTo = 1.3f,
                          .largest = 0.05f};

class ThickSnow final : public Feature {
public:
    ThickSnow()
        : Feature({.id = "thick_snow",
                   .section = "particles",
                   .from = Tier::kMedium,
                   .title = {"Thick snowfall", "Густой снегопад"},
                   .help = {"Many more snowflakes, driven by the wind; a snowstorm hides the forest",
                            "Снежинок намного больше, их несёт ветер; в метель не видно леса"},
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 2, {"How many flakes", "Сколько снежинок"}, 0.25f};

    void Tick(const Frame& frame) override {
        if (!mask_) mask_ = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
        flakes_.WarmUp(kFlake, frame);
        const float rate = PerSecond(frame) * amount / kInAGroup;
        if (rate <= 0 || frame.gameDt <= 0) {
            owed_ = 0;
            return;
        }
        if (!flakes_.Make(kFlake, frame.now)) return;
        const Vec3 wind = life::Wind(frame) * 1.6f;
        owed_ = std::min(owed_ + rate * frame.gameDt, static_cast<float>(kMostGroups));
        for (; owed_ >= 1; owed_ -= 1) Group(frame, wind);
    }

    void Reset() override {
        flakes_.Destroy();
        owed_ = 0;
    }

private:
    static float PerSecond(const Frame& frame) {
        if (!frame.snowing || frame.inCave || !frame.inOutsideWorld || frame.underwater || frame.inInventory) return 0;
        const float share = ByTier(frame.tier, 0.3f, 0.55f, 1.0f, 1.3f);
        switch (frame.rain) {
            case Rain::kNone: return 0;
            case Rain::kLight: return 180 * share;
            case Rain::kMedium: return 500 * share;
            case Rain::kHeavy: return 900 * share;
        }
        return 0;
    }

    void Group(const Frame& frame, Vec3 wind) {
        // Around where the player looks, and some way upwind of there.
        const float yaw = std::atan2(frame.cameraForward.x, frame.cameraForward.z) + dice_.Around(1.15f);
        const float distance = Lerp(kNearest, kFarthest, dice_.Next());
        Vec3 at = frame.cameraPos + Vec3{std::sin(yaw) * distance, 0, std::cos(yaw) * distance} - wind * 1.2f;
        RaycastHit hit{};
        const bool ground = unity::Raycast(at + Vec3{0, kAbove, 0}, {0, -1, 0}, kReach, mask_, &hit);
        // Over a cliff there is no end to the fall; the eye is in the middle then.
        const float floor = std::max(ground ? hit.point.y : -1e9f, frame.cameraPos.y - kHighest * 0.6f);
        for (int i = 0; i < kInAGroup; ++i) {
            const float height = dice_.In(0.4f, kHighest), fall = dice_.In(1.3f, 2.6f);
            const float white = dice_.In(0.88f, 1.0f);
            flakes_.Put({.position = {at.x + dice_.Around(1.2f), floor + height, at.z + dice_.Around(1.2f)},
                         .velocity = wind * dice_.In(0.75f, 1.2f) + dice_.Sideways() * 0.35f + Vec3{0, -fall, 0},
                         .size = dice_.In(0.05f, 0.105f),
                         .lifetime = std::min(height / fall, kLongest),
                         .color = {white, white, 1, dice_.In(0.8f, 1.0f)}});
        }
    }

    life::Emitter flakes_;
    life::Dice dice_;
    int32_t mask_ = 0;
    float owed_ = 0;  // groups, as a fraction
};

SC_FEATURE(ThickSnow);

}  // namespace
}  // namespace sc
