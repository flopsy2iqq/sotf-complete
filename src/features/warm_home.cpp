// A fire warms the closed room around it.
//
// The game knows two kinds of warmth for the player's own body: standing in the
// small volume of a burning fire (30 to 90 degrees), and a sealed room, which
// only softens the cold of the season. A fire on the other side of a small
// cabin therefore does nothing. This feature tells the game's own temperature
// code that the player stands in a volume of a comfortable warmth while a fire
// burns in the same closed room.
//
// It is only this player's body: the values live in PlayerStats of this
// computer and are never saved. A volume of the game always wins.
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("warm_home");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(Stats, LocalPlayer, "static PlayerStats get_Stats()", Obj*());
SC_CLASS(PlayerStats, "", "PlayerStats");
SC_FIELD(AirOutside, PlayerStats, "System.Single _ambientAirTemperature", float);
SC_FIELD(VolumeWarmth, PlayerStats, "System.Single _temperatureModifierVolumeTemperature", float);
SC_FIELD(InVolume, PlayerStats, "System.Boolean _insideTemperatureModifierVolume", bool);
SC_METHOD(Stayed, PlayerStats, "System.Void OnStayedTemperatureVolume(System.Single)", void(Obj*, float));
SC_METHOD(Exited, PlayerStats, "System.Void OnExitedTemperatureVolume(System.Single)", void(Obj*, float));

// Every burning fire has one; it is switched off with the fire, and its
// collider, a trigger, with it.
SC_CLASS(HeatVolume, "Sons.Atmosphere", "TemperatureModifierVolume");
SC_FIELD(HeatOf, HeatVolume, "System.Single _temperature", float);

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
SC_FIELD(Neighbours, RoomClass, "System.Collections.Generic.List<Construction.SuperStructure.Room> Connexions", Obj*);

constexpr float kFireHeat = 25;   // a volume at least this warm is a fire
constexpr float kNear = 30;       // metres: a fire further away is not in this room
constexpr double kLookEvery = 2;  // seconds
constexpr int32_t kMostTriggers = 1024;
constexpr size_t kPerTick = 128;

bool Inside(const Bounds& b, Vec3 p, float margin) {
    return std::fabs(p.x - b.center.x) <= b.extents.x + margin && std::fabs(p.y - b.center.y) <= b.extents.y + margin &&
           std::fabs(p.z - b.center.z) <= b.extents.z + margin;
}

class WarmHome final : public Feature {
public:
    WarmHome()
        : Feature({.id = "warm_home",
                   .section = "world",
                   .kind = Kind::kSelf,
                   .mode = Mode::kOn,
                   .title = {"A fire warms the house", "Костёр греет дом"},
                   .help = {"A burning fire warms the whole closed room, not only the spot next to it",
                            "Горящий костёр греет всю закрытую комнату, а не только место рядом с ним"},
                   .interval = 0.25f,
                   .bindings = &sc_bindings}) {}

    Option<float> sealed{this, "sealed_degrees", 20, 5, 30,
                         {"Warmth of a sealed room with a fire, in degrees", "Тепло в закрытой комнате с огнём, в градусах"}};
    Option<float> draughty{this, "open_door_degrees", 12, 0, 30,
                           {"Warmth while a door or a window is open", "Тепло, пока открыта дверь или окно"}};

    void Tick(const Frame& frame) override {
        LookForFires(frame);
        Obj* stats = unity::OrNull(Stats());
        if (stats != stats_.Get()) {  // a new body after loading or dying: nothing of ours is on it
            stats_.Set(stats);
            holding_ = false;
        }
        if (!stats) return;
        // The game writes its own warmth on every frame spent in a volume. If
        // something else stands there now, a real fire has taken over.
        if (holding_ && InVolume.Get(stats) && !SameValue(VolumeWarmth.Get(stats), written_)) holding_ = false;
        if (!holding_ && InVolume.Get(stats)) return;

        const float warmth = Warmth(frame);
        // Never colder than the air: a house does not cool in summer.
        if (warmth <= 0 || AirOutside.Get(stats) >= warmth) return LetGo(stats);
        Stayed(stats, warmth);
        written_ = warmth;
        if (!holding_ && !said_) {
            LOGI("%s: a fire in this room keeps it at %.0f degrees, outside it is %.0f", Id(), warmth,
                 AirOutside.Get(stats));
            said_ = true;
        }
        holding_ = true;
    }

