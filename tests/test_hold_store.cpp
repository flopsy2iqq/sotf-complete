// hold_store: a held key puts in, or takes out, piece by piece and never blindly.
#include "base_life.h"
#include "../src/features/build_keys.h"

using namespace sc_test;

namespace {

SC_BINDINGS("test: hold_store");
SC_CLASS(Holder, "Sons.Inventory", "InWorldLayoutItemGroup");
SC_METHOD(RefreshKeys, Holder, "System.Void RefreshInteractions(System.Boolean)", void(Obj*, bool));

struct Rack : BaseLife {
    Obj *furniture = nullptr, *holder = nullptr;
    int put = 0, taken = 0, fallen = 0;
    int onItsWay = 0;       // a guest: ticks until the host's answer
    bool answers = true;    // whether the host does what it is asked
    std::vector<std::pair<int, int>> coming;  // ticks left, change of the holder

    explicit Rack(int sticks = 10, int inIt = 0, int most = 40) {
        REQUIRE(sc_bindings.Resolve(nullptr));
        const std::string kGroup = kHolder;
        game.On(kGroup + "::RefreshInteractions",
                [this](Call& c) { game.Field<bool>(c.self, "_uiIsActive") = c.Arg<bool>(0); });
        // What the game's own functions do.
        game.On(kGroup + "::AddItem", [this](Call& c) {
            ++put;
            const int32_t item = game.Field<int32_t>(c.self, "_itemId");
            if (bag[item] <= 0 || In(c.self) >= game.Field<int32_t>(c.self, "_maxAmount")) return;
            --bag[item];
            if (onItsWay) coming.push_back({onItsWay, 1});
            else ++In(c.self);
        });
        game.On(kGroup + "::RemoveItem", [this](Call& c) {
            ++taken;
            const int32_t item = game.Field<int32_t>(c.self, "_itemId");
            if (In(c.self) <= 0) return;
            if (onItsWay) {
                coming.push_back({onItsWay, -1});
                return;
            }
            --In(c.self);
            bag[item] < room ? ++bag[item] : ++fallen;
        });
        bag[kStick] = sticks;
        furniture = Furniture("Stick rack", {0, 0, 1.5f});
        holder = Holder(furniture, kStick, inIt, most);
        game.Field<int32_t>(holder, "_transferAmount") = 1;
        Start("hold_store");
        RefreshKeys(holder, true);
        Run(5);
    }
    void Run(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            game.Ticks(1, 0.03f);
            for (auto& [left, change] : coming)
                if (--left == 0 && answers) {
                    In(holder) += change;
                    if (change < 0) ++bag[kStick];
                }
        }
    }
    void Hold(Obj* key, int ticks) {
        down = {key};
        Run(ticks);
        down.clear();
        Run(2);
    }
};

}  // namespace

TEST(HoldStore_AllOfAKindGoIn) {
    Rack r(10);
    r.Hold(r.PutKey(), 10);  // a tap: the game's own business
    CHECK_EQ(r.put, 0);
    r.Hold(r.PutKey(), 100);
    CHECK_EQ(r.In(r.holder), 10);
    CHECK_EQ(r.bag[Rack::kStick], 0);
    CHECK_EQ(r.put, 10);  // and it does not go on asking
}

TEST(HoldStore_StopsWhenTheHolderIsFull) {
    Rack r(10, 36, 40);
    r.Hold(r.PutKey(), 100);
    CHECK_EQ(r.In(r.holder), 40);
    CHECK_EQ(r.bag[Rack::kStick], 6);
    CHECK_EQ(r.put, 4);
}

TEST(HoldStore_TakesUntilTheBagIsFullAndDropsNothing) {
    Rack r(0, 20);
    r.room = 7;
    r.Hold(r.TakeKey(), 150);
    CHECK_EQ(r.bag[Rack::kStick], 7);
    CHECK_EQ(r.In(r.holder), 13);
    CHECK_EQ(r.fallen, 0);
    CHECK_EQ(r.taken, 7);
}

TEST(HoldStore_LogsAreTakenByHand) {
    Rack r(0, 20);
    r.game.Field<bool>(r.holder, "_forceEquip") = true;
    r.Hold(r.TakeKey(), 100);
    CHECK_EQ(r.taken, 0);
    // Without the backpack a thing goes into the hand as well.
    r.game.Field<bool>(r.holder, "_forceEquip") = false;
    r.bag[402] = 0;
    r.Hold(r.TakeKey(), 100);
    CHECK_EQ(r.taken, 0);
}

// The host's answer takes a while. Asking again meanwhile would put more into
// the holder than fits, and what does not fit is gone.
TEST(HoldStore_AGuestWaitsForEveryAnswer) {
    Rack r(10, 38, 40);
    r.game.frame.role = sc::Role::kClient;
    r.onItsWay = 6;
    r.Hold(r.PutKey(), 150);
    CHECK_EQ(r.put, 2);
    CHECK_EQ(r.In(r.holder), 40);
    CHECK_EQ(r.bag[Rack::kStick], 8);
    r.In(r.holder) = 3;
    r.bag[Rack::kStick] = 0;
    r.Hold(r.TakeKey(), 150);
    CHECK_EQ(r.taken, 3);
    CHECK_EQ(r.bag[Rack::kStick], 3);
}

