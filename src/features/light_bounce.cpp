// Light that comes back from the ground and the walls.
//
// In the game a surface is lit by a lamp or it is not: under a lamp hang a black
// ceiling and black corners, and a beam of sun through a window leaves the room
// around it as grey as before. The pipeline has a method for the light between
// the surfaces, but the game was built without its shaders.
//
// What the game does have is UPGEN Lighting: a pass over the finished picture
// that adds soft lights without shadows, up to 96 of them for a fraction of a
// millisecond. It is switched on in every look of the game and used only for the
// flashlight and in some bunkers. This feature puts lights of its own into it:
//  - under each fire, torch and lamp near the player, where its light meets the
//    ground, so that the ceiling, the walls and the undersides of things get some;
//  - where the beam of the flashlight ends, and in front of a lighter or torch;
//  - in a house by day, where the sun falls in.
//
// Those lights are added after the exposure: their strength is a brightness on
// the screen. The game makes up for that by hand, with a factor of 1 by day and 5
// at night, so that factor is divided out here, and what a lamp gives back
// depends on how bright the lamp itself is in the picture at that hour.
//
// Without a lamp there is nothing to give back, so a night without one is exactly
// as dark as before.
#include <algorithm>
#include <cmath>
#include <vector>

#include "feature.h"
#include "hdrp.h"
#include "light_look.h"
#include "look_lamps.h"

namespace sc {
namespace {

SC_BINDINGS("light_bounce");
SC_CLASS(FastLight, "", "UL_FastLight");
SC_FIELD(FastTemperature, FastLight, "System.Single colorTemperature", float);
SC_FIELD(FastColor, FastLight, "UnityEngine.Color color", Color);
SC_FIELD(FastIntensity, FastLight, "System.Single intensity", float);
SC_FIELD(FastRange, FastLight, "System.Single range", float);
SC_FIELD(FastSoftEnd, FastLight, "System.Single softCullingDistance", float);
SC_FIELD(FastHardEnd, FastLight, "System.Single hardCullingDistance", float);
SC_CLASS(Upgen, "", "UPGEN_Lighting");
SC_FIELD(UpgenIntensity, Upgen, "UnityEngine.Rendering.ClampedFloatParameter intensity", Obj*);

constexpr float kNeutral = 6570;        // the colour temperature that changes nothing
constexpr float kUnit = 0.025f;         // UL_FastLight: brightness = sqrt(intensity) * this
constexpr float kGivesBack = 0.32f;     // of a lamp as bright as it gets, on the screen
constexpr float kSunGivesBack = 0.24f;  // of a patch of sun in a house
constexpr float kReach = 24;            // lamps farther than this from the camera do not count
constexpr float kOff = 0.3f;            // metres between a light and the surface it stands for
constexpr float kAsOne = 1.4f;          // lamps closer together than this count as one

int32_t Solid() {
    static const int32_t mask = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
    return mask;
}

// Wood and earth: more red than blue comes back.
Color OffTheGround(Color c) {
    return {c.r, c.g * 0.91f, c.b * 0.8f, 1};
}

// One light of the game's own kind.
class Glow {
public:
    explicit operator bool() const { return static_cast<bool>(object_); }
    bool Create() {
        Obj* object = object_.Create("sotf-complete bounce");
        Obj* light = object ? unity::AddComponent(object, FastLight) : nullptr;
        if (!light) {
            object_.Destroy();
            return false;
        }
        light_.Set(light);
        FastTemperature.Set(light, kNeutral);
        FastIntensity.Set(light, 0);
        FastSoftEnd.Set(light, 200);
        FastHardEnd.Set(light, 201);
        shown_ = 0;
        return true;
    }
    // brightness: on the screen, for a white surface close to it. factor: what
    // the game's volume multiplies it with.
    void Set(Vec3 at, float range, Color linear, float brightness, float factor) {
        Obj* light = light_.Get();
        Obj* transform = object_.Transform();
        if (!unity::Alive(light) || !transform) return;
        if (SqrDistance(at, at_) > 1e-5f || shown_ == 0) unity::SetPosition(transform, at_ = at);
        const float root = brightness / (kUnit * std::max(factor, 0.05f));
        FastIntensity.Set(light, root * root);
        FastRange.Set(light, range);
        const auto gamma = [](float v) { return std::pow(std::max(v, 0.0f), 1 / 2.2f); };
        FastColor.Set(light, Color{gamma(linear.r), gamma(linear.g), gamma(linear.b), 1});
        shown_ = brightness;
    }
    void Destroy() {
        object_.Destroy();
        light_.Reset();
        shown_ = 0;
    }

private:
    unity::OwnObject object_;
    ManagedRef light_;
    Vec3 at_{};
    float shown_ = 0;
};

// Where the sun falls into the room the player is in. One look per frame in
// another direction; what is found is looked at again and again until the sun has
// left it.
class SunInTheHouse {
public:
    void Tick(const Frame& frame, float strength, size_t most, float factor) {
        const bool indoors = frame.inOutsideWorld && !frame.inCave && !frame.night &&
                             (frame.room >= Room::kCeiling || (frame.room != Room::kNone && frame.openness < 0.6f));
        if (frame.now >= sunAt_) {
            sunAt_ = frame.now + 1;
            Obj* sun = indoors ? hdrp::SunLight() : nullptr;
            if (sun) toSun_ = Forward(unity::Rotation(unity::TransformOf(sun))) * -1.0f;
        }
        // Low sun is weaker; from under the horizon and through rain there is none.
        const float clear = SmoothStep(InverseLerp(0.05f, 0.25f, toSun_.y)) * (frame.rain == Rain::kNone ? 1 : 0.25f);
        const bool look = indoors && strength > 0 && clear > 0;
        if (look) {
            Search(frame);
            if (!patches_.empty()) CheckOne(frame);
            for (Patch& p : patches_) p.arrives = clear * SmoothStep(Dot(p.normal, toSun_) * 1.6f);
        }
        size_t rank = 0;
        for (size_t i = 0; i < patches_.size();) {
            Patch& p = patches_[i];
            const bool stays = look && p.sunny && rank < most;
            if (stays) ++rank;
            p.shown = MoveTowards(p.shown, stays ? 1.0f : 0.0f, frame.dt / 1.2f);
            if ((!stays && p.shown <= 0) || (!p.glow && !p.glow.Create())) {
                p.glow.Destroy();
                patches_.erase(patches_.begin() + static_cast<ptrdiff_t>(i));
                continue;
            }
            p.glow.Set(p.at + p.normal * kOff, 5.5f, OffTheGround({1, 0.9f, 0.74f, 1}),
                       kSunGivesBack * strength * p.arrives * p.shown, factor);
            ++i;
        }
    }
    size_t Count() const { return patches_.size(); }
    void Reset() {
        for (Patch& p : patches_) p.glow.Destroy();
        patches_.clear();
        sunAt_ = 0;
    }

private:
    struct Patch {
        Glow glow;
        Vec3 at{}, normal{};
        bool sunny = true;
        float arrives = 0;  // of the sun; keeps its value while the light fades out
        float shown = 0;
    };
    static constexpr float kSight = 14, kOneSpot = 1.3f;
    static constexpr int kDirections = 128;
    static constexpr size_t kRemembered = 8;

