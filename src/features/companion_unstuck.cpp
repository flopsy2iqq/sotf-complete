// Kelvin and Virginia get free when they are stuck.
//
// The game frees an actor that walks and gets nowhere, but it has two gaps. A
// companion who stands where there is no navigation mesh (a roof, a rock, the
// inside of a freshly built wall) cannot even start to walk; the game notices
// that for Kelvin only when he tries, and for Virginia never. And it tries
// once, at that moment: if a player is looking, nothing happens.
//
// This feature notices both and then calls the game's own rescue,
// VailActor.CheckSnapToNavMesh, again and again until it worked. That function
// does nothing while any player, on whatever computer, could see the
// companion, and otherwise puts them on the closest walkable ground. It does
// not look at where they will appear, so that is checked here, and a place
// that is far away is not taken. Runs on the host; guests see what they always
// see, a companion who came along.
#include "feature.h"

namespace sc {

struct GraphMask {
    int32_t value;
};
SC_VALUE_TYPE(GraphMask, "Pathfinding.GraphMask", 4);

namespace {

SC_BINDINGS("companion_unstuck");
SC_ENUM(kKelvin, "Sons.Ai.Vail.VailActorTypeId.Robby", 9);
SC_ENUM(kVirginia, "Sons.Ai.Vail.VailActorTypeId.Virginia", 10);
SC_CLASS(ActorManager, "Sons.Ai.Vail", "VailActorManager");
SC_FIELD(ManagerInstance, ActorManager, "static Sons.Ai.Vail.VailActorManager _instance", Obj*);
SC_FIELD(ActiveActors, ActorManager, "System.Collections.Generic.List<Sons.Ai.Vail.VailActor> _activeActors", Obj*);
SC_CLASS(Actor, "Sons.Ai.Vail", "VailActor");
SC_FIELD(TypeOf, Actor, "Sons.Ai.Vail.VailActorTypeId _id", int32_t);
SC_FIELD(WorldActor, Actor, "Sons.Ai.Vail.WorldSimActor _worldSimActor", Obj*);
SC_FIELD(MoveStateOf, Actor, "Sons.Ai.Vail.VailActor.MoveState _moveState", Obj*);
SC_FIELD(HasPath, Actor, "System.Boolean _hasPath", bool);
SC_FIELD(AnimatorSpeed, Actor, "System.Single _currentAnimatorSpeed", float);
SC_FIELD(UsesNavMesh, Actor, "System.Boolean _useNavMesh", bool);
SC_FIELD(OnRaft, Actor, "System.Boolean _isOnRaft", bool);
SC_FIELD(InCart, Actor, "Sons.Ai.Vail.StimuliTypes.GolfCartStimuli _golfCartStimuli", Obj*);
SC_FIELD(Injured, Actor, "System.Boolean _robbyInjured", bool);
SC_FIELD(NoRootMotion, Actor, "System.Boolean _noRootMotion", bool);
SC_FIELD(Snapping, Actor, "System.Boolean _snapToTargetActive", bool);
SC_METHOD(GraphMaskOf, Actor, "Pathfinding.GraphMask GetNavGraphMask()", GraphMask(Obj*));
SC_METHOD(Rescue, Actor, "System.Void CheckSnapToNavMesh()", void(Obj*));
SC_CLASS(MoveState, "Sons.Ai.Vail", "VailActor.MoveState");
SC_FIELD(PositionOf, MoveState, "UnityEngine.Vector3 _position", Vec3);
SC_FIELD(MoveMode, MoveState, "Sons.Ai.Vail.VailActor.VailMoveMode _moveMode", int32_t);
SC_ENUM(kOnFoot, "Sons.Ai.Vail.VailActor.VailMoveMode.Ground", 1);
SC_CLASS(WorldSimActor, "Sons.Ai.Vail", "WorldSimActor");
SC_METHOD(IsLiving, WorldSimActor, "System.Boolean IsLiving()", bool(Obj*));
SC_CLASS(AiUtilities, "Sons.Ai", "AiUtilities");
SC_METHOD(IsNearNavMesh, AiUtilities,
          "static System.Boolean IsNearNavMesh(UnityEngine.Vector3, System.Single, Pathfinding.GraphMask, System.Single)",
          bool(Vec3, float, GraphMask, float));
SC_METHOD(ClosestGround, AiUtilities,
          "static UnityEngine.Vector3 GetClosestNavMeshPoint(UnityEngine.Vector3, Pathfinding.GraphMask, System.Single, "
          "System.Boolean&, System.Boolean)",
          Vec3(Vec3, GraphMask, float, bool*, bool));
SC_CLASS(PlayerLocation, "Endnight.Utilities", "PlayerLocation");
SC_METHOD(AnyoneSees, PlayerLocation,
          "static System.Boolean IsInPlayerView(UnityEngine.Vector3, System.Single, System.Single)",
          bool(Vec3, float, float));

constexpr float kMoved = 1.0f;       // metres: further than this is progress
constexpr float kReach = 2.5f;       // metres from walkable ground that still count as standing on it
constexpr float kReachUp = 1.5f;
constexpr float kFarthest = 40;      // metres: help that is further away is no help
constexpr float kSeenFrom = 56;      // metres, as in the game's own rescue: from here on nobody sees it
constexpr float kAlwaysSeen = 16;    // and this close everybody does, also with their back to it
constexpr double kTryAgain = 5;      // seconds between two tries of the rescue

class CompanionUnstuck final : public Feature {
public:
    CompanionUnstuck()
        : Feature({.id = "companion_unstuck",
                   .section = "world",
                   .kind = Kind::kHost,
                   .mode = Mode::kOn,
                   .title = {"Companions get unstuck", "Спутники не застревают"},
                   .help = {"Kelvin or Virginia, stuck for a while, is put on the closest free ground when nobody looks",
                            "Застрявшие Кельвин и Вирджиния попадают на ближайшую свободную землю, когда никто не смотрит"},
                   .interval = 0.5f,
                   .bindings = &sc_bindings}) {}

