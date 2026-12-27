// Running on without holding a key down.
//
// The game's character has a way in for whoever wants to move it in place of
// the keys: a direction for the next frame, and a switch for running. Nothing in
// the game uses either. The rest stays the game's: how fast one is, what
// running costs, crouching, swimming, slopes, a log on the shoulder.
//
// It ends as soon as the player has something else in mind: the key again, a
// step back, a new press on forward, a menu, a seat. And in front of a wall.
#include <cmath>

#include "feature.h"
#include "handy_keys.h"

namespace sc {

// Sons.Input.InputSystem.Action: the name of a thing one does with a key.
struct GameAction {
    Obj* name;
    int32_t id, hash;
};
SC_VALUE_TYPE(GameAction, "Sons.Input.InputSystem.Action", 16);

namespace {

SC_BINDINGS("auto_run");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayersBody, LocalPlayer, "static FirstPersonCharacter <FpCharacter>k__BackingField", Obj*);
SC_FIELD(PlayerVitals, LocalPlayer, "static Vitals <Vitals>k__BackingField", Obj*);
SC_FIELD(Gliding, LocalPlayer, "static System.Boolean <IsGliding>k__BackingField", bool);
SC_FIELD(Driving, LocalPlayer, "static System.Boolean <IsInGolfCart>k__BackingField", bool);
SC_CLASS(Body, "", "FirstPersonCharacter");
SC_METHOD(Move, Body, "System.Void SetOverrideMovement(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(Run, Body, "System.Void SetRunning(System.Boolean)", void(Obj*, bool));
SC_METHOD(Sitting, Body, "System.Boolean get_Sitting()", bool(Obj*));
SC_METHOD(Locked, Body, "System.Boolean get_MovementLocked()", bool(Obj*));
SC_CLASS(Vitals, "", "Vitals");
SC_METHOD(Breath, Vitals, "System.Single GetStaminaToMaxVitalityFactor()", float(Obj*));
SC_METHOD(MostBreath, Vitals, "System.Single GetVitalityFactor()", float(Obj*));  // it recovers up to here
SC_CLASS(InputSystem, "Sons.Input", "InputSystem");
SC_METHOD(Axis, InputSystem, "static System.Single GetAxis(Sons.Input.InputSystem.Action)", float(GameAction));
SC_CLASS(Actions, "Sons.Input", "InputSystem.Actions");
SC_FIELD(Forward, Actions, "static Sons.Input.InputSystem.Action Vertical", GameAction);
SC_FIELD(Sideways, Actions, "static Sons.Input.InputSystem.Action Horizontal", GameAction);

constexpr float kStuckSpeed = 0.5f;    // m/s
constexpr float kStuckSeconds = 1.6f;
constexpr float kOutOfBreath = 0.15f;  // walk from here on
constexpr float kRested = 0.6f;        // of what it can recover to: run again

class AutoRun final : public Feature {
public:
    AutoRun()
        : Feature({.id = "auto_run",
                   .section = "interface",
                   .kind = Kind::kSelf,
                   .title = {"Run on by itself", "Бежать самому"},
                   .help = {"Press the key and you run on without holding anything; steer with the mouse. The key again, "
                            "forward or back stops it. Out of breath you walk until you have recovered",
                            "Нажмите клавишу, и персонаж бежит дальше сам, а вы правите мышью. Остановит та же клавиша, "
                            "«вперёд» или «назад». Выдохшись, он идёт шагом, пока не отдохнёт"},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady}}) {}

    Choice key{this, "key", handy::FreeKey("H"), handy::FreeKeys(), {"The key that starts it", "Какой клавишей начать"}};
    Option<bool> run{this, "run", true, {"Run, not walk", "Бегом, а не шагом"}};

    void Tick(const Frame& frame) override {
        key_.Read(key);
        if (!going_ && !key_.Pressed()) return;
        Obj* body = unity::OrNull(PlayersBody.Get());
        if (!going_) {
            if (body && MayMove(frame, body) && handy::PlayerActs(frame)) Start(frame);
            if (!going_) return;
        } else if (!body || (key_.Pressed() && handy::PlayerActs(frame))) {
            return Stop("the key");
        } else if (!MayMove(frame, body)) {
            return Stop("something else to do");
        }

        const float forward = Axis(Forward.Get());
        if (forward < -0.3f) return Stop("a step back");
        if (forward < 0.1f) letGo_ = true;  // whoever ran when they pressed the key still holds it
        else if (letGo_ && forward > 0.3f) return Stop("the player runs");
        if (Locked(body)) {  // picks something up: goes on after it
            Still(frame);
            return SetRun(body, false);
        }
        Move(body, {Axis(Sideways.Get()), 1});
        SetRun(body, run && HasBreath());
        Watch(frame);
        if (stuck_ > kStuckSeconds) Stop("no way through");
    }

    void Reset() override {
        Stop(nullptr);
        key_.Forget();
        told_ = false;
    }

private:
    static bool MayMove(const Frame& frame, Obj* body) {
        return handy::PlayerActs(frame, true) && !Gliding.Get() && !Driving.Get() && !Sitting(body);
    }

    void Start(const Frame& frame) {
        going_ = true;
        letGo_ = tired_ = false;
        Still(frame);
        LOGI("auto_run: on");
        if (told_) return;
        told_ = true;
        handy::Tell(frame, {"You run on by yourself. Back stops you", "Вы бежите сами. Остановиться: шаг назад"}, 4);
    }

    void Stop(const char* why) {
        if (Obj* body = unity::OrNull(PlayersBody.Get())) SetRun(body, false);
        running_ = false;
        if (going_ && why) LOGI("auto_run: off: %s", why);
        going_ = false;
    }

    void SetRun(Obj* body, bool on) {
        if (on == running_) return;
        running_ = on;
        Run(body, on);
    }

    bool HasBreath() {
        Obj* vitals = PlayerVitals.Get();
        if (!unity::Alive(vitals)) return true;
        const float left = Breath(vitals);
        if (left < kOutOfBreath) tired_ = true;
        else if (left > kOutOfBreath + 0.02f && left >= MostBreath(vitals) * kRested) tired_ = false;
        return !tired_;
    }

    void Still(const Frame& frame) {
        last_ = frame.playerPos;
        stuck_ = 0;
        speed_ = 2;
    }
    void Watch(const Frame& frame) {
        if (frame.dt <= 0) return;
        const Vec3 by = frame.playerPos - last_;
        last_ = frame.playerPos;
        speed_ += (std::hypot(by.x, by.z) / frame.dt - speed_) * Clamp01(frame.dt * 4);
        stuck_ = speed_ < kStuckSpeed ? stuck_ + frame.dt : 0;
    }

    handy::Hotkey key_;
    bool going_ = false, running_ = false;
    bool letGo_ = false;  // forward was up since the start
    bool tired_ = false, told_ = false;
    Vec3 last_{};
    float speed_ = 0, stuck_ = 0;
};
SC_FEATURE(AutoRun);

}  // namespace
}  // namespace sc