TEST(HoldStore_StopsWhenAnAnswerDoesNotCome) {
    Rack r(10);
    r.game.frame.role = sc::Role::kClient;
    r.onItsWay = 6;
    r.answers = false;
    r.Hold(r.PutKey(), 200);
    CHECK_EQ(r.put, 1);
    r.Hold(r.PutKey(), 30);  // a new hold is a new try
    CHECK_EQ(r.put, 2);
}

// Somebody else empties the holder while this player fills it.
TEST(HoldStore_StopsWhenSomebodyElseTakesTheSame) {
    Rack r(10, 5);
    r.game.On("Sons.Inventory.InWorldLayoutItemGroup::AddItem", [&](Call&) {
        ++r.put;
        --r.bag[Rack::kStick];
        ++r.In(r.holder);
        if (r.put == 3) r.In(r.holder) -= 4;
    });
    r.Hold(r.PutKey(), 200);
    CHECK_EQ(r.put, 3);
    CHECK_EQ(r.bag[Rack::kStick], 7);
}

TEST(HoldStore_NothingWhileThePlayerIsBusy) {
    Rack r(10);
    bool busy = true;
    r.game.On("TheForest.Utils.LocalPlayer::get_IsInMidAction", [&](Call& c) { c.Return(busy); });
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.put, 0);
    busy = false;
    r.game.frame.inInventory = true;
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.put, 0);
    r.game.frame.inInventory = false;
    r.game.frame.paused = true;
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.put, 0);
    r.game.frame.paused = false;
    r.states = {18};  // a cutscene has the keys: knocked out, asleep
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.put, 0);
    r.states.clear();
    r.Run(20);
    r.Hold(r.PutKey(), 200);
    CHECK_EQ(r.put, 10);
}

TEST(HoldStore_AScreenInTheMiddleOfItEndsTheHold) {
    Rack r(30);
    r.down = {r.PutKey()};
    r.Run(30);
    const int before = r.put;
    CHECK(before > 0 && before < 30);
    bool busy = true;
    r.game.On("TheForest.Utils.LocalPlayer::get_IsInMidAction", [&](Call& c) { c.Return(busy); });
    r.Run(30);
    CHECK_EQ(r.put, before);
    busy = false;  // the key is still down, but not for this
    r.Run(60);
    CHECK_EQ(r.put, before);
}

// One takes the last stick from the ground with the same key and walks on.
TEST(HoldStore_AKeyThatWasHeldBeforeIsNotForTheHolder) {
    Rack r(0, 20);
    RefreshKeys(r.holder, false);
    r.down = {r.TakeKey()};
    r.Run(20);
    RefreshKeys(r.holder, true);
    r.Run(60);
    CHECK_EQ(r.taken, 0);
    r.down.clear();
    r.Run(2);
    r.Hold(r.TakeKey(), 30);
    CHECK(r.taken > 0);
}

TEST(HoldStore_OnlyTheHolderInFrontOfThePlayer) {
    Rack r(10);
    Obj* other = r.Holder(r.furniture, Rack::kRock, 0, 20);
    r.down = {r.PutKey()};
    r.Run(5);
    RefreshKeys(r.holder, false);
    RefreshKeys(other, true);
    r.Run(60);
    CHECK_EQ(r.put, 0);  // the hold was for the other one
    r.down.clear();
    r.Run(2);
    r.bag[Rack::kRock] = 3;
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.In(other), 3);
    CHECK_EQ(r.In(r.holder), 0);
}

TEST(HoldStore_HoldersThatTakeNothing) {
    Rack r(10);
    r.game.Field<bool>(r.holder, "_blockAddItemInteraction") = true;
    r.Hold(r.PutKey(), 60);
    r.game.Field<bool>(r.holder, "_blockAddItemInteraction") = false;
    r.game.Field<bool>(r.holder, "_disableInteraction") = true;
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.put, 0);
}

TEST(HoldStore_TheAltarForGoldIsLeftAlone) {
    Rack r(10);
    const std::string kGold = "Sons.Inventory.InWorldGoldArmorLayoutItemGroup";
    r.game.SetParent(kGold, Rack::kHolder);
    Obj* altar = r.game.Component(r.game.NewGameObject("altar", {kGold}), kGold);
    r.game.Field<Obj*>(altar, "_storage") = r.game.Field<Obj*>(r.holder, "_storage");
    r.game.Field<int32_t>(altar, "_itemId") = Rack::kStick;
    r.game.Field<int32_t>(altar, "_maxAmount") = 40;
    RefreshKeys(r.holder, false);
    RefreshKeys(altar, true);
    r.Run(5);
    r.Hold(r.PutKey(), 100);
    CHECK_EQ(r.put, 0);
}

TEST(HoldStore_OffAndTheHolderGone) {
    Rack r(10);
    r.Switch(false);
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.put, 0);
    for (int i = 0; i < 10; ++i) {
        r.Switch(true);
        r.Switch(false);
    }
    r.Switch(true);
    RefreshKeys(r.holder, true);
    r.Run(3);
    r.game.Kill(r.holder);
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.put, 0);
    CHECK(r.State() == sc::runner::State::kRunning);
}

TEST(HoldStore_AGameWithoutTheName) {
    HandyPlayer p({"Sons.Inventory.InWorldLayoutItemGroup::_uiIsActive"});
    p.feature = &p.game.Only("hold_store");
    p.game.Ticks(5);
    CHECK(p.State() == sc::runner::State::kUnavailable);
}

TEST(HoldStore_PlaysWithoutSearching) {
    Rack r;
    r.game.CheckPlaysWithoutSearching();
}
