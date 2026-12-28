#include "build_text.h"

#include <algorithm>
#include <cmath>

#include "bind.h"
#include "log.h"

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
SC_CLASS(Graphic, "UnityEngine.UI", "Graphic");
SC_VIRTUAL(SetRaycastTarget, Graphic, "System.Void set_raycastTarget(System.Boolean)", void(Obj*, bool));
SC_CLASS(RectTransform, "UnityEngine", "RectTransform");
SC_METHOD(SetAnchorMin, RectTransform, "System.Void set_anchorMin(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(SetAnchorMax, RectTransform, "System.Void set_anchorMax(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(SetPivot, RectTransform, "System.Void set_pivot(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(SetPosition, RectTransform, "System.Void set_anchoredPosition(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(SetSize, RectTransform, "System.Void set_sizeDelta(UnityEngine.Vector2)", void(Obj*, Vec2));

constexpr float kBelow = 90;       // units of the interface under the crosshair, clear of the game's key icons
constexpr float kRow = 34;         // units from one line to the next
constexpr double kAgain = 2.0;
constexpr Color kPaper{0.96f, 0.94f, 0.88f, 1};
// What stands where, from back to front: two shadows around the words, so that
// they can be read on bright leaves and on snow.
struct Look {
    const char* name;
    Vec2 aside;
    Color color;
};
constexpr Look kLooks[] = {{"sotf-complete reason shadow", {1.6f, -1.6f}, {0, 0, 0, 0.9f}},
                           {"sotf-complete reason shadow", {-1.0f, 1.0f}, {0, 0, 0, 0.7f}},
                           {"sotf-complete reason", {0, 0}, kPaper}};

// Whose words stand in a row, and when they were last shown.
struct Row {
    const CrosshairText* who = nullptr;
    double when = 0;
};
Row g_rows[4];
constexpr double kStale = 0.5;  // s: a feature that has stopped without a word

}  // namespace

bool TextReady(std::string* error) { return unity::Ready(error) && sc_bindings.Resolve(error); }

bool CrosshairText::Create() {
    Obj* hud = unity::OrNull(Hud());
    Obj* view = hud ? unity::OrNull(MessageView.Get(hud)) : nullptr;
    Obj* pattern = view ? unity::GetComponentInChildren(view, TmpText, true) : nullptr;
    if (!pattern && hud) pattern = unity::GetComponentInChildren(hud, TmpText, true);
    Obj* canvas = view ? unity::GetComponentInParent(view, Canvas) : nullptr;
    if (!canvas && hud) canvas = unity::GetComponentInParent(hud, Canvas);
    if (!canvas && hud) canvas = unity::GetComponentInChildren(hud, Canvas);
    if (!pattern || !canvas) return false;

    for (size_t i = 0; i < std::size(kLooks); ++i) {  // the last one is drawn on top
        Copy& copy = copies_[i];
        Obj* go = copy.object.Create(kLooks[i].name, unity::TransformOf(canvas));
        unity::SetActive(go, false);
        unity::SetLayer(go, unity::Layer(canvas));
        // Unity puts the RectTransform in the place of the object's Transform, so
        // the one the object knows is of no more use.
        Obj* rect = unity::AddComponent(go, RectTransform);
        Obj* label = unity::AddComponent(go, TmpUgui);
        if (!label || !rect) {
            for (Copy& c : copies_) c.object.Destroy();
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
    shown_.clear();
    alpha_ = -1;
    LeaveRow();
    return true;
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
    if (!std::all_of(std::begin(copies_), std::end(copies_), [](Copy& c) { return unity::Alive(c.label.Get()); })) {
        if (alpha <= 0) return true;
        if (now < next_) return false;
        next_ = now + kAgain;
        if (!Create()) {
            LOG_LIMITED(Warn, 1, "building: the game's interface has no text to copy, no reasons are shown");
            return false;
        }
    }
    alpha > 0 ? TakeRow(now) : LeaveRow();
    if (alpha > 0 && text != shown_) {
        for (Copy& c : copies_) unity::SetText(c.label.Get(), text);
        shown_ = text;
    }
    if (std::fabs(alpha - alpha_) > 0.004f || (alpha <= 0) != (alpha_ <= 0)) {
        for (size_t i = 0; i < std::size(kLooks); ++i) {
            const Color& c = kLooks[i].color;
            if (alpha > 0) SetColor(copies_[i].label.Get(), {c.r, c.g, c.b, c.a * alpha});
            if ((alpha > 0) != (alpha_ > 0)) unity::SetActive(copies_[i].object.Get(), alpha > 0);
        }
        alpha_ = alpha;
    }
    return true;
}

void CrosshairText::Destroy() {
    for (Copy& c : copies_) {
        c.object.Destroy();
        c.label.Reset();
    }
    LeaveRow();
    shown_.clear();
    alpha_ = -1;
    next_ = 0;
}

}  // namespace sc::build