    bool Sunny(Vec3 at, Vec3 normal) const {
        return Dot(normal, toSun_) > 0.08f && !unity::Raycast(at + normal * 0.05f, toSun_, 70, Solid());
    }
    void Search(const Frame& frame) {
        // Points spread evenly over a sphere, in an order that jumps about.
        next_ = (next_ + 37) % kDirections;
        const float y = 1 - (static_cast<float>(next_) + 0.5f) * (2.0f / kDirections);
        const float around = static_cast<float>(next_) * 2.39996f, wide = std::sqrt(1 - y * y);
        RaycastHit hit;
        const Vec3 head = frame.playerPos + Vec3{0, 1.6f, 0};
        if (!unity::Raycast(head, {wide * std::cos(around), y, wide * std::sin(around)}, kSight, Solid(), &hit)) return;
        if (!Sunny(hit.point, hit.normal)) return;
        for (Patch& p : patches_)
            if (SqrDistance(p.at, hit.point) < kOneSpot * kOneSpot) {
                p.sunny = true;
                return;
            }
        if (patches_.size() >= kRemembered) return;
        Patch p;
        p.at = hit.point;
        p.normal = hit.normal;
        patches_.push_back(std::move(p));
    }
    void CheckOne(const Frame& frame) {
        Patch& p = patches_[check_++ % patches_.size()];
        p.sunny = SqrDistance(p.at, frame.playerPos) < (kSight + 2) * (kSight + 2) && Sunny(p.at, p.normal);
    }

