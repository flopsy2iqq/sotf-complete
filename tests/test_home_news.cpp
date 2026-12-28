// home_news: what traps, plants and buildings did while the player was out.
#include "damage_notes.h"
#include "handy_hands.h"

using namespace sc_test;
using sc::Vec3;

namespace {

const std::string kTraps = "Sons.Gameplay.Traps.", kGarden = "Sons.Gameplay.Gardening.";
constexpr const char* kManager = "Construction.StructureDestructionManager";

struct Home : HandyPlayer {
    std::vector<Obj*> traps, plots;
    std::vector<std::vector<Obj*>> damaged;
    std::map<Obj*, bool> goneOff;
    Obj* manager = nullptr;

    Home() {
        game.SetParent(kTraps + "SmallAnimalCatcherTrap", kTraps + "BaseTrapController");
        game.On(kTraps + "BaseTrapController::get_IsTriggered", [this](Call& c) { c.Return(goneOff[c.self]); });
        game.On("BoltEntity::get_isAttached", [](Call& c) { c.Return(true); });
        manager = game.Component(game.NewGameObject("Manager", {kManager}), kManager);
        game.StaticField<Obj*>(kManager, "_instance") = manager;
        feature = &game.Only("home_news");
        Update();
    }
    void Update() {
        game.StaticField<Obj*>(kTraps + "TrapSaveManager", "_trapStructures") = game.List(traps);
        game.StaticField<Obj*>(kGarden + "GardenPlotSaveManager", "_gardenPlots") = game.List(plots);
        game.Field<Obj*>(manager, "_structureHealth") = Collection(CollectionClass("FakeDictionary", "_entries", "_count"), damaged);
    }
    Obj* Trap(float x, bool forAnimals = false) {
        const std::string cls = kTraps + (forAnimals ? "SmallAnimalCatcherTrap" : "BaseTrapController");
        Obj* go = game.NewGameObject("Trap", {cls, "BoltEntity"});
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", Vec3{x, 0, 0});
        traps.push_back(game.Component(go, cls));
        Update();
        return traps.back();
    }
    Obj* Plot(float x) {
        Obj* go = game.NewGameObject("Plot", {kGarden + "GardenPlot"});
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", Vec3{x, 0, 0});
        plots.push_back(game.Component(go, kGarden + "GardenPlot"));
        game.Field<Obj*>(plots.back(), "_regrowingPickups") = game.List(std::vector<Obj*>{});
        Update();
        return plots.back();
    }
    void Ripen(Obj* plot) {
        game.Field<bool>(plot, "_plotIsOccupied") = true;
        game.Field<Obj*>(plot, "_grownPlant") = game.Component(game.NewGameObject("Plant"), "UnityEngine.Transform");
    }
    Obj* Wall(float x) {
        Obj* go = game.NewGameObject("Wall", {"Construction.Structure"});
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", Vec3{x, 0, 0});
        return game.Component(go, "Construction.Structure");
    }
    void Damage(Obj* wall, float health) {
        std::erase_if(damaged, [&](const auto& e) { return e[1] == wall; });
        Obj* info = game.New("Construction.StructureInfo");
        game.Field<float>(info, "<Health>k__BackingField") = health;
        game.Field<float>(info, "<MaxHealth>k__BackingField") = 100;
        damaged.push_back({reinterpret_cast<Obj*>(1), wall, info});
        Update();
    }
    void Seconds(float s) { game.Ticks(static_cast<int>(s * 10), 0.1f); }
    void GoTo(float x) {
        game.frame.playerPos = {x, 0, 0};
        Seconds(5);
    }
};

}  // namespace

TEST(HomeNews_OneLineForEverything) {
    Home h;
    Obj* spring = h.Trap(3);
    Obj* small = h.Trap(6, true);
    Obj* plot = h.Plot(9);
    Obj* wall = h.Wall(12);
    Obj* other = h.Wall(14);
    h.GoTo(0);
    CHECK(h.told.empty());
    h.GoTo(300);
    h.goneOff[spring] = h.goneOff[small] = true;
    h.game.Field<Obj*>(small, "_capturedAnimalProfile") = h.game.New(kTraps + "TrappedAnimalProfile");
    h.Ripen(plot);
    h.Damage(wall, 40);
    h.Damage(other, 90);
    h.Seconds(5);
    CHECK(h.told.empty());  // not before they are back
    h.GoTo(0);
    REQUIRE(h.told.size() == 1);
    CHECK_EQ(h.told[0], "At home: an animal is in a trap, a trap has gone off, a plant is ripe, 2 pieces of buildings are damaged");
    h.Seconds(30);
    h.GoTo(300);
    h.GoTo(0);
    CHECK_EQ(h.told.size(), 1u);  // old news
    h.GoTo(300);
    h.Damage(wall, 10);
    h.GoTo(0);
    REQUIRE(h.told.size() == 2);
    CHECK_EQ(h.told[1], "At home: a piece of a building is damaged");
}

TEST(HomeNews_NotWhatThePlayerSaw) {
    Home h;
    Obj* trap = h.Trap(3);
    Obj* wall = h.Wall(5);
    h.GoTo(0);
    h.goneOff[trap] = true;
    h.Damage(wall, 50);
    h.Seconds(5);
    h.GoTo(300);
    h.GoTo(0);
    CHECK(h.told.empty());
}

TEST(HomeNews_NotWhatTheSaveHad) {
    Home h;
    Obj* trap = h.Trap(3);
    h.goneOff[trap] = true;
    h.Ripen(h.Plot(4));
    h.Damage(h.Wall(5), 50);
    h.GoTo(300);
    h.GoTo(0);
    CHECK(h.told.empty());
}

TEST(HomeNews_APickedBushIsNotRipeUntilItHasGrownAgain) {
    Home h;
    Obj* plot = h.Plot(4);
    h.Ripen(plot);
    h.game.Field<Obj*>(plot, "_regrowingPickups") = h.game.List(std::vector<Obj*>{plot});
    h.GoTo(0);
    h.GoTo(300);
    h.GoTo(0);
    CHECK(h.told.empty());
    h.GoTo(300);
    h.game.Field<Obj*>(plot, "_regrowingPickups") = h.game.List(std::vector<Obj*>{});
    h.GoTo(0);
    REQUIRE(h.told.size() == 1);
    CHECK_EQ(h.told[0], "At home: a plant is ripe");
}

TEST(HomeNews_TrapsThatAreGoneAndNoListsAtAll) {
    Home h;
    Obj* trap = h.Trap(3);
    h.GoTo(0);
    h.GoTo(300);
    h.goneOff[trap] = true;
    h.game.Kill(trap);
    h.GoTo(0);
    CHECK(h.told.empty());
    h.game.StaticField<Obj*>(kTraps + "TrapSaveManager", "_trapStructures") = nullptr;
    h.game.StaticField<Obj*>(kGarden + "GardenPlotSaveManager", "_gardenPlots") = nullptr;
    h.game.StaticField<Obj*>(kManager, "_instance") = nullptr;
    h.GoTo(300);
    h.GoTo(0);
    CHECK(h.told.empty());
    CHECK(sc::runner::StatusOf(*h.feature).state == sc::runner::State::kRunning);
}
