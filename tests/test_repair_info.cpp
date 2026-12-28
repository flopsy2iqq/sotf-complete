// repair_info: how strong a piece is, and how many blows it still needs.
#include "build_world.h"
#include "damage_notes.h"
#include "runner.h"

#include <map>

using namespace sc_test;

namespace {

const std::string kManager = "Construction.StructureDestructionManager";
const std::string kTool = "Sons.Weapon.RepairToolWeaponController";
SC_BINDINGS("test: repair_info");
SC_CLASS(GameObject, "UnityEngine", "GameObject");

struct Works : BuildWorld {
    Obj *notes = nullptr, *item = nullptr, *tool = nullptr;
    std::vector<std::vector<Obj*>> damaged, bent;
    std::map<Obj*, std::vector<Obj*>> heldBy;  // Structure, what carries it

    Works() {
        REQUIRE(sc_bindings.Resolve(nullptr));
        game.SetParent("TMPro.TextMeshProUGUI", "TMPro.TMP_Text");
        Obj* hud = game.NewGameObject("PlayerUI", {"HudGui", "UnityEngine.Canvas"});
        game.SetStatic("HudGui", "Instance", game.Component(hud, "HudGui"));
        game.Field<Obj*>(game.Component(hud, "HudGui"), "_generalMessageView") =
            Under(hud, game.NewGameObject("message", {"TMPro.TextMeshProUGUI"}));
        notes = game.New(kManager);
        game.StaticField<Obj*>(kManager, "_instance") = notes;
        tool = game.New("Sons.Inventory.ItemInstance");
        game.Field<Obj*>(tool, "<ItemObject>k__BackingField") = game.NewGameObject("RepairToolHeld", {kTool});
        game.StaticField<Obj*>("TheForest.Utils.LocalPlayer", "<Inventory>k__BackingField") =
            game.New("TheForest.Items.Inventory.PlayerInventory");
        game.On("TheForest.Items.Inventory.PlayerInventory::get_RightHandItem", [this](Call& c) { c.Return(item); });
        game.On("Construction.Structure::get_SupportedByWithRepairPriority", [this](Call& c) {
            const auto& api = sc::Il2CppApi::Get();
            const auto& below = heldBy[c.self];
            FakeClass* number = Fake()->findClass("System.Int32");
            if (!number) number = Fake()->defineClass("System", "Int32", "System.Object", 4);
            Obj* array = api.NewArray(reinterpret_cast<sc::Il2CppClass*>(number), below.size());
            auto* out = static_cast<int32_t*>(static_cast<void*>(api.ArrayData(array)));
            for (size_t i = 0; i < below.size(); ++i) out[i] = static_cast<int32_t>(i);
            c.Return(array);
        });
        game.On("Construction.Structure::TryGetStructureAtDir", [this](Call& c) {
            const auto& below = heldBy[c.self];
            const auto i = static_cast<size_t>(c.Arg<int32_t>(0));
            *c.Arg<Obj**>(1) = i < below.size() ? below[i] : nullptr;
            c.Return(i < below.size());
        });
        sc::settings::Get().language.Set("en");
        Write();
        game.Only("repair_info");
        game.Ticks(130);
    }
    void Write() {
        game.Field<Obj*>(notes, "_structureHealth") = Collection(CollectionClass("FakeDictionary", "_entries", "_count"), damaged);
        game.Field<Obj*>(notes, "_distortedStructures") = Collection(CollectionClass("FakeSet", "_slots", "_lastIndex"), bent);
    }
    void Damage(Obj* structure, float health, float whole = 200) {
        std::erase_if(damaged, [&](const auto& e) { return e[1] == structure; });
        if (health < whole) {
            Obj* info = game.New("Construction.StructureInfo");
            game.Field<float>(info, "<Health>k__BackingField") = health;
            game.Field<float>(info, "<MaxHealth>k__BackingField") = whole;
            damaged.push_back({reinterpret_cast<Obj*>(1), structure, info});
        }
        Write();
    }
    std::string Says() {
        for (Obj* go : sc::unity::FindAll(GameObject, true))
            if (sc::unity::Name(go) == "sotf-complete reason" && sc::unity::IsActive(go))
                return sc::Il2CppApi::Get().StringText(game.Get<Obj*>(game.Component(go, "TMPro.TextMeshProUGUI"), "text"));
        return "";
    }
    std::string Now(int ticks = 60) {
        game.Ticks(ticks);
        return Says();
    }
    void TakeTool() { item = tool; }
};

}  // namespace

