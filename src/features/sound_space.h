#pragma once
// What surrounds the listener, as far as sound cares: how much of the outside
// comes in, and what kind of roof the rain falls on. Shared by the features of
// the sound section; whichever of them runs first in a frame does the work.
//
// Frame::openness looks at the sky only, from 12 degrees above the horizon, and
// calls a sealed room 0. The game does not count an open door as a hole in a
// room, so doors, windows and shutters are found here: rays go out level in 32
// directions, and a direction is open when the place where its ray ends has
// nothing but sky above it. That holds for a door that leads to a fence three
// metres away as well as for a hall wider than the ray is long.
//
// Two directions per 1/30 s, so a door that opens is heard within half a second.
// In the open nothing is cast at all.
#include <array>
#include <cmath>
#include <string>

#include "frame.h"
#include "fmod.h"
#include "types.h"
#include "unity.h"

namespace sc::sound {

inline constexpr const char* kSurfaceBus = "bus:/SFX/UnderwaterEffected/AMB/Surface";

enum class Roof { kNone, kWood, kCloth, kMetal, kStone };

inline const char* NameOf(Roof roof) {
    switch (roof) {
        case Roof::kWood: return "wood";
        case Roof::kCloth: return "cloth";
        case Roof::kMetal: return "metal";
        case Roof::kStone: return "stone";
        default: return "none";
    }
}

// The material of a roof by the name of an object. False when the name says
// nothing. The player's own buildings are named after their parts:
// LogPlankElement, PresetTentTarpFlatElement, RockWallElement.
inline bool RoofFromName(std::string name, Roof* roof) {
    for (char& c : name)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    const auto has = [&](std::initializer_list<const char*> words) {
        for (const char* w : words)
            if (name.find(w) != name.npos) return true;
        return false;
    };
    if (has({"tarp", "tent", "cloth", "canvas", "fabric"})) *roof = Roof::kCloth;
    else if (has({"log", "plank", "wood", "stick", "beam", "cabin", "shelter", "house", "roof", "leaf"})) *roof = Roof::kWood;
    else if (has({"tree", "trunk", "branch", "bush", "maple", "spruce", "birch"})) *roof = Roof::kNone;
    else if (has({"rock", "stone", "cliff", "cave", "terrain", "boulder", "concrete"})) *roof = Roof::kStone;
    else if (has({"metal", "steel", "container", "helicopter", "van", "truck", "boat", "yacht", "bunker", "hatch"}))
        *roof = Roof::kMetal;
    else return false;
    return true;
}
// Many colliders are called "Collider"; then the objects they belong to know.
inline Roof RoofOf(Obj* collider) {
    Roof roof = Roof::kWood;
    Obj* transform = unity::TransformOf(collider);
    for (int i = 0; i < 4 && transform; ++i, transform = unity::Parent(transform))
        if (RoofFromName(unity::Name(unity::GameObjectOf(transform)), &roof)) break;
    return roof;
}

class Space {
public:
    static Space& Get() {
        static Space space;
        return space;
    }

    void Update(const Frame& f) {
        if (f.number == number_ && f.now == now_) return;
        // Nobody asked for a second, or this is another world: start afresh.
        if (number_ == 0 || f.now < now_ || f.now - now_ > 1.0) {
            *this = Space();
            started_ = now_ = f.now;
        }
        const float dt = static_cast<float>(std::min(f.now - now_, 0.1));
        number_ = f.number;
        now_ = f.now;
        if (houseMask_ == 0) {
            houseMask_ = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
            earthMask_ = unity::LayerMaskOf({"Terrain"});
        }
        const bool covered = !f.inCave && (f.room != Room::kNone || f.openness < kOpenAir);
        if (covered) {
            LookAround(f, dt);
            LookUp(f);
            // Something overhead with nothing around it is no roof, unless the
            // game says that it is one.
            if (f.room == Room::kNone && OpenShare() > 0.6f) {
                roof_ = Roof::kNone;
                columns_ = {};
            }
        } else {
            known_ = next_ = 0;
            roof_ = Roof::kNone;
            columns_ = {};
        }
        const float target = Target(f, covered);
        // The first moment after loading has nothing to glide from.
        exposure_ = now_ - started_ < kSettleSeconds ? Glide(exposure_, target, dt > 0 ? 0.15f : 0.0f, dt)
                                                     : Glide(exposure_, target, kGlideSeconds, dt);
        if (std::fabs(exposure_ - target) < 0.002f) exposure_ = target;
    }

