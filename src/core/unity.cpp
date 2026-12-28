#include "unity.h"

#include <cstring>
#include <map>

#include "guard.h"
#include "log.h"

namespace sc::unity {
namespace {

SC_BINDINGS("core: unity");

SC_CLASS(Object, "UnityEngine", "Object");
SC_FIELD(CachedPtr, Object, "System.IntPtr m_CachedPtr", void*);
SC_METHOD(GetInstanceID, Object, "System.Int32 GetInstanceID()", int32_t(Obj*));
SC_METHOD(FindObjectFromInstanceID, Object, "static UnityEngine.Object FindObjectFromInstanceID(System.Int32)",
          Obj*(int32_t));
SC_METHOD(GetName, Object, "System.String get_name()", Obj*(Obj*));
SC_METHOD(PutName, Object, "System.Void set_name(System.String)", void(Obj*, Obj*));
SC_METHOD(DestroyObject, Object, "static System.Void Destroy(UnityEngine.Object)", void(Obj*));
SC_METHOD(Clone, Object, "static UnityEngine.Object Instantiate(UnityEngine.Object)", Obj*(Obj*));
SC_METHOD(CloneUnder, Object, "static UnityEngine.Object Instantiate(UnityEngine.Object, UnityEngine.Transform)",
          Obj*(Obj*, Obj*));
SC_METHOD(DontDestroyOnLoad, Object, "static System.Void DontDestroyOnLoad(UnityEngine.Object)", void(Obj*));
SC_METHOD(SetHideFlags, Object, "System.Void set_hideFlags(UnityEngine.HideFlags)", void(Obj*, int32_t));
SC_METHOD(FindObjects, Object,
          "static UnityEngine.Object[] FindObjectsByType(System.Type, UnityEngine.FindObjectsInactive, "
          "UnityEngine.FindObjectsSortMode)",
          Obj*(Obj*, int32_t, int32_t));
SC_ENUM(kHideAndDontSave, "UnityEngine.HideFlags.HideAndDontSave", 61);
SC_ENUM(kUnsorted, "UnityEngine.FindObjectsSortMode.None", 0);
SC_ENUM(kActiveOnly, "UnityEngine.FindObjectsInactive.Exclude", 0);
SC_ENUM(kInactiveToo, "UnityEngine.FindObjectsInactive.Include", 1);

SC_CLASS(Resources, "UnityEngine", "Resources");
SC_METHOD(FindAssets, Resources, "static UnityEngine.Object[] FindObjectsOfTypeAll(System.Type)", Obj*(Obj*));

SC_CLASS(GameObject, "UnityEngine", "GameObject");
SC_METHOD(GameObjectCtor, GameObject, "System.Void .ctor(System.String)", void(Obj*, Obj*));
SC_METHOD(GoAddComponent, GameObject, "UnityEngine.Component AddComponent(System.Type)", Obj*(Obj*, Obj*));
SC_METHOD(GoGetComponent, GameObject, "UnityEngine.Component GetComponent(System.Type)", Obj*(Obj*, Obj*));
SC_METHOD(GoInParent, GameObject, "UnityEngine.Component GetComponentInParent(System.Type, System.Boolean)",
          Obj*(Obj*, Obj*, bool));
SC_METHOD(GoInChildren, GameObject, "UnityEngine.Component GetComponentInChildren(System.Type, System.Boolean)",
          Obj*(Obj*, Obj*, bool));
SC_METHOD(GoAllInChildren, GameObject, "UnityEngine.Component[] GetComponentsInChildren(System.Type, System.Boolean)",
          Obj*(Obj*, Obj*, bool));
SC_METHOD(GoTransform, GameObject, "UnityEngine.Transform get_transform()", Obj*(Obj*));
SC_METHOD(GoSetActive, GameObject, "System.Void SetActive(System.Boolean)", void(Obj*, bool));
SC_METHOD(GoActive, GameObject, "System.Boolean get_activeInHierarchy()", bool(Obj*));
SC_METHOD(GoLayer, GameObject, "System.Int32 get_layer()", int32_t(Obj*));
SC_METHOD(GoSetLayer, GameObject, "System.Void set_layer(System.Int32)", void(Obj*, int32_t));

SC_CLASS(Component, "UnityEngine", "Component");
SC_METHOD(CoGameObject, Component, "UnityEngine.GameObject get_gameObject()", Obj*(Obj*));
SC_METHOD(CoTransform, Component, "UnityEngine.Transform get_transform()", Obj*(Obj*));

SC_CLASS(Behaviour, "UnityEngine", "Behaviour");
SC_METHOD(BeEnabled, Behaviour, "System.Boolean get_enabled()", bool(Obj*));
SC_METHOD(BeSetEnabled, Behaviour, "System.Void set_enabled(System.Boolean)", void(Obj*, bool));
SC_CLASS(MonoBehaviour, "UnityEngine", "MonoBehaviour");

SC_CLASS(TransformClass, "UnityEngine", "Transform");
SC_METHOD(TrPosition, TransformClass, "UnityEngine.Vector3 get_position()", Vec3(Obj*));
SC_METHOD(TrSetPosition, TransformClass, "System.Void set_position(UnityEngine.Vector3)", void(Obj*, Vec3));
SC_METHOD(TrRotation, TransformClass, "UnityEngine.Quaternion get_rotation()", Quat(Obj*));
SC_METHOD(TrSetPose, TransformClass,
          "System.Void SetPositionAndRotation(UnityEngine.Vector3, UnityEngine.Quaternion)", void(Obj*, Vec3, Quat));
SC_METHOD(TrSetLocalPose, TransformClass,
          "System.Void SetLocalPositionAndRotation(UnityEngine.Vector3, UnityEngine.Quaternion)",
          void(Obj*, Vec3, Quat));
SC_METHOD(TrScale, TransformClass, "UnityEngine.Vector3 get_localScale()", Vec3(Obj*));
SC_METHOD(TrSetScale, TransformClass, "System.Void set_localScale(UnityEngine.Vector3)", void(Obj*, Vec3));
SC_METHOD(TrParent, TransformClass, "UnityEngine.Transform get_parent()", Obj*(Obj*));
SC_METHOD(TrSetParent, TransformClass, "System.Void SetParent(UnityEngine.Transform, System.Boolean)",
          void(Obj*, Obj*, bool));
SC_METHOD(TrChildCount, TransformClass, "System.Int32 get_childCount()", int32_t(Obj*));
SC_METHOD(TrChild, TransformClass, "UnityEngine.Transform GetChild(System.Int32)", Obj*(Obj*, int32_t));
SC_METHOD(TrFind, TransformClass, "UnityEngine.Transform Find(System.String)", Obj*(Obj*, Obj*));
SC_METHOD(TrToWorld, TransformClass, "UnityEngine.Vector3 TransformPoint(UnityEngine.Vector3)", Vec3(Obj*, Vec3));
SC_METHOD(TrToLocal, TransformClass, "UnityEngine.Vector3 InverseTransformPoint(UnityEngine.Vector3)",
          Vec3(Obj*, Vec3));

SC_CLASS(LayerMaskClass, "UnityEngine", "LayerMask");
SC_METHOD(NameToLayer, LayerMaskClass, "static System.Int32 NameToLayer(System.String)", int32_t(Obj*));

SC_CLASS(Physics, "UnityEngine", "Physics");
SC_METHOD(CastTest, Physics,
          "static System.Boolean Raycast(UnityEngine.Vector3, UnityEngine.Vector3, System.Single, System.Int32, "
          "UnityEngine.QueryTriggerInteraction)",
          bool(Vec3, Vec3, float, int32_t, int32_t));
SC_METHOD(CastHit, Physics,
          "static System.Boolean Raycast(UnityEngine.Vector3, UnityEngine.Vector3, UnityEngine.RaycastHit&, "
          "System.Single, System.Int32, UnityEngine.QueryTriggerInteraction)",
          bool(Vec3, Vec3, RaycastHit*, float, int32_t, int32_t));
SC_METHOD(OverlapSphere, Physics,
          "static System.Int32 OverlapSphereNonAlloc(UnityEngine.Vector3, System.Single, UnityEngine.Collider[], "
          "System.Int32, UnityEngine.QueryTriggerInteraction)",
          int32_t(Vec3, float, Obj*, int32_t, int32_t));
SC_ENUM(kIgnoreTriggers, "UnityEngine.QueryTriggerInteraction.Ignore", 1);
SC_ENUM(kHitTriggers, "UnityEngine.QueryTriggerInteraction.Collide", 2);
SC_CLASS(Collider, "UnityEngine", "Collider");

SC_CLASS(Shader, "UnityEngine", "Shader");
SC_METHOD(ShaderFind, Shader, "static UnityEngine.Shader Find(System.String)", Obj*(Obj*));
SC_METHOD(PropertyToID, Shader, "static System.Int32 PropertyToID(System.String)", int32_t(Obj*));
SC_METHOD(ShSetGlobalFloat, Shader, "static System.Void SetGlobalFloat(System.Int32, System.Single)",
          void(int32_t, float));
SC_METHOD(ShGetGlobalFloat, Shader, "static System.Single GetGlobalFloat(System.Int32)", float(int32_t));

SC_CLASS(Material, "UnityEngine", "Material");
SC_METHOD(MaterialFromShader, Material, "System.Void .ctor(UnityEngine.Shader)", void(Obj*, Obj*));
SC_METHOD(MaterialFromMaterial, Material, "System.Void .ctor(UnityEngine.Material)", void(Obj*, Obj*));
SC_METHOD(MaHasProperty, Material, "System.Boolean HasProperty(System.Int32)", bool(Obj*, int32_t));
SC_METHOD(MaGetFloat, Material, "System.Single GetFloat(System.Int32)", float(Obj*, int32_t));
SC_METHOD(MaGetColor, Material, "UnityEngine.Color GetColor(System.Int32)", Color(Obj*, int32_t));
SC_METHOD(MaGetVector, Material, "UnityEngine.Vector4 GetVector(System.Int32)", Vec4(Obj*, int32_t));
SC_METHOD(MaGetTexture, Material, "UnityEngine.Texture GetTexture(System.Int32)", Obj*(Obj*, int32_t));
SC_METHOD(MaSetFloat, Material, "System.Void SetFloat(System.Int32, System.Single)", void(Obj*, int32_t, float));
SC_METHOD(MaSetColor, Material, "System.Void SetColor(System.Int32, UnityEngine.Color)", void(Obj*, int32_t, Color));
SC_METHOD(MaSetVector, Material, "System.Void SetVector(System.Int32, UnityEngine.Vector4)",
          void(Obj*, int32_t, Vec4));
SC_METHOD(MaSetTexture, Material, "System.Void SetTexture(System.Int32, UnityEngine.Texture)",
          void(Obj*, int32_t, Obj*));
SC_METHOD(MaEnableKeyword, Material, "System.Void EnableKeyword(System.String)", void(Obj*, Obj*));
SC_METHOD(MaDisableKeyword, Material, "System.Void DisableKeyword(System.String)", void(Obj*, Obj*));
SC_METHOD(MaRenderQueue, Material, "System.Int32 get_renderQueue()", int32_t(Obj*));
SC_METHOD(MaSetRenderQueue, Material, "System.Void set_renderQueue(System.Int32)", void(Obj*, int32_t));

SC_CLASS(Renderer, "UnityEngine", "Renderer");
SC_METHOD(ReMaterial, Renderer, "UnityEngine.Material get_sharedMaterial()", Obj*(Obj*));
SC_METHOD(ReSetMaterial, Renderer, "System.Void set_sharedMaterial(UnityEngine.Material)", void(Obj*, Obj*));

SC_CLASS(TimeClass, "UnityEngine", "Time");
SC_METHOD(TiTime, TimeClass, "static System.Single get_time()", float());
SC_METHOD(TiReal, TimeClass, "static System.Single get_realtimeSinceStartup()", float());
SC_METHOD(TiDelta, TimeClass, "static System.Single get_deltaTime()", float());
SC_METHOD(TiRealDelta, TimeClass, "static System.Single get_unscaledDeltaTime()", float());
SC_METHOD(TiScale, TimeClass, "static System.Single get_timeScale()", float());

SC_CLASS(Camera, "UnityEngine", "Camera");
SC_METHOD(CaMain, Camera, "static UnityEngine.Camera get_main()", Obj*());
SC_METHOD(CaFieldOfView, Camera, "System.Single get_fieldOfView()", float(Obj*));

SC_CLASS(TmpText, "TMPro", "TMP_Text");
SC_VIRTUAL(TmGetText, TmpText, "System.String get_text()", Obj*(Obj*));
SC_VIRTUAL(TmSetText, TmpText, "System.Void set_text(System.String)", void(Obj*, Obj*));

const Il2CppApi& Api() { return Il2CppApi::Get(); }
Obj* Str(const char* text) { return Api().NewString(text); }

// Where a List<T> keeps its array and its count. The same for every T: both
// come before anything whose size depends on it.
struct ListLayout {
    int items = -1, size = -1;
} g_list;

const ListLayout& ListOf(Obj* list) {
    if (g_list.items < 0) {
        std::string why;
        Il2CppClass* cls = Api().ClassOf(list);
        const int items = Api().FieldOffset(cls, "_items", nullptr, &why);
        const int size = Api().FieldOffset(cls, "_size", "System.Int32", &why);
        if (items < 0 || size < 0) throw std::runtime_error("not a List<T>: " + why);
        g_list = {items, size};
    }
    return g_list;
}
// The same for a HashSet<T>; its slots are {hash, next, item} for a class T.
struct SetLayout {
    int slots = -1, last = -1;
} g_set;

// Every script class derives from MonoBehaviour, no engine class does.
bool IsScript(const ClassRef& cls) {
    for (Il2CppClass* c = cls.Get(); c; c = Api().ParentClass(c))
        if (c == MonoBehaviour.Get()) return true;
    return false;
}

// The last list of every engine class somebody scans.
struct Shared {
    Il2CppClass* cls;
    bool inactive;
    double at;
    std::shared_ptr<const ObjArray> list;
};
std::vector<Shared>& Lists() {
    static auto* lists = new std::vector<Shared>();
    return *lists;
}

// All there are; most of them belong to features and live as long as the mod.
std::vector<ScriptSearch*>& Searches() {
    static auto* searches = new std::vector<ScriptSearch*>();
    return *searches;
}

struct Moment {
    uint32_t world = 0;
    bool open = false;  // nobody would notice a search, and none was made in this frame
} g_moment;

}  // namespace

bool Ready(std::string* error) { return sc_bindings.Resolve(error); }

bool Alive(Obj* object) { return object && CachedPtr.Get(object) != nullptr; }
int32_t InstanceId(Obj* object) { return object ? GetInstanceID(object) : 0; }
Obj* FromInstanceId(int32_t id) { return id ? FindObjectFromInstanceID(id) : nullptr; }
std::string Name(Obj* object) { return Alive(object) ? Api().StringText(GetName(object)) : std::string(); }
void SetName(Obj* object, const char* name) {
    if (Alive(object)) PutName(object, Str(name));
}
void Destroy(Obj* object) {
    if (Alive(object)) DestroyObject(object);
}
Obj* Instantiate(Obj* original, Obj* parentTransform) {
    if (!Alive(original)) return nullptr;
    return parentTransform ? CloneUnder(original, parentTransform) : Clone(original);
}
void Keep(Obj* object) {
    if (Alive(object)) SetHideFlags(object, kHideAndDontSave);
}
void EndWithItsScene(Obj* object) {
    if (Alive(object)) SetHideFlags(object, 0);
}

// ---- Arrays and lists

ObjArray::ObjArray(Obj* array) : items_(ArrayItems<Obj*>(array)) {
    if (array) ref_.Set(array);
}

std::span<uint8_t> RawArray(Obj* array, size_t elementSize) {
    if (!array) return {};
    return {Api().ArrayData(array), Api().ArrayLength(array) * elementSize};
}

std::span<uint8_t> RawList(Obj* list, size_t elementSize) {
    if (!list) return {};
    const ListLayout& at = ListOf(list);
    const auto* raw = reinterpret_cast<const uint8_t*>(list);
    Obj* items = *reinterpret_cast<Obj* const*>(raw + at.items);
    const int32_t size = *reinterpret_cast<const int32_t*>(raw + at.size);
    if (!items || size <= 0 || static_cast<size_t>(size) > Api().ArrayLength(items)) return {};
    return {Api().ArrayData(items), static_cast<size_t>(size) * elementSize};
}

std::span<const SetSlot> SetSlots(Obj* set) {
    if (!set) return {};
    if (g_set.slots < 0) {
        std::string why;
        Il2CppClass* cls = Api().ClassOf(set);
        const int slots = Api().FieldOffset(cls, "_slots", nullptr, &why);
        const int last = Api().FieldOffset(cls, "_lastIndex", "System.Int32", &why);
        if (slots < 0 || last < 0) throw std::runtime_error("not a HashSet<T>: " + why);
        g_set = {slots, last};
    }
    const auto* raw = reinterpret_cast<const uint8_t*>(set);
    Obj* slots = *reinterpret_cast<Obj* const*>(raw + g_set.slots);
    const int32_t used = *reinterpret_cast<const int32_t*>(raw + g_set.last);
    if (!slots || used <= 0 || static_cast<size_t>(used) > Api().ArrayLength(slots)) return {};
    return {reinterpret_cast<const SetSlot*>(Api().ArrayData(slots)), static_cast<size_t>(used)};
}

// ---- Finding objects

ObjArray SlowFindAll(const ClassRef& cls, bool inactiveToo) {
    return ObjArray(FindObjects(cls.Type(), inactiveToo ? kInactiveToo : kActiveOnly, kUnsorted));
}
ObjArray FindAll(const ClassRef& cls, bool inactiveToo) {
    if (IsScript(cls))
        throw std::logic_error(std::string(cls.Name()) + " is a script: a search for it takes 40 ms or more, see unity.h");
    return SlowFindAll(cls, inactiveToo);
}

bool Scan::Begin(double now) {
    if (running_) return true;
    if (now - fetched_ < seconds_) return false;
    Shared* known = nullptr;
    for (Shared& s : Lists())
        if (s.cls == cls_.Get() && s.inactive == inactive_) known = &s;
    if (!known) known = &Lists().emplace_back(Shared{cls_.Get(), inactive_, 0, nullptr});
    if (!known->list || now < known->at || now - known->at > seconds_ / 2) {
        known->list = std::make_shared<const ObjArray>(FindAll(cls_, inactive_));
        known->at = now;
    }
    shared_ = known->list;
    list_ = {shared_->begin(), shared_->end()};
    next_ = 0;
    fetched_ = now;
    running_ = true;
    return true;
}
bool Scan::End() {
    if (next_ < list_.size()) return false;
    running_ = false;
    list_ = {};
    shared_.reset();
    return true;
}
void Scan::Restart() {
    running_ = false;
    list_ = {};
    shared_.reset();
    fetched_ = -1e9;
    // Whoever still goes through it keeps it; the next one fetches its own.
    std::erase_if(Lists(), [&](const Shared& s) { return s.cls == cls_.Get() && s.inactive == inactive_; });
}

ScriptSearch::ScriptSearch(const ClassRef& cls, bool inactiveToo) : cls_(cls), inactive_(inactiveToo) {
    Searches().push_back(this);
}
ScriptSearch::~ScriptSearch() { std::erase(Searches(), this); }

const ObjArray& ScriptSearch::List() {
    if (world_ == g_moment.world) return list_;
    if (!g_moment.open) {
        wanted_ = g_moment.world;
        list_ = ObjArray();  // of a world that is gone
        return list_;
    }
    g_moment.open = false;
    world_ = g_moment.world;
    return list_ = SlowFindAll(cls_, inactive_);
}
Obj* ScriptSearch::First() {
    for (Obj* o : List())
        if (Alive(o)) return o;
    return nullptr;
}
void SearchMoment(uint32_t world, bool unnoticed) {
    g_moment = {world, unnoticed};
    if (!unnoticed) return;
    for (ScriptSearch* search : Searches()) {
        if (search->wanted_ != world || search->world_ == world) continue;
        const GuardResult r = Guarded([&] { search->List(); });
        if (!r) LOG_LIMITED(Warn, 5, "a search for %s: %s", std::string(search->cls_.Name()).c_str(), r.what.c_str());
        return;
    }
}
void ForgetSearchesForTest() {
    Lists().clear();
    g_moment = {};
}

// ---- GameObjects and components

Obj* GameObjectOf(Obj* of) {
    if (!Alive(of)) return nullptr;
    return GameObject.Is(of) ? of : CoGameObject(of);
}
Obj* TransformOf(Obj* of) {
    if (!Alive(of)) return nullptr;
    return GameObject.Is(of) ? GoTransform(of) : CoTransform(of);
}
Obj* GetComponent(Obj* of, const ClassRef& cls) {
    Obj* go = GameObjectOf(of);
    return go ? OrNull(GoGetComponent(go, cls.Type())) : nullptr;
}
Obj* GetComponentInParent(Obj* of, const ClassRef& cls) {
    Obj* go = GameObjectOf(of);
    return go ? OrNull(GoInParent(go, cls.Type(), false)) : nullptr;
}
Obj* GetComponentInChildren(Obj* of, const ClassRef& cls, bool inactiveToo) {
    Obj* go = GameObjectOf(of);
    return go ? OrNull(GoInChildren(go, cls.Type(), inactiveToo)) : nullptr;
}
ObjArray GetComponentsInChildren(Obj* of, const ClassRef& cls, bool inactiveToo) {
    Obj* go = GameObjectOf(of);
    return go ? ObjArray(GoAllInChildren(go, cls.Type(), inactiveToo)) : ObjArray();
}
Obj* AddComponent(Obj* of, const ClassRef& cls) {
    Obj* go = GameObjectOf(of);
    return go ? GoAddComponent(go, cls.Type()) : nullptr;
}
bool IsActive(Obj* of) {
    Obj* go = GameObjectOf(of);
    return go && GoActive(go);
}
void SetActive(Obj* of, bool active) {
    if (Obj* go = GameObjectOf(of)) GoSetActive(go, active);
}
int32_t Layer(Obj* of) {
    Obj* go = GameObjectOf(of);
    return go ? GoLayer(go) : 0;
}
void SetLayer(Obj* of, int32_t layer) {
    if (Obj* go = GameObjectOf(of)) GoSetLayer(go, layer);
}
bool Enabled(Obj* behaviour) { return Alive(behaviour) && BeEnabled(behaviour); }
void SetEnabled(Obj* behaviour, bool enabled) {
    if (Alive(behaviour)) BeSetEnabled(behaviour, enabled);
}

// ---- Transforms

Vec3 Position(Obj* t) { return Alive(t) ? TrPosition(t) : Vec3{}; }
Quat Rotation(Obj* t) { return Alive(t) ? TrRotation(t) : kIdentity; }
Vec3 LocalScale(Obj* t) { return Alive(t) ? TrScale(t) : Vec3{}; }
void SetPosition(Obj* t, Vec3 position) {
    if (Alive(t)) TrSetPosition(t, position);
}
void SetPose(Obj* t, Vec3 position, Quat rotation) {
    if (Alive(t)) TrSetPose(t, position, rotation);
}
void SetLocalPose(Obj* t, Vec3 position, Quat rotation) {
    if (Alive(t)) TrSetLocalPose(t, position, rotation);
}
void SetLocalScale(Obj* t, Vec3 scale) {
    if (Alive(t)) TrSetScale(t, scale);
}
Obj* Parent(Obj* t) { return Alive(t) ? OrNull(TrParent(t)) : nullptr; }
void SetParent(Obj* t, Obj* parent, bool keepWorldPose) {
    if (Alive(t)) TrSetParent(t, parent, keepWorldPose);
}
int32_t ChildCount(Obj* t) { return Alive(t) ? TrChildCount(t) : 0; }
Obj* Child(Obj* t, int32_t index) { return index >= 0 && index < ChildCount(t) ? TrChild(t, index) : nullptr; }
Obj* FindChild(Obj* t, const char* path) { return Alive(t) ? OrNull(TrFind(t, Str(path))) : nullptr; }
Vec3 ToWorld(Obj* t, Vec3 p) { return Alive(t) ? TrToWorld(t, p) : Vec3{}; }
Vec3 ToLocal(Obj* t, Vec3 p) { return Alive(t) ? TrToLocal(t, p) : Vec3{}; }

// ---- Objects of the mod's own

Obj* OwnObject::Create(const char* name, Obj* parentTransform) {
    Destroy();
    Obj* go = Api().NewObject(GameObject.Get());
    if (!go) return nullptr;
    object_.Set(go);  // before the constructor allocates
    GameObjectCtor(go, Str(name));
    Obj* transform = GoTransform(go);
    transform_.Set(transform);
    Keep(go);
    if (parentTransform) {
        TrSetParent(transform, parentTransform, false);
    } else {
        DontDestroyOnLoad(go);
    }
    return go;
}
void OwnObject::Destroy() {
    unity::Destroy(object_.Get());
    object_.Reset();
    transform_.Reset();
}

// ---- Physics

int32_t LayerMaskOf(std::initializer_list<const char*> names) {
    int32_t mask = 0;
    for (const char* name : names) {
        const int32_t layer = NameToLayer(Str(name));
        if (layer < 0) throw std::runtime_error(std::string("no layer ") + name);
        mask |= 1 << layer;
    }
    return mask;
}
bool Raycast(Vec3 origin, Vec3 direction, float distance, int32_t mask, RaycastHit* hit, bool triggers) {
    const int32_t with = triggers ? kHitTriggers : kIgnoreTriggers;
    return hit ? CastHit(origin, direction, hit, distance, mask, with) : CastTest(origin, direction, distance, mask, with);
}
Obj* HitCollider(const RaycastHit& hit) { return OrNull(FromInstanceId(hit.collider)); }

std::span<Obj* const> Overlap::Sphere(Vec3 center, float radius, int32_t mask, bool triggers) {
    if (!array_) array_.Set(Api().NewArray(Collider.Get(), static_cast<size_t>(capacity_)));
    Obj* array = array_.Get();
    const int32_t n = OverlapSphere(center, radius, array, mask, triggers ? kHitTriggers : kIgnoreTriggers);
    return ArrayItems<Obj*>(array).first(static_cast<size_t>(std::clamp(n, 0, capacity_)));
}

// ---- Materials and shaders

int32_t PropertyId(const char* name) { return PropertyToID(Str(name)); }
Obj* FindShader(const char* name) { return OrNull(ShaderFind(Str(name))); }

Obj* FindAsset(const ClassRef& cls, const char* name) {
    const ObjArray all(FindAssets(cls.Type()));
    for (Obj* o : all)
        if (Alive(o) && Api().StringText(GetName(o)) == name) return o;
    return nullptr;
}

Obj* NewMaterial(Obj* from) {
    if (!Alive(from)) return nullptr;
    ManagedRef made;
    made.Set(Api().NewObject(Material.Get()));
    if (Material.Is(from)) {
        MaterialFromMaterial(made.Get(), from);
    } else {
        MaterialFromShader(made.Get(), from);
    }
    Keep(made.Get());
    return made.Get();
}
bool HasProperty(Obj* m, int32_t id) { return Alive(m) && MaHasProperty(m, id); }
float GetFloat(Obj* m, int32_t id) { return Alive(m) ? MaGetFloat(m, id) : 0; }
Color GetColor(Obj* m, int32_t id) { return Alive(m) ? MaGetColor(m, id) : Color{}; }
Vec4 GetVector(Obj* m, int32_t id) { return Alive(m) ? MaGetVector(m, id) : Vec4{}; }
Obj* GetTexture(Obj* m, int32_t id) { return Alive(m) ? OrNull(MaGetTexture(m, id)) : nullptr; }
void SetFloat(Obj* m, int32_t id, float value) {
    if (Alive(m)) MaSetFloat(m, id, value);
}
void SetColor(Obj* m, int32_t id, Color value) {
    if (Alive(m)) MaSetColor(m, id, value);
}
void SetVector(Obj* m, int32_t id, Vec4 value) {
    if (Alive(m)) MaSetVector(m, id, value);
}
void SetTexture(Obj* m, int32_t id, Obj* texture) {
    if (Alive(m)) MaSetTexture(m, id, texture);
}
void SetKeyword(Obj* m, const char* keyword, bool on) {
    if (Alive(m)) (on ? MaEnableKeyword : MaDisableKeyword)(m, Str(keyword));
}
int32_t RenderQueue(Obj* m) { return Alive(m) ? MaRenderQueue(m) : 0; }
void SetRenderQueue(Obj* m, int32_t queue) {
    if (Alive(m)) MaSetRenderQueue(m, queue);
}
Obj* SharedMaterial(Obj* renderer) { return Alive(renderer) ? OrNull(ReMaterial(renderer)) : nullptr; }
void SetSharedMaterial(Obj* renderer, Obj* material) {
    if (Alive(renderer)) ReSetMaterial(renderer, material);
}
void SetGlobalFloat(int32_t id, float value) { ShSetGlobalFloat(id, value); }
float GetGlobalFloat(int32_t id) { return ShGetGlobalFloat(id); }

// ---- Time, camera, text

float Time() { return TiTime(); }
float RealTime() { return TiReal(); }
float DeltaTime() { return TiDelta(); }
float RealDeltaTime() { return TiRealDelta(); }
float TimeScale() { return TiScale(); }
Obj* MainCamera() { return OrNull(CaMain()); }
float FieldOfView(Obj* camera) { return Alive(camera) ? CaFieldOfView(camera) : 0; }

std::string Text(Obj* t) { return Alive(t) ? Api().StringText(TmGetText(t)) : std::string(); }
void SetText(Obj* t, const std::string& utf8) {
    if (Alive(t)) TmSetText(t, Str(utf8.c_str()));
}

}  // namespace sc::unity
