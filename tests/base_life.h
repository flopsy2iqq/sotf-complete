#pragma once
// A player at home, for the tests of the features about storing, plans and
// repairs: a bag, things with names, holders with something in them, the keys of
// the game, and the words under the crosshair.
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "handy_hands.h"

namespace sc_test {

struct BaseLife : HandyPlayer {
    static constexpr const char* kHolder = "Sons.Inventory.InWorldLayoutItemGroup";
    static constexpr const char* kThing = "Sons.Crafting.Structures.IScrewStructure";
    static constexpr const char* kActions = "TheForest.Player.Actions.PlayerStructurePlaceAction";
    static constexpr const char* kStructure = "Construction.Structure";
    static constexpr int32_t kStick = 392, kRock = 393, kLog = 78, kRope = 403;

    Obj *inventory = nullptr, *hud = nullptr, *map = nullptr, *actions = nullptr;
    std::map<int32_t, int> bag;        // item, how many
    int room = 1000;                   // for each item
    std::map<int32_t, std::string> names{{kStick, "Stick"}, {kRock, "Rock"}, {kLog, "Log"}, {kRope, "Rope"}};
    std::map<Obj*, std::map<int32_t, int>> stored;  // ItemInstanceManager
    std::vector<Obj*> down;            // actions of the game's input that are held
    std::vector<Obj*> crafted;         // the finished things of this world
    std::vector<Obj*> about;           // GameObjects with a PickUp near the player
    Obj* ahead = nullptr;              // the GameObject the eye rests on
    float aheadAt = 5;
    int inArms = 0;
    int32_t inHand = 0;                // the item in the right hand, which is not in the bag then

    explicit BaseLife(std::vector<std::string> omit = {}) : HandyPlayer(std::move(omit)) {
        game.SetParent("TMPro.TextMeshProUGUI", "TMPro.TMP_Text");
        hud = game.NewGameObject("PlayerUI", {"HudGui", "UnityEngine.Canvas"});
        game.SetStatic("HudGui", "Instance", game.Component(hud, "HudGui"));
        game.Field<Obj*>(game.Component(hud, "HudGui"), "_generalMessageView") =
            Under(hud, game.NewGameObject("message", {"TMPro.TextMeshProUGUI"}));

        if (Fake()->findClass("UnityEngine.Texture2D"))
            game.On("UnityEngine.Texture2D::get_whiteTexture", [white = game.New("UnityEngine.Texture2D")](Call& c) { c.Return(white); });

        const std::string kBag = "TheForest.Items.Inventory.PlayerInventory";
        inventory = game.New(kBag);
        game.SetStatic("TheForest.Utils.LocalPlayer", "Inventory", inventory);
        actions = game.NewGameObject("SpecialActions", {kActions});
        game.SetStatic("TheForest.Utils.LocalPlayer", "SpecialActions", actions);
        game.On(kBag + "::AmountOf", [this](Call& c) {
            const auto item = c.Arg<int32_t>(0);
            c.Return(int32_t{bag[item] + (c.Arg<bool>(1) && item == inHand)});
        });
        game.On(kBag + "::Owns", [this](Call& c) {
            const auto item = c.Arg<int32_t>(0);
            c.Return(bag[item] > 0 || item == inHand);
        });
        game.On(kBag + "::HasInSlot", [this](Call& c) { c.Return(c.Arg<int32_t>(0) == 0 && c.Arg<int32_t>(1) == inHand); });
        game.On(kBag + "::HasRoomFor", [this](Call& c) { c.Return(bag[c.Arg<int32_t>(0)] + c.Arg<int32_t>(1) <= room); });
        bag[402] = 1;  // the backpack
        bag[552] = 1;  // the building book

        game.On("Sons.Items.Core.ItemDatabaseManager::ItemById", [this](Call& c) { c.Return(ItemData(c.Arg<int32_t>(0))); });
        game.On("ItemUiData::GetTitleLocalized", [this](Call& c) {
            for (const auto& [id, data] : data_)
                if (data.second == c.self) c.Return(game.String(names[id].c_str()));
        });
        game.On("Sons.Inventory.ItemInstanceManager::GetItemCount",
                [this](Call& c) { c.Return(int32_t{stored[c.self][c.Arg<int32_t>(0)]}); });
        game.On("UnityEngine.InputSystem.InputAction::IsPressed", [this](Call& c) { c.Return(IsDown(c.self)); });
        game.On("UnityEngine.InputSystem.InputAction::get_inProgress", [this](Call& c) { c.Return(IsDown(c.self)); });
        map = game.New("Sons.Input.SonsInputMapping");
        for (const char* key : {"m_default_Place", "m_default_Interact"})
            if (HasField(map, key)) game.Field<Obj*>(map, key) = game.New("UnityEngine.InputSystem.InputAction");
        if (Fake()->findClass("Sons.Input.InputSystem")) game.StaticField<Obj*>("Sons.Input.InputSystem", "_sonsInputMapping") = map;
        game.On("Construction.ConstructionManager.ItemManager::AmountOfHeldOnly", [this](Call& c) { c.Return(int32_t{inArms}); });
        Crafted();
        game.ray = [this](sc::Vec3 from, sc::Vec3 way, float limit, sc::RaycastHit* hit) {
            if (!ahead || aheadAt > limit) return false;
            if (hit) {
                *hit = {};
                hit->point = from + way * aheadAt;
                hit->distance = aheadAt;
                hit->collider = sc::unity::InstanceId(game.Component(ahead, "UnityEngine.Collider"));
            }
            return true;
        };
        game.On("UnityEngine.Physics::OverlapSphereNonAlloc", [this](Call& c) {
            const auto out = sc::unity::ArrayItems(c.Arg<Obj*>(2));
            int32_t n = 0;
            for (Obj* o : about) out[static_cast<size_t>(n++)] = game.Component(o, "UnityEngine.Collider");
            c.Return(n);
        });
    }

