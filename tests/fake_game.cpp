#include "fake_game.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <set>

#include "bind.h"
#include "compat.h"
#include "quality.h"
#include "clock.h"
#include "runner.h"
#include "test_framework.h"
#include "world.h"

// What compiled C# throws (guard.cpp).
struct Il2CppExceptionWrapper {
    void* ex;
};

namespace sc_test {
namespace {

using namespace sc;

FakeGame* g_game = nullptr;
const FakeFunctions* g_fake = nullptr;

// An address of its own for every function of the game, as in the real one. The
// stubs are shared by all functions of one type (and the linker folds more of
// them), so two features with a hook on different functions would otherwise sit
// on the same code. Kept for good, as hooks are.
void* AddressOf(const std::string& function, void* stub) {
    static auto* known = new std::map<std::string, uint8_t*>();
    static uint8_t* free = nullptr;
    static size_t left = 0;
    uint8_t*& at = (*known)[function];
    if (at) return at;
    constexpr size_t kEach = 32, kBlock = 1 << 16;
    if (left < kEach) {
        free = static_cast<uint8_t*>(VirtualAlloc(nullptr, kBlock, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        left = free ? kBlock : 0;
        if (!free) return stub;
    }
    // A nop as long as a jump, for the hook to take away, and jmp [rip].
    constexpr uint8_t kCode[] = {0x0F, 0x1F, 0x44, 0x00, 0x00, 0xFF, 0x25, 0, 0, 0, 0};
    std::memcpy(free, kCode, sizeof(kCode));
    std::memcpy(free + sizeof(kCode), &stub, sizeof(stub));
    at = free;
    free += kEach;
    left -= kEach;
    return at;
}

FakeObject* F(Obj* o) { return reinterpret_cast<FakeObject*>(o); }
std::string S(std::string_view v) { return std::string(v); }

// Who derives from whom, as far as the mod cares. Anything else of the game is
// a MonoBehaviour, anything else of System or Unity an object.
const char* ParentOf(const std::string& cls) {
    static const std::map<std::string, const char*> kParents = {
        {"UnityEngine.Object", "System.Object"},
        {"UnityEngine.GameObject", "UnityEngine.Object"},
        {"UnityEngine.Component", "UnityEngine.Object"},
        {"UnityEngine.Behaviour", "UnityEngine.Component"},
        {"UnityEngine.MonoBehaviour", "UnityEngine.Behaviour"},
        {"UnityEngine.Transform", "UnityEngine.Component"},
        {"UnityEngine.RectTransform", "UnityEngine.Transform"},
        {"UnityEngine.Renderer", "UnityEngine.Component"},
        {"UnityEngine.MeshRenderer", "UnityEngine.Renderer"},
        {"UnityEngine.SkinnedMeshRenderer", "UnityEngine.Renderer"},
        {"UnityEngine.ParticleSystemRenderer", "UnityEngine.Renderer"},
        {"UnityEngine.ParticleSystem", "UnityEngine.Component"},
        {"UnityEngine.Collider", "UnityEngine.Component"},
        {"UnityEngine.Rigidbody", "UnityEngine.Component"},
        {"UnityEngine.Animator", "UnityEngine.Behaviour"},
        {"UnityEngine.Light", "UnityEngine.Behaviour"},
        {"UnityEngine.Camera", "UnityEngine.Behaviour"},
        {"UnityEngine.CanvasGroup", "UnityEngine.Behaviour"},
        {"UnityEngine.Canvas", "UnityEngine.Behaviour"},
        {"UnityEngine.Material", "UnityEngine.Object"},
        {"UnityEngine.Shader", "UnityEngine.Object"},
        {"UnityEngine.Texture", "UnityEngine.Object"},
        {"UnityEngine.Mesh", "UnityEngine.Object"},
        {"UnityEngine.ScriptableObject", "UnityEngine.Object"},
        {"UnityEngine.Rendering.Volume", "UnityEngine.MonoBehaviour"},
        {"UnityEngine.Rendering.VolumeProfile", "UnityEngine.ScriptableObject"},
        {"UnityEngine.Rendering.VolumeComponent", "UnityEngine.ScriptableObject"},
        {"UnityEngine.Rendering.HighDefinition.HDAdditionalLightData", "UnityEngine.MonoBehaviour"},
        {"UnityEngine.Rendering.HighDefinition.HDAdditionalCameraData", "UnityEngine.MonoBehaviour"},
        {"TMPro.TMP_Text", "UnityEngine.MonoBehaviour"},
    };
    const auto it = kParents.find(cls);
    if (it != kParents.end()) return it->second;
    if (cls.starts_with("UnityEngine.Rendering.HighDefinition.")) return "UnityEngine.Rendering.VolumeComponent";
    if (cls.starts_with("System.") || cls.starts_with("UnityEngine.")) return "System.Object";
    return "UnityEngine.MonoBehaviour";
}

// The type of m_Value of a volume parameter class.
const char* ParameterValue(const std::string& cls) {
    if (cls.find("Bool") != cls.npos) return "System.Boolean";
    if (cls.find("Float") != cls.npos) return cls.find("Range") != cls.npos ? "UnityEngine.Vector2" : "System.Single";
    if (cls.ends_with(".ColorParameter") || cls.find("InterpColor") != cls.npos) return "UnityEngine.Color";
    if (cls.find("Vector2") != cls.npos) return "UnityEngine.Vector2";
    if (cls.find("Vector3") != cls.npos) return "UnityEngine.Vector3";
    if (cls.find("Cubemap") != cls.npos) return "UnityEngine.Texture";
    if (cls.find("Vector4") != cls.npos) return "UnityEngine.Vector4";
    if (cls.find("Cascade") != cls.npos) return "System.Single";  // shares and borders of shadow cascades
    if (cls.find("AnimationCurve") != cls.npos) return "UnityEngine.AnimationCurve";
    return "System.Int32";
}
int SizeOfValue(const std::string& type) {
    return type == "System.Boolean" ? 1 : type == "UnityEngine.Vector2" ? 8 : type == "UnityEngine.Vector3" ? 12
           : type == "UnityEngine.Color" || type == "UnityEngine.Vector4" ? 16
           : type == "UnityEngine.AnimationCurve" || type == "UnityEngine.Texture" ? 8 : 4;
}
bool IsParameter(const std::string& type) {
    return type.starts_with("UnityEngine.Rendering.") && type.ends_with("Parameter");
}

void SplitClass(const std::string& ns, const std::string& name, std::string* full) {
    *full = ns.empty() ? name : ns + "." + name;
}

// A stand-in for what the engine keeps behind an object.
char g_native;

}  // namespace

const FakeFunctions* Fake() { return g_fake; }

static uint32_t g_worlds = 0;  // never the same number again, for features outlive a test

// ---------------------------------------------------------------- building

FakeGame::FakeGame(std::vector<std::string> omit) {
    static const HMODULE dll = LoadLibraryW(FAKE_GAMEASSEMBLY_PATH);
    if (!g_fake) g_fake = reinterpret_cast<const FakeFunctions* (*)()>(
                              reinterpret_cast<void*>(GetProcAddress(dll, "fake_functions")))();
    g_game = this;
    g_fake->reset(true);
    BindTable::ForgetAll();
    unity::ForgetSearchesForTest();
    std::string why;
    // Not at the start of a process: the real game binds once and never unbinds,
    // and a child test sees exactly that.
    if (Il2CppApi::Get().Bound()) Il2CppApi::Get().Unbind();
    Il2CppApi::Get().Bind(dll, &why);
    Il2CppApi::Get().AllowCodeOutsideForTest(true);
    if (!why.empty()) std::printf("  fake game: %s\n", why.c_str());
    sc::detail::g_testCall = &OnCall;
    settings::ForgetForTest();
    compat::SetModsForTest({});
    Build(omit);
    AddUnity();
    if (!unity::Ready(&why) && omit.empty()) std::printf("  fake game: %s\n", why.c_str());
    frame.now = 100;
    frame.dt = frame.gameDt = 0.016f;
    frame.world = ++g_worlds;
    // What a tick costs on this computer must not decide what a test sees.
    runner::SetClockForTest([] { return g_game->frame.now; });
}

FakeGame::~FakeGame() {
    runner::ForgetForTest();
    SetRealSecondsForTest(nullptr);
    // Work takes no time here, or a slow computer would have features slowed down in the middle of a test.
    runner::SetClockForTest([] { return 0.0; });
    world::ForgetForTest();
    quality::ForgetForTest();
    unity::ForgetSearchesForTest();
    player_.Reset();
    BindTable::ForgetAll();
    sc::detail::g_testCall = nullptr;
    Il2CppApi::Get().Unbind();
    g_game = nullptr;
}

void FakeGame::Build(const std::vector<std::string>& omit) {
    const std::set<std::string> omitted(omit.begin(), omit.end());
    const auto isGone = [&](std::string name) {
        for (;;) {  // with a class go its nested classes
            if (omitted.count(name)) return true;
            const size_t dot = name.rfind('.');
            if (dot == name.npos || name.find("::") != name.npos) return false;
            name.resize(dot);
        }
    };
    // The value types first: whether a name is a class or a struct decides how
    // its fields are laid out.
    const auto value = [](const char* ns, const char* name, int size) {
        g_fake->defineClass(ns, name, nullptr, size);
    };
    value("UnityEngine", "Vector2", 8), value("UnityEngine", "Vector3", 12), value("UnityEngine", "Vector4", 16);
    value("UnityEngine", "Quaternion", 16), value("UnityEngine", "Color", 16), value("UnityEngine", "Vector3Int", 12);
    value("UnityEngine", "Bounds", 24), value("UnityEngine", "Rect", 16), value("UnityEngine", "Ray", 24);
    value("UnityEngine", "Matrix4x4", 64), value("UnityEngine", "LayerMask", 4), value("UnityEngine", "RaycastHit", 44);
    value("UnityEngine", "FrameTiming", 88), value("FMOD.Studio", "System", 8);
    value("UnityEngine", "GradientColorKey", 20), value("UnityEngine", "GradientAlphaKey", 8);
    value("UnityEngine", "ParticleSystem.Particle", 0x84);
    for (const char* c : {"Object", "Component", "Behaviour", "MonoBehaviour", "GameObject", "Transform",
                          "ScriptableObject"})
        g_fake->defineClass("UnityEngine", c, ParentOf(std::string("UnityEngine.") + c), -1);
    g_fake->defineClass("UnityEngine.Rendering", "VolumeParameter", "System.Object", -1);
    // Struct types that only tables name, with their sizes, before anything
    // uses them.
    for (const BindTable* t = BindTable::All(); t; t = t->Next()) {
        for (const Binding* b = t->First(); b; b = b->Next()) {
            const auto* f = dynamic_cast<const FieldBase*>(b);
            if (!f) continue;
            const std::string type = S(ParseSignature(f->Literal()).type);
            if (f->Size() == 8 || type.starts_with("System.") || g_fake->findClass(type.c_str())) continue;
            const size_t dot = type.rfind('.');
            g_fake->defineClass(dot == type.npos ? "" : type.substr(0, dot).c_str(),
                                dot == type.npos ? type.c_str() : type.substr(dot + 1).c_str(), nullptr, f->Size());
        }
    }
    for (const BindTable* t = BindTable::All(); t; t = t->Next()) {
        for (const Binding* b = t->First(); b; b = b->Next()) {
            const auto* c = dynamic_cast<const ClassRef*>(b);
            if (!c || dynamic_cast<const FieldClassRef*>(b)) continue;
            std::string full;
            SplitClass(c->Namespace(), c->Name(), &full);
            if (isGone(full) || g_fake->findClass(full.c_str())) continue;
            const bool module = full.starts_with("UnityEngine.ParticleSystem.");  // structs with one reference
            g_fake->defineClass(c->Namespace(), c->Name(), module ? nullptr : ParentOf(full), module ? 8 : -1);
        }
    }
    for (const BindTable* t = BindTable::All(); t; t = t->Next()) {
        for (const Binding* b = t->First(); b; b = b->Next()) {
            const auto className = [](const ClassRef& c) {
                std::string full;
                if (const auto* of = dynamic_cast<const FieldClassRef*>(&c))
                    return S(ParseSignature(of->Literal()).type);
                SplitClass(c.Namespace(), c.Name(), &full);
                return full;
            };
            const Signature s = ParseSignature(b->Literal());
            const std::string name = S(s.name), type = S(s.type);
            if (const auto* icall = dynamic_cast<const IcallBase*>(b)) {
                if (!omitted.count(name)) g_fake->defineIcall(name.c_str(), icall->TestStub());
                continue;
            }
            const ClassRef* cls = nullptr;
            if (const auto* f = dynamic_cast<const FieldBase*>(b)) cls = &f->Class();
            if (const auto* m = dynamic_cast<const MethodBase*>(b)) cls = &m->Class();
            if (const auto* o = dynamic_cast<const FieldClassRef*>(b)) cls = &o->Holder();
            if (!cls) continue;
            const std::string full = className(*cls);
            if (isGone(full) || omitted.count(full + "::" + name)) continue;
            FakeClass* c = g_fake->findClass(full.c_str());
            if (!c) {  // a generic class, named by a field only
                const size_t end = full.find('<'), dot = full.rfind('.', end);
                c = g_fake->defineClass(dot == full.npos ? "" : full.substr(0, dot).c_str(),
                                        full.substr(dot == full.npos ? 0 : dot + 1).c_str(), "System.Object", -1);
            }
            if (const auto* m = dynamic_cast<const MethodBase*>(b)) {
                std::string params;
                for (int i = 0; i < s.count; ++i) params += (i ? ";" : "") + S(s.params[static_cast<size_t>(i)]);
                g_fake->defineMethod(c, name.c_str(), type.c_str(), params.c_str(), s.isStatic,
                                     AddressOf(full + "::" + S(b->Literal()), m->TestStub()));
                continue;
            }
            const auto* f = dynamic_cast<const FieldBase*>(b);
            const int offset = name == "m_CachedPtr" ? 0x10 : -1;
            g_fake->defineField(c, name.c_str(), type.c_str(), s.isStatic, offset, f ? f->Size() : 8);
            if (IsParameter(type)) {
                const size_t dot = type.rfind('.');
                FakeClass* p = g_fake->defineClass(type.substr(0, dot).c_str(), type.substr(dot + 1).c_str(),
                                                   "UnityEngine.Rendering.VolumeParameter", -1);
                const char* v = ParameterValue(type);
                g_fake->defineField(p, "m_Value", v, false, -1, SizeOfValue(v));
            }
        }
    }
    // List<T>, for lists the tests make.
    FakeClass* list = g_fake->defineClass("System.Collections.Generic", "List<UnityEngine.Object>", "System.Object", -1);
    g_fake->defineField(list, "_items", "UnityEngine.Object[]", false, 0x10, 8);
    g_fake->defineField(list, "_size", "System.Int32", false, 0x18, 4);
    FakeClass* set = g_fake->defineClass("System.Collections.Generic", "HashSet<UnityEngine.Object>", "System.Object", -1);
    g_fake->defineField(set, "_slots", "UnityEngine.Object[]", false, 0x18, 8);
    g_fake->defineField(set, "_lastIndex", "System.Int32", false, 0x24, 4);
}

// ---------------------------------------------------------------- calls

void FakeGame::OnCall(const void* method, void* const* args, const int* sizes, int count, void* result,
                      int resultSize) {
    if (!g_game || !method) return;
    FakeGame& g = *g_game;
    const auto* m = static_cast<const FakeMethod*>(method);
    const std::string cls = g_fake->className(g_fake->methodClass(m)), name = g_fake->methodName(m);
    const std::string full = cls + "::" + name;
    ++g.calls_[full];
    Call c;
    const bool isStatic = g_fake->methodStatic(m);
    if (!isStatic) std::memcpy(&c.self, args[0], sizeof(Obj*));
    c.args = args + (isStatic ? 0 : 1);
    c.count = count - (isStatic ? 0 : 1);
    c.result = result;
    c.resultSize = resultSize;
    // A copy, because the handler may set another. No iterator is alive during
    // the call: a handler may crash on purpose, and nothing is unwound then.
    Handler handler;
    if (const auto it = g.handlers_.find(full); it != g.handlers_.end()) handler = it->second;
    if (handler) {
        handler(c);
        return;
    }
    Obj* key = isStatic ? g.ClassKey(cls) : c.self;
    if (name.starts_with("get_") && result) {
        const auto it = g.properties_.find({key, name.substr(4)});
        if (it != g.properties_.end() && it->second.size() == static_cast<size_t>(resultSize))
            std::memcpy(result, it->second.data(), static_cast<size_t>(resultSize));
    } else if (name.starts_with("set_") && c.count == 1) {
        const auto* from = static_cast<const uint8_t*>(c.args[0]);
        g.properties_[{key, name.substr(4)}].assign(from, from + sizes[isStatic ? 0 : 1]);
    }
}

int FakeGame::Calls(const std::string& name) const {
    const auto it = calls_.find(name);
    return it == calls_.end() ? 0 : it->second;
}

void FakeGame::Throw(const char* text) { throw Il2CppExceptionWrapper{g_fake->exception(text)}; }

void FakeGame::SetParent(const std::string& cls, const std::string& parent) {
    FakeClass* c = g_fake->findClass(cls.c_str());
    if (!c) throw std::runtime_error("fake game: no class " + cls);
    const size_t dot = cls.rfind('.');
    // Defined again with the same name: only the parent changes.
    if (cls.find('.') == dot) g_fake->defineClass(dot == cls.npos ? "" : cls.substr(0, dot).c_str(),
                                                  cls.substr(dot == cls.npos ? 0 : dot + 1).c_str(), parent.c_str(), -1);
    else g_fake->defineClass("", cls.c_str(), parent.c_str(), -1);
}

// ---------------------------------------------------------------- objects

namespace {

// Finds or makes the class; tests may name one that no table does.
FakeClass* ClassNamed(const std::string& full) {
    if (FakeClass* c = g_fake->findClass(full.c_str())) return c;
    const size_t dot = full.rfind('.');
    return g_fake->defineClass(dot == full.npos ? "" : full.substr(0, dot).c_str(),
                               full.substr(dot == full.npos ? 0 : dot + 1).c_str(), ParentOf(full), -1);
}

Obj* Make(FakeClass* c) { return Il2CppApi::Get().NewObject(reinterpret_cast<Il2CppClass*>(c)); }
void*& Native(Obj* o) { return *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(o) + 0x10); }

}  // namespace

bool FakeGame::IsA(Obj* object, FakeClass* cls) const {
    return Il2CppApi::Get().IsA(object, reinterpret_cast<Il2CppClass*>(cls));
}

Obj* FakeGame::New(const std::string& cls) {
    FakeClass* c = ClassNamed(cls);
    Obj* o = Make(c);
    Native(o) = &g_native;
    objects_.push_back(o);
    return o;
}

Obj* FakeGame::NewGameObject(const char* name, const std::vector<std::string>& components) {
    Obj* go = New("UnityEngine.GameObject");
    Set(go, "name", String(name));
    Set(go, "activeInHierarchy", true);
    AddComponent(go, ClassNamed("UnityEngine.Transform"));
    for (const std::string& c : components) AddComponent(go, ClassNamed(c));
    return go;
}

Obj* FakeGame::AddComponent(Obj* go, FakeClass* cls) {
    if (!components_.count(go)) components_[go] = {};
    const std::string name = g_fake->className(cls);
    Obj* c = New(name);
    components_[go].push_back(c);
    owner_[c] = go;
    Set(c, "enabled", true);
    if (name == "UnityEngine.Transform") Set(c, "rotation", kIdentity), Set(c, "localScale", Vec3{1, 1, 1});
    if (name == "UnityEngine.ParticleSystem") AddComponent(go, ClassNamed("UnityEngine.ParticleSystemRenderer"));
    return c;
}

Obj* FakeGame::Component(Obj* go, const std::string& cls) {
    if (owner_.count(go)) go = owner_[go];
    FakeClass* c = ClassNamed(cls);
    for (Obj* o : components_[go])
        if (IsA(o, c) && Alive(o)) return o;
    return nullptr;
}

bool FakeGame::Alive(Obj* object) const { return object && Native(object) != nullptr; }

void FakeGame::Kill(Obj* object) {
    if (!Alive(object)) return;
    Native(object) = nullptr;
    if (const auto it = components_.find(object); it != components_.end()) {
        Obj* own = Component(object, "UnityEngine.Transform");
        for (Obj* c : it->second) Native(c) = nullptr;
        // Children go with their parent.
        for (Obj* o : std::vector<Obj*>(objects_))
            if (own && Alive(o) && owner_.count(o) && Get<Obj*>(o, "parent") == own) Kill(owner_[o]);
    }
}

int FakeGame::Living(const std::string& cls) const {
    FakeClass* c = ClassNamed(cls);
    return static_cast<int>(std::count_if(objects_.begin(), objects_.end(), [&](Obj* o) { return Alive(o) && IsA(o, c); }));
}

Obj* FakeGame::String(const char* text) { return Il2CppApi::Get().NewString(text); }

Obj* FakeGame::List(const std::vector<Obj*>& items) {
    const Il2CppApi& api = Il2CppApi::Get();
    Obj* array = api.NewArray(reinterpret_cast<Il2CppClass*>(ClassNamed("UnityEngine.Object")), items.size());
    std::copy(items.begin(), items.end(), reinterpret_cast<Obj**>(api.ArrayData(array)));
    Obj* list = Make(g_fake->findClass("System.Collections.Generic.List<UnityEngine.Object>"));
    auto* raw = reinterpret_cast<uint8_t*>(list);
    *reinterpret_cast<Obj**>(raw + 0x10) = array;
    *reinterpret_cast<int32_t*>(raw + 0x18) = static_cast<int32_t>(items.size());
    return list;
}

Obj* FakeGame::HashSet(const std::vector<Obj*>& items) {
    const Il2CppApi& api = Il2CppApi::Get();
    // An array of objects with twice the length has the room of the slots.
    Obj* array = api.NewArray(reinterpret_cast<Il2CppClass*>(ClassNamed("UnityEngine.Object")), items.size() * 2);
    auto* slots = reinterpret_cast<unity::SetSlot*>(api.ArrayData(array));
    for (size_t i = 0; i < items.size(); ++i) slots[i] = {items[i] ? 1 : -1, -1, items[i]};
    Obj* set = Make(g_fake->findClass("System.Collections.Generic.HashSet<UnityEngine.Object>"));
    auto* raw = reinterpret_cast<uint8_t*>(set);
    *reinterpret_cast<Obj**>(raw + 0x18) = array;
    *reinterpret_cast<int32_t*>(raw + 0x24) = static_cast<int32_t>(items.size());
    return set;
}

void FakeGame::NoteSearch(FakeClass* cls) {
    if (!ticking_) return;
    const Il2CppApi& api = Il2CppApi::Get();
    for (auto* c = reinterpret_cast<Il2CppClass*>(cls); c; c = api.ParentClass(c)) {
        if (api.ClassName(c) != "MonoBehaviour") continue;
        ++scriptSearches;
        if (mayAlwaysSearch || frame.unseen || frame.paused || !frame.InWorld()) return;
        Fail(__FILE__, __LINE__, std::string("a search for the script ") + g_fake->className(cls) + " during play");
        return;
    }
}

Obj* FakeGame::ClassKey(const std::string& cls) { return reinterpret_cast<Obj*>(ClassNamed(cls)); }

void* FakeGame::FieldAddress(Obj* object, const char* field, size_t) {
    const int offset = object ? g_fake->fieldOffset(g_fake->objectClass(F(object)), field) : -1;
    if (offset < 0) throw std::runtime_error(std::string("fake game: no field ") + field);
    return reinterpret_cast<uint8_t*>(object) + offset;
}
void* FakeGame::StaticAddress(const std::string& cls, const char* field, size_t) {
    FakeClass* c = g_fake->findClass(cls.c_str());
    const int offset = c ? g_fake->fieldOffset(c, field) : -1;
    if (offset < 0) throw std::runtime_error("fake game: no field " + cls + "." + field);
    return g_fake->staticData(c) + offset;
}

// ---------------------------------------------------------------- Unity

void FakeGame::AddUnity() {
    const auto type = [](Call& c, int i) { return g_fake->typeClass(F(c.Arg<Obj*>(i))); };
    const auto array = [](const std::vector<Obj*>& items) {
        const Il2CppApi& api = Il2CppApi::Get();
        Obj* a = api.NewArray(reinterpret_cast<Il2CppClass*>(ClassNamed("UnityEngine.Object")), items.size());
        std::copy(items.begin(), items.end(), reinterpret_cast<Obj**>(api.ArrayData(a)));
        return a;
    };
    const auto all = [this, type](Call& c) {
        std::vector<Obj*> out;
        for (Obj* o : objects_)
            if (Alive(o) && IsA(o, type(c, 0))) out.push_back(o);
        return out;
    };
    const auto text = [](Obj* s) { return Il2CppApi::Get().StringText(s); };
    const auto goOf = [this](Obj* o) { return owner_.count(o) ? owner_[o] : o; };
    const auto transformOf = [this](Obj* go) { return Component(go, "UnityEngine.Transform"); };

    On("UnityEngine.Object::Destroy", [this](Call& c) { Kill(c.Arg<Obj*>(0)); });
    On("UnityEngine.Object::GetInstanceID", [this](Call& c) {
        const auto it = std::find(objects_.begin(), objects_.end(), c.self);
        c.Return(it == objects_.end() ? 0 : static_cast<int32_t>(it - objects_.begin()) + 1);
    });
    On("UnityEngine.Object::FindObjectFromInstanceID", [this](Call& c) {
        const int32_t id = c.Arg<int32_t>(0);
        c.Return(id > 0 && id <= static_cast<int32_t>(objects_.size()) ? objects_[static_cast<size_t>(id) - 1] : nullptr);
    });
    On("UnityEngine.Object::FindObjectsByType", [this, array, all, type](Call& c) {
        NoteSearch(type(c, 0));
        c.Return(array(all(c)));
    });
    On("UnityEngine.Resources::FindObjectsOfTypeAll", [array, all](Call& c) { c.Return(array(all(c))); });
    On("UnityEngine.Object::Instantiate", [this](Call& c) {
        // A copy with the same components and the same properties.
        Obj* from = c.Arg<Obj*>(0);
        Obj* made = New(g_fake->className(g_fake->objectClass(F(from))));
        const auto copy = [this](Obj* a, Obj* b) {
            for (const auto& [key, bytes] : std::map(properties_))
                if (key.object == a) properties_[{b, key.name}] = bytes;
        };
        copy(from, made);
        for (Obj* part : std::vector<Obj*>(components_[from]))
            copy(part, AddComponent(made, g_fake->objectClass(F(part))));
        if (c.count > 1) Set(Component(made, "UnityEngine.Transform"), "parent", c.Arg<Obj*>(1));
        c.Return(made);
    });

    On("UnityEngine.GameObject::.ctor", [this](Call& c) {
        Native(c.self) = &g_native;
        objects_.push_back(c.self);
        if (c.count) Set(c.self, "name", c.Arg<Obj*>(0));
        Set(c.self, "activeInHierarchy", true);
        AddComponent(c.self, ClassNamed("UnityEngine.Transform"));
    });
    On("UnityEngine.GameObject::SetActive",
       [this](Call& c) { Set(c.self, "activeInHierarchy", c.Arg<bool>(0)); });
    On("UnityEngine.GameObject::AddComponent", [this, type](Call& c) { c.Return(AddComponent(c.self, type(c, 0))); });
    On("UnityEngine.GameObject::get_transform", [transformOf](Call& c) { c.Return(transformOf(c.self)); });
    On("UnityEngine.Component::get_transform", [transformOf, goOf](Call& c) { c.Return(transformOf(goOf(c.self))); });
    On("UnityEngine.Component::get_gameObject", [goOf](Call& c) { c.Return(goOf(c.self)); });
    const auto find = [this, goOf](Obj* go, FakeClass* cls) -> Obj* {
        for (Obj* o : components_[goOf(go)])
            if (Alive(o) && IsA(o, cls)) return o;
        return nullptr;
    };
    On("UnityEngine.GameObject::GetComponent", [find, type](Call& c) { c.Return(find(c.self, type(c, 0))); });
    On("UnityEngine.GameObject::GetComponentInParent", [this, find, type, transformOf, goOf](Call& c) {
        for (Obj* go = c.self; go;) {
            if (Obj* found = find(go, type(c, 0))) return c.Return(found);
            Obj* parent = Get<Obj*>(transformOf(go), "parent");
            go = parent ? goOf(parent) : nullptr;
        }
    });
    const auto below = [this, type, transformOf](Call& c) {
        std::vector<Obj*> out;
        for (const auto& [go, parts] : components_) {
            bool under = false;
            for (Obj* at = go; at && !under;) {
                under = at == c.self;
                Obj* parent = Get<Obj*>(transformOf(at), "parent");
                at = parent ? owner_[parent] : nullptr;
            }
            for (Obj* o : parts)
                if (under && Alive(o) && IsA(o, type(c, 0))) out.push_back(o);
        }
        return out;
    };
    On("UnityEngine.GameObject::GetComponentInChildren", [below](Call& c) {
        const auto found = below(c);
        c.Return(found.empty() ? nullptr : found.front());
    });
    On("UnityEngine.GameObject::GetComponentsInChildren", [below, array](Call& c) { c.Return(array(below(c))); });

    const auto pose = [this](Call& c) {
        Set(c.self, "position", c.Arg<Vec3>(0));
        Set(c.self, "rotation", c.Arg<Quat>(1));
    };
    On("UnityEngine.Transform::SetPositionAndRotation", pose);
    On("UnityEngine.Transform::SetLocalPositionAndRotation", pose);
    On("UnityEngine.Transform::SetParent", [this](Call& c) { Set(c.self, "parent", c.Arg<Obj*>(0)); });
    const auto children = [this](Obj* t) {
        std::vector<Obj*> out;
        for (Obj* o : objects_)
            if (Alive(o) && owner_.count(o) && Get<Obj*>(o, "parent") == t) out.push_back(o);
        return out;
    };
    On("UnityEngine.Transform::get_childCount",
       [children](Call& c) { c.Return(static_cast<int32_t>(children(c.self).size())); });
    On("UnityEngine.Transform::GetChild",
       [children](Call& c) { c.Return(children(c.self).at(static_cast<size_t>(c.Arg<int32_t>(0)))); });
    On("UnityEngine.Transform::Find", [this, children, text](Call& c) {
        Obj* at = c.self;
        std::string path = text(c.Arg<Obj*>(0));
        while (at && !path.empty()) {
            const size_t slash = path.find('/');
            const std::string part = path.substr(0, slash);
            path = slash == path.npos ? "" : path.substr(slash + 1);
            Obj* next = nullptr;
            for (Obj* child : children(at))
                if (text(Get<Obj*>(owner_[child], "name")) == part) next = child;
            at = next;
        }
        c.Return(at);
    });
    On("UnityEngine.Transform::TransformPoint", [this](Call& c) {
        c.Return(Get<Vec3>(c.self, "position") + Rotate(Get<Quat>(c.self, "rotation"), c.Arg<Vec3>(0)));
    });
    On("UnityEngine.Transform::InverseTransformPoint", [this](Call& c) {
        Quat q = Get<Quat>(c.self, "rotation");
        q = {-q.x, -q.y, -q.z, q.w};
        c.Return(Rotate(q, c.Arg<Vec3>(0) - Get<Vec3>(c.self, "position")));
    });

    On("UnityEngine.LayerMask::NameToLayer", [text](Call& c) {
        static const std::map<std::string, int32_t> kLayers = {
            {"Default", 0}, {"Ignore Raycast", 2}, {"BasicTrigger", 3}, {"Water", 4}, {"UI", 5}, {"TreeWS", 7}, {"BushWS", 9}, {"CullingMedium", 10},
            {"CullingFar", 12}, {"ImpactDetect", 14}, {"Player", 18}, {"Character", 19}, {"Prop", 21},
            {"BasicCollider", 22}, {"Inventory", 23}, {"Blocker", 25}, {"Terrain", 26}, {"Camera", 27}, {"PickUp", 28}, {"Grab", 29},
            {"SmallDynamic", 30}, {"noCollide", 31}};
        const auto it = kLayers.find(text(c.Arg<Obj*>(0)));
        c.Return(it == kLayers.end() ? -1 : it->second);
    });
    On("UnityEngine.Physics::Raycast", [this](Call& c) {
        RaycastHit ignored{};
        const bool withHit = c.count == 6;
        c.Return(ray && ray(c.Arg<Vec3>(0), c.Arg<Vec3>(1), c.Arg<float>(withHit ? 3 : 2),
                            withHit ? c.Arg<RaycastHit*>(2) : &ignored));
    });

    On("UnityEngine.Shader::Find", [this, text](Call& c) {
        Obj* s = New("UnityEngine.Shader");
        Set(s, "name", c.Arg<Obj*>(0));
        c.Return(s);
    });
    On("UnityEngine.Shader::PropertyToID", [text](Call& c) {
        // The same in every fake game, because code may keep an id for good.
        static std::map<std::string, int> ids;
        auto& id = ids[text(c.Arg<Obj*>(0))];
        if (!id) id = static_cast<int>(ids.size());
        c.Return(static_cast<int32_t>(id));
    });
    On("UnityEngine.Material::.ctor", [this](Call& c) {
        Native(c.self) = &g_native;
        objects_.push_back(c.self);
    });
    On("UnityEngine.ScriptableObject::CreateInstance",
       [this, type](Call& c) { c.Return(New(g_fake->className(type(c, 0)))); });
    // Material values, by id.
    const auto put = [this](size_t size) {
        return [this, size](Call& c) {
            const auto* from = static_cast<const uint8_t*>(c.args[1]);
            properties_[{c.self, "#" + std::to_string(c.Arg<int32_t>(0))}].assign(from, from + size);
        };
    };
    const auto take = [this](Call& c) {
        const auto& bytes = properties_[{c.self, "#" + std::to_string(c.Arg<int32_t>(0))}];
        if (static_cast<int>(bytes.size()) == c.resultSize) std::memcpy(c.result, bytes.data(), bytes.size());
    };
    On("UnityEngine.Material::SetFloat", put(4)), On("UnityEngine.Material::GetFloat", take);
    On("UnityEngine.Material::SetColor", put(16)), On("UnityEngine.Material::GetColor", take);
    On("UnityEngine.Material::SetVector", put(16)), On("UnityEngine.Material::GetVector", take);
    On("UnityEngine.Material::SetTexture", put(8)), On("UnityEngine.Material::GetTexture", take);
    On("UnityEngine.Material::HasProperty", [](Call& c) { c.Return(true); });

    // HDRP
    const std::string hd = "UnityEngine.Rendering.HighDefinition.";
    On(hd + "GameObjectExtension::AddHDLight", [this, hd](Call& c) {
        Obj* light = AddComponent(c.Arg<Obj*>(0), ClassNamed("UnityEngine.Light"));
        (void)light;
        c.Return(AddComponent(c.Arg<Obj*>(0), ClassNamed(hd + "HDAdditionalLightData")));
    });
    On(hd + "HDAdditionalLightData::SetLightDimmer", [this](Call& c) {
        Set(c.self, "lightDimmer", c.Arg<float>(0));
        Set(c.self, "volumetricDimmer", c.Arg<float>(1));
    });
    On(hd + "HDAdditionalLightData::SetIntensity", [this](Call& c) {
        if (Obj* light = Component(c.self, "UnityEngine.Light")) Set(light, "intensity", c.Arg<float>(0));
    });
    On("UnityEngine.Rendering.VolumeProfile::Add", [this, type](Call& c) {
        // With its parameters, as the constructor of the real one makes them, also
        // those in an object of a class of its own (CloudLayer.CloudMap).
        const std::function<Obj*(const std::string&)> make = [&](const std::string& cls) {
            Obj* made = New(cls);
            for (const BindTable* t = BindTable::All(); t; t = t->Next())
                for (const Binding* b = t->First(); b; b = b->Next()) {
                    const auto* f = dynamic_cast<const FieldBase*>(b);
                    if (!f) continue;
                    std::string owner;
                    SplitClass(f->Class().Namespace(), f->Class().Name(), &owner);
                    const Signature s = ParseSignature(f->Literal());
                    if (owner != cls) continue;
                    if (IsParameter(S(s.type))) Field<Obj*>(made, S(s.name).c_str()) = Make(ClassNamed(S(s.type)));
                    else if (S(s.type).starts_with(cls + ".")) Field<Obj*>(made, S(s.name).c_str()) = make(S(s.type));
                }
            return made;
        };
        c.Return(make(g_fake->className(type(c, 0))));
    });
}

// ---------------------------------------------------------------- the world

void FakeGame::EnterWorld(Vec3 at) {
    const std::string player = "TheForest.Utils.LocalPlayer";
    Obj* go = NewGameObject("LocalPlayer", {player});
    Obj* camera = NewGameObject("MainCamera", {"UnityEngine.Camera", "UnityEngine.Rendering.HighDefinition.HDAdditionalCameraData"});
    Obj* cam = Component(camera, "UnityEngine.Camera");
    Obj* body = Component(go, "UnityEngine.Transform");
    Obj* eye = Component(camera, "UnityEngine.Transform");
    Set(body, "position", at);
    Set(eye, "position", at + Vec3{0, 1.7f, 0});
    Set(cam, "fieldOfView", 60.0f);
    player_.Set(go);
    StaticField<Obj*>(player, "_instance") = Component(go, player);
    SetStatic<int32_t>(player, "CurrentView", 2);
    SetStatic(player, "Transform", body);
    SetStatic(player, "MainCam", cam);
    SetStatic(player, "MainCamTr", eye);
    SetStatic(player, "IsInOutsideWorld", true);
    SetStatic("UnityEngine.Time", "timeScale", 1.0f);
    SetStatic("UnityEngine.Time", "deltaTime", frame.dt);

    inWorld_ = 0;
    frame.world = ++g_worlds;
    frame.unseen = true;
    frame.place = Place::kWorld;
    frame.player = body;
    frame.camera = cam;
    frame.cameraTransform = eye;
    frame.playerPos = at;
    frame.cameraPos = at + Vec3{0, 1.7f, 0};
    frame.inOutsideWorld = true;
}

void FakeGame::LeaveWorld() {
    const std::string player = "TheForest.Utils.LocalPlayer";
    if (player_) Kill(player_.Get());
    Kill(frame.camera && owner_.count(frame.camera) ? owner_[frame.camera] : nullptr);
    StaticField<Obj*>(player, "_instance") = nullptr;
    player_.Reset();
    const double now = frame.now;
    const uint64_t number = frame.number;
    frame = Frame();
    frame.now = now;
    frame.number = number;
    frame.world = ++g_worlds;
}

Feature& FakeGame::Only(const char* id) {
    Feature* chosen = Feature::Find(id);
    if (!chosen) throw std::runtime_error(std::string("no feature ") + id);
    for (Feature* f : Feature::All()) settings::SetMode(*f, f == chosen ? Mode::kOn : Mode::kOff);
    runner::SettingsChanged();
    chosen_ = id;
    return *chosen;
}

void FakeGame::CheckPlaysWithoutSearching() {
    const Feature& feature = *Feature::Find(chosen_);
    Ticks(25, 0.1f);  // the world comes up
    const int before = scriptSearches;
    Ticks(1200, 0.1f);
    CHECK_EQ(scriptSearches, before);
    CHECK(runner::StatusOf(feature).state == runner::State::kRunning);
}

void FakeGame::Ticks(int count, float dt) {
    for (int i = 0; i < count; ++i) {
        frame.now += dt;
        frame.dt = frame.gameDt = dt;
        ++frame.number;
        inWorld_ += std::min(dt, 0.1f);
        frame.unseen = frame.InWorld() && inWorld_ < 2;
        ticking_ = true;
        runner::Tick(frame);
        ticking_ = false;
    }
}

}  // namespace sc_test
