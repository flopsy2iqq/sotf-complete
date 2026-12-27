// Nobody wakes up in the middle of a crowd.
//
// After being knocked out a player wakes up at the closest "death marker". On
// the surface there are 49 spots with eight or nine of them each, some 300 m
// apart; a cave has one spot per section. The game skips a marker that is
// occupied by somebody else's wake-up scene, and nothing else. The server
// chooses, for itself and for every guest.
//
// This feature marks a place as occupied while a group of enemies is near it,
// so the game takes the next closest one by its own rules. It never takes the
// last free place of a kind and group, so the only spot of a cave section stays
// as it is. It never moves or removes an enemy, and gives every mark back. The
// mark is not part of a save.
#include <algorithm>
#include <array>
#include <vector>

#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("fair_respawn");
SC_CLASS(Simulation, "Sons.Ai.Vail", "VailWorldSimulation");
SC_FIELD(SimulationInstance, Simulation, "static Sons.Ai.Vail.VailWorldSimulation _instance", Obj*);
SC_FIELD(Actors, Simulation, "System.Collections.Generic.List<Sons.Ai.Vail.WorldSimActor> _actors", Obj*);
SC_CLASS(Actor, "Sons.Ai.Vail", "WorldSimActor");
SC_FIELD(ActorType, Actor, "Sons.Ai.Vail.VailActorTypeId _typeId", int32_t);
SC_FIELD(ActorPosition, Actor, "UnityEngine.Vector3 _position", Vec3);
SC_METHOD(IsLiving, Actor, "System.Boolean IsLiving()", bool(Obj*));
SC_CLASS(Types, "Sons.Ai.Vail", "VailTypes");
SC_METHOD(ClassOf, Types, "static Sons.Ai.Vail.VailActorClassId GetActorClass(Sons.Ai.Vail.VailActorTypeId)",
          int32_t(int32_t));
SC_ENUM(kCannibal, "Sons.Ai.Vail.VailActorClassId.Cannibal", 1);
SC_ENUM(kCreepy, "Sons.Ai.Vail.VailActorClassId.Creepy", 2);

// Every group of markers registers itself, those of caves when they are loaded.
SC_CLASS(Cutscene, "Sons.Cutscenes", "PlayerDeathCutsceneBase");
SC_FIELD(Registered, Cutscene,
         "static System.Collections.Generic.HashSet<Sons.Cutscenes.DeathMarkerGroup> _registeredMarkerGroups", Obj*);
SC_CLASS(MarkerGroup, "Sons.Cutscenes", "DeathMarkerGroup");
SC_FIELD(Markers, MarkerGroup,
         "System.Collections.Generic.List<Sons.Cutscenes.PlayerDeathCutsceneMarker> _markers", Obj*);
SC_CLASS(Marker, "Sons.Cutscenes", "PlayerDeathCutsceneMarker");
SC_FIELD(MarkerKind, Marker, "DeathCutsceneType _deathCutsceneType", int32_t);
SC_FIELD(Occupied, Marker, "System.Boolean _isOccupied", bool);

constexpr size_t kMarkersPerTick = 40;
constexpr size_t kGroupsPerTick = 4;
constexpr double kGroupsEvery = 5;  // seconds between two looks at the groups

class FairRespawn final : public Feature {
public:
    FairRespawn()
        : Feature({.id = "fair_respawn",
                   .section = "world",
                   .kind = Kind::kHost,
                   .mode = Mode::kOn,
                   .title = {"No waking up among enemies", "Не просыпаться среди врагов"},
                   .help = {"After being knocked out above ground nobody wakes up next to a group of enemies, but at the "
                            "next closest place, some 300 m on",
                            "После нокаута на поверхности никто не очнётся рядом с группой врагов: берётся следующее "
                            "ближайшее место, метрах в 300"},
                   .interval = 0.1f,
                   .bindings = &sc_bindings}) {
        class_.fill(-1);
    }

    Option<float> radius{this, "radius", 35, 10, 80,
                         {"How close enemies count, in metres", "На каком расстоянии считать врагов, в метрах"}};
    Option<int> enemies{this, "enemies", 2, 1, 10,
                        {"From how many enemies on a place is avoided", "Со скольких врагов место обходится"}};

    void Tick(const Frame& frame) override {
        LookAtGroups(frame.now);
        if (places_.empty()) return;
        if (next_ >= places_.size()) {  // a pass is done: look where the enemies are now
            if (frame.now < passAt_) return;
            passAt_ = frame.now + 2;
            next_ = 0;
            // Places of caves that were unloaded; they come again with their group.
            std::erase_if(places_, [](const Place& place) { return !unity::Alive(place.marker.Get()); });
            FindEnemies();
        }
        for (size_t n = 0; n < kMarkersPerTick && next_ < places_.size(); ++n, ++next_) Check(places_[next_]);
    }

