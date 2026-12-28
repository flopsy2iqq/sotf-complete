// A quiet word in the corner about the fires at home: which went out while the
// player was away, and which is about to.
//
// A fire burns down while one is out hunting, and one finds out by freezing, or
// by the meat that is still raw. When the player comes back to a fire they left
// burning, they are told if it is out or will not last long. Beside one that is
// about to go out they are told too, once, when they do not look at it anyway.
//
// All of it is read from the game's own fires. A burning one is found by its
// light: the game keeps no list of them. How fast the day of a world passes is a
// setting of it, so what is said in minutes is measured in real ones.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "feature.h"
#include "handy_keys.h"

namespace sc {
namespace {

SC_BINDINGS("home_fires");
SC_CLASS(DayTime, "Sons.Environment", "TimeOfDayHolder");
SC_METHOD(DaySeconds, DayTime, "static System.Double GetTimeOfDayDelta()", double());  // that passed in this frame
SC_CLASS(Light, "UnityEngine", "Light");
SC_CLASS(Fire, "Construction", "CookingFireNew");
SC_FIELD(FireState, Fire, "Construction.CookingFireNew.FireSaveData _saveData", Obj*);
SC_FIELD(FireFuel, Fire, "Construction.CookingFireNew.FuelController _fuel", Obj*);
SC_CLASS(State, "Construction", "CookingFireNew.FireSaveData");
SC_FIELD(Lit, State, "System.Boolean <IsLit>k__BackingField", bool);
SC_FIELD(FuelLeft, State, "System.Single <Fuel>k__BackingField", float);
SC_FIELD(FuelFactor, State, "System.Single <FuelDrainRate>k__BackingField", float);
SC_CLASS(Fuel, "Construction", "CookingFireNew.FuelController");
SC_METHOD(DrainRate, Fuel, "System.Single get_DrainRate()", float(Obj*));  // more in heavy rain

constexpr float kHome = 18;         // m: back at the fire
constexpr float kAway = 45;         // m: gone from it
constexpr float kSoon = 5 * 60;     // s: what a returning player is told
constexpr float kNow = 45;          // s: what one beside it is told
constexpr float kFedAgain = 120;    // s: somebody has put wood on
constexpr float kListen = 1.5f;     // s to collect what there is to say
constexpr float kStays = 5;         // s a line stays
constexpr int kPerTick = 8;         // lights looked at in a tick

class HomeFires final : public Feature {
public:
    HomeFires()
        : Feature({.id = "home_fires",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"News of the fires at home", "Вести об огне дома"},
                   .help = {"When you come home, a line in the corner says whether a fire you left burning is out or will "
                            "not last long. You are told as well when one beside you is about to go out",
                            "Когда вы возвращаетесь домой, строчка в углу скажет, если оставленный гореть костёр погас "
                            "или скоро погаснет. О том, что вот-вот погаснет костёр рядом, тоже будет сказано"},
                   .interval = 0.25f,
                   .bindings = &sc_bindings,
                   .needs = {handy::KeysReady}}) {}

    void Tick(const Frame& frame) override {
        if (frame.unseen) return;
        MeasureDay();
        LookForMore(frame);
        for (size_t i = fires_.size(); i-- > 0;)
            if (!unity::Alive(fires_[i].fire.Get())) fires_.erase(fires_.begin() + static_cast<std::ptrdiff_t>(i));
        for (Known& k : fires_) Follow(frame, k);
        if (tell_ > 0 && frame.now >= tell_ && handy::PlayerActs(frame)) {
            Say(frame);
            tell_ = 0;
            out_ = 0;
            lowest_ = 0;
            dying_ = false;
        }
    }

    void Reset() override {
        fires_.clear();
        lights_.Restart();
        pace_ = 0;
        tell_ = 0;
        out_ = 0;
        lowest_ = 0;
        dying_ = said_ = false;
    }

private:
    struct Known {
        ManagedRef fire;
        Vec3 at{};
        bool theirs = false;     // the player was beside it while it burned: no camp seen from a hill
        bool away = false;       // and has gone from it since
        bool leftLit = false;    // burning when they went
        bool warned = false;     // that it is about to go out
    };

