// handful: one press takes the others of the same kind beside it, and nothing else.
#include "fake_game.h"
#include "runner.h"
#include "test_framework.h"

#include <vector>

using namespace sc_test;
using sc::Obj;
using sc::Vec3;

namespace {

const char* kPickUp = "Sons.Gameplay.PickUp";

struct Ground {
    FakeGame game;
    Obj* inventory;
    Obj* focused = nullptr;
    int owned = 3, room = 100, wrong = 0;
    std::vector<Obj*> things;

    explicit Ground(bool on = true) {
        game.EnterWorld();
        sc::Feature& feature = game.Only("handful");
        if (!on) {
            sc::settings::SetMode(feature, sc::Mode::kOff);
            sc::runner::SettingsChanged();
        }
        inventory = game.New("TheForest.Items.Inventory.PlayerInventory");
        game.SetStatic("TheForest.Utils.LocalPlayer", "Inventory", inventory);
        game.On("Sons.Gameplay.Grabber.Grabber::get_FocusedItemGO", [this](Call& c) { c.Return(focused); });
        game.On("TheForest.Items.Inventory.PlayerInventory::AmountOf", [this](Call& c) { c.Return(c.Arg<int32_t>(0) == 392 ? owned : 0); });
        game.On("TheForest.Items.Inventory.PlayerInventory::HasRoomFor", [this](Call& c) { c.Return(owned + c.Arg<int32_t>(1) <= room); });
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
    void Collect(Obj* pickup) {
        if (game.Field<int32_t>(pickup, "_itemId") != 392) ++wrong;
        if (owned >= room) return;
        game.Field<bool>(pickup, "_isCollected") = true;
        ++owned;
    }
    // The player looks at it and presses the key.
    void Press(Obj* thing) {
        focused = thing;
        game.Ticks(5, 0.03f);
        Collect(game.Component(thing, kPickUp));
        focused = nullptr;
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

TEST(Handful_LookingAwayTakesNothing) {
    Ground g;
    Obj* first = g.Put(g.Near(1));
    g.Put(g.Near(1.4f));
    g.focused = first;
    g.game.Ticks(10, 0.03f);
    g.focused = nullptr;
    g.game.Ticks(5, 0.03f);
    ++g.owned;  // from somewhere else
    g.game.Ticks(60, 0.03f);
    CHECK_EQ(g.owned, 4);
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

TEST(Handful_OffMeansOff) {
    Ground g(false);
    Obj* first = g.Put(g.Near(1));
    g.Put(g.Near(1.2f));
    g.Press(first);
    CHECK_EQ(g.owned, 4);
}