    void Reset() override {
        if (Obj* stats = stats_.Get(); unity::Alive(stats)) LetGo(stats);
        stats_.Reset();
        holding_ = said_ = false;
        known_.clear();
        around_ = unity::Overlap(kMostTriggers);
        found_ = {};
        lookAt_ = 0;
    }

private:
    struct Fire {
        ManagedRef volume;
        int32_t id;
    };

    // Only in a closed room, for only there a fire counts. The triggers around
    // the player, some hundred of them in a large base, a part per tick.
    void LookForFires(const Frame& frame) {
        if (frame.room != Room::kSealed && frame.room != Room::kWalls) return;
        if (found_.empty()) {
            if (frame.now < lookAt_) return;
            lookAt_ = frame.now + kLookEvery;
            if (!mask_) mask_ = unity::LayerMaskOf({"BasicTrigger"});
            found_ = around_.Sphere(frame.playerPos, radius_, mask_, true);
            // Too many to see them all: next time only those that are closer.
            radius_ = found_.size() == static_cast<size_t>(kMostTriggers) ? std::max(radius_ / 2, 5.0f) : kNear;
        }
        const size_t n = std::min(found_.size(), kPerTick);
        for (Obj* collider : found_.first(n))
            if (unity::Alive(collider))
                if (Obj* volume = unity::GetComponent(collider, HeatVolume)) Take(volume);
        found_ = found_.subspan(n);
    }

    void Take(Obj* volume) {
        if (HeatOf.Get(volume) < kFireHeat) return;
        const int32_t id = unity::InstanceId(volume);
        for (const Fire& fire : known_)
            if (fire.id == id) return;
        Fire fire{{}, id};
        fire.volume.Set(volume);
        known_.push_back(std::move(fire));
    }

    void LetGo(Obj* stats) {
        if (holding_ && InVolume.Get(stats) && SameValue(VolumeWarmth.Get(stats), written_)) Exited(stats, written_);
        holding_ = false;
    }

    // What the room around the player should feel like; 0 when it is no warm room.
    float Warmth(const Frame& frame) {
        if (frame.room != Room::kSealed && frame.room != Room::kWalls) return 0;
        const Vec3 body = Lerp(frame.playerPos, frame.cameraPos, 0.6f);
        Obj* manager = ManagerInstance.Get();
        if (!unity::Alive(manager)) return 0;
        for (Obj* structure : unity::ListItems(AllStructures.Get(manager))) {
            if (!structure || !Inside(StructureBounds.Get(structure), body, 1.0f)) continue;
            Obj* room = nullptr;
            if (!IsWithinAnyRoom(structure, body, &room) || !room) continue;
            if (FireIn(structure, room, body)) return frame.room == Room::kSealed ? sealed : draughty;
        }
        return 0;
    }

    bool FireIn(Obj* structure, Obj* room, Vec3 body) {
        for (size_t i = 0; i < known_.size();) {
            Obj* volume = known_[i].volume.Get();
            if (!unity::Alive(volume)) {
                known_[i] = std::move(known_.back());
                known_.pop_back();
                continue;
            }
            ++i;
            if (!unity::Enabled(volume) || !unity::IsActive(volume)) continue;  // burnt down
            const Vec3 at = unity::Position(unity::TransformOf(volume)) + Vec3{0, 0.5f, 0};
            if (SqrDistance(at, body) > kNear * kNear) continue;
            Obj* other = nullptr;
            if (!IsWithinAnyRoom(structure, at, &other) || !other) continue;
            if (other == room) return true;
            for (Obj* next : unity::ListItems(Neighbours.Get(room)))
                if (next == other) return true;
        }
        return false;
    }

    unity::Overlap around_{kMostTriggers};
    std::span<Obj* const> found_;  // what is left of the last look, in around_
    float radius_ = kNear;
    double lookAt_ = 0;
    int32_t mask_ = 0;
    std::vector<Fire> known_;
    ManagedRef stats_;
    float written_ = 0;
    bool holding_ = false, said_ = false;
};
SC_FEATURE(WarmHome);

}  // namespace
}  // namespace sc