    // Seconds of the game's day in one real second.
    void MeasureDay() {
        const float dt = unity::DeltaTime();
        if (dt <= 0) return;
        const auto pace = static_cast<float>(DaySeconds() / dt);
        // A jump of the clock, as after sleeping, is no pace.
        if (!(pace > 0) || pace > 5000) return;
        pace_ = pace_ > 0 ? Lerp(pace_, pace, 0.1f) : pace;
    }

    void LookForMore(const Frame& frame) {
        lights_.Step(frame.now, kPerTick, [&](Obj* light) {
            Obj* fire = unity::GetComponentInParent(light, Fire);
            if (!fire || std::any_of(fires_.begin(), fires_.end(), [&](const Known& k) { return k.fire.Get() == fire; }))
                return;
            Known k;
            k.fire.Set(fire);
            k.at = unity::Position(unity::TransformOf(fire));
            fires_.push_back(std::move(k));
            if (!said_) {
                said_ = true;
                LOGI("home_fires: follows the first fire; a second is %.0f s of the game's day", pace_);
            }
        });
    }

    // Real seconds until it goes out; a very large number when that is not known.
    float Lasts(Obj* fire, Obj* state) const {
        Obj* fuel = FireFuel.Get(fire);
        const float perSecond = fuel ? Clamp01(FuelFactor.Get(state)) * DrainRate(fuel) * pace_ : 0;
        return perSecond > 0 ? FuelLeft.Get(state) / perSecond : 1e9f;
    }

    void Follow(const Frame& frame, Known& k) {
        const float gone = Distance(k.at, frame.playerPos);
        if (gone > kHome && k.away) return;  // nothing to ask while one is out
        Obj* fire = k.fire.Get();
        Obj* state = FireState.Get(fire);
        if (!state) return;
        const bool lit = Lit.Get(state);
        if (gone > kAway) {
            k.away = k.theirs;
            k.leftLit = lit;
            return;
        }
        if (gone > kHome) return;
        k.theirs |= lit;
        // Only whoever runs the world knows how much wood is left.
        const float lasts = lit && frame.IsHost() ? Lasts(fire, state) : 1e9f;
        if (k.away) {
            k.away = false;
            if (k.leftLit && !lit) {
                ++out_;
                Soon(frame);
            } else if (lit && lasts < kSoon) {
                lowest_ = lowest_ > 0 ? std::min(lowest_, lasts) : lasts;
                k.warned = lasts < kNow;
                Soon(frame);
            }
            return;
        }
        if (!lit || lasts > kFedAgain) {
            k.warned = false;
        } else if (lasts < kNow && !k.warned) {
            k.warned = true;
            const Vec3 to = k.at - frame.cameraPos;
            if (Length(to) < 4 && Dot(Normalized(to), frame.cameraForward) > 0.9f) return;  // they see it
            dying_ = true;
            Soon(frame);
        }
    }
    void Soon(const Frame& frame) {
        if (tell_ <= 0) tell_ = frame.now + kListen;
    }

    void Say(const Frame& frame) {
        char en[160], ru[200];
        if (out_ > 1) {
            std::snprintf(en, sizeof(en), "%d of the fires you left have gone out", out_);
            std::snprintf(ru, sizeof(ru), "Погасло оставленных костров: %d", out_);
        } else if (out_ == 1) {
            std::snprintf(en, sizeof(en), "The fire you left has gone out");
            std::snprintf(ru, sizeof(ru), "Костёр, который вы оставили, погас");
        } else if (dying_) {
            std::snprintf(en, sizeof(en), "A fire nearby is about to go out");
            std::snprintf(ru, sizeof(ru), "Костёр рядом вот-вот погаснет");
        } else {
            const int minutes = std::max(1, static_cast<int>(std::lround(lowest_ / 60)));
            std::snprintf(en, sizeof(en), "The fire here burns for about %d min more", minutes);
            std::snprintf(ru, sizeof(ru), "Костру здесь гореть ещё около %d мин", minutes);
        }
        const bool shown = handy::Tell(frame, {en, ru}, kStays);
        LOGI("home_fires: %s%s", en, shown ? "" : " (the player has these messages off)");
    }

    std::vector<Known> fires_;
    unity::Scan lights_{Light, 5.0f};
    float pace_ = 0;
    double tell_ = 0;  // when to speak; 0: nothing to say
    int out_ = 0;
    float lowest_ = 0;
    bool dying_ = false, said_ = false;
};
SC_FEATURE(HomeFires);

}  // namespace
}  // namespace sc
