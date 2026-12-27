#include "fake_game.h"
#include "feature.h"
#include "options.h"
#include "runner.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

constexpr const char* kCamera = "Sons.Inventory.InventoryCameraController";

struct Mat {
    FakeGame game;
    Obj* camera = nullptr;
    Feature* feature = nullptr;
    Mat() {
        game.EnterWorld();
        feature = &game.Only("inventory_camera");
        camera = game.Component(game.NewGameObject("InventoryCamera", {kCamera}), kCamera);
        Pan() = 1.5f;
        Tilt() = 1.0f;
        game.frame.inInventory = true;
        game.StaticField<Obj*>("TheForest.Utils.LocalPlayer", "<Inventory>k__BackingField") =
            game.New("TheForest.Items.Inventory.PlayerInventory");
        game.On("TheForest.Items.Inventory.PlayerInventory::get_CameraController",
                [this](Call& c) { c.Return(camera); });
    }
    float& Pan() { return game.Field<float>(camera, "_panSmoothTime"); }
    float& Tilt() { return game.Field<float>(camera, "_tiltSmoothTime"); }
    void SetSpeed(const char* value) {
        for (OptionBase* o : feature->Options())
            if (std::string(o->Key()) == "speed") o->Set(value);
    }
};

}  // namespace

TEST(InventoryCamera_IsTwiceAsQuickAndFollowsTheOption) {
    Mat m;
    m.game.frame.inInventory = false;
    m.game.Ticks(5);
    CHECK_EQ(m.Pan(), 1.5f);  // nothing is touched before the inventory opens
    m.game.frame.inInventory = true;
    m.game.Ticks(5);
    CHECK_EQ(m.Pan(), 0.75f);
    CHECK_EQ(m.Tilt(), 0.5f);
    m.SetSpeed("3");
    m.game.Ticks(1);
    CHECK_EQ(m.Pan(), 0.5f);
    m.SetSpeed("1");
    m.game.Ticks(1);
    CHECK_EQ(m.Pan(), 1.5f);
    m.SetSpeed("2");
}

TEST(InventoryCamera_LeavesNothingBehind) {
    Mat m;
    for (int i = 0; i < 10; ++i) {
        m.game.Ticks(2);
        CHECK_EQ(m.Pan(), 0.75f);
        m.feature->Reset();
        CHECK_EQ(m.Pan(), 1.5f);
        CHECK_EQ(m.Tilt(), 1.0f);
    }
    // What somebody else wrote stays, and is the new base.
    m.game.Ticks(1);
    m.Pan() = 1.0f;
    m.game.Ticks(1);
    CHECK_EQ(m.Pan(), 0.5f);
    m.feature->Reset();
    CHECK_EQ(m.Pan(), 1.0f);
}

TEST(InventoryCamera_SurvivesANewOrMissingCamera) {
    Mat m;
    m.game.Ticks(1);
    m.game.Kill(m.camera);
    m.game.Ticks(3);
    m.feature->Reset();  // with a dead one
    m.game.Ticks(3);
    CHECK_EQ(m.game.Calls("UnityEngine.Object::FindAnyObjectByType"), 0);  // costs 40 ms in a world
    m.game.frame.inInventory = false;
    m.game.Ticks(1);
    m.game.frame.inInventory = true;
    m.camera = m.game.Component(m.game.NewGameObject("InventoryCamera", {kCamera}), kCamera);
    m.Pan() = 1.5f;
    m.Tilt() = 1.0f;
    m.game.Ticks(2);
    CHECK_EQ(m.Pan(), 0.75f);
}
