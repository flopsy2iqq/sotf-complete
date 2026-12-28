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
// two pixels wide from 4 m away, and an upscaler takes it for noise. The leaves are
// not particles, which always face the eye, but have a shape of a few triangles
// that turns over in the air (life_wings.h).
//
// The game has leaves that fall from some trees, but none that move once they are
// down, and nothing in the air on a dry day.
#include <span>

#include "life_fx.h"
#include "life_wings.h"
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
constexpr int kMostLeaves = 165, kFineLeaves = 60;  // at once, and those of them drawn with all their points
// The sun shines through them, and they mirror next to nothing of the bright sky,
// which would take their colour away.
constexpr life::Paint kLeaves{.name = "sotf-complete leaves", .most = kMostLeaves * 2 + kFineLeaves * 11, .usual = 480,
                              .thick = 0.15f, .shine = 0.04f, .lean = 0.4f};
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
// Within a few steps a leaf is 20 to 50 pixels long and is seen to be one; at 10 m
// it is a dot. So every fourth passes there.
constexpr float kPassClose = 0.25f, kClose = 2, kStillClose = 6;
constexpr float kFine = 7.5f;  // metres: further away two triangles are enough

// What the trees and bushes of the game wear in autumn, as shares of the light
// they throw back (measured in a picture): orange first of all, then amber, yellow
// brown and rust. Pure red would look like a petal.
constexpr Color kColors[] = {{0.75f, 0.28f, 0.038f, 1}, {0.84f, 0.47f, 0.072f, 1}, {0.55f, 0.30f, 0.084f, 1},
                             {0.50f, 0.17f, 0.036f, 1}, {0.80f, 0.33f, 0.046f, 1},  {0.84f, 0.56f, 0.11f, 1}};
constexpr size_t kColorCount = sizeof(kColors) / sizeof(kColors[0]);

// One half of the outline, from the stem to the point, against the length of the
// blade: an oval leaf, and one with five lobes. The edges stand up a little and
// the point hangs, so that the light falls on every part of it in another way.
constexpr Vec3 kOval[] = {{0, 0, -0.5f}, {0.27f, 0.06f, -0.24f}, {0.31f, 0.08f, 0.04f}, {0.17f, 0.05f, 0.32f}, {0, -0.05f, 0.56f}};
constexpr Vec3 kLobes[] = {{0, 0, -0.4f},          {0.30f, 0.05f, -0.30f}, {0.30f, 0.06f, -0.12f}, {0.50f, 0.09f, 0.12f},
                           {0.26f, 0.06f, 0.17f}, {0.19f, 0.05f, 0.36f},  {0, -0.05f, 0.58f}};
constexpr Vec3 kFromAfar[] = {{0, 0, -0.5f}, {0.32f, 0.07f, 0}, {0, -0.04f, 0.56f}};

