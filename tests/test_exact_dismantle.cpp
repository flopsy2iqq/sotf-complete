// What comes off is what the crosshair is on.
#include "build_world.h"
#include "runner.h"

using namespace sc_test;

namespace {

SC_BINDINGS("test: exact_dismantle");
SC_CLASS(Collect, "Construction", "CollectPlacedElementModule");
SC_METHOD(TryStage, Collect, "System.Boolean TryStage(Construction.ModuleState)", bool(sc::Obj*, sc::Obj*));
SC_CLASS(Relocate, "Construction", "PlayerRelocateScrewStructureAction");
SC_METHOD(SetTarget, Relocate, "System.Void SetTargetStructure(Sons.Crafting.Structures.IScrewStructure)",
          void(sc::Obj*, sc::Obj*));

constexpr const char* kStage = "Construction.CollectPlacedElementModule::TryStage";
constexpr const char* kCrafted = "Construction.PlayerRelocateScrewStructureAction::SetTargetStructure";

struct World : BuildWorld {
    bool gameSaysYes = true;
    sc::Vec3 lookedAt{};
    sc::Obj* given = nullptr;

    explicit World(std::vector<std::string> omit = {}) : BuildWorld(std::move(omit)) {
        REQUIRE(sc_bindings.Resolve(nullptr));
        game.On(kStage, [this](Call& c) {
            lookedAt = game.Field<sc::Vec3>(target, "_lookAtPoint");
            c.Return(gameSaysYes);
        });
        game.On(kCrafted, [this](Call& c) { given = c.Arg<sc::Obj*>(0); });
        game.Only("exact_dismantle");
        game.Ticks(1);
    }
    // The game asks whether a piece of this structure may come off.
    bool Asks(sc::Obj* building) {
        game.Ticks(1);
        return AsksNow(building);
    }
    bool AsksNow(sc::Obj* building) {
        game.Field<sc::Obj*>(targeted, "<Structure>k__BackingField") = StructureOf(building);
        return TryStage(module, nullptr);
    }
    sc::Obj* Gives(sc::Obj* thing) {
        game.Ticks(1);
        given = nullptr;
        SetTarget(relocate, thing);
        return given;
    }
    sc::Obj* Shelf(const char* name) {
        return Solid(name, nullptr, {"Sons.Crafting.Structures.IScrewStructure"}, "Default");
    }
    sc::Obj* ShelfOf(sc::Obj* go) { return game.Component(go, "Sons.Crafting.Structures.IScrewStructure"); }
};

}  // namespace

TEST(ExactDismantle_NeverThePieceBehind) {
    World w;
    std::vector<sc::Obj*> front, back;
    sc::Obj* a = w.Building("beam", 1, &front);
    sc::Obj* b = w.Building("wall", 3, &back);
    w.line = {{front[0], 1.0f}, {back[1], 1.4f}};
    CHECK(w.Asks(a));
    CHECK(!w.Asks(b));
    // Also when the one in front may not come off: the game would go on to the next.
    w.gameSaysYes = false;
    CHECK(!w.Asks(a));
    w.gameSaysYes = true;
    CHECK(!w.Asks(b));
    CHECK_EQ(w.game.Calls(kStage), 2);
}

TEST(ExactDismantle_NotThroughAWallOrTheGround) {
    World w;
    std::vector<sc::Obj*> logs;
    sc::Obj* a = w.Building("beam", 1, &logs);
    sc::Obj* rock = w.Solid("rock", nullptr, {}, "Default");
    w.line = {{rock, 0.8f}, {logs[0], 1.0f}};
    CHECK(!w.Asks(a));
    // An invisible collider of the game is no obstacle, and neither is a zone.
    w.game.Kill(w.game.Component(rock, "UnityEngine.MeshRenderer"));
    sc::Obj* zone = w.Solid("zone", nullptr, {}, "Default");
    w.game.Set(w.game.Component(zone, "UnityEngine.Collider"), "isTrigger", true);
    sc::Obj* bare = w.game.NewGameObject("blocker", {"UnityEngine.Collider"});
    w.line = {{bare, 0.5f}, {zone, 0.6f}, {logs[0], 1.0f}};
    CHECK(w.Asks(a));
    sc::Obj* ground = w.game.NewGameObject("ground", {"UnityEngine.Collider"});
    w.game.Set(ground, "layer", BuildWorld::LayerNumber("Terrain"));
    w.line = {{ground, 0.8f}, {logs[0], 1.0f}};
    CHECK(!w.Asks(a));
}

