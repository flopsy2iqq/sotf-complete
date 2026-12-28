// How long the fire still burns, how far the food, the dried meat or the plant
// is: a few words under the crosshair while the player looks at one of them.
//
// What they look at is what the game's own key would act on. That key reaches
// 1.7 m, and a plant that still grows takes none: a fire from further away and
// the plants are found among all of them, by the line of sight.
//
// The game keeps every one of these times in seconds of its own day. How fast
// that day passes is a setting of each world, and it is much faster in some, so
// what is said in minutes is real minutes.
//
// In co-op only the host counts how far food and dried meat are. A guest gets
// the fires and the plants, which the game shares anyway.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "build_text.h"
#include "feature.h"
#include "settings.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("look_info");
SC_CLASS(Grabber, "Sons.Gameplay.Grabber", "Grabber");
SC_METHOD(HasFocus, Grabber, "static System.Boolean get_IsFocused()", bool());
SC_METHOD(Focus, Grabber, "static UnityEngine.Collider get_FocusedCollider()", Obj*());
SC_CLASS(DayTime, "Sons.Environment", "TimeOfDayHolder");
SC_METHOD(DaySeconds, DayTime, "static System.Double GetTimeOfDayDelta()", double());  // that passed in this frame

SC_CLASS(Fire, "Construction", "CookingFireNew");
SC_FIELD(FireState, Fire, "Construction.CookingFireNew.FireSaveData _saveData", Obj*);
SC_FIELD(FireFuel, Fire, "Construction.CookingFireNew.FuelController _fuel", Obj*);
SC_FIELD(FireSurface, Fire, "Sons.Gameplay.Cooking.CookingSurface _cookingSurface", Obj*);
SC_CLASS(State, "Construction", "CookingFireNew.FireSaveData");
SC_FIELD(Lit, State, "System.Boolean <IsLit>k__BackingField", bool);
SC_FIELD(FuelLeft, State, "System.Single <Fuel>k__BackingField", float);
SC_FIELD(FuelFactor, State, "System.Single <FuelDrainRate>k__BackingField", float);
SC_CLASS(Fuel, "Construction", "CookingFireNew.FuelController");
// Not get_DrainRate: that one gives the fire's FuelDrainRate again, the part that the stones around it leave.
SC_FIELD(DrainDry, Fuel, "System.Single _drainRate", float);
SC_FIELD(DrainRaining, Fuel, "System.Single _drainRateRaining", float);
SC_CLASS(Flame, "Rendering", "FireParticle");
SC_FIELD(Flames, Flame, "static System.Collections.Generic.List<Rendering.FireParticle> FireParticles", Obj*);  // that burn
SC_CLASS(Piece, "Construction", "StructureElement");

SC_CLASS(Surface, "Sons.Gameplay.Cooking", "CookingSurface");
SC_FIELD(PotOn, Surface, "Sons.Gameplay.Cooking.CookingPot _cookingPot", Obj*);
SC_CLASS(Pot, "Sons.Gameplay.Cooking", "CookingPot");
SC_FIELD(PotLeft, Pot, "System.Single _cookTimeRemaining", float);
SC_METHOD(PotCooks, Pot, "System.Boolean get_IsCooking()", bool(Obj*));
SC_CLASS(Spot, "Sons.Gameplay.Cooking", "CookingSurfaceHookPoint");
SC_FIELD(Food, Spot, "Sons.Gameplay.PickUp _attachedPickup", Obj*);
SC_FIELD(CookLeft, Spot, "System.Single _cookTimeRemaining", float);
SC_FIELD(BurnLeft, Spot, "System.Single _burntTimeRemaining", float);

SC_CLASS(Hook, "Sons.Gameplay", "ItemHookPoint");
SC_FIELD(OnHook, Hook, "Sons.Gameplay.PickUp _attachedPickup", Obj*);
SC_CLASS(DryingHook, "Sons.Gameplay", "DryingRackHookPoint");
SC_FIELD(DryDays, DryingHook, "System.Single _requiredCureTimeGameDays", float);
SC_FIELD(DryLeft, DryingHook, "System.Single _remainingCureTimeSeconds", float);