    std::vector<Patch> patches_;
    Vec3 toSun_{0, -1, 0};
    double sunAt_ = 0;
    int next_ = 0;
    size_t check_ = 0;
};

class LightBounce final : public Feature {
public:
    LightBounce()
        : Feature({.id = "light_bounce",
                   .section = "light",
                   .from = Tier::kHigh,
                   .title = {"Light that bounces", "Отражённый свет"},
                   .help = {"Fires, lamps, the flashlight and the sun in a doorway light up what is around the place they "
                            "shine on: ceilings, walls and corners. Without a lamp a night stays as dark as it is.",
                            "Костры, лампы, фонарик и солнце в дверях освещают всё вокруг места, на которое светят: "
                            "потолок, стены, углы. Без лампы ночь остаётся такой же тёмной."},
                   .bindings = &sc_bindings,
                   .needs = {hdrp::Ready, light::LookReady, look::LampsReady}}) {}

    Option<float> strength{this, "strength", 1, 0.2f, 2.5f, {"Strength", "Сила"}, 0.1f};
    Option<bool> sun{this, "sun_indoors", true, {"The sun lights up a room", "Солнце освещает комнату"}};
    Option<bool> hand{this, "in_hand", true,
                      {"Flashlight, lighter and torch, too", "Фонарик, зажигалка и факел тоже"}};

    void Tick(const Frame& frame) override {
        if (frame.now >= askAt_) {
            askAt_ = frame.now + 1;
            look_.Update(frame.now);
            factor_ = look_.Below(90, Upgen, UpgenIntensity, 0.0f);
            exposureHere_ = look::ExposureHere(frame);
            if (exposure_ < 0) exposure_ = exposureHere_;
            if (factor_ <= 0 && !toldNone_) {
                toldNone_ = true;
                LOGW("light_bounce: the game's own bounce lighting is off here, so nothing will be seen of this");
            }
        }
        if (factor_ <= 0) {
            Clear();
            return;
        }
        exposure_ = Glide(exposure_, exposureHere_, 2, frame.dt);
        lamps_.Step(frame, kReach);
        if (frame.now >= chooseAt_) {
            chooseAt_ = frame.now + 0.4;
            Choose(ByTier<size_t>(frame.tier, 3, 4, 6, 10));
        }
        if (!spots_.empty()) Probe(frame);
        for (size_t i = 0; i < spots_.size();) {
            if (Show(spots_[i], frame)) {
                ++i;
                continue;
            }
            spots_[i].glow.Destroy();
            spots_.erase(spots_.begin() + static_cast<ptrdiff_t>(i));
        }
        sunny_.Tick(frame, sun ? strength : 0.0f, ByTier<size_t>(frame.tier, 2, 3, 4, 6), factor_);
        if (!toldSun_ && sunny_.Count() > 0) {
            toldSun_ = true;
            LOGI("light_bounce: the sun falls into the room and lights it");
        }
    }

    void Reset() override {
        Clear();
        lamps_.Reset();
        look_.Reset();
        askAt_ = chooseAt_ = 0;
        factor_ = 0;
        exposure_ = -1;
    }

private:
    // The place that gives back the light of one lamp.
    struct Spot {
        int32_t lamp = 0;
        Glow glow;
        bool wanted = true, held = false;
        bool hits = false, placed = false;
        float shown = 0;     // 0..1
        Vec3 target{}, at{};
        float way = 0;       // metres from the lamp to the surface
        // of the lamp when it was last seen
        float candela = 0, range = 0;
        bool beam = false;
        Color color{1, 1, 1, 1};
    };

    void Clear() {
        for (Spot& s : spots_) s.glow.Destroy();
        spots_.clear();
        sunny_.Reset();
    }

    look::Lamp* LampOf(const Spot& s) {
        for (look::Lamp& l : lamps_.All())
            if (l.id == s.lamp) return &l;
        return nullptr;
    }

