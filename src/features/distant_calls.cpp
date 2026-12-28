// Calls from afar: a woodpecker, a loon, crows.
//
// The bed of the forest already has the small birds of morning and evening, toads
// and owls. These recordings lie in the game's banks and are never played:
//  - a loon at dusk, at night and before sunrise, from the side of a lake that
//    really is there;
//  - a woodpecker at its work on a dry day, where trees stand around;
//  - a few crows in the distance on a day in autumn or winter, when the bed is
//    all but silent.
// Seldom, one at a time, and never while the forest holds its breath
// (wildlife_hush): then something is near, and a call would say otherwise.
#include "life_places.h"
#include "life_stage.h"
#include "life_voice.h"
#include "sky_fx.h"

namespace sc {
namespace {

SC_BINDINGS("distant_calls");

class DistantCalls final : public Feature {
public:
    DistantCalls()
        : Feature({.id = "distant_calls",
                   .section = "sound",
                   .title = {"Calls from afar", "Далёкие голоса"},
                   .help = {"A loon on a lake at night, a woodpecker by day, crows in autumn and winter: seldom, and "
                            "only where they belong",
                            "Гагара на озере ночью, дятел днём, вороны осенью и зимой: изредка и только там, где им "
                            "место"},
                   .interval = 0.05f,
                   .bindings = &sc_bindings,
                   .needs = {life::PlacesReady, fmod::Ready}}) {}

    Option<float> amount{this, "amount", 1, 0.25f, 4, {"How often", "Как часто"}, 0.25f};
    Option<float> loudness{this, "volume_db", 0, -12, 6, {"Louder or quieter, dB", "Громче или тише, дБ"}, 1};

    void Tick(const Frame& frame) override {
        for (life::Voice* voice : {&forest_, &loon_, &woodpecker_, &crow_}) voice->WarmUp(frame);
        const bool stays = frame.inOutsideWorld && !frame.inCave && !frame.underwater && frame.rain <= Rain::kLight &&
                           !Hushed(frame);
        if (const int kind = stage_.Asked(); kind >= 0 && !frame.unseen) {
            call_.Stop();
            staged_ = Start(frame, static_cast<What>(kind + 1), life::InView(frame.cameraPos, frame.cameraForward, 45, 0.2f));
            if (staged_) stage_.Shown(1, stage_.Kinds()[static_cast<size_t>(kind)], 45, 0);
            else stage_.Refuse("the sound did not start");
        }
        if (what_ != What::kNothing) return Go(frame, stays || staged_);
        if (!stays || frame.gameDt <= 0 || frame.unseen) return;
        wait_ -= frame.gameDt * amount;
        if (wait_ > 0) return;
        wait_ = Begin(frame) ? dice_.In(110, 260) : 12;
    }

    void Reset() override {
        call_.Stop();
        what_ = What::kNothing;
        staged_ = false;
        wait_ = 40;
        for (life::Voice* voice : {&forest_, &loon_, &woodpecker_, &crow_}) voice->Forget();
    }

private:
    enum class What { kNothing, kLoon, kWoodpecker, kCrows };

    // wildlife_hush has turned the bed of the forest down.
    bool Hushed(const Frame& frame) {
        fmod::Instance playing[4];
        for (const fmod::Instance& bed : forest_.Event(frame).Instances(playing))
            if (bed.IsPlaying() && bed.Volume() < 0.6f) return true;
        return false;
    }

    bool Begin(const Frame& frame) {
        const sky::State sky = sky::Look();
        if (!sky.known || sky.storm > 0.2f) return false;
        const bool winter = frame.season == Season::kWinter;
        if (sky.sunHeight < 4) {
            if (winter) return false;  // it has gone to the coast
            // A lake it could sit on, somewhere around.
            const Vec3 spot = frame.playerPos + dice_.Sideways() * dice_.In(35, 130);
            life::Water water;
            return life::LakeAt(spot, &water) && Start(frame, What::kLoon, {spot.x, water.height, spot.z});
        }
        if (frame.wetness > 0.6f) return false;
        life::Treetops(frame.playerPos + dice_.Sideways() * 45.0f, 25, 12, &trees_);
        if (trees_.size() < 6) return false;
        const Vec3 tree = trees_[static_cast<size_t>(dice_.Next() * static_cast<float>(trees_.size()))].at;
        const bool crows = winter || (frame.season == Season::kAutumn && dice_.Next() < 0.6f);
        return Start(frame, crows ? What::kCrows : What::kWoodpecker, tree);
    }

    bool Start(const Frame& frame, What what, Vec3 from) {
        from_ = from;
        const float gain = DbToGain(loudness);
        if (what == What::kLoon) {
            // Its event goes on for ever: one call, then it fades.
            if (!call_.Start(loon_.Event(frame), Near(frame), gain)) return false;
            left_ = dice_.In(4.5f, 7);
        } else if (what == What::kWoodpecker) {
            // A recording without a side, so quiet that nobody asks for one.
            if (!call_.Start(woodpecker_.Event(frame), Near(frame), gain * DbToGain(-9))) return false;
            left_ = dice_.In(12, 22);
        } else {
            if (!crow_.Event(frame)) return false;
            caws_ = static_cast<int>(dice_.In(2, 5.5f));
            next_ = 0;
            left_ = 25;
        }
        what_ = what;
        LOGI("distant_calls: %s, from a place %.0f m away",
             what == What::kLoon ? "a loon" : what == What::kWoodpecker ? "a woodpecker" : "crows",
             Distance(from, frame.cameraPos));
        return true;
    }

    void Go(const Frame& frame, bool stays) {
        if (frame.gameDt <= 0) return;
        left_ -= frame.gameDt;
        if (what_ != What::kCrows) {
            call_.Get().SetPosition(Near(frame));
        } else if (stays && (next_ -= frame.gameDt) <= 0) {
            crow_.Once(frame, from_, DbToGain(loudness) * dice_.In(0.7f, 1.1f), 8);
            next_ = dice_.In(0.8f, 4);
            if (--caws_ <= 0) left_ = 0;
        }
        if (left_ > 0 && stays) return;
        call_.Stop();
        what_ = What::kNothing;
        staged_ = false;
    }

    // The game lets the loon end after 60 m: it is played near the ear, from the side of its lake.
    Vec3 Near(const Frame& frame) const { return frame.cameraPos + Normalized(from_ - frame.cameraPos) * 11.0f; }

    life::Stage stage_{"distant_calls", {"loon", "woodpecker", "crows"}};  // in the order of What
    life::Dice dice_;
    fmod::OwnEvent call_;
    life::Voice forest_{"event:/SotF Events/Ambient/Biomes/SotF_default_amb"},
        loon_{"event:/ambient/fauna/ambient_creatures/birdcalls/loon"}, woodpecker_{"event:/ambient/amb_streamed/woodpecker"},
        crow_{"event:/ambient/fauna/crows/crow"};
    std::vector<life::Treetop> trees_;
    What what_ = What::kNothing;
    Vec3 from_{};
    float wait_ = 40, left_ = 0, next_ = 0;
    int caws_ = 0;
    bool staged_ = false;  // the autopilot wanted it, whatever is near
};
SC_FEATURE(DistantCalls);

}  // namespace
}  // namespace sc