    // 1: in the open. 0: nothing of the outside comes in except through the walls.
    float Exposure() const { return exposure_; }
    float Closed() const { return 1 - exposure_; }
    // Below the ground, but not in what the game calls a cave.
    bool Underground() const { return underground_; }

    Roof RoofAbove() const { return roof_; }
    float RoofHeight() const { return roofHeight_; }  // above the head
    // How much of the roof around the head is rained on: 1 right under it, less
    // with another floor above, 0 without a roof or under rock and earth.
    float Drum() const {
        float sum = 0;
        for (const float c : columns_) sum += c;
        return sum / static_cast<float>(columns_.size());
    }
    // From wall to wall, on average.
    float Width() const {
        float sum = 0;
        int walls = 0;
        for (int i = 0; i < known_; ++i)
            if (!open_[static_cast<size_t>(i)]) {
                sum += reach_[static_cast<size_t>(i)];
                ++walls;
            }
        return walls ? 2 * sum / static_cast<float>(walls) : 2 * kReach;
    }
    float OpenShare() const {
        int open = 0;
        for (int i = 0; i < known_; ++i) open += open_[static_cast<size_t>(i)];
        return known_ ? static_cast<float>(open) / static_cast<float>(known_) : 1;
    }

private:
    static constexpr int kDirections = 32;
    static constexpr float kReach = 14;
    static constexpr float kPerSecond = 64;       // directions
    static constexpr float kOpenAir = 0.75f;      // openness of a forest or the foot of a cliff
    static constexpr float kFullSky = 0.6f;       // openness from which on nothing is missing
    static constexpr float kGlideSeconds = 0.7f;
    static constexpr float kSettleSeconds = 1.5f;

    static Vec3 Direction(int k) {
        // Every fourth a little up or down, so that a door sill, a table or a
        // high window does not decide alone.
        static constexpr float kRise[] = {-0.07f, 0.05f, -0.16f, 0.12f};
        const float a = 6.2831853f * static_cast<float>(k) / kDirections;
        return Normalized({std::cos(a), kRise[k % 4], std::sin(a)});
    }

    void LookAround(const Frame& f, float dt) {
        // Everything in the first six ticks, then a round every half second.
        budget_ = known_ < kDirections ? 6.0f : std::min(budget_ + dt * kPerSecond, 3.0f);
        for (; budget_ >= 1; budget_ -= 1) {
            const size_t slot = static_cast<size_t>(next_);
            const Vec3 d = Direction((next_ * 13) % kDirections);
            RaycastHit hit{};
            float reach = kReach;
            if (unity::Raycast(f.cameraPos, d, kReach, houseMask_, &hit)) reach = hit.distance;
            const Vec3 end = f.cameraPos + d * std::max(reach - 0.4f, 0.0f);
            reach_[slot] = reach;
            open_[slot] = !unity::Raycast(end, {0, 1, 0}, 25, houseMask_);
            next_ = (next_ + 1) % kDirections;
            known_ = std::min(known_ + 1, kDirections);
        }
    }

    void LookUp(const Frame& f) {
        if (now_ < nextLook_) return;
        nextLook_ = now_ + 0.1;
        static constexpr Vec3 kAround[] = {{0, 0, 0}, {0.9f, 0, 0}, {-0.9f, 0, 0}, {0, 0, 0.9f}, {0, 0, -0.9f}};
        if (column_ == 0) {
            RaycastHit ground{};
            underground_ = unity::Raycast(f.cameraPos + Vec3{0, 90, 0}, {0, -1, 0}, 89, earthMask_, &ground) &&
                           ground.point.y > f.cameraPos.y + 1;
        }
        const int count = filled_ ? 1 : 5;
        for (int i = 0; i < count; ++i) {
            columns_[static_cast<size_t>(column_)] = Column(f.cameraPos + kAround[column_], column_ == 0);
            column_ = (column_ + 1) % 5;
        }
        filled_ = true;
    }

