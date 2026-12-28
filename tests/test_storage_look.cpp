// storage_look: what is in a holder, from a few metres.
#include "base_life.h"

using namespace sc_test;

namespace {

struct Shed : BaseLife {
    Obj *rack = nullptr, *sticks = nullptr;
    Shed() {
        rack = Furniture("Stick rack", {0, 0, 5});
        sticks = Holder(rack, kStick, 14, 40);
        Start("storage_look");
    }
    std::string LookAt(Obj* go, float at = 5) {
        ahead = go;
        aheadAt = at;
        game.Ticks(60);
        return Says();
    }
};

}  // namespace

TEST(StorageLook_SaysHowMuchAndHowMuchFits) {
    Shed s;
    CHECK_EQ(s.Says(), "");
    CHECK_EQ(s.LookAt(s.rack), "Stick 14 of 40");
    s.In(s.sticks) = 15;
    s.game.Ticks(60);
    CHECK_EQ(s.Says(), "Stick 15 of 40");
    CHECK_EQ(s.LookAt(nullptr), "");
    CHECK_EQ(s.LookAt(s.rack, 9), "");  // too far
    s.In(s.sticks) = 0;
    CHECK_EQ(s.LookAt(s.rack), "Stick 0 of 40");
}

// The eye goes between the posts of an empty rack to the grass behind it, or to
// a chair. Only the box around the rack is there, a trigger.
TEST(StorageLook_AnEmptyOpenRack) {
    Shed s;
    s.In(s.sticks) = 0;
    Obj* behind = nullptr;
    float rackAt = 5;
    s.game.On("UnityEngine.Physics::Raycast", [&](Call& c) {
        const auto mask = c.Arg<int32_t>(4);
        const bool box = c.Arg<int32_t>(5) == 2 && (mask & (1 << 28));
        Obj* hit = box ? s.rack : (mask & 1) ? behind : nullptr;
        const float at = box ? rackAt : 6;
        if (!hit || at > c.Arg<float>(3)) return c.Return(false);
        *c.Arg<sc::RaycastHit*>(2) = {};
        c.Arg<sc::RaycastHit*>(2)->distance = at;
        c.Arg<sc::RaycastHit*>(2)->collider = sc::unity::InstanceId(s.game.Component(hit, "UnityEngine.Collider"));
        c.Return(true);
    });
    s.game.Ticks(60);
    CHECK_EQ(s.Says(), "Stick 0 of 40");
    behind = s.Furniture("Chair", {0, 0, 6});
    s.game.Ticks(60);
    CHECK_EQ(s.Says(), "Stick 0 of 40");
    for (int i = 0; i < 100; ++i) {  // and it does not flicker
        s.game.Ticks(1);
        CHECK_EQ(s.Says(), "Stick 0 of 40");
    }
    behind = s.game.NewGameObject("wall", {"UnityEngine.Collider"});
    rackAt = 6.5f;  // the rack is behind the wall
    s.game.Ticks(60);
    CHECK_EQ(s.Says(), "");
}

TEST(StorageLook_AShelfNamesWhatIsThere) {
    Shed s;
    Obj* shelf = s.Furniture("Shelf", {0, 0, 4});
    s.Holder(shelf, Shed::kRope, 2, 5);
    s.Holder(shelf, Shed::kRock, 0, 5);
    s.Holder(shelf, Shed::kStick, 6, 10);
    s.Holder(shelf, Shed::kStick, 1, 10);  // on another board
    CHECK_EQ(s.LookAt(shelf, 4), "Stick 7 of 20   Rope 2 of 5");
}

// Close up the game shows the number itself.
TEST(StorageLook_QuietWhereTheGameSpeaks) {
    Shed s;
    CHECK(!s.LookAt(s.rack).empty());
    s.game.Field<bool>(s.sticks, "_uiIsActive") = true;
    s.game.Ticks(60);
    CHECK_EQ(s.Says(), "");
    s.game.Field<bool>(s.sticks, "_uiIsActive") = false;
    s.game.Ticks(60);
    CHECK(!s.Says().empty());
    s.game.frame.constructing = true;
    s.game.Ticks(60);
    CHECK_EQ(s.Says(), "");
}

TEST(StorageLook_OtherFurnitureSaysNothing) {
    Shed s;
    CHECK_EQ(s.LookAt(s.Furniture("Chair", {0, 0, 3}), 3), "");
    CHECK_EQ(s.LookAt(s.game.NewGameObject("Rock", {"UnityEngine.Collider"}), 3), "");
}

TEST(StorageLook_TheHolderIsTakenDownAndOffLeavesNothing) {
    Shed s;
    CHECK(!s.LookAt(s.rack).empty());
    s.Switch(false);
    CHECK_EQ(s.Says(), "");
    const int handles = Fake()->handles(), objects = s.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 10; ++i) {
        s.Switch(true);
        CHECK(!s.LookAt(s.rack).empty());
        s.Switch(false);
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(s.game.Living("UnityEngine.GameObject"), objects);
    s.Switch(true);
    CHECK(!s.LookAt(s.rack).empty());
    s.game.Kill(s.sticks);
    s.game.Ticks(60);
    CHECK_EQ(s.Says(), "");
    s.game.Kill(s.rack);
    s.ahead = nullptr;
    s.game.Ticks(60);
    CHECK(s.State() == sc::runner::State::kRunning);
}

TEST(StorageLook_PlaysWithoutSearching) {
    Shed s;
    s.ahead = s.rack;
    s.game.CheckPlaysWithoutSearching();
}
