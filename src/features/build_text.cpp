#include "build_text.h"

#include <algorithm>
#include <cmath>

#include "bind.h"
#include "log.h"
#include "ui_kit.h"

namespace sc::build {
namespace {

SC_BINDINGS("building: text");
SC_CLASS(HudGui, "", "HudGui");
SC_METHOD(Hud, HudGui, "static HudGui get_Instance()", Obj*());
SC_FIELD(MessageView, HudGui, "UnityEngine.GameObject _generalMessageView", Obj*);
SC_CLASS(Canvas, "UnityEngine", "Canvas");
SC_CLASS(TmpText, "TMPro", "TMP_Text");
SC_CLASS(TmpUgui, "TMPro", "TextMeshProUGUI");
SC_METHOD(GetFont, TmpText, "TMPro.TMP_FontAsset get_font()", Obj*(Obj*));
SC_METHOD(SetFont, TmpText, "System.Void set_font(TMPro.TMP_FontAsset)", void(Obj*, Obj*));
SC_VIRTUAL(GetFontMaterial, TmpText, "UnityEngine.Material get_fontSharedMaterial()", Obj*(Obj*));
SC_VIRTUAL(SetFontMaterial, TmpText, "System.Void set_fontSharedMaterial(UnityEngine.Material)", void(Obj*, Obj*));
SC_METHOD(GetFontSize, TmpText, "System.Single get_fontSize()", float(Obj*));
SC_METHOD(SetFontSize, TmpText, "System.Void set_fontSize(System.Single)", void(Obj*, float));
SC_VIRTUAL(SetColor, TmpText, "System.Void set_color(UnityEngine.Color)", void(Obj*, Color));
SC_METHOD(SetAlignment, TmpText, "System.Void set_alignment(TMPro.TextAlignmentOptions)", void(Obj*, int32_t));
SC_ENUM(kTop, "TMPro.TextAlignmentOptions.Top", 258);
SC_METHOD(SetWrapping, TmpText, "System.Void set_enableWordWrapping(System.Boolean)", void(Obj*, bool));
SC_METHOD(TextWidth, TmpText, "System.Single get_preferredWidth()", float(Obj*));
SC_METHOD(TextHeight, TmpText, "System.Single get_preferredHeight()", float(Obj*));
SC_CLASS(Texture2D, "UnityEngine", "Texture2D");
SC_METHOD(White, Texture2D, "static UnityEngine.Texture2D get_whiteTexture()", Obj*());
SC_CLASS(Graphic, "UnityEngine.UI", "Graphic");
SC_VIRTUAL(SetRaycastTarget, Graphic, "System.Void set_raycastTarget(System.Boolean)", void(Obj*, bool));
SC_CLASS(RectTransform, "UnityEngine", "RectTransform");
SC_METHOD(SetAnchorMin, RectTransform, "System.Void set_anchorMin(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(SetAnchorMax, RectTransform, "System.Void set_anchorMax(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(SetPivot, RectTransform, "System.Void set_pivot(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(SetPosition, RectTransform, "System.Void set_anchoredPosition(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(SetSize, RectTransform, "System.Void set_sizeDelta(UnityEngine.Vector2)", void(Obj*, Vec2));

constexpr float kBelow = 90;       // units of the interface under the crosshair, clear of the game's key icons
constexpr float kRow = 50;         // units from one line to the next
constexpr float kSide = 14, kAbove = 4;  // the ground reaches this far beyond the words
constexpr float kDark = 0.55f;     // the ground, as that of the subtitles
constexpr double kAgain = 2.0;
constexpr Color kPaper{0.96f, 0.94f, 0.88f, 1};
// What stands where on the ground, from back to front.
struct Look {
    const char* name;
    Vec2 aside;
    Color color;
};
constexpr Look kLooks[] = {{"sotf-complete reason shadow", {1.6f, -1.6f}, {0, 0, 0, 0.9f}},
                           {"sotf-complete reason", {0, 0}, kPaper}};

// Whose words stand in a row, and when they were last shown.
struct Row {
    const CrosshairText* who = nullptr;
    double when = 0;
};
Row g_rows[4];
constexpr double kStale = 0.5;  // s: a feature that has stopped without a word

}  // namespace

bool TextReady(std::string* error) { return ui::Ready(error) && sc_bindings.Resolve(error); }

bool CrosshairText::Whole() {
    return std::all_of(std::begin(copies_), std::end(copies_), [](Copy& c) { return unity::Alive(c.label.Get()); });
}

bool CrosshairText::Create() {
    Destroy();  // what is left of the last one
    Obj* hud = unity::OrNull(Hud());
    Obj* view = hud ? unity::OrNull(MessageView.Get(hud)) : nullptr;
    Obj* pattern = view ? unity::GetComponentInChildren(view, TmpText, true) : nullptr;
    if (!pattern && hud) pattern = unity::GetComponentInChildren(hud, TmpText, true);
    Obj* canvas = view ? unity::GetComponentInParent(view, Canvas) : nullptr;
    if (!canvas && hud) canvas = unity::GetComponentInParent(hud, Canvas);
    if (!canvas && hud) canvas = unity::GetComponentInChildren(hud, Canvas);
    if (!pattern || !canvas) return false;

    // One is drawn over the other in the order they are made. The words can do
    // without the ground.
    if (Obj* ground = ui::AddCutout(unity::TransformOf(canvas), "sotf-complete reason ground", White(), {0, 0, 1, 1}, {0, 0, 0, 0})) {
        ground_.Set(ground);
        unity::SetActive(ground, false);
        unity::SetLayer(ground, unity::Layer(canvas));
    }
    for (size_t i = 0; i < std::size(kLooks); ++i) {
        Copy& copy = copies_[i];
        Obj* go = copy.object.Create(kLooks[i].name, unity::TransformOf(canvas));
        unity::SetActive(go, false);
        unity::SetLayer(go, unity::Layer(canvas));
        // Unity puts the RectTransform in the place of the object's Transform, so
        // the one the object knows is of no more use.
        Obj* rect = unity::AddComponent(go, RectTransform);
        Obj* label = unity::AddComponent(go, TmpUgui);
        if (!label || !rect) {
            Destroy();
            return false;
        }
        copy.label.Set(label);
        SetFont(label, GetFont(pattern));
        SetFontMaterial(label, GetFontMaterial(pattern));
        SetFontSize(label, std::clamp(GetFontSize(pattern), 24.0f, 32.0f));
        SetAlignment(label, kTop);
        SetWrapping(label, false);
        SetRaycastTarget(label, false);
        SetAnchorMin(rect, {0.5f, 0.5f});
        SetAnchorMax(rect, {0.5f, 0.5f});
        SetPivot(rect, {0.5f, 1});
        SetSize(rect, {900, 60});
    }
    return true;
}

void CrosshairText::LayGround() {
    Obj* ground = unity::OrNull(ground_.Get());
    if (!ground) return;
    Obj* words = copies_[std::size(kLooks) - 1].label.Get();
    ui::Place place;
    place.anchorMin = place.anchorMax = {0.5f, 0.5f};
    place.pivot = {0.5f, 1};
    place.position = {0, kAbove - kBelow - kRow * static_cast<float>(std::max(at_, 0))};
    place.size = {TextWidth(words) + 2 * kSide, TextHeight(words) + 2 * kAbove};
    ui::SetPlace(unity::TransformOf(ground), place);
}

void CrosshairText::TakeRow(double now) {
    if (at_ >= 0 && g_rows[at_].who == this) {  // it does not jump while it can be read
        g_rows[at_].when = now;
        return;
    }
    int row = row_;
    const auto taken = [&](const Row& r) { return r.who && r.who != this && std::fabs(now - r.when) < kStale; };
    while (row + 1 < static_cast<int>(std::size(g_rows)) && taken(g_rows[row])) ++row;
    g_rows[row] = {this, now};
    at_ = row;
    for (size_t i = 0; i < std::size(kLooks); ++i)
        SetPosition(unity::GetComponent(copies_[i].object.Get(), RectTransform),
                    {kLooks[i].aside.x, kLooks[i].aside.y - kBelow - kRow * static_cast<float>(row)});
}
void CrosshairText::LeaveRow() {
    if (at_ >= 0 && g_rows[at_].who == this) g_rows[at_] = {};
    at_ = -1;
}

bool CrosshairText::Show(const std::string& text, float alpha, double now) {
    if (!Whole()) {
        if (alpha <= 0) return true;
        if (now < next_) return false;
        const bool made = Create();
        next_ = now + kAgain;
        if (!made) {
            LOG_LIMITED(Warn, 1, "building: the game's interface has no text to copy, no reasons are shown");
            return false;
        }
    }
    const int before = at_;
    alpha > 0 ? TakeRow(now) : LeaveRow();
    bool lay = alpha > 0 && (at_ != before || alpha_ <= 0);
    if (alpha > 0 && text != shown_) {
        for (Copy& c : copies_) unity::SetText(c.label.Get(), text);
        shown_ = text;
        lay = true;
    }
    if (std::fabs(alpha - alpha_) > 0.004f || (alpha <= 0) != (alpha_ <= 0)) {
        for (size_t i = 0; i < std::size(kLooks); ++i) {
            const Color& c = kLooks[i].color;
            if (alpha > 0) SetColor(copies_[i].label.Get(), {c.r, c.g, c.b, c.a * alpha});
            if ((alpha > 0) != (alpha_ > 0)) unity::SetActive(copies_[i].object.Get(), alpha > 0);
        }
        if (Obj* ground = unity::OrNull(ground_.Get())) {
            if (alpha > 0) ui::SetGraphicColor(unity::GetComponent(ground, ui::RawImageClass()), {0, 0, 0, kDark * alpha});
            if ((alpha > 0) != (alpha_ > 0)) unity::SetActive(ground, alpha > 0);
        }
        alpha_ = alpha;
    }
    if (lay) LayGround();  // last: the words are measured once their object is awake
    return true;
}

void CrosshairText::Destroy() {
    for (Copy& c : copies_) {
        c.object.Destroy();
        c.label.Reset();
    }
    if (Obj* ground = unity::OrNull(ground_.Get())) unity::Destroy(ground);
    ground_.Reset();
    LeaveRow();
    shown_.clear();
    alpha_ = -1;
    next_ = 0;
}

}  // namespace sc::build