TEST(ExactDismantle_AThinStickHasOnlyATrigger) {
    World w;
    std::vector<sc::Obj*> stick, log;
    sc::Obj* a = w.Building("stick", 1, &stick);
    sc::Obj* b = w.Building("log", 1, &log);
    w.game.Set(w.game.Component(stick[0], "UnityEngine.Collider"), "isTrigger", true);
    w.line = {{stick[0], 1.0f}, {log[0], 1.05f}};
    CHECK(w.Asks(a));
    CHECK(!w.Asks(b));
}

TEST(ExactDismantle_BesideThePieceStillCountsWhenItIsClear) {
    World w;
    std::vector<sc::Obj*> one, two;
    sc::Obj* a = w.Building("a", 1, &one);
    sc::Obj* b = w.Building("b", 1, &two);
    w.tube = {{one[0], 1.5f, 0.05f}};
    CHECK(w.Asks(a));
    CHECK(!w.Asks(b));
    // As near on the other side: which one? None.
    w.tube = {{one[0], 1.5f, 0.05f}, {two[0], 1.5f, -0.06f}};
    CHECK(!w.Asks(a));
    CHECK(!w.Asks(b));
    // Clearly nearer.
    w.tube = {{one[0], 1.5f, 0.02f}, {two[0], 1.5f, -0.08f}};
    CHECK(w.Asks(a));
    CHECK(!w.Asks(b));
    // Touched by the tube, but hidden behind something.
    w.tube = {{one[0], 1.5f, 0.05f}};
    w.on = {{one[0], two[0]}};
    CHECK(!w.Asks(a));
}

TEST(ExactDismantle_TheLogOfAFloorIsTheOneInTheCrosshair) {
    World w;
    std::vector<sc::Obj*> logs;
    sc::Obj* floor = w.Building("floor", 3, &logs);
    for (int i = 0; i < 3; ++i)
        w.game.Set(w.game.Component(logs[static_cast<size_t>(i)], "UnityEngine.Transform"), "position",
                   sc::Vec3{0, 1.7f, 1.0f + 0.4f * static_cast<float>(i)});
    // Floors give the log nearest to the point.
    w.game.On("Construction.Structure::TryGetRemoveableElement", [&](Call& c) {
        sc::Obj* best = nullptr;
        float distance = 1e9f;
        for (sc::Obj* log : logs) {
            const float d = sc::Distance(sc::unity::Position(sc::unity::TransformOf(log)), c.Arg<sc::Vec3>(0));
            if (d < distance) distance = d, best = w.ElementOf(log);
        }
        *c.Arg<sc::Obj**>(1) = best;
        c.Return(true);
    });
    w.line = {{logs[1], 1.4f}};
    w.game.Field<sc::Vec3>(w.target, "_lookAtPoint") = {0, 1.7f, 1.0f};  // the game's guess: the first log
    CHECK(w.Asks(floor));
    CHECK(sc::Distance(w.lookedAt, {0, 1.7f, 1.4f}) < 0.01f);
    // Not taken: the target is as the game left it.
    w.game.Field<sc::Vec3>(w.target, "_lookAtPoint") = {0, 1.7f, 1.0f};
    w.gameSaysYes = false;
    CHECK(!w.Asks(floor));
    CHECK(sc::Distance(w.lookedAt, {0, 1.7f, 1.4f}) < 0.01f);
    CHECK(sc::Distance(w.game.Field<sc::Vec3>(w.target, "_lookAtPoint"), {0, 1.7f, 1.0f}) < 0.001f);
}

