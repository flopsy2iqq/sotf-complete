// Which refusals become a yes, and which stay.
#include "../src/features/build_checks.h"
#include "build_world.h"
#include "runner.h"

using namespace sc_test;
using sc::build::InTheWay;

namespace {

SC_BINDINGS("test: build_help");
SC_CLASS(Place, "TheForest.Player.Actions", "PlayerStructurePlaceAction.SinglePlaceOperation");
SC_METHOD(SpaceIsValid, Place,
          "System.Boolean CheckIfPlacementSpaceIsValid(Sons.Crafting.Structures.StructureCraftingNode, System.Single)",
          bool(sc::Obj*, sc::Obj*, float));
SC_METHOD(MayIgnore, Place,
          "System.Boolean <CheckIfPlacementSpaceIsValid>g__TryPassOverlappingCollidersFilter|75_0(UnityEngine.Collider, "
          "System.Boolean, System.Collections.Generic.IReadOnlyList<System.Int32>)",
          bool(sc::Obj*, sc::Obj*, bool, sc::Obj*));
SC_CLASS(OnGround, "Construction", "PlaceOnGroundModule");
SC_METHOD(SceneryOverlaps, OnGround,
          "static System.Boolean <CheckForInvalidPlacement>g__CheckForSceneryOverlaps|23_0(UnityEngine.Vector3, "
          "UnityEngine.Quaternion, UnityEngine.Vector3)",
          bool(sc::Vec3, sc::Quat, sc::Vec3));
SC_METHOD(TooClose, OnGround,
          "System.Boolean <CheckForInvalidPlacement>g__CheckForStructureProximity|23_1(Construction.TargetInfo, "
          "UnityEngine.Vector3, UnityEngine.Quaternion, UnityEngine.Vector3)",
          bool(sc::Obj*, sc::Obj*, sc::Vec3, sc::Quat, sc::Vec3));

const std::string kPlace = "TheForest.Player.Actions.PlayerStructurePlaceAction.SinglePlaceOperation";
const std::string kGround = "Construction.PlaceOnGroundModule";

struct World : BuildWorld {
    sc::Obj *operation, *node, *root, *recipe, *floor;
    // The game: free from this x on, for boxes slimmer than this.
    float freeFrom = 0, slim = 0;
    std::vector<sc::Obj*> around;  // what an overlap finds
    float ground = 0;              // the height of the ground beyond x = 0.05
    bool anchors = true;

    explicit World(std::vector<std::string> omit = {}) : BuildWorld(std::move(omit)) {
        REQUIRE(sc_bindings.Resolve(nullptr));
        operation = game.New(kPlace);
        node = game.New("Sons.Crafting.Structures.StructureCraftingNode");
        recipe = game.New("Sons.Crafting.Structures.StructureRecipe");
        root = game.Component(game.NewGameObject("root"), "UnityEngine.Transform");
        floor = Solid("floor", nullptr);
        game.Field<sc::Obj*>(operation, "_placementTargetRoot") = root;
        game.Field<sc::Obj*>(operation, "_recipe") = recipe;
        game.Field<sc::Obj*>(node, "<GroundPresenceProvider>k__BackingField") =
            game.New("Sons.Crafting.Structures.GroundOffsetProvider");
        game.On("Sons.Crafting.Structures.GroundOffsetProvider::CheckGroundAtAnchors",
                [this](Call& c) { c.Return(anchors); });
        game.On(kPlace + "::CheckIfPlacementSpaceIsValid", [this](Call& c) {
            const bool room = sc::unity::Position(root).x >= freeFrom - 0.001f;
            const bool slimmer = game.Field<float>(operation, "_placementBoundsThreshold") >= slim;
            c.Return(room && slimmer);
        });
        game.On("UnityEngine.Physics::OverlapBoxNonAlloc", [this](Call& c) {
            auto* out = reinterpret_cast<sc::Obj**>(sc::Il2CppApi::Get().ArrayData(c.Arg<sc::Obj*>(2)));
            const auto mask = static_cast<uint32_t>(c.Arg<int32_t>(4));
            int32_t n = 0;
            for (sc::Obj* go : around)
                if (mask >> sc::unity::Layer(go) & 1) out[n++] = game.Component(go, "UnityEngine.Collider");
            c.Return(n);
        });
        game.ray = [this](sc::Vec3 from, sc::Vec3 way, float, sc::RaycastHit* hit) {
            if (way.y > -0.9f) return false;
            hit->point = {from.x, from.x > 0.05f ? ground : 0, from.z};
            hit->normal = {0, 1, 0};
            hit->collider = sc::unity::InstanceId(game.Component(floor, "UnityEngine.Collider"));
            return true;
        };
        game.Only("build_help");
        game.Ticks(1);
    }
    sc::Obj* Thing(const char* name, const char* layer, float size, std::vector<std::string> also = {}) {
        sc::Obj* go = Solid(name, nullptr, std::move(also), layer);
        game.Set(game.Component(go, "UnityEngine.Collider"), "bounds",
                 sc::Bounds{{0, 0, 0}, {size / 2, size / 4, size / 4}});
        return go;
    }
    void Loose(sc::Obj* go, bool kinematic = false) {
        sc::Obj* body = game.New("UnityEngine.Rigidbody");
        game.Set(body, "isKinematic", kinematic);
        game.Set(game.Component(go, "UnityEngine.Collider"), "attachedRigidbody", body);
    }
    // A frame of the game: the preview is where one aims, and the space is checked.
    bool Fits() {
        game.Ticks(1);
        sc::unity::SetPose(root, {}, sc::kIdentity);
        return SpaceIsValid(operation, node, 0);
    }
    bool FitsWithin(int frames) {
        for (int i = 0; i < frames; ++i)
            if (Fits()) return true;
        return false;
    }
    bool Ignored(sc::Obj* go, sc::Obj* tags = nullptr) {
        return MayIgnore(operation, game.Component(go, "UnityEngine.Collider"), false, tags);
    }
    bool Blocked() { return SceneryOverlaps({0, 0, 0}, sc::kIdentity, {1, 1, 1}); }
};

}  // namespace

