// The autopilot's commands that stand in for a person: turning the view,
// pressing keys, going through the menus.
//
// A key is pressed inside the game's own input system, with the event that the
// engine otherwise makes out of a message of Windows. Windows never hears of
// it: no key can reach another program, open the start menu or switch away
// from the game, whatever a script says and whenever the window loses the
// focus. The game itself ignores such events while its window is not in front
// and lets go of every key when that happens.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>

#include "autopilot_script.h"
#include "autopilot_tools.h"
#include "bind.h"
#include "cinema_path.h"
#include "log.h"

namespace sc {

// Where a control lies in the state of all devices.
struct InputStateBlock {
    int32_t format;
    uint32_t byteOffset, bitOffset, sizeInBits;
};
SC_VALUE_TYPE(InputStateBlock, "UnityEngine.InputSystem.LowLevel.InputStateBlock", 16);

namespace autopilot {
namespace {

SC_BINDINGS("autopilot: input");

SC_CLASS(Keyboard, "UnityEngine.InputSystem", "Keyboard");
SC_METHOD(KeyboardNow, Keyboard, "static UnityEngine.InputSystem.Keyboard get_current()", Obj*());
SC_FIELD(Keys, Keyboard, "UnityEngine.InputSystem.Controls.KeyControl[] m_Keys", Obj*);
SC_CLASS(Mouse, "UnityEngine.InputSystem", "Mouse");
SC_METHOD(MouseNow, Mouse, "static UnityEngine.InputSystem.Mouse get_current()", Obj*());
SC_METHOD(LeftButton, Mouse, "UnityEngine.InputSystem.Controls.ButtonControl get_leftButton()", Obj*(Obj*));
SC_METHOD(RightButton, Mouse, "UnityEngine.InputSystem.Controls.ButtonControl get_rightButton()", Obj*(Obj*));
SC_METHOD(MiddleButton, Mouse, "UnityEngine.InputSystem.Controls.ButtonControl get_middleButton()", Obj*(Obj*));
SC_CLASS(Control, "UnityEngine.InputSystem", "InputControl");
SC_FIELD(StateBlock, Control, "UnityEngine.InputSystem.LowLevel.InputStateBlock m_StateBlock", InputStateBlock);
SC_CLASS(Device, "UnityEngine.InputSystem", "InputDevice");
SC_FIELD(DeviceId, Device, "System.Int32 m_DeviceId", int32_t);
SC_CLASS(EngineInput, "UnityEngineInternal.Input", "NativeInputSystem");
SC_METHOD(QueueInputEvent, EngineInput, "static System.Void QueueInputEvent(System.IntPtr)", void(const void*));
SC_METHOD(InputTime, EngineInput, "static System.Double get_currentTime()", double());
SC_CLASS(Application, "UnityEngine", "Application");
SC_METHOD(IsFocused, Application, "static System.Boolean get_isFocused()", bool());
// The numbers of UnityEngine.InputSystem.Key that the names below are made of.
SC_ENUM(kKeyA, "UnityEngine.InputSystem.Key.A", 15);
SC_ENUM(kKeyDigit1, "UnityEngine.InputSystem.Key.Digit1", 41);
SC_ENUM(kKeyDigit0, "UnityEngine.InputSystem.Key.Digit0", 50);
SC_ENUM(kKeyF1, "UnityEngine.InputSystem.Key.F1", 94);
SC_ENUM(kKeySpace, "UnityEngine.InputSystem.Key.Space", 1);
SC_ENUM(kKeyEnter, "UnityEngine.InputSystem.Key.Enter", 2);
SC_ENUM(kKeyTab, "UnityEngine.InputSystem.Key.Tab", 3);
SC_ENUM(kKeyLeftShift, "UnityEngine.InputSystem.Key.LeftShift", 51);
SC_ENUM(kKeyLeftCtrl, "UnityEngine.InputSystem.Key.LeftCtrl", 55);
SC_ENUM(kKeyEscape, "UnityEngine.InputSystem.Key.Escape", 60);
SC_ENUM(kKeyLeftArrow, "UnityEngine.InputSystem.Key.LeftArrow", 61);
SC_ENUM(kKeyRightArrow, "UnityEngine.InputSystem.Key.RightArrow", 62);
SC_ENUM(kKeyUpArrow, "UnityEngine.InputSystem.Key.UpArrow", 63);
SC_ENUM(kKeyDownArrow, "UnityEngine.InputSystem.Key.DownArrow", 64);
SC_ENUM(kKeyBackspace, "UnityEngine.InputSystem.Key.Backspace", 65);

SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(SetLookRotation, LocalPlayer,
          "static System.Void SetLookRotation(UnityEngine.Vector2, System.Boolean, System.Boolean)",
          void(Vec2, bool, bool));
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_METHOD(BoundsOf, Renderer, "UnityEngine.Bounds get_bounds()", Bounds(Obj*));

SC_CLASS(GameObject, "UnityEngine", "GameObject");
SC_METHOD(FindObject, GameObject, "static UnityEngine.GameObject Find(System.String)", Obj*(Obj*));
SC_CLASS(PauseMenu, "Sons.Gui", "PauseMenu");
SC_FIELD(PauseMenuNow, PauseMenu, "static Sons.Gui.PauseMenu _instance", Obj*);
SC_METHOD(PauseMenuOpen, PauseMenu, "static System.Boolean get_IsActive()", bool());
SC_METHOD(OpenPauseMenu, PauseMenu, "System.Void Open()", void(Obj*));
SC_METHOD(ClosePauseMenu, PauseMenu, "System.Void Close()", void(Obj*));

// ---- Keys

// UnityEngine.InputSystem.LowLevel.DeltaStateEvent: a few bytes of the state
// of a device have changed.
struct ChangeEvent {
    int32_t type;
    uint16_t size, device;
    double time;
    int32_t id;
    int32_t format;   // the device's
    uint32_t offset;  // from the start of the device's state
    uint8_t state[4];
};
static_assert(offsetof(ChangeEvent, time) == 8 && offsetof(ChangeEvent, format) == 20 &&
              offsetof(ChangeEvent, offset) == 24 && offsetof(ChangeEvent, state) == 28);
constexpr int32_t kChange = 'D' << 24 | 'L' << 16 | 'T' << 8 | 'A';

struct Key {
    std::string name;
    bool mouse;
    uint32_t offset;  // the byte in the device's state
    uint8_t bit;
};
std::vector<Key>& Down() {
    static auto* keys = new std::vector<Key>();
    return *keys;
}
auto FindDown(const std::string& name) {
    return std::find_if(Down().begin(), Down().end(), [&](const Key& k) { return k.name == name; });
}

// The number of a key in the game's keyboard; 0 when no script may press it.
int32_t KeyNumber(const std::string& name) {
    if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'z') return kKeyA + (name[0] - 'a');
    if (name.size() == 1 && name[0] >= '1' && name[0] <= '9') return kKeyDigit1 + (name[0] - '1');
    if (name == "0") return kKeyDigit0;
    if (name.size() >= 2 && name[0] == 'f')
        if (const auto n = ParseNumber(name.substr(1)); n && *n >= 1 && *n <= 12) return kKeyF1 + static_cast<int32_t>(*n) - 1;
    static const std::map<std::string, int32_t> kOthers = {
        {"space", kKeySpace}, {"enter", kKeyEnter}, {"tab", kKeyTab}, {"shift", kKeyLeftShift},
        {"ctrl", kKeyLeftCtrl}, {"escape", kKeyEscape}, {"left", kKeyLeftArrow}, {"right", kKeyRightArrow},
        {"up", kKeyUpArrow}, {"down", kKeyDownArrow}, {"backspace", kKeyBackspace}};
    const auto other = kOthers.find(name);
    return other == kOthers.end() ? 0 : other->second;
}

Key Locate(const std::string& name) {
    Obj* control = nullptr;
    Obj* device = nullptr;
    const bool mouse = name == "lmb" || name == "rmb" || name == "mmb";
    if (mouse) {
        device = MouseNow();
        if (device) control = (name == "lmb" ? LeftButton : name == "rmb" ? RightButton : MiddleButton)(device);
    } else {
        const int32_t number = KeyNumber(name);
        if (!number)
            Fail("\"" + name + "\" is not a key for scripts: a-z, 0-9, f1-f12, space, enter, tab, shift, ctrl, escape, "
                 "backspace, left, right, up, down, lmb, rmb, mmb");
        device = KeyboardNow();
        Obj* keys = device ? Keys.Get(device) : nullptr;
        if (static_cast<size_t>(number) <= Il2CppApi::Get().ArrayLength(keys))
            control = reinterpret_cast<Obj**>(Il2CppApi::Get().ArrayData(keys))[number - 1];
    }
    if (!control) Fail(std::string("the game has no ") + (mouse ? "mouse" : "keyboard"));
    const InputStateBlock at = StateBlock.Get(control), whole = StateBlock.Get(device);
    if (at.sizeInBits != 1 || at.byteOffset < whole.byteOffset) Fail("the key " + name + " is not a plain button");
    return {name, mouse, at.byteOffset - whole.byteOffset + at.bitOffset / 8,
            static_cast<uint8_t>(1u << at.bitOffset % 8)};
}

// Tells the game the byte this key lies in, with all keys of it that are down.
void Send(const Key& key) {
    Obj* device = key.mouse ? MouseNow() : KeyboardNow();
    if (!device) return;
    ChangeEvent e{};
    e.type = kChange;
    e.size = static_cast<uint16_t>(offsetof(ChangeEvent, state) + 1);
    e.device = static_cast<uint16_t>(DeviceId.Get(device));
    e.time = InputTime();
    e.format = StateBlock.Get(device).format;
    e.offset = key.offset;
    for (const Key& k : Down())
        if (k.mouse == key.mouse && k.offset == key.offset) e.state[0] |= k.bit;
    QueueInputEvent(&e);  // copied at once
}

void Release(const std::string& name) {
    const auto at = FindDown(name);
    if (at == Down().end()) return;
    const Key key = *at;
    Down().erase(at);
    Send(key);
}

bool PressKey(const Args& a, const Frame& f, const Step& s) {
    const std::string name = Lower(a[0]);
    if (a.size() > 1 && Same(a[1], "up")) {
        Release(name);
        return true;
    }
    const bool stays = a.size() > 1 && Same(a[1], "down");
    if (s.step == 0) {
        const Key key = Locate(name);
        const float seconds = stays || a.size() < 2 ? 0.1f : std::clamp(Number(a[1]), 0.05f, 60.0f);
        s.limit = seconds + 10;
        s.note = "the game's window is not in front, and then it takes no keys";
        if (!IsFocused()) return false;
        if (FindDown(name) == Down().end()) Down().push_back(key);
        Send(key);
        s.step = 1;
        s.retryAt = f.now + seconds;
        return stays;
    }
    if (FindDown(name) == Down().end()) Fail("the game's window went to the back while the key was down");
    if (f.now < s.retryAt) return false;
    Release(name);
    return true;
}

// ---- The view

float Turn(float degrees) { return std::remainder(degrees, 360.0f); }

// The middle of what can be seen of an object.
Vec3 MiddleOf(const Found& found) {
    Obj* renderer = unity::GetComponentInChildren(found.object, Renderer);
    return renderer ? BoundsOf(renderer).center : found.position;
}

constexpr const char* kLookUsage =
    "look YAW PITCH, look at X Y Z, look at here METRES [SIDEWAYS], look at built [NUMBER] [METRES HIGHER], "
    "look at CLASS [NUMBER]";

struct Aim {
    std::optional<Vec3> point;  // else the angles
    cinema::Angles angles, sent;
};
Aim aim;

void ReadAim(const Args& a, const Frame& f) {
    aim = {};
    if (!Same(a[0], "at")) {
        if (a.size() != 2) Fail(kLookUsage);
        aim.angles = {Number(a[0]), std::clamp(Number(a[1]), -89.0f, 89.0f), 0};
        return;
    }
    if (a.size() < 2) Fail(kLookUsage);
    const auto number = static_cast<size_t>(a.size() > 2 ? std::max(1.0f, Number(a[2])) : 1);
    if (Same(a[1], "built")) {
        Vec3 point{};
        if (!BuiltPoint(number, f.cameraPos, &point)) Fail("this script has not put up that many logs that still stand");
        if (a.size() > 3) point.y += Number(a[3]);
        aim.point = point;
    } else if (Same(a[1], "here")) {
        // The ground in front of the player, wherever that is.
        if (a.size() < 3) Fail(kLookUsage);
        const Vec3 forward = Normalized({f.cameraForward.x, 0, f.cameraForward.z});
        const float aside = a.size() > 3 ? Number(a[3]) : 0;
        aim.point = Ground(f.playerPos + forward * Number(a[2]) + Vec3{forward.z, 0, -forward.x} * aside, false);
    } else if (a.size() == 4) {
        aim.point = Vec3{Number(a[1]), Number(a[2]), Number(a[3])};
        return;
    } else {
        const auto list = Nearest(a[1], f.playerPos, number);
        if (list.size() < number) Fail("there are not that many near by");
        aim.point = MiddleOf(list[number - 1]);
        LOGI("autopilot:   %s", list[number - 1].name.c_str());
    }
    LOGI("autopilot:   at %s, %.1f m from the eyes", At(*aim.point).c_str(), Distance(*aim.point, f.cameraPos));
}

// The game turns the player's head and body itself, a little slowly, and the
// eyes move with the head: so it is told where to look, and told again by as
// much as it is off, until the crosshair is there.
bool Look(const Args& a, const Frame& f, const Step& s) {
    if (s.first) ReadAim(a, f);
    if (f.now < s.retryAt) return false;
    s.retryAt = f.now + 0.4;
    const cinema::Angles want = aim.point ? cinema::ToAngles(cinema::LookAt(f.cameraPos, *aim.point)) : aim.angles;
    const cinema::Angles now = cinema::ToAngles(f.cameraRot);
    const float yaw = Turn(want.yaw - now.yaw), pitch = want.pitch - now.pitch;
    // A degree of yaw is less and less the more the view points up or down.
    const float off = std::hypot(yaw * std::cos(want.pitch / 57.29578f), pitch);
    if (s.step > 0 && off < 0.25f) return true;
    s.note = "the view stays " + Fixed(off, 1) + " degrees off";
    aim.sent = s.step == 0 ? want : cinema::Angles{Turn(aim.sent.yaw + yaw), aim.sent.pitch + pitch, 0};
    ++s.step;
    // For the game, down is positive. The second argument blocks the mouse for
    // a moment, and with that it would keep the rotation it has now.
    SetLookRotation({-std::clamp(aim.sent.pitch, -89.0f, 89.0f), aim.sent.yaw}, false, false);
    return false;
}

// ---- Menus

constexpr const char* kOptions = "OptionsPanel/TitlePanel";
constexpr const char* kOptionsBack = "OptionsPanel/Panel/LeftAnchor/BackButton";

bool Shows(const char* path) { return unity::Alive(FindObject(Str(path))); }

bool Menu(const Args& a, const Frame& f, const Step& s) {
    static double again = 0;  // the next click, when the last one did nothing
    if (s.first) again = 0;
    if (f.now < s.retryAt) return false;
    s.retryAt = f.now + 0.5;  // every search goes through all objects
    const std::string what = Lower(a[0]);
    Obj* pause = f.InWorld() ? unity::OrNull(PauseMenuNow.Get()) : nullptr;
    if (what == "pause" || (what == "options" && f.InWorld())) {
        if (!f.InWorld()) Fail("there is no game to pause");
        s.note = "the game does not open its pause menu";
        if (!PauseMenuOpen()) {
            if (pause) OpenPauseMenu(pause);
            return false;
        }
        if (what == "pause") return true;
    }
    if (what == "options") {
        if (Shows(kOptions)) return true;
        s.note = "the options page does not open";
        // While its opening runs, the main menu swallows clicks.
        if (f.now >= again && PressButton("SettingsButton")) again = f.now + 4;
        return false;
    }
    if (what == "tab") {
        if (a.size() < 2) Fail("menu tab gameplay|display|graphics|audio|controls|mod");
        static const std::map<std::string, const char*> kTabs = {
            {"gameplay", "GameplayTitle"}, {"display", "DisplayTitle"}, {"graphics", "GraphicsTitle"},
            {"audio", "AudioTitle"}, {"controls", "ControlsTitle"}, {"mod", "SotfCompleteTitle"}};
        const auto tab = kTabs.find(Lower(a[1]));
        if (tab == kTabs.end()) Fail("the tabs are gameplay, display, graphics, audio, controls, mod");
        s.note = std::string("the options page is not open or has no ") + tab->second;
        return PressButton((std::string(kOptions) + "/" + tab->second).c_str());
    }
    if (what == "back") {
        if (Shows(kOptions)) {
            s.note = "the options page does not close";
            return PressButton(kOptionsBack);
        }
        if (!pause || !PauseMenuOpen()) Fail("no menu is open that this could leave");
        ClosePauseMenu(pause);
        return true;
    }
    Fail("menu pause, menu options, menu tab NAME, menu back");
}

}  // namespace

bool InputReady(std::string* error) { return sc_bindings.Resolve(error); }

std::vector<MoreCommand> InputCommands() {
    return {
        {"look", 2, 4, 8, true, &Look, kLookUsage},
        {"key", 1, 2, 10, false, &PressKey, "key NAME [SECONDS], key NAME down|up"},
        {"menu", 1, 2, 60, false, &Menu, "menu pause, menu options, menu tab NAME, menu back"},
    };
}

void LetGo() {
    while (!Down().empty()) Release(std::string(Down().back().name));
}

void KeepKeys() {
    if (Down().empty() || IsFocused()) return;
    LOGW("autopilot: the game's window is not in front: the keys are up");
    LetGo();
}

}  // namespace autopilot
}  // namespace sc
