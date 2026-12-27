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

// ---- Finding objects

// Every loaded, active object of the class or derived from it. Allocates and
// walks all of them: some 0.1 ms for a common class. Use Scan for anything
// that has to be kept up to date.
ObjArray FindAll(const ClassRef& cls, bool inactiveToo = false);
Obj* FindAny(const ClassRef& cls, bool inactiveToo = false);

// Goes through all objects of a class again and again, a few per tick:
//     Scan fires{Fire, 5.0f};
//     fires.Step(frame.now, 20, [&](Obj* fire) { ... });
// A new list is fetched at most every `seconds`, after the last one is done.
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
    size_t Count() const { return list_.size(); }

private:
    bool Begin(double now);
    bool End();
    const ClassRef& cls_;
    float seconds_;
    bool inactive_;
    ObjArray list_;
    size_t next_ = 0;
    double fetched_ = -1e9;
    bool running_ = false;
};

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
// Triggers are ignored. direction has length 1. hit may be nullptr.
bool Raycast(Vec3 origin, Vec3 direction, float distance, int32_t mask, RaycastHit* hit = nullptr);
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
// a scene. Allocates and is slow: once, when the feature starts.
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