TEST(BuildHelp_WhatFitsStaysWhereItIs) {
    World w;
    CHECK(w.Fits());
    CHECK(sc::unity::Position(w.root).x == 0);
    CHECK_EQ(w.game.Calls(kPlace + "::CheckIfPlacementSpaceIsValid"), 1);
}

TEST(BuildHelp_ATouchIsNoClash) {
    World w;
    w.slim = 0.08f;
    CHECK(w.Fits());
    CHECK(sc::unity::Position(w.root).x == 0);
    CHECK_EQ(w.game.Field<float>(w.operation, "_placementBoundsThreshold"), 0.0f);
}

TEST(BuildHelp_MovesAsideAndStaysThere) {
    World w;
    w.freeFrom = 0.12f;
    CHECK(w.FitsWithin(6));
    CHECK(std::abs(sc::unity::Position(w.root).x - 0.12f) < 0.001f);
    for (int i = 0; i < 20; ++i) CHECK(w.Fits());  // no flicker
    CHECK(std::abs(sc::build::ShiftedBy() - 0.12f) < 0.001f);
    w.freeFrom = 0;  // room again: back to where one aims
    CHECK(w.Fits());
    CHECK(sc::unity::Position(w.root).x == 0);
}

TEST(BuildHelp_NotTooFarAndNotForEver) {
    World w;
    w.freeFrom = 0.4f;
    CHECK(!w.FitsWithin(10));
    CHECK(sc::unity::Position(w.root).x == 0);
    w.game.ForgetCalls();
    CHECK(!w.Fits());
    CHECK_EQ(w.game.Calls(kPlace + "::CheckIfPlacementSpaceIsValid"), 2);  // every place had its try
}

TEST(BuildHelp_NotOffAnEdgeOrOnAnotherFloor) {
    World w;
    w.freeFrom = 0.12f;
    w.ground = -0.3f;
    CHECK(!w.FitsWithin(10));
    w.ground = 0;
    w.anchors = false;  // no ground under a corner there
    sc::unity::SetPose(w.root, {}, sc::kIdentity);
    CHECK(!w.FitsWithin(10));
}

TEST(BuildHelp_WhatHangsOrRidesIsNotMoved) {
    World w;
    w.freeFrom = 0.12f;
    w.game.Field<int32_t>(w.recipe, "_anchor") = 2;
    CHECK(!w.FitsWithin(10));
    w.game.Field<int32_t>(w.recipe, "_anchor") = 0;
    w.game.Field<sc::Obj*>(w.operation, "<TargetTree>k__BackingField") = w.root;
    CHECK(!w.FitsWithin(10));
}

TEST(BuildHelp_TriflesDoNotCount) {
    World w;
    CHECK(w.Ignored(w.Thing("stone", "Default", 0.3f)));
    CHECK(w.Ignored(w.Thing("bush", "Default", 2, {"Sons.Gameplay.BurnableFoliage"})));
    sc::Obj* log = w.Thing("log", "Prop", 2.5f, {"Sons.Gameplay.PickUp"});
    w.Loose(log);
    CHECK(w.Ignored(log));
    sc::Obj* can = w.Thing("can", "Default", 0.5f);
    CHECK(!w.Ignored(can));
    w.Loose(can);
    CHECK(w.Ignored(can));
}

