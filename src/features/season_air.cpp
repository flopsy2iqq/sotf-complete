// What the air carries, by the season.
//
// Spring and summer: pollen and the seeds of dandelions drift through the
// sunlight and shine when one looks towards the sun. Autumn: leaves come down all
// the time, swaying from side to side, and gusts drive them over the ground; each
// flies in low hops along the slope until the gust lets go, and lies still for a
// moment. Winter: strong wind takes the snow off the ground in long low clouds.
// All of it goes where the game's wind goes.
//
// Sizes are those of the largest real ones. At 1080 lines something of 1 cm is not
// two pixels wide from 4 m away, and an upscaler takes it for noise.
//
// The game has leaves that fall from some trees, but none that move once they are
// down, and nothing in the air on a dry day.
#include "life_fx.h"
#include "sky_fx.h"

namespace sc {
namespace {

const life::Recipe kDots{.look = {.name = "sotf-complete pollen",
                                  .maxParticles = 520,
                                  .rate = 0,
                                  .turbulence = 0.14f,
                                  .turbulenceScale = 0.35f,
                                  .fade = 0.2f},
                         .tint = {1.7f, 1.65f, 1.5f, 1},
                         .nearFrom = 0.25f,
                         .nearTo = 0.8f,
                         .largest = 0.05f};
const life::Recipe kSeeds{.look = {.name = "sotf-complete seeds",
                                   .maxParticles = 130,
                                   .rate = 0,
                                   .turbulence = 0.2f,
                                   .turbulenceScale = 0.25f,
                                   .fade = 0.15f},
                          .shape = life::Shape::kSeed,
                          .tint = {1.7f, 1.7f, 1.62f, 1},
                          .nearFrom = 0.3f,
                          .nearTo = 0.9f,
                          .largest = 0.16f};
const life::Recipe kLeaves{.look = {.name = "sotf-complete leaves", .maxParticles = 170, .rate = 0},
                           .shape = life::Shape::kLeaf,
                           .tint = {1.25f, 1.2f, 1.15f, 1},
                           .nearFrom = 0.3f,
                           .nearTo = 0.9f,
                           .largest = 0.25f};
const life::Recipe kDrift{.look = {.name = "sotf-complete drifting snow",
                                   .maxParticles = 110,
                                   .rate = 0,
                                   .fade = 0.25f,
                                   .fadeOut = 0.6f},
                          .shape = life::Shape::kPuff,
                          .tint = {1.05f, 1.08f, 1.14f, 0.26f},
                          .soft = 0.35f,
                          .nearFrom = 0.6f,
                          .nearTo = 2.2f,
                          .growFrom = 0.55f,
                          .growTo = 1.9f,
                          .largest = 0.45f};

constexpr float kLeafFalls = 2.4f;  // m/s2: the air holds a leaf
constexpr int kLeavesPerTick = 4;   // that may ask for the ground under them

class SeasonAir final : public Feature {
public:
    SeasonAir()
        : Feature({.id = "season_air",
                   .section = "particles",
                   .title = {"Seasons in the air", "Время года в воздухе"},
                   .help = {"Pollen and seeds drift in the spring and summer sun, gusts drive leaves over the autumn ground, "
                            "and strong winter wind blows snow along it",
                            "Весной и летом на солнце летают пыльца и пух, осенью порывы ветра гонят по земле листья, "
                            "а зимой сильный ветер метёт позёмку"},
                   .needs = {life::Ready, sky::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How much of it", "Сколько всего этого"}, 0.25f};

    void Tick(const Frame& frame) override {
        const bool warm = frame.season == Season::kSpring || frame.season == Season::kSummer;
        const bool winter = frame.season == Season::kWinter;
        if (frame.season != season_) {
            seeds_.Destroy();
            leaves_.Destroy();
            drift_.Destroy();
            flying_.clear();
            season_ = frame.season;
            told_ = false;
        }
        if (frame.season != Season::kAutumn) dots_.WarmUp(kDots, frame);
        if (warm) seeds_.WarmUp(kSeeds, frame);
        else if (winter) drift_.WarmUp(kDrift, frame);
        else leaves_.WarmUp(kLeaves, frame);

        if (frame.gameDt <= 0) return;
        const bool open = !frame.inCave && frame.inOutsideWorld && !frame.underwater && !frame.inInventory;
        wind_ = life::Wind(frame);
        if (frame.season == Season::kAutumn) return Autumn(frame, open);
        if (!open) return;
        if (warm) Pollen(frame);
        else Snow(frame);
    }

    void Reset() override {
        dots_.Destroy();
        seeds_.Destroy();
        leaves_.Destroy();
        drift_.Destroy();
        flying_.clear();
        shown_.clear();
        owedDots_ = owedSeeds_ = owedSnow_ = owedLeaves_ = owedFalling_ = 0;
        gust_ = gustLeft_ = 0;
        nextGust_ = 4;
        told_ = false;
    }

private:
    struct Leaf {
        Vec3 at{}, velocity{};  // y of both: over the ground, along its slope
        Vec3 ground{}, normal{};
        Color color{};
        float rotation = 0, spin = 0, size = 0, age = 0, left = 0;
        float phase = 0;  // of its swaying while it falls
        bool rests = false, falls = false, knows = false;  // knows: the ground right below, near its end
    };

    void Say(const char* what, float number) {
        if (!told_) LOGI("season_air: %s, %.0f a second, wind %.1f m/s", what, number, Length(wind_));
        told_ = true;
    }

    // ---- Spring and summer

    void Pollen(const Frame& frame) {
        const sky::State sky = sky::Look();
        const float sun = sky.known ? SmoothStep(InverseLerp(2, 12, sky.sunHeight)) * (1 - SmoothStep(sky.storm * 3)) : 0;
        const float dry = frame.rain == Rain::kNone ? 1 - SmoothStep(InverseLerp(0.35f, 0.9f, frame.wetness)) : 0;
        const float share = sun * dry * SmoothStep(InverseLerp(0.3f, 0.8f, frame.openness)) * amount;
        if (share <= 0.02f) return;
        const float rate = ByTier(frame.tier, 9.0f, 20.0f, 34.0f, 46.0f) * share;
        // More seeds in spring, more pollen in summer.
        const float seeds = ByTier(frame.tier, 2.5f, 5.0f, 8.0f, 11.0f) * share * (frame.season == Season::kSpring ? 1.0f : 0.6f);
        owedDots_ = std::min(owedDots_ + rate * frame.gameDt, 6.0f);
        owedSeeds_ = std::min(owedSeeds_ + seeds * frame.gameDt, 3.0f);
        const auto drift = [&](float wind) {
            return wind_ * wind + dice_.Sideways() * 0.09f + Vec3{0, dice_.In(-0.09f, 0.05f), 0};
        };
        const auto spot = [&](float farthest) {
            // Upwind, so that it crosses the image.
            return sky::Ahead(frame, dice_, 1.0f, 0.9f, farthest) + Vec3{0, dice_.In(-1.1f, 2.4f), 0} - wind_ * 0.8f;
        };
        if (owedDots_ >= 1 && dots_.Make(kDots, frame.now))
            for (; owedDots_ >= 1; owedDots_ -= 1) {
                const Vec3 at = spot(9);
                // Light that goes through and past it: brightest towards the sun.
                const float towards = std::max(Dot(Normalized(at - frame.cameraPos), sky.toSun), 0.0f);
                dots_.Put({.position = at,
                           .velocity = drift(dice_.In(0.25f, 0.5f)),
                           .size = dice_.In(0.012f, 0.027f),
                           .lifetime = dice_.In(5, 9),
                           .color = {1, 0.96f, 0.78f, (0.4f + 0.6f * towards * towards) * dice_.In(0.6f, 1.0f)}});
            }
        if (owedSeeds_ >= 1 && seeds_.Make(kSeeds, frame.now))
            for (; owedSeeds_ >= 1; owedSeeds_ -= 1)
                seeds_.Put({.position = spot(11),
                            .velocity = drift(dice_.In(0.35f, 0.65f)),
                            .size = dice_.In(0.07f, 0.12f),
                            .lifetime = dice_.In(7, 12),
                            .rotation = dice_.Around(0.6f),
                            .color = {1, 1, 1, dice_.In(0.7f, 1.0f)}});
        Say("pollen and seeds", rate + seeds);
    }

    // ---- Winter

    void Snow(const Frame& frame) {
        // The wind of the game is 0.2 to 0.35 most of the time and up to 0.7.
        const float power = SmoothStep(InverseLerp(0.2f, 0.62f, frame.wind));
        const auto t = static_cast<float>(std::fmod(frame.now, 3600.0));
        const float gust = 0.35f + 0.65f * SmoothStep(0.5f + 0.5f * std::sin(t * 0.62f) * std::sin(t * 0.23f + 1));
        const float rate = ByTier(frame.tier, 6.0f, 14.0f, 26.0f, 36.0f) * power * gust * amount;
        if (rate <= 0.05f) return;
        owedSnow_ = std::min(owedSnow_ + rate * frame.gameDt, 3.0f);
        if (owedSnow_ < 1 || !drift_.Make(kDrift, frame.now)) return;
        const bool sparkles = dots_.Make(kDots, frame.now);
        const Vec3 along = Normalized(wind_);
        for (; owedSnow_ >= 1; owedSnow_ -= 1) {
            RaycastHit hit{};
            const Vec3 spot = sky::Ahead(frame, dice_, 1.15f, 2, 26) - along * 3;
            if (!sky::Below(spot, 12, 30, &hit) || hit.point.y < sky::kSea + 1.5f || life::InWater(hit.point)) continue;
            const Vec3 way = Normalized(along - hit.normal * Dot(along, hit.normal)) * (2.5f + 6 * frame.wind);
            drift_.Put({.position = hit.point + hit.normal * 0.12f,
                        .velocity = way * dice_.In(0.8f, 1.2f) + Vec3{0, dice_.In(0, 0.12f), 0},
                        .size = dice_.In(0.5f, 1.15f),
                        .lifetime = dice_.In(1.2f, 2.4f),
                        .rotation = dice_.In(0, 6.28f),
                        .color = {1, 1, 1, dice_.In(0.4f, 1.0f) * (0.45f + 0.55f * power)}});
            for (int i = 0; sparkles && i < 2; ++i)
                dots_.Put({.position = hit.point + dice_.Sideways() * dice_.In(0, 0.6f) + Vec3{0, dice_.In(0.05f, 0.3f), 0},
                           .velocity = way * dice_.In(1.0f, 1.4f) + Vec3{0, dice_.In(0.05f, 0.5f), 0},
                           .size = dice_.In(0.01f, 0.022f),
                           .lifetime = dice_.In(0.8f, 1.6f),
                           .color = {0.9f, 0.95f, 1, dice_.In(0.5f, 1.0f)}});
        }
        Say("snow off the ground", rate);
    }

    // ---- Autumn

    void Autumn(const Frame& frame, bool open) {
        const float wet = frame.rain != Rain::kNone ? 0.0f : 1 - 0.7f * frame.wetness;  // wet leaves stick
        gustLeft_ = std::max(gustLeft_ - frame.gameDt, 0.0f);
        // It comes at once and goes slowly.
        gust_ = MoveTowards(gust_, gustLeft_ > 0 ? 1.0f : 0.0f, frame.gameDt / (gustLeft_ > 0 ? 0.4f : 2.2f));
        if (open && wet > 0) nextGust_ -= frame.gameDt * (0.35f + 2 * frame.wind) * (0.5f + 0.5f * wet);
        if (nextGust_ <= 0) {
            nextGust_ = dice_.In(4, 13);
            gustLeft_ = dice_.In(1.4f, 3.2f);
            const Vec3 along = Dot(wind_, wind_) > 0.01f ? Normalized(wind_) : dice_.Sideways();
            push_ = along * ((2.0f + 5 * frame.wind) * dice_.In(0.8f, 1.2f));
            // Upwind of what the player looks at, so that they come through there.
            from_ = sky::Ahead(frame, dice_, 0.9f, 4, 13) - push_ * 0.9f;
            rate_ = ByTier(frame.tier, 5.0f, 9.0f, 14.0f, 20.0f) * dice_.In(0.7f, 1.3f) * amount * wet;
        }
        if (gustLeft_ > 0 && open) owedLeaves_ = std::min(owedLeaves_ + rate_ * frame.gameDt, 3.0f);
        const size_t most = ByTier<size_t>(frame.tier, 40, 80, 125, 165);
        for (; owedLeaves_ >= 1; owedLeaves_ -= 1)
            if (flying_.size() < most && leaves_.Make(kLeaves, frame.now)) Lift(from_ + dice_.Sideways() * dice_.In(0, 3.5f), false);
        // Those that come down by themselves; the wind shakes more of them off.
        const float falling = ByTier(frame.tier, 3.5f, 7.0f, 11.0f, 15.0f) * (0.7f + frame.wind) * (1 - 0.4f * frame.wetness) *
                              (frame.rain == Rain::kNone ? 1.0f : 0.5f) * amount;
        if (open) owedFalling_ = std::min(owedFalling_ + falling * frame.gameDt, 3.0f);
        for (; owedFalling_ >= 1; owedFalling_ -= 1)
            if (flying_.size() < most && leaves_.Make(kLeaves, frame.now))
                Lift(sky::Ahead(frame, dice_, 1.05f, 2.5f, 15) - wind_ * 1.5f, true);
        if (flying_.empty()) {
            if (!shown_.empty()) {
                shown_.clear();
                leaves_.Show(shown_);
            }
            return;
        }
        int rays = kLeavesPerTick;
        for (Leaf& leaf : flying_) Move(leaf, frame.gameDt, &rays);
        std::erase_if(flying_, [](const Leaf& leaf) { return leaf.left <= 0; });
        shown_.clear();
        for (const Leaf& leaf : flying_) {
            Color color = leaf.color;
            color.a = Clamp01(leaf.age * 4) * Clamp01(leaf.left * 1.3f);
            // It turns over in the air: seen from the side it is narrower.
            const float over = leaf.rests ? 1 : 0.7f + 0.3f * std::fabs(std::cos(leaf.rotation * 1.7f));
            shown_.push_back({.position = {leaf.at.x, Ground(leaf) + leaf.at.y, leaf.at.z},
                              .velocity = {},
                              .size = leaf.size * over,
                              .lifetime = 1,
                              .rotation = leaf.rotation,
                              .color = color});
        }
        leaves_.Show(shown_);
        Say("leaves come down", falling);
    }

    static float Ground(const Leaf& leaf) {
        const Vec3 n = leaf.normal, d = leaf.at - leaf.ground;
        return leaf.ground.y - (n.x * d.x + n.z * d.z) / std::max(n.y, 0.35f);
    }

    // A leaf off the ground, or one that is still coming down.
    void Lift(Vec3 spot, bool falls) {
        RaycastHit hit{};
        // Only where trees may stand; never on a beach, in water or on a roof.
        if (!sky::Below(spot, 6, 20, &hit) || hit.point.y < sky::kSea + 3 || hit.normal.y < 0.6f || life::InWater(hit.point))
            return;
        static constexpr Color kColors[] = {{0.8f, 0.36f, 0.08f, 1}, {0.88f, 0.58f, 0.1f, 1}, {0.62f, 0.3f, 0.1f, 1},
                                            {0.82f, 0.2f, 0.07f, 1}, {0.75f, 0.6f, 0.16f, 1}};
        const Color base = kColors[static_cast<size_t>(dice_.Next() * 5) % 5];
        const float shade = dice_.In(0.75f, 1.15f);
        Leaf leaf;
        leaf.ground = leaf.at = hit.point;
        leaf.at.y = 0.03f;
        leaf.normal = hit.normal;
        leaf.color = {base.r * shade, base.g * shade, base.b * shade, 1};
        leaf.size = dice_.In(0.13f, 0.23f);  // with its stem, and the picture has a rim
        leaf.rotation = dice_.In(0, 6.28f);
        leaf.falls = falls;
        if (falls) {
            leaf.at.y = dice_.In(2.5f, 7);
            leaf.phase = dice_.In(0, 6.28f);
            leaf.spin = dice_.Around(2.2f);
            leaf.velocity = wind_ * dice_.In(0.4f, 0.8f) + dice_.Sideways() * 0.15f;
            leaf.velocity.y = -dice_.In(0.8f, 1.35f);
            leaf.left = leaf.at.y / -leaf.velocity.y + 5;
        } else {
            leaf.left = dice_.In(4, 7);
            Hop(leaf);
        }
        flying_.push_back(leaf);
    }

    void Hop(Leaf& leaf) {
        leaf.velocity = push_ * (dice_.In(0.6f, 1.1f) * (0.35f + 0.65f * gust_)) + dice_.Sideways() * 0.35f;
        leaf.velocity.y = dice_.In(0.4f, 1.5f) * (0.4f + 0.6f * gust_);
        leaf.spin = dice_.Around(9);
    }

    void Move(Leaf& leaf, float dt, int* rays) {
        leaf.age += dt;
        leaf.left -= dt;
        if (leaf.rests) return;
        if (leaf.falls) {
            // To one side and back like a pendulum, slowest at the ends.
            leaf.phase += dt * 3.4f;
            const Vec3 side = Normalized(Vec3{leaf.velocity.z + 0.01f, 0, -leaf.velocity.x});
            leaf.at = leaf.at + (leaf.velocity + push_ * (0.35f * gust_)) * dt + side * (std::cos(leaf.phase) * 1.1f * dt);
            leaf.at.y -= 0.45f * leaf.velocity.y * std::cos(2 * leaf.phase) * dt;
            leaf.rotation += (leaf.spin + 1.6f * std::sin(leaf.phase)) * dt;
            if (!leaf.knows && leaf.at.y < 1.6f && *rays > 0) {
                // It has drifted some metres, and the ground there is another one.
                --*rays;
                RaycastHit under{};
                const float height = Ground(leaf) + leaf.at.y;
                if (!sky::Below({leaf.at.x, height, leaf.at.z}, 1.5f, 9, &under) || life::InWater(under.point)) {
                    leaf.left = 0;
                    return;
                }
                leaf.ground = under.point;
                leaf.normal = under.normal;
                leaf.at.y = std::max(height - under.point.y, 0.03f);
                leaf.knows = leaf.at.y < 1.6f;
            }
        } else {
            leaf.velocity.y = std::max(leaf.velocity.y - kLeafFalls * dt, -1.3f);
            leaf.at = leaf.at + leaf.velocity * dt;
            leaf.rotation += leaf.spin * dt;
        }
        if (leaf.at.y > 0.03f || leaf.velocity.y > 0) return;
        leaf.at.y = 0.03f;
        if (*rays <= 0) return;  // it slides on until its turn comes
        --*rays;
        RaycastHit hit{};
        const float height = Ground(leaf);
        if (!sky::Below({leaf.at.x, height, leaf.at.z}, 1.2f, 4, &hit) || life::InWater(hit.point)) {
            leaf.left = 0;
            return;
        }
        leaf.ground = hit.point;
        leaf.normal = hit.normal;
        leaf.falls = false;
        if (dice_.Next() < 0.25f + 0.7f * gust_) return Hop(leaf);
        leaf.rests = true;
        leaf.left = std::min(leaf.left, dice_.In(1.2f, 3.0f));
    }

    life::Emitter dots_, seeds_, leaves_, drift_;
    life::Dice dice_;
    std::vector<Leaf> flying_;
    std::vector<life::Particle> shown_;
    Vec3 wind_{}, push_{}, from_{};
    Season season_ = Season::kSummer;
    float owedDots_ = 0, owedSeeds_ = 0, owedSnow_ = 0, owedLeaves_ = 0, owedFalling_ = 0;
    float gust_ = 0, gustLeft_ = 0, nextGust_ = 4, rate_ = 0;
    bool told_ = false;
};
SC_FEATURE(SeasonAir);

}  // namespace
}  // namespace sc
