// The autopilot's command for the features of co-op, which nobody can try alone:
//
//   friend me                        what the game sends to others about the player
//   friend NAME METRES [SIDEWAYS]    a friend who is not there, in front of the player
//   friend NAME down|up|asleep|awake|cave|surface|gone
//
// The friend is an empty object with the script by which the game hangs a name
// over a real one, so the sign is the game's own. Everything the mod reads of a
// friend is made up (friends::Pretended); how it is read from the game's own
// state, `friend me` shows.
#include <algorithm>

#include "autopilot_tools.h"
#include "friends.h"
#include "log.h"

namespace sc::autopilot {
namespace {

SC_BINDINGS("autopilot: friends");
SC_CLASS(Tracker, "", "PlayerTracker");
SC_FIELD(TrackerInstance, Tracker, "static PlayerTracker _instance", Obj*);
SC_FIELD(NetPlayer, Tracker, "UnityEngine.GameObject NetPlayer", Obj*);
SC_CLASS(Link, "Sons.Multiplayer.Gui", "PlayerNameUiLink");
SC_FIELD(ElementId, Link, "System.String _uiElementId", Obj*);
SC_METHOD(SetPlayerName, Link, "System.Void SetPlayerName(System.String)", void(Obj*, Obj*));
SC_METHOD(SetPlayerColor, Link, "System.Void SetPlayerColor(UnityEngine.Color)", void(Obj*, Color));

constexpr int32_t kSomeCave = 2;  // AreaMask.CaveA
constexpr float kHeadHigh = 1.9f;

void LogFriend(const char* who, const friends::Friend& f) {
    LOGI("autopilot:   %s: name '%s', %s%s%s, area %d, at %s", who, f.name.c_str(), f.down ? "down" : "up",
         f.dead ? ", dead" : "", f.waitsToSleep ? ", waits to sleep" : "", f.area, At(f.position).c_str());
}

bool FriendCommand(const Args& a, const Frame& frame, const Step&) {
    auto& all = friends::Pretended();
    if (Same(a[0], "me")) {
        friends::Friend me;
        if (!friends::ReadOwn(frame, &me)) Fail("the game has no state of the player to send around");
        LogFriend("the player", me);
        return true;
    }
    if (a.size() < 2) Fail("friend NAME METRES, or what becomes of them");
    auto one = std::find_if(all.begin(), all.end(), [&](const friends::Friend& f) { return Same(f.name, a[0]); });
    const std::string word = Lower(a[1]);
    if (word.find_first_of("0123456789") == std::string::npos) {
        if (one == all.end()) Fail("no friend of this name");
        if (word == "down" || word == "up") one->down = word == "down";
        else if (word == "asleep" || word == "awake") one->waitsToSleep = word == "asleep";
        else if (word == "cave" || word == "surface") one->area = word == "cave" ? kSomeCave : 0;
        else if (word == "gone") {
            unity::Destroy(one->entity);
            all.erase(one);
        } else Fail("down, up, asleep, awake, cave, surface or gone");
        return true;
    }
    const Vec3 ahead = Normalized({frame.cameraForward.x, 0, frame.cameraForward.z});
    const float side = a.size() > 2 ? Number(a[2]) : 0;
    Vec3 at = frame.playerPos + ahead * Number(a[1]) + Vec3{ahead.z, 0, -ahead.x} * side;
    at = Ground(at, true) + Vec3{0, kHeadHigh, 0};
    if (one == all.end()) {
        unity::OwnObject object;
        Obj* go = object.Create(("sotf-complete friend " + a[0]).c_str());
        if (!go) Fail("no object to be the friend");
        Obj* tracker = unity::OrNull(TrackerInstance.Get());
        Obj* pattern = tracker ? unity::OrNull(NetPlayer.Get(tracker)) : nullptr;
        Obj* theirs = pattern ? unity::GetComponentInChildren(pattern, Link, true) : nullptr;
        if (theirs) {
            Obj* link = unity::AddComponent(go, Link);
            ElementId.Set(link, ElementId.Get(theirs));
            SetPlayerName(link, Str(a[0]));
            SetPlayerColor(link, {0.35f, 0.75f, 1, 1});
        } else {
            LOGW("autopilot:   the game has no pattern of another player here: %s has no sign", a[0].c_str());
        }
        friends::Friend f;
        f.name = a[0];
        f.entity = go;
        one = all.insert(all.end(), f);
    }
    unity::SetPosition(unity::TransformOf(one->entity), at);
    one->position = at;
    LogFriend("a friend", *one);
    return true;
}

}  // namespace

bool FriendsReady(std::string* error) { return friends::Ready(error) && sc_bindings.Resolve(error); }

std::vector<MoreCommand> FriendCommands() {
    return {{"friend", 1, 3, 10, true, &FriendCommand, "friend NAME METRES [SIDEWAYS], friend NAME STATE, friend me"}};
}

void ForgetFriends() {
    for (const friends::Friend& f : friends::Pretended())
        if (unity::Alive(f.entity)) unity::Destroy(f.entity);
    friends::Pretended().clear();
}

}  // namespace sc::autopilot
