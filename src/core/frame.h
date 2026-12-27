#pragma once
// What the mod knows about the game on this tick. world.cpp fills it once per
// tick for all features, so that no two of them ask the game the same thing.
#include <cstdint>

#include "types.h"

namespace sc {

struct Il2CppObject;
using Obj = Il2CppObject;

enum class Place { kMenu, kLoading, kWorld };
enum class Role { kSingle, kServer, kClient };
enum class Rain { kNone, kLight, kMedium, kHeavy };
enum class Season { kSpring, kSummer, kAutumn, kWinter };
// The quality presets, from the cheapest to the best looking.
enum class Tier { kLow, kMedium, kHigh, kUltra };
// One value for each of them.
template <class T>
constexpr T ByTier(Tier tier, T low, T medium, T high, T ultra) {
    return tier == Tier::kLow ? low : tier == Tier::kMedium ? medium : tier == Tier::kHigh ? high : ultra;
}
constexpr const char* TierText(Tier tier) { return ByTier(tier, "low", "medium", "high", "ultra"); }
// The room under the player, from least to most enclosed.
enum class Room {
    kNone,      // in the open
    kTent,      // a tent, a tarp, a cave hut: a volume the game calls inside
    kOpenRoof,  // walls of a player's building without a closed ceiling
    kCeiling,   // a closed ceiling, open walls
    kWalls,     // closed ceiling and walls, a door or window open
    kSealed,    // everything closed: the game's "warm" room
};

struct Frame {
    uint64_t number = 0;  // ticks since the mod started
    double now = 0;       // real seconds since the mod started; also runs in the pause menu
    // Real and game seconds since the last tick. A feature gets the time since
    // its own last tick, whatever its interval: moving something by dt is right.
    // Game time stands still while paused. A hitch counts as 0.1 s of real time.
    float dt = 0;
    float gameDt = 0;

    Place place = Place::kMenu;
    bool InWorld() const { return place == Place::kWorld; }
    // Another number in every world and every menu, never 0.
    uint32_t world = 1;
    // The screen is black: a world is loading, or its first two seconds, in
    // which a hitch counts as 0.1 s, so it is at least 20 frames. Work that
    // takes many milliseconds belongs here.
    bool unseen = false;
    Role role = Role::kSingle;
    // May change things that belong to everybody: alone, or the host.
    bool IsHost() const { return role != Role::kClient; }

    // Everything below is only filled in a world. The objects are alive during
    // this tick; keep a ManagedRef for longer.
    Obj* player = nullptr;           // the player's Transform, at the feet
    Obj* camera = nullptr;           // UnityEngine.Camera
    Obj* cameraTransform = nullptr;
    Vec3 playerPos{};
    Vec3 cameraPos{};
    Quat cameraRot = kIdentity;
    Vec3 cameraForward{0, 0, 1};
    float fieldOfView = 60;

    bool inCave = false;
    bool inOutsideWorld = false;     // the surface, not a cave or a bunker
    bool inWater = false;
    bool underwater = false;
    bool inInventory = false;
    bool constructing = false;
    bool paused = false;             // the pause menu is open

    Room room = Room::kNone;
    // How much of the sky and the surroundings reaches the head: 1 in a field,
    // around 0.4 under an open roof, 0 in a sealed room or a cave. Smoothed
    // over about half a second.
    float openness = 1;

    Rain rain = Rain::kNone;
    bool snowing = false;
    float wetness = 0;               // 0..1, how wet the world looks
    float wind = 0;                  // 0..1
    Season season = Season::kSummer;
    float hour = 12;                 // 0..24
    bool night = false;

    Tier tier = Tier::kMedium;       // the quality preset, or what suits the computer
};

}  // namespace sc
