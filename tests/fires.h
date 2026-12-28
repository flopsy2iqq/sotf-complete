#pragma once
// Fires that burn down as in the game: CookingFireNew.FuelController, as it is
// in the disassembly of UpdateDrain, with the numbers of the game's own fires.
#include <algorithm>
#include <vector>

#include "fake_game.h"

namespace sc_test {

class Fires {
public:
    static constexpr const char* kFire = "Construction.CookingFireNew";
    double pace = 30;      // seconds of the game's day in a real one
    bool raining = false;  // light rain is enough

    explicit Fires(FakeGame& game) : game_(game) {
        game.On("Sons.Environment.TimeOfDayHolder::GetTimeOfDayDelta",
                [this](Call& c) { c.Return(pace * game_.frame.dt); });
        game.StaticField<Obj*>("TheForest.World.WeatherSystem", "Instance") = game.New("TheForest.World.WeatherSystem");
        game.On("TheForest.World.WeatherSystem::get_IsRaining", [this](Call& c) { c.Return(raining); });
    }
    // Lights this CookingFireNew.
    void Light(Obj* fire, float fuel, float dry = 0.0533f, float inRain = 0.1778f) {
        Obj* state = game_.New("Construction.CookingFireNew.FireSaveData");
        Obj* control = game_.New("Construction.CookingFireNew.FuelController");
        game_.Field<Obj*>(fire, "_saveData") = state;
        game_.Field<Obj*>(fire, "_fuel") = control;
        game_.Field<float>(control, "_drainRate") = dry;
        game_.Field<float>(control, "_drainRateRaining") = inRain;
        Lit(fire) = true;
        Fuel(fire) = fuel;
        Stones(fire) = 1;
        all_.push_back(fire);
    }
    bool& Lit(Obj* fire) { return game_.Field<bool>(State(fire), "<IsLit>k__BackingField"); }
    float& Fuel(Obj* fire) { return game_.Field<float>(State(fire), "<Fuel>k__BackingField"); }
    // What the stones around it leave: 0.25 with all of them.
    float& Stones(Obj* fire) { return game_.Field<float>(State(fire), "<FuelDrainRate>k__BackingField"); }
    // UpdateDrain of every fire that burns, for dt real seconds.
    void Burn(float dt) {
        for (Obj* fire : all_) {
            if (!Lit(fire)) continue;
            Obj* control = game_.Field<Obj*>(fire, "_fuel");
            const float rate = game_.Field<float>(control, raining ? "_drainRateRaining" : "_drainRate");
            const auto day = static_cast<float>(pace * dt);
            Fuel(fire) = std::max(0.0001f, Fuel(fire) - std::clamp(Stones(fire), 0.0f, 1.0f) * rate * day);
            if (Fuel(fire) < 0.01f) Lit(fire) = false;
        }
    }

private:
    Obj* State(Obj* fire) { return game_.Field<Obj*>(fire, "_saveData"); }
    FakeGame& game_;
    std::vector<Obj*> all_;
};

}  // namespace sc_test
