// The player's breath shows in cold air: in winter, on cold autumn nights, high
// on the mountain. It follows the air temperature the game works out for the
// player (season, hour, height, fires and warm rooms), so a warm hut ends it.
#include "life_fx.h"

namespace sc {
namespace {

SC_BINDINGS("breath_cold");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(IsInWorld, LocalPlayer, "static System.Boolean get_IsInWorld()", bool());
SC_METHOD(GetStats, LocalPlayer, "static PlayerStats get_Stats()", Obj*());
SC_METHOD(GetVitals, LocalPlayer, "static Vitals get_Vitals()", Obj*());
SC_CLASS(PlayerStats, "", "PlayerStats");
// The air at the player, moved towards the fire or the warm room around them.
SC_FIELD(AirTemperature, PlayerStats, "System.Single _airTemperatureFromHeatSource", float);
SC_CLASS(Vitals, "", "Vitals");
SC_METHOD(StaminaShare, Vitals, "System.Single GetStaminaFactor()", float(Obj*));

constexpr float kFirst = 8, kFull = -3;  // degrees at which breath begins to show, and is at its thickest
constexpr float kPuffsPerSecond = 9;
constexpr float kInTheHead = 2.5f;  // metres from the feet; farther away the camera is out of the head
constexpr float kThick = 0.36f;  // opacity of one puff; at 0.13 nobody could see it in the game

const life::Recipe kBreath{.look = {.name = "sotf-complete breath",
                                    .maxParticles = 60,
                                    .rate = 0,
                                    .gravity = -0.012f,
                                    .turbulence = 0.06f,
                                    .turbulenceScale = 1.2f,
                                    .fade = 0.12f,
                                    .fadeOut = 0.8f},
                           .shape = life::Shape::kPuff,
                           .soft = 0.15f,
                           // It leaves the mouth right below the eye: whole only at arm's length.
                           .nearFrom = 0.14f,
                           .nearTo = 0.5f,
                           .growFrom = 0.4f,
                           .growTo = 2.4f,
                           .brake = 0.07f,
                           .largest = 0.8f};

class BreathCold final : public Feature {
public:
    BreathCold()
        : Feature({.id = "breath_cold",
                   .section = "particles",
                   .title = {"Visible breath", "Пар изо рта"},
                   .help = {"You see your breath in cold air, the more the colder it is, and faster when you are tired",
                            "На холоде виден пар изо рта: чем холоднее, тем гуще, а уставший дышит чаще"},
                   .bindings = &sc_bindings,
                   .needs = {life::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 2, {"How thick the breath is", "Насколько густой пар"}, 0.25f};

    void Tick(const Frame& frame) override {
        puffs_.WarmUp(kBreath, frame);
        const float cold = Cold(frame);
        const Vec3 moved = frame.cameraPos - lastPos_;
        lastPos_ = frame.cameraPos;
        // The free camera is out of the head.
        const bool head = SqrDistance(frame.cameraPos, frame.playerPos) < kInTheHead * kInTheHead;
        if (cold <= 0 || !head || frame.gameDt <= 0) {
            breathAt_ = frame.now + 1;
            return;
        }
        if (!puffs_.Make(kBreath, frame.now)) return;

        // Walking carries the breath along; a step to the side of the screen (a door, a teleport) does not.
        const Vec3 speed = moved * (1 / std::max(frame.dt, 0.001f));
        walk_ = Dot(speed, speed) < 15 * 15 ? Lerp(walk_, speed, frame.dt * 8) : Vec3{0, 0, 0};
        Obj* vitals = GetVitals();
        const float tired = unity::Alive(vitals) ? 1 - Clamp01(StaminaShare(vitals)) : 0;
        const float period = Lerp(4.0f, 1.7f, tired);
        const double since = frame.now - breathAt_;
        if (since < 0) return;
        if (since > period) {
            breathAt_ = frame.now + dice_.In(0, 0.25f) * period;
            return;
        }
        if (since > period * 0.3f) {  // breathing in
            owed_ = 0;
            return;
        }
        owed_ += kPuffsPerSecond * frame.gameDt * Lerp(1, 1.6f, tired);
        for (; owed_ >= 1; owed_ -= 1) Puff(cold, tired, frame);
    }

    void Reset() override {
        puffs_.Destroy();
        breathAt_ = 0;
        owed_ = 0;
        walk_ = {};
    }

private:
    // 0 when breath does not show.
    static float Cold(const Frame& frame) {
        if (frame.underwater || frame.inInventory || frame.room == Room::kSealed || !IsInWorld()) return 0;
        Obj* stats = GetStats();
        return unity::Alive(stats) ? InverseLerp(kFirst, kFull, AirTemperature.Get(stats)) : 0;
    }

    void Puff(float cold, float tired, const Frame& frame) {
        const Vec3 forward = frame.cameraForward, up = Up(frame.cameraRot);
        const Vec3 wind = frame.room < Room::kCeiling ? life::Wind(frame) * 0.2f : Vec3{0, 0, 0};
        puffs_.Put({.position = frame.cameraPos + forward * 0.13f - up * 0.085f,
                    .velocity = forward * (dice_.In(0.5f, 0.8f) + 0.4f * tired) - up * 0.14f +
                                dice_.Sideways() * 0.05f + walk_ * 0.8f + wind,
                    .size = dice_.In(0.1f, 0.15f),
                    .lifetime = dice_.In(0.9f, 1.7f),
                    .rotation = dice_.In(0, 6.28f),
                    .color = {0.93f, 0.95f, 0.98f, Clamp01(kThick * cold * amount * dice_.In(0.7f, 1.0f))}});
    }

    life::Emitter puffs_;
    life::Dice dice_;
    double breathAt_ = 0;  // when the present breath began
    float owed_ = 0;       // puffs, as a fraction
    Vec3 lastPos_{}, walk_{};
};

SC_FEATURE(BreathCold);

}  // namespace
}  // namespace sc
