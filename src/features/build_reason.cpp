// Why a piece cannot be placed: a few words under the crosshair, and a red
// line around the thing in the way.
//
// The game knows the reason and keeps it to itself. The preview turns red, or
// nothing happens at all. This reads what it found:
//  - what the overlap checks stumbled over is remembered by the hooks in
//    build_checks.h, the only place where it is known;
//  - the other tests are asked again, with the game's own functions and
//    values, in the order in which the game asks them;
//  - a key that does nothing (a log with nothing to hold it, a plan whose next
//    material one does not have) is noticed by the key.
//
// It keeps quiet while one only walks around with a log: the preview has to be
// red for a moment with the player nearly still, unless the key is pressed.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "build_aim.h"
#include "build_checks.h"
#include "build_outline.h"
#include "build_state.h"
#include "build_text.h"
#include "feature.h"
#include "settings.h"

namespace sc {
namespace {

// The struct around the input map holds nothing but the map.
struct CraftingKeys {
    Obj* map;
};

}  // namespace
SC_VALUE_TYPE(CraftingKeys, "Sons.Input.SonsInputMapping.StructureCraftingActions", 8);
namespace {

SC_BINDINGS("build_reason");
// Crafted things
SC_CLASS(PlaceClass, "TheForest.Player.Actions", "PlayerStructurePlaceAction");
SC_FIELD(InPlacementMode, PlaceClass, "System.Boolean <InPlacementMode>k__BackingField", bool);
SC_FIELD(Operation, PlaceClass, "TheForest.Player.Actions.PlayerStructurePlaceAction.IPlaceOperation _activePlaceOperation", Obj*);
SC_FIELD(CraftingSystem, PlaceClass, "Sons.Crafting.Structures.StructureCraftingSystem _structureCraftingSystem", Obj*);
SC_FIELD(Keys, PlaceClass, "Sons.Input.SonsInputMapping.StructureCraftingActions _inputMapping", CraftingKeys);
SC_CLASS(Single, "TheForest.Player.Actions", "PlayerStructurePlaceAction.SinglePlaceOperation");
SC_FIELD(HasValid, Single, "System.Boolean <HasValidPlacementTarget>k__BackingField", bool);
SC_FIELD(Range, Single, "System.Single _maxPlacementRange", float);
SC_FIELD(PlaceKey, Single, "UnityEngine.InputSystem.InputAction _primaryAction", Obj*);
SC_FIELD(Root, Single, "UnityEngine.Transform _placementTargetRoot", Obj*);
SC_FIELD(Turned, Single, "UnityEngine.Transform _placementTargetRotation", Obj*);
SC_FIELD(Preview, Single, "Sons.Crafting.Structures.StructureCraftingNode <PreviewStructureNode>k__BackingField", Obj*);
SC_FIELD(Recipe, Single, "Sons.Crafting.Structures.StructureRecipe _recipe", Obj*);
SC_FIELD(DynamicRecipe, Single, "Sons.Crafting.Structures.StructureRecipe _dynamicOverrideRecipe", Obj*);
SC_FIELD(ScrewRecipe, Single, "Sons.Crafting.Structures.StructureRecipe _screwOverrideRecipe", Obj*);
SC_FIELD(FreeRecipe, Single, "Sons.Crafting.Structures.StructureRecipe _freeformOverrideRecipe", Obj*);
SC_CLASS(RecipeClass, "Sons.Crafting.Structures", "StructureRecipe");
SC_FIELD(RangeFactor, RecipeClass, "System.Single _maxDistanceMultiplier", float);
SC_FIELD(NotUnderWater, RecipeClass, "System.Boolean _blockPlacementUnderwater", bool);
SC_FIELD(UseArea, RecipeClass, "System.Boolean _useAreaMask", bool);
SC_FIELD(Area, RecipeClass, "Sons.Areas.AreaMask _areaMask", int32_t);
SC_FIELD(ForceUp, RecipeClass, "System.Boolean _forceUp", bool);
SC_FIELD(MostTilt, RecipeClass, "System.Single _forceUpAngleThreshold", float);
SC_FIELD(HasBounds, RecipeClass, "System.Boolean _blockUsingWorldBounds", bool);
SC_CLASS(Node, "Sons.Crafting.Structures", "StructureCraftingNode");
SC_FIELD(Presence, Node, "Sons.Crafting.Structures.GroundOffsetProvider <GroundPresenceProvider>k__BackingField", Obj*);
SC_METHOD(NextItem, Node, "System.Int32 GetNextRequiredIngredientId()", int32_t(Obj*));
SC_METHOD(Remaining, Node, "System.Boolean TryGetRemainingAmountOfItem(System.Int32, System.Int32&)", bool(Obj*, int32_t, int32_t*));
SC_CLASS(GroundProvider, "Sons.Crafting.Structures", "GroundOffsetProvider");
SC_METHOD(GroundUnderAnchors, GroundProvider, "System.Boolean CheckGroundAtAnchors()", bool(Obj*));
SC_CLASS(Location, "Endnight.Utilities", "PlayerLocation");
SC_METHOD(PlayerArea, Location, "static System.Int32 GetLocalPlayerAreaMask()", int32_t());
SC_CLASS(Ambient, "Sons.Atmosphere", "AmbientManager");
SC_METHOD(InBasement, Ambient, "static System.Boolean IsBasement()", bool());
SC_CLASS(System_, "Sons.Crafting.Structures", "StructureCraftingSystem");
SC_FIELD(ActiveNode, System_, "Sons.Crafting.Structures.StructureCraftingNode <ActiveStructureNode>k__BackingField", Obj*);
SC_FIELD(InstantBuild, System_, "System.Boolean <InstantBuild>k__BackingField", bool);
SC_CLASS(InputMap, "Sons.Input", "SonsInputMapping");
SC_FIELD(AddKey, InputMap, "UnityEngine.InputSystem.InputAction m_StructureCrafting_AddIngredient", Obj*);
SC_CLASS(InputAction, "UnityEngine.InputSystem", "InputAction");
SC_METHOD(Pressed, InputAction, "System.Boolean WasPressedThisFrame()", bool(Obj*));
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(Inventory, LocalPlayer, "static TheForest.Items.Inventory.PlayerInventory get_Inventory()", Obj*());
SC_CLASS(InventoryClass, "TheForest.Items.Inventory", "PlayerInventory");
SC_METHOD(Owns, InventoryClass, "System.Boolean Owns(System.Int32)", bool(Obj*, int32_t));
SC_CLASS(Items, "Sons.Items.Core", "ItemDatabaseManager");
SC_METHOD(ItemById, Items, "static Sons.Items.Core.ItemData ItemById(System.Int32)", Obj*(int32_t));
SC_CLASS(ItemData, "Sons.Items.Core", "ItemData");
SC_FIELD(UiData, ItemData, "ItemUiData _uiData", Obj*);
SC_CLASS(ItemUiData, "", "ItemUiData");
SC_METHOD(ItemTitle, ItemUiData, "System.String GetTitleLocalized()", Obj*(Obj*));
// Logs and the like
SC_CLASS(Manager, "Construction", "ConstructionManager");
SC_FIELD(CurrentTarget, Manager, "Construction.TargetInfo _currentTarget", Obj*);
SC_FIELD(TargetOverride, Manager, "Construction.TargetInfo _currentTargetOverride", Obj*);
SC_FIELD(HeldItems, Manager, "Construction.ConstructionManager.ItemManager <Items>k__BackingField", Obj*);
SC_CLASS(ItemManager, "Construction", "ConstructionManager.ItemManager");
SC_METHOD(CarriedInHands, ItemManager, "System.Int32 AmountOfHeldOnly()", int32_t(Obj*));
SC_CLASS(TargetInfo, "Construction", "TargetInfo");
SC_FIELD(IsInvalid, TargetInfo, "System.Boolean <IsInvalid>k__BackingField", bool);
SC_CLASS(OnGround, "Construction", "PlaceOnGroundModule");
SC_CLASS(BeamOnGround, "Construction", "PlaceBeamOnGroundModule");
SC_CLASS(FencePost, "Construction", "PlaceFencePostOnGroundModule");
SC_CLASS(Input, "Construction", "ConstructionInput");
SC_METHOD(PlaceDown, Input, "static System.Boolean PlaceDown()", bool());
// The thing in the way
SC_CLASS(Collider, "UnityEngine", "Collider");
SC_METHOD(BoundsOf, Collider, "UnityEngine.Bounds get_bounds()", Bounds(Obj*));
SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_CLASS(LodGroup, "UnityEngine", "LODGroup");
SC_CLASS(StructureElement, "Construction", "StructureElement");
SC_CLASS(ScrewStructure, "Sons.Crafting.Structures", "IScrewStructure");

constexpr Text kBlocked{"Something is in the way", "Что-то мешает"};
constexpr Text kTree{"A tree is in the way", "Мешает дерево"};
constexpr Text kEarth{"The ground is in the way", "Мешает земля"};
constexpr Text kTooClose{"Too close to another building", "Слишком близко к постройке"};
constexpr Text kForbidden{"Building is not possible here", "Здесь строить нельзя"};
constexpr Text kSteep{"The ground is too steep", "Слишком крутой склон"};
constexpr Text kUneven{"The ground is too uneven", "Слишком неровная земля"};
constexpr Text kCorner{"No ground under a corner", "Под углом нет опоры"};
constexpr Text kWater{"Not under water", "Под водой нельзя"};
constexpr Text kFar{"Too far away", "Слишком далеко"};
constexpr Text kNoHold{"Nothing here to hold it", "Здесь не на что опереть"};
constexpr Text kNoPlace{"It does not go here", "Сюда не встанет"};
constexpr Text kMissing{"Missing: %s x%d", "Не хватает: %s x%d"};

constexpr float kPatience = 0.45f;   // s the preview is red before a word is said
constexpr float kStill = 1.2f;       // m/s
constexpr float kAsk = 0.15f;        // s between two looks at the reason
constexpr float kStays = 2.5f;       // s an answer to a key stays
constexpr float kFade = 0.18f;       // s
constexpr float kHugeThing = 6.0f;   // m: a line around a cliff says nothing
constexpr float kLineWidth = 2.0f;   // pixels
constexpr float kTint = 0.12f;
constexpr int32_t kEverywhere = 8258046;  // the area mask of "any cave", as the game compares it
constexpr Color kRed{0.85f, 0.20f, 0.13f, 1};

class BuildReason final : public Feature {
public:
    BuildReason()
        : Feature({.id = "build_reason",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .title = {"Say why it cannot be placed", "Объяснять, почему не ставится"},
                   .help = {"A few words under the crosshair when something cannot be placed, and a red outline around "
                            "what is in the way",
                            "Пара слов под прицелом, когда деталь не ставится, и красный контур вокруг того, что "
                            "мешает"},
                   .everyFrame = true,
                   .bindings = &sc_bindings,
                   .needs = {build::StateReady, build::AimReady, build::ChecksReady, build::OutlineReady,
                             build::TextReady}}) {}
    Option<bool> mark{this, "mark", true, {"Outline what is in the way", "Обводить то, что мешает"}};