    void Reset() override {
        for (Place& place : places_) Free(place);
        places_.clear();
        crowd_.clear();
        nextGroup_ = 0;
        groupsAt_ = 0;
        next_ = 0;
        passAt_ = 0;
        said_ = false;
    }

private:
    struct Place {
        ManagedRef marker;
        int32_t id, group, kind;
        Vec3 at;
        bool held = false;     // occupied by us
        bool crowded = false;  // when it was last looked at
    };

    void LookAtGroups(double now) {
        if (nextGroup_ == 0 && now < groupsAt_) return;
        const auto groups = unity::SetSlots(Registered.Get());
        for (size_t n = 0; n < kGroupsPerTick && nextGroup_ < groups.size(); ++n, ++nextGroup_)
            if (Obj* group = groups[nextGroup_].item; unity::Alive(group)) Take(group);
        if (nextGroup_ < groups.size()) return;
        nextGroup_ = 0;
        groupsAt_ = now + kGroupsEvery;
    }

    void Take(Obj* group) {
        const int32_t groupId = unity::InstanceId(group);
        for (Obj* marker : unity::ListItems(Markers.Get(group))) {
            if (!unity::Alive(marker)) continue;
            const int32_t id = unity::InstanceId(marker);
            if (std::any_of(places_.begin(), places_.end(), [&](const Place& p) { return p.id == id; })) continue;
            Place place{{}, id, groupId, MarkerKind.Get(marker), unity::Position(unity::TransformOf(marker))};
            place.marker.Set(marker);
            places_.push_back(std::move(place));
        }
    }

    bool IsEnemy(int32_t type) {
        if (type < 0 || type >= static_cast<int32_t>(class_.size())) return false;
        if (class_[type] < 0) class_[type] = static_cast<int8_t>(ClassOf(type));
        return class_[type] == kCannibal || class_[type] == kCreepy;
    }

    void FindEnemies() {
        crowd_.clear();
        Obj* simulation = SimulationInstance.Get();
        if (!unity::Alive(simulation)) return;
        for (Obj* actor : unity::ListItems(Actors.Get(simulation)))
            if (actor && IsEnemy(ActorType.Get(actor)) && IsLiving(actor)) crowd_.push_back(ActorPosition.Get(actor));
    }

    bool Crowded(Vec3 at) const {
        const float r2 = radius * radius;
        int count = 0;
        for (Vec3 enemy : crowd_)
            if (SqrDistance(enemy, at) < r2 && ++count >= enemies) return true;
        return false;
    }

    // Another place of this kind in the same area stays free, and is quiet too.
    bool HasBetter(const Place& place) const {
        for (const Place& other : places_) {
            if (&other == &place || other.held || other.group != place.group || other.kind != place.kind) continue;
            Obj* marker = other.marker.Get();
            if (!other.crowded && unity::Alive(marker) && !Occupied.Get(marker)) return true;
        }
        return false;
    }

    void Check(Place& place) {
        Obj* marker = place.marker.Get();
        if (!unity::Alive(marker)) return;
        if (place.held && !Occupied.Get(marker)) place.held = false;  // the game cleared it
        place.crowded = Crowded(place.at);
        if (place.held) {
            if (!place.crowded || !HasBetter(place)) Free(place);
            return;
        }
        if (!place.crowded || Occupied.Get(marker) || !HasBetter(place)) return;
        Occupied.Set(marker, true);
        place.held = true;
        if (said_) return;
        LOGI("%s: watching %zu places; the first one with %d or more enemies within %.0f m is passed over", Id(),
             places_.size(), static_cast<int>(enemies), static_cast<float>(radius));
        said_ = true;
    }

    void Free(Place& place) {
        if (Obj* marker = place.marker.Get(); place.held && unity::Alive(marker)) Occupied.Set(marker, false);
        place.held = false;
    }

    size_t nextGroup_ = 0;
    double groupsAt_ = 0;
    std::vector<Place> places_;
    std::vector<Vec3> crowd_;
    std::array<int8_t, 128> class_;  // of a type of actor; -1 not asked yet
    size_t next_ = 0;
    double passAt_ = 0;
    bool said_ = false;
};
SC_FEATURE(FairRespawn);

}  // namespace
}  // namespace sc
