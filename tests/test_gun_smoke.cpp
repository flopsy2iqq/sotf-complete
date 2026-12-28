// gun_smoke: puffs at the barrel after a shot of one's own, a curl after several,
// and nothing for the shots of others or without a gun.
#include "../src/features/sound_loud.h"
#include "../tools/fmod_bench/bench.h"
#include "life_world.h"

using namespace sc_test;
using sc::Vec3;

namespace {

constexpr const char* kPistol = "event:/SotF Events/player sounds/Weapons/PistolTactical/PistoltacticalFire";

struct Range : LifeWorld {
    sc::bench::Bench bench;
    Obj* items = nullptr;
    Obj* gun = nullptr;
    Obj* muzzle = nullptr;
    Vec3 barrel{};

    Range() : LifeWorld("gun_smoke") {
        const std::string player = "TheForest.Utils.LocalPlayer";
        items = game.Component(game.NewGameObject("items", {"TheForest.Items.Inventory.PlayerInventory"}),
                               "TheForest.Items.Inventory.PlayerInventory");
        game.Field<Obj*>(items, "_equipmentSlots") = Array({nullptr, nullptr, nullptr});
        Obj* item = game.New("Sons.Inventory.ItemInstance");
        gun = game.NewGameObject("PistolHeld", {"Sons.Weapon.RangedWeapon"});
        muzzle = game.Component(game.NewGameObject("ProjectileVisualTransform"), "UnityEngine.Transform");
        barrel = game.frame.cameraPos + Vec3{0.1f, -0.1f, 0.6f};
        game.Set(muzzle, "position", barrel);
        game.Field<Obj*>(game.Component(gun, "Sons.Weapon.RangedWeapon"), "_projectileVisualTransform") = muzzle;
        game.Field<Obj*>(item, "<ItemObject>k__BackingField") = gun;
        game.SetStatic(player, "Inventory", items);
        game.Set(items, "RightHandItem", item);
    }
    ~Range() {
        // The feature first, while the sound it listens to is still there.
        Switch(false);
    }
    bool Open() {
        if (!sc::bench::Bench::Available()) return false;
        std::string error;
        REQUIRE(bench.Open(&error));
        Run(0.2f);
        emitted.clear();
        return true;
    }
    void Run(float seconds) {
        for (float t = 0; t < seconds; t += 0.02f) {
            game.Ticks(1, 0.02f);
            bench.Update(1);
        }
    }
    size_t Shoot(Vec3 at, float upgrade = 0) {
        emitted.clear();
        const auto i = sc::fmod::Find(kPistol).Create();
        i.SetPosition(at);
        i.Set("upgrade", upgrade);
        i.Start();
        i.Release();
        game.Ticks(1, 0.02f);
        bench.Update(1);
        return emitted.size();
    }
};

}  // namespace

TEST(GunSmoke_AtTheBarrelAndDrifting) {
    Range r;
    if (!r.Open()) return;
    const size_t puffs = r.Shoot(r.barrel);
    std::printf("  %zu puffs\n", puffs);
    CHECK(puffs >= 6 && puffs <= 16);
    for (const Emitted& e : r.emitted) {
        CHECK(sc::Distance(e.position, r.barrel) < 0.2f);
        CHECK(e.velocity.z > 0.2f);  // where the gun points
        CHECK(e.lifetime > 1 && e.lifetime < 2.6f);
        CHECK(e.alpha > 30 && e.alpha < 90);
    }
    const size_t silenced = r.Shoot(r.barrel, 0.2f);
    CHECK(silenced > 0 && silenced < puffs);
    CHECK_EQ(r.Shoot({0, 0, 20}), size_t{0});  // somebody else's
    r.Run(4);
    r.emitted.clear();
    r.Run(1);
    CHECK_EQ(r.emitted.size(), size_t{0});
}

TEST(GunSmoke_CurlsFromAHotBarrel) {
    Range r;
    if (!r.Open()) return;
    for (int i = 0; i < 5; ++i) {
        r.Shoot(r.barrel);
        r.Run(0.3f);
    }
    r.emitted.clear();
    r.Run(1);
    std::printf("  %zu puffs in the second after five shots\n", r.emitted.size());
    CHECK(r.emitted.size() > 5 && r.emitted.size() < 25);
    for (const Emitted& e : r.emitted) CHECK(sc::Distance(e.position, r.barrel) < 0.05f);
    r.game.Kill(r.gun);  // put away
    r.emitted.clear();
    r.Run(1);
    CHECK_EQ(r.emitted.size(), size_t{0});
    // Without a gun that can be found it comes from where a barrel would be.
    CHECK(r.Shoot(r.barrel) > 5);
    CHECK(sc::Distance(r.emitted[0].position, r.game.frame.cameraPos) < 1.1f);
}

// The first shot took 15 ms in the game: the way to the barrel and the puffs are
// gone through once behind the black screen.
TEST(GunSmoke_TheFirstShotIsRehearsed) {
    Range r;
    if (!sc::bench::Bench::Available()) return;
    std::string error;
    REQUIRE(r.bench.Open(&error));
    r.game.ForgetCalls();
    REQUIRE(r.game.frame.unseen);
    r.Run(0.5f);
    CHECK_EQ(r.emitted.size(), size_t{0});  // nothing that could be seen
    CHECK(r.warmed.size() > 5);
    CHECK_EQ(r.game.Calls("TheForest.Items.Inventory.PlayerInventory::get_RightHandItem"), 1);
    CHECK(r.game.Calls("UnityEngine.Transform::get_position_Injected") + r.game.Calls("UnityEngine.Transform::get_position") > 0);
    r.warmed.clear();
    r.Run(3);
    CHECK_EQ(r.warmed.size() + r.emitted.size(), size_t{0});  // once
    CHECK(r.Shoot(r.barrel) > 5);
}

// While a world loads the player may be there before the inventory has woken up:
// asked for the held item, the game would throw then.
TEST(GunSmoke_DoesNotAskAnInventoryThatStillSleeps) {
    Range r;
    if (!sc::bench::Bench::Available()) return;
    std::string error;
    REQUIRE(r.bench.Open(&error));
    r.game.Field<Obj*>(r.items, "_equipmentSlots") = nullptr;
    r.game.ForgetCalls();
    r.Run(0.5f);
    CHECK_EQ(r.game.Calls("TheForest.Items.Inventory.PlayerInventory::get_RightHandItem"), 0);
    CHECK(r.warmed.size() > 5);
    CHECK_EQ(r.emitted.size(), size_t{0});
    CHECK(r.Shoot(r.barrel) > 5);
}

TEST(GunSmoke_LeavesNothing) {
    Range r;
    if (!r.Open()) return;
    r.CheckLeavesNothing([&] {
        r.Run(0.1f);
        r.Shoot(r.barrel);
    });
}