    bool Resolve(std::string* error) override { return build::PlaceChecks(error); }

    void Tick(const Frame& frame) override {
        build::NewFrame(frame);
        build::SetWatching(true);
        if (!said_) LOGI("build_reason: ready, a red preview is explained after %.2f s", kPatience);
        said_ = true;

        const float dt = frame.dt;
        const float moved = Distance(frame.cameraPos, lastCamera_);
        lastCamera_ = frame.cameraPos;
        if (dt > 0) speed_ += (std::min(moved / dt, 10.0f) - speed_) * Clamp01(dt * 10);

        bool show = false;
        if (!frame.inInventory && !frame.paused) {
            Look(frame);
            if (red_) {
                redTime_ = pressed_ || speed_ < kStill ? redTime_ + dt : 0;
                if (pressed_) urgent_ = kStays;
                show = redTime_ > kPatience || urgent_ > 0;
                if (show && frame.now >= ask_) {
                    ask_ = frame.now + kAsk;
                    Obj* thing = nullptr;
                    if (const Text* why = crafted_ ? WhyCrafted(frame, crafted_, &thing) : WhyLog(&thing)) {
                        text_ = settings::Say(*why);
                        Mark(thing);
                    }
                }
            } else {
                redTime_ = 0;
                urgent_ = 0;
            }
            urgent_ = std::max(0.0f, urgent_ - dt);
        }
        if (show) note_ = 0;
        note_ = std::max(0.0f, note_ - dt);
        const bool said = show || note_ > 0;
        alpha_ = Clamp01(alpha_ + (said ? dt : -dt) / kFade);
        label_.Show(text_, alpha_ * 0.92f, frame.now);

        line_ = Clamp01(line_ + (show && marked_ && mark ? dt : -dt) / kFade);
        if (line_ > 0) {
            const float light = build::Brightness(frame);
            const Color c{kRed.r * light, kRed.g * light, kRed.b * light, 1};
            outline_.Draw(frame.cameraPos, c, line_ * kLineWidth, {c.r, c.g, c.b, line_ * kTint});
        } else if (outline_.Shown()) {
            outline_.Hide();
        }
    }

