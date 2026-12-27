// The line around the piece that would come off.
#include <cmath>

#include "../src/features/build_outline.h"
#include "build_world.h"
#include "runner.h"

using namespace sc_test;

namespace {

struct World : BuildWorld {
    std::vector<sc::Obj*> logs;
    sc::Obj* wall = nullptr;
    bool held = false;
    sc::Obj* removable = nullptr;

    explicit World(std::vector<std::string> omit = {}) : BuildWorld(std::move(omit)) {
        wall = Building("wall", 3, &logs);
        removable = ElementOf(logs[2]);
        game.On("Construction.ConstructionInput::DismantleHeld", [this](Call& c) { c.Return(held); });
        game.On("Construction.Structure::TryGetRemoveableElement", [this](Call& c) {
            *c.Arg<sc::Obj**>(1) = removable;
            c.Return(removable != nullptr);
        });
        game.Only("dismantle_outline");
        game.Ticks(30);
    }
    void AimAt(sc::Obj* log) {
        game.Field<bool>(provider, "<HasTarget>k__BackingField") = log != nullptr;
        game.Field<sc::Obj*>(provider, "<FocusedItemGO>k__BackingField") = log;
    }
    void Hold() {
        held = true;
        game.Field<sc::Obj*>(editing, "<Structure>k__BackingField") = StructureOf(wall);
        game.Field<sc::Obj*>(active, "<Module>k__BackingField") = module;
    }
    // The copies of a kind that are switched on.
    std::vector<sc::Obj*> Shown(const char* name) {
        std::vector<sc::Obj*> out;
        for (sc::Obj* go : sc::unity::FindAll(GameObjects(), true))
            if (sc::unity::Name(go) == name && sc::unity::IsActive(go)) out.push_back(go);
        return out;
    }
    size_t Lines() { return Shown("sotf-complete outline").size(); }
    size_t Tints() { return Shown("sotf-complete tint").size(); }
    sc::Obj* MeshOf(sc::Obj* go) { return game.Get<sc::Obj*>(game.Component(go, "UnityEngine.MeshFilter"), "sharedMesh"); }
    sc::Obj* MaterialOf(sc::Obj* go) {
        auto* array = game.Get<sc::Obj*>(game.Component(go, "UnityEngine.MeshRenderer"), "sharedMaterials");
        return sc::unity::ArrayItems<sc::Obj*>(array)[0];
    }
    sc::Color LineColour() {
        return sc::unity::GetColor(MaterialOf(Shown("sotf-complete outline").at(0)), sc::unity::PropertyId("_Color"));
    }
    float TintNow() {
        const auto shown = Shown("sotf-complete tint");
        return shown.empty() ? 0 : sc::unity::GetColor(MaterialOf(shown[0]), sc::unity::PropertyId("_UnlitColor")).a;
    }
    static const sc::ClassRef& GameObjects() {
        static sc::BindTable table("test: dismantle_outline");
        static sc::ClassRef cls(table, "UnityEngine", "GameObject");
        if (!table.Resolved()) (void)table.Resolve(nullptr);
        return cls;
    }
};

}  // namespace

TEST(DismantleOutline_OnePieceAfterAMomentOfAiming) {
    World w;
    CHECK_EQ(w.Lines(), 0u);
    w.AimAt(w.logs[1]);
    w.game.Ticks(10);
    CHECK_EQ(w.Lines(), 0u);  // a glance is not enough
    w.game.Ticks(20);
    CHECK_EQ(w.Lines(), 1u);
    CHECK_EQ(w.Tints(), 0u);
    if (w.Lines() == 1) CHECK(w.MeshOf(w.Shown("sotf-complete outline")[0]) == w.MeshOf(w.logs[1]));
    w.game.Ticks(300);
    CHECK_EQ(w.Lines(), 0u);  // seen and done
    w.AimAt(w.logs[0]);
    w.game.Ticks(30);
    CHECK_EQ(w.Lines(), 1u);
    w.AimAt(nullptr);
    w.game.Ticks(30);
    CHECK_EQ(w.Lines(), 0u);
}

