// The outline around damaged pieces of buildings, and the outline itself.
#include "fake_game.h"
#include "feature.h"
#include "il2cpp_api.h"
#include "runner.h"
#include "test_framework.h"
#include "../src/features/ui_outline.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kStructure = "Construction.Structure";
constexpr const char* kTool = "Sons.Weapon.RepairToolWeaponController";
constexpr const char* kManager = "Construction.StructureDestructionManager";

// Dictionary<object, object> and HashSet<object> as il2cpp lays them out.
FakeClass* CollectionClass(const char* name, const char* items, const char* count) {
    FakeClass* c = Fake()->findClass(name);
    if (c) return c;
    c = Fake()->defineClass("", name, "System.Object", -1);
    Fake()->defineField(c, items, "Entry[]", false, 0x18, 8);
    Fake()->defineField(c, count, "System.Int32", false, 0x20, 4);
    return c;
}
Obj* Collection(FakeClass* cls, const std::vector<std::vector<Obj*>>& entries) {
    const Il2CppApi& api = Il2CppApi::Get();
    const size_t words = entries.empty() ? 1 : entries[0].size();
    Obj* array = api.NewArray(reinterpret_cast<Il2CppClass*>(Fake()->findClass("UnityEngine.Object")), entries.size() * words);
    Obj** out = reinterpret_cast<Obj**>(api.ArrayData(array));
    for (const auto& e : entries) out = std::copy(e.begin(), e.end(), out);
    Obj* c = api.NewObject(reinterpret_cast<Il2CppClass*>(cls));
    auto* raw = reinterpret_cast<uint8_t*>(c);
    *reinterpret_cast<Obj**>(raw + 0x18) = array;
    *reinterpret_cast<int32_t*>(raw + 0x20) = static_cast<int32_t>(entries.size());
    return c;
}

struct Site {
    FakeGame game;
    Obj *tool = nullptr, *manager = nullptr, *item = nullptr;
    Feature* feature = nullptr;
    std::vector<std::vector<Obj*>> damaged, bent;

    Site() {
        game.On("ShaderRuntimeLookup::Find", [this](Call& c) { c.Return(game.New("UnityEngine.Shader")); });
        game.On("UnityEngine.Mesh::get_subMeshCount", [](Call& c) { c.Return(1); });
        game.EnterWorld();
        feature = &game.Only("damaged_structures");
        manager = game.Component(game.NewGameObject("Manager", {kManager}), kManager);
        tool = game.NewGameObject("RepairToolHeld", {kTool});
        item = Item(tool);
        game.On("TheForest.Items.Inventory.PlayerInventory::get_RightHandItem", [this](Call& c) { c.Return(item); });
        game.StaticField<Obj*>("TheForest.Utils.LocalPlayer", "<Inventory>k__BackingField") =
            game.New("TheForest.Items.Inventory.PlayerInventory");
        Update();
    }
    void Update() {
        game.StaticField<Obj*>(kManager, "_instance") = manager;
        game.Field<Obj*>(manager, "_structureHealth") = Collection(CollectionClass("FakeDictionary", "_entries", "_count"), damaged);
        game.Field<Obj*>(manager, "_distortedStructures") = Collection(CollectionClass("FakeSet", "_slots", "_lastIndex"), bent);
    }
    Obj* Item(Obj* object) {
        Obj* made = game.New("Sons.Inventory.ItemInstance");
        game.Field<Obj*>(made, "<ItemObject>k__BackingField") = object;
        return made;
    }
    Obj* Piece(float x, const char* model = "Log") {
        Obj* go = game.NewGameObject(model, {kStructure, "UnityEngine.MeshFilter", "UnityEngine.MeshRenderer"});
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", Vec3{x, 0, 0});
        game.Set(game.Component(go, "UnityEngine.MeshFilter"), "sharedMesh", game.New("UnityEngine.Mesh"));
        return game.Component(go, kStructure);
    }
    void Damage(Obj* structure, float health) {
        Obj* info = game.New("Construction.StructureInfo");
        game.Field<float>(info, "<Health>k__BackingField") = health;
        game.Field<float>(info, "<MaxHealth>k__BackingField") = 100;
        damaged.push_back({reinterpret_cast<Obj*>(1), structure, info});
        Update();
    }
    int Outlined() { return game.Living("UnityEngine.MeshRenderer") - pieces; }
    int pieces = 0;
};

}  // namespace

