#pragma once
// A stand-in for GameAssembly.dll: the il2cpp_* functions core/il2cpp_api.cpp
// uses, over classes, methods and fields that the test program defines through
// the functions below. fake_game.h builds a whole game with them; tests use
// that, not this.
#include <cstdint>

#ifdef FAKE_GAMEASSEMBLY_BUILD
#define FAKE_API extern "C" __declspec(dllexport)
#else
#define FAKE_API extern "C" __declspec(dllimport)
#endif

struct FakeClass;
struct FakeMethod;  // the first member is the code, as in il2cpp's MethodInfo
struct FakeObject;

struct FakeFunctions {
    void (*reset)(bool ready);  // forgets everything; ready: is the runtime up
    void (*setReady)(bool ready);
    // name: "Namespace.Outer.Inner"; ns: how much of it is the namespace.
    // valueSize: bytes of a struct or enum, -1 for a class. parent may be nullptr.
    FakeClass* (*defineClass)(const char* ns, const char* name, const char* parent, int valueSize);
    // offset -1: a free place of size bytes.
    void (*defineField)(FakeClass*, const char* name, const char* type, bool isStatic, int offset, int size);
    // params: "System.Int32;UnityEngine.Object"
    FakeMethod* (*defineMethod)(FakeClass*, const char* name, const char* returns, const char* params, bool isStatic,
                                void* code);
    void (*defineIcall)(const char* name, void* code);
    FakeClass* (*findClass)(const char* fullName);
    const char* (*className)(FakeClass*);  // the full one
    const char* (*methodName)(const FakeMethod*);
    FakeClass* (*methodClass)(const FakeMethod*);
    bool (*methodStatic)(const FakeMethod*);
    FakeClass* (*typeClass)(FakeObject* systemType);  // of a System.Type object
    FakeClass* (*objectClass)(FakeObject*);
    int (*fieldOffset)(FakeClass*, const char* name);
    uint8_t* (*staticData)(FakeClass*);
    FakeObject* (*exception)(const char* text);
    int (*handles)();        // GC handles that exist, those of System.Type objects aside
    int (*barriers)();       // references stored with a write barrier
    int (*inits)(FakeClass*);  // calls of il2cpp_runtime_class_init
};
FAKE_API const FakeFunctions* fake_functions();
