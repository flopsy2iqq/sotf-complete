// hold_store: a held key puts in, or takes out, piece by piece and never blindly.
#include "base_life.h"

namespace sc {
// As hold_store.cpp declares it.
struct KeyPress {
    void* state;
    int32_t action;
};
SC_VALUE_TYPE(KeyPress, "UnityEngine.InputSystem.InputAction.CallbackContext", 16);
}  // namespace sc

using namespace sc_test;

namespace {

SC_BINDINGS("test: hold_store");
SC_CLASS(Holder, "Sons.Inventory", "InWorldLayoutItemGroup");
SC_METHOD(RefreshKeys, Holder, "System.Void RefreshInteractions(System.Boolean)", void(Obj*, bool));
SC_VIRTUAL(AddItem, Holder, "System.Void AddItem(UnityEngine.InputSystem.InputAction.CallbackContext)",
           void(Obj*, sc::KeyPress));
SC_METHOD(RemoveItem, Holder, "System.Void RemoveItem(UnityEngine.InputSystem.InputAction.CallbackContext)",
          void(Obj*, sc::KeyPress));

// A holder, and the game's own functions behind its keys, with what they do not
// check (disassembly of InWorldLayoutItemGroup.AddItem, RemoveItem, TryAddItem
// and of PlayerInventory.RemoveItem).
struct Rack : BaseLife {
    Obj *furniture = nullptr, *holder = nullptr;
    int put = 0, taken = 0;  // calls of the two functions
    int fallen = 0;          // to the ground: the bag was full
    int onItsWay = 0;        // a guest: ticks until the host's answer
    bool answers = true;     // whether the host does what it is asked
    bool worn = false;       // the thing is on the player's body
    struct Coming {
        int left, change;
    };
    std::vector<Coming> coming;

    explicit Rack(int sticks = 10, int inIt = 0, int most = 40, int atOnce = 1) {
        REQUIRE(sc_bindings.Resolve(nullptr));
        const std::string kGroup = kHolder;
        game.On(kGroup + "::RefreshInteractions",
                [this](Call& c) { game.Field<bool>(c.self, "_uiIsActive") = c.Arg<bool>(0); });
        game.On("TheForest.Items.Inventory.PlayerInventory::Owns", [this](Call& c) {
            const auto item = c.Arg<int32_t>(0);
            c.Return(bag[item] > 0 || item == inHand || (worn && item == kStick));
        });
        game.On(kGroup + "::AddItem", [this](Call& c) {
            ++put;
            const int32_t item = game.Field<int32_t>(c.self, "_itemId");
            const int most = game.Field<int32_t>(c.self, "_maxAmount");
            if (bag[item] <= 0 && inHand != item && !worn) return;  // Owns
            if (In(c.self) >= most) return;                         // ValidateItemPlacement
            const int n = std::min(game.Field<int32_t>(c.self, "_transferAmount"), most - In(c.self));
            if (onItsWay) coming.push_back({onItsWay, n});
            else In(c.self) += n;
            // PlayerInventory.RemoveItem: what there is, and nothing at all of
            // several when the only one is in the hand.
            if (bag[item] > 0) bag[item] -= std::min(n, bag[item]);
            else if (n == 1 && inHand == item) inHand = 0;
        });
        game.On(kGroup + "::RemoveItem", [this](Call& c) {
            ++taken;
            const int32_t item = game.Field<int32_t>(c.self, "_itemId");
            const int n = std::min(game.Field<int32_t>(c.self, "_transferAmount"), In(c.self));
            if (n <= 0) return;
            if (onItsWay) coming.push_back({onItsWay, -n});
            else Give(item, n);
        });
        bag[kStick] = sticks;
        furniture = Furniture("Stick rack", {0, 0, 1.5f});
        holder = Holder(furniture, kStick, inIt, most);
        game.Field<int32_t>(holder, "_transferAmount") = atOnce;
        Start("hold_store");
        RefreshKeys(holder, true);
        Run(5);
    }
    void Give(int32_t item, int n) {
        In(holder) -= n;
        const int fits = std::min(n, std::max(0, room - bag[item]));
        bag[item] += fits;
        fallen += n - fits;
    }
    // Every stick there is, wherever it is just now.
    int All() {
        int all = bag[kStick] + (inHand == kStick) + In(holder) + fallen;
        for (const Coming& c : coming) all += c.left > 0 && answers ? std::max(0, c.change) : 0;
        return all;
    }
    void Run(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            game.Ticks(1, 0.03f);
            for (Coming& c : coming) {
                if (--c.left != 0 || !answers) continue;
                if (c.change > 0) In(holder) += c.change;
                else Give(kStick, std::min(-c.change, In(holder)));
            }
        }
    }
    // The key goes up. The game's own press of the key that puts in counts now,
    // the one that takes out if it was a tap; both before anybody looks again.
    void LetGo(Obj* key, float held) {
        down.clear();
        if (!game.Field<bool>(holder, "_uiIsActive")) return;
        if (key == PutKey()) AddItem(holder, {});
        else if (held < 0.39f) RemoveItem(holder, {});
    }
    void Hold(Obj* key, int ticks) {
        down = {key};
        Run(ticks);
        LetGo(key, static_cast<float>(ticks) * 0.03f);
        Run(2);
    }
};

}  // namespace

