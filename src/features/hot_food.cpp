// A warm meal keeps you warm for a while.
//
// The game can already do this, but only for four of its stews: they carry the
// effect "ThermalRating", which is added to the player's own rating (the one
// clothes add to) and taken off again when the effect ends. This feature does
// the same, weaker, after every other stew and after cooked food.
//
// It is only this player's body. The rating is not part of a save: the game
// adds it up from the clothes when it loads.
#include "feature.h"

namespace sc {
namespace {

SC_BINDINGS("hot_food");
SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
SC_METHOD(Stats, LocalPlayer, "static PlayerStats get_Stats()", Obj*());
SC_METHOD(PlayerVitals, LocalPlayer, "static Vitals get_Vitals()", Obj*());
SC_METHOD(SpecialActions, LocalPlayer, "static UnityEngine.GameObject get_SpecialActions()", Obj*());
SC_CLASS(PlayerStats, "", "PlayerStats");
SC_METHOD(AddRating, PlayerStats, "System.Void ModifyThermalRating(System.Single)", void(Obj*, float));

SC_CLASS(Vitals, "", "Vitals");
SC_FIELD(StewEaten, Vitals, "Sons.Items.Core.StatRecipe _activeCookingBuffRecipe", Obj*);
SC_FIELD(StewLeft, Vitals, "System.Single _remainingCookingBuffTime", float);
SC_METHOD(Fullness, Vitals, "System.Single GetFullness()", float(Obj*));
SC_CLASS(Recipe, "Sons.Items.Core", "StatRecipe");
SC_FIELD(Effects, Recipe, "System.Collections.Generic.List<Sons.Items.Core.StatEffect> _statEffects", Obj*);
SC_CLASS(Effect, "Sons.Items.Core", "StatEffect");
SC_FIELD(EffectKind, Effect, "Sons.Items.Core.StatEffect.Types _type", int32_t);
SC_ENUM(kThermalRating, "Sons.Items.Core.StatEffect.Types.ThermalRating", 29);

SC_CLASS(Eating, "TheForest.Player.Actions", "PlayerConsumeItemAction");
SC_FIELD(IsEating, Eating, "System.Boolean _isConsuming", bool);
SC_FIELD(Food, Eating, "Sons.Inventory.ItemInstance _itemInstance", Obj*);
SC_CLASS(Item, "Sons.Inventory", "ItemInstance");
SC_FIELD(Modules, Item, "System.Collections.Generic.List<Sons.Inventory.ItemInstanceModule> _modules", Obj*);
SC_CLASS(Perishable, "Sons.Inventory", "PerishableItemInstanceModule");
SC_FIELD(FoodState, Perishable, "Sons.Items.Core.PerishableItemData.State _currentState", int32_t);
SC_ENUM(kCooked, "Sons.Items.Core.PerishableItemData.State.Cooked", 5);

constexpr float kDegreesPerRating = 10;  // PlayerStats._maxTempBoostFromThermalRating

class HotFood final : public Feature {
public:
    HotFood()
        : Feature({.id = "hot_food",
                   .section = "world",
                   .kind = Kind::kSelf,
                   .mode = Mode::kOn,
                   .title = {"Warm meals", "Горячая еда греет"},
                   .help = {"Cooked food and stews keep you warm for a few minutes, as if you wore a little more",
                            "Приготовленная еда и похлёбки греют несколько минут, как лишняя одежда"},
                   .interval = 0.1f,
                   .bindings = &sc_bindings}) {}

    Option<float> degrees{this, "degrees", 4, 1, 10, {"How much warmer, in degrees", "Насколько теплее, в градусах"}};
    Option<float> minutes{this, "minutes", 4, 0.5f, 20, {"For how many minutes", "Сколько минут"}};

    void Tick(const Frame& frame) override {
        Obj* stats = unity::OrNull(Stats());
        Obj* vitals = unity::OrNull(PlayerVitals());
        if (stats != stats_.Get()) {  // a new body after loading: the old rating went with the old one
            stats_.Set(stats);
            given_ = left_ = 0;
            started_ = false;
        }
        if (!stats || !vitals) return;
        if (given_ > 0 && (left_ -= frame.gameDt) <= 0) TakeBack(stats);

        const float stew = StewLeft.Get(vitals);
        // The time of a stew only ever runs down, unless another one was eaten.
        if (started_ && stew > stew_ + 1 && !WarmsByItself(StewEaten.Get(vitals))) Warm(stats, "stew");
        stew_ = stew;
        started_ = true;

        WatchEating(frame, stats, vitals);
    }

    void Reset() override {
        if (Obj* stats = stats_.Get(); given_ > 0 && unity::Alive(stats)) TakeBack(stats);
        stats_.Reset();
        action_.Reset();
        given_ = left_ = stew_ = 0;
        searchAt_ = checkUntil_ = 0;
        started_ = eating_ = cooked_ = said_ = false;
    }

private:
    static bool WarmsByItself(Obj* recipe) {
        for (Obj* effect : unity::ListItems(Effects.Get(recipe)))
            if (effect && EffectKind.Get(effect) == kThermalRating) return true;
        return false;
    }

    static bool IsCooked(Obj* item) {
        for (Obj* module : unity::ListItems(Modules.Get(item)))
            if (module && Perishable.Is(module)) return FoodState.Get(module) == kCooked;
        return false;
    }

    // A meal counts once it has filled the stomach: eating can be interrupted.
    void WatchEating(const Frame& frame, Obj* stats, Obj* vitals) {
        Obj* action = action_.Get();
        if (!unity::Alive(action)) {
            if (frame.now < searchAt_) return;
            searchAt_ = frame.now + 5;
            Obj* actions = unity::OrNull(SpecialActions());
            action = actions ? unity::GetComponentInChildren(actions, Eating, true) : nullptr;
            action_.Set(action);
            eating_ = cooked_ = false;
            if (!action) return;
        }
        const bool eating = IsEating.Get(action);
        if (eating && !eating_) {
            fullness_ = Fullness(vitals);
            cooked_ = false;
        }
        if (eating && !cooked_) cooked_ = IsCooked(Food.Get(action));
        if (!eating && eating_ && cooked_) checkUntil_ = frame.now + 0.5;
        eating_ = eating;
        if (!cooked_ || (!eating && frame.now > checkUntil_)) return;
        if (Fullness(vitals) > fullness_ + 0.5f) {
            cooked_ = false;
            checkUntil_ = 0;
            fullness_ = Fullness(vitals);
            Warm(stats, "cooked food");
        }
    }

    void Warm(Obj* stats, const char* what) {
        // Another meal starts the time again; it does not add up.
        const float wanted = degrees / kDegreesPerRating;
        if (!SameValue(wanted, given_)) AddRating(stats, wanted - given_);
        given_ = wanted;
        left_ = minutes * 60;
        if (!said_) LOGI("%s: %s warms by %.1f degrees for %.1f minutes", Id(), what, float(degrees), float(minutes));
        said_ = true;
    }

    void TakeBack(Obj* stats) {
        AddRating(stats, -given_);
        given_ = left_ = 0;
    }

    ManagedRef stats_, action_;
    float given_ = 0, left_ = 0;       // rating that is ours on the player now, and its seconds
    float stew_ = 0, fullness_ = 0;
    double searchAt_ = 0, checkUntil_ = 0;
    bool started_ = false, eating_ = false, cooked_ = false, said_ = false;
};
SC_FEATURE(HotFood);

}  // namespace
}  // namespace sc
