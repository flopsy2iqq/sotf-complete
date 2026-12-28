#include "fire_fuel.h"

#include "bind.h"

namespace sc::fire_fuel {
namespace {

SC_BINDINGS("fires: fuel");
SC_CLASS(DayTime, "Sons.Environment", "TimeOfDayHolder");
SC_METHOD(DaySeconds, DayTime, "static System.Double GetTimeOfDayDelta()", double());  // that passed in this frame
SC_CLASS(Weather, "TheForest.World", "WeatherSystem");
SC_FIELD(WeatherNow, Weather, "static TheForest.World.WeatherSystem Instance", Obj*);
SC_METHOD(IsRaining, Weather, "System.Boolean get_IsRaining()", bool(Obj*));
SC_CLASS(Fire, "Construction", "CookingFireNew");
SC_FIELD(FireState, Fire, "Construction.CookingFireNew.FireSaveData _saveData", Obj*);
SC_FIELD(FireFuel, Fire, "Construction.CookingFireNew.FuelController _fuel", Obj*);
SC_CLASS(State, "Construction", "CookingFireNew.FireSaveData");
SC_FIELD(Lit, State, "System.Boolean <IsLit>k__BackingField", bool);
SC_FIELD(FuelLeft, State, "System.Single <Fuel>k__BackingField", float);
SC_FIELD(StonesLeave, State, "System.Single <FuelDrainRate>k__BackingField", float);
SC_CLASS(Fuel, "Construction", "CookingFireNew.FuelController");
SC_FIELD(DrainDry, Fuel, "System.Single _drainRate", float);
SC_FIELD(DrainRaining, Fuel, "System.Single _drainRateRaining", float);

}  // namespace

bool Ready(std::string* error) { return unity::Ready(error) && sc_bindings.Resolve(error); }

void DayPace::Measure() {
    const float dt = unity::DeltaTime();
    if (dt <= 0) return;
    const auto pace = static_cast<float>(DaySeconds() / dt);
    // A jump of the clock, as after sleeping, is no pace.
    if (!(pace > 0) || pace > 5000) return;
    pace_ = pace_ > 0 ? Lerp(pace_, pace, 0.1f) : pace;
}

bool IsLit(Obj* fire) {
    Obj* state = FireState.Get(fire);
    return state && Lit.Get(state);
}

std::optional<float> Lasts(Obj* fire, const DayPace& pace, const char** why) {
    const auto unknown = [&](const char* reason) {
        if (why) *why = reason;
        return std::nullopt;
    };
    Obj* state = FireState.Get(fire);
    Obj* fuel = FireFuel.Get(fire);
    if (!state || !fuel) return unknown("it has no fuel to count");
    if (!Lit.Get(state)) return unknown("it does not burn");
    if (pace.Get() <= 0) return unknown("the time of day stands still, and with it the fire");
    Obj* weather = unity::OrNull(WeatherNow.Get());
    const float rate = weather && IsRaining(weather) ? DrainRaining.Get(fuel) : DrainDry.Get(fuel);
    const float perSecond = Clamp01(StonesLeave.Get(state)) * rate * pace.Get();
    if (perSecond <= 0) return unknown("it burns for ever");
    return FuelLeft.Get(state) / perSecond;
}

}  // namespace sc::fire_fuel
