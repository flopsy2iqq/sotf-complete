// look_info: the words under the crosshair about what the player looks at.
#include "handy_hands.h"

using namespace sc_test;
using sc::Vec3;

namespace {

constexpr const char* kFire = "Construction.CookingFireNew";
constexpr const char* kSpot = "Sons.Gameplay.Cooking.CookingSurfaceHookPoint";
constexpr const char* kHook = "Sons.Gameplay.DryingRackHookPoint";
constexpr const char* kPlot = "Sons.Gameplay.Gardening.GardenPlot";
constexpr const char* kCollider = "UnityEngine.Collider";

SC_BINDINGS("test: look_info");
SC_CLASS(GameObject, "UnityEngine", "GameObject");

struct Camp : HandyPlayer {
    Obj *focus = nullptr, *hud = nullptr;
    double pace = 30;  // seconds of the game's day in a real one
    Obj *fire = nullptr, *state = nullptr;

    explicit Camp(std::vector<std::string> omit = {}) : HandyPlayer(std::move(omit)) {
        REQUIRE(sc_bindings.Resolve(nullptr));
        game.SetParent("TMPro.TextMeshProUGUI", "TMPro.TMP_Text");
        if (!Fake()->findClass("Sons.Gameplay.ItemHookPoint")) game.New("Sons.Gameplay.ItemHookPoint");
        game.SetParent(kHook, "Sons.Gameplay.ItemHookPoint");
        hud = game.NewGameObject("PlayerUI", {"HudGui", "UnityEngine.Canvas"});
        game.SetStatic("HudGui", "Instance", game.Component(hud, "HudGui"));
        game.Field<Obj*>(game.Component(hud, "HudGui"), "_generalMessageView") =
            Under(hud, game.NewGameObject("message", {"TMPro.TextMeshProUGUI"}));
        game.On("Sons.Gameplay.Grabber.Grabber::get_IsFocused", [this](Call& c) { c.Return(focus != nullptr); });
        game.On("Sons.Gameplay.Grabber.Grabber::get_FocusedCollider", [this](Call& c) { c.Return(focus); });
        game.On("Sons.Environment.TimeOfDayHolder::GetTimeOfDayDelta", [this](Call& c) { c.Return(pace * game.frame.dt); });
        game.On("Construction.CookingFireNew.FuelController::get_DrainRate", [](Call& c) { c.Return(0.05f); });

        fire = game.NewGameObject("Fire", {kFire});
        state = game.New("Construction.CookingFireNew.FireSaveData");
        game.Field<bool>(state, "<IsLit>k__BackingField") = true;
        game.Field<float>(state, "<Fuel>k__BackingField") = 300;
        game.Field<float>(state, "<FuelDrainRate>k__BackingField") = 1;
        Obj* burning = game.Component(fire, kFire);
        game.Field<Obj*>(burning, "_saveData") = state;
        game.Field<Obj*>(burning, "_fuel") = game.New("Construction.CookingFireNew.FuelController");
        feature = &game.Only("look_info");
        game.Ticks(130);  // over the first seconds, which nobody sees
    }
    Obj* Under(Obj* parent, Obj* go) {
        game.Set(game.Component(go, "UnityEngine.Transform"), "parent", game.Component(parent, "UnityEngine.Transform"));
        return go;
    }
    void LookAt(Obj* object) {
        focus = object ? game.Component(Under(object, game.NewGameObject("collider", {kCollider})), kCollider) : nullptr;
        game.Ticks(40);
    }
    std::string Says() {
        for (Obj* go : sc::unity::FindAll(GameObject, true))
            if (sc::unity::Name(go) == "sotf-complete reason" && sc::unity::IsActive(go))
                return sc::Il2CppApi::Get().StringText(game.Get<Obj*>(game.Component(go, "TMPro.TextMeshProUGUI"), "text"));
        return "";
    }
    Obj* Food(float cook, float burn) {
        Obj* go = Under(fire, game.NewGameObject("spot", {kSpot}));
        Obj* spot = game.Component(go, kSpot);
        game.Field<Obj*>(spot, "_attachedPickup") = game.New("Sons.Gameplay.PickUp");
        game.Field<float>(spot, "_cookTimeRemaining") = cook;
        game.Field<float>(spot, "_burntTimeRemaining") = burn;
        return go;
    }
    Obj* Plant(Vec3 at, float left, float whole) {
        Obj* go = game.NewGameObject("plot", {kPlot});
        game.Set(game.Component(go, "UnityEngine.Transform"), "position", at);
        Obj* plot = game.Component(go, kPlot);
        game.Field<float>(plot, "_growTimeSecondsRemaining") = left;
        game.Field<float>(plot, "_totalGrowTimeSeconds") = whole;
        game.Field<bool>(plot, "_isGrowing") = true;
        game.Field<bool>(plot, "_plotIsOccupied") = true;
        plots.push_back(plot);
        game.StaticField<Obj*>("Sons.Gameplay.Gardening.GardenPlotSaveManager", "_gardenPlots") = game.List(plots);
        return plot;
    }
    std::vector<Obj*> plots;
};

}  // namespace

