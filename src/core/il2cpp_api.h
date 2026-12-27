#pragma once
// Everything the mod asks the game's scripting runtime, by NAME, through the
// il2cpp_* functions GameAssembly.dll exports. No offset or address of one
// game build is compiled in: classes, methods and fields are looked up at run
// time, and their parameter and field types are compared with what the caller
// expects, so that a game update makes a lookup fail with a reason instead of
// reading the wrong memory.
//
// Features do not use this class directly. They write their names down with
// the macros of bind.h and call the helpers of unity.h.
//
// Threads: every call except Bind and RuntimeReady needs a thread that is
// attached to the runtime. The mod calls them on Unity's main thread only.
//
// Managed objects: the garbage collector does not move objects, but it frees
// what only native memory refers to. A pointer on the stack of the main
// thread keeps its object alive for the duration of a tick; anything kept
// longer needs a ManagedRef.
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace sc {

struct Il2CppClass;
struct Il2CppMethod;   // MethodInfo: its first member is the compiled function
struct Il2CppField;
struct Il2CppType;
struct Il2CppImage;
struct Il2CppObject;

// Any managed object: a component, a list, a string.
using Obj = Il2CppObject;

// A method and the exact types it must have, in il2cpp_type_get_name's
// spelling ("System.Int32", "Namespace.Outer.Nested&").
struct MethodSpec {
    std::string name;
    std::vector<std::string> params;
    std::string returns = "System.Void";
    bool prefix = false;  // name is the start of a compiler-generated name ("<Render>b__")
    int isStatic = -1;    // 1 static, 0 instance, -1 either
};

struct FieldInfo {
    int offset = -1;                // from the object's start; from the raw struct for a value type; in the static data
    bool isStatic = false;
    Il2CppClass* owner = nullptr;   // the class that declares it
    Il2CppClass* type = nullptr;
};

class Il2CppApi {
public:
    static Il2CppApi& Get();

    // Looks up the exports of GameAssembly.dll. False with the missing names.
    bool Bind(HMODULE gameAssembly, std::string* error);
    bool Bound() const { return module_ != nullptr; }
    HMODULE Module() const { return module_; }
    // The runtime is initialised and the calling thread is attached to it.
    // Safe at any time after Bind.
    bool RuntimeReady() const;
    void Unbind();  // tests
    // Changes with every Unbind: what was cached about classes is void then.
    // Never 0, so that a cache can start with 0 for "nothing looked up yet".
    int Generation() const { return generation_; }

    // A nested class is named with its outer classes: "Outer.Inner".
    Il2CppClass* FindClass(const std::string& ns, const std::string& name, std::string* error) const;
    // Of cls or a base class.
    const Il2CppMethod* FindMethod(Il2CppClass* cls, const MethodSpec& spec, std::string* error) const;
    // The compiled function, checked to lie in executable code of GameAssembly.dll.
    void* MethodCode(const Il2CppMethod* method, std::string* error) const;
    // The field's offset from the start of the object, or of the raw struct
    // for a value type; -1 when it is missing, static or of another type.
    // type may be nullptr (any).
    int FieldOffset(Il2CppClass* cls, const char* name, const char* type, std::string* error) const;
    // Instance or static, of cls or a base class, with its exact type (nullptr: any).
    bool FindField(Il2CppClass* cls, const char* name, const char* type, bool isStatic, FieldInfo* out,
                   std::string* error) const;
    // An internal call of UnityPlayer.dll, such as "UnityEngine.Cursor::get_visible".
    void* ResolveIcall(const char* name) const;

    std::string ClassName(Il2CppClass* cls) const;  // without the namespace; "" for nullptr
    Il2CppClass* ParentClass(Il2CppClass* cls) const;
    // Runs the class's static constructor if nobody has yet. The game's own
    // code does this before the first static access; so must we.
    void InitClass(Il2CppClass* cls) const;
    uint8_t* StaticData(Il2CppClass* cls) const;  // after InitClass; nullptr without static fields
    Il2CppClass* MethodClass(const Il2CppMethod* method) const;
    // The override of method that object's class has.
    const Il2CppMethod* VirtualMethod(Obj* object, const Il2CppMethod* method) const;
    // Size of a value type without the object header; -1 for a reference type.
    int ValueSize(Il2CppClass* cls) const;
    Il2CppClass* ClassOf(Il2CppObject* object) const;
    bool IsA(Il2CppObject* object, Il2CppClass* cls) const;  // the class itself or a base class
    Il2CppObject* TypeObject(Il2CppClass* cls) const;        // System.Type, for GetComponent(Type)

    Il2CppObject* NewString(const char* utf8) const;
    std::string StringText(Il2CppObject* string) const;
    Il2CppObject* NewObject(Il2CppClass* cls) const;  // no constructor call
    Il2CppObject* NewArray(Il2CppClass* element, size_t length) const;
    size_t ArrayLength(Il2CppObject* array) const;   // 0 for nullptr
    uint8_t* ArrayData(Il2CppObject* array) const;   // the first element
    // Stores a reference in a field or array element of a managed object. The
    // collector is incremental, so it has to be told: a plain store can lose
    // the object it points to.
    void WriteReference(Il2CppObject* holder, void* address, Il2CppObject* value) const;
    // The text of a managed exception, one line.
    std::string ExceptionText(Il2CppObject* exception) const;

    // Tests define their methods in the test program, not in GameAssembly.dll.
    void AllowCodeOutsideForTest(bool allow) { any_code_ = allow; }

    uintptr_t NewHandle(Il2CppObject* object) const;
    Il2CppObject* HandleTarget(uintptr_t handle) const;
    void FreeHandle(uintptr_t handle) const;

private:
    struct Exports;
    std::string TypeName(const Il2CppType* type) const;
    std::string Signature(const Il2CppMethod* method) const;

    int generation_ = 1;
    HMODULE module_ = nullptr;
    Exports* e_ = nullptr;
    bool any_code_ = false;
};

// Keeps a managed object alive across frames (a strong GC handle).
class ManagedRef {
public:
    ManagedRef() = default;
    ~ManagedRef() { Reset(); }
    ManagedRef(const ManagedRef&) = delete;
    ManagedRef& operator=(const ManagedRef&) = delete;
    ManagedRef(ManagedRef&& other) noexcept : handle_(other.handle_) { other.handle_ = 0; }
    ManagedRef& operator=(ManagedRef&& other) noexcept {
        std::swap(handle_, other.handle_);
        return *this;
    }
    void Set(Il2CppObject* object);
    Il2CppObject* Get() const;
    void Reset();
    explicit operator bool() const { return handle_ != 0; }

private:
    uintptr_t handle_ = 0;
};

// The spelling both sides of a type comparison are brought to: '+' and '/'
// between nested names become '.', and the "`1" of a generic class and the
// spaces between type arguments go.
std::string NormalizeTypeName(std::string name);

// Copies size bytes; false instead of a crash when from cannot be read.
bool SafeRead(const void* from, void* to, size_t size);
template <class T>
bool SafeReadAt(const void* base, int offset, T* out) {
    if (!base || offset < 0) return false;
    return SafeRead(static_cast<const uint8_t*>(base) + offset, out, sizeof(T));
}

}  // namespace sc
