// pickup_count: the end of the game's line, once for each time it writes the line.
#include "handy_hands.h"

using namespace sc_test;

namespace {

constexpr const char* kPlayer = "TheForest.Utils.LocalPlayer";
constexpr const char* kLine = "HudGui.TimedGameObject";

struct Bag : HandyPlayer {
    struct Line {
        Obj *object, *label;
    };
    std::vector<Obj*> lines;  // nullptr: a place in the dictionary that was given back
    int32_t have = 14, most = 20;

    explicit Bag(std::vector<std::string> omit = {}) : HandyPlayer(std::move(omit)) {
        game.StaticField<Obj*>(kPlayer, "<Inventory>k__BackingField") = game.New("TheForest.Items.Inventory.PlayerInventory");
        game.On("TheForest.Items.Inventory.PlayerInventory::AmountOf", [this](Call& c) { c.Return(have); });
        game.On("TheForest.Items.Inventory.PlayerInventory::GetMaxAmountOf", [this](Call& c) { c.Return(most); });
        Update();
        feature = &game.Only("pickup_count");
        game.Ticks(2);
    }
    // Dictionary<int, object> as il2cpp lays it out.
    void Update() {
        const sc::Il2CppApi& api = sc::Il2CppApi::Get();
        FakeClass* cls = Fake()->findClass("FakeLines");
        if (!cls) {
            cls = Fake()->defineClass("", "FakeLines", "System.Object", -1);
            Fake()->defineField(cls, "_entries", "Entry[]", false, 0x18, 8);
            Fake()->defineField(cls, "_count", "System.Int32", false, 0x20, 4);
        }
        Obj* array = api.NewArray(reinterpret_cast<sc::Il2CppClass*>(Fake()->findClass("UnityEngine.Object")), lines.size() * 3 + 1);
        Obj** out = static_cast<Obj**>(static_cast<void*>(api.ArrayData(array)));
        for (size_t i = 0; i < lines.size(); ++i) out[i * 3 + 2] = lines[i];
        Obj* dictionary = api.NewObject(reinterpret_cast<sc::Il2CppClass*>(cls));
        auto* raw = reinterpret_cast<uint8_t*>(dictionary);
        *reinterpret_cast<Obj**>(raw + 0x18) = array;
        *reinterpret_cast<int32_t*>(raw + 0x20) = static_cast<int32_t>(lines.size());
        game.Field<Obj*>(game.StaticField<Obj*>("HudGui", "_instance"), "_gotItemViewGOs") = dictionary;
    }
    Line Add(const char* text, int32_t item = 392) {
        Obj* line = game.New(kLine);
        Obj* label = game.New("TMPro.TextMeshProUGUI");
        game.Field<int32_t>(line, "_itemId") = item;
        game.Field<Obj*>(line, "_label") = label;
        lines.push_back(line);
        Update();
        Write({line, label}, text, 1);
        return {line, label};
    }
    // The game writes the line again: more came in.
    void Write(Line line, const char* text, int32_t added) {
        game.Set(line.label, "text", game.String(text));
        game.Field<int32_t>(line.object, "_amount") = added;
        game.Field<float>(line.object, "_endTime") += 2;
    }
    std::string Says(Line line) { return sc::Il2CppApi::Get().StringText(game.Get<Obj*>(line.label, "text")); }
};

bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

}  // namespace

TEST(PickupCount_TheLineSaysHowMany) {
    Bag b;
    const auto line = b.Add("Stick added");
    b.game.Ticks(1);
    CHECK(b.Says(line).starts_with("Stick added<"));
    CHECK(Has(b.Says(line), "14/20"));
    const std::string first = b.Says(line);
    b.game.Ticks(20);
    CHECK_EQ(b.Says(line), first);  // once
    b.have = 16;
    b.Write(line, "3 Sticks added", 3);
    b.game.Ticks(3);
    CHECK(b.Says(line).starts_with("3 Sticks added<"));
    CHECK(Has(b.Says(line), "16/20"));
    CHECK(!Has(b.Says(line), "14/20"));
    CHECK(!Has(b.Says(line), "<color"));
}

TEST(PickupCount_FullStandsOut) {
    Bag b;
    b.have = 20;
    const auto line = b.Add("Stick added");
    b.game.Ticks(1);
    CHECK(Has(b.Says(line), "20/20"));
    CHECK(Has(b.Says(line), "<color"));
}

TEST(PickupCount_NothingToSay) {
    Bag b;
    b.most = 1;  // one of a kind
    const auto axe = b.Add("Axe added", 1);
    b.game.Ticks(1);
    CHECK_EQ(b.Says(axe), "Axe added");
    b.most = 100000;  // without a limit
    const auto coin = b.Add("Coin added", 2);
    b.game.Ticks(1);
    CHECK_EQ(b.Says(coin), "Coin added");
    b.most = 20, b.have = 0;  // a creative game does not count
    const auto stick = b.Add("Stick added", 3);
    b.game.Ticks(1);
    CHECK_EQ(b.Says(stick), "Stick added");
}

TEST(PickupCount_OneLineGoesAndTheOthersStay) {
    Bag b;
    b.Add("Stick added");
    const auto rock = b.Add("Rock added", 393);
    b.game.Ticks(1);
    const std::string text = b.Says(rock);
    b.lines[0] = nullptr;
    b.Update();
    b.game.Ticks(3);
    CHECK_EQ(b.Says(rock), text);
}

TEST(PickupCount_OffTakesTheEndsAway) {
    Bag b;
    const auto line = b.Add("Stick added");
    for (int i = 0; i < 3; ++i) {
        b.game.Ticks(1);
        CHECK(Has(b.Says(line), "14/20"));
        b.Switch(false);
        CHECK_EQ(b.Says(line), "Stick added");
        b.Switch(true);
    }
}

TEST(PickupCount_TheObjectsMayDie) {
    Bag b;
    const auto line = b.Add("Stick added");
    b.game.Kill(line.label);
    b.game.Ticks(3);
    b.game.Kill(b.game.StaticField<Obj*>("HudGui", "_instance"));
    b.game.Ticks(3);
    b.Switch(false);
    CHECK(b.State() == sc::runner::State::kOff);
}

TEST(PickupCount_AGameWithoutTheName) {
    Bag b({"TheForest.Items.Inventory.PlayerInventory::GetMaxAmountOf"});
    CHECK(b.State() == sc::runner::State::kUnavailable);
}
