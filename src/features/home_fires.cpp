// A quiet word in the corner about the fires at home: which went out while the
// player was away, and which is about to.
//
// A fire burns down while one is out hunting, and one finds out by freezing, or
// by the meat that is still raw. When the player comes back to a fire they left
// burning, they are told if it is out or will not last long. Beside one that is
// about to go out they are told too, once, when they do not look at it anyway.
//
// All of it is read from the game's own fires. What burns is in one list of the
// game, on every player's computer (Rendering.FireParticle). The flames hang in
// one branch of the piece of building that is a campfire, and the script that
// knows about its wood in another, so the way from one to the other leads over
// the piece. A fire that burns down may be taken away by the game altogether:
// one that is no longer there is out as well.
//
// How fast the day of a world passes is a setting of it, so what is said in
// minutes is measured in real ones. Wood burns by the clock of the day, more than
// three times as fast in rain (CookingFireNew.FuelController.UpdateDrain).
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
SC_CLASS(Burning, "Rendering", "FireParticle");
SC_FIELD(AllBurning, Burning, "static System.Collections.Generic.List<Rendering.FireParticle> FireParticles", Obj*);
SC_CLASS(Piece, "Construction", "StructureElement");
SC_CLASS(Fire, "Construction", "CookingFireNew");
SC_FIELD(FireState, Fire, "Construction.CookingFireNew.FireSaveData _saveData", Obj*);
SC_FIELD(FireFuel, Fire, "Construction.CookingFireNew.FuelController _fuel", Obj*);
SC_CLASS(State, "Construction", "CookingFireNew.FireSaveData");
SC_FIELD(Lit, State, "System.Boolean <IsLit>k__BackingField", bool);
SC_FIELD(FuelLeft, State, "System.Single <Fuel>k__BackingField", float);
SC_FIELD(FuelFactor, State, "System.Single <FuelDrainRate>k__BackingField", float);
SC_CLASS(Fuel, "Construction", "CookingFireNew.FuelController");
// get_DrainRate is not what it says: only the factor of this fire, 0 to 1.
SC_FIELD(DrainRate, Fuel, "System.Single _drainRate", float);
SC_FIELD(DrainInRain, Fuel, "System.Single _drainRateRaining", float);
SC_CLASS(Weather, "TheForest.World", "WeatherSystem");
SC_FIELD(TheWeather, Weather, "static TheForest.World.WeatherSystem Instance", Obj*);
SC_FIELD(Clouds, Weather, "Sons.Atmosphere.CloudState _cloudState", int32_t);
SC_ENUM(kRaining, "Sons.Atmosphere.CloudState.Raining", 3);

constexpr float kHome = 18;         // m: back at the fire
constexpr float kAway = 45;         // m: gone from it
constexpr float kSoon = 3 * 60;     // s: what a returning player is told
constexpr float kNow = 45;          // s: what one beside it is told
constexpr float kFedAgain = 120;    // s: somebody has put wood on
constexpr float kListen = 1.5f;     // s to collect what there is to say
constexpr float kStays = 5;         // s a line stays
constexpr float kLookEvery = 1;     // s between two looks at the list of what burns
constexpr float kSamePlace = 1.5f;  // m: a fire that was rebuilt, with stones around it
constexpr size_t kMostOthers = 200; // flames that are no campfire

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
        if (frame.world != world_) {  // the fires of another world are no news
            fires_.clear();
            others_.clear();
            world_ = frame.world;
        }
        MeasureDay();
        if (frame.now >= look_) {
            look_ = frame.now + kLookEvery;
            LookForMore();
        }
        for (size_t i = fires_.size(); i-- > 0;)
            if (!unity::Alive(fires_[i].fire.Get()) && !Remember(frame, fires_[i]))
                fires_.erase(fires_.begin() + static_cast<std::ptrdiff_t>(i));
        for (Known& k : fires_)
            if (unity::Alive(k.fire.Get())) Follow(frame, k);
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
        others_.clear();
        look_ = 0;
        pace_ = 0;
        tell_ = 0;
        out_ = 0;
        lowest_ = 0;
        dying_ = said_ = false;
    }

