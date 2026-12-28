// Butterflies over the meadows.
//
// On a dry day in spring and summer, when the sun stands high, a few of them
// flutter about where there are not many trees: from one flower to the next, now
// and then onto a stone or a log to spread their wings in the sun. They give way
// when the player comes close.
//
// The game has butterflies only as a rare event: a single one that settles on the
// player. These are pictures only and never touch anybody (life_creatures.h).
#include "life_flight.h"
#include "life_places.h"
#include "life_wings.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("butterflies");

constexpr float kLeave = 15;      // metres from the player at which one is forgotten
constexpr size_t kForest = 7;     // so many trees within 14 m are a forest
constexpr life::Paint kPaint{.name = "sotf-complete butterflies", .most = 24 * 14, .thick = 0.2f};

class Butterflies final : public Feature {
public:
    Butterflies()
        : Feature({.id = "butterflies",
                   .section = "particles",
                   .title = {"Butterflies", "Бабочки"},
                   .help = {"On dry, sunny days in spring and summer butterflies flutter over the meadows and rest on "
                            "stones and logs",
                            "В сухие солнечные дни весной и летом над полянами порхают бабочки и отдыхают на камнях "
                            "и брёвнах"},
                   .bindings = &sc_bindings,
                   .needs = {life::WingsReady, life::PlacesReady}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 4, {"How many", "Сколько"}, 0.25f};

    void Tick(const Frame& frame) override {
        painter_.WarmUp(kPaint, frame);
        if (!frame.inOutsideWorld || frame.inCave) return Clear();
        if (frame.gameDt <= 0) return;
        look_ -= frame.gameDt;
        if (look_ <= 0) {
            look_ = 3;
            wanted_ = Wanted(frame);
        }
        Come(frame);
        if (all_.empty()) return painter_.Hide();
        for (Butterfly& b : all_) Fly(b, frame);
        std::erase_if(all_, [](const Butterfly& b) { return b.leaves && b.seen <= 0; });
        canvas_.Begin(frame.cameraPos);
        for (const Butterfly& b : all_) {
            // Nose up a little, wings from flat to closed over its back.
            const Vec3 nose = b.heading + Vec3{0, b.sits > 0 ? 0.1f : 0.35f, 0};
            const life::Body body = life::Facing(b.fly.at, nose, b.fly.bank * 0.5f, b.size);
            const float open = b.sits > 0 ? 0.95f + 0.5f * std::sin(b.fly.beat * 0.17f) : 0.45f + 0.85f * std::sin(b.fly.beat);
            life::DrawButterfly(canvas_, body, life::kButterflies[b.look], open, b.seen);
        }
        canvas_.Sort();
        painter_.Show(canvas_);
    }

    void Reset() override {
        Clear();
        painter_.Destroy();
        look_ = comes_ = 0;
        wanted_ = 0;
        told_ = false;
    }

private:
    struct Butterfly {
        life::Flyer fly;
        Vec3 home{}, target{}, heading{0, 0, 1};
        float ground = 0, size = 0.03f, change = 0, seen = 0;
        float sits = 0;      // seconds it stays where it is
        bool lands = false;  // the target is a place to sit
        bool leaves = false;
        size_t look = 0;
    };

    size_t Wanted(const Frame& frame) {
        const float season = frame.season == Season::kSummer ? 1.0f : frame.season == Season::kSpring ? 0.8f
                             : frame.season == Season::kAutumn ? 0.3f : 0.0f;
        const sky::State sky = sky::Look();
        if (season <= 0 || !sky.known || sky.sunHeight < 12 || sky.storm > 0.05f || frame.rain != Rain::kNone ||
            frame.wetness > 0.45f || frame.wind > 0.55f || frame.openness < 0.6f || frame.unseen ||
            frame.playerPos.y < sky::kSea + 1)
            return 0;
        life::Treetops(frame.playerPos, 14, kForest, &trees_);
        if (trees_.size() >= kForest) return 0;
        return std::min(static_cast<size_t>(ByTier(frame.tier, 2, 3, 4, 6) * season * amount + 0.5f), size_t{24});
    }

    void Come(const Frame& frame) {
        const auto stay = std::count_if(all_.begin(), all_.end(), [](const Butterfly& b) { return !b.leaves; });
        const auto here = static_cast<size_t>(stay);
        if (here > wanted_) {
            for (Butterfly& b : all_)
                if (!std::exchange(b.leaves, true)) break;
            return;
        }
        comes_ -= frame.gameDt;
        if (here == wanted_ || comes_ > 0 || all_.size() >= 24) return;
        comes_ = dice_.In(0.5f, 4);
        const Vec3 spot = sky::Ahead(frame, dice_, 1.0f, 5, 11);
        RaycastHit hit;
        if (!sky::Below(spot, 2.5f, 8, &hit) || life::InWater(hit.point + Vec3{0, 0.1f, 0})) return;
        if (!painter_.Make(kPaint, frame.now)) return;
        Butterfly b;
        b.home = hit.point;
        b.ground = hit.point.y;
        b.fly.at = b.target = hit.point + Vec3{0, dice_.In(0.4f, 1.4f), 0};
        b.size = dice_.In(0.024f, 0.038f);
        b.look = std::min(static_cast<size_t>(dice_.Next() * 5), life::kButterflies.size() - 1);
        b.fly.beat = dice_.In(0, 6.28f);
        all_.push_back(b);
        if (!told_) LOGI("butterflies: the first one %.0f m away, at most %zu", Distance(b.fly.at, frame.cameraPos), wanted_);
        told_ = true;
    }

    void Choose(Butterfly& b, const Frame& frame) {
        b.lands = false;
        b.change = dice_.In(0.35f, 1.3f);
        // Its flowers move on slowly, and it stays with the player for a while.
        b.home = b.home + dice_.Sideways() * 0.5f;
        const Vec3 spot = b.home + dice_.Sideways() * dice_.In(0.3f, 2.6f);
        RaycastHit hit;
        if (!sky::Below({spot.x, b.fly.at.y, spot.z}, 1.6f, 6, &hit)) return;
        b.ground = hit.point.y;
        b.target = hit.point + Vec3{0, dice_.In(0.25f, 1.5f), 0};
        // On the ground the grass would swallow it; a stone, a log or a wall will do.
        static const int32_t terrain = unity::LayerMaskOf({"Terrain"});
        Obj* collider = unity::HitCollider(hit);
        if (hit.normal.y > 0.7f && dice_.Next() < 0.45f && collider && !(terrain >> unity::Layer(collider) & 1) &&
            Distance(hit.point, frame.playerPos) > 2) {
            b.lands = true;
            b.target = hit.point + Vec3{0, 0.012f, 0};
            b.change = 6;  // it gives up when it has not got there by then
        }
    }

    void Fly(Butterfly& b, const Frame& frame) {
        const float dt = frame.gameDt;
        b.leaves |= Distance(b.fly.at, frame.cameraPos) > kLeave;
        b.seen = MoveTowards(b.seen, b.leaves ? 0.0f : 1.0f, dt / 1.2f);
        b.fly.beat += dt * 6.2831853f * 9.5f;
        const Vec3 off = b.fly.at - (frame.playerPos + Vec3{0, 1.1f, 0});
        const bool close = Dot(off, off) < 1.8f * 1.8f;
        if (b.sits > 0) {
            b.sits -= dt;
            if (close) b.sits = 0;
            if (b.sits > 0) return;
        }
        b.change -= dt;
        if (close) {
            b.home = b.home + Normalized({off.x, 0, off.z}) * (2.5f * dt);
            b.target = b.fly.at + Normalized({off.x, 0.6f, off.z}) * 2.0f;
            b.lands = false;
            b.change = 0.6f;
        } else if (b.change <= 0) {
            Choose(b, frame);
        }
        const Vec3 way = b.target - b.fly.at;
        const float left = Length(way);
        if (b.lands && left < 0.05f) {
            b.lands = false;
            b.sits = dice_.In(3, 10);
            b.fly.at = b.target;
            b.fly.velocity = {0, 0, 0};
            b.fly.bank = 0;
            b.change = 0;
            return;
        }
        Vec3 wanted = Normalized(way) * std::min(close ? 2.6f : 1.35f, 0.15f + left * 2.5f);
        // Every beat throws it up a little, and to one side.
        const float jump = b.lands && left < 0.5f ? 0.15f : 0.8f;
        const float x = std::sin(b.fly.beat * 0.23f), z = std::cos(b.fly.beat * 0.19f);
        wanted = wanted + Vec3{x * 0.7f, std::sin(b.fly.beat) * 1.1f, z * 0.7f} * jump;
        b.fly.Steer(wanted, 7, dt);
        b.fly.at.y = std::max(b.fly.at.y, b.ground + 0.01f);
        const Vec3 level{b.fly.velocity.x, 0, b.fly.velocity.z};
        b.heading = Normalized(b.heading + level * std::min(dt * 5, 1.0f));
    }

    void Clear() {
        all_.clear();
        wanted_ = 0;
        painter_.Hide();
    }

    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    std::vector<Butterfly> all_;
    std::vector<life::Treetop> trees_;
    float look_ = 0, comes_ = 0;
    size_t wanted_ = 0;
    bool told_ = false;
};
SC_FEATURE(Butterflies);

}  // namespace
}  // namespace sc
