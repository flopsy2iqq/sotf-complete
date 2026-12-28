// Shooting stars in clear nights.
//
// Every minute or two one crosses the part of the sky the player looks at: most
// are faint and gone in half a second, one in twelve is a bright one that is
// followed for a moment. A star is one flat picture 2.6 km away that is as long as
// its trail, so mountains and trees hide it, and it is light in the image only:
// nothing on the ground gets any brighter.
#include "life_fx.h"
#include "sky_fx.h"

namespace sc {
namespace {

constexpr float kFar = 2600;        // metres
constexpr float kDegrees = 57.29578f;

// The trail from its end (u 0) to the head (u 1).
Color Trail(float u, float v) {
    const float across = (v - 0.5f) * 2;
    const float tail = std::pow(u, 2.6f) * std::exp(-across * across * Lerp(60, 22, u));
    const float hx = (u - 0.965f) / 0.03f, hy = across / 0.42f;
    const float head = std::exp(-(hx * hx + hy * hy) * 1.6f);
    const float edge = SmoothStep((1 - std::fabs(across)) * 6) * SmoothStep((1 - u) * 120) * SmoothStep(u * 20);
    const float light = Clamp01((0.75f * tail + head) * edge);
    return {light, light, light, 1};
}

class ShootingStars final : public Feature {
public:
    ShootingStars()
        : Feature({.id = "shooting_stars",
                   .section = "light",
                   .title = {"Shooting stars", "Падающие звёзды"},
                   .help = {"In a clear night a shooting star crosses the sky every minute or two, now and then a bright one",
                            "В ясную ночь раз в минуту-две по небу пролетает падающая звезда, изредка яркая"},
                   .needs = {sky::Ready}}) {}

    Option<float> minutes{this, "minutes", 1.4f, 0.1f, 20,
                          {"Minutes from one to the next, on average", "Минут от одной до другой в среднем"}, 0.1f};
    Option<float> strength{this, "strength", 1, 0.25f, 3, {"How bright they are", "Яркость"}, 0.25f};

    void Tick(const Frame& frame) override {
        if (frame.unseen && !picture_) Make(frame.now);
        if (frame.gameDt <= 0) return;
        if (flying_) return Fly(frame);
        if (frame.now < lookAt_) return;
        lookAt_ = frame.now + 0.25;
        const bool open = frame.inOutsideWorld && !frame.inCave && !frame.underwater && !frame.inInventory &&
                          frame.rain == Rain::kNone && frame.room < Room::kCeiling;
        const sky::State sky = open ? sky::Look() : sky::State{};
        // Dark enough for stars, and no clouds in front of them.
        if (!sky.known || sky.sunHeight > -7 || sky.storm > 0.12f) {
            wait_ = -1;
            return;
        }
        const float mean = minutes * 60;
        if (wait_ < 0) wait_ = dice_.In(0.15f, 1.0f) * mean;
        wait_ -= 0.25f;
        if (wait_ > 0) return;
        wait_ = dice_.In(0.4f, 1.6f) * mean;
        if (picture_ || Make(frame.now)) Start(frame);
    }

    void Reset() override {
        picture_.Destroy();
        flying_ = false;
        wait_ = -1;
        lookAt_ = 0;
        told_ = false;
    }

private:
    bool Make(double now) {
        return picture_.Make("sotf-complete shooting star", sky::Quad(), 256, 32, Trail, now);
    }

    void Start(const Frame& frame) {
        const float yaw = std::atan2(frame.cameraForward.x, frame.cameraForward.z) * kDegrees;
        const float pitch = std::asin(std::clamp(frame.cameraForward.y, -1.0f, 1.0f)) * kDegrees;
        const bool bright = dice_.Next() < 0.085f;
        // In the image, but above the trees.
        const float height = std::clamp(pitch + dice_.In(4, 26), 17.0f, 72.0f);
        from_ = sky::Direction(yaw + dice_.Around(32), height);
        // Downwards at a slant, to one side or the other.
        const Vec3 side = Normalized(Cross({0, 1, 0}, from_)), up = Cross(from_, side);
        const float slant = dice_.In(12, 62) / kDegrees, way = dice_.Next() < 0.5f ? -1.0f : 1.0f;
        along_ = side * (std::cos(slant) * way) - up * std::sin(slant);
        // It burns out above the horizon.
        length_ = std::min(bright ? dice_.In(24, 38) : dice_.In(9, 20), (height - 5) / std::sin(slant)) / kDegrees;
        lasts_ = bright ? dice_.In(1.0f, 1.6f) : dice_.In(0.35f, 0.75f);
        // Linear. Many faint ones and few that are clearly seen.
        light_ = (bright ? dice_.In(8, 16) : 0.45f * std::pow(6.0f, dice_.Next())) * strength;
        wide_ = bright ? 0.42f : 0.26f;  // degrees, most of it the soft edge
        // The night's grading takes red and green away from everything bright and
        // would turn white into cyan; (1, 0.8, 0.55) comes out of it as white.
        color_ = Lerp(Color{1, 0.8f, 0.55f, 1}, Color{0.92f, 0.86f, 0.76f, 1}, bright ? 0.5f : dice_.Next());
        age_ = 0;
        flying_ = true;
        if (!told_) LOGI("shooting_stars: the first one, on average one every %.1f minutes", static_cast<float>(minutes));
        told_ = true;
        Fly(frame);
    }

    void Fly(const Frame& frame) {
        const float t = age_ / lasts_;
        age_ += frame.gameDt;
        if (t >= 1.25f || !frame.inOutsideWorld) {  // the trail goes out after the head has
            flying_ = false;
            return picture_.Hide();
        }
        const float head = length_ * std::min(t, 1.0f);
        const float tail = std::max(length_ * (t * 1.25f - 0.5f), 0.0f);
        const float glow = SmoothStep(t * 7) * (1 - SmoothStep(InverseLerp(0.72f, 1.25f, t))) * light_;
        const auto at = [&](float angle) { return from_ * std::cos(angle) + along_ * std::sin(angle); };
        const Vec3 a = at(std::min(tail, head)), b = at(std::max(head, tail + 0.002f));
        const Vec3 middle = Normalized(a + b);
        picture_.Show(frame.cameraPos + middle * kFar, sky::Facing(middle, b - a),
                      {std::max(Distance(a, b), 0.004f) * kFar, wide_ / kDegrees * kFar, 1},
                      {color_.r * glow, color_.g * glow, color_.b * glow, 1});
    }

    sky::Picture picture_;
    life::Dice dice_;
    Vec3 from_{}, along_{};
    Color color_{};
    float length_ = 0, lasts_ = 1, light_ = 0, wide_ = 0, age_ = 0;
    float wait_ = -1;  // seconds of clear sky until the next one; below 0: not known yet
    double lookAt_ = 0;
    bool flying_ = false, told_ = false;
};
SC_FEATURE(ShootingStars);

}  // namespace
}  // namespace sc
