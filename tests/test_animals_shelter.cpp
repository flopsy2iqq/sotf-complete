// animals_shelter: one number of the game, lower in the rain, and put back.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

struct Woods {
    FakeGame game;
    Woods() {
        game.EnterWorld();
        game.Only("animals_shelter");
        Factor() = 1;
        game.frame.gameDt = 1;
    }
    float& Factor() { return game.StaticField<float>("Sons.Ai.Vail.VailActorManager", "_animalLimitMult"); }
    void Weather(sc::Rain rain, int seconds) {
        game.frame.rain = rain;
        game.Ticks(seconds, 1);
    }
};
bool Near(float a, float b) { return std::fabs(a - b) < 0.02f; }

}  // namespace

TEST(AnimalsShelter_FewerInTheRain) {
    Woods w;
    w.Weather(sc::Rain::kNone, 10);
    CHECK_EQ(w.Factor(), 1.0f);
    w.Weather(sc::Rain::kHeavy, 20);
    CHECK(w.Factor() > 0.7f);  // they take their time
    w.Weather(sc::Rain::kHeavy, 100);
    CHECK(Near(w.Factor(), 0.5f));
    w.Weather(sc::Rain::kMedium, 100);
    CHECK(Near(w.Factor(), 0.75f));
    w.Weather(sc::Rain::kLight, 100);
    CHECK_EQ(w.Factor(), 1.0f);
}

TEST(AnimalsShelter_NeverSoLowThatTheLimitGoesAway) {
    Woods w;
    w.Factor() = 0.5f;  // somebody set the game to few animals
    w.Weather(sc::Rain::kHeavy, 200);
    CHECK(Near(w.Factor(), 0.4f));
    w.Factor() = 0.3f;
    w.Weather(sc::Rain::kHeavy, 10);
    CHECK_EQ(w.Factor(), 0.3f);  // lower than ours would be: theirs
    w.Factor() = 1.6f;
    w.Weather(sc::Rain::kHeavy, 10);
    CHECK(Near(w.Factor(), 0.8f));
}

TEST(AnimalsShelter_LeavesNothingBehind) {
    Woods w;
    for (int i = 0; i < 10; ++i) {
        sc::settings::SetMode(*sc::Feature::Find("animals_shelter"), sc::Mode::kOn);
        sc::runner::SettingsChanged();
        w.Weather(sc::Rain::kHeavy, 100);
        CHECK(Near(w.Factor(), 0.5f));
        sc::settings::SetMode(*sc::Feature::Find("animals_shelter"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1, 1);
        CHECK_EQ(w.Factor(), 1.0f);
    }
}

TEST(AnimalsShelter_NotOnAGuestAndNotInSnow) {
    {
        Woods guest;
        guest.game.frame.role = sc::Role::kClient;
        guest.Weather(sc::Rain::kHeavy, 200);
        CHECK_EQ(guest.Factor(), 1.0f);
    }
    {
        Woods winter;
        winter.game.frame.snowing = true;
        winter.Weather(sc::Rain::kHeavy, 200);
        CHECK_EQ(winter.Factor(), 1.0f);
    }
}

TEST(AnimalsShelter_StaysOffWithoutItsNames) {
    FakeGame game({"Sons.Ai.Vail.VailActorManager::_animalLimitMult"});
    game.EnterWorld();
    game.Only("animals_shelter");
    game.Ticks(10, 1);
    CHECK(sc::runner::StatusOf(*sc::Feature::Find("animals_shelter")).state != sc::runner::State::kRunning);
}
