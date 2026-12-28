// What a started building still needs from elsewhere: "Still to get: Log 12
// (7 nearby)" while the player stands at its plan.
//
// The game shows how many pieces are missing in the building. It does not say
// what that means for the next minutes: whether what one carries is enough, or
// what lies about, or what is in the rack behind one. This takes away what the
// player has, and counts what lies on the ground and stands in holders within
// some metres. Nothing is fetched and nothing is used up.
#include <algorithm>
#include <cstdio>
#include <unordered_set>
#include <vector>

#include "build_items.h"
#include "build_state.h"
#include "build_text.h"
#include "feature.h"
#include "settings.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("plan_needs");
SC_CLASS(Place, "TheForest.Player.Actions", "PlayerStructurePlaceAction");
SC_FIELD(InPlacementMode, Place, "System.Boolean <InPlacementMode>k__BackingField", bool);
SC_FIELD(CraftingSystem, Place, "Sons.Crafting.Structures.StructureCraftingSystem _structureCraftingSystem", Obj*);
SC_CLASS(System_, "Sons.Crafting.Structures", "StructureCraftingSystem");
SC_FIELD(ActiveNode, System_, "Sons.Crafting.Structures.StructureCraftingNode <ActiveStructureNode>k__BackingField", Obj*);
SC_FIELD(InstantBuild, System_, "System.Boolean <InstantBuild>k__BackingField", bool);
SC_CLASS(Node, "Sons.Crafting.Structures", "StructureCraftingNode");
SC_FIELD(Links, Node,
         "System.Collections.Generic.List<Sons.Crafting.Structures.StructureCraftingNode.CraftingIngredientLink> "
         "_craftingIngredientLinks",
         Obj*);
SC_CLASS(Link, "Sons.Crafting.Structures", "StructureCraftingNode.CraftingIngredientLink");
SC_FIELD(LinkIngredient, Link, "Sons.Crafting.Structures.StructureCraftingRecipeIngredient <Ingredient>k__BackingField", Obj*);
SC_FIELD(LinkDone, Link, "System.Int32 <AppliedCount>k__BackingField", int32_t);
SC_CLASS(Ingredient, "Sons.Crafting.Structures", "StructureCraftingRecipeIngredient");
SC_FIELD(IngredientItem, Ingredient, "System.Int32 ItemId", int32_t);
SC_FIELD(IngredientCount, Ingredient, "System.Int32 Count", int32_t);
SC_FIELD(IngredientOff, Ingredient, "System.Int32 <DisabledCount>k__BackingField", int32_t);

SC_CLASS(PickUp, "Sons.Gameplay", "PickUp");
SC_FIELD(PickUpItem, PickUp, "System.Int32 _itemId", int32_t);
SC_FIELD(Collected, PickUp, "System.Boolean _isCollected", bool);
SC_FIELD(BeingDestroyed, PickUp, "System.Boolean _isBeingDestroyed", bool);

constexpr float kFade = 0.18f;       // s
constexpr float kPatience = 0.35f;   // s at the plan before a word is said
constexpr double kCount = 0.5;       // s between two readings of the plan and the bag
constexpr double kLookAbout = 2.5;   // s between two looks around
constexpr int32_t kMostColliders = 512;
constexpr size_t kMostHolders = 80;
constexpr size_t kMostNamed = 3;

class PlanNeeds final : public Feature {
public:
    PlanNeeds()
        : Feature({.id = "plan_needs",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"What a building still needs", "Чего не хватает постройке"},
                   .help = {"At a building you have started, a line under the crosshair says what you still have to get, "
                            "without what you carry, and how much of it lies or is stored nearby",
                            "У начатой постройки строчка под прицелом говорит, что ещё нужно добыть сверх того, что у "
                            "вас с собой, и сколько этого лежит или хранится рядом"},
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready, build::StateReady, build::TextReady, build::ItemsReady}}) {}

    Option<int> range{this, "range_m", 15, 5, 40, {"What counts as nearby, metres", "Что считать рядом, метров"}, 5};

    void Tick(const Frame& frame) override {
        const bool may = !frame.inInventory && !frame.paused && !frame.constructing && !frame.unseen;
        Obj* node = may ? Started(frame) : nullptr;
        if (node != node_.Get()) {
            node_.Set(node);
            at_ = 0;
            count_ = about_ = 0;
            has_ = false;
            needs_.clear();
        }
        if (node) {
            at_ += frame.dt;
            if (at_ > kPatience && frame.now >= count_) {
                count_ = frame.now + kCount;
                Count(frame, node);
            }
        }
        const bool show = node && has_;
        alpha_ = Clamp01(alpha_ + (show ? frame.dt : -frame.dt) / kFade);
        label_.Show(text_, alpha_ * 0.92f, frame.now);
    }

    void Reset() override {
        label_.Destroy();
        node_.Reset();
        around_ = unity::Overlap(kMostColliders);
        needs_.clear();
        text_.clear();
        at_ = alpha_ = 0;
        count_ = about_ = 0;
        has_ = said_ = false;
        build::ForgetState();
    }

