// Light that comes back from the ground and the walls.
//
// In the game a surface is lit by a lamp or it is not: a fire makes a bright spot
// on the ground with black trunks behind it, a lamp under a ceiling leaves the
// ceiling black, and a beam of sun through a window leaves the room around it as
// grey as before. The pipeline has a method for the light between the surfaces, but
// the game was built without its shaders.
//
// So the mod puts lights where such light would come from (look_glow.h):
//  - around a fire in the open three balls of light at 2.2 m. The light of the game
//    stands low in the flames and only grazes the ground; from above, the ground and
//    the trunks 3 to 6 m away get two to three times as much light. It ends 12 m
//    from the fire.
//    Three, because one of them over the flames would stand in the smoke, and the
//    smoke of the game takes light: a bright ball would hang over every fire;
//  - in a room the surface that gets most of the light: the floor under a lamp, the
//    ceiling over a fire. It shines from one side only, into the room, so nothing
//    goes through its walls;
//  - where the beam of the flashlight ends, and in front of a lighter or torch;
//  - in a house by day, where the sun falls in.
//
// Without a lamp there is nothing to give back, so a night without one is exactly
// as dark as before. By day in the open no lamp counts.
//
// The first version used UPGEN Lighting, a pass of the game over the finished
// picture. It was hardly seen: that pass multiplies with the colour of the ground
// and knows nothing of the exposure, and the game turns it down in caves.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "feature.h"
#include "hdrp.h"
#include "life_places.h"
#include "light_look.h"
#include "look_glow.h"
#include "look_lamps.h"
#include "look_space.h"
#include "sky_fx.h"

