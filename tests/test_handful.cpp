// handful: one press takes the others of the same kind beside it, and nothing else.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

#include <vector>

namespace sc {
// As handful.cpp declares it.
struct KeyPress {
    void* state;
    int32_t action;
};
SC_VALUE_TYPE(KeyPress, "UnityEngine.InputSystem.InputAction.CallbackContext", 16);
}  // namespace sc

using namespace sc_test;
using sc::Obj;
using sc::Vec3;

namespace {

const char* kPickUp = "Sons.Gameplay.PickUp";

SC_BINDINGS("test: handful");
SC_CLASS(PickUp, "Sons.Gameplay", "PickUp");
// Food on a fire and on a rack hangs on one of these.
SC_CLASS(FireHook, "Sons.Gameplay.Cooking", "CookingSurfaceHookPoint");
SC_CLASS(RackHook, "Sons.Gameplay", "DryingRackHookPoint");
SC_METHOD(OnTake, PickUp, "System.Void OnTake(UnityEngine.InputSystem.InputAction.CallbackContext)",
          void(Obj*, sc::KeyPress));

struct Ground {
    FakeGame game;
    Obj* inventory;
    int owned = 3, room = 100, wrong = 0;
    bool free = true, pack = true;
    std::vector<Obj*> things;

    explicit Ground(bool on = true) {
        game.SetParent("Sons.Gameplay.DryingRackHookPoint", "Sons.Gameplay.ItemHookPoint");
        game.EnterWorld();
        sc::Feature& feature = game.Only("handful");
        if (!on) {
            sc::settings::SetMode(feature, sc::Mode::kOff);
            sc::runner::SettingsChanged();
        }
        inventory = game.New("TheForest.Items.Inventory.PlayerInventory");
        game.SetStatic("TheForest.Utils.LocalPlayer", "Inventory", inventory);
        REQUIRE(sc_bindings.Resolve(nullptr));
        game.On("Sons.Gameplay.PickUp::OnTake", [this](Call& c) { Collect(c.self); });
        game.On("TheForest.Items.Inventory.PlayerInventory::HasRoomFor", [this](Call& c) { c.Return(owned + c.Arg<int32_t>(1) <= room); });
        game.On("Sons.Gameplay.PickUp::CanPlayerGather", [this](Call& c) { c.Return(free); });
        game.On("TheForest.Items.Inventory.PlayerInventory::Owns", [this](Call& c) { c.Return(c.Arg<int32_t>(0) != 402 || pack); });
        game.On("Sons.Gameplay.PickUp::Take", [this](Call& c) { Collect(c.self); });
        game.On("UnityEngine.Physics::OverlapSphereNonAlloc", [this](Call& c) {
            const auto out = sc::unity::ArrayItems(c.Arg<Obj*>(2));
            int32_t n = 0;
            for (Obj* o : things) out[static_cast<size_t>(n++)] = game.Component(o, "UnityEngine.CapsuleCollider");
            c.Return(n);
        });
    }
    Obj* Put(Vec3 at, int32_t item = 392) {
        Obj* go = game.NewGameObject("Thing", {kPickUp, "UnityEngine.CapsuleCollider"});
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", at);
        game.Field<int32_t>(game.Component(go, kPickUp), "_itemId") = item;
        things.push_back(go);
        return go;
    }
    // As the game hangs a piece of meat over a fire.
    void HangOn(Obj* thing, const char* hook) {
        Obj* holder = game.NewGameObject("Hook", {hook});
        game.Set(game.Component(thing, "UnityEngine.Transform"), "parent", game.Component(holder, "UnityEngine.Transform"));
    }
    void Collect(Obj* pickup) {
        if (game.Field<int32_t>(pickup, "_itemId") != 392) ++wrong;
        if (owned >= room) return;
        game.Field<bool>(pickup, "_isCollected") = true;
        ++owned;
    }
    void Press(Obj* thing) {
        game.Ticks(2, 0.03f);
        OnTake(game.Component(thing, kPickUp), {});
        game.Ticks(60, 0.03f);
    }
    Vec3 Near(float x) const { return {game.frame.playerPos.x + x, game.frame.playerPos.y, game.frame.playerPos.z}; }
};

}  // namespace

TEST(Handful_TheOthersFollow) {
    Ground g;
    Obj* first = g.Put(g.Near(1));
    g.Put(g.Near(1.4f));
    g.Put(g.Near(0.3f));
    g.Put(g.Near(1.2f), 393);  // a stone among the sticks
    g.Put(g.Near(4));          // out of reach
    g.Press(first);
    CHECK_EQ(g.owned, 6);
    CHECK_EQ(g.wrong, 0);
}

TEST(Handful_NothingFollowsWhatDidNotGo) {
    Ground g;
    g.room = 3;  // full already
    Obj* first = g.Put(g.Near(1));
    g.Put(g.Near(1.4f));
    g.Press(first);
    CHECK_EQ(g.owned, 3);
    g.room = 100;  // and nothing is left over for later
    g.game.Ticks(60, 0.03f);
    CHECK_EQ(g.owned, 3);
}

TEST(Handful_StopsWhenTheBagIsFull) {
    Ground g;
    g.room = 5;
    Obj* first = g.Put(g.Near(1));
    for (int i = 0; i < 6; ++i) g.Put(g.Near(1.1f));
    g.Press(first);
    CHECK_EQ(g.owned, 5);
}

TEST(Handful_ALogIsNoHandful) {
    Ground g;
    Obj* first = g.Put(g.Near(1));
    Obj* second = g.Put(g.Near(1.2f));
    for (Obj* o : {first, second}) g.game.Field<bool>(g.game.Component(o, kPickUp), "_needsFullBodyInteraction") = true;
    g.Press(first);
    CHECK_EQ(g.owned, 4);
}

// Raw and cooked meat are the same item. Taking the done piece must leave the
// others on the fire, and food on a rack keeps drying.
TEST(Handful_FoodStaysOnTheFireAndOnTheRack) {
    for (const char* hook : {"Sons.Gameplay.Cooking.CookingSurfaceHookPoint", "Sons.Gameplay.DryingRackHookPoint"}) {
        Ground g;
        Obj* done = g.Put(g.Near(1));
        Obj* raw = g.Put(g.Near(1.2f));
        for (Obj* o : {done, raw}) g.HangOn(o, hook);
        g.Press(done);
        CHECK_EQ(g.owned, 4);
        // Nor does it follow a piece that lay on the ground.
        g.Press(g.Put(g.Near(1.1f)));
        CHECK_EQ(g.owned, 5);
    }
}

// The key itself asks the game for this; the others that follow have to as well.
TEST(Handful_StopsWhenThePlayerMayNotGather) {
    Ground g;
    g.free = false;
    Obj* first = g.Put(g.Near(1));
    g.Put(g.Near(1.2f));
    g.Press(first);
    CHECK_EQ(g.owned, 4);
    g.free = true;
    g.game.Ticks(60, 0.03f);
    CHECK_EQ(g.owned, 4);
}

TEST(Handful_WithoutTheBackpackOneFitsInTheHand) {
    Ground g;
    g.pack = false;
    Obj* first = g.Put(g.Near(1));
    g.Put(g.Near(1.2f));
    g.Press(first);
    CHECK_EQ(g.owned, 4);
}

TEST(Handful_OffMeansOff) {
    Ground g(false);
    Obj* first = g.Put(g.Near(1));
    g.Put(g.Near(1.2f));
    g.Press(first);
    CHECK_EQ(g.owned, 4);
}
