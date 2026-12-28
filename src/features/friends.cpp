#include "friends.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "bind.h"
#include "unity.h"

namespace sc::friends {
namespace {

SC_BINDINGS("friends");
SC_CLASS(Tracker, "", "PlayerTracker");
SC_FIELD(TrackerInstance, Tracker, "static PlayerTracker _instance", Obj*);
SC_FIELD(Entities, Tracker, "System.Collections.Generic.List<BoltEntity> AllPlayerEntities", Obj*);
SC_CLASS(Entity, "", "BoltEntity");
SC_METHOD(IsAttached, Entity, "System.Boolean get_isAttached()", bool(Obj*));
SC_METHOD(IsOwner, Entity, "System.Boolean get_isOwner()", bool(Obj*));
SC_FIELD(Inner, Entity, "Bolt.Entity _entity", Obj*);
SC_CLASS(BoltInner, "Bolt", "Entity");
SC_FIELD(StateOf, BoltInner, "Bolt.IEntitySerializer Serializer", Obj*);
// The state is the serializer itself: Bolt makes one object that is both.
SC_CLASS(State, "", "PlayerState");
SC_METHOD(NameOf, State, "System.String get_name()", Obj*(Obj*));
SC_METHOD(Dying, State, "System.Int32 get_Dying()", int32_t(Obj*));
SC_METHOD(WaitsToSleep, State, "System.Boolean get_IsWaitingToSleep()", bool(Obj*));
SC_METHOD(CaveMask, State, "System.Int32 get_caveMask()", int32_t(Obj*));
SC_ENUM(kDying, "PlayerStats.DyingState.Dying", 1);
SC_ENUM(kDead, "PlayerStats.DyingState.Dead", 2);
SC_ENUM(kAllCaves, "Sons.Areas.AreaMask.AllCaves", 478);
SC_ENUM(kAllBunkers, "Sons.Areas.AreaMask.AllBunkers", 8257568);

constexpr double kEvery = 0.25;     // s between two readings
constexpr double kNameLasts = 5;    // s: a name is a new string every time it is asked for
constexpr size_t kLongName = 24;    // letters
constexpr float kCloseBy = 10;      // m

struct KnownName {
    int32_t id;
    double until;
    std::string text;
};

Party g_party;
std::vector<KnownName> g_names;
std::vector<Friend> g_pretended;
uint32_t g_world = 0;
double g_next = 0;

// A name goes into a line of the game's own, where "<size=500>" would be a
// command. Cut between two letters, never inside of one.
std::string Tame(const std::string& name) {
    std::string out;
    size_t letters = 0;
    for (size_t i = 0; i < name.size(); ++i) {
        const auto c = static_cast<unsigned char>(name[i]);
        const bool starts = (c & 0xC0) != 0x80;
        if (starts && letters == kLongName) {
            out += "...";
            break;
        }
        if (starts) ++letters;
        if (c == '<' || c == '>' || c < 0x20) continue;
        out += name[i];
    }
    return out;
}

const std::string& NameFor(int32_t id, Obj* state, double now) {
    auto it = std::find_if(g_names.begin(), g_names.end(), [&](const KnownName& k) { return k.id == id; });
    if (it == g_names.end()) it = g_names.insert(g_names.end(), {id, 0, {}});
    if (now >= it->until) {
        it->until = now + kNameLasts;
        if (Obj* text = NameOf(state)) it->text = Tame(Il2CppApi::Get().StringText(text));
    }
    return it->text;
}

bool Read(Obj* entity, double now, Friend* out) {
    if (!unity::Alive(entity) || !IsAttached(entity)) return false;
    Obj* inner = Inner.Get(entity);
    Obj* state = inner ? StateOf.Get(inner) : nullptr;
    if (!state || !State.Is(state)) return false;
    out->id = unity::InstanceId(entity);
    out->entity = entity;
    out->name = NameFor(out->id, state, now);
    out->position = unity::Position(unity::TransformOf(entity));
    const int32_t dying = Dying(state);
    out->down = dying == kDying;
    out->dead = dying == kDead;
    out->waitsToSleep = WaitsToSleep(state);
    out->area = CaveMask(state) & (kAllCaves | kAllBunkers);
    return true;
}

}  // namespace

bool Ready(std::string* error) { return unity::Ready(error) && sc_bindings.Resolve(error); }

void Forget() {
    g_party = {};
    g_names.clear();
    g_pretended.clear();
    g_world = 0;
    g_next = 0;
}

std::vector<Friend>& Pretended() { return g_pretended; }

bool ReadOwn(const Frame& frame, Friend* me) {
    Obj* own = frame.player ? unity::GetComponentInParent(frame.player, Entity) : nullptr;
    return own && Read(own, frame.now, me);
}

const Party& Now(const Frame& frame) {
    if (frame.world != g_world || !frame.InWorld()) {
        Forget();
        g_world = frame.world;
    }
    if (frame.now < g_next || !frame.InWorld()) return g_party;
    g_next = frame.now + kEvery;
    g_party.known = false;
    g_party.me = {};
    g_party.others.clear();
    if (frame.role == Role::kSingle && g_pretended.empty()) return g_party;
    Obj* tracker = unity::OrNull(TrackerInstance.Get());
    if (!ReadOwn(frame, &g_party.me)) g_party.me = {};
    Obj* own = g_party.me.entity;
    for (Friend one : g_pretended) {
        if (!unity::Alive(one.entity)) continue;
        one.id = unity::InstanceId(one.entity);
        one.position = unity::Position(unity::TransformOf(one.entity));
        g_party.others.push_back(std::move(one));
    }
    g_party.known = !g_party.others.empty();
    if (!tracker || frame.role == Role::kSingle) return g_party;
    // The host's list has the host in it, a guest's list has only the others.
    for (Obj* entity : unity::ListItems(Entities.Get(tracker))) {
        Friend one;
        // Who made an entity does not say whose player it is: a host may have made them all.
        // It only has to do when the player's own could not be found.
        if (entity == own || (!own && unity::Alive(entity) && IsOwner(entity))) continue;
        if (!Read(entity, frame.now, &one)) continue;
        if (std::any_of(g_party.others.begin(), g_party.others.end(), [&](const Friend& f) { return f.id == one.id; }))
            continue;
        g_party.others.push_back(std::move(one));
    }
    g_party.known = !g_party.others.empty();
    std::erase_if(g_names, [&](const KnownName& k) { return frame.now > k.until + 60; });
    return g_party;
}

bool SameArea(const Friend& a, const Friend& b) { return a.area == b.area; }

int Metres(float distance) {
    const float step = distance < 20 ? 1.0f : distance < 100 ? 5.0f : 10.0f;
    return static_cast<int>(std::lround(distance / step) * static_cast<long>(step));
}

Where WhereIs(const Frame& frame, const Party& party, const Friend& who) {
    // Without a word about the player's own place, the frame has to do.
    const bool below = party.me.id != 0 ? party.me.area != 0 : !frame.inOutsideWorld;
    if (party.me.id != 0 ? !SameArea(party.me, who) : (who.area != 0) != below) {
        if (who.area & kAllBunkers) return {"in a bunker", "в бункере"};
        if (who.area != 0) return {"in a cave", "в пещере"};
        return {"on the surface", "на поверхности"};
    }
    const Vec3 to = who.position - frame.playerPos;
    const float distance = Length(to);
    if (distance < kCloseBy) return {"close by", "совсем рядом"};
    // The angle on the ground between the view and the way: left is negative.
    const float along = frame.cameraForward.x * to.x + frame.cameraForward.z * to.z;
    const float right = frame.cameraForward.z * to.x - frame.cameraForward.x * to.z;
    const float side = std::abs(right), front = std::abs(along);
    const char *en = "ahead", *ru = "впереди";
    if (side > front) {
        en = right > 0 ? "to your right" : "to your left";
        ru = right > 0 ? "справа" : "слева";
    } else if (along < 0) {
        en = "behind you";
        ru = "позади";
    }
    char a[64], b[64];
    std::snprintf(a, sizeof(a), "%d m, %s", Metres(distance), en);
    std::snprintf(b, sizeof(b), "%d м, %s", Metres(distance), ru);
    return {a, b};
}

}  // namespace sc::friends