namespace sc {
namespace {

using look::Glow;

constexpr float kReach = 24;         // lamps farther than this from the camera do not count
constexpr float kAsOne = 1.4f;       // lamps closer together than this count as one
constexpr float kOff = 0.06f;        // metres between a sheet of light and the surface it stands for

constexpr float kOverFire = 1.2f;    // candela of the balls for each candela of the fire
constexpr float kBallHeight = 2.2f;
constexpr float kBallsApart = 1.5f;  // metres from the fire
constexpr float kBallsEnd = 11;      // metres from each of them
constexpr float kRoom = 6;           // lumen of a floor or ceiling per candela of its lamp, but per square metre
constexpr float kBrightest = 2.4f;   // not more than this part of the lux there: it stands for the walls, too
// A fire lights the floor and leaves the rest of the room black: here the ceiling
// has to do more than a floor under a bulb.
constexpr float kFireInRoom = 2.5f;
// The eyes of the game follow the average of the picture, so light in the dark
// corners of a room darkens all the rest, and nothing is gained. These are the
// steps they take for it (measured in a cabin of the game): the player's room is
// brighter by so much, and what is lit by the lamp alone looks as it did before.
constexpr float kEyesFire = 0.75f, kEyesLamp = 0.3f;
constexpr float kSameRoom = 6;       // metres from the player to the lamp
constexpr float kDoorsClosed = 0.2f, kDoorsOpen = 0.4f;  // openness: from all of the steps to none
constexpr float kLongestRoom = 12;   // metres; whoever sees farther looks out of the house
// The light of a lamp that stands far away comes and goes over this part of the
// distance from which on it counts, so nobody walks into it as into a wall.
constexpr float kFadesFrom = 0.7f;
constexpr float kKeepsPlace = 2;     // metres by which another lamp has to be nearer
constexpr float kBeam = 0.4f;        // the same for the end of a beam
constexpr float kInHand = 0.9f;      // and in front of a lighter or torch
constexpr float kSun = 0.35f;        // what a floor gives back of the sun

constexpr float kPatch = 1.2f;       // metres: the side of a patch of sun
constexpr float kMostSun = 120000;   // lux; more is a mistake

// Wood and earth: more red than blue comes back. And a fire is so orange that all
// it lights would be of one colour, so a little white goes in.
Color OffTheGround(Color c) {
    c = Lerp(c, {1, 0.75f, 0.5f, 1}, 0.2f);
    return {c.r, c.g * 0.94f, c.b * 0.85f, 1};
}

// How much of the sun is left behind the trees between it and a place, 0..1.
// Leaves cast shadows but stop no ray.
float ThroughTrees(Vec3 at, Vec3 toSun, const std::vector<life::Treetop>& trees) {
    const float level = std::sqrt(toSun.x * toSun.x + toSun.z * toSun.z);
    if (level < 0.05f) return 1;
    const Vec3 way{toSun.x / level, 0, toSun.z / level};
    float left = 1;
    for (const life::Treetop& t : trees) {
        const Vec3 to = t.at - at;
        const float along = Dot(to, way), beside = std::fabs(to.x * way.z - to.z * way.x);
        const float crown = std::max(0.16f * t.height, 2.0f);
        if (along < -crown || beside > crown) continue;
        if (std::max(along, 0.0f) * toSun.y / level < to.y) left *= 0.5f;
    }
    return std::max(left, 0.1f);
}

// Where the sun falls into the room the player is in. One look per frame in
// another direction; what is found is looked at again and again until the sun has
// left it.
class SunInTheHouse {
public:
    void Tick(const Frame& frame, float strength, size_t most) {
        const bool indoors = frame.inOutsideWorld && !frame.inCave && !frame.night &&
                             (frame.room >= Room::kCeiling || (frame.room != Room::kNone && frame.openness < 0.6f));
        if (frame.now >= sunAt_) {
            sunAt_ = frame.now + 1;
            LookAtTheSky(frame, indoors);
        }
        const bool look = indoors && strength > 0 && clear_ > 0;
        if (look) {
            Search(frame);
            if (!patches_.empty()) CheckOne(frame);
            for (Patch& p : patches_) p.arrives = clear_ * std::max(Dot(p.normal, toSun_), 0.0f);
        }
        size_t rank = 0;
        for (size_t i = 0; i < patches_.size();) {
            Patch& p = patches_[i];
            const bool stays = look && p.sunny && rank < most;
            if (stays) ++rank;
            p.shown = MoveTowards(p.shown, stays ? 1.0f : 0.0f, frame.dt / 1.2f);
            if ((!stays && p.shown <= 0) || (!p.glow && !p.glow.Create(Glow::Shape::kSheet, false))) {
                p.glow.Destroy();
                patches_.erase(patches_.begin() + static_cast<ptrdiff_t>(i));
                continue;
            }
            p.glow.Sheet(p.at + p.normal * kOff, p.normal, kPatch, 7, OffTheGround({1, 0.9f, 0.74f, 1}),
                         kSun * strength * p.arrives * p.shown * kPatch * kPatch);
            ++i;
        }
    }
    size_t Count() const { return patches_.size(); }
    float Lux() const { return clear_; }
    void Reset() {
        for (Patch& p : patches_) p.glow.Destroy();
        patches_.clear();
        sunAt_ = treesAt_ = 0;
        clear_ = 0;
        next_ = 0, check_ = 0;
    }

private:
    struct Patch {
        Glow glow;
        Vec3 at{}, normal{};
        bool sunny = true;
        float arrives = 0;  // lux of the sun; keeps its value while the light fades out
        float shown = 0;
    };
    static constexpr float kSight = 14, kOneSpot = 1.3f;
    static constexpr int kDirections = 128;
    static constexpr size_t kRemembered = 8;

    void LookAtTheSky(const Frame& frame, bool indoors) {
        clear_ = 0;
        Obj* sun = indoors ? hdrp::SunLight() : nullptr;
        if (!sun) return;
        toSun_ = Forward(unity::Rotation(unity::TransformOf(sun))) * -1.0f;
        // Low sun is weaker; from under the horizon there is none, and none through
        // the clouds of a storm.
        const float storm = sky::Look().storm;
        clear_ = SmoothStep(InverseLerp(0.05f, 0.25f, toSun_.y)) * (1 - SmoothStep(InverseLerp(0.02f, 0.35f, storm))) *
                 (frame.rain == Rain::kNone ? 1 : 0.25f) * std::clamp(hdrp::Intensity(sun), 0.0f, kMostSun);
        if (clear_ <= 0) return;
        if (frame.now >= treesAt_) {
            treesAt_ = frame.now + 4;
            life::Treetops(frame.playerPos, 16, 40, &trees_);
        }
        clear_ *= ThroughTrees(frame.playerPos + Vec3{0, 1, 0}, toSun_, trees_);
    }