    void Reset() override {
        build::SetWatching(false);
        build::ForgetChecks();
        build::ForgetState();
        build::ForgetAim();
        label_.Destroy();
        outline_.Destroy();
        alpha_ = line_ = redTime_ = urgent_ = note_ = 0;
        red_ = pressed_ = marked_ = false;
        crafted_ = module_ = nullptr;
        text_.clear();
        ask_ = 0;
    }

private:
    // Whether the preview is red, and whether a key was pressed in vain.
    void Look(const Frame& frame) {
        red_ = pressed_ = false;
        crafted_ = module_ = nullptr;
        Obj* action = build::PlaceAction(frame.now);
        if (action && InPlacementMode.Get(action)) {
            Obj* operation = Operation.Get(action);
            if (!operation || !Single.Is(operation) || HasValid.Get(operation)) return;
            crafted_ = operation;
            red_ = true;
            Obj* key = PlaceKey.Get(operation);
            pressed_ = key && Pressed(key);
            return;
        }
        if (action) MissingItem(action);
        Obj* manager = build::Manager(frame.now);
        if (!manager) return;
        Obj* module = build::StagedModule(frame.now);
        const bool down = PlaceDown();
        if (module) {
            Obj* target = TargetOverride.Get(manager);
            if (!target) target = CurrentTarget.Get(manager);
            if (!OnGround.Is(module) || !target || !IsInvalid.Get(target)) return;
            module_ = module;
            red_ = true;
            pressed_ = down;
            return;
        }
        if (!down || build::ActiveModule(frame.now)) return;
        // Only with something in the arms that is good for nothing but building:
        // with an axe the same key strikes.
        Obj* items = HeldItems.Get(manager);
        if (!items || CarriedInHands(items) <= 0) return;
        const build::Aim& aim = build::Look();
        Note(settings::Say(aim.collider ? kNoHold : kFar));
    }

