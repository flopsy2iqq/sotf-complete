#include "handy_keys.h"

#include <cstring>
#include <iterator>

#include "bind.h"
#include "log.h"
#include "settings.h"
#include "ui_kit.h"
#include "unity.h"

namespace sc::handy {
namespace {

SC_BINDINGS("handy: keys");
SC_CLASS(Keyboard, "UnityEngine.InputSystem", "Keyboard");
SC_METHOD(KeyboardNow, Keyboard, "static UnityEngine.InputSystem.Keyboard get_current()", Obj*());
SC_FIELD(Keys, Keyboard, "UnityEngine.InputSystem.Controls.KeyControl[] m_Keys", Obj*);
SC_CLASS(Mouse, "UnityEngine.InputSystem", "Mouse");
SC_METHOD(MouseNow, Mouse, "static UnityEngine.InputSystem.Mouse get_current()", Obj*());
SC_METHOD(BackButton, Mouse, "UnityEngine.InputSystem.Controls.ButtonControl get_backButton()", Obj*(Obj*));
SC_METHOD(ForwardButton, Mouse, "UnityEngine.InputSystem.Controls.ButtonControl get_forwardButton()", Obj*(Obj*));
SC_CLASS(Button, "UnityEngine.InputSystem.Controls", "ButtonControl");
SC_METHOD(IsPressed, Button, "System.Boolean get_isPressed()", bool(Obj*));
SC_CLASS(InputSystem, "Sons.Input", "InputSystem");
SC_METHOD(GetState, InputSystem, "static System.Boolean GetState(TheForest.Utils.InputState)", bool(int32_t));
SC_CLASS(Hud, "", "HudGui");
SC_FIELD(HudInstance, Hud, "static HudGui _instance", Obj*);
SC_FIELD(Messages, Hud, "UnityEngine.Transform _taskMessagesContainer", Obj*);
SC_METHOD(Display, Hud, "System.Void DisplayGeneralMessage(System.String, System.Single, ItemUiData)",
          void(Obj*, Obj*, float, Obj*));

SC_ENUM(kF, "UnityEngine.InputSystem.Key.F", 20);
SC_ENUM(kH, "UnityEngine.InputSystem.Key.H", 22);
SC_ENUM(kJ, "UnityEngine.InputSystem.Key.J", 24);
SC_ENUM(kK, "UnityEngine.InputSystem.Key.K", 25);
SC_ENUM(kN, "UnityEngine.InputSystem.Key.N", 28);
SC_ENUM(kO, "UnityEngine.InputSystem.Key.O", 29);
SC_ENUM(kU, "UnityEngine.InputSystem.Key.U", 35);
SC_ENUM(kY, "UnityEngine.InputSystem.Key.Y", 39);
SC_ENUM(kComma, "UnityEngine.InputSystem.Key.Comma", 7);
SC_ENUM(kPeriod, "UnityEngine.InputSystem.Key.Period", 8);
SC_ENUM(kUp, "UnityEngine.InputSystem.Key.UpArrow", 63);
SC_ENUM(kDown, "UnityEngine.InputSystem.Key.DownArrow", 64);
SC_ENUM(kLeft, "UnityEngine.InputSystem.Key.LeftArrow", 61);
SC_ENUM(kRight, "UnityEngine.InputSystem.Key.RightArrow", 62);
SC_ENUM(kHome, "UnityEngine.InputSystem.Key.Home", 68);
SC_ENUM(kEnd, "UnityEngine.InputSystem.Key.End", 69);
SC_ENUM(kPageUp, "UnityEngine.InputSystem.Key.PageUp", 67);
SC_ENUM(kPageDown, "UnityEngine.InputSystem.Key.PageDown", 66);
SC_ENUM(kInsert, "UnityEngine.InputSystem.Key.Insert", 70);
SC_ENUM(kDelete, "UnityEngine.InputSystem.Key.Delete", 71);
SC_ENUM(kCapsLock, "UnityEngine.InputSystem.Key.CapsLock", 72);

// Who has the keys instead of the world.
SC_ENUM(kLocked, "TheForest.Utils.InputState.Locked", 0);
SC_ENUM(kMenu, "TheForest.Utils.InputState.Menu", 1);
SC_ENUM(kInventory, "TheForest.Utils.InputState.Inventory", 3);
SC_ENUM(kChat, "TheForest.Utils.InputState.Chat", 4);
SC_ENUM(kBook, "TheForest.Utils.InputState.Book", 5);
SC_ENUM(kGrabBag, "TheForest.Utils.InputState.GrabBag", 7);
SC_ENUM(kConsole, "TheForest.Utils.InputState.Console", 8);
SC_ENUM(kTextInput, "TheForest.Utils.InputState.TextInput", 9);
SC_ENUM(kGameOver, "TheForest.Utils.InputState.GameOver", 14);
SC_ENUM(kFirstDeath, "TheForest.Utils.InputState.FirstDeath", 15);
SC_ENUM(kInputBinding, "TheForest.Utils.InputState.InputBinding", 16);
SC_ENUM(kModalDialog, "TheForest.Utils.InputState.ModalDialog", 17);
SC_ENUM(kCutscene, "TheForest.Utils.InputState.Cutscene", 18);

constexpr int32_t kMouseBack = -1, kMouseForward = -2;

struct Named {
    const char* name;
    int32_t key;
};
constexpr Named kFree[] = {
    {"F", kF},         {"H", kH},       {"J", kJ},           {"K", kK},           {"N", kN},
    {"O", kO},         {"U", kU},       {"Y", kY},           {"Comma", kComma},   {"Period", kPeriod},
    {"Up", kUp},       {"Down", kDown}, {"Left", kLeft},     {"Right", kRight},   {"Home", kHome},
    {"End", kEnd},     {"PageUp", kPageUp}, {"PageDown", kPageDown}, {"Insert", kInsert}, {"Delete", kDelete},
    {"CapsLock", kCapsLock}, {"Mouse4", kMouseBack}, {"Mouse5", kMouseForward}, {"none", 0},
};

Obj* ControlOf(int32_t key) {
    if (key < 0) {
        Obj* mouse = MouseNow();
        return !mouse ? nullptr : key == kMouseBack ? BackButton(mouse) : ForwardButton(mouse);
    }
    Obj* keyboard = key > 0 ? KeyboardNow() : nullptr;
    const auto keys = unity::ArrayItems(keyboard ? Keys.Get(keyboard) : nullptr);
    const auto at = static_cast<size_t>(key - 1);  // Key.None has no place
    return at < keys.size() ? keys[at] : nullptr;
}

}  // namespace

bool KeysReady(std::string* error) { return unity::Ready(error) && ui::Ready(error) && sc_bindings.Resolve(error); }

std::vector<const char*> FreeKeys() {
    std::vector<const char*> names;
    for (const Named& k : kFree) names.push_back(k.name);
    return names;
}

int FreeKey(const char* name) {
    for (size_t i = 0; i < std::size(kFree); ++i)
        if (std::strcmp(kFree[i].name, name) == 0) return static_cast<int>(i);
    return static_cast<int>(std::size(kFree)) - 1;
}

bool PlayerActs(const Frame& frame, bool typing) {
    if (!frame.InWorld() || frame.paused || frame.inInventory) return false;
    for (const int32_t state : {kLocked, kMenu, kInventory, kBook, kGrabBag, kGameOver, kFirstDeath, kInputBinding,
                                kModalDialog, kCutscene})
        if (GetState(state)) return false;
    return typing || (!GetState(kChat) && !GetState(kConsole) && !GetState(kTextInput));
}

void Hotkey::Read(int key) {
    if (key != key_) Forget();
    key_ = key;
    Obj* control = key >= 0 && key < static_cast<int>(std::size(kFree)) ? ControlOf(kFree[key].key) : nullptr;
    const bool down = control && IsPressed(control);
    pressed_ = known_ && down && !held_;
    held_ = down;
    known_ = true;
}

bool Tell(const Frame& frame, const Text& text, float seconds) {
    Obj* hud = HudInstance.Get();
    if (!unity::Alive(hud) || !unity::Alive(Messages.Get(hud)) || !unity::IsActive(Messages.Get(hud))) return false;
    ui::FollowGameLanguage(frame.now);
    Display(hud, Il2CppApi::Get().NewString(settings::Say(text)), seconds, nullptr);
    return true;
}

}  // namespace sc::handy