    bool Sunny(Vec3 at, Vec3 normal) const {
        return Dot(normal, toSun_) > 0.08f && !unity::Raycast(at + normal * 0.05f, toSun_, 70, look::SolidMask());
    }
    void Search(const Frame& frame) {
        // Points spread evenly over a sphere, in an order that jumps about.
        next_ = (next_ + 37) % kDirections;
        const float y = 1 - (static_cast<float>(next_) + 0.5f) * (2.0f / kDirections);
        const float around = static_cast<float>(next_) * 2.39996f, wide = std::sqrt(1 - y * y);
        RaycastHit hit;
        const Vec3 head = frame.playerPos + Vec3{0, 1.6f, 0};
        const Vec3 way{wide * std::cos(around), y, wide * std::sin(around)};
        if (!unity::Raycast(head, way, kSight, look::SolidMask(), &hit)) return;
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
    std::vector<life::Treetop> trees_;
    Vec3 toSun_{0, -1, 0};
    float clear_ = 0;  // lux of the sun that come through sky and trees
    double sunAt_ = 0, treesAt_ = 0;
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
                   .help = {"A fire lights the trunks and the ground around it, a room with a lamp is bright up to the "
                            "ceiling, and flashlight and sun light up what is around the place they shine on. Without a "
                            "lamp a night stays as dark as it is.",
                            "Костёр освещает стволы и землю вокруг, комната с лампой светла до потолка, а фонарик и "
                            "солнце освещают всё вокруг места, на которое светят. Без лампы ночь остаётся такой же "
                            "тёмной."},
                   .needs = {hdrp::Ready, light::LookReady, look::LampsReady, look::GlowReady, life::PlacesReady}}) {}

    Option<float> strength{this, "strength", 1, 0.2f, 2.5f, {"Strength", "Сила"}, 0.1f};
    Option<bool> sun{this, "sun_indoors", true, {"The sun lights up a room", "Солнце освещает комнату"}};
    Option<bool> hand{this, "in_hand", true,
                      {"Flashlight, lighter and torch, too", "Фонарик, зажигалка и факел тоже"}};

    void Tick(const Frame& frame) override {
        lamps_.Step(frame, kReach);
        if (frame.now >= chooseAt_) {
            chooseAt_ = frame.now + 0.4;
            // By day in the open the brightest fire is nothing.
            const bool dark = frame.night || frame.inCave || !frame.inOutsideWorld || frame.openness < 0.6f ||
                              light::LightElevation() < 5;
            Choose(dark ? ByTier<size_t>(frame.tier, 3, 4, 6, 10) : 0);
        }
        Probe(frame);
        // Behind closed walls nothing is seen of the light of a fire outside, but a
        // ball of light without shadows would shine in.
        const bool inHouse = frame.inOutsideWorld && !frame.inCave && frame.room >= Room::kCeiling && frame.openness < 0.4f;
        outside_ = MoveTowards(outside_, inHouse ? 0.0f : 1.0f, frame.dt / 0.6f);
        edge_ = MoveTowards(edge_, edgeWanted_, frame.dt * 6);
        for (size_t i = 0; i < spots_.size();) {
            if (Show(spots_[i], frame)) {
                ++i;
                continue;
            }
            Dark(spots_[i]);
            spots_.erase(spots_.begin() + static_cast<ptrdiff_t>(i));
        }
        Eyes(frame, inHouse);
        sunny_.Tick(frame, sun ? strength : 0.0f, ByTier<size_t>(frame.tier, 2, 3, 4, 6));
        if (!toldSun_ && sunny_.Count() > 0) {
            toldSun_ = true;
            LOGI("light_bounce: the sun falls into the room and lights it, %.0f lux of it", sunny_.Lux());
        }
    }