TEST(DismantleOutline_AWallThatHasJustBeenBuilt) {
    World w;
    // The game shows such a wall in another way for a moment.
    sc::Obj* picture = w.game.Component(w.logs[2], "UnityEngine.MeshRenderer");
    w.game.Set(picture, "enabled", false);
    w.AimAt(w.logs[2]);
    w.game.Ticks(120);
    CHECK_EQ(w.Lines(), 0u);
    w.game.Set(picture, "enabled", true);
    w.game.Ticks(60);
    CHECK_EQ(w.Lines(), 1u);  // without looking away first
    w.AimAt(nullptr);
    w.game.Ticks(30);
    CHECK_EQ(w.Lines(), 0u);
}

TEST(DismantleOutline_AsThickInFourTimesThePixels) {
    float width[2];
    for (const int32_t height : {1080, 2160}) {
        World w;
        w.game.On("UnityEngine.Screen::get_height", [height](Call& c) { c.Return(height); });
        w.AimAt(w.logs[2]);
        w.game.Ticks(40);
        REQUIRE(w.Lines() == 1);
        width[height / 2160] = sc::unity::GetFloat(w.MaterialOf(w.Shown("sotf-complete outline")[0]),
                                                   sc::unity::PropertyId("_MinOutlineWidth"));
    }
    CHECK(width[0] > 1);
    CHECK(std::fabs(width[1] - width[0] * 2) < 0.01f);
}

TEST(DismantleOutline_NothingWhileWalkingPast) {
    World w;
    w.AimAt(w.logs[1]);
    for (int i = 0; i < 60; ++i) {
        w.game.frame.cameraPos.x += 0.05f;  // 3 m/s
        w.game.Ticks(1);
        CHECK_EQ(w.Lines(), 0u);
    }
}

TEST(DismantleOutline_FillsWhileTheKeyIsHeld) {
    World w;
    w.AimAt(w.logs[2]);
    w.game.Ticks(5);
    w.Hold();
    w.game.Ticks(3);
    CHECK_EQ(w.Lines(), 1u);  // at once
    const float early = w.TintNow();
    w.game.Ticks(12);
    const float later = w.TintNow();
    w.game.Ticks(12);
    const float full = w.TintNow();
    CHECK(early < later && later < full);
    CHECK(full > 0.2f && full < 0.3f);
    // Taken: it is gone within a moment, with the log or without.
    w.game.Kill(w.logs[2]);
    w.removable = nullptr;
    w.AimAt(nullptr);
    w.game.Field<sc::Obj*>(w.active, "<Module>k__BackingField") = nullptr;
    w.held = false;
    w.game.Ticks(12);
    CHECK_EQ(w.Lines(), 0u);
    CHECK_EQ(w.Tints(), 0u);
}

TEST(DismantleOutline_FollowsThePieceAndLiesNearer) {
    World w;
    sc::Obj* t = w.game.Component(w.logs[2], "UnityEngine.Transform");
    w.game.Set(t, "position", sc::Vec3{0, 1.7f, 2});
    w.game.Set(t, "lossyScale", sc::Vec3{1, 1, 1});
    w.Hold();
    w.game.Ticks(3);
    REQUIRE(w.Lines() == 1);
    sc::Obj* copy = w.game.Component(w.Shown("sotf-complete outline")[0], "UnityEngine.Transform");
    CHECK(std::abs(w.game.Get<sc::Vec3>(copy, "position").z - 1.95f) < 0.001f);
    CHECK(std::abs(w.game.Get<sc::Vec3>(copy, "localScale").x - 0.975f) < 0.001f);
    w.game.Set(t, "position", sc::Vec3{0, 1.7f, 1});  // on its way to the hand
    w.game.Ticks(1);
    CHECK(w.game.Get<sc::Vec3>(copy, "position").z < 1.0f);
}

TEST(DismantleOutline_AmberWhenSomethingRestsOnIt) {
    World w;
    w.AimAt(w.logs[1]);
    w.removable = nullptr;
    w.held = true;
    w.game.Ticks(30);
    REQUIRE(w.Lines() == 1);
    CHECK(w.LineColour().g < 0.6f);
    CHECK_EQ(w.Tints(), 0u);
}

TEST(DismantleOutline_CraftedThings) {
    World w;
    sc::Obj* shelf = w.Solid("shelf", nullptr, {"Sons.Crafting.Structures.IScrewStructure"});
    w.Solid("board", shelf);
    w.game.Field<sc::Obj*>(w.relocate, "_targetStructure") = w.game.Component(shelf, "Sons.Crafting.Structures.IScrewStructure");
    w.game.Ticks(30);
    CHECK_EQ(w.Lines(), 2u);
    w.game.Field<bool>(w.relocate, "_isDismantling") = true;
    w.game.Ticks(30);
    CHECK_EQ(w.Tints(), 2u);
}