    float Column(Vec3 from, bool middle) {
        RaycastHit hit{};
        if (!unity::Raycast(from, {0, 1, 0}, kReach, houseMask_, &hit)) {
            if (middle) roof_ = Roof::kNone;
            return 0;
        }
        if (hit.collider != seen_ || hit.collider == 0) {  // names cost an allocation: only for a new one
            seen_ = hit.collider;
            seenRoof_ = RoofOf(unity::HitCollider(hit));
        }
        if (middle) {
            roof_ = seenRoof_;
            roofHeight_ = hit.distance;
        }
        if (seenRoof_ == Roof::kStone || seenRoof_ == Roof::kNone || underground_) return 0;
        RaycastHit above{};
        if (!unity::Raycast(hit.point + Vec3{0, 0.7f, 0}, {0, 1, 0}, 30, houseMask_, &above)) return 1;
        return above.distance < 5 ? 0.35f : 0;  // another floor
    }

    float Target(const Frame& f, bool covered) const {
        if (f.inCave) return 0;
        if (!covered) return 1;
        const float sky = Clamp01(f.openness / kFullSky);
        if (known_ == 0) return sky;
        // The root: through a door comes more than its share of the horizon. A
        // roof on posts still takes a little.
        const float level = 0.85f * std::min(1.0f, 2 * std::sqrt(OpenShare()));
        float all = std::min(1.0f, std::sqrt(sky * sky + level * level));
        if (underground_) return all;
        if (roof_ == Roof::kCloth) all = std::max(all, 0.4f);  // cloth holds little back
        if (f.room == Room::kTent) all = std::min(all, 0.55f);  // a tent without colliders
        return all;
    }

    uint64_t number_ = 0;
    double now_ = 0, started_ = 0;
    int32_t houseMask_ = 0, earthMask_ = 0;
    // Around
    std::array<bool, kDirections> open_{};
    std::array<float, kDirections> reach_{};
    int next_ = 0, known_ = 0;
    float budget_ = 0;
    // Above
    std::array<float, 5> columns_{};
    int column_ = 0;
    bool filled_ = false;
    double nextLook_ = 0;
    int32_t seen_ = 0;
    Roof seenRoof_ = Roof::kNone, roof_ = Roof::kNone;
    float roofHeight_ = 0;
    bool underground_ = false;
    float exposure_ = 1;
};

// ---- What indoor_muffle does to the sounds of the outside at this moment, for
// features whose own sounds go through the same bus and must not get lost.
struct Muffle {
    float closed = 0;   // 0: nothing is changed
    float volume = 1;   // of the bus
    float cutoff = 22000;
    float shelfDb = 0;  // above 500 Hz
    // The bands of an equalizer: 0 the low-pass, 1 the shelf.
    void Apply(fmod::Filter* filter) const {
        filter->SetBand(0, fmod::Band::kLowPass12, cutoff);
        filter->SetBand(1, fmod::Band::kHighShelf, 500, shelfDb);
    }
};
inline Muffle g_muffle;

// closed 0..1, as Space gives it; cutoff in Hz and depth in dB for a sealed room.
inline Muffle MuffleFor(float closed, float cutoff, float depthDb) {
    Muffle m;
    m.closed = Clamp01(closed);
    // The highs go first: a door ajar takes the hiss away before the loudness.
    m.cutoff = 22000 * std::pow(cutoff / 22000, std::pow(m.closed, 0.7f));
    // 5 of 12 dB for everything, thunder too; the rest only above 500 Hz.
    m.volume = DbToGain(-depthDb * 5 / 12 * m.closed);
    m.shelfDb = -depthDb * 7 / 12 * m.closed;
    return m;
}

// FMOD.Studio.EventInstance as the game keeps it in its fields.
struct GameInstance {
    void* handle;
};

}  // namespace sc::sound

namespace sc {
SC_VALUE_TYPE(sound::GameInstance, "FMOD.Studio.EventInstance", 8);
}  // namespace sc