SC_CLASS(Gardens, "Sons.Gameplay.Gardening", "GardenPlotSaveManager");
SC_FIELD(AllPlots, Gardens, "static System.Collections.Generic.List<Sons.Gameplay.Gardening.GardenPlot> _gardenPlots", Obj*);
SC_CLASS(Plot, "Sons.Gameplay.Gardening", "GardenPlot");
SC_FIELD(GrowLeft, Plot, "System.Single _growTimeSecondsRemaining", float);
SC_FIELD(GrowTime, Plot, "System.Single _totalGrowTimeSeconds", float);
SC_FIELD(Growing, Plot, "System.Boolean _isGrowing", bool);
SC_FIELD(Occupied, Plot, "System.Boolean _plotIsOccupied", bool);
SC_FIELD(GrowthRests, Plot, "System.Boolean _pauseGrowth", bool);

constexpr float kFade = 0.18f;      // s
constexpr float kReach = 2.6f;      // m to a plant
constexpr float kBeside = 0.45f;    // m from the line of sight
constexpr float kFireReach = 4.5f, kFireBeside = 0.6f;
constexpr double kSeek = 0.12;      // s between two looks along the line of sight
constexpr float kInTheHead = 2.5f;  // m from the feet; a camera further away is not the player's eye
constexpr float kAsk = 0.4f;        // s between two readings of the same thing
constexpr float kDay = 24 * 60 * 60;

// "45 s", "6 min", "2 h": as much as a glance needs.
std::string Span(float seconds) {
    char out[40];
    const Text* unit;
    int n;
    static constexpr Text kSeconds{"%d s", "%d с"}, kMinutes{"%d min", "%d мин"}, kHours{"%d h", "%d ч"};
    if (seconds < 90) {
        n = std::max(5, static_cast<int>(std::lround(seconds / 5)) * 5);
        unit = &kSeconds;
    } else if (seconds < 90 * 60) {
        n = static_cast<int>(std::lround(seconds / 60));
        unit = &kMinutes;
    } else {
        n = static_cast<int>(std::lround(seconds / 3600));
        unit = &kHours;
    }
    std::snprintf(out, sizeof(out), settings::Say(*unit), n);
    return out;
}
std::string Fill(const Text& text, const std::string& what) {
    char out[128];
    std::snprintf(out, sizeof(out), settings::Say(text), what.c_str());
    return out;
}
std::string Share(const Text& text, float share) {
    return Fill(text, std::to_string(static_cast<int>(Clamp01(share) * 99.5f)));  // 100 only when it is done
}

class LookInfo final : public Feature {
public:
    LookInfo()
        : Feature({.id = "look_info",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .title = {"How much longer", "Сколько ещё"},
                   .help = {"Look at a fire, at food on it, at a drying rack or a plant in a garden, and a few words "
                            "under the crosshair say how far it is. As a guest you see fires and plants only",
                            "Посмотрите на костёр, на еду над ним, на сушилку или на грядку, и пара слов под прицелом "
                            "скажет, сколько ещё ждать. В гостях видно только костры и грядки"},
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready, build::TextReady}}) {}

    void Tick(const Frame& frame) override {
        const bool may = !frame.inInventory && !frame.paused && !frame.constructing && !frame.unseen &&
                         Distance(frame.cameraPos, frame.playerPos) < kInTheHead;
        Look(frame, may);
        if (what_ != What::kNothing) MeasureDay();
        if (what_ != What::kNothing && frame.now >= ask_) {
            ask_ = frame.now + kAsk;
            ui::FollowGameLanguage(frame.now);
            why_ = "it is done, or empty";
            const std::string now = Words(frame);
            has_ = !now.empty();
            if (!has_) Explain(why_);
            if (has_) text_ = now;
            if (has_ && !said_) {
                said_ = true;
                LOGI("look_info: the first words are about %s; a second is %.0f s of the game's day",
                     kNames[static_cast<size_t>(what_)], pace_);
            }
        }
        const bool show = may && what_ != What::kNothing && has_;
        alpha_ = Clamp01(alpha_ + (show ? frame.dt : -frame.dt) / kFade);
        if (!label_.Show(text_, alpha_ * 0.92f, frame.now)) Explain("the game's interface has no place for them");
    }

    void Reset() override {
        label_.Destroy();
        thing_.Reset();
        text_.clear();
        what_ = What::kNothing;
        focus_ = nullptr;
        said_why_ = nullptr;
        alpha_ = 0;
        pace_ = 0;
        ask_ = seek_ = 0;
        has_ = said_ = focused_ = false;
    }

