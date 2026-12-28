// Moths around a lamp.
//
// In a mild, dry night a few of them circle around the nearest lamps and fires:
// each flies towards one spot near the light after the other, in short turns, and
// flutters. They are moved here and drawn as particles, lit by the lamp like
// anything else. They come one by one after dusk and leave when the light goes
// out, when it rains or when it gets cold.
//
// Any light of the world that stands still will do. One that moves is in
// somebody's hand.
#include "life_fx.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("moths");
SC_CLASS(Light, "UnityEngine", "Light");
SC_METHOD(LightIntensity, Light, "System.Single get_intensity()", float(Obj*));
SC_METHOD(LightRange, Light, "System.Single get_range()", float(Obj*));
SC_METHOD(LightType, Light, "UnityEngine.LightType get_type()", int32_t(Obj*));
SC_ENUM(kPoint, "UnityEngine.LightType.Point", 2);
SC_ENUM(kSpot, "UnityEngine.LightType.Spot", 0);
SC_CLASS(FireParticle, "Rendering", "FireParticle");
SC_FIELD(Fires, FireParticle, "static System.Collections.Generic.List<Rendering.FireParticle> FireParticles", Obj*);

constexpr float kNear = 13;        // metres in which a moth can be seen
constexpr float kScanEvery = 3;    // seconds
constexpr float kApart = 1.5f;     // lights closer together are one lamp
constexpr int kMostLights = 2;

const life::Recipe kWings{.look = {.name = "sotf-complete moths", .maxParticles = 24, .rate = 0},
                          .shape = life::Shape::kMoth,
                          .tint = {1.35f, 1.3f, 1.2f, 1},
                          .nearFrom = 0.15f,
                          .nearTo = 0.4f,
                          .largest = 0.12f};