    void Reset() override {
        for (Spot& s : spots_) Dark(s);
        spots_.clear();
        sunny_.Reset();
        lamps_.Reset();
        eyes_.Destroy();
        steps_ = 0;
        chooseAt_ = eyesAt_ = lookAt_ = 0;
        outside_ = 1;
        edge_ = edgeWanted_ = kReach;
        dark_ = -1;
        looksOut_ = false;
    }

private:
    struct Aim {
        Glow::Shape shape = Glow::Shape::kBall;
        Vec3 at{}, normal{0, 1, 0};
        float side = 1, range = 1, power = 0;  // candela or lumen, of all lights together
        size_t lights = 1;
        float apart = 0;  // metres of each from the middle
    };
    static constexpr size_t kRing = 3;
    // The place that gives back the light of one lamp.
    struct Spot {
        int32_t lamp = 0;
        std::array<Glow, kRing> glow;
        size_t lights = 0;     // of them that are there
        bool wanted = true, held = false, beam = false;
        look::LampKind kind = look::LampKind::kFire;
        look::Space space;     // around a lamp that stands somewhere
        float shown = 0;       // 0..1
        // What a light in the hand shines at.
        bool hits = false;
        Vec3 end{}, normal{0, 1, 0};
        float way = 0;         // metres to it
        // Of the lamp when it was last seen.
        Vec3 lampAt{};
        float candela = 0, range = 0;
        Color color{1, 1, 1, 1};
        Aim aim;  // where the light belongs; keeps its value while it fades out
        // Where it is now: it follows its lamp without jumps.
        bool placed = false;
        Vec3 at{}, facing{0, 1, 0};
    };

    look::Lamp* LampOf(const Spot& s) {
        for (look::Lamp& l : lamps_.All())
            if (l.id == s.lamp) return &l;
        return nullptr;
    }

