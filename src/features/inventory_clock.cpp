// The day and the time above the open inventory, in the game's lettering. The
// game shows them on the GPS only, which one does not have at first, and which
// goes back into the bag when the bag is opened.
#include <cmath>
#include <cstdio>

#include "feature.h"
#include "settings.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("inventory_clock");
SC_CLASS(Hud, "", "HudGui");
SC_FIELD(HudInstance, Hud, "static HudGui _instance", Obj*);
SC_FIELD(Recipes, Hud, "UnityEngine.RectTransform _availableRecipesView", Obj*);  // belongs to the inventory
SC_CLASS(Tracker, "Sons.Gameplay.GPS", "GPSTrackerSystem");
SC_METHOD(Day, Tracker, "static System.Int32 GetDaysSurvived()", int32_t());  // the number on the GPS
SC_CLASS(Canvas, "UnityEngine", "Canvas");
SC_CLASS(RectTransform, "UnityEngine", "RectTransform");
SC_CLASS(TmpText, "TMPro", "TMP_Text");
SC_CLASS(TmpUgui, "TMPro", "TextMeshProUGUI");
SC_METHOD(GetFont, TmpText, "TMPro.TMP_FontAsset get_font()", Obj*(Obj*));
SC_METHOD(SetFont, TmpText, "System.Void set_font(TMPro.TMP_FontAsset)", void(Obj*, Obj*));

constexpr float kFade = 0.25f, kSize = 26, kFromTop = 26;
constexpr Color kPaper{0.96f, 0.94f, 0.88f, 0.85f}, kShadow{0, 0, 0, 0.85f};

class InventoryClock final : public Feature {
public:
    InventoryClock()
        : Feature({.id = "inventory_clock",
                   .section = "interface",
                   .kind = Kind::kLocal,
                   .title = {"Clock in the inventory", "Часы в инвентаре"},
                   .help = {"The day and the time stand above the open inventory, as the GPS shows them",
                            "Над открытым инвентарём видны день и время, те же, что на GPS"},
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready}}) {}

    Option<bool> time{this, "time", true, {"The time too, not only the day", "Не только день, но и время"}};

    void Tick(const Frame& frame) override {
        const bool show = frame.inInventory && !frame.paused;
        if (!show && alpha_ <= 0) return;
        if (show && !unity::Alive(words_.Get())) {
            if (frame.now < next_) return;
            next_ = frame.now + 2;
            if (!Create()) {
                LOG_LIMITED(Warn, 1, "inventory_clock: the inventory has no text to copy");
                return;
            }
        }
        if (!unity::Alive(words_.Get()) || !unity::Alive(shadow_.Get())) return;
        if (show) Say(frame);
        const float alpha = Clamp01(alpha_ + (show ? frame.dt : -frame.dt) / kFade);
        if (alpha == alpha_) return;
        if ((alpha > 0) != (alpha_ > 0)) unity::SetActive(group_.Get(), alpha > 0);
        alpha_ = alpha;
        Paint(shadow_.Get(), kShadow);
        Paint(words_.Get(), kPaper);
    }

    void Reset() override {
        group_.Destroy();
        words_.Reset();
        shadow_.Reset();
        minute_ = -1;
        alpha_ = 0;
        next_ = 0;
    }

private:
    bool Create() {
        Obj* hud = HudInstance.Get();
        Obj* recipes = unity::Alive(hud) ? unity::OrNull(Recipes.Get(hud)) : nullptr;
        Obj* pattern = recipes ? unity::GetComponentInChildren(recipes, TmpText, true) : nullptr;
        if (!pattern && recipes) pattern = unity::GetComponentInChildren(hud, TmpText, true);
        Obj* canvas = recipes ? unity::GetComponentInParent(recipes, Canvas) : nullptr;
        if (!pattern || !canvas) return false;
        Obj* go = group_.Create("sotf-complete clock", unity::TransformOf(canvas));
        unity::SetActive(go, false);
        unity::SetLayer(go, unity::Layer(canvas));
        // A rectangle over the whole canvas; the words hang from its top.
        Obj* sheet = unity::AddComponent(go, RectTransform);
        if (!sheet) return group_.Destroy(), false;
        ui::SetPlace(sheet, {{0, 0}, {1, 1}, {0.5f, 0.5f}, {0, 0}, {0, 0}});
        shadow_.Set(Label(sheet, pattern, {1.5f, -1.5f}));
        words_.Set(Label(sheet, pattern, {0, 0}));
        minute_ = -1;
        alpha_ = 0;
        if (!shadow_.Get() || !words_.Get()) return group_.Destroy(), false;
        LOGI("inventory_clock: ready");
        return true;
    }

    static Obj* Label(Obj* sheet, Obj* pattern, Vec2 aside) {
        Obj* place = ui::AddGroup(sheet, "words");
        Obj* label = place ? unity::AddComponent(place, TmpUgui) : nullptr;
        if (!label) return nullptr;
        ui::SetPlace(unity::TransformOf(place), {{0.5f, 1}, {0.5f, 1}, {0.5f, 1}, {aside.x, aside.y - kFromTop}, {700, 40}});
        SetFont(label, GetFont(pattern));
        ui::SetFontSize(label, kSize);
        ui::SetAlignment(label, ui::Align::kCenter);
        ui::SetWrapping(label, false);
        ui::SetRaycastTarget(label, false);
        return label;
    }

    void Say(const Frame& frame) {
        const int32_t day = Day();
        const int minute = static_cast<int>(frame.hour * 60) % (24 * 60);
        const int now = day * 24 * 60 + (time ? minute : 0);
        if (now == minute_) return;
        minute_ = now;
        ui::FollowGameLanguage(frame.now);
        char text[80];
        int n = std::snprintf(text, sizeof(text), settings::Say({"Day %d", "День %d"}), day);
        if (time) std::snprintf(text + n, sizeof(text) - static_cast<size_t>(n), ", %02d:%02d", minute / 60, minute % 60);
        unity::SetText(shadow_.Get(), text);
        unity::SetText(words_.Get(), text);
    }

    void Paint(Obj* label, Color c) {
        c.a *= alpha_;
        ui::SetTextColor(label, c);
    }

    unity::OwnObject group_;
    ManagedRef words_, shadow_;
    int minute_ = -1;  // that is written there
    float alpha_ = 0;
    double next_ = 0;
};
SC_FEATURE(InventoryClock);

}  // namespace
}  // namespace sc
