// spent_arrows: outlines around the arrows of the weapon in the hand.
#include "fake_game.h"
#include "feature.h"
#include "il2cpp_api.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kPickUp = "Sons.Gameplay.PickUp";
constexpr int32_t kArrow = 507, kStick = 392;

struct Range {
    FakeGame game;
    Obj *item = nullptr, *ammo = nullptr;
    std::vector<Obj*> things;
    Feature* feature = nullptr;

    Range() {
        game.On("ShaderRuntimeLookup::Find", [this](Call& c) { c.Return(game.New("UnityEngine.Shader")); });
        game.On("UnityEngine.Mesh::get_subMeshCount", [](Call& c) { c.Return(1); });
        game.SetParent("Sons.Weapon.BowWeaponController", "Sons.Weapon.RangedWeaponController");
        game.SetParent("Sons.Weapon.CrossbowWeaponController", "Sons.Weapon.RangedWeaponController");
        game.EnterWorld();
        feature = &game.Only("spent_arrows");
        game.On("TheForest.Items.Inventory.PlayerInventory::get_RightHandItem", [this](Call& c) { c.Return(item); });
        game.StaticField<Obj*>("TheForest.Utils.LocalPlayer", "<Inventory>k__BackingField") =
            game.New("TheForest.Items.Inventory.PlayerInventory");
        game.On("UnityEngine.Physics::OverlapSphereNonAlloc", [this](Call& c) {
            const auto out = unity::ArrayItems(c.Arg<Obj*>(2));
            int32_t n = 0;
            for (Obj* o : things) out[static_cast<size_t>(n++)] = game.Component(o, "UnityEngine.CapsuleCollider");
            c.Return(n);
        });
    }
    void Hold(const char* weapon, int32_t shoots = kArrow) {
        Obj* go = game.NewGameObject("Held", {weapon});
        Obj* ranged = game.Component(game.NewGameObject("Ranged", {"Sons.Weapon.RangedWeapon"}), "Sons.Weapon.RangedWeapon");
        ammo = game.New("Sons.Weapon.RangedWeapon.Ammo");
        game.Field<int32_t>(ammo, "_type") = shoots;
        game.Field<Obj*>(ranged, "_ammo") = ammo;
        game.Field<Obj*>(game.Component(go, weapon), "_rangedWeapon") = ranged;
        item = game.New("Sons.Inventory.ItemInstance");
        game.Field<Obj*>(item, "<ItemObject>k__BackingField") = go;
    }
    Obj* Put(int32_t kind) {
        Obj* go = game.NewGameObject("Thing", {kPickUp, "UnityEngine.CapsuleCollider", "UnityEngine.MeshFilter", "UnityEngine.MeshRenderer"});
        game.Set(game.Component(go, "UnityEngine.MeshFilter"), "sharedMesh", game.New("UnityEngine.Mesh"));
        game.Field<int32_t>(game.Component(go, kPickUp), "_itemId") = kind;
        things.push_back(go);
        return go;
    }
    int Outlined() { return game.Living("UnityEngine.MeshRenderer") - static_cast<int>(things.size()); }
};

}  // namespace

TEST(SpentArrows_OnlyThoseTheWeaponShoots) {
    Range r;
    for (int i = 0; i < 60; ++i) r.Put(kStick);  // more than one tick looks at
    Obj* arrow = r.Put(kArrow);
    r.Put(kArrow);
    r.game.Ticks(20, 0.1f);
    CHECK_EQ(r.Outlined(), 0);  // empty hands
    CHECK_EQ(r.game.Calls("UnityEngine.Physics::OverlapSphereNonAlloc"), 0);
    r.Hold("Sons.Weapon.BowWeaponController");
    r.game.Ticks(20, 0.1f);
    CHECK_EQ(r.Outlined(), 2);
    r.game.Field<bool>(r.game.Component(arrow, kPickUp), "_isCollected") = true;
    r.game.Ticks(20, 0.1f);
    CHECK_EQ(r.Outlined(), 1);
    r.item = nullptr;
    r.game.Ticks(3, 0.1f);
    CHECK_EQ(r.Outlined(), 0);
    CHECK_EQ(r.game.Living("UnityEngine.Material"), 0);
}

TEST(SpentArrows_KindsLoadedBeforeCountToo) {
    Range r;
    r.Put(kArrow);
    r.Put(618);
    r.Hold("Sons.Weapon.CrossbowWeaponController");
    r.game.Ticks(20, 0.1f);
    CHECK_EQ(r.Outlined(), 1);
    r.game.Field<int32_t>(r.ammo, "_type") = 618;
    r.game.Ticks(20, 0.1f);
    CHECK_EQ(r.Outlined(), 2);
}

TEST(SpentArrows_NotWithAnotherWeaponAndNothingStays) {
    Range r;
    r.Put(kArrow);
    r.Hold("Sons.Weapon.RangedWeaponController");  // a pistol
    r.game.Ticks(20, 0.1f);
    CHECK_EQ(r.Outlined(), 0);
    r.Hold("Sons.Weapon.BowWeaponController");
    r.game.Ticks(20, 0.1f);
    const int handles = Fake()->handles();
    for (int i = 0; i < 5; ++i) {
        CHECK_EQ(r.Outlined(), 1);
        r.feature->Reset();
        CHECK_EQ(r.Outlined(), 0);
        r.game.Ticks(20, 0.1f);
    }
    CHECK_EQ(Fake()->handles(), handles);
    r.game.Kill(r.things[0]);
    r.things.clear();
    r.game.Ticks(20, 0.1f);
    CHECK_EQ(r.Outlined(), 0);
}