    // The nearest ones; a chandelier of nine lamps counts as one or two. One that
    // has a place keeps it until another is clearly nearer.
    void Choose(size_t most) {
        std::vector<std::pair<float, const look::Lamp*>> nearest;
        for (const look::Lamp& l : lamps_.All()) {
            if (!l.on || (l.kind == look::LampKind::kInHand && !hand)) continue;
            const bool has = std::any_of(spots_.begin(), spots_.end(), [&](const Spot& s) { return s.lamp == l.id && s.wanted; });
            nearest.emplace_back(l.away - (has ? kKeepsPlace : 0), &l);
        }
        std::stable_sort(nearest.begin(), nearest.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (Spot& s : spots_) s.wanted = false;
        std::vector<Vec3> taken;
        size_t count = 0;
        edgeWanted_ = kReach;
        for (const auto& [away, l] : nearest) {
            const bool held = l->kind == look::LampKind::kInHand;
            if (!held && std::any_of(taken.begin(), taken.end(), [&](Vec3 t) { return Distance(t, l->at) < kAsOne; })) continue;
            if (count >= most) {
                // Where the last one gives its place to this one nothing is left of its light.
                if (most) edgeWanted_ = std::min(kReach, l->away + kKeepsPlace);
                break;
            }
            if (!held) taken.push_back(l->at);
            ++count;
            auto s = std::find_if(spots_.begin(), spots_.end(), [&](const Spot& k) { return k.lamp == l->id; });
            if (s == spots_.end()) {
                spots_.emplace_back().lamp = l->id;
                s = spots_.end() - 1;
            }
            s->wanted = true;
            s->held = held;
            s->beam = l->spot;
            s->kind = l->kind;
        }
    }

    // What is in the hand moves with the player. A lamp that stands gets one ray
    // now and then, and all of them when it is new or has been carried away; not
    // more than one such lamp per frame.
    void Probe(const Frame& frame) {
        if (spots_.empty()) return;
        bool all = false;
        for (Spot& s : spots_) {
            const look::Lamp* l = LampOf(s);
            if (!l || !l->on) continue;
            s.lampAt = l->at, s.candela = l->candela, s.range = l->range, s.color = l->color;
            if (s.held || s.beam) {
                Aimed(s, *l, frame);
            } else if (!all && (!s.space.Known() || s.space.Moved(l->at))) {
                all = true;
                s.space.LookAll(l->at);
            }
        }
        Spot& turn = spots_[turn_++ % spots_.size()];
        if (!all && turn.space.Known() && !turn.held && !turn.beam) turn.space.LookOnce(turn.lampAt);
    }
    void Aimed(Spot& s, const look::Lamp& l, const Frame& frame) {
        RaycastHit hit;
        Vec3 way = l.spot ? Forward(unity::Rotation(l.transform.Get()))
                          // Not where the camera looks: in the free camera the player stays behind.
                          : Normalized(Rotate(unity::Rotation(frame.player), {0, -0.35f, 1}));
        s.hits = unity::Raycast(l.at + way * 0.15f, way, l.spot ? std::min(l.range, 22.0f) : 3.5f, look::SolidMask(), &hit);
        if (!s.hits && !l.spot) s.hits = unity::Raycast(l.at, way = {0, -1, 0}, 3, look::SolidMask(), &hit);
        if (!s.hits) return;
        s.way = hit.distance;
        s.end = hit.point;
        s.normal = Dot(hit.normal, way) > 0 ? hit.normal * -1.0f : hit.normal;
    }

    static void Dark(Spot& s) {
        for (Glow& g : s.glow) g.Destroy();
        s.lights = 0;
        s.placed = false;
    }

    // false: there is nothing that could give light back.
    static bool AimOf(const Spot& s, Aim* a) {
        if (s.held || s.beam) {
            if (!s.hits) return false;
            const float side = s.beam ? std::clamp(0.55f * s.way, 0.3f, 2.5f) : 1.0f;
            const float lumen = s.candela * (s.beam ? kBeam : kInHand / (1 + 0.12f * s.way * s.way));
            *a = {Glow::Shape::kSheet, s.end + s.normal * kOff, s.normal, side,
                  s.beam ? std::clamp(4 + 0.5f * s.way, 4.0f, 10.0f) : 6.0f, lumen};
            return true;
        }
        const look::Space& p = s.space;
        if (!p.Known()) return false;
        if (p.hasSurface && (p.room || s.kind != look::LampKind::kFire)) {
            const float high = p.room ? std::min(p.above, 5.0f) + std::min(p.below, 5.0f) : 5.0f;
            const float side = p.room ? std::clamp(1.8f * p.wall, 0.8f, 3.0f) : 3.0f;
            const float lux = s.candela / std::max(Dot(p.surface, p.surface), 0.25f);
            const float more = p.room && s.kind == look::LampKind::kFire ? kFireInRoom : 1;
            *a = {Glow::Shape::kSheet, s.lampAt + p.surface + p.normal * kOff, p.normal, side,
                  std::clamp(high + 1.25f, 3.0f, 8.0f), more * std::min(kRoom * s.candela, kBrightest * lux * side * side)};
            return true;
        }
        // Half way up under a tarp, and beside a wall one light in the free space.
        const float high = p.below < look::Space::kOpen ? std::min(kBallHeight, 0.55f * (p.below + p.above)) - p.below : 0.5f;
        const bool ring = Dot(p.middle, p.middle) < 1;
        const float apart = ring ? std::min(kBallsApart, 0.5f * p.wall) : 0.0f;
        float range = std::min(kBallsEnd, 0.9f * s.range);
        if (p.wall < look::Space::kOpen) range = std::min(range, std::max(p.wall - apart + 1, 2.0f));
        *a = {Glow::Shape::kBall, s.lampAt + p.middle + Vec3{0, high, 0}, {0, 1, 0}, 0, range, kOverFire * s.candela,
              ring ? kRing : 1, apart};
        return true;
    }

    // false when it is over.
    bool Show(Spot& s, const Frame& frame) {
        if (const look::Lamp* l = LampOf(s); !l || !l->on) s.wanted = false;
        Aim now;
        // From a ball to a sheet, when a house is built around a fire: out, and in again.
        const bool on = s.wanted && AimOf(s, &now) &&
                        (!s.lights || (s.lights == now.lights && s.glow[0].Kind() == now.shape));
        if (on) s.aim = now;
        const float away = Distance(s.lampAt, frame.cameraPos);
        s.shown = MoveTowards(s.shown, on ? 1.0f : 0.0f, frame.dt / (s.held ? 0.25f : away < 6 ? 0.8f : 2.5f));
        if (s.shown <= 0) {
            // A beam into the empty air may meet something again at any moment.
            Dark(s);
            return s.wanted;
        }
        const bool ball = s.aim.shape == Glow::Shape::kBall;
        if (!s.lights) {
            for (size_t i = 0; i < s.aim.lights; ++i)
                if (!s.glow[i].Create(s.aim.shape, ball)) return false;
            s.lights = s.aim.lights;
            if (!told_) {
                told_ = true;
                LOGI("light_bounce: the first %s of %.0f cd gives back %.0f %s, up to %.1f m",
                     s.beam ? "beam" : s.held ? "light in the hand" : "lamp", s.candela, s.aim.power * strength,
                     ball ? "cd" : "lm", s.aim.range);
            }
        }
        // After a leap, or on the other side of a wall, there is nothing to glide to.
        const bool beside = s.placed && Distance(s.at, s.aim.at) < 4 && Dot(s.facing, s.aim.normal) > 0;
        const float glide = beside ? 1 - std::exp(-12 * frame.dt) : 1;
        s.placed = true;
        s.at = Lerp(s.at, s.aim.at, glide);
        s.facing = Normalized(Lerp(s.facing, s.aim.normal, glide));
        float power = s.aim.power * strength * s.shown / static_cast<float>(s.lights);
        if (!s.held) power *= SmoothStep(InverseLerp(edge_, edge_ * kFadesFrom, away));
        const Color color = OffTheGround(s.color);
        if (!ball) {
            s.glow[0].Sheet(s.at, s.facing, s.aim.side, s.aim.range, color, power);
            return true;
        }
        if (s.space.above == look::Space::kOpen) power *= outside_;
        for (size_t i = 0; i < s.lights; ++i) {
            const float turn = static_cast<float>(i) * 2.0944f;
            s.glow[i].Ball(s.at + Vec3{std::sin(turn), 0, std::cos(turn)} * s.aim.apart, s.aim.range, color, power);
        }
        return true;
    }

    // Does the player look through a door or window? There is no ceiling where the
    // view ends.
    static bool LooksOut(const Frame& frame) {
        RaycastHit hit;
        if (!unity::Raycast(frame.cameraPos, frame.cameraForward, kLongestRoom, look::SolidMask(), &hit)) return true;
        return !unity::Raycast(hit.point - frame.cameraForward * 0.3f, {0, 1, 0}, 5.5f, look::SolidMask(), &hit);
    }

    // Only in a room with a lamp, by night, and while the player looks at the room:
    // outside, the night has to stay as dark as it is. By day the eyes have light
    // enough, and storm_light has taken a step of its own.
    void Eyes(const Frame& frame, bool inHouse) {
        const float night = frame.night ? 1.0f : 0.0f;
        dark_ = dark_ < 0 ? night : MoveTowards(dark_, night, frame.dt / 20);
        float steps = 0;
        for (const Spot& s : spots_)
            if (s.lights && !s.held && !s.beam && s.space.room && Distance(s.lampAt, frame.playerPos) < kSameRoom)
                steps = std::max(steps, (s.kind == look::LampKind::kFire ? kEyesFire : kEyesLamp) * s.shown);
        // The inventory lies in front of the camera and has its own lamp.
        steps = inHouse && !frame.inInventory ? std::min(steps * strength, 1.0f) : 0.0f;
        steps *= dark_ * SmoothStep(InverseLerp(kDoorsOpen, kDoorsClosed, frame.openness));
        if (steps > 0 && frame.now >= lookAt_) {
            lookAt_ = frame.now + 0.15;
            looksOut_ = LooksOut(frame);
        }
        if (looksOut_) steps = 0;
        steps_ = MoveTowards(steps_, steps, frame.dt / (!inHouse ? 0.2f : steps < steps_ ? 0.5f : 1.5f));
        if (steps_ <= 0) {
            if (eyes_) eyes_.Destroy();
            return;
        }
        if (!eyes_) {
            if (frame.now < eyesAt_) return;
            eyesAt_ = frame.now + 5;  // when it fails, not every frame
            if (!eyes_.Create("sotf-complete lit room", kEyesPriority, frame.camera)) return;
        }
        eyes_.Set(eyes_.GameFloor(), steps_);
    }

    static constexpr float kEyesPriority = 2.3f;  // below night_mood: what the player has chosen there counts
    look::Lamps lamps_;
    std::vector<Spot> spots_;
    light::ExposureFloor eyes_;
    float steps_ = 0;
    float dark_ = -1;         // 0 by day, 1 by night; -1 before the first look
    bool looksOut_ = false;
    double eyesAt_ = 0, lookAt_ = 0;
    SunInTheHouse sunny_;
    float outside_ = 1;  // of the balls under the open sky: 0 while the player is in a house
    size_t turn_ = 0;
    double chooseAt_ = 0;
    float edge_ = kReach, edgeWanted_ = kReach;  // where the light of the farthest lamp has ended
    bool told_ = false, toldSun_ = false;
};
SC_FEATURE(LightBounce);

}  // namespace
}  // namespace sc