// 2, 9 or 13 triangles.
void DrawLeaf(life::Canvas& canvas, const life::Body& body, Color color, bool lobes, bool fine) {
    const Color edge = life::Shade(color, 1.06f), rib = life::Shade(color, 0.8f), stem = life::Shade(color, 0.5f);
    if (!fine) {
        for (const float side : {-1.0f, 1.0f})
            canvas.Triangle(body.Place(kFromAfar[0]), body.Place(kFromAfar[1].x * side, kFromAfar[1].y, 0),
                            body.Place(kFromAfar[2]), rib, edge, color);
        return;
    }
    const std::span<const Vec3> outline = lobes ? std::span<const Vec3>(kLobes) : std::span<const Vec3>(kOval);
    for (const float side : {-1.0f, 1.0f})
        for (size_t i = 0; i + 1 < outline.size(); ++i) {
            const Vec3 a = outline[i], b = outline[i + 1];
            canvas.Triangle(body.at, body.Place(a.x * side, a.y, a.z), body.Place(b.x * side, b.y, b.z), rib, edge, edge);
        }
    const float end = outline[0].z - 0.34f;
    canvas.Triangle(body.Place(outline[0]), body.Place(-0.02f, -0.05f, end), body.Place(0.02f, -0.05f, end), stem);
}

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
                   .needs = {life::Ready, life::WingsReady, sky::Ready}}) {}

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
        float rotation = 0, spin = 0, size = 0, age = 0, left = 0;  // size: the length of the blade
        float phase = 0;       // of its swaying while it falls
        float roll = 0, pitch = 0;  // how it lies in the air: to its side, and over its point
        float turns = 0;       // rad/s: some spin around their length all the way down
        bool lobes = false;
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
            if (flying_.size() < most && leaves_.Make(kLeaves, frame.now)) Blow(from_ + dice_.Sideways() * dice_.In(0, 3.5f));
        // Those that come down by themselves; the wind shakes more of them off.
        const float falling = ByTier(frame.tier, 3.5f, 7.0f, 11.0f, 15.0f) * (0.7f + frame.wind) * (1 - 0.4f * frame.wetness) *
                              (frame.rain == Rain::kNone ? 1.0f : 0.5f) * amount;
        if (open) owedFalling_ = std::min(owedFalling_ + falling * frame.gameDt, 3.0f);
        for (; owedFalling_ >= 1; owedFalling_ -= 1)
            if (flying_.size() < most && leaves_.Make(kLeaves, frame.now)) Drop(frame);
        if (flying_.empty()) return leaves_.Hide();
        int rays = kLeavesPerTick;
        for (Leaf& leaf : flying_) Move(leaf, frame.gameDt, &rays);
        std::erase_if(flying_, [](const Leaf& leaf) { return leaf.left <= 0; });
        canvas_.Begin(frame.cameraPos);
        int fine = kFineLeaves;
        for (const Leaf& leaf : flying_) {
            const Vec3 at{leaf.at.x, Ground(leaf) + leaf.at.y, leaf.at.z};
            const float away = Distance(at, frame.cameraPos);
            Color color = leaf.color;
            // One that comes into the player's face is gone before it fills the image.
            color.a = Clamp01(leaf.age * 4) * Clamp01(leaf.left * 1.3f) * Clamp01((away - 0.5f) * 2);
            DrawLeaf(canvas_, Lie(leaf, at), color, leaf.lobes, away < kFine && fine-- > 0);
        }
        leaves_.Show(canvas_);
        Say("leaves come down", falling);
    }

    static float Ground(const Leaf& leaf) {
        const Vec3 n = leaf.normal, d = leaf.at - leaf.ground;
        return leaf.ground.y - (n.x * d.x + n.z * d.z) / std::max(n.y, 0.35f);
    }

    // Flat on the ground, or as it is turned in the air.
    static life::Body Lie(const Leaf& leaf, Vec3 at) {
        life::Body b;
        b.at = at;
        b.size = leaf.size;
        if (leaf.at.y < 0.05f) b.up = leaf.normal;
        const Vec3 along{std::sin(leaf.rotation), 0, std::cos(leaf.rotation)};
        b.right = Normalized(Cross(b.up, along));
        b.forward = Cross(b.right, b.up);
        const float cr = std::cos(leaf.roll), sr = std::sin(leaf.roll), cp = std::cos(leaf.pitch), sp = std::sin(leaf.pitch);
        const Vec3 right = b.right * cr - b.up * sr, up = b.up * cr + b.right * sr;
        b.right = right;
        b.up = up * cp + b.forward * sp;
        b.forward = b.forward * cp - up * sp;
        return b;
    }

    // Only where trees may stand; never on a beach, in water or on a roof.
    bool NewLeaf(Vec3 spot, Leaf* leaf) {
        RaycastHit hit{};
        if (!sky::Below(spot, 6, 20, &hit) || hit.point.y < sky::kSea + 3 || hit.normal.y < 0.6f || life::InWater(hit.point))
            return false;
        leaf->ground = leaf->at = hit.point;
        leaf->at.y = 0.03f;
        leaf->normal = hit.normal;
        leaf->color = life::Shade(kColors[static_cast<size_t>(dice_.Next() * kColorCount) % kColorCount], dice_.In(0.75f, 1.12f));
        leaf->color.a = 1;
        leaf->size = dice_.In(0.1f, 0.19f);
        leaf->rotation = dice_.In(0, 6.28f);
        leaf->lobes = dice_.Next() < 0.5f;
        return true;
    }

    // Off the ground, with a gust.
    void Blow(Vec3 spot) {
        Leaf leaf;
        if (!NewLeaf(spot, &leaf)) return;
        leaf.left = dice_.In(4, 7);
        Hop(leaf);
        flying_.push_back(leaf);
    }

    // From a tree. The spot is where it is to pass the height of the eyes; it
    // begins so far upwind that it gets there.
    void Drop(const Frame& frame) {
        const bool close = dice_.Next() < kPassClose;
        const Vec3 spot = close ? sky::Ahead(frame, dice_, 0.8f, kClose, kStillClose) : sky::Ahead(frame, dice_, 1.05f, kStillClose, 15);
        Leaf leaf;
        if (!NewLeaf(spot, &leaf)) return;
        leaf.falls = true;
        leaf.phase = dice_.In(0, 6.28f);
        leaf.spin = dice_.Around(2.2f);
        if (dice_.Next() < 0.3f) leaf.turns = dice_.In(4, 9);
        leaf.velocity = wind_ * dice_.In(0.4f, 0.8f) + dice_.Sideways() * 0.15f;
        leaf.velocity.y = -dice_.In(0.8f, 1.35f);
        // Those that pass close by begin above the image.
        leaf.at.y = close ? dice_.In(4.5f, 7.5f) : dice_.In(2.5f, 7);
        const float eyes = std::clamp(frame.cameraPos.y - leaf.ground.y, 0.0f, leaf.at.y);
        const float until = (leaf.at.y - eyes) / -leaf.velocity.y;
        leaf.at.x -= leaf.velocity.x * until;
        leaf.at.z -= leaf.velocity.z * until;
        leaf.left = leaf.at.y / -leaf.velocity.y + 5;
        flying_.push_back(leaf);
    }

    void Hop(Leaf& leaf) {
        leaf.velocity = push_ * (dice_.In(0.6f, 1.1f) * (0.35f + 0.65f * gust_)) + dice_.Sideways() * 0.35f;
        leaf.velocity.y = dice_.In(0.4f, 1.5f) * (0.4f + 0.6f * gust_);
        leaf.spin = dice_.Around(5);
        leaf.turns = dice_.In(5, 12);  // head over heels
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
            // Steepest at the ends of its swing, and level near the ground.
            const float level = Clamp01(leaf.at.y * 2.5f);
            leaf.roll = leaf.turns > 0 ? leaf.roll + leaf.turns * dt : 1.0f * std::sin(leaf.phase) * level;
            leaf.pitch = 0.45f * std::sin(leaf.phase * 0.53f + leaf.size * 60) * level;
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
            leaf.pitch += leaf.turns * dt;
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
        leaf.roll = leaf.pitch = 0;
        if (dice_.Next() < 0.25f + 0.7f * gust_) return Hop(leaf);
        leaf.rests = true;
        leaf.left = std::min(leaf.left, dice_.In(1.2f, 3.0f));
    }

    life::Emitter dots_, seeds_, drift_;
    life::Painter leaves_;
    life::Canvas canvas_;
    life::Dice dice_;
    std::vector<Leaf> flying_;
    Vec3 wind_{}, push_{}, from_{};
    Season season_ = Season::kSummer;
    float owedDots_ = 0, owedSeeds_ = 0, owedSnow_ = 0, owedLeaves_ = 0, owedFalling_ = 0;
    float gust_ = 0, gustLeft_ = 0, nextGust_ = 4, rate_ = 0;
    bool told_ = false;
};
SC_FEATURE(SeasonAir);

}  // namespace
}  // namespace sc
