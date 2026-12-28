#include "look_space.h"

#include <algorithm>
#include <cmath>

#include "unity.h"

namespace sc::look {
namespace {

constexpr float kFar = 8;        // a wall farther away does not make a room
constexpr float kRoofless = 5.5f;  // a ceiling higher than this does not either
constexpr float kDown = 6;
constexpr float kCounts = 4;     // of the free space, when its middle is looked for
constexpr float kMostShift = 1.5f;
constexpr float kNiche = 0.9f;   // stones as close as this on most sides: a fireplace
constexpr float kInFront = 1.2f;

Vec3 Way(int i) {
    const float turn = static_cast<float>(i) * 0.7853982f;
    return {std::sin(turn), 0, std::cos(turn)};
}

}  // namespace

int32_t SolidMask() {
    static const int32_t mask = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
    return mask;
}

void Space::LookAll(Vec3 lamp) {
    seenFrom_ = lamp;
    seat_ = {};
    LookRound(lamp);
    if (std::count_if(free_, free_ + kWays, [](float f) { return f < kNiche; }) >= 5) {
        const auto open = std::max_element(free_, free_ + kWays);
        seat_ = Way(static_cast<int>(open - free_)) * std::clamp(*open - 0.3f, 0.0f, kInFront);
        LookRound(lamp);
    }
    next_ = 0;
    known_ = true;
}

void Space::LookRound(Vec3 lamp) {
    for (int i = 0; i < kLooks; ++i) Look(lamp, i);
}

void Space::LookOnce(Vec3 lamp) {
    Look(lamp, next_);
    next_ = (next_ + 1) % kLooks;
}

void Space::Look(Vec3 lamp, int what) {
    RaycastHit hit;
    const Vec3 seat = lamp + seat_;
    if (what == 0) {
        below = unity::Raycast(seat, {0, -1, 0}, kDown, SolidMask(), &hit) ? hit.distance : kOpen;
    } else if (what == 1) {
        above = unity::Raycast(seat, {0, 1, 0}, kRoofless, SolidMask(), &hit) ? hit.distance : kOpen;
    } else if (what < 2 + kWays) {
        // A fire stands low, among logs and stones, and a bulb hangs close to the
        // beams: the walls are looked for in between.
        const Vec3 eye = seat + Vec3{0, std::clamp((std::min(above, 3.0f) - std::min(below, 3.0f)) / 2, -0.6f, 0.6f), 0};
        const int i = what - 2;
        free_[i] = unity::Raycast(eye, Way(i), kFar, SolidMask(), &hit) ? hit.distance : kOpen;
        if (i == kWays - 1) Judge();
    } else {
        const bool up = room && below < above;
        const float half = above < kOpen && below < kOpen ? (above - below) / 2 : 0;
        const Vec3 from = lamp + middle + Vec3{0, half, 0};
        hasSurface = unity::Raycast(from, {0, up ? 1.0f : -1.0f, 0}, kDown, SolidMask(), &hit);
        if (!hasSurface) return;
        normal = hit.normal;
        surface = hit.point - lamp;
    }
}

void Space::Judge() {
    int walls = 0;
    middle = {};
    for (int i = 0; i < kWays; ++i) {
        walls += free_[i] < kOpen;
        middle = middle + Way(i) * (std::min(free_[i], kCounts) * 0.25f);
    }
    room = above < kOpen && walls >= 5;
    if (const float shift = Length(middle); shift > kMostShift) middle = middle * (kMostShift / shift);
    wall = kOpen;
    if (walls >= 5) {
        for (int i = 0; i < kWays; ++i) wall = std::min(wall, free_[i] - Dot(middle, Way(i)));
        wall = std::max(wall, 0.3f);
    }
    middle = middle + seat_;
}

}  // namespace sc::look
