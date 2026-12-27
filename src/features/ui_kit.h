#pragma once
// What the features of the interface share: copying pieces of the game's own
// menus and changing them, without a managed delegate anywhere.
//
// A copy of a piece of the interface brings everything along, also the
// components that write the translated words back into it. So a copy is always
// made under a sleeping object, where nothing of it wakes up, then it is
// cleaned, and only then it is hung where it belongs (Nursery).
//
// All functions run on the main thread and take a missing object calmly, as
// those of unity.h do. None of them is meant for every frame, except where it
// says so.
#include <string>
#include <vector>

#include "bind.h"
#include "types.h"
#include "unity.h"

namespace sc::ui {

// Everything below was found in the game: for FeatureInfo::needs.
bool Ready(std::string* error);

// ---- Rectangles

struct Place {
    Vec2 anchorMin{0.5f, 0.5f}, anchorMax{0.5f, 0.5f}, pivot{0.5f, 0.5f}, position{0, 0}, size{0, 0};
};
Place PlaceOf(Obj* rectTransform);
void SetPlace(Obj* rectTransform, const Place& place);
Rect RectOf(Obj* rectTransform);  // in its own units, after layout
int32_t SiblingIndex(Obj* transform);
void SetSiblingIndex(Obj* transform, int32_t index);
bool ActiveSelf(Obj* of);
// At once, not at the end of the frame. Only for parts of the mod's own copies.
void DestroyNow(Obj* object);

// ---- Copies

class Nursery {
public:
    // A copy of the GameObject under parent, switched off. Nothing of it has
    // run yet, and its translators are gone. nullptr when that failed.
    Obj* Clone(Obj* gameObject, Obj* parentTransform);
    // Keeps a piece of a copy as a pattern for further copies.
    void Store(Obj* gameObject);
    void Destroy();  // with everything stored

private:
    Obj* Holder();
    unity::OwnObject holder_;
};

// ---- Texts, dropdowns, sliders, buttons, pictures

// Compares first: safe to call often with the same text.
void SetTextIfChanged(Obj* tmpText, std::string* shown, const std::string& text);
void SetFontSize(Obj* tmpText, float size);  // ends automatic sizing
float FontSize(Obj* tmpText);
void SetTextColor(Obj* tmpText, Color color);
Color TextColor(Obj* tmpText);
void SetWrapping(Obj* tmpText, bool on);
enum class Align { kLeft, kCenter, kRight };
void SetAlignment(Obj* tmpText, Align align);  // in the middle of the height

void SetChoices(Obj* dropdown, const std::vector<std::string>& names, int value);
int ChoiceOf(Obj* dropdown);              // reads a field: for every frame
void SetChoice(Obj* dropdown, int value);  // tells nobody

void SetSlider(Obj* slider, float min, float max, float value);  // tells nobody
float SliderValue(Obj* slider);  // reads a field: for every frame

// Every button of the game's menus calls "somebody.Do(an object)", written
// into the scene file. This changes the object, so a copied button does the
// same for a copy. False when the button has no such call.
bool SetClickArgument(Obj* button, Obj* argument);
void SetInteractable(Obj* selectable, bool on);

// An empty rectangle to hang things on.
Obj* AddGroup(Obj* parentTransform, const char* name);
// The same, and what hangs in it shows only inside of the rectangle.
Obj* AddWindow(Obj* parentTransform, const char* name);
// A picture without a texture of its own: a piece of another one's.
Obj* AddCutout(Obj* parentTransform, const char* name, Obj* texture, Rect uv, Color tint);
Obj* ImageSprite(Obj* image);  // nullptr when the image shows none
// How much of a picture that fills up is there, 0 to 1. A field: for every frame.
float ImageFill(Obj* image);
Obj* SpriteTexture(Obj* sprite);
Rect SpriteRect(Obj* sprite);
Color GraphicColor(Obj* graphic);
void SetGraphicColor(Obj* graphic, Color color);
void SetRaycastTarget(Obj* graphic, bool on);

// ---- Managed lists. The mod's own changes to a List<T> of the game.

void ListAdd(Obj* list, Obj* item, Il2CppClass* element);
void ListRemove(Obj* list, Obj* item);
void ListClear(Obj* list);

// ---- Finding pieces of the interface. A search of the scene for a script
// costs some 40 ms in a world (it walks every script there is), so neither of
// these does one.

// In a world: the Transform everything of the player's display hangs on. A
// field: for every frame. nullptr when there is none.
Obj* GameUi();
// In a menu: every component of the class on, above or below a canvas that is
// shown, the sleeping ones too. Some milliseconds: when the scene changes.
std::vector<Obj*> OnCanvases(const ClassRef& cls);
// The Transform at this path under a canvas that is shown, "a/b". Far cheaper,
// for it looks at nothing else. nullptr when no canvas has it.
Obj* FindOnCanvas(const char* path);

// ---- Around

// Tells settings::Say the game's language, at most once a second.
void FollowGameLanguage(double now);
// Changes when another scene becomes the active one. For every frame.
int32_t ActiveScene();
// "TMPro.TMP_Text", "UnityEngine.UI.Image", "UnityEngine.UI.RawImage": for GetComponent.
const ClassRef& TextClass();
const ClassRef& ImageClass();
const ClassRef& RawImageClass();

}  // namespace sc::ui
