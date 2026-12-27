#include "world.h"

#include <cmath>

#include "clock.h"
#include "guard.h"
#include "log.h"
#include "unity.h"

namespace sc {

struct TimeOfDay {
    int32_t day, hour, minute, second, millisecond, pad;  // as saved
    int64_t ticks;                                        // a TimeSpan since day 0: what the game counts with
};
SC_VALUE_TYPE(TimeOfDay, "Sons.Environment.TimeOfDay", 32);

namespace world {
namespace {

// ---- The player and the camera. Everything depends on these.
SC_BINDINGS("core: player");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayerInstance, LocalPlayer, "static TheForest.Utils.LocalPlayer _instance", Obj*);
SC_METHOD(CurrentView, LocalPlayer,
          "static TheForest.Items.Inventory.PlayerInventory.PlayerViews get_CurrentView()", int32_t());
SC_METHOD(PlayerTransform, LocalPlayer, "static UnityEngine.Transform get_Transform()", Obj*());
SC_METHOD(MainCam, LocalPlayer, "static UnityEngine.Camera get_MainCam()", Obj*());
SC_METHOD(MainCamTr, LocalPlayer, "static UnityEngine.Transform get_MainCamTr()", Obj*());
SC_METHOD(IsInCaves, LocalPlayer, "static System.Boolean get_IsInCaves()", bool());
SC_METHOD(IsInOutsideWorld, LocalPlayer, "static System.Boolean get_IsInOutsideWorld()", bool());
SC_METHOD(InWater, LocalPlayer, "static System.Boolean get_InWater()", bool());
SC_METHOD(IsUnderwater, LocalPlayer, "static System.Boolean get_IsUnderwater()", bool());
SC_METHOD(IsInInventory, LocalPlayer, "static System.Boolean get_IsInInventory()", bool());
SC_METHOD(IsConstructing, LocalPlayer, "static System.Boolean get_IsConstructing()", bool());
SC_CLASS(PauseMenu, "Sons.Gui", "PauseMenu");
SC_METHOD(PauseIsActive, PauseMenu, "static System.Boolean get_IsActive()", bool());
SC_ENUM(kViewPlaneCrash, "TheForest.Items.Inventory.PlayerInventory.PlayerViews.PlaneCrash", -1);
SC_ENUM(kViewLoading, "TheForest.Items.Inventory.PlayerInventory.PlayerViews.Loading", 0);

namespace room {
SC_BINDINGS("core: room");
SC_CLASS(Manager, "Construction", "SuperStructureManager");
SC_FIELD(ManagerInstance, Manager, "static Construction.SuperStructureManager _instance", Obj*);
SC_FIELD(AllStructures, Manager,
         "System.Collections.Generic.List<Construction.SuperStructure> _allSuperStructures", Obj*);
SC_CLASS(SuperStructure, "Construction", "SuperStructure");
SC_FIELD(StructureBounds, SuperStructure, "UnityEngine.Bounds <AABBBounds>k__BackingField", Bounds);
SC_METHOD(IsWithinAnyRoom, SuperStructure,
          "System.Boolean IsWithinAnyRoom(UnityEngine.Vector3, Construction.SuperStructure.Room&)",
          bool(Obj*, Vec3, Obj**));
SC_CLASS(RoomClass, "Construction", "SuperStructure.Room");
SC_FIELD(ClosedCeiling, RoomClass, "System.Boolean ClosedCeiling", bool);
SC_FIELD(ClosedWalls, RoomClass, "System.Boolean ClosedWalls", bool);
SC_FIELD(IsSealed, RoomClass, "System.Boolean IsSealed", bool);
// The game's own probe on the player also knows tents and the insides that
// are not built by the player.
SC_CLASS(WarmthProbe, "Construction", "ConstructionWarmthProbe");
SC_FIELD(ProbeInRoom, WarmthProbe, "System.Boolean _isInRoom", bool);
}  // namespace room

namespace weather {
SC_BINDINGS("core: weather");
SC_CLASS(WeatherSystem, "TheForest.World", "WeatherSystem");
SC_FIELD(Instance, WeatherSystem, "static TheForest.World.WeatherSystem Instance", Obj*);
SC_FIELD(RainKind, WeatherSystem, "TheForest.World.WeatherSystem.RainType _currentRainType", int32_t);
SC_FIELD(Snowing, WeatherSystem, "System.Boolean _isSnowing", bool);
SC_FIELD(Wetness, WeatherSystem, "System.Single _wetnessCurrent", float);
SC_FIELD(Wind, WeatherSystem, "System.Single _windIntensity", float);
SC_CLASS(SeasonsManager, "Sons.Atmosphere", "SeasonsManager");
SC_METHOD(SeasonsInstance, SeasonsManager, "static Sons.Atmosphere.SeasonsManager get_Instance()", Obj*());
SC_METHOD(ActiveSeason, SeasonsManager, "static Sons.Atmosphere.SeasonsManager.Season get_ActiveSeason()", int32_t());
SC_ENUM(kHeavy, "TheForest.World.WeatherSystem.RainType.Heavy", 3);
SC_ENUM(kWinter, "Sons.Atmosphere.SeasonsManager.Season.Winter", 3);
SC_ENUM(kSpring, "Sons.Atmosphere.SeasonsManager.Season.Spring", 0);
}  // namespace weather

namespace clock {
SC_BINDINGS("core: time of day");
SC_CLASS(Holder, "Sons.Environment", "TimeOfDayHolder");
SC_METHOD(GetTimeOfDay, Holder, "static Sons.Environment.TimeOfDay GetTimeOfDay()", TimeOfDay());
SC_METHOD(IsNight, Holder, "static System.Boolean IsNight()", bool());
}  // namespace clock

namespace net {
SC_BINDINGS("core: network");
SC_CLASS(BoltNetwork, "", "BoltNetwork");
SC_METHOD(IsRunning, BoltNetwork, "static System.Boolean get_isRunning()", bool());
SC_METHOD(IsClient, BoltNetwork, "static System.Boolean get_isClient()", bool());
SC_METHOD(IsSinglePlayer, BoltNetwork, "static System.Boolean get_IsSinglePlayer()", bool());
}  // namespace net

constexpr double kRest = 5;     // seconds after a C# exception
constexpr double kLongRest = 60;
constexpr int kStrikes = 3;     // exceptions in a row

// A part of the frame that is read every so often. A read that throws leaves
// what was known; three in a row, a crash, or names that are not there put
// everything back to `forget`, the defaults that features then see. After
// exceptions it is asked again once a minute, for the game may have been in the
// middle of something; after the other two never.
struct Group {
    const char* name;
    BindTable* table;
    double every;
    double next = 0;
    int state = 0;  // 0 not looked up, 1 fine, -1 given up
    int strikes = 0;