    void MissingItem(Obj* action) {
        Obj* system = unity::OrNull(CraftingSystem.Get(action));
        Obj* node = system && !InstantBuild.Get(system) ? unity::OrNull(ActiveNode.Get(system)) : nullptr;
        Obj* map = node ? Keys.Get(action).map : nullptr;
        Obj* key = map ? AddKey.Get(map) : nullptr;
        if (!key || !Pressed(key)) return;
        const int32_t id = NextItem(node);
        Obj* inventory = unity::OrNull(Inventory());
        int32_t count = 0;
        if (id <= 0 || !inventory || Owns(inventory, id) || !Remaining(node, id, &count) || count <= 0) return;
        Obj* item = ItemById(id);
        Obj* ui = item ? UiData.Get(item) : nullptr;
        const std::string name = ui ? Il2CppApi::Get().StringText(ItemTitle(ui)) : "";
        if (name.empty()) return;
        char text[200];
        std::snprintf(text, sizeof(text), settings::Say(kMissing), name.c_str(), count);
        Note(text);
    }

    void Note(std::string text) {
        text_ = std::move(text);
        note_ = kStays;
        marked_ = false;
    }

    static const Text* WhatIsInTheWay(Obj** thing) {
        const build::Refusal refusal = build::LastRefusal();
        *thing = refusal.collider;
        switch (refusal.what) {
            case build::InTheWay::kNothing: return nullptr;
            case build::InTheWay::kForbidden:
                *thing = nullptr;  // an invisible zone
                return &kForbidden;
            case build::InTheWay::kBuilding: return &kTooClose;
            case build::InTheWay::kThing: break;
        }
        const int32_t layer = *thing ? 1 << unity::Layer(*thing) : 0;
        static const int32_t kTrees = unity::LayerMaskOf({"TreeWS"}), kTerrain = unity::LayerMaskOf({"Terrain"});
        return layer == kTrees ? &kTree : layer == kTerrain ? &kEarth : &kBlocked;
    }