    Option<float> seconds{this, "seconds", 20, 8, 120,
                          {"After how many seconds in one spot", "Через сколько секунд на одном месте"}};

    void Tick(const Frame& frame) override {
        if (frame.gameDt <= 0) return;  // paused
        Obj* manager = ManagerInstance.Get();
        if (!unity::Alive(manager)) return;
        Obj* kelvin = nullptr;
        Obj* virginia = nullptr;
        for (Obj* actor : unity::ListItems(ActiveActors.Get(manager))) {
            const int32_t type = actor ? TypeOf.Get(actor) : 0;
            if (type == kKelvin) kelvin = actor;
            if (type == kVirginia) virginia = actor;
        }
        Watch(frame, kelvin_, kelvin);
        Watch(frame, virginia_, virginia);
    }

    void Reset() override {
        kelvin_ = {"Kelvin"};
        virginia_ = {"Virginia"};
    }

private:
    struct Companion {
        const char* name;
        Vec3 spot{};         // where the clock started
        float stuck = 0;     // seconds of reasons to be freed, in this spot
        double tryAt = 0;
        bool tried = false;
    };

    static bool CanBeStuck(Obj* actor, Obj* move) {
        return move && UsesNavMesh.Get(actor) && MoveMode.Get(move) == kOnFoot && !OnRaft.Get(actor) &&
               !unity::Alive(InCart.Get(actor)) && !Injured.Get(actor) && !NoRootMotion.Get(actor) &&
               !Snapping.Get(actor) && WorldActor.Get(actor) && IsLiving(WorldActor.Get(actor));
    }

    void Watch(const Frame& frame, Companion& c, Obj* actor) {
        Obj* move = unity::Alive(actor) ? MoveStateOf.Get(actor) : nullptr;
        if (!CanBeStuck(actor, move)) {
            c.stuck = 0;
            c.tried = false;
            return;
        }
        const Vec3 at = PositionOf.Get(move);
        if (Distance(at, c.spot) > kMoved) {
            if (c.tried) LOGI("%s: %s was stuck at %.0f %.0f %.0f and is free again", Id(), c.name, c.spot.x, c.spot.y, c.spot.z);
            c.spot = at;
            c.stuck = 0;
            c.tried = false;
            return;
        }
        const bool walksInPlace = HasPath.Get(actor) && AnimatorSpeed.Get(actor) > 0.1f;
        const bool stuck = walksInPlace || !IsNearNavMesh(at, kReach, GraphMaskOf(actor), kReachUp);
        c.stuck = stuck ? c.stuck + frame.gameDt : 0;
        if (c.stuck < seconds || frame.now < c.tryAt) return;
        c.tryAt = frame.now + kTryAgain;
        bool found = false;
        const Vec3 to = ClosestGround(at, GraphMaskOf(actor), kFarthest, &found, false);
        if (!found || Distance(at, to) > kFarthest || AnyoneSees(to, kSeenFrom, kAlwaysSeen)) return;
        c.tried = true;
        Rescue(actor);
    }

    Companion kelvin_{"Kelvin"}, virginia_{"Virginia"};
};
SC_FEATURE(CompanionUnstuck);

}  // namespace
}  // namespace sc