TEST(LookInfo_AFireSaysHowLong) {
    Camp c;
    CHECK_EQ(c.Says(), "");
    c.LookAt(c.fire);
    // 300 of fuel, 0.05 for a second of the day, 30 of those in a real one: 200 s
    CHECK_EQ(c.Says(), "Burns for 3 min more");
    c.pace = 60;  // the days of this world pass faster
    c.game.Ticks(400);
    CHECK_EQ(c.Says(), "Burns for 2 min more");
    c.game.Field<float>(c.state, "<Fuel>k__BackingField") = 60;
    c.game.Ticks(60);
    CHECK_EQ(c.Says(), "Burns for 20 s more");
    c.LookAt(nullptr);
    CHECK_EQ(c.Says(), "");
    c.game.Field<bool>(c.state, "<IsLit>k__BackingField") = false;
    c.LookAt(c.fire);
    CHECK_EQ(c.Says(), "");
}

TEST(LookInfo_FoodOnTheFireComesFirst) {
    Camp c;
    Obj* fish = c.Food(1800, 3600);
    c.LookAt(fish);
    CHECK_EQ(c.Says(), "Done in 60 s");
    c.game.Field<float>(c.game.Component(fish, kSpot), "_cookTimeRemaining") = -0.1f;
    c.game.Ticks(60);
    CHECK_EQ(c.Says(), "Done! Burns in 2 min");
    c.game.Field<float>(c.game.Component(fish, kSpot), "_burntTimeRemaining") = 0;
    c.game.Ticks(60);
    CHECK_EQ(c.Says(), "");
}

TEST(LookInfo_AGuestIsNotToldWhatOnlyTheHostKnows) {
    Camp c;
    Obj* fish = c.Food(1800, 3600);
    c.game.frame.role = sc::Role::kClient;
    c.LookAt(fish);
    CHECK_EQ(c.Says(), "Burns for 3 min more");  // the fire under it
}

TEST(LookInfo_ADryingRackInPercent) {
    Camp c;
    Obj* go = c.game.NewGameObject("hook", {kHook});
    Obj* hook = c.game.Component(go, kHook);
    c.game.Field<Obj*>(hook, "_attachedPickup") = c.game.New("Sons.Gameplay.PickUp");
    c.game.Field<float>(hook, "_requiredCureTimeGameDays") = 2;
    c.game.Field<float>(hook, "_remainingCureTimeSeconds") = 0.6f * 2 * 86400;
    c.LookAt(go);
    CHECK_EQ(c.Says(), "Dried: 39%");
    c.game.Field<float>(hook, "_remainingCureTimeSeconds") = 0;
    c.game.Ticks(60);
    CHECK_EQ(c.Says(), "");  // it is done, and the game offers to take it
}

TEST(LookInfo_ThePlantOneLooksAt) {
    Camp c;
    // The eye is at 1.7 m and looks along z.
    c.game.frame.cameraForward = sc::Normalized(Vec3{0, -1.2f, 1.5f});
    c.Plant({0, 0.2f, 1.6f}, 250, 1000);
    c.Plant({1, 0.2f, 1.6f}, 900, 1000);
    c.game.Ticks(60);
    CHECK_EQ(c.Says(), "Grown: 74%");
    c.game.frame.season = sc::Season::kWinter;
    c.game.Field<bool>(c.plots[0], "_pauseGrowth") = true;
    c.game.Ticks(60);
    CHECK_EQ(c.Says(), "Grown: 74%, rests until spring");
    c.game.frame.cameraForward = {0, 0, 1};
    c.game.Ticks(60);
    CHECK_EQ(c.Says(), "");
}

TEST(LookInfo_QuietWhileOtherThingsGoOn) {
    Camp c;
    c.LookAt(c.fire);
    CHECK(!c.Says().empty());
    c.game.frame.constructing = true;
    c.game.Ticks(40);
    CHECK_EQ(c.Says(), "");
    c.game.frame.constructing = false;
    c.game.Ticks(40);
    CHECK(!c.Says().empty());
    c.game.frame.inInventory = true;
    c.game.Ticks(40);
    CHECK_EQ(c.Says(), "");
}

TEST(LookInfo_OffLeavesNothing) {
    Camp c;
    const int before = c.game.Living("UnityEngine.GameObject");
    c.LookAt(c.fire);  // makes a collider of the test's own
    for (int i = 0; i < 3; ++i) {
        CHECK(!c.Says().empty());
        c.Switch(false);
        CHECK_EQ(c.Says(), "");
        CHECK_EQ(c.game.Living("UnityEngine.GameObject"), before + 1);
        c.Switch(true);
        c.game.Ticks(40);
    }
}

TEST(LookInfo_TheObjectsMayDie) {
    Camp c;
    c.LookAt(c.fire);
    c.game.Kill(c.game.Component(c.fire, kFire));
    c.game.Kill(c.fire);
    c.game.Ticks(40);
    CHECK_EQ(c.Says(), "");
    c.game.Kill(c.hud);
    c.game.Kill(c.focus);
    c.game.Ticks(40);
    c.Switch(false);
    CHECK(c.State() == sc::runner::State::kOff);
}

TEST(LookInfo_AGameWithoutTheName) {
    Camp c({"Sons.Gameplay.Grabber.Grabber::get_FocusedCollider"});
    CHECK(c.State() == sc::runner::State::kUnavailable);
}

TEST(LookInfo_PlaysWithoutSearching) {
    Camp c;
    c.focus = nullptr;
    c.game.CheckPlaysWithoutSearching();
}
