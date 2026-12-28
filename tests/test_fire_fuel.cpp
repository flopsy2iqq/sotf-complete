// fire_fuel: the time that is told is the time the game's fire takes.
#include "../src/features/fire_fuel.h"

#include <cmath>
#include <string>

#include "fires.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

struct Pit {
    FakeGame game;
    Fires fires{game};
    Obj* fire = nullptr;
    sc::fire_fuel::DayPace pace;

    Pit() {
        std::string why;
        REQUIRE(sc::fire_fuel::Ready(&why));
        game.On("UnityEngine.Time::get_deltaTime", [this](Call& c) { c.Return(game.frame.dt); });
        game.frame.dt = 0.02f;
        fire = game.Component(game.NewGameObject("Fire", {Fires::kFire}), Fires::kFire);
        fires.Light(fire, 40);
        pace.Measure();
    }
    std::string Why() {
        const char* why = "";
        return sc::fire_fuel::Lasts(fire, pace, &why) ? "" : why;
    }
};

}  // namespace

TEST(FireFuel_WhatIsToldIsHowLongItBurns) {
    for (const double pace : {15.0, 30.0, 120.0})
        for (const bool raining : {false, true})
            for (const float stones : {1.0f, 0.25f}) {
                Pit p;
                p.fires.pace = pace;
                p.fires.raining = raining;
                p.fires.Stones(p.fire) = stones;
                p.pace.Forget();
                p.pace.Measure();
                const auto told = sc::fire_fuel::Lasts(p.fire, p.pace);
                REQUIRE(told.has_value());
                float burned = 0;
                while (p.fires.Lit(p.fire) && burned < 2000) {
                    p.fires.Burn(0.02f);
                    burned += 0.02f;
                }
                CHECK(std::fabs(*told - burned) < 0.02f * burned + 0.1f);
            }
}

TEST(FireFuel_SaysWhyItCannotTell) {
    Pit p;
    CHECK_EQ(p.Why(), "");
    CHECK(sc::fire_fuel::IsLit(p.fire));
    p.fires.Lit(p.fire) = false;
    CHECK(!sc::fire_fuel::IsLit(p.fire));
    CHECK_EQ(p.Why(), "it does not burn");
    p.fires.Lit(p.fire) = true;
    p.pace.Forget();
    p.fires.pace = 0;
    p.pace.Measure();
    CHECK(p.Why().starts_with("the time of day stands still"));
    p.fires.pace = 30;
    p.pace.Measure();
    CHECK_EQ(p.Why(), "");
    p.game.Field<Obj*>(p.fire, "_fuel") = nullptr;
    CHECK_EQ(p.Why(), "it has no fuel to count");
    p.game.Field<Obj*>(p.fire, "_saveData") = nullptr;
    CHECK(!sc::fire_fuel::IsLit(p.fire));
    CHECK_EQ(p.Why(), "it has no fuel to count");
}

TEST(FireFuel_AJumpOfTheClockIsNoPace) {
    Pit p;
    CHECK(std::fabs(p.pace.Get() - 30) < 0.1f);
    p.fires.pace = 400000;  // slept
    p.pace.Measure();
    CHECK(std::fabs(p.pace.Get() - 30) < 0.1f);
    p.game.frame.dt = 0;  // paused
    p.pace.Measure();
    CHECK(std::fabs(p.pace.Get() - 30) < 0.1f);
}