TEST(BuildHelp_WhatIsRealStillCounts) {
    World w;
    CHECK(!w.Ignored(w.Thing("rock", "Default", 1.5f)));
    CHECK(!w.Ignored(w.Thing("sapling", "TreeWS", 0.2f)));
    CHECK(!w.Ignored(w.Thing("zone", "Blocker", 0.2f)));
    CHECK(!w.Ignored(w.Thing("earth", "Terrain", 0.2f)));
    CHECK(!w.Ignored(w.Thing("pond", "Water", 0.2f)));
    CHECK(!w.Ignored(w.Thing("post", "Prop", 0.2f, {BuildWorld::kStructure})));
    CHECK(!w.Ignored(w.Thing("shelf", "Prop", 0.2f, {"Sons.Crafting.Structures.IScrewStructure"})));
    CHECK(!w.Ignored(w.Thing("plan", "Prop", 0.2f, {"Sons.Crafting.Structures.StructureCraftingNode"})));
    sc::Obj* cart = w.Thing("cart", "Default", 2);
    w.Loose(cart);
    CHECK(!w.Ignored(cart));
    // A recipe that names what it may not touch.
    CHECK(!w.Ignored(w.Thing("named", "Default", 0.2f, {"Endnight.Physics.GameObjectTag"}), w.recipe));
}

TEST(BuildHelp_LogsOnTheGround) {
    World w;
    bool game = true;
    w.game.On(kGround + "::<CheckForInvalidPlacement>g__CheckForSceneryOverlaps|23_0", [&](Call& c) { c.Return(game); });
    w.around = {w.Thing("stone", "Default", 0.3f)};
    CHECK(!w.Blocked());
    w.around.push_back(w.Thing("rock", "BasicCollider", 2));
    CHECK(w.Blocked());
    w.around = {w.Thing("zone", "Blocker", 0.1f)};
    CHECK(w.Blocked());
    game = false;
    CHECK(!w.Blocked());
}

TEST(BuildHelp_ALittleCloserToABuilding) {
    World w;
    float widest = 0.93f;
    w.game.On(kGround + "::<CheckForInvalidPlacement>g__CheckForStructureProximity|23_1",
              [&](Call& c) { c.Return(c.Arg<sc::Vec3>(3).x > widest); });
    sc::Obj* module = w.game.New(kGround);
    CHECK(!TooClose(module, w.target, {}, sc::kIdentity, {1, 1, 1}));
    widest = 0.8f;
    CHECK(TooClose(module, w.target, {}, sc::kIdentity, {1, 1, 1}));
}

TEST(BuildHelp_SwitchedOffItIsTheGameAlone) {
    World w;
    w.freeFrom = 0.12f;
    sc::Feature& f = *sc::Feature::Find("build_help");
    const auto off = [&] {
        sc::settings::SetMode(f, sc::Mode::kOff);
        sc::runner::SettingsChanged();
        w.game.Ticks(1);
    };
    off();
    const int handles = Fake()->handles();
    sc::Obj* stone = w.Thing("stone", "Default", 0.3f);
    for (int i = 0; i < 10; ++i) {
        w.game.Only("build_help");
        CHECK(w.FitsWithin(6));
        CHECK(w.Ignored(stone));
        off();
        CHECK(!w.FitsWithin(6));
        CHECK(!w.Ignored(stone));
        CHECK(sc::unity::Position(w.root).x == 0);
    }
    CHECK_EQ(Fake()->handles(), handles);
}

TEST(BuildHelp_AnErrorLeavesTheAnswerToTheGame) {
    World w;
    w.freeFrom = 0.12f;
    w.game.On("UnityEngine.Physics::Raycast", [&](Call&) { w.game.Throw("no physics"); });
    CHECK(!w.Fits());
    CHECK_EQ(w.game.Field<float>(w.operation, "_placementBoundsThreshold"), 0.0f);
    CHECK(sc::unity::Position(w.root).x == 0);
}

TEST(BuildHelp_WorksForAClientToo) {
    World w;  // all of it happens before the request to the host
    w.game.frame.role = sc::Role::kClient;
    w.slim = 0.08f;
    CHECK(w.Fits());
}

TEST(BuildHelp_WithoutTheCheckItIsNotAvailable) {
    FakeGame game({kPlace + "::CheckIfPlacementSpaceIsValid"});
    game.EnterWorld();
    sc::Feature& f = game.Only("build_help");
    game.Ticks(2);
    CHECK(sc::runner::StatusOf(f).state == sc::runner::State::kUnavailable);
}