TEST(ExactDismantle_AShelfBehindAWallStays) {
    World w;
    std::vector<sc::Obj*> logs;
    w.Building("wall", 2, &logs);
    sc::Obj* shelf = w.Shelf("shelf");
    w.line = {{logs[0], 1.0f}, {shelf, 1.6f}};
    CHECK(w.Gives(w.ShelfOf(shelf)) == nullptr);
    CHECK_EQ(w.game.Calls(kCrafted), 1);  // the game is told: nothing
    w.line = {{shelf, 1.6f}};
    CHECK(w.Gives(w.ShelfOf(shelf)) == w.ShelfOf(shelf));
    // While the key is held it stays, wherever the eye goes.
    w.game.Field<bool>(w.relocate, "_isDismantling") = true;
    w.line = {{logs[0], 1.0f}};
    CHECK(w.Gives(w.ShelfOf(shelf)) == w.ShelfOf(shelf));
}

TEST(ExactDismantle_TheZoneAroundAThing) {
    World w;
    w.game.Field<float>(w.relocate, "_maxDistance") = 3;
    bool can = true;
    w.game.On("Construction.PlayerRelocateScrewStructureAction::CanBeDismantled", [&](Call& c) { c.Return(can); });
    sc::Obj *chair = w.Shelf("chair"), *shelf = w.Shelf("shelf");
    sc::Obj* zone = w.Under(chair, w.game.NewGameObject("zone", {"UnityEngine.Collider"}));
    w.game.Set(w.game.Component(zone, "UnityEngine.Collider"), "isTrigger", true);
    // Only the zone, and the ground behind it: near enough, as in the game.
    sc::Obj* ground = w.game.NewGameObject("ground", {"UnityEngine.Collider"});
    w.game.Set(ground, "layer", BuildWorld::LayerNumber("Terrain"));
    w.line = {{zone, 1.0f}, {ground, 2.0f}};
    CHECK(w.Gives(w.ShelfOf(chair)) == w.ShelfOf(chair));
    // Another thing is what one sees through the zone: that one, if it may be taken.
    w.line = {{zone, 1.0f}, {shelf, 1.5f}};
    CHECK(w.Gives(w.ShelfOf(chair)) == w.ShelfOf(shelf));
    can = false;
    CHECK(w.Gives(w.ShelfOf(chair)) == nullptr);
}

TEST(ExactDismantle_SwitchedOffItIsTheGameAlone) {
    World w;
    const int handles = Fake()->handles();
    std::vector<sc::Obj*> front, back;
    w.Building("beam", 1, &front);
    sc::Obj* b = w.Building("wall", 3, &back);
    w.line = {{front[0], 1.0f}, {back[1], 1.4f}};
    for (int i = 0; i < 10; ++i) {
        w.game.Only("exact_dismantle");
        CHECK(!w.Asks(b));
        sc::settings::SetMode(*sc::Feature::Find("exact_dismantle"), sc::Mode::kOff);
        sc::runner::SettingsChanged();
        CHECK(w.Asks(b));
        CHECK(w.Gives(w.manager) == w.manager);
    }
    CHECK(Fake()->handles() <= handles);
}

TEST(ExactDismantle_AnErrorLeavesTheChoiceToTheGame) {
    World w;
    std::vector<sc::Obj*> front, back;
    w.Building("beam", 1, &front);
    sc::Obj* b = w.Building("wall", 3, &back);
    w.game.On("UnityEngine.Physics::RaycastNonAlloc", [&](Call&) { w.game.Throw("no physics"); });
    CHECK(w.Asks(b));
    w.game.Kill(w.game.frame.camera ? w.game.frame.cameraTransform : nullptr);
    CHECK(w.AsksNow(b));
}

TEST(ExactDismantle_WithoutTheModuleItIsNotAvailable) {
    FakeGame game({"Construction.CollectPlacedElementModule::TryStage"});
    game.EnterWorld();
    sc::Feature& f = game.Only("exact_dismantle");
    game.Ticks(2);
    CHECK(sc::runner::StatusOf(f).state == sc::runner::State::kUnavailable);
}