    // The nearest ones; a chandelier of nine lamps counts as one or two.
    void Choose(size_t most) {
        for (Spot& s : spots_) s.wanted = false;
        std::vector<Vec3> taken;
        for (look::Lamp& l : lamps_.All()) {
            if (taken.size() >= most) break;
            const bool held = l.kind == look::LampKind::kInHand;
            if (!l.on || (held && !hand)) continue;
            if (!held && std::any_of(taken.begin(), taken.end(), [&](Vec3 t) { return Distance(t, l.at) < kAsOne; })) continue;
            if (!held) taken.push_back(l.at);
            auto s = std::find_if(spots_.begin(), spots_.end(), [&](const Spot& k) { return k.lamp == l.id; });
            if (s == spots_.end()) {
                spots_.emplace_back().lamp = l.id;
                s = spots_.end() - 1;
            }
            s->wanted = true;
            s->held = held;
        }
    }

    // Where its light meets something. A lamp stands still, so one of them per
    // frame is enough; what is in the hand moves with the player.
    void Probe(const Frame& frame) {
        for (Spot& s : spots_)
            if (s.held || !s.placed) Probe(s, frame);
        Spot& turn = spots_[turn_++ % spots_.size()];
        if (!turn.held) Probe(turn, frame);
    }
    void Probe(Spot& s, const Frame& frame) {
        const look::Lamp* l = LampOf(s);
        if (!l || !l->on) return;
        RaycastHit hit;
        Vec3 way{0, -1, 0};
        float reach = 6;
        if (l->spot) {
            way = Forward(unity::Rotation(l->transform.Get()));
            reach = std::min(l->range, 22.0f);
        } else if (s.held) {
            // Not where the camera looks: in the free camera the player stays behind.
            way = Normalized(Rotate(unity::Rotation(frame.player), {0, -0.35f, 1}));
            reach = 3.5f;
        }
        bool met = unity::Raycast(l->at + way * 0.15f, way, reach, Solid(), &hit);
        if (!met && s.held && !l->spot) met = unity::Raycast(l->at, way = {0, -1, 0}, 3, Solid(), &hit);
        s.beam = l->spot;
        if (met) {
            s.way = hit.distance;
            s.target = hit.point + (l->spot ? way * -kOff : hit.normal * kOff);
        } else if (!l->spot && !s.held) {
            // High in the air, or on ground without a collider: the light around itself.
            met = true;
            s.way = 1;
            s.target = l->at;
        }
        s.hits = met;
        if (met && !s.placed) {
            s.placed = true;
            s.at = s.target;
        }
    }

    // false when it is over.
    bool Show(Spot& s, const Frame& frame) {
        if (const look::Lamp* l = LampOf(s); l && l->on) {
            s.candela = l->candela;
            s.range = l->range;
            s.color = l->color;
        } else {
            s.wanted = false;
        }
        const bool on = s.wanted && s.hits;
        s.shown = MoveTowards(s.shown, on ? 1.0f : 0.0f, frame.dt / (s.held ? 0.25f : 0.8f));
        if (s.shown <= 0) {
            // A beam into the empty air may meet something again at any moment.
            if (s.glow) s.glow.Destroy();
            return s.wanted;
        }
        if (!s.glow) {
            if (!s.glow.Create()) return false;
            if (!told_) {
                told_ = true;
                LOGI("light_bounce: the first %s gives light back, %.0f cd seen at EV %.1f, the game's factor is %.1f",
                     s.beam ? "beam" : "lamp", s.candela, exposure_, factor_);
            }
        }
        s.at = s.held ? Lerp(s.at, s.target, 1 - std::exp(-14 * frame.dt)) : s.target;
        // What arrives there: a beam thins out with the square of the way.
        const float arrives = s.beam ? s.candela / std::max(s.way * s.way, 1.0f) : s.candela;
        const float high = s.beam ? 1 : 1 / (1 + 0.12f * s.way * s.way);
        const float range = s.beam   ? std::clamp(2.5f + 0.6f * s.way, 3.0f, 9.0f)
                            : s.held ? 5.0f
                                     : std::clamp(s.range * 0.9f, 4.0f, 10.0f);
        s.glow.Set(s.at, range, OffTheGround(s.color),
                   kGivesBack * strength * look::OnScreen(arrives, exposure_) * high * s.shown, factor_);
        return true;
    }

    look::Lamps lamps_;
    light::GameLook look_;
    std::vector<Spot> spots_;
    SunInTheHouse sunny_;
    float factor_ = 0, exposure_ = -1, exposureHere_ = -1;
    size_t turn_ = 0;
    double askAt_ = 0, chooseAt_ = 0;
    bool told_ = false, toldNone_ = false, toldSun_ = false;
};
SC_FEATURE(LightBounce);

}  // namespace
}  // namespace sc