private:
    enum class What { kNothing, kFood, kDrying, kFire, kPlant };
    static constexpr const char* kNames[] = {"nothing", "food on a fire", "a drying rack", "a fire", "a plant"};

    // Seconds of the game's day in one real second.
    void MeasureDay() {
        const float dt = unity::DeltaTime();
        if (dt <= 0) return;
        const auto pace = static_cast<float>(DaySeconds() / dt);
        // A jump of the clock, as after sleeping, is no pace.
        if (!(pace > 0) || pace > 5000) return;
        pace_ = pace_ > 0 ? Lerp(pace_, pace, 0.1f) : pace;
    }
    float Real(float daySeconds) const { return pace_ > 0 ? daySeconds / pace_ : 0; }

    struct Seen {
        What what = What::kNothing;
        Obj* thing = nullptr;
    };

    void Look(const Frame& frame, bool may) {
        Obj* focus = may && HasFocus() ? unity::OrNull(Focus()) : nullptr;
        if (focus != focus_) {
            focus_ = focus;
            const Seen seen = focus ? Of(focus, frame) : Seen{};
            focused_ = seen.thing != nullptr;
            if (focused_) Set(seen);
            seek_ = 0;
        }
        if (what_ != What::kNothing && !unity::Alive(thing_.Get())) {
            Set({});
            focused_ = false;
        }
        if (focused_ || frame.now < seek_) return;
        seek_ = frame.now + kSeek;
        Seen seen;
        if (may) {
            if (Obj* plot = PlotAhead(frame)) seen = {What::kPlant, plot};
            else if (Obj* fire = FireAhead(frame)) seen = {What::kFire, fire};
        }
        Set(seen);
    }

    // What has the focus. The smaller one is on the larger one.
    static Seen Of(Obj* focus, const Frame& frame) {
        if (frame.IsHost()) {
            if (Obj* spot = unity::GetComponentInParent(focus, Spot); spot && unity::Alive(Food.Get(spot)))
                return {What::kFood, spot};
            if (Obj* hook = unity::GetComponentInParent(focus, DryingHook)) return {What::kDrying, hook};
        }
        if (Obj* fire = unity::GetComponentInParent(focus, Fire)) return {What::kFire, fire};
        return {};
    }

    void Set(Seen seen) {
        if (seen.what == what_ && seen.thing == thing_.Get()) return;
        what_ = seen.what;
        thing_.Set(seen.thing);
        ask_ = 0;
        has_ = false;
    }

    // How far from the line of sight something is that stands at this place; -1:
    // behind the player, or too far away. The line may pass above the place, as
    // plants and flames are half a metre high, but not below.
    static float Beside(Vec3 at, const Frame& frame, float reach) {
        const Vec3 to = at - frame.cameraPos;
        const float along = Dot(to, frame.cameraForward);
        if (along <= 0 || along > reach) return -1;
        Vec3 off = to - frame.cameraForward * along;
        if (off.y < 0) off.y = std::min(0.0f, off.y + 0.5f);
        return Length(off);
    }

    static Obj* PlotAhead(const Frame& frame) {
        Obj* best = nullptr;
        float nearest = kBeside;
        for (Obj* plot : unity::ListItems(AllPlots.Get())) {
            if (!unity::Alive(plot) || !Growing.Get(plot) || !Occupied.Get(plot)) continue;
            const float beside = Beside(unity::Position(unity::TransformOf(plot)), frame, kReach);
            if (beside < 0 || beside >= nearest) continue;
            nearest = beside;
            best = plot;
        }
        return best;
    }

    // Every flame of the world is in the list, torches and burning things, too.
    // The flames of a fire hang next to its CookingFireNew, not below it.
    static Obj* FireAhead(const Frame& frame) {
        Obj* best = nullptr;
        float nearest = kFireBeside;
        for (Obj* flame : unity::ListItems(Flames.Get())) {
            if (!unity::Alive(flame)) continue;
            const float beside = Beside(unity::Position(unity::TransformOf(flame)), frame, kFireReach);
            if (beside < 0 || beside >= nearest) continue;
            Obj* fire = unity::GetComponentInParent(flame, Fire);
            if (!fire)
                if (Obj* piece = unity::GetComponentInParent(flame, Piece))
                    fire = unity::GetComponentInChildren(piece, Fire);
            if (!fire) continue;
            nearest = beside;
            best = fire;
        }
        return best;
    }

    // Once each: why there are no words although there is something in front of the player.
    void Explain(const char* why) {
        if (said_why_ == why || what_ == What::kNothing) return;
        said_why_ = why;
        LOG_LIMITED(Info, 8, "look_info: %s in front of the player, but no words: %s",
                    kNames[static_cast<size_t>(what_)], why);
    }

    std::string Words(const Frame& frame) {
        Obj* thing = thing_.Get();
        switch (what_) {
            case What::kFood: return OfFood(thing);
            case What::kDrying: {
                const float whole = DryDays.Get(thing) * kDay, left = DryLeft.Get(thing);
                if (!unity::Alive(OnHook.Get(thing)) || whole <= 0 || left <= 0) return {};
                return Share({"Dried: %s%%", "Высушено: %s%%"}, 1 - left / whole);
            }
            case What::kFire: return OfFire(thing, frame);
            case What::kPlant: {
                const float whole = GrowTime.Get(thing);
                if (whole <= 0) return {};
                const float share = 1 - GrowLeft.Get(thing) / whole;
                if (GrowthRests.Get(thing) && frame.season == Season::kWinter)
                    return Share({"Grown: %s%%, rests until spring", "Выросло: %s%%, зимой не растёт"}, share);
                return Share({"Grown: %s%%", "Выросло: %s%%"}, share);
            }
            default: return {};
        }
    }

    std::string OfFood(Obj* spot) {
        if (!unity::Alive(Food.Get(spot))) return {};
        if (pace_ <= 0) return Nothing(kStandsStill);
        if (const float left = CookLeft.Get(spot); left > 0) return Fill({"Done in %s", "Готово через %s"}, Span(Real(left)));
        if (const float left = BurnLeft.Get(spot); left > 0)
            return Fill({"Done! Burns in %s", "Готово! Сгорит через %s"}, Span(Real(left)));
        return {};
    }

    std::string OfFire(Obj* fire, const Frame& frame) {
        if (Obj* surface = FireSurface.Get(fire); unity::Alive(surface) && pace_ > 0)
            if (Obj* pot = PotOn.Get(surface); pot && PotCooks(pot) && PotLeft.Get(pot) > 0)
                return Fill({"Done in %s", "Готово через %s"}, Span(Real(PotLeft.Get(pot))));
        Obj* state = FireState.Get(fire);
        Obj* fuel = FireFuel.Get(fire);
        if (!state || !fuel) return Nothing("it has no fuel to count");
        if (!Lit.Get(state)) return Nothing("it does not burn");
        if (pace_ <= 0) return Nothing(kStandsStill);
        const float rate = (frame.rain == Rain::kHeavy ? DrainRaining : DrainDry).Get(fuel);
        const float perSecond = Clamp01(FuelFactor.Get(state)) * rate * pace_;
        if (perSecond <= 0) return Nothing("it burns for ever");
        return Fill({"Burns for %s more", "Гореть ещё %s"}, Span(FuelLeft.Get(state) / perSecond));
    }

    static constexpr const char* kStandsStill = "the time of day stands still, and with it fires and food";
    std::string Nothing(const char* why) {
        why_ = why;
        return {};
    }

    build::CrosshairText label_;
    What what_ = What::kNothing;
    ManagedRef thing_;
    Obj* focus_ = nullptr;  // only compared
    std::string text_;
    const char *why_ = "", *said_why_ = nullptr;
    float alpha_ = 0, pace_ = 0;
    double ask_ = 0, seek_ = 0;
    bool has_ = false, said_ = false;
    bool focused_ = false;  // the thing is what the game's key would act on
};
SC_FEATURE(LookInfo);

}  // namespace
}  // namespace sc