private:
    struct Need {
        int32_t item;
        int missing;     // that are not in the building
        int have = 0;    // with the player
        int about = 0;   // on the ground and in holders nearby
        int ToGet() const { return missing - have; }
    };

    static Obj* Started(const Frame& frame) {
        Obj* action = build::PlaceAction(frame.now);
        if (!action || InPlacementMode.Get(action)) return nullptr;
        Obj* system = unity::OrNull(CraftingSystem.Get(action));
        return system && !InstantBuild.Get(system) ? unity::OrNull(ActiveNode.Get(system)) : nullptr;
    }

    void Count(const Frame& frame, Obj* node) {
        std::vector<Need> now;
        for (Obj* link : unity::ListItems(Links.Get(node))) {
            Obj* what = link ? LinkIngredient.Get(link) : nullptr;
            if (!what) continue;
            // As StructureCraftingNode.TryGetRemainingAmountOfItem reckons.
            const int left = IngredientCount.Get(what) - LinkDone.Get(link) - IngredientOff.Get(what);
            const int32_t item = IngredientItem.Get(what);
            if (left <= 0 || item <= 0) continue;
            const auto at = std::find_if(now.begin(), now.end(), [&](const Need& n) { return n.item == item; });
            if (at == now.end()) now.push_back({item, left});
            else at->missing += left;
        }
        Obj* inventory = build::Inventory();
        if (!inventory || now.empty()) {
            has_ = false;
            return;
        }
        for (Need& n : now) {
            n.have = std::min(n.missing, build::Carried(inventory, n.item));
            for (const Need& old : needs_)
                if (old.item == n.item) n.about = old.about;
        }
        needs_ = std::move(now);
        if (frame.now >= about_ && std::any_of(needs_.begin(), needs_.end(), [](const Need& n) { return n.ToGet() > 0; })) {
            about_ = frame.now + kLookAbout;
            LookAbout(frame);
        }
        ui::FollowGameLanguage(frame.now);
        const std::string text = Words();
        has_ = !text.empty();
        if (has_) text_ = text;
        if (has_ && !said_) {
            said_ = true;
            LOGI("plan_needs: the first building needs %zu kinds of things", needs_.size());
        }
    }

    // What lies on the ground, and what stands in holders.
    void LookAbout(const Frame& frame) {
        if (!mask_) mask_ = unity::LayerMaskOf({"PickUp"});
        for (Need& n : needs_) n.about = 0;
        const auto add = [&](int32_t item, int many) {
            for (Need& n : needs_)
                if (n.item == item) n.about += many;
        };
        std::unordered_set<Obj*> seen;  // a log has several colliders
        for (Obj* collider : around_.Sphere(frame.playerPos, static_cast<float>(range), mask_, true)) {
            Obj* pickup = collider ? unity::GetComponentInParent(collider, PickUp) : nullptr;
            if (!pickup || Collected.Get(pickup) || BeingDestroyed.Get(pickup) || !seen.insert(pickup).second) continue;
            add(PickUpItem.Get(pickup), 1);
        }
        size_t looked = 0;
        std::vector<std::pair<Obj*, int32_t>> counted;
        const float reach2 = static_cast<float>(range) * static_cast<float>(range);
        for (Obj* thing : build::CraftedThings()) {
            if (looked >= kMostHolders) break;
            if (!unity::Alive(thing) || SqrDistance(unity::Position(unity::TransformOf(thing)), frame.playerPos) > reach2) continue;
            if (!unity::GetComponentInChildren(thing, build::HolderClass())) continue;
            for (Obj* holder : unity::GetComponentsInChildren(thing, build::HolderClass())) {
                build::Holding now;
                if (++looked > kMostHolders || !build::Read(holder, &now) || now.count <= 0) continue;
                const std::pair<Obj*, int32_t> place{now.store, now.item};
                if (std::find(counted.begin(), counted.end(), place) != counted.end()) continue;
                counted.push_back(place);
                add(now.item, now.count);
            }
        }
    }

    std::string Words() const {
        std::string list;
        size_t named = 0;
        bool any = false;
        for (const Need& n : needs_) {
            if (n.ToGet() <= 0) continue;
            any = true;
            const std::string name = build::ItemName(n.item);
            if (name.empty()) continue;
            if (++named > kMostNamed) {
                list += ", ...";
                break;
            }
            char part[200];
            if (n.about > 0) {
                static constexpr Text kNear{"%s %d (%d nearby)", "%s %d (рядом %d)"};
                std::snprintf(part, sizeof(part), settings::Say(kNear), name.c_str(), n.ToGet(), n.about);
            } else {
                std::snprintf(part, sizeof(part), "%s %d", name.c_str(), n.ToGet());
            }
            list += (list.empty() ? "" : ", ") + std::string(part);
        }
        if (!any) return settings::Say(Text{"You have all it needs", "Всё нужное у вас с собой"});
        if (list.empty()) return {};
        return std::string(settings::Say(Text{"Still to get: ", "Ещё нужно: "})) + list;
    }

    build::CrosshairText label_{1};  // build_reason speaks above it
    unity::Overlap around_{kMostColliders};
    ManagedRef node_;
    std::vector<Need> needs_;
    std::string text_;
    int32_t mask_ = 0;
    float at_ = 0, alpha_ = 0;
    double count_ = 0, about_ = 0;
    bool has_ = false, said_ = false;
};
SC_FEATURE(PlanNeeds);

}  // namespace
}  // namespace sc
