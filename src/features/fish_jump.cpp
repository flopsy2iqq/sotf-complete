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
#include "life_stage.h"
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

constexpr float kNearest = 5, kFarthest = 20;  // metres; the game draws no splash beyond 30
constexpr float kGravity = 9.81f;
constexpr life::Paint kPaint{.name = "sotf-complete fish", .most = 32, .thick = 1};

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
        for (life::Voice* voice : {&splash_, &leap_}) voice->WarmUp(frame);
        if (!frame.inOutsideWorld || frame.inCave) return Clear();
        if (frame.gameDt <= 0) return;
        if (stage_.Asked() >= 0 && !staged_ && !frame.unseen) Appear(frame);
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
        count_ = 0;
    }

private:
    struct Fish {
        bool on = false;
        life::Flyer fly;
        float water = 0, size = 0.2f, age = 0;
        float rest = 0;  // seconds under water until it jumps again
        int jumps = 0;   // still to come
    };

    // For the autopilot: in front of the camera, whatever the wind, and three times in a row.
    void Appear(const Frame& frame) {
        if (!painter_.Make(kPaint, frame.now)) return;
        life::Water water;
        for (int i = 0; i < 24; ++i) {
            const Vec3 spot = sky::Ahead(frame, dice_, 0.35f, kNearest, i < 12 ? 11.0f : kFarthest);
            if (!life::LakeAt(spot, &water)) continue;
            staged_ = true;
            Begin({spot.x, water.height, spot.z}, 2, frame);
            return;
        }
        stage_.Refuse("no lake in front of the camera, 5 to 20 m away");
    }

    void Wait(const Frame& frame) {
        wait_ -= frame.gameDt * amount;
        if (wait_ > 0) return;
        // A look costs a few rays: every second near a lake, seldom elsewhere.
        const Vec3 spot = sky::Ahead(frame, dice_, lake_ > 0 ? 0.6f : 1.6f, kNearest, kFarthest);
        life::Water water;
        if (!life::LakeAt(spot, &water) || std::fabs(water.height - frame.cameraPos.y) > 14) {
            lake_ = std::max(lake_ - 1, 0);
            wait_ = lake_ > 0 ? 0.7f : 2.0f;
            return;
        }
        if (lake_ == 0) {  // here is one: somebody who has just come does not see it at once
            lake_ = 12;
            wait_ = dice_.In(2, 8);
            return;
        }
        lake_ = 12;
        const float sun = sky::Look().sunHeight;
        const bool low = sun < 18 && sun > -8;
        wait_ = dice_.In(0.5f, 1.6f) * (low ? 11.0f : frame.night ? 45.0f : 23.0f);
        if (!painter_.Make(kPaint, frame.now)) return;
        Begin({spot.x, water.height, spot.z}, dice_.Next() < 0.4f ? 1 : dice_.Next() < 0.2f ? 2 : 0, frame);
    }

    void Begin(Vec3 from, int again, const Frame& frame) {
        fish_ = {};
        fish_.on = true;
        fish_.water = from.y;
        fish_.size = dice_.In(0.24f, 0.38f);
        fish_.jumps = again;
        // Across the view: seen from the front a fish is a dot.
        const Vec3 off = Normalized({from.x - frame.cameraPos.x, 0, from.z - frame.cameraPos.z});
        const Vec3 across = Vec3{off.z, 0, -off.x} * (dice_.Next() < 0.5f ? 1.0f : -1.0f);
        Leap(from, Normalized(across + off * dice_.Around(0.7f)), frame);
        const float distance = Distance(from, frame.cameraPos);
        if (++count_ > 5) return;  // the log knows by now
        LOGI("fish_jump: number %d, %.0f m away: %.0f pixels", count_, distance, life::PixelsWide(2 * fish_.size, distance));
    }

    void Leap(Vec3 from, Vec3 way, const Frame& frame) {
        Fish& f = fish_;
        const float high = dice_.In(0.6f, 1.15f);  // metres
        f.fly.at = from + Vec3{0, -f.size, 0};
        f.fly.velocity = way * dice_.In(1.2f, 2.2f) + Vec3{0, std::sqrt(2 * kGravity * (high + f.size)), 0};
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
        if (staged_ && stage_.Asked() >= 0 && f.fly.velocity.y < 1) {  // as high as it gets: now the picture
            stage_.Shown(1, "fish", Distance(f.fly.at, frame.cameraPos), 2 * f.size);
        }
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
        staged_ = false;
        painter_.Hide();
    }

    life::Stage stage_{"fish_jump", {"fish"}};
    life::Painter painter_;
    life::Canvas canvas_;
    life::Dice dice_;
    Fish fish_;
    life::Voice splash_{"event:/SotF Events/Ambient/Animals/Fish/fish_jump_in"},
        leap_{"event:/SotF Events/Ambient/Animals/Fish/fish_jump_out"};
    float wait_ = 6;
    int lake_ = 0;  // looks that may still fail before this is no lake any more
    int count_ = 0;       // for the log
    bool staged_ = false;  // it jumps for the autopilot
};
SC_FEATURE(FishJump);

}  // namespace
}  // namespace sc
