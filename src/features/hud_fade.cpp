// The ring with health, energy, food, water and sleep fades out while it has
// nothing to say, and is back in the same moment it has: a wound, a blow on
// the armour, running, a meal, a need, cold, sickness, sneaking.
//
// The game draws the ring into a picture of its own and shows that on the
// screen; only the opacity of the picture is changed. Prompts, messages and
// everything else of the display come and go by themselves already.
#include <algorithm>
#include <array>
#include <cmath>

#include "feature.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("hud_fade");
SC_CLASS(VitalsGui, "Sons", "VitalsGui");
SC_FIELD(Health, VitalsGui, "System.Single _currentHealthFactor", float);
SC_FIELD(Energy, VitalsGui, "System.Single _currentEnergyFactor", float);
SC_FIELD(Vitality, VitalsGui, "System.Single _currentVitalityFactor", float);
SC_FIELD(Fullness, VitalsGui, "System.Single _currentFullnessFactor", float);
SC_FIELD(Rested, VitalsGui, "System.Single _currentRestedFactor", float);
SC_FIELD(Hydration, VitalsGui, "System.Single _currentHydrationFactor", float);
SC_FIELD(Strength, VitalsGui, "System.Int32 _lastKnownStrengthLevel", int32_t);
SC_FIELD(Cold, VitalsGui, "System.Single _currentColdFactor", float);
SC_FIELD(LeastCold, VitalsGui, "System.Single _minFreezingDisplay", float);
SC_FIELD(Sickness, VitalsGui, "System.Single _currentSicknessFactor", float);
SC_FIELD(LeastSickness, VitalsGui, "System.Single _minSicknessDisplay", float);
SC_FIELD(Sneaking, VitalsGui, "System.Boolean _stealthGroupVisibilityGoal", bool);
SC_FIELD(Armour, VitalsGui, "Sons.Wearable.Armour.PlayerArmourSystem _armourSystem", Obj*);
SC_CLASS(ArmourSystem, "Sons.Wearable.Armour", "PlayerArmourSystem");
SC_FIELD(ArmourSlots, ArmourSystem,
         "System.Collections.Generic.List<Sons.Wearable.Armour.PlayerArmourSystem.ArmourSlotData> _armourSlotData", Obj*);
SC_CLASS(ArmourSlot, "Sons.Wearable.Armour", "PlayerArmourSystem.ArmourSlotData");
SC_FIELD(ArmourLeft, ArmourSlot, "System.Single RemainingArmourpoints", float);

// From PlayerUI, which also holds the part of the world the ring is drawn in.
constexpr const char* kPicture =
    "ScreenSpaceCanvas/ToggleableHUD/PlayerVitalUiRenderTextureGroup/MaskVitals/VitalsRenderTexture";
constexpr const char* kGui = "PlayerVitalsUiWorldSpace/VitalsGuiManager";

// How far a value has to move from where it was last shown to be news. Food,
// water and sleep sink all the time: every twentieth of them is shown.
struct Watched {
    float shown = -1;
    bool News(float now, float step) {
        if (shown >= 0 && std::fabs(now - shown) < step) return false;
        shown = now;
        return true;
    }
};

constexpr float kLowNeed = 0.25f, kLowHealth = 0.6f, kFadeSeconds = 1.2f;

