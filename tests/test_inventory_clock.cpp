// inventory_clock: the day and the time, only while the inventory is open.
#include "handy_hands.h"

using namespace sc_test;

namespace {

SC_BINDINGS("test: inventory_clock");
SC_CLASS(TmpUgui, "TMPro", "TextMeshProUGUI");

struct Bag : HandyPlayer {
    Obj *hud = nullptr, *pattern = nullptr;
    int32_t day = 12;

    explicit Bag(std::vector<std::string> omit = {}, bool withText = true) : HandyPlayer(std::move(omit)) {
        REQUIRE(sc_bindings.Resolve(nullptr));
        game.SetParent("TMPro.TextMeshProUGUI", "TMPro.TMP_Text");
        hud = game.NewGameObject("PlayerUI", {"HudGui", "UnityEngine.Canvas"});
        Obj* recipes = game.NewGameObject("recipes");
        Hang(recipes, hud);
        if (withText) {
            Obj* text = game.NewGameObject("title", {"TMPro.TextMeshProUGUI"});
            Hang(text, recipes);
            pattern = game.Component(text, "TMPro.TextMeshProUGUI");
        }
        game.Field<Obj*>(game.Component(hud, "HudGui"), "_availableRecipesView") = game.Component(recipes, "UnityEngine.Transform");
        game.StaticField<Obj*>("HudGui", "_instance") = game.Component(hud, "HudGui");
        game.On("Sons.Gameplay.GPS.GPSTrackerSystem::GetDaysSurvived", [this](Call& c) { c.Return(day); });
        game.frame.hour = 18.67f;
        feature = &game.Only("inventory_clock");
        game.Ticks(3);
    }
    void Hang(Obj* go, Obj* parent) {
        game.Set(game.Component(go, "UnityEngine.Transform"), "parent", game.Component(parent, "UnityEngine.Transform"));
    }
    void Open(bool open) {
        game.frame.inInventory = open;
        game.Ticks(30);
    }
    // The clock's own labels, and what they say while they can be seen.
    std::vector<Obj*> Labels() {
        std::vector<Obj*> all;
        for (Obj* label : sc::unity::SlowFindAll(TmpUgui, true))
            if (label != pattern) all.push_back(label);
        return all;
    }
    std::string Says() {
        const auto labels = Labels();
        if (labels.empty() || game.Get<sc::Color>(labels.back(), "color").a <= 0) return "";
        return sc::Il2CppApi::Get().StringText(game.Get<Obj*>(labels.back(), "text"));
    }
};

}  // namespace

TEST(InventoryClock_OnlyWhileItIsOpen) {
    Bag b;
    CHECK(b.Labels().empty());
    b.Open(true);
    CHECK_EQ(b.Labels().size(), 2u);  // the words and their shadow
    CHECK_EQ(b.Says(), "Day 12, 18:40");
    b.day = 13;
    b.game.frame.hour = 0.05f;
    b.game.Ticks(1);
    CHECK_EQ(b.Says(), "Day 13, 00:03");
    b.Open(false);
    CHECK_EQ(b.Says(), "");
    b.Open(true);
    CHECK_EQ(b.Labels().size(), 2u);
}

TEST(InventoryClock_TheDayAlone) {
    Bag b;
    for (sc::OptionBase* o : b.feature->Options()) CHECK(o->Set("off"));
    b.Open(true);
    CHECK_EQ(b.Says(), "Day 12");
}

TEST(InventoryClock_OffLeavesNothing) {
    Bag b;
    const int before = b.game.Living("UnityEngine.GameObject");
    for (int i = 0; i < 3; ++i) {
        b.Open(true);
        CHECK(!b.Says().empty());
        b.Switch(false);
        CHECK(b.game.Living("UnityEngine.GameObject") <= before + 2 * (i + 1));  // children go with their parent in the game
        CHECK(!b.Says().size() || b.Labels().size() >= 2);
        b.Open(false);
        b.Switch(true);
    }
}

TEST(InventoryClock_WithoutATextToCopy) {
    Bag b({}, false);
    b.Open(true);
    CHECK(b.Labels().empty());
    CHECK(b.State() == sc::runner::State::kRunning);
}

TEST(InventoryClock_TheObjectsMayDie) {
    Bag b;
    b.Open(true);
    for (Obj* label : b.Labels()) b.game.Kill(label);
    b.game.Ticks(200);
    CHECK_EQ(b.Labels().size(), 2u);  // made again
    b.game.Kill(b.game.Component(b.hud, "HudGui"));
    b.game.Kill(b.hud);
    for (Obj* label : b.Labels()) b.game.Kill(label);
    b.game.Ticks(200);
    b.Switch(false);
    CHECK(b.State() == sc::runner::State::kOff);
}

TEST(InventoryClock_AGameWithoutTheName) {
    Bag b({"Sons.Gameplay.GPS.GPSTrackerSystem::GetDaysSurvived"});
    CHECK(b.State() == sc::runner::State::kUnavailable);
}