    // In the order of SinglePlaceOperation.Update; the space comes near the
    // end there, so an answer from it means that all before was fine.
    static const Text* WhyCrafted(const Frame& frame, Obj* operation, Obj** thing) {
        if (const Text* why = WhatIsInTheWay(thing)) return why;
        Obj* recipe = nullptr;
        for (const auto* field : {&DynamicRecipe, &ScrewRecipe, &FreeRecipe, &Recipe})
            if (!recipe) recipe = unity::OrNull(field->Get(operation));
        Obj* root = unity::OrNull(Root.Get(operation));
        if (!recipe || !root) return nullptr;
        // When its ray meets nothing the game leaves the preview at the end of it.
        const float factor = RangeFactor.Get(recipe);
        const float range = Range.Get(operation) * (factor > 0 ? factor : 1);
        if (range > 0 && Distance(frame.cameraPos, unity::Position(root)) > range * 0.95f) return &kFar;
        if (NotUnderWater.Get(recipe) && (frame.inWater || frame.underwater)) return &kWater;
        const int32_t area = Area.Get(recipe), here = PlayerArea();
        const bool allowed = !UseArea.Get(recipe) ||
                             (area == kEverywhere ? here != 0 : area == 0 ? here == 0 : (area & here) != 0);
        if (!allowed || InBasement()) return &kForbidden;
        Obj* preview = unity::OrNull(Preview.Get(operation));
        Obj* anchors = preview ? unity::OrNull(Presence.Get(preview)) : nullptr;
        if (anchors && !GroundUnderAnchors(anchors)) return &kCorner;
        Obj* turned = unity::OrNull(Turned.Get(operation));
        if (ForceUp.Get(recipe) && turned) {
            const float tilt = std::acos(std::clamp(Up(unity::Rotation(turned)).y, -1.0f, 1.0f)) * 57.29578f;
            if (tilt > MostTilt.Get(recipe)) return &kSteep;
        }
        return HasBounds.Get(recipe) ? &kForbidden : &kNoPlace;
    }

    // PlaceOnGroundModule.CheckForInvalidPlacement and what its children add.
    const Text* WhyLog(Obj** thing) const {
        if (const Text* why = WhatIsInTheWay(thing)) return why;
        if (FencePost.Is(module_)) return &kFar;
        return BeamOnGround.Is(module_) ? &kUneven : &kSteep;
    }

    // The visible object a collider belongs to.
    void Mark(Obj* collider) {
        marked_ = false;
        if (!mark || !collider) return;
        const Vec3 e = BoundsOf(collider).extents;
        if (2 * std::max({e.x, e.y, e.z}) > kHugeThing) return;
        Obj* thing = nullptr;
        for (const ClassRef* cls : {&StructureElement, &ScrewStructure, &Node, &LodGroup, &Renderer})
            if (!thing) thing = unity::GetComponentInParent(collider, *cls);
        marked_ = outline_.Set(thing ? thing : collider);
    }

    build::CrosshairText label_;
    build::PieceOutline outline_;
    std::string text_;
    Vec3 lastCamera_{};
    Obj* crafted_ = nullptr;  // both only within a tick
    Obj* module_ = nullptr;
    float speed_ = 0, redTime_ = 0, urgent_ = 0, note_ = 0, alpha_ = 0, line_ = 0;
    double ask_ = 0;
    bool red_ = false, pressed_ = false, marked_ = false, said_ = false;
};
SC_FEATURE(BuildReason);

}  // namespace
}  // namespace sc