TEST(DamagedStructures_AreOutlinedWhileTheToolIsHeld) {
    Site s;
    Obj* close = s.Piece(3);
    s.Piece(4);  // whole
    Obj* distant = s.Piece(400);
    s.pieces = 3;
    s.Damage(close, 50);
    s.Damage(distant, 50);
    s.game.Ticks(30, 0.1f);
    CHECK_EQ(s.Outlined(), 1);
    // Follows a piece that sinks.
    Obj* at = s.game.Component(close, "UnityEngine.Transform");
    s.game.Set(at, "position", Vec3{3, -1, 0});
    s.game.Ticks(8, 0.1f);
    // Repaired: the game forgets it.
    s.damaged.clear();
    s.Update();
    s.game.Ticks(8, 0.1f);
    CHECK_EQ(s.Outlined(), 0);
    // Breaking ones are outlined too, by the other colour.
    s.Damage(close, 10);
    s.game.Ticks(8, 0.1f);
    CHECK_EQ(s.Outlined(), 1);
    CHECK_EQ(s.game.Living("UnityEngine.Material"), 2);
    // The tool goes back on the belt.
    s.item = nullptr;
    s.game.Ticks(2, 0.1f);
    CHECK_EQ(s.Outlined(), 0);
    CHECK_EQ(s.game.Living("UnityEngine.Material"), 0);
}

TEST(DamagedStructures_AGuestSeesTheBentOnes) {
    Site s;
    s.game.frame.role = Role::kClient;
    Obj* piece = s.Piece(3);
    s.pieces = 1;
    s.bent.push_back({reinterpret_cast<Obj*>(1), piece});
    s.bent.push_back({nullptr, nullptr});  // a free place
    s.Update();
    s.game.Ticks(30, 0.1f);
    CHECK_EQ(s.Outlined(), 1);
}

TEST(DamagedStructures_LeaveNothingBehind) {
    Site s;
    s.Damage(s.Piece(3), 50);
    s.Damage(s.Piece(5), 5);
    s.pieces = 2;
    const int objects = s.game.Living("UnityEngine.GameObject");
    const int handles = Fake()->handles();
    for (int i = 0; i < 10; ++i) {
        s.game.Ticks(20, 0.1f);
        CHECK_EQ(s.Outlined(), 2);
        s.feature->Reset();
        CHECK_EQ(s.game.Living("UnityEngine.GameObject"), objects);
        CHECK_EQ(s.game.Living("UnityEngine.Material"), 0);
    }
    CHECK_EQ(Fake()->handles(), handles);
    // Something else in the hand, its model still loading at first. The scene
    // is never searched: that costs 40 ms.
    s.item = s.Item(nullptr);
    s.game.Ticks(5, 0.1f);
    s.item = s.Item(s.game.NewGameObject("Axe"));
    s.game.Ticks(30, 0.1f);
    CHECK_EQ(s.Outlined(), 0);
    CHECK_EQ(s.game.Calls("UnityEngine.Object::FindAnyObjectByType"), 0);
    CHECK_EQ(s.game.Calls("UnityEngine.Object::FindObjectsByType"), 0);
}

TEST(DamagedStructures_SurviveDyingPiecesAndAMissingShader) {
    Site s;
    Obj* piece = s.Piece(3);
    s.Damage(piece, 50);
    s.pieces = 1;
    s.game.Ticks(20, 0.1f);
    CHECK_EQ(s.Outlined(), 1);
    s.game.Kill(unity::GameObjectOf(piece));
    s.pieces = 0;
    s.game.Ticks(8, 0.1f);
    CHECK_EQ(s.Outlined(), 0);
    s.feature->Reset();
    s.game.On("ShaderRuntimeLookup::Find", [](Call&) {});
    s.game.On("UnityEngine.Shader::Find", [](Call&) {});
    s.Damage(s.Piece(3), 50);
    s.pieces = 1;
    s.game.Ticks(20, 0.1f);
    CHECK_EQ(s.Outlined(), 0);
    CHECK(runner::StatusOf(*s.feature).state == runner::State::kRunning);
}

TEST(Outline_TakesTheNearModelOnly) {
    Site s;
    s.item = nullptr;
    ui::Outlines outline{{1, 1, 1, 1}};
    std::string why;
    CHECK(ui::OutlineReady(&why));
    outline.Only({s.Piece(1, "Wall_LOD0"), s.Piece(1, "Wall_LOD1")});
    CHECK_EQ(outline.Things(), 2u);
    CHECK_EQ(outline.Meshes(), 1u);
    outline.Clear();
    CHECK_EQ(outline.Things(), 0u);
}
