// A word in the corner when the player walks away from a gate they left open.
//
// A palisade is as good as its gate, and a gate is opened with both hands full
// of logs. Only the player's own gates count: those opened with the key in this
// session, and only while nobody has closed them.
#include <algorithm>
#include <vector>

#include "build_keys.h"
#include "events.h"
#include "feature.h"
#include "guard.h"
#include "handy_keys.h"
#include "unity.h"

namespace sc {
namespace {

SC_BINDINGS("open_gate");
SC_CLASS(Handle, "Construction", "DefensiveWallGateInteraction");
SC_METHOD(OnKey, Handle, "System.Void OnToggleGateAction(UnityEngine.InputSystem.InputAction.CallbackContext)",
          void(Obj*, KeyPress));
SC_CLASS(Gate, "Construction", "DefensiveWallGateControl");
SC_METHOD(IsOpen, Gate, "System.Boolean get_IsOpen()", bool(Obj*));

constexpr size_t kMost = 12;   // gates kept in mind
constexpr float kStays = 5;    // s

class OpenGate final : public Feature {
public:
    OpenGate()
        : Feature({.id = "open_gate",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"Remember open gates", "Напомнить об открытых воротах"},
                   .help = {"When you walk away from a gate of a palisade that you have opened and nobody has closed, a "
                            "line in the corner says so, once",
                            "Когда вы уходите от ворот частокола, которые сами открыли и никто не закрыл, строчка в "
                            "углу один раз об этом скажет"},
                   .interval = 0.5f,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady}}) {}

    Option<int> range{this, "range_m", 25, 10, 80, {"How far away, metres", "На каком расстоянии, метров"}, 5};

    bool Resolve(std::string* error) override {
        instance = this;
        pressed_.Remove();  // the tests resolve a feature once per game
        return pressed_.Place(OnKey, &OnPressed, "the game keeps no list of gates; this is the key of the one in use", error);
    }

    void Tick(const Frame& frame) override {
        on_ = true;
        std::erase_if(gates_, [](const ManagedRef& gate) { return !unity::Alive(gate.Get()); });
        if (gates_.empty() || frame.unseen || !handy::PlayerActs(frame)) return;
        const float away = static_cast<float>(range);
        const auto left = std::find_if(gates_.begin(), gates_.end(), [&](const ManagedRef& gate) {
            return Distance(unity::Position(unity::TransformOf(gate.Get())), frame.playerPos) > away;
        });
        if (left == gates_.end()) return;
        const bool open = IsOpen(left->Get());
        gates_.erase(left);
        if (!open) return;
        const bool shown = handy::Tell(frame, {"You left a gate open", "Вы оставили ворота открытыми"}, kStays);
        LOGI("open_gate: a gate was left open%s", shown ? "" : " (the player has these messages off)");
    }

    void Reset() override {
        on_ = false;
        gates_.clear();
    }

private:
    // The player pressed the key of a gate: it opens or it closes.
    static void OnPressed(Obj* self, KeyPress press, const void* method) {
        OpenGate& me = *instance;
        if (me.on_) {
            Guarded([&] {
                Obj* gate = unity::GetComponentInParent(self, Gate);
                if (!gate) return;
                std::erase_if(me.gates_, [&](const ManagedRef& known) { return known.Get() == gate; });
                if (me.gates_.size() >= kMost) me.gates_.erase(me.gates_.begin());
                me.gates_.emplace_back().Set(gate);
            });
        }
        me.pressed_.Original()(self, press, method);
    }

    static inline OpenGate* instance = nullptr;
    events::Hook<void(Obj*, KeyPress)> pressed_;
    std::vector<ManagedRef> gates_;
    bool on_ = false;
};
SC_FEATURE(OpenGate);

}  // namespace
}  // namespace sc