class Moths final : public Feature {
public:
    Moths()
        : Feature({.id = "moths",
                   .section = "particles",
                   .title = {"Moths around lamps", "Мотыльки у ламп"},
                   .help = {"In mild, dry nights moths circle around lamps and fires near you",
                            "В тёплые сухие ночи у ламп и костров рядом с вами кружат мотыльки"},
                   .bindings = &sc_bindings,
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 3, {"How many moths", "Сколько мотыльков"}, 0.25f};

    void Tick(const Frame& frame) override {
        wings_.WarmUp(kWings, frame);
        const bool flies = frame.night && frame.inOutsideWorld && !frame.inCave && !frame.underwater && !frame.inInventory &&
                           frame.season != Season::kWinter && frame.rain == Rain::kNone && frame.wind < 0.65f;
        if (flies) Look(frame);
        else lamps_.clear();
        if (moths_.empty() && lamps_.empty()) return;
        if (frame.gameDt <= 0 || !wings_.Make(kWings, frame.now)) return;
        Come(frame);
        for (Moth& moth : moths_) Fly(moth, frame.gameDt);
        std::erase_if(moths_, [](const Moth& m) { return m.leaves && m.seen <= 0; });
        shown_.clear();
        for (const Moth& m : moths_) {
            // Wings up: half as wide.
            const float beat = 0.62f + 0.38f * std::fabs(std::sin(m.beat));
            shown_.push_back({.position = m.at,
                              .velocity = {},
                              .size = m.size * beat,
                              .lifetime = 1,
                              .rotation = m.turn,
                              .color = {m.shade, m.shade * 0.93f, m.shade * 0.82f, m.seen}});
        }
        wings_.Show(shown_);
    }

    void Reset() override {
        wings_.Destroy();
        lamps_.clear();
        moths_.clear();
        still_.clear();
        shown_.clear();
        lights_.Restart();
        comes_ = 0;
        told_ = false;
    }

private:
    struct Lamp {
        ManagedRef light;
        int32_t id = 0;
        Vec3 at{};
        bool fire = false;
    };
    struct Moth {
        int32_t lamp = 0;
        Vec3 center{}, at{}, velocity{}, target{};
        float inner = 0, outer = 0;  // metres around the light
        float size = 0, shade = 1, beat = 0, turn = 0, change = 0, seen = 0;
        bool leaves = false;
    };
    struct Still {
        int32_t id;
        Vec3 at;
        double seen;
    };

    void Look(const Frame& frame) {
        std::erase_if(lamps_, [&](const Lamp& lamp) {
            Obj* light = lamp.light.Get();
            return !unity::Alive(light) || !unity::IsActive(light) || !unity::Enabled(light) || LightIntensity(light) <= 0 ||
                   SqrDistance(unity::Position(unity::TransformOf(light)), lamp.at) > 0.25f ||
                   SqrDistance(lamp.at, frame.cameraPos) > kNear * kNear * 1.5f;
        });
        lights_.Step(frame.now, 6, [&](Obj* light) { Consider(light, frame); });
    }

    void Consider(Obj* light, const Frame& frame) {
        const Vec3 at = unity::Position(unity::TransformOf(light));
        if (SqrDistance(at, frame.cameraPos) > kNear * kNear) return;
        const int32_t id = unity::InstanceId(light);
        for (const Lamp& lamp : lamps_)
            if (lamp.id == id || SqrDistance(lamp.at, at) < kApart * kApart) return;
        const int32_t type = LightType(light);
        if ((type != kPoint && type != kSpot) || !unity::Enabled(light) || LightIntensity(light) <= 0 || LightRange(light) < 1.5f)
            return;
        // The same place twice, some seconds apart: it is in nobody's hand.
        for (Still& s : still_)
            if (s.id == id) {
                const bool stands = SqrDistance(s.at, at) < 0.0025f;
                if (stands && frame.now - s.seen < kScanEvery * 0.8) return;
                s.at = at;
                s.seen = frame.now;
                if (!stands || lamps_.size() >= Most(frame) || BelongsToAPlayer(light, frame)) return;
                Lamp lamp;
                lamp.light.Set(light);
                lamp.id = id;
                lamp.at = at;
                for (Obj* burning : unity::ListItems(Fires.Get()))
                    if (unity::Alive(burning))
                        lamp.fire |= SqrDistance(unity::Position(unity::TransformOf(burning)), at) < 1.5f;
                lamps_.push_back(std::move(lamp));
                return;
            }
        if (still_.size() > 60) still_.clear();
        still_.push_back({id, at, frame.now});
    }

    static size_t Most(const Frame& frame) { return ByTier<size_t>(frame.tier, 1, kMostLights, kMostLights, kMostLights); }

    // The player's own lamp, also while they stand still; and the light the mod gives their eyes.
    static bool BelongsToAPlayer(Obj* light, const Frame& frame) {
        for (Obj* t = unity::TransformOf(light); t; t = unity::Parent(t))
            if (t == frame.player || t == frame.cameraTransform) return true;
        return unity::Name(unity::GameObjectOf(light)).starts_with("sotf-complete");
    }

    void Come(const Frame& frame) {
        for (Moth& m : moths_)
            m.leaves = std::none_of(lamps_.begin(), lamps_.end(), [&](const Lamp& lamp) { return lamp.id == m.lamp; });
        if (frame.now < comes_) return;
        comes_ = frame.now + dice_.In(0.6f, 2.5f);
        const float share = frame.season == Season::kAutumn ? 0.5f : 1.0f;
        const auto each = static_cast<int>(ByTier(frame.tier, 3, 5, 7, 9) * share * amount + 0.5f);
        for (const Lamp& lamp : lamps_) {
            const auto here = std::count_if(moths_.begin(), moths_.end(), [&](const Moth& m) { return m.lamp == lamp.id; });
            if (here >= each || static_cast<int32_t>(moths_.size()) >= kWings.look.maxParticles) continue;
            Moth m;
            m.lamp = lamp.id;
            // Over a fire they keep to where it does not burn them.
            m.center = lamp.at + Vec3{0, lamp.fire ? 1.1f : 0.0f, 0};
            m.inner = lamp.fire ? 0.45f : 0.12f;
            m.outer = lamp.fire ? 1.5f : 0.85f;
            m.at = m.center + dice_.Sideways() * (m.outer + 0.8f) + Vec3{0, dice_.In(0, 0.7f), 0};
            m.target = m.center;
            m.size = dice_.In(0.035f, 0.065f);
            m.shade = dice_.In(0.6f, 1.0f);
            moths_.push_back(m);
            if (!told_) LOGI("moths: around a %s %.0f m away", lamp.fire ? "fire" : "lamp", Distance(lamp.at, frame.cameraPos));
            told_ = true;
            return;
        }
    }

    void Fly(Moth& m, float dt) {
        m.seen = MoveTowards(m.seen, m.leaves ? 0.0f : 1.0f, dt / (m.leaves ? 1.2f : 0.7f));
        m.change -= dt;
        if (m.change <= 0) {
            m.change = dice_.In(0.12f, 0.5f);
            const float r = dice_.In(m.inner, m.leaves ? m.outer * 3 : m.outer);
            const Vec3 side = dice_.Sideways();
            const float up = dice_.Around(1);
            m.target = m.center + (side * std::sqrt(1 - up * up) + Vec3{0, up, 0}) * r;
        }
        const Vec3 wanted = Normalized(m.target - m.at) * 1.9f;
        m.velocity = m.velocity + (wanted - m.velocity) * std::min(dt * 6.5f, 1.0f);
        m.at = m.at + m.velocity * dt;
        m.beat += dt * 38;
        // The way it flies, as seen from anywhere near: enough for something this small.
        m.turn += std::clamp(std::atan2(m.velocity.x, m.velocity.y) - m.turn, -9 * dt, 9 * dt);
    }

    life::Emitter wings_;
    life::Dice dice_;
    unity::Scan lights_{Light, kScanEvery};
    std::vector<Lamp> lamps_;
    std::vector<Moth> moths_;
    std::vector<Still> still_;  // lights near the player, and where they were
    std::vector<life::Particle> shown_;
    double comes_ = 0;
    bool told_ = false;
};
SC_FEATURE(Moths);

}  // namespace
}  // namespace sc
