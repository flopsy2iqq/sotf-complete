#pragma once
// A game for tests, without the game.
//
// A FakeGame has every class, method and field that any binding table of the
// program names, with the types the tables say. So a feature's own bindings are
// enough to run it. What the methods do:
//  - "get_X" and "set_X" remember a value per object (per class when static);
//    a getter nobody has set gives zero;
//  - the usual Unity calls work: GameObjects, components, transforms (without a
//    hierarchy of positions), Destroy, Find..., materials, volumes, Shader ids;
//  - everything else returns zero, and On gives it a meaning.
// Every call is counted. A feature that searches for scripts while the player is
// looking (unity.h, "Finding objects") fails its test.
//
//     TEST(MyFeature_DimsTheLamp) {
//         FakeGame game;
//         game.EnterWorld();
//         game.Only("night_mood");
//         Obj* lamp = game.NewGameObject("lamp", {"UnityEngine.Light"});
//         game.Set(lamp /* its Light */, "intensity", 4.0f);
//         ...
//         game.Ticks(10, 0.1f);                    // the runner, ten frames
//         CHECK_EQ(game.Get<float>(light, "intensity"), 2.0f);
//     }
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "fake_gameassembly/fake_gameassembly.h"
#include "feature.h"
#include "frame.h"
#include "settings.h"
#include "unity.h"

namespace sc_test {

using sc::Obj;

// The runtime under the game (fake_gameassembly.h).
const FakeFunctions* Fake();

// One call of a method of the game.
class Call {
public:
    Obj* self = nullptr;
    template <class T>
    T Arg(int i) const {  // 0 is the first after `this`
        T v{};
        std::memcpy(&v, args[i], sizeof(T));
        return v;
    }
    template <class T>
    void Return(T v) {
        if (result && resultSize == static_cast<int>(sizeof(T))) std::memcpy(result, &v, sizeof(T));
    }
    void* const* args = nullptr;
    int count = 0;
    void* result = nullptr;
    int resultSize = 0;
};
using Handler = std::function<void(Call&)>;

class FakeGame {
public:
    // omit: names that this version of the game lacks: "Namespace.Class" or
    // "Namespace.Class::member".
    explicit FakeGame(std::vector<std::string> omit = {});
    ~FakeGame();
    FakeGame(const FakeGame&) = delete;
    FakeGame& operator=(const FakeGame&) = delete;

    // ---- Objects
    Obj* New(const std::string& cls);  // alive, in no scene list unless a component or GameObject
    Obj* NewGameObject(const char* name, const std::vector<std::string>& components = {});
    Obj* Component(Obj* gameObject, const std::string& cls);  // the one it has, or nullptr
    void Kill(Obj* object);                                   // the engine destroyed it
    bool Alive(Obj* object) const;
    int Living(const std::string& cls) const;  // living objects of a class or derived
    Obj* String(const char* text);
    Obj* List(const std::vector<Obj*>& items);
    Obj* HashSet(const std::vector<Obj*>& items);  // nullptr: a place that was used once

    // ---- Properties (get_X, set_X) and fields
    template <class T>
    T Get(Obj* object, const char* property) {
        T v{};
        const auto& bytes = properties_[{object, property}];
        if (bytes.size() == sizeof(T)) std::memcpy(&v, bytes.data(), sizeof(T));
        return v;
    }
    template <class T>
    void Set(Obj* object, const char* property, T value) {
        auto& bytes = properties_[{object, property}];
        bytes.resize(sizeof(T));
        std::memcpy(bytes.data(), &value, sizeof(T));
    }
    // Static ones: the class's full name takes the object's place.
    template <class T>
    T GetStatic(const std::string& cls, const char* property) {
        return Get<T>(ClassKey(cls), property);
    }
    template <class T>
    void SetStatic(const std::string& cls, const char* property, T value) {
        Set(ClassKey(cls), property, value);
    }
    template <class T>
    T& Field(Obj* object, const char* field) {
        return *reinterpret_cast<T*>(FieldAddress(object, field, sizeof(T)));
    }
    template <class T>
    T& StaticField(const std::string& cls, const char* field) {
        return *reinterpret_cast<T*>(StaticAddress(cls, field, sizeof(T)));
    }

    // ---- Methods
    // name: "Namespace.Class::Method", all overloads together.
    void On(const std::string& name, Handler handler) { handlers_[name] = std::move(handler); }
    int Calls(const std::string& name) const;
    void ForgetCalls() { calls_.clear(); }
    // Searches for a script class that features made during Ticks.
    int scriptSearches = 0;
    bool mayAlwaysSearch = false;  // for a tool of developers
    // Two minutes of play for the feature that was chosen with Only.
    void CheckPlaysWithoutSearching();
    void Throw(const char* text);  // from a handler: a C# exception
    void SetParent(const std::string& cls, const std::string& parent);

    // ---- The world
    // A player at `at` with a camera at eye height, in single player, at noon in summer.
    void EnterWorld(sc::Vec3 at = {0, 0, 0});
    void LeaveWorld();
    // What a ray meets; nothing by default.
    std::function<bool(sc::Vec3 origin, sc::Vec3 direction, float distance, sc::RaycastHit* hit)> ray;
    // A frame as world::Fill would give it in the open; change it and Run it.
    sc::Frame frame;
    // Switches this feature on and every other one off.
    sc::Feature& Only(const char* id);
    // Runs the features of the program on `frame`, count times, each dt later.
    // The first two seconds of a world are unseen, as in the game.
    void Ticks(int count, float dt = 0.016f);

private:
    static void OnCall(const void* method, void* const* args, const int* sizes, int count, void* result,
                       int resultSize);
    void Build(const std::vector<std::string>& omit);
    void AddUnity();
    bool IsA(Obj* object, FakeClass* cls) const;
    void NoteSearch(FakeClass* cls);
    Obj* AddComponent(Obj* gameObject, FakeClass* cls);
    Obj* ClassKey(const std::string& cls);
    void* FieldAddress(Obj* object, const char* field, size_t size);
    void* StaticAddress(const std::string& cls, const char* field, size_t size);

    struct Property {
        Obj* object;
        std::string name;
        auto operator<=>(const Property&) const = default;
    };
    std::map<Property, std::vector<uint8_t>> properties_;
    std::map<std::string, Handler> handlers_;
    std::map<std::string, int> calls_;
    std::vector<Obj*> objects_;                    // everything with a native part
    std::map<Obj*, std::vector<Obj*>> components_;  // GameObject -> components
    std::map<Obj*, Obj*> owner_;                   // component -> GameObject
    sc::ManagedRef player_;
    const char* chosen_ = nullptr;
    double inWorld_ = 0;  // seconds, a frame counting for 0.1 at most
    bool ticking_ = false;
};

}  // namespace sc_test
