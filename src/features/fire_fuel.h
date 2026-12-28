#pragma once
// How long a fire of the game still burns, in real seconds.
//
// CookingFireNew.FuelController.UpdateDrain takes this from the fuel in every
// frame:
//     the seconds of the game's day that passed
//     * _drainRate, or _drainRateRaining in any rain, with a roof or without
//     * FuelDrainRate of the fire's save data: 1, down to 0.25 with stones around
// get_DrainRate gives only the last of the three, whatever its name says.
#include <optional>
#include <string>

#include "types.h"
#include "unity.h"

namespace sc::fire_fuel {

bool Ready(std::string* error);  // for FeatureInfo::needs

// Seconds of the game's day in one real second. It is a setting of each world.
// Keep one per feature and measure in every tick.
class DayPace {
public:
    void Measure();
    float Get() const { return pace_; }  // 0: not known yet, or the day stands still
    void Forget() { pace_ = 0; }

private:
    float pace_ = 0;
};

// fire: a Construction.CookingFireNew that is alive.
bool IsLit(Obj* fire);
// Until the fuel is used up, if it goes on raining or not and nobody puts wood
// on. nullopt when nobody can tell; *why says the reason, for the log.
std::optional<float> Lasts(Obj* fire, const DayPace& pace, const char** why = nullptr);

}  // namespace sc::fire_fuel