private:
    struct Known {
        ManagedRef fire;
        int32_t flames = 0;      // the one in the game's list it was found by
        Vec3 at{};
        bool lit = false;        // when last seen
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

    void LookForMore() {
        for (Obj* burning : unity::ListItems(AllBurning.Get())) {
            if (!unity::Alive(burning)) continue;
            const int32_t id = unity::InstanceId(burning);
            if (std::find(others_.begin(), others_.end(), id) != others_.end()) continue;
            if (std::any_of(fires_.begin(), fires_.end(), [&](const Known& k) { return k.flames == id; })) continue;
            Obj* piece = unity::GetComponentInParent(burning, Piece);
            Obj* fire = piece ? unity::GetComponentInChildren(piece, Fire, true) : nullptr;
            // A standing torch has the same script, but nobody comes home to it.
            if (!fire || unity::Name(unity::GameObjectOf(piece)).starts_with("Standing")) {
                if (others_.size() >= kMostOthers) others_.clear();
                others_.push_back(id);
                continue;
            }
            const auto old = std::find_if(fires_.begin(), fires_.end(), [&](const Known& k) { return k.fire.Get() == fire; });
            if (old != fires_.end()) {  // lit again, or another of its flames
                old->flames = id;
                continue;
            }
            Known k;
            k.fire.Set(fire);
            k.flames = id;
            k.at = unity::Position(unity::TransformOf(fire));
            fires_.push_back(std::move(k));
            if (!said_) {
                said_ = true;
                LOGI("home_fires: follows the first fire; a second is %.0f s of the game's day", pace_);
            }
        }
    }

    // The game has taken a fire away. It is remembered until the player comes back
    // to the place; false when there is nothing to remember.
    bool Remember(const Frame& frame, Known& k) {
        const float gone = Distance(k.at, frame.playerPos);
        if (!k.away && gone > kAway) {
            k.away = k.theirs;
            k.leftLit = k.lit;
        }
        if (gone > kHome) return k.theirs && (k.away ? k.leftLit : k.lit);
        if (!k.away) return false;  // they were there and saw it
        const bool another = std::any_of(fires_.begin(), fires_.end(), [&](const Known& o) {
            return &o != &k && unity::Alive(o.fire.Get()) && Distance(o.at, k.at) < kSamePlace;
        });
        if (k.leftLit && !another) {
            ++out_;
            Soon(frame);
        }
        return false;
    }

    // Real seconds until it goes out; a very large number when that is not known.
    float Lasts(Obj* fire, Obj* state) const {
        Obj* fuel = FireFuel.Get(fire);
        if (!fuel) return 1e9f;
        Obj* weather = unity::OrNull(TheWeather.Get());
        const bool rain = weather && Clouds.Get(weather) == kRaining;
        const float perSecond = Clamp01(FuelFactor.Get(state)) * (rain ? DrainInRain : DrainRate).Get(fuel) * pace_;
        return perSecond > 0 ? FuelLeft.Get(state) / perSecond : 1e9f;
    }

    void Follow(const Frame& frame, Known& k) {
        const float gone = Distance(k.at, frame.playerPos);
        if (gone > kHome && k.away) return;  // nothing to ask while one is out
        Obj* fire = k.fire.Get();
        Obj* state = FireState.Get(fire);
        if (!state) return;
        const bool lit = k.lit = Lit.Get(state);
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
    std::vector<int32_t> others_;  // flames that belong to no campfire
    uint32_t world_ = 0;
    float pace_ = 0;
    double look_ = 0;
    double tell_ = 0;  // when to speak; 0: nothing to say
    int out_ = 0;
    float lowest_ = 0;
    bool dying_ = false, said_ = false;
};
SC_FEATURE(HomeFires);

}  // namespace
}  // namespace sc