// Ammunition goes in by tens, resin by fifties, and the game puts in ten also
// when there are three. Whatever the player does, no stick is made and none lost.
TEST(HoldStore_NothingIsMadeAndNothingIsLost) {
    for (const int atOnce : {1, 5, 10, 50})
        for (const int sticks : {0, 1, 3, 10, 23})
            for (const int inIt : {0, 3, 35, 39, 40})
                for (const bool guest : {false, true})
                    for (const bool hand : {false, true}) {
                        Rack r(sticks, inIt, 40, atOnce);
                        r.game.frame.role = guest ? sc::Role::kClient : sc::Role::kSingle;
                        r.onItsWay = guest ? 4 : 0;
                        if (hand) r.inHand = Rack::kStick;
                        const int all = r.All();
                        const auto same = [&](const char* when) {
                            CHECK_EQ(std::to_string(r.All()) + when, std::to_string(all) + when);
                            CHECK_EQ(r.game.Field<int32_t>(r.holder, "_transferAmount"), atOnce);
                            CHECK(r.In(r.holder) <= 40);
                        };
                        r.Hold(r.PutKey(), 4);
                        r.Run(8);
                        same(" after a tap");
                        for (int i = 0; i < 3; ++i) r.Hold(r.PutKey(), 2);
                        r.Run(8);
                        same(" after three taps");
                        r.Hold(r.TakeKey(), 4);
                        r.Run(8);
                        same(" after a tap out");
                        for (const int ticks : {17, 23, 90}) {
                            r.Hold(r.PutKey(), ticks);
                            r.Run(8);
                            same(" after a hold");
                        }
                        r.room = 12;
                        r.Hold(r.TakeKey(), 25);
                        r.Run(8);
                        same(" after a hold out");
                        r.Hold(r.PutKey(), 90);
                        r.Run(8);
                        same(" at the end");
                    }
}

// Three rounds, and a box that takes ten at once.
TEST(HoldStore_AFewOfALargePortion) {
    Rack r(3, 0, 200, 10);
    r.Hold(r.PutKey(), 4);  // the game's own press
    CHECK_EQ(r.In(r.holder), 3);
    CHECK_EQ(r.bag[Rack::kStick], 0);
    r.bag[Rack::kStick] = 27;
    r.Hold(r.PutKey(), 90);
    CHECK_EQ(r.In(r.holder), 30);
    CHECK_EQ(r.bag[Rack::kStick], 0);
    CHECK_EQ(r.put, 4);  // ten, ten, seven
}

// What is on the body the game would put in and leave on the body as well.
TEST(HoldStore_AThingThatIsWornStaysOnTheBody) {
    Rack r(0);
    r.worn = true;
    r.Hold(r.PutKey(), 4);
    r.Hold(r.PutKey(), 60);
    CHECK_EQ(r.In(r.holder), 0);
}

TEST(HoldStore_AnErrorOfTheGameLeavesThePortionAsItWas) {
    Rack r(3, 0, 200, 10);
    r.game.On("Sons.Inventory.InWorldLayoutItemGroup::AddItem", [&](Call&) {
        CHECK_EQ(r.game.Field<int32_t>(r.holder, "_transferAmount"), 3);
        throw std::runtime_error("the game");
    });
    bool thrown = false;
    try {
        AddItem(r.holder, {});
    } catch (const std::exception&) {
        thrown = true;
    }
    CHECK(thrown);
    CHECK_EQ(r.game.Field<int32_t>(r.holder, "_transferAmount"), 10);
}