    bool HasField(Obj* object, const char* field) {
        try {
            (void)game.Field<Obj*>(object, field);
            return true;
        } catch (const std::exception&) {
            return false;
        }
    }
    bool IsDown(Obj* action) const { return std::find(down.begin(), down.end(), action) != down.end(); }
    Obj* PutKey() { return game.Field<Obj*>(map, "m_default_Place"); }
    Obj* TakeKey() { return game.Field<Obj*>(map, "m_default_Interact"); }

    Obj* Under(Obj* parent, Obj* go) {
        game.Set(game.Component(go, "UnityEngine.Transform"), "parent", game.Component(parent, "UnityEngine.Transform"));
        return go;
    }
    void Move(Obj* go, sc::Vec3 at) { game.Set(game.Component(go, "UnityEngine.Transform"), "position", at); }

    // The game's list of finished things.
    void Crafted() {
        const std::string kManager = "Sons.Crafting.Structures.ScrewStructureManager";
        if (!manager_) manager_ = game.New(kManager);
        game.Field<Obj*>(manager_, "_structures") = game.List(crafted);
        game.StaticField<Obj*>(kManager, "_instance") = manager_;
    }
    // A finished thing out of the book. The GameObject.
    Obj* Furniture(const char* name, sc::Vec3 at) {
        Obj* go = game.NewGameObject(name, {kThing, "UnityEngine.Collider"});
        Move(go, at);
        crafted.push_back(game.Component(go, kThing));
        Crafted();
        return go;
    }
    // A place on it for one kind of thing. The component.
    Obj* Holder(Obj* furniture, int32_t item, int count, int most) {
        Obj* go = Under(furniture, game.NewGameObject("holder", {kHolder}));
        Obj* holder = game.Component(go, kHolder);
        Obj* store = game.New("Sons.Inventory.StructureStorage");
        Obj* items = game.New("Sons.Inventory.ItemInstanceManager");
        game.Field<Obj*>(store, "_itemInstanceManager") = items;
        game.Field<Obj*>(holder, "_storage") = store;
        game.Field<int32_t>(holder, "_itemId") = item;
        game.Field<int32_t>(holder, "_maxAmount") = most;
        stored[items][item] = count;
        return holder;
    }
    int& In(Obj* holder) {
        Obj* store = game.Field<Obj*>(holder, "_storage");
        return stored[game.Field<Obj*>(store, "_itemInstanceManager")][game.Field<int32_t>(holder, "_itemId")];
    }

    Obj* Label() {
        static sc::BindTable table("test: base life");
        static sc::ClassRef cls(table, "UnityEngine", "GameObject");
        if (!table.Resolved()) (void)table.Resolve(nullptr);
        for (Obj* go : sc::unity::FindAll(cls, true))
            if (sc::unity::Name(go) == "sotf-complete reason" && sc::unity::IsActive(go)) return go;
        return nullptr;
    }
    std::string Says() {
        Obj* go = Label();
        return go ? sc::Il2CppApi::Get().StringText(game.Get<Obj*>(game.Component(go, "TMPro.TextMeshProUGUI"), "text")) : "";
    }

    void Start(const char* id) {
        feature = &game.Only(id);
        game.Ticks(130);  // over the first seconds, which nobody sees
    }

private:
    Obj* ItemData(int32_t id) {
        if (names.find(id) == names.end()) return nullptr;
        auto& [data, ui] = data_[id];
        if (!data) {
            data = game.New("Sons.Items.Core.ItemData");
            ui = game.New("ItemUiData");
            game.Field<Obj*>(data, "_uiData") = ui;
        }
        return data;
    }
    std::map<int32_t, std::pair<Obj*, Obj*>> data_;
    Obj* manager_ = nullptr;
};

}  // namespace sc_test
