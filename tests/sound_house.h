#pragma once
// A log cabin made of boxes for the rays of a FakeGame, around the point where
// the head of the player is in a SoundWorld: 6 x 6 m inside, 2.6 m high, a door
// of 1.1 x 2.2 m in the wall towards +z and a window opposite.
//
//     House house(game);
//     house.door = true;                          // open
//     game.frame.openness = 0;                    // what the core would say
#include <cmath>
#include <vector>

#include "fake_game.h"
#include "unity.h"

namespace sc_test {

class House {
public:
    bool roof = true, walls = true, door = false, window = false, upstairs = false;
    sc::Vec3 at{0, 0, 0};  // the head of the player when he stands in the middle
    int rays = 0;

    explicit House(FakeGame& game, const char* roofName = "LogPlankElement(Clone)")
        : roof_(sc::unity::InstanceId(game.NewGameObject(roofName))),
          wall_(sc::unity::InstanceId(game.NewGameObject("LogElement(Clone)"))),
          ground_(sc::unity::InstanceId(game.NewGameObject("Terrain"))) {
        game.ray = [this](sc::Vec3 origin, sc::Vec3 direction, float distance, sc::RaycastHit* hit) {
            return Cast(origin, direction, distance, hit);
        };
    }
    House(const House&) = delete;
    House& operator=(const House&) = delete;

private:
    struct Box {
        sc::Vec3 low, high;
        int32_t id;
    };

    std::vector<Box> Boxes() const {
        constexpr float kFloor = -1.7f, kCeiling = 0.9f, kIn = 3, kOut = 3.3f;
        std::vector<Box> boxes{{{-900, -9, -900}, {900, kFloor, 900}, ground_}};
        if (roof) boxes.push_back({{-3.8f, kCeiling, -3.8f}, {3.8f, kCeiling + 0.3f, 3.8f}, roof_});
        if (upstairs) boxes.push_back({{-3.8f, kCeiling + 2.8f, -3.8f}, {3.8f, kCeiling + 3.1f, 3.8f}, roof_});
        if (!walls) return boxes;
        boxes.push_back({{-kOut, kFloor, -kOut}, {-kIn, kCeiling, kOut}, wall_});
        boxes.push_back({{kIn, kFloor, -kOut}, {kOut, kCeiling, kOut}, wall_});
        // The wall with the door, and the one with the window.
        boxes.push_back({{-kOut, kFloor, kIn}, {-0.55f, kCeiling, kOut}, wall_});
        boxes.push_back({{0.55f, kFloor, kIn}, {kOut, kCeiling, kOut}, wall_});
        boxes.push_back({{-0.55f, kFloor + 2.2f, kIn}, {0.55f, kCeiling, kOut}, wall_});
        if (!door) boxes.push_back({{-0.55f, kFloor, kIn}, {0.55f, kFloor + 2.2f, kOut}, wall_});
        boxes.push_back({{-kOut, kFloor, -kOut}, {-0.55f, kCeiling, -kIn}, wall_});
        boxes.push_back({{0.55f, kFloor, -kOut}, {kOut, kCeiling, -kIn}, wall_});
        boxes.push_back({{-0.55f, kFloor, -kOut}, {0.55f, kFloor + 1.1f, -kIn}, wall_});
        boxes.push_back({{-0.55f, kFloor + 2.0f, -kOut}, {0.55f, kCeiling, -kIn}, wall_});
        if (!window) boxes.push_back({{-0.55f, kFloor + 1.1f, -kOut}, {0.55f, kFloor + 2.0f, -kIn}, wall_});
        return boxes;
    }

    bool Cast(sc::Vec3 origin, sc::Vec3 direction, float distance, sc::RaycastHit* hit) {
        ++rays;
        float best = distance;
        int32_t id = 0;
        for (const Box& b : Boxes()) {
            // The ray hook of the FakeGame knows no layers. The only rays that go
            // straight down ask for the terrain.
            if (direction.y < -0.99f && b.id != ground_) continue;
            const float o[] = {origin.x - at.x, origin.y - at.y, origin.z - at.z};
            const float d[] = {direction.x, direction.y, direction.z};
            const float low[] = {b.low.x, b.low.y, b.low.z}, high[] = {b.high.x, b.high.y, b.high.z};
            float in = -1e9f, out = 1e9f;
            for (int i = 0; i < 3; ++i) {
                if (std::fabs(d[i]) < 1e-6f) {
                    if (o[i] < low[i] || o[i] > high[i]) out = -1e9f;
                    continue;
                }
                const float a = (low[i] - o[i]) / d[i], c = (high[i] - o[i]) / d[i];
                in = std::max(in, std::min(a, c));
                out = std::min(out, std::max(a, c));
            }
            // As in Unity, a ray that starts inside a collider does not hit it.
            if (in < 0 || in > out || in >= best) continue;
            best = in;
            id = b.id;
        }
        if (!id) return false;
        if (hit) {
            hit->distance = best;
            hit->point = origin + direction * best;
            hit->collider = id;
        }
        return true;
    }

    int32_t roof_, wall_, ground_;
};

}  // namespace sc_test
