// Fish that jump on a calm lake.
//
// Now and then, most often when the sun is low, a fish leaps out of the still
// water in front of the player, turns over in the air and falls back with a splash
// that can be heard. The splash and the rings on the water are the game's own
// effect for something that falls in; the fish is a small shape of the mod's
// (life_creatures.h). It often jumps twice.
//
// Only on lakes and ponds: the sea is never that still, and a frozen lake has no
// water. Nobody can catch this fish.
#include "life_flight.h"
#include "life_places.h"
#include "life_voice.h"
#include "life_wings.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("fish_jump");
SC_CLASS(Impacts, "Sons.Weapon", "ImpactEffectManager");
// The last one would send it to the other players.
SC_METHOD(SpawnSplash, Impacts,
          "static System.Void SpawnSplash(Sons.Weapon.ImpactEffectManager.ParticleType, UnityEngine.Vector3, "
          "UnityEngine.Quaternion, System.Boolean)",
          void(int32_t, Vec3, Quat, bool));
SC_ENUM(kWaterImpact, "Sons.Weapon.ImpactEffectManager.ParticleType.WaterImpact", 3);

constexpr float kNearest = 7, kFarthest = 27;  // metres; the game draws no splash beyond 30
constexpr float kGravity = 9.81f;
constexpr life::Paint kPaint{.name = "sotf-complete fish", .most = 60, .thick = 1};

class FishJump final : public Feature {
public:
    FishJump()
        : Feature({.id = "fish_jump",
                   .section = "particles",
                   .title = {"Fish jump on the lakes", "Рыба плещется в озёрах"},
                   .help = {"Now and then a fish leaps out of a calm lake near you, with a splash and rings on the "
                            "water; more often in the morning and in the evening",
                            "Время от времени на тихом озере рядом с вами выпрыгивает рыба, с плеском и кругами по "
                            "воде; чаще утром и вечером"},
                   .bindings = &sc_bindings,
                   .needs = {life::WingsReady, life::PlacesReady, life::SoundIfAny}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 4, {"How often", "Как часто"}, 0.25f};

    void Tick(const Frame& frame) override {
        painter_.WarmUp(kPaint, frame);
        if (!frame.inOutsideWorld || frame.inCave) return Clear();
        if (frame.gameDt <= 0) return;
        const bool calm = frame.season != Season::kWinter && frame.rain == Rain::kNone && frame.wind < 0.5f &&
                          !frame.underwater && !frame.unseen;
        if (!fish_.on && calm) Wait(frame);
        if (fish_.on) Move(frame);
    }

    void Reset() override {
        Clear();
        painter_.Destroy();
        wait_ = 6;
        lake_ = 0;
        splash_.Forget();
        leap_.Forget();
        told_ = false;
    }

private:
    struct Fish {
        bool on = false;
        life::Flyer fly;
        float water = 0, size = 0.2f, age = 0;
        float rest = 0;  // seconds under water until it jumps again
        int jumps = 0;   // still to come
    };

    void Wait(const Frame& frame) {
        wait_ -= frame.gameDt * amount;
        if (wait_ > 0) return;
        // A look costs a few rays: every second near a lake, seldom elsewhere.
        const Vec3 spot = sky::Ahead(frame, dice_, lake_ > 0 ? 0.55f : 1.6f, kNearest, kFarthest);
        life::Water water;
        if (!life::LakeAt(spot, &water) || std::fabs(water.height - frame.cameraPos.y) > 14) {
            lake_ = std::max(lake_ - 1, 0);
            wait_ = lake_ > 0 ? 0.7f : 2.0f;
            return;
        }
        if (lake_ == 0) {  // here is one: somebody who has just come does not see it at once
            lake_ = 12;
            wait_ = dice_.In(4, 14);
            return;
        }
        lake_ = 12;
        const float sun = sky::Look().sunHeight;
        const bool low = sun < 18 && sun > -8;
        wait_ = dice_.In(0.5f, 1.6f) * (low ? 14.0f : frame.night ? 50.0f : 32.0f);
        if (!painter_.Make(kPaint, frame.now)) return;
        fish_ = {};
        fish_.on = true;
        fish_.water = water.height;
        fish_.size = dice_.In(0.13f, 0.25f);
        fish_.jumps = dice_.Next() < 0.35f ? 1 : dice_.Next() < 0.2f ? 2 : 0;
        Leap({spot.x, water.height, spot.z}, dice_.Sideways(), frame);
        if (!told_) LOGI("fish_jump: on a lake at %.1f m, %.0f m away", water.height, Distance(spot, frame.cameraPos));
        told_ = true;
    }

    void Leap(Vec3 from, Vec3 way, const Frame& frame) {
        Fish& f = fish_;
        const float high = dice_.In(0.35f, 0.8f) * (0.6f + 2 * f.size);  // metres
        f.fly.at = from + Vec3{0, -f.size, 0};
        f.fly.velocity = way * dice_.In(0.9f, 1.9f) + Vec3{0, std::sqrt(2 * kGravity * (high + f.size)), 0};
        f.fly.bank = 0;
        f.age = f.rest = 0;
        leap_.Once(frame, from, 4 * (0.3f + 0.7f * frame.openness));
    }

    void Move(const Frame& frame) {
        Fish& f = fish_;
        const float dt = frame.gameDt;
        f.age += dt;
        if (f.rest > 0) {
            f.rest -= dt;
            if (f.rest > 0) return;
            life::Water water;
            const Vec3 from{f.fly.at.x, f.water, f.fly.at.z};
            if (!life::LakeAt(from, &water)) return Clear();
            Vec3 way = f.fly.velocity;
            way.y = 0;
            return Leap(from, Normalized(way), frame);
        }
        f.fly.velocity.y -= kGravity * dt;
        f.fly.at = f.fly.at + f.fly.velocity * dt;
        f.fly.bank += dt * 2.6f;  // it falls on its side
        if (f.fly.velocity.y < 0 && f.fly.at.y < f.water) {
            painter_.Hide();
            const Vec3 at{f.fly.at.x, f.water, f.fly.at.z};
            if (Distance(at, frame.playerPos) < 29) SpawnSplash(kWaterImpact, at, kIdentity, false);
            splash_.Once(frame, at, (0.7f + 1.2f * f.size) * (0.3f + 0.7f * frame.openness));
            if (f.jumps-- <= 0) return Clear();
            f.fly.at = at + Normalized({f.fly.velocity.x, 0, f.fly.velocity.z}) * dice_.In(0.5f, 1.2f);
            f.rest = dice_.In(0.7f, 1.6f);
            return;
        }
        canvas_.Begin(frame.cameraPos);
        // Under the surface the water would not hide it: it is drawn after the lake.
        const float out = Clamp01((f.fly.at.y - f.water) / f.size + 0.5f);
        life::DrawFish(canvas_, f.fly.Pose(f.size), 0.9f * std::sin(f.age * 24), out);
        canvas_.Sort();
        painter_.Show(canvas_);
    }

    void Clear() {
        fish_ = {};
        painter_.Hide();
    }

    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    Fish fish_;
    life::Voice splash_{"event:/SotF Events/Ambient/Animals/Fish/fish_jump_in"},
        leap_{"event:/SotF Events/Ambient/Animals/Fish/fish_jump_out"};
    float wait_ = 6;
    int lake_ = 0;  // looks that may still fail before this is no lake any more
    bool told_ = false;
};
SC_FEATURE(FishJump);

}  // namespace
}  // namespace sc
