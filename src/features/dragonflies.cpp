// Dragonflies at the water.
//
// On warm, dry days in summer and early autumn they patrol the shores of lakes,
// ponds and rivers: one stands in the air over the water, darts to another spot,
// stands again, and is off when the player comes near.
//
// Pictures only, as the butterflies (life_creatures.h).
#include "life_flight.h"
#include "life_places.h"
#include "life_wings.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("dragonflies");

constexpr float kLeave = 17;  // metres from the player at which one is forgotten
constexpr size_t kMost = 16;
constexpr life::Paint kPaint{.name = "sotf-complete dragonflies", .most = static_cast<int>(kMost) * 20, .thick = 0.3f};

class Dragonflies final : public Feature {
public:
    Dragonflies()
        : Feature({.id = "dragonflies",
                   .section = "particles",
                   .title = {"Dragonflies", "Стрекозы"},
                   .help = {"On warm, dry days dragonflies hover and dart over the water of lakes and rivers",
                            "В тёплые сухие дни над водой озёр и рек висят и носятся стрекозы"},
                   .bindings = &sc_bindings,
                   .needs = {life::WingsReady, life::PlacesReady}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 4, {"How many", "Сколько"}, 0.25f};

    void Tick(const Frame& frame) override {
        painter_.WarmUp(kPaint, frame);
        if (!frame.inOutsideWorld || frame.inCave) return Clear();
        if (frame.gameDt <= 0) return;
        look_ -= frame.gameDt;
        if (look_ <= 0) Look(frame);
        if (wanted_ == 0)
            for (Dragonfly& d : all_) d.leaves = true;
        if (all_.empty()) return painter_.Hide();
        for (Dragonfly& d : all_) Fly(d, frame);
        std::erase_if(all_, [](const Dragonfly& d) { return d.leaves && d.seen <= 0; });
        canvas_.Begin(frame.cameraPos);
        for (const Dragonfly& d : all_)
            life::DrawDragonfly(canvas_, life::Facing(d.fly.at, d.heading, d.fly.bank, d.size), life::kDragonflies[d.look],
                                d.fly.beat, d.seen);
        canvas_.Sort();
        painter_.Show(canvas_);
    }

    void Reset() override {
        Clear();
        painter_.Destroy();
        look_ = 0;
        told_ = false;
    }

private:
    struct Dragonfly {
        life::Flyer fly;
        Vec3 home{}, target{}, heading{0, 0, 1};
        float water = 0, size = 0.07f, change = 0, seen = 0;
        bool leaves = false;
        size_t look = 0;
    };

    // Looks for a spot over water, one at a time: each one found brings a dragonfly.
    void Look(const Frame& frame) {
        const float season = frame.season == Season::kSummer ? 1.0f : frame.season == Season::kWinter ? 0.0f : 0.4f;
        const sky::State sky = sky::Look();
        const bool warm = season > 0 && sky.known && sky.sunHeight > 7 && sky.storm < 0.05f && frame.rain == Rain::kNone &&
                          frame.wind < 0.6f && frame.openness > 0.6f && !frame.unseen;
        wanted_ = warm ? std::min(static_cast<size_t>(std::ceil(ByTier(frame.tier, 2, 3, 4, 5) * season * amount)), kMost) : 0;
        look_ = all_.empty() ? 1.5f : dice_.In(0.8f, 3);
        if (all_.size() >= wanted_) return;
        const Vec3 spot = sky::Ahead(frame, dice_, 1.2f, 3.5f, 12);
        life::Water water;
        if (!life::WaterAt(spot, &water) || std::fabs(water.height - frame.playerPos.y) > 5) return;
        if (!painter_.Make(kPaint, frame.now)) return;
        Dragonfly d;
        d.water = water.height;
        d.home = {spot.x, water.height, spot.z};
        d.fly.at = d.target = d.home + Vec3{0, dice_.In(0.4f, 1.2f), 0};
        d.heading = dice_.Sideways();
        d.size = dice_.In(0.06f, 0.08f);
        d.look = std::min(static_cast<size_t>(dice_.Next() * 4), life::kDragonflies.size() - 1);
        d.change = dice_.In(0.8f, 2.5f);
        all_.push_back(d);
        if (!told_) LOGI("dragonflies: over water at %.1f m, %.0f m away", water.height, Distance(spot, frame.cameraPos));
        told_ = true;
    }

    void Fly(Dragonfly& d, const Frame& frame) {
        const float dt = frame.gameDt;
        d.leaves |= Distance(d.fly.at, frame.cameraPos) > kLeave;
        d.seen = MoveTowards(d.seen, d.leaves ? 0.0f : 1.0f, dt / 0.8f);
        d.fly.beat = std::fmod(d.fly.beat + dt * 190, 6.2831853f);
        const Vec3 off = d.fly.at - frame.cameraPos;
        const bool close = Dot(off, off) < 1.7f * 1.7f;
        d.change -= dt;
        if (d.change <= 0 || (close && d.change < 3)) {
            const Vec3 next = close ? d.fly.at + Normalized({off.x, 0, off.z}) * dice_.In(2.5f, 4.5f)
                                    : d.home + dice_.Sideways() * dice_.In(1, 4.2f);
            life::Water water;
            // It stays over the water, or turns back to where it began.
            const Vec3 over = life::WaterAt(next, &water) ? next : d.home;
            if (close) d.home = Lerp(d.home, over, 0.5f);
            d.target = {over.x, d.water + dice_.In(0.3f, 1.3f), over.z};
            // Stands for a moment, twice in a row it is off again at once. When it flees it is given time.
            d.change = close ? 3.6f : dice_.Next() < 0.3f ? 0.5f : dice_.In(1.2f, 3.6f);
        }
        const Vec3 way = d.target - d.fly.at;
        const float left = Length(way);
        const Vec3 sway{std::sin(d.change * 5), 0.6f * std::sin(d.change * 7), std::cos(d.change * 4)};
        d.fly.Steer(Normalized(way) * std::min(7.5f, left * 5) + sway * 0.06f, 9, dt);
        d.fly.at.y = std::max(d.fly.at.y, d.water + 0.12f);
        if (left > 0.4f) d.heading = Normalized(d.heading + Normalized({way.x, 0, way.z}) * std::min(dt * 14, 1.0f));
    }

    void Clear() {
        all_.clear();
        painter_.Hide();
        wanted_ = 0;
    }

    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    std::vector<Dragonfly> all_;
    float look_ = 0;
    size_t wanted_ = 0;
    bool told_ = false;
};
SC_FEATURE(Dragonflies);

}  // namespace
}  // namespace sc
