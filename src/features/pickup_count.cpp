// "2 Sticks added", says the game when something goes into the bag. How many
// there are now, and how many fit, is behind the inventory key. This writes it
// at the end of the same line, a little smaller: 14/20.
//
// The game keeps the lines that are on the screen in a dictionary, by item. A
// line is rewritten when more of its item comes in; then its end is added again.
#include <algorithm>
#include <array>
#include <cstdio>

#include "feature.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("pickup_count");
SC_CLASS(Hud, "", "HudGui");
SC_FIELD(HudInstance, Hud, "static HudGui _instance", Obj*);
SC_FIELD(GotLines, Hud, "System.Collections.Generic.Dictionary<System.Int32, HudGui.TimedGameObject> _gotItemViewGOs", Obj*);
SC_CLASS(Line, "", "HudGui.TimedGameObject");
SC_FIELD(Added, Line, "System.Int32 _amount", int32_t);
SC_FIELD(EndsAt, Line, "System.Single _endTime", float);
SC_FIELD(ItemId, Line, "System.Int32 _itemId", int32_t);
SC_FIELD(Label, Line, "TMPro.TextMeshProUGUI _label", Obj*);
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_FIELD(PlayerItems, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory <Inventory>k__BackingField", Obj*);
SC_CLASS(Inventory, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(AmountOf, Inventory, "System.Int32 AmountOf(System.Int32, System.Boolean, System.Boolean)",
          int32_t(Obj*, int32_t, bool, bool));
SC_METHOD(MostOf, Inventory, "System.Int32 GetMaxAmountOf(System.Int32)", int32_t(Obj*, int32_t));

// Dictionary<int, class>: a free place has no value.
struct Entry {
    int32_t hash, next, key;
    Obj* value;
};

constexpr int32_t kNoLimit = 1000;  // an item that may be carried without end

class PickupCount final : public Feature {
public:
    PickupCount()
        : Feature({.id = "pickup_count",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .title = {"How many you carry", "Сколько уже в сумке"},
                   .help = {"When you pick something up, the game's line also says how many of it you carry now and how "
                            "many fit",
                            "Когда вы что-то подбираете, в строке игры видно и то, сколько этого у вас теперь и сколько "
                            "помещается"},
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready}}) {}

    void Tick(const Frame&) override {
        Obj* hud = HudInstance.Get();
        Obj* items = PlayerItems.Get();
        if (!unity::Alive(hud) || !unity::Alive(items)) return;
        size_t n = 0;
        for (const Entry& e : Lines(GotLines.Get(hud))) {
            if (!e.value || n == shown_.size()) continue;
            Obj* label = Label.Get(e.value);
            if (!unity::Alive(label)) continue;
            Finish(shown_[n++], items, e.value, label);
        }
        for (; n < shown_.size() && shown_[n].line; ++n) shown_[n] = {};
    }

    // The lines that stand there now lose their ends again.
    void Reset() override {
        Obj* hud = HudInstance.Get();
        if (unity::Alive(hud) && inDictionary_.items >= 0) {
            for (const Entry& e : Lines(GotLines.Get(hud))) {
                Obj* label = e.value ? Label.Get(e.value) : nullptr;
                if (!unity::Alive(label)) continue;
                const std::string text = unity::Text(label);
                if (const size_t at = text.find(kStart); at != std::string::npos) unity::SetText(label, text.substr(0, at));
            }
        }
        shown_ = {};
        inDictionary_ = {};
        said_ = false;
    }

private:
    // What was finished last: a line that is still the same needs nothing.
    struct Shown {
        Obj* line = nullptr;  // only compared
        int32_t item = 0, added = 0;
        float ends = 0;
        bool operator==(const Shown&) const = default;
    };
    struct Places {
        int items = -1, count = -1;
    };
    static constexpr const char* kStart = "<size=80%><alpha=#B0>  ";

    std::span<const Entry> Lines(Obj* dictionary) {
        if (!dictionary) return {};
        const Il2CppApi& api = Il2CppApi::Get();
        if (inDictionary_.items < 0) {
            std::string why;
            Il2CppClass* cls = api.ClassOf(dictionary);
            const int i = api.FieldOffset(cls, "_entries", nullptr, &why);
            const int n = api.FieldOffset(cls, "_count", "System.Int32", &why);
            if (i < 0 || n < 0) throw std::runtime_error("another kind of dictionary: " + why);
            inDictionary_ = {i, n};
        }
        const auto* raw = reinterpret_cast<const uint8_t*>(dictionary);
        Obj* array = *reinterpret_cast<Obj* const*>(raw + inDictionary_.items);
        const int32_t count = *reinterpret_cast<const int32_t*>(raw + inDictionary_.count);
        if (!array || count <= 0) return {};
        return {reinterpret_cast<const Entry*>(api.ArrayData(array)), std::min<size_t>(static_cast<size_t>(count), api.ArrayLength(array))};
    }

    void Finish(Shown& shown, Obj* items, Obj* line, Obj* label) {
        const Shown now{line, ItemId.Get(line), Added.Get(line), EndsAt.Get(line)};
        if (now == shown) return;
        shown = now;
        // As the game counts when it asks whether one more fits.
        const int32_t most = MostOf(items, now.item);
        const int32_t have = AmountOf(items, now.item, true, false);
        // One of a kind needs no count, and in a creative game nothing is counted.
        if (most <= 1 || most >= kNoLimit || have < 1 || have < now.added) return;
        std::string text = unity::Text(label);
        if (text.empty()) return;
        if (const size_t at = text.find(kStart); at != std::string::npos) text.resize(at);
        char end[96];
        std::snprintf(end, sizeof(end), "%s%s%d/%d%s</size><alpha=#FF>", kStart, have >= most ? "<color=#E9B45CB0>" : "", have,
                      most, have >= most ? "</color>" : "");
        unity::SetText(label, text + end);
        if (!said_) {
            said_ = true;
            LOGI("pickup_count: the first line: item %d, %d of %d", now.item, have, most);
        }
    }

    std::array<Shown, 8> shown_{};
    Places inDictionary_;
    bool said_ = false;
};
SC_FEATURE(PickupCount);

}  // namespace
}  // namespace sc
