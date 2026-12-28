// Butterflies over the meadows.
//
// On a dry day in spring and summer, when the sun stands high, a few of them
// flutter about where there are not many trees: from one flower to the next, now
// and then onto a stone or a log to spread their wings in the sun. They give way
// when the player comes close.
//
// They are twice the size of real ones and keep to where the player looks, a few
// steps away: a true one eight metres off is four pixels wide.
//
// The game has butterflies only as a rare event: a single one that settles on the
// player. These are pictures only and never touch anybody (life_creatures.h).
#include "life_flight.h"
#include "life_places.h"
#include "life_stage.h"
#include "life_wings.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("butterflies");

constexpr float kLeave = 11;      // metres from the player at which one is forgotten
constexpr float kNearest = 2.5f, kFarthest = 6;  // metres from the player to its flowers
constexpr size_t kForest = 7;     // so many trees within 14 m are a forest
constexpr size_t kMost = 24;
constexpr float kStaged = 60;     // seconds they stay for the autopilot
constexpr life::Paint kPaint{.name = "sotf-complete butterflies", .most = static_cast<int>(kMost) * 14, .usual = 8 * 14,
                             .thick = 0.2f, .lean = 0.7f};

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
        staged_ = std::max(staged_ - frame.gameDt, 0.0f);
        if (stage_.Asked() >= 0 && !frame.unseen && painter_.Make(kPaint, frame.now)) Appear(frame);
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
        look_ = comes_ = staged_ = 0;
        wanted_ = 0;
        told_ = false;
    }

private:
    struct Butterfly {
        life::Flyer fly;
        Vec3 home{}, target{}, heading{0, 0, 1};
        float ground = 0, size = 0.06f, change = 0, seen = 0;
        float behind = 0;    // seconds the player has been looking elsewhere
        float sits = 0;      // seconds it stays where it is
        bool lands = false;  // the target is a place to sit
        bool leaves = false;
        size_t look = 0;
    };

    Butterfly New(Vec3 over, float ground) {
        Butterfly b;
        b.home = {over.x, ground, over.z};
        b.ground = ground;
        b.fly.at = b.target = {over.x, ground + dice_.In(0.5f, 1.6f), over.z};
        b.size = dice_.In(0.056f, 0.072f);  // from 10 to 13 cm across
        b.look = std::min(static_cast<size_t>(dice_.Next() * 5), life::kButterflies.size() - 1);
        b.fly.beat = dice_.In(0, 6.28f);
        return b;
    }

    // For the autopilot: one of each colour in front of the camera.
    void Appear(const Frame& frame) {
        all_.clear();
        staged_ = kStaged;
        look_ = 0;
        for (size_t i = 0; i < life::kButterflies.size(); ++i) {
            const Vec3 spot = sky::Ahead(frame, dice_, 0.5f, 2.3f, 3.6f);
            RaycastHit hit;
            Butterfly b = New(spot, sky::Below(spot, 0.5f, 6, &hit) ? hit.point.y : frame.playerPos.y);
            b.fly.at.y = b.target.y = std::clamp(b.fly.at.y, frame.cameraPos.y - 1.2f, frame.cameraPos.y + 0.3f);
            b.look = i;
            b.seen = 1;
            all_.push_back(b);
        }
        const Butterfly& first = all_.front();
        stage_.Shown(static_cast<int>(all_.size()), "butterflies", Distance(first.fly.at, frame.cameraPos), 1.84f * first.size);
    }

    size_t Wanted(const Frame& frame) {
        if (staged_ > 0) return life::kButterflies.size();
        const float season = frame.season == Season::kSummer ? 1.0f : frame.season == Season::kSpring ? 0.8f
                             : frame.season == Season::kAutumn ? 0.3f : 0.0f;
        const sky::State sky = sky::Look();
        if (season <= 0 || !sky.known || sky.sunHeight < 12 || sky.storm > 0.05f || frame.rain != Rain::kNone ||
            frame.wetness > 0.45f || frame.wind > 0.55f || frame.openness < 0.6f || frame.unseen ||
            frame.playerPos.y < sky::kSea + 1)
            return 0;
        life::Treetops(frame.playerPos, 14, kForest, &trees_);
        if (trees_.size() >= kForest) return 0;
        return std::min(static_cast<size_t>(ByTier(frame.tier, 2, 4, 5, 7) * season * amount + 0.5f), kMost);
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
        if (here == wanted_ || comes_ > 0 || all_.size() >= kMost) return;
        comes_ = dice_.In(0.3f, 2);
        const Vec3 spot = sky::Ahead(frame, dice_, 0.9f, 3.5f, 7);
        RaycastHit hit;
        if (!sky::Below(spot, 2.5f, 8, &hit) || life::InWater(hit.point + Vec3{0, 0.1f, 0})) return;
        if (!painter_.Make(kPaint, frame.now)) return;
        all_.push_back(New(hit.point, hit.point.y));
        if (!told_) {
            const float distance = Distance(all_.back().fly.at, frame.cameraPos);
            LOGI("butterflies: the first one %.0f m away: %.0f pixels; at most %zu", distance,
                 life::PixelsWide(1.84f * all_.back().size, distance), wanted_);
        }
        told_ = true;
    }

    void Choose(Butterfly& b, const Frame& frame) {
        b.lands = false;
        b.change = dice_.In(0.35f, 1.3f);
        // Its flowers move on slowly, and it stays with the player for a while.
        b.home = b.home + dice_.Sideways() * 0.4f;
        const Vec3 off{b.home.x - frame.cameraPos.x, 0, b.home.z - frame.cameraPos.z};
        const Vec3 ahead = Normalized({frame.cameraForward.x, 0, frame.cameraForward.z});
        const float distance = Length(off);
        if (distance < kNearest || distance > kFarthest || Dot(off, ahead) < distance * 0.7f) {
            // Out of the picture: the best flowers are always in it.
            const Vec3 back = ahead * 4.2f - off;
            b.home = b.home + back * std::min(1.6f / std::max(Length(back), 0.1f), 1.0f);
        }
        const Vec3 spot = b.home + dice_.Sideways() * dice_.In(0.3f, 1.7f);
        RaycastHit hit;
        if (!sky::Below({spot.x, b.fly.at.y, spot.z}, 1.6f, 6, &hit)) return;
        b.ground = hit.point.y;
        b.target = hit.point + Vec3{0, dice_.In(0.4f, 1.7f), 0};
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
        // Who has been left behind is replaced by one in front.
        const Vec3 from = b.fly.at - frame.cameraPos;
        b.behind = Dot(from, frame.cameraForward) < 0 ? b.behind + dt : 0;
        b.leaves |= Length(from) > kLeave || b.behind > 4;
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
        Vec3 wanted = Normalized(way) * std::min(close ? 2.6f : 1.6f, 0.15f + left * 2.5f);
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

    life::Stage stage_{"butterflies", {"butterflies"}};
    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    std::vector<Butterfly> all_;
    std::vector<life::Treetop> trees_;
    float look_ = 0, comes_ = 0;
    float staged_ = 0;  // seconds they still stay for the autopilot
    size_t wanted_ = 0;
    bool told_ = false;
};
SC_FEATURE(Butterflies);

}  // namespace
}  // namespace sc