TEST(HoldStore_AllOfAKindGoIn) {
    Rack r(10);
    r.Hold(r.PutKey(), 10);  // a tap: the game's own business
    CHECK_EQ(r.put, 1);
    r.Hold(r.PutKey(), 100);
    CHECK_EQ(r.In(r.holder), 10);
    CHECK_EQ(r.bag[Rack::kStick], 0);
    CHECK_EQ(r.put, 10);  // and it does not go on asking
}

// The game's own press comes when the key goes up.
TEST(HoldStore_LettingGoPutsInNoMore) {
    Rack r(30);
    r.down = {r.PutKey()};
    while (r.In(r.holder) < 5) r.Run(1);
    r.LetGo(r.PutKey(), 1);
    r.Run(5);
    CHECK_EQ(r.In(r.holder), 5);
    r.Hold(r.PutKey(), 4);  // the next press is one again
    CHECK_EQ(r.In(r.holder), 6);
    r.down = {r.PutKey()};  // held, but let go before anything moved
    r.Run(8);
    r.LetGo(r.PutKey(), 0.24f);
    CHECK_EQ(r.In(r.holder), 7);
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

// Logs and stones are carried in the arms, with a movement of the body for each.
TEST(HoldStore_LogsAreMovedOneByOne) {
    Rack r(0, 20);
    r.game.Field<int32_t>(r.holder, "_itemId") = Rack::kLog;
    r.In(r.holder) = 5;
    r.Hold(r.TakeKey(), 100);
    CHECK_EQ(r.taken, 0);
    r.bag[Rack::kLog] = 2;
    r.Hold(r.PutKey(), 100);
    CHECK_EQ(r.put, 1);  // the game's own, when the key goes up
    CHECK_EQ(r.In(r.holder), 6);
}

TEST(HoldStore_WhatGoesIntoTheHandIsTakenByHand) {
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
    const auto hold = [&](int ticks) {  // the game does not hear the key either
        r.down = {r.PutKey()};
        r.Run(ticks);
        r.down.clear();
        r.Run(2);
    };
    bool busy = true;
    r.game.On("TheForest.Utils.LocalPlayer::get_IsInMidAction", [&](Call& c) { c.Return(busy); });
    hold(60);
    CHECK_EQ(r.put, 0);
    busy = false;
    r.game.frame.inInventory = true;
    hold(60);
    CHECK_EQ(r.put, 0);
    r.game.frame.inInventory = false;
    r.game.frame.paused = true;
    hold(60);
    CHECK_EQ(r.put, 0);
    r.game.frame.paused = false;
    r.states = {18};  // a cutscene has the keys: knocked out, asleep
    hold(60);
    CHECK_EQ(r.put, 0);
    r.states.clear();
    r.Run(20);
    hold(200);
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
    r.game.Field<int32_t>(other, "_transferAmount") = 1;
    r.down = {r.PutKey()};
    r.Run(5);
    RefreshKeys(r.holder, false);
    RefreshKeys(other, true);
    r.Run(60);
    CHECK_EQ(r.put, 0);  // the hold was for the other one
    r.down.clear();
    r.Run(2);
    r.bag[Rack::kRock] = 3;
    r.down = {r.PutKey()};
    r.Run(60);
    r.down.clear();
    r.Run(2);
    CHECK_EQ(r.In(other), 3);
    CHECK_EQ(r.In(r.holder), 0);
}

TEST(HoldStore_HoldersThatTakeNothing) {
    Rack r(10);
    r.down = {r.PutKey()};
    r.game.Field<bool>(r.holder, "_blockAddItemInteraction") = true;
    r.Run(60);
    r.game.Field<bool>(r.holder, "_blockAddItemInteraction") = false;
    r.game.Field<bool>(r.holder, "_disableInteraction") = true;
    r.Run(60);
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
    CHECK_EQ(r.put, 1);  // the game's own press, as if there were no mod
    for (int i = 0; i < 10; ++i) {
        r.Switch(true);
        r.Switch(false);
    }
    r.Switch(true);
    RefreshKeys(r.holder, true);
    r.Run(3);
    r.game.Kill(r.holder);
    r.down = {r.PutKey()};
    r.Run(60);
    CHECK_EQ(r.put, 1);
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
