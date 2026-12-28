#pragma once
// How something with wings gets about: it cannot turn at once, leans into its
// turns, beats its wings when it climbs and holds them still when it can.
#include "life_creatures.h"
#include "life_fx.h"

namespace sc::life {

// Seconds of beating and of gliding, one after the other. No gliding: glideTo 0.
struct Habit {
    float beatFrom = 1, beatTo = 1;
    float glideFrom = 0, glideTo = 0;
};

struct Flyer {
    Vec3 at{}, velocity{};
    float bank = 0;   // radians, to the right
    float beat = 0;   // where the wings are, radians
    float power = 1;  // 0: they are still, 1: they beat
    float change = 0; // seconds until it beats or glides instead
    bool beats = true;

    // Towards the velocity it wants; agile: the share of the way there in a second.
    void Steer(Vec3 wanted, float agile, float dt) {
        if (dt <= 0) return;
        const Vec3 before = velocity;
        velocity = velocity + (wanted - velocity) * std::min(agile * dt, 1.0f);
        at = at + velocity * dt;
        const Vec3 right = Normalized(Cross({0, 1, 0}, velocity));
        const float push = Dot(velocity - before, right) / dt;  // m/s2 to the right
        bank = Glide(bank, std::clamp(std::atan2(push, 9.81f), -1.1f, 1.1f), 0.7f, dt);
    }
    void Beat(const Habit& habit, float hertz, Dice& dice, float dt) {
        change -= dt;
        if (change <= 0) {
            beats = !beats || habit.glideTo <= 0;
            change = beats ? dice.In(habit.beatFrom, habit.beatTo) : dice.In(habit.glideFrom, habit.glideTo);
        }
        const bool climbs = velocity.y > 1.2f;
        power = MoveTowards(power, beats || climbs ? 1.0f : 0.0f, dt * hertz);
        // The last beat is finished: a still wing is one that is spread.
        if (power > 0) beat = std::fmod(beat + dt * hertz * 6.2831853f, 6.2831853f);
    }
    Body Pose(float size) const { return Facing(at, velocity, bank, size); }
};

// The velocity that leads onto a circle around a point and then along it.
// turn: 1 clockwise as seen from above, -1 the other way.
inline Vec3 Orbit(Vec3 at, Vec3 center, float radius, float turn, float speed) {
    Vec3 out = at - center;
    out.y = 0;
    const float distance = Length(out);
    out = distance > 0.01f ? out * (1 / distance) : Vec3{1, 0, 0};
    const float inward = std::clamp((distance - radius) / radius, -1.0f, 1.0f) * 1.5f;
    return Cross({0, 1, 0}, out) * (turn * std::cos(inward) * speed) - out * (std::sin(inward) * speed);
}

// How much is left of something far away: whole up to `from` metres, gone at `to`.
inline float Haze(float distance, float from, float to) { return 1 - SmoothStep(InverseLerp(from, to, distance)); }

}  // namespace sc::life