    template <class F, class D>
    void Run(double now, F&& read, D&& forget) {
        if (state < 0 || now < next) return;
        next = now + every;
        if (state == 0) {
            std::string why;
            state = table->Resolve(&why) ? 1 : -1;
            if (state < 0) {
                LOGW("world: %s is not known in this version of the game: %s", name, why.c_str());
                forget();
                return;
            }
        }
        const double before = RealSeconds();
        const GuardResult r = Guarded(read);
        const double ms = (RealSeconds() - before) * 1000;
        if (ms > 20) LOG_LIMITED(Info, 10, "world: %s took %.0f ms to read", name, ms);
        if (r) {
            if (strikes >= kStrikes) LOGI("world: %s can be read again", name);
            strikes = 0;
            return;
        }
        LOG_LIMITED(Warn, 30, "world: %s: %s", name, r.what.c_str());
        next = now + kRest;
        if (r.fault == Fault::kCrash) {
            state = -1;
            LOGE("world: %s is read no more", name);
            forget();
        } else if (++strikes >= kStrikes) {
            next = now + kLongRest;
            if (strikes == kStrikes) LOGE("world: %s keeps failing, the mod does without", name);
            forget();
        }
    }
};

// Seconds after a world is entered in which nothing is seen yet, counted in
// Frame::dt: the first frame takes three seconds, and the screen is black after it too.
constexpr double kBlackScreen = 2;
constexpr int kRays = 48;
constexpr int kRaysPerTick = 2;
constexpr float kRayLength = 14;

struct Sky {
    Rain rain = Rain::kNone;
    bool snowing = false;
    float wetness = 0, wind = 0;
    Season season = Season::kSummer;
};
struct Time {
    float hour = 12;
    bool night = false;
};

struct State {
    double last = -1;  // RealSeconds
    double now = 0;
    float film = 0;    // seconds a frame stands for in a recording
    uint64_t number = 0;
    // The world: its LocalPlayer, and how long one is in it (-1: still loading).
    uint32_t world = 1;
    ManagedRef local;
    double inWorld = -1;
    Group rooms{"the room", &room::sc_bindings, 0.25};
    Group rays{"openness", &sc_bindings, 0};
    Group weather{"the weather", &weather::sc_bindings, 0.25};
    Group clock{"the time of day", &clock::sc_bindings, 0.5};
    Group net{"the network", &net::sc_bindings, 1};
    // What the groups found last.
    Room room = Room::kNone;
    ManagedRef probe;
    double probeAt = 0;
    int32_t rayMask = 0;
    bool free[kRays];
    int nextRay = 0;
    bool filled = false;
    float openness = 1;
    Sky sky;
    Time time;
    // Whoever does not know is a guest: a guest changes nothing for the others.
    Role role = Role::kClient;
};
State& S() {
    static auto* s = new State();
    return *s;
}

bool Inside(const Bounds& b, Vec3 p, float margin) {
    return std::fabs(p.x - b.center.x) <= b.extents.x + margin && std::fabs(p.y - b.center.y) <= b.extents.y + margin &&
           std::fabs(p.z - b.center.z) <= b.extents.z + margin;
}

Room FindRoom(Vec3 body, double now) {
    State& s = S();
    if (Obj* manager = room::ManagerInstance.Get(); unity::Alive(manager)) {
        for (Obj* structure : unity::ListItems(room::AllStructures.Get(manager))) {
            if (!structure || !Inside(room::StructureBounds.Get(structure), body, 1.0f)) continue;
            Obj* found = nullptr;
            if (!room::IsWithinAnyRoom(structure, body, &found) || !found) continue;
            if (room::IsSealed.Get(found)) return Room::kSealed;
            if (!room::ClosedCeiling.Get(found)) return Room::kOpenRoof;
            return room::ClosedWalls.Get(found) ? Room::kWalls : Room::kCeiling;
        }
    }
    Obj* probe = s.probe.Get();
    if (!unity::Alive(probe) && now >= s.probeAt) {
        s.probeAt = now + 10;
        // It hangs under LocalPlayer in the player's prefab.
        probe = unity::GetComponentInChildren(PlayerInstance.Get(), room::WarmthProbe, true);
        s.probe.Set(probe);
    }
    return unity::Alive(probe) && room::ProbeInRoom.Get(probe) ? Room::kTent : Room::kNone;
}

void CastRays(const Frame& f) {
    State& s = S();
    if (s.rayMask == 0) s.rayMask = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
    for (int i = 0; i < kRaysPerTick; ++i) {
        s.free[s.nextRay] = !unity::Raycast(f.cameraPos, SkyDirection(s.nextRay, kRays), kRayLength, s.rayMask);
        if (++s.nextRay == kRays) {
            s.nextRay = 0;
            s.filled = true;
        }
    }
}

void FillPlayer(Frame* f) {
    f->player = unity::OrNull(PlayerTransform());
    f->camera = unity::OrNull(MainCam());
    f->cameraTransform = unity::OrNull(MainCamTr());
    if (!f->camera || !f->cameraTransform) {  // a cutscene, or the player is dead
        f->camera = unity::MainCamera();
        f->cameraTransform = unity::TransformOf(f->camera);
    }
    if (!f->player || !f->cameraTransform) {
        f->place = Place::kLoading;
        return;
    }
    f->playerPos = unity::Position(f->player);
    f->cameraPos = unity::Position(f->cameraTransform);
    f->cameraRot = unity::Rotation(f->cameraTransform);
    f->cameraForward = Forward(f->cameraRot);
    f->fieldOfView = unity::FieldOfView(f->camera);
    f->inCave = IsInCaves();
    f->inOutsideWorld = IsInOutsideWorld();
    f->inWater = InWater();
    f->underwater = IsUnderwater();
    f->inInventory = IsInInventory();
    f->constructing = IsConstructing();
    f->paused = PauseIsActive();
}

void FillOpenness(Frame* f) {
    State& s = S();
    s.rays.Run(f->now, [&] { CastRays(*f); }, [&] {
        s.nextRay = 0;
        s.filled = false;
    });
    int free = 0;
    const int known = s.filled ? kRays : s.nextRay;
    for (int i = 0; i < known; ++i) free += s.free[i];
    float target = known ? OpennessOf(static_cast<float>(free) / static_cast<float>(known)) : 1;
    if (f->inCave || f->room == Room::kSealed) target = 0;
    if (!s.filled) s.openness = target;  // just arrived: nothing to glide from
    s.openness = Glide(s.openness, target, 0.5f, f->dt);
    f->openness = s.openness;
}

Season SeasonOf(int32_t v) {
    return v >= weather::kSpring && v <= weather::kWinter ? static_cast<Season>(v) : Season::kSummer;
}

}  // namespace

Vec3 SkyDirection(int i, int count) {
    // A golden spiral from 12 degrees above the horizon to the zenith, taken
    // in steps, so that a few rays in a row already look everywhere.
    const int k = (i * 19) % count;
    const float y = 0.2f + 0.8f * (static_cast<float>(k) + 0.5f) / static_cast<float>(count);
    const float r = std::sqrt(1 - y * y), a = 2.3999632f * static_cast<float>(k);
    return {r * std::cos(a), y, r * std::sin(a)};
}

float OpennessOf(float freeShare) {
    // A tenth of the rays always finds something, also in a field. The root:
    // sound and light through an open door are more than the door's share.
    return std::sqrt(Clamp01(freeShare / 0.9f));
}

bool Ready(std::string* error) { return sc_bindings.Resolve(error); }

void SetFilmStep(float seconds) { S().film = seconds; }

void Fill(Frame* f) {
    State& s = S();
    const double t = RealSeconds();
    const double passed = s.film > 0 ? s.film : s.last < 0 ? 0 : t - s.last;
    s.last = t;
    s.now += passed;
    f->number = ++s.number;
    f->now = s.now;
    f->dt = static_cast<float>(std::min(passed, 0.1));
    f->gameDt = unity::DeltaTime();

    f->place = Place::kMenu;
    Obj* local = unity::OrNull(PlayerInstance.Get());
    if (local != s.local.Get()) {
        s.local.Set(local);
        s.inWorld = -1;
        ++s.world;
        // What one was in the last world says nothing about this one.
        s.role = Role::kClient;
        s.net.next = std::min(s.net.next, f->now);
    }
    f->world = s.world;
    if (!local) return;

    // Asked for in a world only: for some seconds after the player has left one,
    // Bolt still "runs", and IsSinglePlayer throws, for its socket is gone. That
    // took 35 ms in the menu. IsClient does not throw, so a guest is asked for first.
    s.net.Run(f->now, [&] {
        s.role = !net::IsRunning()       ? Role::kSingle
                 : net::IsClient()       ? Role::kClient
                 : net::IsSinglePlayer() ? Role::kSingle
                                         : Role::kServer;
    }, [&] { s.role = Role::kClient; });
    f->role = s.role;

    f->unseen = s.inWorld < 0;
    const int32_t view = CurrentView();
    if (view == kViewPlaneCrash || view == kViewLoading) {
        f->place = Place::kLoading;
        f->unseen = true;
        return;
    }
    f->place = Place::kWorld;
    FillPlayer(f);
    if (!f->InWorld()) return;
    s.inWorld = s.inWorld < 0 ? 0 : s.inWorld + f->dt;
    f->unseen = s.inWorld < kBlackScreen;

    s.rooms.Run(f->now, [&] { s.room = FindRoom(Lerp(f->playerPos, f->cameraPos, 0.6f), f->now); },
                [&] { s.room = Room::kNone; });
    f->room = f->inCave ? Room::kNone : s.room;
    FillOpenness(f);

    s.weather.Run(f->now, [&] {
        if (Obj* w = weather::Instance.Get(); unity::Alive(w)) {
            s.sky.rain = static_cast<Rain>(std::clamp(weather::RainKind.Get(w), 0, weather::kHeavy));
            s.sky.snowing = weather::Snowing.Get(w);
            s.sky.wetness = Clamp01(weather::Wetness.Get(w));
            s.sky.wind = Clamp01(weather::Wind.Get(w));
        }
        if (unity::Alive(weather::SeasonsInstance())) s.sky.season = SeasonOf(weather::ActiveSeason());
    }, [&] { s.sky = {}; });
    f->rain = s.sky.rain;
    f->snowing = s.sky.snowing;
    f->wetness = s.sky.wetness;
    f->wind = s.sky.wind;
    f->season = s.sky.season;

    s.clock.Run(f->now, [&] {
        constexpr int64_t kHour = 36000000000;  // a tick is 100 ns
        const int64_t ofDay = clock::GetTimeOfDay().ticks % (24 * kHour);
        s.time.hour = static_cast<float>(static_cast<double>(ofDay) / static_cast<double>(kHour));
        s.time.night = clock::IsNight();
    }, [&] { s.time = {}; });
    f->hour = s.time.hour;
    f->night = s.time.night;
}

void Reset() {
    State& s = S();
    s.probe.Reset();
    s.probeAt = 0;
    s.room = Room::kNone;
    s.nextRay = 0;
    s.filled = false;
    s.openness = 1;
}

void ForgetForTest() {
    Reset();
    S() = State();
}

}  // namespace world
}  // namespace sc
