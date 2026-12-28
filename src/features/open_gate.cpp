// A word in the corner when the player walks away from a gate they left open.
//
// A palisade is as good as its gate, and a gate is opened with both hands full
// of logs. Only the player's own gates count: those that opened while they had
// the handle in front of them, and only as long as nobody has closed them.
//
// No hook is needed: which handle the player is at the game says itself, and a
// gate that was closed and is open now has been opened.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "handy_keys.h"
#include "unity.h"

namespace sc {
namespace {

SC_BINDINGS("open_gate");
SC_CLASS(Grabber, "Sons.Gameplay.Grabber", "Grabber");
SC_METHOD(HasFocus, Grabber, "static System.Boolean get_IsFocused()", bool());
SC_METHOD(Focus, Grabber, "static UnityEngine.Collider get_FocusedCollider()", Obj*());
SC_CLASS(Gate, "Construction", "DefensiveWallGateControl");
SC_METHOD(IsOpen, Gate, "System.Boolean get_IsOpen()", bool(Obj*));

constexpr size_t kMost = 12;    // gates kept in mind
constexpr double kWatch = 2;    // s the last handle is watched after the player has turned away
constexpr float kStays = 5;     // s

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
                   .interval = 0.1f,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady}}) {}

    Option<int> range{this, "range_m", 25, 10, 80, {"How far away, metres", "На каком расстоянии, метров"}, 5};

    void Tick(const Frame& frame) override {
        if (frame.unseen) return;
        Watch(frame);
        std::erase_if(gates_, [](const ManagedRef& gate) { return !unity::Alive(gate.Get()); });
        if (gates_.empty() || !handy::PlayerActs(frame)) return;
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
        gates_.clear();
        at_.Reset();
        focus_ = nullptr;
        until_ = 0;
    }

private:
    // The gate whose handle the player has, or just had, in front of them.
    void Watch(const Frame& frame) {
        Obj* focus = HasFocus() ? unity::OrNull(Focus()) : nullptr;
        if (focus != focus_) {
            focus_ = focus;
            Obj* gate = focus ? unity::GetComponentInParent(focus, Gate) : nullptr;
            onHandle_ = gate != nullptr;
            if (gate && gate != at_.Get()) {
                at_.Set(gate);
                was_ = IsOpen(gate);
            }
        }
        if (focus && onHandle_) until_ = frame.now + kWatch;
        Obj* gate = unity::OrNull(at_.Get());
        if (!gate || frame.now > until_) {
            at_.Reset();
            return;
        }
        const bool open = IsOpen(gate);
        if (open && !was_) {
            std::erase_if(gates_, [&](const ManagedRef& known) { return known.Get() == gate; });
            if (gates_.size() >= kMost) gates_.erase(gates_.begin());
            gates_.emplace_back().Set(gate);
        }
        was_ = open;
    }

    std::vector<ManagedRef> gates_;  // that the player opened
    ManagedRef at_;
    Obj* focus_ = nullptr;           // only compared
    double until_ = 0;
    bool onHandle_ = false, was_ = false;
};
SC_FEATURE(OpenGate);

}  // namespace
}  // namespace sc
