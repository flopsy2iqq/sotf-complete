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
constexpr double kAgain = 2.0;
constexpr Color kPaper{0.93f, 0.90f, 0.83f, 1};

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

    Obj* go = object_.Create("sotf-complete reason", unity::TransformOf(canvas));
    unity::SetActive(go, false);
    unity::SetLayer(go, unity::Layer(canvas));
    // Unity puts the RectTransform in the place of the object's Transform, so
    // the one object_ knows is of no more use.
    Obj* rect = unity::AddComponent(go, RectTransform);
    Obj* label = unity::AddComponent(go, TmpUgui);
    if (!label || !rect) {
        object_.Destroy();
        return false;
    }
    label_.Set(label);
    SetFont(label, GetFont(pattern));
    SetFontMaterial(label, GetFontMaterial(pattern));
    SetFontSize(label, std::clamp(GetFontSize(pattern), 20.0f, 30.0f));
    SetAlignment(label, kTop);
    SetWrapping(label, false);
    SetRaycastTarget(label, false);
    SetAnchorMin(rect, {0.5f, 0.5f});
    SetAnchorMax(rect, {0.5f, 0.5f});
    SetPivot(rect, {0.5f, 1});
    SetSize(rect, {900, 60});
    SetPosition(rect, {0, -kBelow});
    shown_.clear();
    alpha_ = -1;
    return true;
}

bool CrosshairText::Show(const std::string& text, float alpha, double now) {
    if (!unity::Alive(label_.Get())) {
        if (alpha <= 0) return true;
        if (now < next_) return false;
        next_ = now + kAgain;
        if (!Create()) {
            LOG_LIMITED(Warn, 1, "building: the game's interface has no text to copy, no reasons are shown");
            return false;
        }
    }
    Obj* label = label_.Get();
    if (alpha > 0 && text != shown_) {
        unity::SetText(label, text);
        shown_ = text;
    }
    if (std::fabs(alpha - alpha_) > 0.004f || (alpha <= 0) != (alpha_ <= 0)) {
        if (alpha > 0) SetColor(label, {kPaper.r, kPaper.g, kPaper.b, alpha});
        if ((alpha > 0) != (alpha_ > 0)) unity::SetActive(object_.Get(), alpha > 0);
        alpha_ = alpha;
    }
    return true;
}

void CrosshairText::Destroy() {
    object_.Destroy();
    label_.Reset();
    shown_.clear();
    alpha_ = -1;
    next_ = 0;
}

}  // namespace sc::build
