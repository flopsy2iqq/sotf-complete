#include "ui_kit.h"

#include <algorithm>
#include <cstring>

#include "settings.h"

namespace sc {

struct SceneHandle {
    int32_t handle;
};
SC_VALUE_TYPE(SceneHandle, "UnityEngine.SceneManagement.Scene", 4);
struct LocaleIdentifier {
    void* code;     // System.String
    void* culture;  // System.Globalization.CultureInfo
};
SC_VALUE_TYPE(LocaleIdentifier, "UnityEngine.Localization.LocaleIdentifier", 16);

namespace ui {
namespace {

SC_BINDINGS("interface: ui_kit");

SC_CLASS(Object, "UnityEngine", "Object");
SC_METHOD(DestroyImmediate, Object, "static System.Void DestroyImmediate(UnityEngine.Object)", void(Obj*));
SC_CLASS(GameObject, "UnityEngine", "GameObject");
SC_METHOD(NewGameObject, GameObject, "System.Void .ctor(System.String)", void(Obj*, Obj*));
SC_METHOD(GoActiveSelf, GameObject, "System.Boolean get_activeSelf()", bool(Obj*));

SC_CLASS(Transform, "UnityEngine", "Transform");
SC_METHOD(GetSiblingIndex, Transform, "System.Int32 GetSiblingIndex()", int32_t(Obj*));
SC_METHOD(PutSiblingIndex, Transform, "System.Void SetSiblingIndex(System.Int32)", void(Obj*, int32_t));
SC_CLASS(RectTransform, "UnityEngine", "RectTransform");
SC_METHOD(GetRect, RectTransform, "UnityEngine.Rect get_rect()", Rect(Obj*));
SC_METHOD(GetAnchorMin, RectTransform, "UnityEngine.Vector2 get_anchorMin()", Vec2(Obj*));
SC_METHOD(PutAnchorMin, RectTransform, "System.Void set_anchorMin(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(GetAnchorMax, RectTransform, "UnityEngine.Vector2 get_anchorMax()", Vec2(Obj*));
SC_METHOD(PutAnchorMax, RectTransform, "System.Void set_anchorMax(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(GetPivot, RectTransform, "UnityEngine.Vector2 get_pivot()", Vec2(Obj*));
SC_METHOD(PutPivot, RectTransform, "System.Void set_pivot(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(GetAnchored, RectTransform, "UnityEngine.Vector2 get_anchoredPosition()", Vec2(Obj*));
SC_METHOD(PutAnchored, RectTransform, "System.Void set_anchoredPosition(UnityEngine.Vector2)", void(Obj*, Vec2));
SC_METHOD(GetSizeDelta, RectTransform, "UnityEngine.Vector2 get_sizeDelta()", Vec2(Obj*));
SC_METHOD(PutSizeDelta, RectTransform, "System.Void set_sizeDelta(UnityEngine.Vector2)", void(Obj*, Vec2));

// Unity's components that write the game's translated words into a text.
SC_CLASS(Translator, "UnityEngine.Localization.Components", "LocalizeStringEvent");
SC_CLASS(VariantTranslator, "UnityEngine.Localization.PropertyVariants", "GameObjectLocalizer");

SC_CLASS(Text, "TMPro", "TMP_Text");
SC_METHOD(GetFontSize, Text, "System.Single get_fontSize()", float(Obj*));
SC_METHOD(PutFontSize, Text, "System.Void set_fontSize(System.Single)", void(Obj*, float));
SC_METHOD(PutAutoSize, Text, "System.Void set_enableAutoSizing(System.Boolean)", void(Obj*, bool));
SC_METHOD(PutWrapping, Text, "System.Void set_enableWordWrapping(System.Boolean)", void(Obj*, bool));
SC_METHOD(PutAlignment, Text, "System.Void set_alignment(TMPro.TextAlignmentOptions)", void(Obj*, int32_t));
SC_ENUM(kAlignLeft, "TMPro.TextAlignmentOptions.Left", 513);
SC_ENUM(kAlignCenter, "TMPro.TextAlignmentOptions.Center", 514);
SC_ENUM(kAlignRight, "TMPro.TextAlignmentOptions.Right", 516);

SC_CLASS(Graphic, "UnityEngine.UI", "Graphic");
SC_VIRTUAL(GetColor_, Graphic, "UnityEngine.Color get_color()", Color(Obj*));
SC_VIRTUAL(PutColor_, Graphic, "System.Void set_color(UnityEngine.Color)", void(Obj*, Color));
SC_METHOD(PutRaycastTarget, Graphic, "System.Void set_raycastTarget(System.Boolean)", void(Obj*, bool));
SC_CLASS(Image, "UnityEngine.UI", "Image");
SC_METHOD(GetSprite, Image, "UnityEngine.Sprite get_sprite()", Obj*(Obj*));
SC_FIELD(FillAmount, Image, "System.Single m_FillAmount", float);
SC_CLASS(RectMask, "UnityEngine.UI", "RectMask2D");
SC_CLASS(Sprite, "UnityEngine", "Sprite");
SC_METHOD(GetSpriteTexture, Sprite, "UnityEngine.Texture2D get_texture()", Obj*(Obj*));
SC_METHOD(GetSpriteRect, Sprite, "UnityEngine.Rect get_rect()", Rect(Obj*));
SC_CLASS(RawImage, "UnityEngine.UI", "RawImage");
SC_METHOD(PutTexture, RawImage, "System.Void set_texture(UnityEngine.Texture)", void(Obj*, Obj*));
SC_METHOD(PutUvRect, RawImage, "System.Void set_uvRect(UnityEngine.Rect)", void(Obj*, Rect));

SC_CLASS(Selectable, "UnityEngine.UI", "Selectable");
SC_METHOD(PutInteractable, Selectable, "System.Void set_interactable(System.Boolean)", void(Obj*, bool));

SC_CLASS(Dropdown, "TMPro", "TMP_Dropdown");
SC_FIELD(DropdownValue, Dropdown, "System.Int32 m_Value", int32_t);
SC_METHOD(DropdownSet, Dropdown, "System.Void SetValueWithoutNotify(System.Int32)", void(Obj*, int32_t));
SC_METHOD(DropdownClear, Dropdown, "System.Void ClearOptions()", void(Obj*));
SC_METHOD(DropdownAdd, Dropdown, "System.Void AddOptions(System.Collections.Generic.List<System.String>)",
          void(Obj*, Obj*));
SC_METHOD(DropdownRefresh, Dropdown, "System.Void RefreshShownValue()", void(Obj*));
SC_CLASS(String, "System", "String");
SC_CLASS(DropdownRow, "Sons.Gui.Options", "CustomMenuOptionGui");
SC_CLASS_OF_FIELD(StringList, DropdownRow, "System.Collections.Generic.List<System.String> _valueOptions");

SC_CLASS(Slider, "UnityEngine.UI", "Slider");
SC_FIELD(SliderNow, Slider, "System.Single m_Value", float);
SC_METHOD(SliderMin, Slider, "System.Void set_minValue(System.Single)", void(Obj*, float));
SC_METHOD(SliderMax, Slider, "System.Void set_maxValue(System.Single)", void(Obj*, float));
SC_METHOD(SliderWhole, Slider, "System.Void set_wholeNumbers(System.Boolean)", void(Obj*, bool));
SC_VIRTUAL(SliderSet, Slider, "System.Void SetValueWithoutNotify(System.Single)", void(Obj*, float));

SC_CLASS(Button, "UnityEngine.UI", "Button");
SC_FIELD(OnClick, Button, "UnityEngine.UI.Button.ButtonClickedEvent m_OnClick", Obj*);
SC_CLASS(EventBase, "UnityEngine.Events", "UnityEventBase");
SC_FIELD(EventCalls, EventBase, "UnityEngine.Events.PersistentCallGroup m_PersistentCalls", Obj*);
SC_METHOD(CallsChanged, EventBase, "System.Void DirtyPersistentCalls()", void(Obj*));
SC_CLASS(CallGroup, "UnityEngine.Events", "PersistentCallGroup");
SC_FIELD(GroupCalls, CallGroup, "System.Collections.Generic.List<UnityEngine.Events.PersistentCall> m_Calls", Obj*);
SC_CLASS(PersistentCall, "UnityEngine.Events", "PersistentCall");
SC_FIELD(CallMode, PersistentCall, "UnityEngine.Events.PersistentListenerMode m_Mode", int32_t);
SC_FIELD(CallArguments, PersistentCall, "UnityEngine.Events.ArgumentCache m_Arguments", Obj*);
SC_ENUM(kModeObject, "UnityEngine.Events.PersistentListenerMode.Object", 2);
SC_CLASS(ArgumentCache, "UnityEngine.Events", "ArgumentCache");
SC_FIELD(ObjectArgument, ArgumentCache, "UnityEngine.Object m_ObjectArgument", Obj*);

SC_CLASS(Canvas, "UnityEngine", "Canvas");
SC_CLASS(Hud, "", "HudGui");  // sits on PlayerUI
SC_FIELD(HudInstance, Hud, "static HudGui _instance", Obj*);

SC_CLASS(SceneManager, "UnityEngine.SceneManagement", "SceneManager");
SC_METHOD(GetActiveScene, SceneManager, "static UnityEngine.SceneManagement.Scene GetActiveScene()", SceneHandle());

SC_CLASS(LocalizationSettings, "UnityEngine.Localization.Settings", "LocalizationSettings");
SC_METHOD(HasLocalization, LocalizationSettings, "static System.Boolean get_HasSettings()", bool());
SC_METHOD(SelectedLocale, LocalizationSettings, "static UnityEngine.Localization.Locale get_SelectedLocale()", Obj*());
SC_CLASS(Locale, "UnityEngine.Localization", "Locale");
SC_FIELD(LocaleName, Locale, "UnityEngine.Localization.LocaleIdentifier m_Identifier", LocaleIdentifier);

const Il2CppApi& Api() { return Il2CppApi::Get(); }

// Where List<T> keeps its array and its count.
struct ListParts {
    Obj** items;
    int32_t* size;
};
ListParts PartsOf(Obj* list) {
    const auto offset = [list](const char* name) {
        std::string why;
        const int at = Api().FieldOffset(Api().ClassOf(list), name, nullptr, &why);
        if (at < 0) throw std::runtime_error("a list without " + std::string(name) + ": " + why);
        return reinterpret_cast<uint8_t*>(list) + at;
    };
    return {reinterpret_cast<Obj**>(offset("_items")), reinterpret_cast<int32_t*>(offset("_size"))};
}

}  // namespace

bool Ready(std::string* error) { return sc_bindings.Resolve(error); }

// ---- Rectangles

Place PlaceOf(Obj* rt) {
    if (!unity::Alive(rt)) return {};
    return {GetAnchorMin(rt), GetAnchorMax(rt), GetPivot(rt), GetAnchored(rt), GetSizeDelta(rt)};
}

void SetPlace(Obj* rt, const Place& place) {
    if (!unity::Alive(rt)) return;
    PutAnchorMin(rt, place.anchorMin);
    PutAnchorMax(rt, place.anchorMax);
    PutPivot(rt, place.pivot);
    PutSizeDelta(rt, place.size);
    PutAnchored(rt, place.position);
}

Rect RectOf(Obj* rt) { return unity::Alive(rt) ? GetRect(rt) : Rect{}; }
int32_t SiblingIndex(Obj* transform) { return unity::Alive(transform) ? GetSiblingIndex(transform) : 0; }
void SetSiblingIndex(Obj* transform, int32_t index) {
    if (unity::Alive(transform)) PutSiblingIndex(transform, index);
}
bool ActiveSelf(Obj* of) {
    Obj* go = unity::GameObjectOf(of);
    return unity::Alive(go) && GoActiveSelf(go);
}
void DestroyNow(Obj* object) {
    if (unity::Alive(object)) DestroyImmediate(object);
}

// ---- Copies

Obj* Nursery::Holder() {
    if (!holder_) unity::SetActive(holder_.Create("sotf-complete copies"), false);
    return holder_.Transform();
}

Obj* Nursery::Clone(Obj* gameObject, Obj* parentTransform) {
    Obj* from = unity::GameObjectOf(gameObject);
    if (!unity::Alive(from) || !unity::Alive(parentTransform)) return nullptr;
    Obj* made = unity::Instantiate(from, Holder());
    if (!unity::Alive(made)) return nullptr;
    unity::SetActive(made, false);
    for (const ClassRef* translator : {&Translator, &VariantTranslator})
        for (Obj* part : unity::GetComponentsInChildren(made, *translator, true)) DestroyNow(part);
    unity::SetParent(unity::TransformOf(made), parentTransform, false);
    return made;
}

void Nursery::Store(Obj* gameObject) {
    if (unity::Alive(gameObject)) unity::SetParent(unity::TransformOf(gameObject), Holder(), false);
}

void Nursery::Destroy() { holder_.Destroy(); }

// ---- Texts

void SetTextIfChanged(Obj* tmpText, std::string* shown, const std::string& text) {
    if (*shown == text || !unity::Alive(tmpText)) return;
    *shown = text;
    unity::SetText(tmpText, text);
}
void SetFontSize(Obj* t, float size) {
    if (!unity::Alive(t)) return;
    PutAutoSize(t, false);
    PutFontSize(t, size);
}
float FontSize(Obj* t) { return unity::Alive(t) ? GetFontSize(t) : 0; }
void SetTextColor(Obj* t, Color color) { SetGraphicColor(t, color); }
Color TextColor(Obj* t) { return GraphicColor(t); }
void SetWrapping(Obj* t, bool on) {
    if (unity::Alive(t)) PutWrapping(t, on);
}
void SetAlignment(Obj* t, Align align) {
    if (unity::Alive(t))
        PutAlignment(t, align == Align::kLeft ? kAlignLeft : align == Align::kRight ? kAlignRight : kAlignCenter);
}

// ---- Dropdowns

void SetChoices(Obj* dropdown, const std::vector<std::string>& names, int value) {
    if (!unity::Alive(dropdown)) return;
    // A List<string> without its constructor: that would only give it an empty
    // array, and this one gets its own.
    ManagedRef list, array;
    list.Set(Api().NewObject(StringList.Get()));
    array.Set(Api().NewArray(String.Get(), names.size()));
    for (size_t i = 0; i < names.size(); ++i)
        Api().WriteReference(array.Get(), reinterpret_cast<Obj**>(Api().ArrayData(array.Get())) + i,
                             Api().NewString(names[i].c_str()));
    const ListParts parts = PartsOf(list.Get());
    Api().WriteReference(list.Get(), parts.items, array.Get());
    *parts.size = static_cast<int32_t>(names.size());
    DropdownClear(dropdown);
    DropdownAdd(dropdown, list.Get());
    SetChoice(dropdown, value);
}
int ChoiceOf(Obj* dropdown) { return DropdownValue.Get(dropdown); }
void SetChoice(Obj* dropdown, int value) {
    if (!unity::Alive(dropdown)) return;
    DropdownSet(dropdown, value);
    DropdownRefresh(dropdown);
}

// ---- Sliders

void SetSlider(Obj* slider, float min, float max, float value) {
    if (!unity::Alive(slider)) return;
    // The ends clamp the value and tell its listeners; there are none in a copy
    // whose LinkSliderToText is off.
    SliderWhole(slider, false);
    SliderMax(slider, std::max(min + 1e-3f, max));
    SliderMin(slider, min);
    SliderSet(slider, value);
}
float SliderValue(Obj* slider) { return SliderNow.Get(slider); }

// ---- Buttons

bool SetClickArgument(Obj* button, Obj* argument) {
    if (!unity::Alive(button)) return false;
    Obj* event = OnClick.Get(button);
    for (Obj* call : unity::ListItems(GroupCalls.Get(EventCalls.Get(event)))) {
        if (!call || CallMode.Get(call) != kModeObject || !CallArguments.Get(call)) continue;
        ObjectArgument.Set(CallArguments.Get(call), argument);
        CallsChanged(event);
        return true;
    }
    return false;
}
void SetInteractable(Obj* selectable, bool on) {
    if (unity::Alive(selectable)) PutInteractable(selectable, on);
}

// ---- Pictures

namespace {
// A GameObject with this component, in the parent's layer.
Obj* AddObject(Obj* parentTransform, const char* name, const ClassRef& component, Obj** made) {
    Obj* go = Api().NewObject(GameObject.Get());
    ManagedRef keep;
    keep.Set(go);
    NewGameObject(go, Api().NewString(name));
    unity::SetLayer(go, unity::Layer(parentTransform));
    *made = unity::AddComponent(go, component);
    unity::SetParent(unity::TransformOf(go), parentTransform, false);
    return go;
}
}  // namespace

Obj* AddGroup(Obj* parentTransform, const char* name) {
    Obj* rect = nullptr;  // takes the place of the plain Transform
    return unity::Alive(parentTransform) ? AddObject(parentTransform, name, RectTransform, &rect) : nullptr;
}

Obj* AddWindow(Obj* parentTransform, const char* name) {
    Obj* mask = nullptr;  // brings a RectTransform
    return unity::Alive(parentTransform) ? AddObject(parentTransform, name, RectMask, &mask) : nullptr;
}

Obj* AddCutout(Obj* parentTransform, const char* name, Obj* texture, Rect uv, Color tint) {
    if (!unity::Alive(parentTransform) || !unity::Alive(texture)) return nullptr;
    Obj* image = nullptr;  // brings a RectTransform and a CanvasRenderer
    Obj* go = AddObject(parentTransform, name, RawImage, &image);
    PutTexture(image, texture);
    PutUvRect(image, uv);
    SetGraphicColor(image, tint);
    SetRaycastTarget(image, false);
    return go;
}
Obj* ImageSprite(Obj* image) { return unity::Alive(image) ? unity::OrNull(GetSprite(image)) : nullptr; }
float ImageFill(Obj* image) { return unity::Alive(image) ? FillAmount.Get(image) : 0; }
Obj* SpriteTexture(Obj* sprite) { return unity::Alive(sprite) ? unity::OrNull(GetSpriteTexture(sprite)) : nullptr; }
Rect SpriteRect(Obj* sprite) { return unity::Alive(sprite) ? GetSpriteRect(sprite) : Rect{}; }
Color GraphicColor(Obj* graphic) { return unity::Alive(graphic) ? GetColor_(graphic) : Color{}; }
void SetGraphicColor(Obj* graphic, Color color) {
    if (unity::Alive(graphic)) PutColor_(graphic, color);
}
void SetRaycastTarget(Obj* graphic, bool on) {
    if (unity::Alive(graphic)) PutRaycastTarget(graphic, on);
}

// ---- Managed lists

void ListAdd(Obj* list, Obj* item, Il2CppClass* element) {
    if (!list || !item) return;
    const auto old = unity::ListItems(list);
    if (std::find(old.begin(), old.end(), item) != old.end()) return;
    const std::vector<Obj*> items(old.begin(), old.end());
    ManagedRef array;
    array.Set(Api().NewArray(element, items.size() + 1));
    auto* to = reinterpret_cast<Obj**>(Api().ArrayData(array.Get()));
    for (size_t i = 0; i < items.size(); ++i) Api().WriteReference(array.Get(), to + i, items[i]);
    Api().WriteReference(array.Get(), to + items.size(), item);
    const ListParts parts = PartsOf(list);
    Api().WriteReference(list, parts.items, array.Get());
    *parts.size = static_cast<int32_t>(items.size()) + 1;
}

void ListRemove(Obj* list, Obj* item) {
    const auto items = unity::ListItems(list);
    const auto at = std::find(items.begin(), items.end(), item);
    if (at == items.end()) return;
    const ListParts parts = PartsOf(list);
    Obj* array = *parts.items;
    for (auto next = at + 1; next != items.end(); ++next) Api().WriteReference(array, &*(next - 1), *next);
    items.back() = nullptr;
    *parts.size = static_cast<int32_t>(items.size()) - 1;
}

void ListClear(Obj* list) {
    if (!list) return;
    const auto items = unity::ListItems(list);
    std::fill(items.begin(), items.end(), nullptr);
    *PartsOf(list).size = 0;
}

// ---- Around

void FollowGameLanguage(double now) {
    static double next = -1;
    if (now >= next - 1 && now < next) return;
    next = now + 1;
    if (!HasLocalization()) return;
    Obj* locale = SelectedLocale();
    if (!unity::Alive(locale)) return;
    settings::SetGameLanguage(Api().StringText(static_cast<Obj*>(LocaleName.Get(locale).code)));
}

int32_t ActiveScene() { return GetActiveScene().handle; }
const ClassRef& TextClass() { return Text; }
Obj* GameUi() {
    Obj* hud = HudInstance.Get();
    return unity::Alive(hud) ? unity::TransformOf(hud) : nullptr;
}

std::vector<Obj*> OnCanvases(const ClassRef& cls) {
    std::vector<Obj*> found;
    const auto add = [&](Obj* component) {
        if (unity::Alive(component) && std::find(found.begin(), found.end(), component) == found.end())
            found.push_back(component);
    };
    for (Obj* canvas : unity::FindAll(Canvas)) {
        if (!unity::Alive(canvas)) continue;
        add(unity::GetComponentInParent(canvas, cls));
        for (Obj* component : unity::GetComponentsInChildren(canvas, cls, true)) add(component);
    }
    return found;
}

Obj* FindOnCanvas(const char* path) {
    for (Obj* canvas : unity::FindAll(Canvas)) {
        if (!unity::Alive(canvas)) continue;
        if (Obj* found = unity::OrNull(unity::FindChild(unity::TransformOf(canvas), path))) return found;
    }
    return nullptr;
}

const ClassRef& ImageClass() { return Image; }
const ClassRef& RawImageClass() { return RawImage; }

}  // namespace ui
}  // namespace sc