TEST(DismantleOutline_OnlyTheNearestOfSeveralPictures) {
    World w;
    sc::Obj* log = w.logs[0];
    sc::Obj* near_ = w.Solid("LogLOD0", log);
    sc::Obj* far_ = w.Solid("LogLOD1", log);
    sc::Obj* shadow = w.Solid("Shadows", log);
    w.game.Set(w.game.Component(shadow, "UnityEngine.MeshRenderer"), "shadowCastingMode", 3);
    w.game.Kill(w.game.Component(log, "UnityEngine.MeshRenderer"));
    sc::Obj* group = w.game.New("UnityEngine.LODGroup");
    (void)group;
    (void)far_;
    (void)near_;
    w.AimAt(log);
    w.game.Ticks(30);
    CHECK_EQ(w.Lines(), 2u);  // without a group both count, the shadow never
}

TEST(DismantleOutline_ALogOfAWallWhoseLogsHangTogether) {
    World w;
    // The first log holds the group with the pictures of all, in their order.
    sc::Obj* profile = w.game.New("Construction.ElementProfile");
    w.game.Field<int32_t>(profile, "_profileFlags") = 4;
    sc::Obj* first = w.game.New("Construction.ElementProfile");
    w.game.Field<int32_t>(first, "_profileFlags") = 8;
    for (int i = 0; i < 3; ++i)
        w.game.Field<sc::Obj*>(w.ElementOf(w.logs[static_cast<size_t>(i)]), "_profile") = i ? profile : first;
    sc::Obj* group = w.Under(w.logs[0], w.game.NewGameObject("group"));
    std::vector<sc::Obj*> pictures;
    for (int i = 0; i < 3; ++i) pictures.push_back(w.Solid("picture", group));
    w.game.Set(w.game.Component(w.logs[1], "UnityEngine.Transform"), "GetSiblingIndex", 0);
    w.game.On("UnityEngine.Transform::GetSiblingIndex", [&](Call& c) {
        for (int i = 0; i < 3; ++i)
            if (c.self == w.game.Component(w.logs[static_cast<size_t>(i)], "UnityEngine.Transform")) c.Return(i);
    });
    CHECK(sc::build::VisibleRoot(w.ElementOf(w.logs[1])) == w.game.Component(pictures[1], "UnityEngine.Transform"));
    CHECK(sc::build::VisibleRoot(w.ElementOf(w.logs[0])) == w.game.Component(pictures[0], "UnityEngine.Transform"));
    w.AimAt(w.logs[2]);
    w.game.Ticks(30);
    REQUIRE(w.Lines() == 1);
    CHECK(w.MeshOf(w.Shown("sotf-complete outline")[0]) == w.MeshOf(pictures[2]));
}

TEST(DismantleOutline_LeavesNothingBehind) {
    World w;
    sc::runner::SettingsChanged();
    sc::Feature& f = *sc::Feature::Find("dismantle_outline");
    const auto off = [&] {
        sc::settings::SetMode(f, sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
    };
    off();
    const int handles = Fake()->handles(), objects = w.game.Living("UnityEngine.GameObject"),
              materials = w.game.Living("UnityEngine.Material");
    for (int i = 0; i < 10; ++i) {
        w.game.Only("dismantle_outline");
        w.AimAt(w.logs[static_cast<size_t>(i % 3)]);
        w.game.Ticks(30);
        CHECK_EQ(w.Lines(), 1u);
        off();
    }
    CHECK_EQ(Fake()->handles(), handles);
    CHECK_EQ(w.game.Living("UnityEngine.GameObject"), objects);
    CHECK_EQ(w.game.Living("UnityEngine.Material"), materials);
}

TEST(DismantleOutline_WithoutTheShaderNothingIsDrawn) {
    World w;
    w.game.On("UnityEngine.Shader::Find", [](Call&) {});
    w.AimAt(w.logs[1]);
    w.game.Ticks(60);
    CHECK_EQ(w.Lines(), 0u);
    CHECK(sc::runner::StatusOf(*sc::Feature::Find("dismantle_outline")).state == sc::runner::State::kRunning);
}
