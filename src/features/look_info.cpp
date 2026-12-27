// How long the fire still burns, how far the food, the dried meat or the plant
// is: a few words under the crosshair while the player looks at one of them.
//
// What they look at is what the game's own key would act on. Only a plant that
// still grows takes no key; it is found among the plots of all gardens, by the
// line of sight.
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
SC_METHOD(DrainRate, Fuel, "System.Single get_DrainRate()", float(Obj*));  // more in heavy rain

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
        const bool may = !frame.inInventory && !frame.paused && !frame.constructing && !frame.unseen;
        Look(frame, may);
        if (what_ != What::kNothing) MeasureDay();
        if (what_ != What::kNothing && frame.now >= ask_) {
            ask_ = frame.now + kAsk;
            ui::FollowGameLanguage(frame.now);
            const std::string now = Words(frame);
            has_ = !now.empty();
            if (has_) text_ = now;
            if (has_ && !said_) {
                said_ = true;
                LOGI("look_info: the first words are about %s; a second is %.0f s of the game's day",
                     kNames[static_cast<size_t>(what_)], pace_);
            }
        }
        const bool show = may && what_ != What::kNothing && has_;
        alpha_ = Clamp01(alpha_ + (show ? frame.dt : -frame.dt) / kFade);
        label_.Show(text_, alpha_ * 0.92f, frame.now);
    }

    void Reset() override {
        label_.Destroy();
        thing_.Reset();
        text_.clear();
        what_ = What::kNothing;
        focus_ = nullptr;
        alpha_ = 0;
        pace_ = 0;
        ask_ = plants_ = 0;
        has_ = said_ = false;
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

    void Look(const Frame& frame, bool may) {
        Obj* focus = may && HasFocus() ? unity::OrNull(Focus()) : nullptr;
        if (focus) {
            if (focus != focus_) Turn(focus, frame);
            focus_ = focus;
        } else if (focus_) {
            Set(What::kNothing, nullptr);
            focus_ = nullptr;
        }
        if (!unity::Alive(thing_.Get()) && what_ != What::kNothing) Set(What::kNothing, nullptr);
        if ((what_ == What::kNothing || what_ == What::kPlant) && frame.now >= plants_) {
            plants_ = frame.now + 0.12;
            Obj* plot = may ? PlotAhead(frame) : nullptr;
            if (plot || what_ == What::kPlant) Set(plot ? What::kPlant : What::kNothing, plot);
        }
    }

    // Another thing has the focus. The smaller one is on the larger one.
    void Turn(Obj* focus, const Frame& frame) {
        if (frame.IsHost()) {
            if (Obj* spot = unity::GetComponentInParent(focus, Spot); spot && unity::Alive(Food.Get(spot)))
                return Set(What::kFood, spot);
            if (Obj* hook = unity::GetComponentInParent(focus, DryingHook)) return Set(What::kDrying, hook);
        }
        Obj* fire = unity::GetComponentInParent(focus, Fire);
        Set(fire ? What::kFire : What::kNothing, fire);
    }

    void Set(What what, Obj* thing) {
        if (what == what_ && thing == thing_.Get()) return;
        what_ = what;
        thing_.Set(thing);
        ask_ = 0;
        has_ = false;
    }

    static Obj* PlotAhead(const Frame& frame) {
        Obj* best = nullptr;
        float nearest = kBeside;
        for (Obj* plot : unity::ListItems(AllPlots.Get())) {
            if (!unity::Alive(plot) || !Growing.Get(plot) || !Occupied.Get(plot)) continue;
            const Vec3 to = unity::Position(unity::TransformOf(plot)) - frame.cameraPos;
            const float along = Dot(to, frame.cameraForward);
            if (along <= 0 || along > kReach) continue;
            // A plant stands on its plot: the line may pass above it, but not below.
            Vec3 off = to - frame.cameraForward * along;
            if (off.y < 0) off.y = std::min(0.0f, off.y + 0.5f);
            const float beside = Length(off);
            if (beside < nearest) {
                nearest = beside;
                best = plot;
            }
        }
        return best;
    }

    std::string Words(const Frame& frame) const {
        Obj* thing = thing_.Get();
        switch (what_) {
            case What::kFood: return OfFood(thing);
            case What::kDrying: {
                const float whole = DryDays.Get(thing) * kDay, left = DryLeft.Get(thing);
                if (!unity::Alive(OnHook.Get(thing)) || whole <= 0 || left <= 0) return {};
                return Share({"Dried: %s%%", "Высушено: %s%%"}, 1 - left / whole);
            }
            case What::kFire: return OfFire(thing);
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

    std::string OfFood(Obj* spot) const {
        if (!unity::Alive(Food.Get(spot)) || pace_ <= 0) return {};
        if (const float left = CookLeft.Get(spot); left > 0) return Fill({"Done in %s", "Готово через %s"}, Span(Real(left)));
        if (const float left = BurnLeft.Get(spot); left > 0)
            return Fill({"Done! Burns in %s", "Готово! Сгорит через %s"}, Span(Real(left)));
        return {};
    }

    std::string OfFire(Obj* fire) const {
        if (Obj* surface = FireSurface.Get(fire); unity::Alive(surface) && pace_ > 0)
            if (Obj* pot = PotOn.Get(surface); pot && PotCooks(pot) && PotLeft.Get(pot) > 0)
                return Fill({"Done in %s", "Готово через %s"}, Span(Real(PotLeft.Get(pot))));
        Obj* state = FireState.Get(fire);
        Obj* fuel = FireFuel.Get(fire);
        if (!state || !fuel || !Lit.Get(state)) return {};
        const float perSecond = Clamp01(FuelFactor.Get(state)) * DrainRate(fuel) * pace_;
        if (perSecond <= 0) return {};
        return Fill({"Burns for %s more", "Гореть ещё %s"}, Span(FuelLeft.Get(state) / perSecond));
    }

    build::CrosshairText label_;
    What what_ = What::kNothing;
    ManagedRef thing_;
    Obj* focus_ = nullptr;  // only compared
    std::string text_;
    float alpha_ = 0, pace_ = 0;
    double ask_ = 0, plants_ = 0;
    bool has_ = false, said_ = false;
};
SC_FEATURE(LookInfo);

}  // namespace
}  // namespace sc
