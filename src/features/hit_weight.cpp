// Hits have weight: a deep thump under the sound of a weapon that lands in flesh
// or on a guard, and a deeper, louder one when the player is struck.
//
// The game's axe and rock have bass of their own; its blades and spears, the claws
// and most clubs of the enemies have next to none (measured on the banks: 15 to
// 30 dB less below 125 Hz). The thump is worked out from numbers and laid under
// the event the game has just started, in the same frame. No hook.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "fmod.h"
#include "sound_body.h"
#include "sound_instances.h"
#include "unity.h"

namespace sc {
namespace {

SC_BINDINGS("hit_weight");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(IsInWorld, LocalPlayer, "static System.Boolean get_IsInWorld()", bool());
SC_METHOD(GetVitals, LocalPlayer, "static Vitals get_Vitals()", Obj*());
SC_CLASS(Vitals, "", "Vitals");
SC_METHOD(GetHealth, Vitals, "System.Single GetHealth()", float(Obj*));

struct Hit {
    const char* path;
    float db;     // of the thump
    float pitch;  // below 1: something heavier
};
constexpr Hit kHits[] = {
    {"event:/SotF Events/Combat/Machete/Machete_impact_flesh", -8, 1.05f},
    {"event:/SotF Events/Combat/Katana/Katana_Slice", -11, 1.15f},
    {"event:/SotF Events/Combat/Katana/Katana_Stab", -10, 1.1f},
    {"event:/SotF Events/Combat/Spear/Spear_impact_flesh", -9, 1.1f},
    {"event:/combat/weapons/spear/spear_hits_flesh", -9, 1.1f},
    {"event:/combat/weapons/guitar/guitar_hits_flesh", -8, 0.95f},
    {"event:/combat/weapons/stick/stick_hits_flesh", -13, 1.1f},
    {"event:/combat/weapons/axe/axe_hits_flesh", -11, 0.9f},
    {"event:/combat/weapons/axe/axe_rusty_hits_flesh", -11, 0.9f},
    {"event:/combat/weapons/rock/rock_hits_flesh", -13, 0.95f},
    {"event:/SotF Events/Combat/Blocks/block_player_wood_v_bone", -8, 0.95f},
    {"event:/SotF Events/Combat/Blocks/block_player_wood_v_flesh", -8, 0.95f},
    {"event:/SotF Events/Combat/Blocks/block_player_wood_v_metal", -8, 0.95f},
    {"event:/SotF Events/Combat/Blocks/block_player_metal_v_bone", -10, 0.95f},
    {"event:/SotF Events/Combat/Blocks/block_player_metal_v_flesh", -10, 0.95f},
    {"event:/SotF Events/Combat/Blocks/block_player_metal_v_metal", -10, 0.95f},
};
constexpr float kArm = 4.5f;       // metres: as far as a spear and its swing reach
constexpr float kScratch = 3;      // points of health: less is hunger, cold or poison
constexpr float kBlow = 35;        // points: the heaviest thump
constexpr double kApart = 0.07;    // seconds: one swing through two bodies is one thump

class HitWeight final : public Feature {
public:
    HitWeight()
        : Feature({.id = "hit_weight",
                   .section = "sound",
                   .title = {"Heavy hits", "Тяжёлые удары"},
                   .help = {"Hits with a weapon and blocked blows get a deep thump under their sound. A blow that "
                            "lands on you is deeper still, the harder it was.",
                            "Под звуком удара оружием и отбитого удара слышен глухой низкий толчок. Удар по вам "
                            "звучит ещё ниже, и тем сильнее, чем он тяжелее."},
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<float> loudness{this, "loudness_db", 0, -12, 9,
                           {"Louder or quieter, dB", "Громче или тише, дБ"}, 1};

    void Tick(const Frame& frame) override {
        if (!thump_ && !Make(frame)) return;
        for (size_t i = 0; i < events_.size(); ++i)
            seen_[i].Step({&events_[i], 1}, 8, [&](const fmod::Instance& hit, bool& known) {
                if (known) return;
                known = true;
                // What played before the feature started has been heard.
                if (ready_ && Distance(hit.Position(), frame.cameraPos) < kArm) Strike(hits_[i]->db, hits_[i]->pitch, frame);
            }, [](const fmod::Instance&, bool&) {});
        ready_ = true;
        Feel(frame);
    }

    void Reset() override {
        thump_.Release();
        bus_ = {};
        events_.clear();
        hits_.clear();
        seen_.clear();
        ready_ = false;
        health_ = -1;
        nextTry_ = 0;
        next_ = 0;
    }

private:
    void Feel(const Frame& frame) {
        // While a world loads, the health of the save comes after a full one.
        Obj* vitals = !frame.unseen && IsInWorld() ? GetVitals() : nullptr;
        if (!unity::Alive(vitals)) {
            health_ = -1;
            return;
        }
        const float health = GetHealth(vitals), lost = health_ - health;
        const bool known = health_ >= 0;
        health_ = health;
        if (!known || lost < kScratch) return;
        next_ = 0;  // louder than the hit of one's own it may come together with
        Strike(Lerp(-8, -1.5f, InverseLerp(kScratch, kBlow, lost)), Lerp(0.85f, 0.7f, InverseLerp(kScratch, kBlow, lost)),
               frame);
    }

    void Strike(float db, float pitch, const Frame& frame) {
        if (frame.now < next_ || !thump_.Play(bus_, DbToGain(db + loudness), pitch)) return;
        next_ = frame.now + kApart;
        if (told_) return;
        told_ = true;
        LOGI("hit_weight: the first thump, %.0f dB; %d of %d hits are in the banks", db,
             static_cast<int>(events_.size()), static_cast<int>(std::size(kHits)));
    }

    bool Make(const Frame& frame) {
        if (frame.now < nextTry_) return false;
        nextTry_ = frame.now + 10;
        bus_ = fmod::FindBus("bus:/SFX");
        if (!bus_ || !thump_.Make(sound::Samples({.fromHz = 135, .toHz = 52, .seconds = 0.055f, .overtone = 0.28f,
                                                  .attack = 0.002f}))) {
            if (!failed_) LOGW("hit_weight: FMOD does not take the sound: %s", fmod::LastError().c_str());
            failed_ = true;
            return false;
        }
        for (const Hit& hit : kHits)
            if (const fmod::Event event = fmod::Find(hit.path)) {
                events_.push_back(event);
                hits_.push_back(&hit);
            }
        seen_ = std::vector<sound::Followers<bool>>(events_.size());
        thump_.Play(bus_, 0);  // the first call only opens the way into the mix
        return true;
    }

    fmod::OwnSound thump_;
    fmod::Bus bus_;
    std::vector<fmod::Event> events_;
    std::vector<const Hit*> hits_;
    std::vector<sound::Followers<bool>> seen_;
    float health_ = -1;
    double nextTry_ = 0, next_ = 0;
    bool ready_ = false, told_ = false, failed_ = false;
};

SC_FEATURE(HitWeight);

}  // namespace
}  // namespace sc