TEST(RepairInfo_StrengthAndBlows) {
    Works w;
    std::vector<Obj*> logs;
    Obj* wall = w.StructureOf(w.Building("wall", 2, &logs));
    w.Damage(wall, 90);
    w.line = {{logs[0], 2}};
    CHECK_EQ(w.Now(), "");  // no tool
    w.TakeTool();
    CHECK_EQ(w.Now(), "Strength 45%, 3 more blows");
    w.Damage(wall, 130);
    CHECK_EQ(w.Now(), "Strength 65%, 2 more blows");
    w.Damage(wall, 170);
    CHECK_EQ(w.Now(), "Strength 85%, one more blow");
    w.Damage(wall, 200);  // whole: the game forgets it
    CHECK_EQ(w.Now(), "Nothing nearby is damaged");
    CHECK_EQ(w.Now(400), "");
}

// The game mends what carries a piece first, and says nothing about it.
TEST(RepairInfo_WhatHoldsItComesFirst) {
    Works w;
    std::vector<Obj*> logs;
    Obj* wall = w.StructureOf(w.Building("wall", 1, &logs));
    Obj* beam = w.StructureOf(w.Building("beam", 1));
    Obj* below = w.StructureOf(w.Building("wall below", 1));
    Obj* whole = w.StructureOf(w.Building("whole", 1));
    Obj* hidden = w.StructureOf(w.Building("under the whole one", 1));
    w.heldBy = {{wall, {beam, whole}}, {beam, {below, wall}}, {whole, {hidden}}};
    w.Damage(wall, 180);
    w.Damage(beam, 100);
    w.Damage(below, 120);
    w.Damage(hidden, 10);
    w.line = {{logs[0], 2}};
    w.TakeTool();
    CHECK_EQ(w.Now(), "Strength 90%, 6 more blows: what holds it is mended first");
}

TEST(RepairInfo_HowManyNearBy) {
    Works w;
    Obj* a = w.StructureOf(w.Building("a", 1));
    Obj* b = w.StructureOf(w.Building("b", 1));
    Obj* distant = w.Building("far", 1);
    w.game.Set(w.game.Component(distant, "UnityEngine.Transform"), "position", sc::Vec3{500, 0, 0});
    w.Damage(a, 150);
    w.Damage(b, 41);
    w.Damage(w.StructureOf(distant), 5);
    w.TakeTool();
    CHECK_EQ(w.Now(), "Damaged nearby: 2, the worst at 20%");
    CHECK_EQ(w.Now(400), "");  // it is no lamp
    w.game.frame.playerPos.x = 490;  // a walk past another one
    CHECK_EQ(w.Now(), "");
    w.game.frame.playerPos.x = 0;
    CHECK_EQ(w.Now(), "");
    w.Damage(b, 200);
    CHECK_EQ(w.Now(), "Damaged nearby: 1, the worst at 75%");
    w.item = nullptr;
    CHECK_EQ(w.Now(), "");
}

TEST(RepairInfo_AGuestIsToldTheNumberOnly) {
    Works w;
    w.game.frame.role = sc::Role::kClient;
    std::vector<Obj*> logs;
    Obj* wall = w.StructureOf(w.Building("wall", 1, &logs));
    w.Damage(wall, 90);
    w.bent = {{reinterpret_cast<Obj*>(1), wall}};
    w.Write();
    w.line = {{logs[0], 2}};
    w.TakeTool();
    CHECK_EQ(w.Now(), "Bent nearby: 1");
}

TEST(RepairInfo_ThePieceBreaksAndOffLeavesNothing) {
    Works w;
    std::vector<Obj*> logs;
    Obj* go = w.Building("wall", 1, &logs);
    Obj* wall = w.StructureOf(go);
    Obj* beam = w.StructureOf(w.Building("beam", 1));
    w.heldBy = {{wall, {beam}}};
    w.Damage(wall, 90);
    w.Damage(beam, 90);
    w.line = {{logs[0], 2}};
    w.TakeTool();
    CHECK(!w.Now().empty());
    w.game.Kill(beam);
    CHECK_EQ(w.Now(), "Strength 45%, 3 more blows");
    sc::Feature& f = *sc::Feature::Find("repair_info");
    const auto off = [&] {
        sc::settings::SetMode(f, sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
    };
    off();
    const int handles = Fake()->handles(), objects = w.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 10; ++i) {
        w.game.Only("repair_info");
        CHECK(!w.Now().empty());
        off();
        CHECK_EQ(w.Says(), "");
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(w.game.Living("UnityEngine.GameObject"), objects);
}

TEST(RepairInfo_PlaysWithoutSearching) {
    Works w;
    w.TakeTool();
    w.game.CheckPlaysWithoutSearching();
}
