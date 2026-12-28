#pragma once
// The Unity calls every feature needs, resolved by name once. All of them run
// on the main thread, inside a feature's stage; a missing object (nullptr or
// destroyed) gives zero values and does nothing, a C# exception ends the stage.
//
// What a call costs matters more than what it does: reading a field costs
// nothing, a getter some 10 ns, GetComponent 100 ns, a ray 1 to 3 us. Calls that
// return arrays or strings allocate managed memory; do them when something
// starts, never every frame. Such calls are marked "allocates".
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "bind.h"

namespace sc::unity {

// Everything below was found in the game. The core checks this once; features
// need not.
bool Ready(std::string* error);

// ---- Any UnityEngine.Object

// Not nullptr, and the engine still has the object behind it. A reference that
// was kept over frames has to pass this before anything else.
bool Alive(Obj* object);
inline Obj* OrNull(Obj* object) { return Alive(object) ? object : nullptr; }
int32_t InstanceId(Obj* object);
Obj* FromInstanceId(int32_t id);
std::string Name(Obj* object);  // allocates
void SetName(Obj* object, const char* name);
void Destroy(Obj* object);      // at the end of the frame
Obj* Instantiate(Obj* original, Obj* parentTransform = nullptr);
// Keeps an object made by the mod from being unloaded with a scene or saved.
void Keep(Obj* object);
// The other way round, for an object of the mod's own that holds one of the game's:
// both have to go when the world they stand in goes.
void EndWithItsScene(Obj* object);

// ---- Arrays and lists

// A managed array the mod holds on to; its elements stay valid objects (check
// Alive) for as long as this lives.
class ObjArray {
public:
    ObjArray() = default;
    explicit ObjArray(Obj* array);
    size_t size() const { return items_.size(); }
    bool empty() const { return items_.empty(); }
    Obj* operator[](size_t i) const { return items_[i]; }
    auto begin() const { return items_.begin(); }
    auto end() const { return items_.end(); }
    Obj* Managed() const { return ref_.Get(); }

private:
    ManagedRef ref_;
    std::span<Obj* const> items_;
};

// The elements of a T[] or a List<T>, read in place: valid until the game
// changes the list, so for this tick only. T is the C++ type of the element.
std::span<uint8_t> RawArray(Obj* array, size_t elementSize);
std::span<uint8_t> RawList(Obj* list, size_t elementSize);
template <class T = Obj*>
std::span<T> ArrayItems(Obj* array) {
    const auto raw = RawArray(array, sizeof(T));
    return {reinterpret_cast<T*>(raw.data()), raw.size() / sizeof(T)};
}
template <class T = Obj*>
std::span<T> ListItems(Obj* list) {
    const auto raw = RawList(list, sizeof(T));
    return {reinterpret_cast<T*>(raw.data()), raw.size() / sizeof(T)};
}
// The places of a HashSet<T> of objects, in the same way. Those nobody uses
// have no item.
struct SetSlot {
    int32_t hash, next;
    Obj* item;
};
std::span<const SetSlot> SetSlots(Obj* set);

// ---- Finding objects
//
// The engine keeps a list per class of its own (Light, ParticleSystem,
// Rigidbody), but none per script: whoever asks for a script class makes it
// walk every script of the world. Measured in the loaded world, i7:
//     Light 21 found, ParticleSystem 57, Rigidbody 875     0 to 4 ms
//     BoxCollider 12858                                    12 ms
//     any script class (MonoBehaviour), even one object    40 to 100 ms
// The last one is a hitch everybody sees. So a script is found, in this order,
//  - through what the game keeps itself: a manager, a static list, a field of
//    LocalPlayer (tools/dump_query.py --uses Class);
//  - through an engine class on the same object: Scan over the lights, then
//    GetComponent on each; or an Overlap around the player;
//  - with a ScriptSearch, when it was there before the player came.

// Every loaded, active object of an ENGINE class or derived from it. Allocates.
// Throws for a script class. Use Scan for what has to be kept up to date.
ObjArray FindAll(const ClassRef& cls, bool inactiveToo = false);
// The same for any class, whatever it costs and whoever is watching: for tools
// of developers and for tests, never for a feature.
ObjArray SlowFindAll(const ClassRef& cls, bool inactiveToo = false);

// Goes through all objects of an engine class again and again, a few per tick:
//     Scan lights{Light, 5.0f};
//     lights.Step(frame.now, 20, [&](Obj* light) {
//         if (Obj* fire = unity::GetComponent(light, Fire)) ... });
// A new list is fetched at most every `seconds`, after the last one is done.
// Scans of one class share their lists: one that somebody else has just fetched
// is taken over, so nothing is seen later than after one and a half `seconds`.
class Scan {
public:
    Scan(const ClassRef& cls, float seconds, bool inactiveToo = false)
        : cls_(cls), seconds_(seconds), inactive_(inactiveToo) {}
    // True on the tick that finished a pass: everything has been visited.
    template <class Visit>
    bool Step(double now, int perTick, Visit&& visit) {
        if (!Begin(now)) return false;
        for (; perTick > 0 && next_ < list_.size(); --perTick, ++next_)
            if (Alive(list_[next_])) visit(list_[next_]);
        return End();
    }
    void Restart();  // forget the list; the next Step fetches a new one

private:
    bool Begin(double now);
    bool End();
    const ClassRef& cls_;
    float seconds_;
    bool inactive_;
    std::shared_ptr<const ObjArray> shared_;
    std::span<Obj* const> list_;  // of shared_
    size_t next_ = 0;
    double fetched_ = -1e9;
    bool running_ = false;
};

// The scripts of a class that are there when a world (or the menu) begins: one
// search for each of them, in a moment in which nobody sees it, and never two
// in one frame. Asking once is enough: who has to wait gets its search in the
// next such frame. What the game makes later is not in it.
//     ScriptSearch monitor_{Monitor};
//     if (Obj* monitor = monitor_.First()) ...
class ScriptSearch {
public:
    explicit ScriptSearch(const ClassRef& cls, bool inactiveToo = false);
    ~ScriptSearch();
    ScriptSearch(const ScriptSearch&) = delete;
    ScriptSearch& operator=(const ScriptSearch&) = delete;
    // Empty while no search was possible. The objects may have died since.
    const ObjArray& List();
    Obj* First();  // the first one alive

private:
    friend void SearchMoment(uint32_t, bool);
    const ClassRef& cls_;
    bool inactive_;
    uint32_t world_ = 0;   // the one the list is of
    uint32_t wanted_ = 0;  // the one in which somebody asked in vain
    ObjArray list_;
};

// The runner says once per tick which world this is (frame.h) and whether a
// search for scripts would go unnoticed now.
void SearchMoment(uint32_t world, bool unnoticed);
void ForgetSearchesForTest();

// ---- GameObjects and components. `of` may be the GameObject or any of its
// components.

Obj* GameObjectOf(Obj* of);
Obj* TransformOf(Obj* of);
Obj* GetComponent(Obj* of, const ClassRef& cls);          // nullptr when there is none
Obj* GetComponentInParent(Obj* of, const ClassRef& cls);  // itself, then upwards
Obj* GetComponentInChildren(Obj* of, const ClassRef& cls, bool inactiveToo = false);
ObjArray GetComponentsInChildren(Obj* of, const ClassRef& cls, bool inactiveToo = false);  // allocates
Obj* AddComponent(Obj* of, const ClassRef& cls);
bool IsActive(Obj* of);  // in the hierarchy
void SetActive(Obj* of, bool active);
int32_t Layer(Obj* of);
void SetLayer(Obj* of, int32_t layer);
bool Enabled(Obj* behaviour);
void SetEnabled(Obj* behaviour, bool enabled);

// ---- Transforms

Vec3 Position(Obj* transform);
Quat Rotation(Obj* transform);
Vec3 LocalScale(Obj* transform);
void SetPosition(Obj* transform, Vec3 position);
void SetPose(Obj* transform, Vec3 position, Quat rotation);
void SetLocalPose(Obj* transform, Vec3 position, Quat rotation);
void SetLocalScale(Obj* transform, Vec3 scale);
Obj* Parent(Obj* transform);
void SetParent(Obj* transform, Obj* parent, bool keepWorldPose = true);
int32_t ChildCount(Obj* transform);
Obj* Child(Obj* transform, int32_t index);
Obj* FindChild(Obj* transform, const char* path);  // "a/b"
Vec3 ToWorld(Obj* transform, Vec3 localPoint);
Vec3 ToLocal(Obj* transform, Vec3 worldPoint);

// ---- Objects of the mod's own

// A GameObject that belongs to a feature. It survives scene changes, is never
// saved, and goes away with Destroy, which Reset has to call.
class OwnObject {
public:
    OwnObject() = default;
    ~OwnObject() = default;  // the game may be gone by then
    OwnObject(OwnObject&&) = default;
    OwnObject& operator=(OwnObject&&) = default;
    Obj* Create(const char* name, Obj* parentTransform = nullptr);  // the GameObject; replaces an earlier one
    Obj* Get() const { return OrNull(object_.Get()); }
    Obj* Transform() const { return Get() ? transform_.Get() : nullptr; }
    explicit operator bool() const { return Get() != nullptr; }
    void Destroy();

private:
    ManagedRef object_, transform_;
};

// ---- Physics

// A bit mask of layers by name: LayerMaskOf({"Terrain", "Prop"}). Throws when
// the game has no such layer. Allocates; keep the result.
int32_t LayerMaskOf(std::initializer_list<const char*> names);
// Triggers are ignored unless asked for. direction has length 1. hit may be nullptr.
bool Raycast(Vec3 origin, Vec3 direction, float distance, int32_t mask, RaycastHit* hit = nullptr, bool triggers = false);
Obj* HitCollider(const RaycastHit& hit);

// The colliders in a sphere, into an array that is made once.
class Overlap {
public:
    explicit Overlap(int32_t capacity) : capacity_(capacity) {}
    // At most capacity; triggers are included when asked for.
    std::span<Obj* const> Sphere(Vec3 center, float radius, int32_t mask, bool triggers = false);

private:
    int32_t capacity_;
    ManagedRef array_;
};

// ---- Materials and shaders

int32_t PropertyId(const char* name);  // "_BaseColor"; keep the result
Obj* FindShader(const char* name);     // nullptr when the game does not ship it
// The first loaded asset of the class with this name, also one that is not in
// a scene. Allocates and reads the name of every one: several ms for a common
// class. Once, when the feature starts; not again and again when it fails.
Obj* FindAsset(const ClassRef& cls, const char* name);
Obj* NewMaterial(Obj* shaderOrMaterial);  // Keep is done; Destroy it in Reset
bool HasProperty(Obj* material, int32_t id);
float GetFloat(Obj* material, int32_t id);
Color GetColor(Obj* material, int32_t id);
Vec4 GetVector(Obj* material, int32_t id);
Obj* GetTexture(Obj* material, int32_t id);
void SetFloat(Obj* material, int32_t id, float value);
void SetColor(Obj* material, int32_t id, Color value);
void SetVector(Obj* material, int32_t id, Vec4 value);
void SetTexture(Obj* material, int32_t id, Obj* texture);
void SetKeyword(Obj* material, const char* keyword, bool on);
int32_t RenderQueue(Obj* material);
void SetRenderQueue(Obj* material, int32_t queue);
Obj* SharedMaterial(Obj* renderer);  // the asset itself: shared by every object that uses it
void SetSharedMaterial(Obj* renderer, Obj* material);
void SetGlobalFloat(int32_t id, float value);
float GetGlobalFloat(int32_t id);

// ---- Time, camera, text

float Time();           // seconds of game time; stands still in the pause menu
float RealTime();       // seconds since the game started
float DeltaTime();      // of game time
float RealDeltaTime();
float TimeScale();
Obj* MainCamera();
float FieldOfView(Obj* camera);

std::string Text(Obj* tmpText);  // TMPro.TMP_Text; allocates
void SetText(Obj* tmpText, const std::string& utf8);

}  // namespace sc::unity