class HudFade final : public Feature {
public:
    HudFade()
        : Feature({.id = "hud_fade",
                   .section = "interface",
                   .title = {"Display fades when quiet", "Интерфейс гаснет в покое"},
                   .help = {"The ring with health and needs fades while nothing in it changes, and is back at once when something does",
                            "Кольцо здоровья и нужд гаснет, пока в нём ничего не меняется, и сразу возвращается, когда есть новости"},
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready},
                   .yields = {compat::kHideHud}}) {}

    Option<float> delay{this, "delay_s", 6, 2, 30, {"Fades after, seconds", "Гаснет через, секунд"}, 1};
    Option<int> rest{this, "rest_percent", 15, 0, 80, {"What stays visible, %", "Сколько остаётся видно, %"}, 5};

    void Tick(const Frame& frame) override {
        Obj* gui = gui_.Get();
        Obj* picture = picture_.Get();
        if (!unity::Alive(gui) || !unity::Alive(picture)) {
            if (frame.now < search_) return;
            search_ = frame.now + 2;
            if (!Find()) return;
            gui = gui_.Get();
            picture = picture_.Get();
            quietSince_ = frame.now;
        }
        if (News(gui) || frame.inInventory || frame.paused) quietSince_ = frame.now;
        const float goal = frame.now - quietSince_ < delay ? 1 : static_cast<float>(rest) / 100;
        const float before = share_;
        share_ = goal > share_ ? goal : std::max(goal, share_ - frame.dt / kFadeSeconds);
        if (share_ == before && share_ == written_) return;  // the picture's colour is the game's alone
        written_ = share_;
        Color color = ui::GraphicColor(picture);
        alpha_.Update(color.a, [this](float base) { return base * share_; },
                      [&](float a) {
                          color.a = a;
                          ui::SetGraphicColor(picture, color);
                      });
    }

    void Reset() override {
        if (Obj* picture = unity::OrNull(picture_.Get())) {
            Color color = ui::GraphicColor(picture);
            alpha_.Restore(color.a, [&](float a) {
                color.a = a;
                ui::SetGraphicColor(picture, color);
            });
        }
        alpha_.Forget();
        gui_.Reset();
        picture_.Reset();
        watched_ = {};
        armour_ = {};
        strength_ = -1;
        share_ = written_ = 1;
        search_ = 0;
        looks_ = 0;
    }

private:
    bool Find() {
        alpha_.Forget();
        share_ = written_ = 1;
        Obj* top = ui::GameUi();
        if (!top) return false;
        Obj* place = unity::FindChild(top, kGui);
        Obj* at = unity::FindChild(top, kPicture);
        Obj* gui = unity::Alive(place) ? unity::GetComponent(place, VitalsGui) : nullptr;
        Obj* picture = unity::Alive(at) ? unity::GetComponent(at, ui::RawImageClass()) : nullptr;
        if (!gui || !picture) {
            if (++looks_ == 5) LOGW("hud_fade: the ring was not found; the display stays as it is");
            return false;
        }
        gui_.Set(gui);
        picture_.Set(picture);
        LOGI("hud_fade: the ring fades to %d%% after %.0f s without news", static_cast<int>(rest),
             static_cast<float>(delay));
        return true;
    }

    bool News(Obj* gui) {
        const float health = Health.Get(gui), energy = Energy.Get(gui), vitality = Vitality.Get(gui);
        const float needs[] = {Fullness.Get(gui), Rested.Get(gui), Hydration.Get(gui)};
        bool news = watched_[0].News(health, 0.01f);
        news |= watched_[1].News(vitality, 0.05f);
        for (size_t i = 0; i < 3; ++i) news |= watched_[2 + i].News(needs[i], 0.05f);
        news |= armour_.News(ArmourPoints(Armour.Get(gui)), 0.5f);
        const int32_t strength = Strength.Get(gui);
        news |= strength != strength_;
        strength_ = strength;
        // Energy comes back up to the vitality and no further.
        const bool tired = energy < std::min(vitality, 1.0f) * 0.93f;
        const bool needy = std::any_of(std::begin(needs), std::end(needs), [](float v) { return v < kLowNeed; });
        return news || tired || needy || health < kLowHealth || Sneaking.Get(gui) ||
               Cold.Get(gui) > LeastCold.Get(gui) || Sickness.Get(gui) > LeastSickness.Get(gui);
    }

    static float ArmourPoints(Obj* system) {
        if (!unity::Alive(system)) return 0;
        float sum = 0;
        for (Obj* slot : unity::ListItems(ArmourSlots.Get(system)))
            if (slot) sum += std::max(0.0f, ArmourLeft.Get(slot));
        return sum;
    }

    ManagedRef gui_, picture_;
    Borrowed<float> alpha_;
    std::array<Watched, 5> watched_;
    Watched armour_;
    int32_t strength_ = -1;
    float share_ = 1, written_ = 1;
    double quietSince_ = 0, search_ = 0;
    int looks_ = 0;
};

SC_FEATURE(HudFade);

}  // namespace
}  // namespace sc
