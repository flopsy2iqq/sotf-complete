// hot_food: warmth after a meal, and all of it taken back.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc_test;
using sc::Obj;

namespace {

const char* kEating = "TheForest.Player.Actions.PlayerConsumeItemAction";

struct Kitchen {
    FakeGame game;
    Obj *stats, *vitals, *action, *item, *module, *recipe, *effect;
    float rating = 0.3f;  // the clothes
    float fullness = 40;
    Kitchen() {
        game.EnterWorld();
        game.Only("hot_food");
        stats = NewBody();
        vitals = game.New("Vitals");
        game.SetStatic("TheForest.Utils.LocalPlayer", "Vitals", vitals);
        Obj* actions = game.NewGameObject("actions", {kEating});
        game.SetStatic("TheForest.Utils.LocalPlayer", "SpecialActions", actions);
        action = game.Component(actions, kEating);
        item = game.New("Sons.Inventory.ItemInstance");
        module = game.New("Sons.Inventory.PerishableItemInstanceModule");
        game.Field<Obj*>(item, "_modules") = game.List({module});
        game.Field<int32_t>(module, "_currentState") = 5;
        recipe = game.New("Sons.Items.Core.StatRecipe");
        effect = game.New("Sons.Items.Core.StatEffect");
        game.Field<int32_t>(effect, "_type") = 26;
        game.Field<Obj*>(recipe, "_statEffects") = game.List({effect});
        game.On("PlayerStats::ModifyThermalRating", [this](Call& call) { rating += call.Arg<float>(0); });
        game.On("Vitals::GetFullness", [this](Call& call) { call.Return(fullness); });
    }
    Obj* NewBody() {
        Obj* body = game.New("PlayerStats");
        game.SetStatic("TheForest.Utils.LocalPlayer", "Stats", body);
        return body;
    }
    void Eat(bool finish) {
        game.Field<Obj*>(action, "_itemInstance") = item;
        game.Field<bool>(action, "_isConsuming") = true;
        game.Ticks(10, 0.1f);
        if (finish) fullness += 15;
        game.Field<bool>(action, "_isConsuming") = false;
        game.Ticks(3, 0.1f);
    }
    void EatStew() {
        game.Field<Obj*>(vitals, "_activeCookingBuffRecipe") = recipe;
        game.Field<float>(vitals, "_remainingCookingBuffTime") = 10800;
        game.Ticks(3, 0.1f);
    }
    // Game time stands still in a FakeGame unless it is told to go on.
    void Wait(float seconds) {
        game.frame.gameDt = 0.1f;
        game.Ticks(static_cast<int>(seconds * 10), 0.1f);
    }
};
bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

}  // namespace

TEST(HotFood_ACookedMealWarmsForAWhile) {
    Kitchen k;
    k.game.Ticks(5, 0.1f);
    k.Eat(true);
    CHECK(Near(k.rating, 0.7f));
    k.Eat(true);  // a second helping does not add up
    CHECK(Near(k.rating, 0.7f));
    k.Wait(250);
    CHECK(Near(k.rating, 0.3f));
}

TEST(HotFood_NotForRawFoodOrAnInterruptedMeal) {
    Kitchen k;
    k.game.Ticks(5, 0.1f);
    k.Eat(false);
    k.game.Ticks(5, 0.1f);
    k.fullness += 10;  // something else, later
    k.game.Ticks(20, 0.1f);
    CHECK(Near(k.rating, 0.3f));
    k.game.Field<int32_t>(k.module, "_currentState") = 1;
    k.Eat(true);
    CHECK(Near(k.rating, 0.3f));
}

TEST(HotFood_AStewWarmsUnlessTheGameDoesItItself) {
    {
        Kitchen k;
        k.game.Ticks(5, 0.1f);
        k.EatStew();
        CHECK(Near(k.rating, 0.7f));
    }

    {
        Kitchen own;
        own.game.Field<int32_t>(own.effect, "_type") = 29;  // ThermalRating
        own.game.Ticks(5, 0.1f);
        own.EatStew();
        CHECK(Near(own.rating, 0.3f));
    }

    // A stew that was eaten before the feature came on is not a new one.
    {
        Kitchen late;
        late.EatStew();
        late.game.Ticks(5, 0.1f);
        CHECK(Near(late.rating, 0.3f));
    }
}

TEST(HotFood_LeavesNothingBehind) {
    Kitchen k;
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        sc::settings::SetMode(*sc::Feature::Find("hot_food"), sc::Mode::kOn);
        sc::runner::SettingsChanged();
        k.game.Ticks(5, 0.1f);
        k.Eat(true);
        CHECK(Near(k.rating, 0.7f));
        sc::settings::SetMode(*sc::Feature::Find("hot_food"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        k.game.Ticks(1);
        CHECK(Near(k.rating, 0.3f));
    }
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(HotFood_ANewBodyOwesNothing) {
    Kitchen k;
    k.game.Ticks(5, 0.1f);
    k.Eat(true);
    k.game.Kill(k.stats);
    k.stats = k.NewBody();
    k.rating = 0;
    k.Wait(300);
    CHECK(Near(k.rating, 0));
    CHECK(sc::runner::StatusOf(*sc::Feature::Find("hot_food")).state == sc::runner::State::kRunning);
}
