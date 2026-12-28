#pragma once
// The game's notes about damaged structures, for the tests of the features that
// read them.
#include <algorithm>
#include <string>
#include <vector>

#include "fake_game.h"
#include "il2cpp_api.h"

namespace sc_test {

// Dictionary<object, object> and HashSet<object> as il2cpp lays them out.
inline FakeClass* CollectionClass(const char* name, const char* items, const char* count) {
    FakeClass* c = Fake()->findClass(name);
    if (c) return c;
    c = Fake()->defineClass("", name, "System.Object", -1);
    Fake()->defineField(c, items, "Entry[]", false, 0x18, 8);
    Fake()->defineField(c, count, "System.Int32", false, 0x20, 4);
    return c;
}
inline Obj* Collection(FakeClass* cls, const std::vector<std::vector<Obj*>>& entries) {
    const sc::Il2CppApi& api = sc::Il2CppApi::Get();
    const size_t words = entries.empty() ? 1 : entries[0].size();
    Obj* array = api.NewArray(reinterpret_cast<sc::Il2CppClass*>(Fake()->findClass("UnityEngine.Object")), entries.size() * words);
    Obj** out = reinterpret_cast<Obj**>(api.ArrayData(array));
    for (const auto& e : entries) out = std::copy(e.begin(), e.end(), out);
    Obj* c = api.NewObject(reinterpret_cast<sc::Il2CppClass*>(cls));
    auto* raw = reinterpret_cast<uint8_t*>(c);
    *reinterpret_cast<Obj**>(raw + 0x18) = array;
    *reinterpret_cast<int32_t*>(raw + 0x20) = static_cast<int32_t>(entries.size());
    return c;
}

}  // namespace sc_test
