#pragma once
// The names a feature uses from the game, written down once per file as
// literals. One table does three jobs:
//  - the compiler refuses a literal whose types do not fit the C++ types;
//  - tools/check_bindings.py compares every literal with the game's dump;
//  - at run time Resolve looks every name up with its exact types, and a miss
//    turns off only the feature that asked, with the reason in the log.
//
//     namespace sc { namespace {
//     SC_BINDINGS("my_feature");
//     SC_CLASS(LocalPlayer, "TheForest.Utils", "LocalPlayer");
//     SC_METHOD(IsInCaves, LocalPlayer, "static System.Boolean get_IsInCaves()", bool());
//     SC_CLASS(Transform, "UnityEngine", "Transform");
//     SC_METHOD(GetPosition, Transform, "UnityEngine.Vector3 get_position()", Vec3(Obj*));
//     SC_FIELD(Body, LocalPlayer, "UnityEngine.Transform _transform", Obj*);
//     SC_FIELD(Instance, LocalPlayer, "static TheForest.Utils.LocalPlayer _instance", Obj*);
//     } }
//     ...
//     if (IsInCaves()) { Vec3 p = GetPosition(Body.Get(Instance.Get())); }
//
// tools/dump_query.py prints a class in this very form.
//
// The literal is C#: "[static] ReturnType Name(ParameterTypes)" with full type
// names and without parameter names; nested classes as Outer.Inner, ref/out/in
// parameters with '&', arrays with []. The C++ type of a method is that of the
// compiled function: `this` comes first for an instance method (Obj*, or a
// pointer to the struct for a method of a value type).
//   System.Boolean bool, System.Int32 int32_t, System.Single float, ...
//   an enum              its integer type, int32_t nearly always
//   a class, a string    Obj*
//   a struct             the type declared with SC_VALUE_TYPE (types.h)
//   X&                   a pointer to the C++ type of X
//
// Calling is a direct call of the compiled function: no boxing, no allocation,
// a few nanoseconds. A C# exception comes out as a C++ exception; the guard
// around every feature stage catches it (guard.h), so features do not.
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>

#include "il2cpp_api.h"
#include "types.h"

namespace sc {

// ---- The literal, taken apart. Used by the compiler and at run time.
struct Signature {
    bool isStatic = false;
    std::string_view type;  // the return type, or the field's type
    std::string_view name;
    std::array<std::string_view, 16> params{};
    int count = -1;  // -1: no parameter list, a field
};

constexpr Signature ParseSignature(std::string_view s) {
    Signature r;
    if (s.starts_with("static ")) {
        r.isStatic = true;
        s.remove_prefix(7);
    }
    // The type ends at the first space outside of <>.
    int depth = 0;
    size_t i = 0;
    for (; i < s.size(); ++i) {
        if (s[i] == '<') ++depth;
        if (s[i] == '>') --depth;
        if (s[i] == ' ' && depth == 0) break;
    }
    r.type = s.substr(0, i);
    s.remove_prefix(i < s.size() ? i + 1 : i);
    const size_t open = s.find('(');
    r.name = s.substr(0, open);
    if (open == std::string_view::npos) return r;
    r.count = 0;
    s = s.substr(open + 1);
    if (!s.empty() && s.back() == ')') s.remove_suffix(1);
    while (!s.empty() && r.count < static_cast<int>(r.params.size())) {
        depth = 0;
        for (i = 0; i < s.size(); ++i) {
            if (s[i] == '<') ++depth;
            if (s[i] == '>') --depth;
            if (s[i] == ',' && depth == 0) break;
        }
        r.params[static_cast<size_t>(r.count++)] = s.substr(0, i);
        s.remove_prefix(i < s.size() ? i + 1 : i);
        while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    }
    return r;
}

namespace detail {

// Tests: what a method of the fake game does when it is called. args point to
// the arguments, `this` first, of the given sizes; result to room for the
// return value.
using TestCall = void (*)(const void* method, void* const* args, const int* sizes, int count, void* result,
                          int resultSize);
extern TestCall g_testCall;

// The C# types whose C++ type is fixed.
constexpr bool IsKnownValueType(std::string_view t) {
    constexpr std::string_view kNames[] = {
        "System.Void",   "System.Boolean", "System.Char",   "System.SByte",  "System.Byte",
        "System.Int16",  "System.UInt16",  "System.Int32",  "System.UInt32", "System.Int64",
        "System.UInt64", "System.Single",  "System.Double", "UnityEngine.Vector2", "UnityEngine.Vector3",
        "UnityEngine.Vector4", "UnityEngine.Quaternion", "UnityEngine.Color", "UnityEngine.Vector3Int",
        "UnityEngine.Bounds", "UnityEngine.Rect", "UnityEngine.Ray", "UnityEngine.Matrix4x4",
        "UnityEngine.LayerMask", "UnityEngine.RaycastHit"};
    for (const auto n : kNames)
        if (n == t) return true;
    return false;
}

template <class T>
constexpr bool TypeFits(std::string_view t) {
    if constexpr (std::is_void_v<T>) {
        return t == "System.Void";
    } else if constexpr (!ValueTypeName<T>::value.empty()) {
        return t == ValueTypeName<T>::value;
    } else if constexpr (std::is_pointer_v<T>) {
        return t.ends_with("&") || t == "System.IntPtr" || t == "System.UIntPtr" || !IsKnownValueType(t);
    } else if constexpr (std::is_same_v<T, bool>) {
        return t == "System.Boolean";
    } else if constexpr (std::is_same_v<T, float>) {
        return t == "System.Single";
    } else if constexpr (std::is_same_v<T, double>) {
        return t == "System.Double";
    } else if constexpr (std::is_integral_v<T>) {
        // The matching integer type, or an enum (its size is checked against
        // the dump and again when it is resolved).
        constexpr bool kSigned = std::is_signed_v<T>;
        if (!IsKnownValueType(t)) return !t.ends_with("&") && !t.ends_with("]") && t != "System.IntPtr";
        if (t == "System.Char") return sizeof(T) == 2;
        return t == (sizeof(T) == 1   ? (kSigned ? "System.SByte" : "System.Byte")
                     : sizeof(T) == 2 ? (kSigned ? "System.Int16" : "System.UInt16")
                     : sizeof(T) == 4 ? (kSigned ? "System.Int32" : "System.UInt32")
                                      : (kSigned ? "System.Int64" : "System.UInt64"));
    } else {
        return false;  // a struct without SC_VALUE_TYPE
    }
}

template <class F>
struct MethodFits;
template <class R, class... A>
struct MethodFits<R(A...)> {
    static constexpr bool Check(std::string_view literal) {
        const Signature s = ParseSignature(literal);
        const int self = s.isStatic ? 0 : 1;
        if (s.count < 0 || s.count + self != static_cast<int>(sizeof...(A)) || !TypeFits<R>(s.type)) return false;
        if constexpr (sizeof...(A) > 0) {
            const bool pointers[] = {std::is_pointer_v<A>...};
            if (self && !pointers[0]) return false;
            const auto fits = {+[](std::string_view t) { return TypeFits<A>(t); }...};
            int i = 0;
            for (const auto fit : fits) {
                if (i >= self && !fit(s.params[static_cast<size_t>(i - self)])) return false;
                ++i;
            }
        }
        return true;
    }
};

template <class T>
constexpr bool FieldFits(std::string_view literal) {
    const Signature s = ParseSignature(literal);
    return s.count < 0 && !s.name.empty() && !std::is_void_v<T> && TypeFits<T>(s.type);
}

}  // namespace detail

// ---- The table

class BindTable;

class Binding {
public:
    Binding(BindTable& table, const char* literal, bool optional);
    Binding(const Binding&) = delete;
    Binding& operator=(const Binding&) = delete;
    virtual bool Resolve(std::string* error) = 0;
    virtual void Forget() = 0;  // tests: a new fake game follows

    const char* Literal() const { return literal_; }
    bool Optional() const { return optional_; }
    // Found. Only worth asking for an SC_OPTIONAL_* binding: the feature does
    // not run when one of the others is missing.
    explicit operator bool() const { return resolved_; }

    const Binding* Next() const { return next_; }

protected:
    ~Binding() = default;
    friend class BindTable;
    const char* literal_;
    bool optional_;
    bool resolved_ = false;
    Binding* next_ = nullptr;
};

class BindTable {
public:
    explicit BindTable(const char* owner);
    BindTable(const BindTable&) = delete;
    BindTable& operator=(const BindTable&) = delete;

    // Looks every name up, once; later calls return the same answer. *error
    // lists all names that are missing or have another type.
    bool Resolve(std::string* error);
    bool Resolved() const { return state_ == 1; }
    void Forget();  // tests

    const char* Owner() const { return owner_; }
    const Binding* First() const { return first_; }
    const BindTable* Next() const { return next_; }
    static const BindTable* All();  // every table of the program
    static void ForgetAll();        // tests

private:
    friend class Binding;
    const char* owner_;
    Binding* first_ = nullptr;
    Binding* last_ = nullptr;
    BindTable* next_ = nullptr;
    int state_ = 0;  // 0 not tried, 1 all found, -1 something is missing
    std::string error_;
};

// ---- What the macros define

class ClassRef : public Binding {
public:
    ClassRef(BindTable& t, const char* ns, const char* name, bool optional = false)
        : Binding(t, name, optional), ns_(ns) {}
    bool Resolve(std::string* error) override;
    void Forget() override;
    Il2CppClass* Get() const { return cls_; }
    Obj* Type() const;                                         // System.Type
    bool Is(Obj* object) const { return Il2CppApi::Get().IsA(object, cls_); }  // or derived from it
    const char* Namespace() const { return ns_; }
    const char* Name() const { return literal_; }

protected:
    const char* ns_;
    Il2CppClass* cls_ = nullptr;
    mutable ManagedRef type_;
};

// The class of a field's type: how to get at List<string> and other generic
// classes, which have no name of their own to look up.
class FieldClassRef : public ClassRef {
public:
    FieldClassRef(BindTable& t, const ClassRef& holder, const char* literal, bool optional = false)
        : ClassRef(t, "", literal, optional), holder_(holder) {}
    bool Resolve(std::string* error) override;
    const ClassRef& Holder() const { return holder_; }

private:
    const ClassRef& holder_;
};

class MethodBase : public Binding {
public:
    MethodBase(BindTable& t, const ClassRef& cls, const char* literal, void* stub, bool isVirtual, bool optional)
        : Binding(t, literal, optional), cls_(cls), stub_(stub), virtual_(isVirtual) {}
    bool Resolve(std::string* error) override;
    void Forget() override;
    const Il2CppMethod* Info() const { return info_; }
    void* Address() const { return code_; }  // for a hook; nullptr for an abstract method
    const ClassRef& Class() const { return cls_; }
    void* TestStub() const { return stub_; }  // tests: a function of this type that calls g_testCall

protected:
    void Prepare() const;                       // throws when the name was not found
    const ClassRef& cls_;
    void* stub_;
    bool virtual_;
    const Il2CppMethod* info_ = nullptr;
    void* code_ = nullptr;
    mutable bool ready_ = false;
};

template <class F>
class Method;
template <class R, class... A>
class Method<R(A...)> : public MethodBase {
public:
    using Fn = R (*)(A..., const void* method);
    Method(BindTable& t, const ClassRef& cls, const char* literal, bool isVirtual = false, bool optional = false)
        : MethodBase(t, cls, literal, reinterpret_cast<void*>(&Stub), isVirtual, optional) {}

    R operator()(A... a) const {
        if (!ready_) Prepare();
        if constexpr (sizeof...(A) > 0) {
            if (virtual_) return CallVirtual(a...);
        }
        return reinterpret_cast<Fn>(code_)(a..., info_);
    }

private:
    template <class First, class... Rest>
    R CallVirtual(First self, Rest... rest) const {
        const Il2CppMethod* m = nullptr;
        if constexpr (std::is_same_v<First, Obj*>) m = Il2CppApi::Get().VirtualMethod(self, info_);
        void* code = nullptr;
        if (!m || !SafeRead(m, &code, sizeof(code)) || !code) throw std::runtime_error("no override to call");
        return reinterpret_cast<Fn>(code)(self, rest..., m);
    }
    static R Stub(A... a, const void* method) {
        void* args[] = {const_cast<void*>(static_cast<const void*>(&a))..., nullptr};
        const int sizes[] = {static_cast<int>(sizeof(A))..., 0};
        if constexpr (std::is_void_v<R>) {
            if (detail::g_testCall) detail::g_testCall(method, args, sizes, sizeof...(A), nullptr, 0);
        } else {
            R r{};
            if (detail::g_testCall) detail::g_testCall(method, args, sizes, sizeof...(A), &r, sizeof(r));
            return r;
        }
    }
};

class FieldBase : public Binding {
public:
    FieldBase(BindTable& t, const ClassRef& cls, const char* literal, int size, bool optional)
        : Binding(t, literal, optional), cls_(cls), size_(size) {}
    bool Resolve(std::string* error) override;
    void Forget() override;
    int Offset() const { return info_.offset; }
    const ClassRef& Class() const { return cls_; }
    int Size() const { return size_; }  // of the C++ type

protected:
    uint8_t* StaticAddress() const;
    const ClassRef& cls_;
    int size_;
    FieldInfo info_;
    mutable uint8_t* static_ = nullptr;
};

template <class T, bool Static>
class Field;

// An instance field. Reading through nullptr gives zero, so that a chain of
// Get calls ends in nullptr when a link is missing; writing to it does nothing.
template <class T>
class Field<T, false> : public FieldBase {
public:
    Field(BindTable& t, const ClassRef& cls, const char* literal, bool optional = false)
        : FieldBase(t, cls, literal, static_cast<int>(sizeof(T)), optional) {}
    // Where the field is, inside an object or a raw struct.
    T* In(const void* object) const {
        if (!resolved_) throw std::runtime_error(std::string("not found: ") + literal_);
        return object ? reinterpret_cast<T*>(static_cast<uint8_t*>(const_cast<void*>(object)) + info_.offset) : nullptr;
    }
    T Get(const void* object) const {
        const T* p = In(object);
        return p ? *p : T{};
    }
    void Set(Obj* object, T value) const {
        T* p = In(object);
        if (!p) return;
        if constexpr (std::is_same_v<T, Obj*>) {
            Il2CppApi::Get().WriteReference(object, p, value);
        } else {
            *p = value;
        }
    }
};

template <class T>
class Field<T, true> : public FieldBase {
public:
    Field(BindTable& t, const ClassRef& cls, const char* literal, bool optional = false)
        : FieldBase(t, cls, literal, static_cast<int>(sizeof(T)), optional) {}
    T Get() const { return *reinterpret_cast<const T*>(StaticAddress()); }
    void Set(T value) const {
        if constexpr (std::is_same_v<T, Obj*>) {
            Il2CppApi::Get().WriteReference(nullptr, StaticAddress(), value);
        } else {
            *reinterpret_cast<T*>(StaticAddress()) = value;
        }
    }
};

class IcallBase : public Binding {
public:
    IcallBase(BindTable& t, const char* literal, void* stub, bool optional)
        : Binding(t, literal, optional), stub_(stub) {}
    bool Resolve(std::string* error) override;
    void Forget() override;
    void* TestStub() const { return stub_; }

protected:
    void* stub_;
    void* code_ = nullptr;
};

template <class F>
class Icall;
template <class R, class... A>
class Icall<R(A...)> : public IcallBase {
public:
    Icall(BindTable& t, const char* literal, bool optional = false)
        : IcallBase(t, literal, reinterpret_cast<void*>(&Stub), optional) {}
    R operator()(A... a) const {
        if (!code_) throw std::runtime_error(std::string("not found: ") + literal_);
        return reinterpret_cast<R (*)(A...)>(code_)(a...);
    }

private:
    static R Stub(A...) {  // an internal call does not know its own name; tests see only that it was called
        if constexpr (!std::is_void_v<R>) return R{};
    }
};

}  // namespace sc

// ---- The macros. One per line of the table; the literals must stay plain
// string literals, because check_bindings.py reads them as text.

// Opens the file's table. owner is the feature's id, for the log.
#define SC_BINDINGS(owner) static ::sc::BindTable sc_bindings{owner}

// SC_CLASS(variable, "Namespace", "Outer.Inner");
#define SC_CLASS(var, ns, name) static ::sc::ClassRef var{sc_bindings, ns, name}
// SC_CLASS_OF_FIELD(variable, HolderClass, "FieldType _field"); the class of the field's type.
#define SC_CLASS_OF_FIELD(var, cls, literal) static ::sc::FieldClassRef var{sc_bindings, cls, literal}

#define SC_CHECK_METHOD_(literal, ...)                                        \
    static_assert(::sc::detail::MethodFits<__VA_ARGS__>::Check(literal),      \
                  "the C++ signature does not fit the literal: " literal)
// SC_METHOD(variable, Class, "[static] Type Name(Types)", CppType(CppTypes));
#define SC_METHOD(var, cls, literal, ...)      \
    SC_CHECK_METHOD_(literal, __VA_ARGS__);    \
    static ::sc::Method<__VA_ARGS__> var{sc_bindings, cls, literal}
// The same, but calls the override of the object's own class. For abstract and
// virtual methods; the name is looked up in the class given here.
#define SC_VIRTUAL(var, cls, literal, ...)     \
    SC_CHECK_METHOD_(literal, __VA_ARGS__);    \
    static ::sc::Method<__VA_ARGS__> var{sc_bindings, cls, literal, true}

#define SC_FIELD_TYPE_(literal, ...) ::sc::Field<__VA_ARGS__, ::sc::ParseSignature(literal).isStatic>
#define SC_CHECK_FIELD_(literal, ...)                                 \
    static_assert(::sc::detail::FieldFits<__VA_ARGS__>(literal),      \
                  "the C++ type does not fit the literal: " literal)
// SC_FIELD(variable, Class, "[static] Type _name", CppType);
// var.Get(object), var.Set(object, value), var.In(object); static: var.Get(), var.Set(value).
#define SC_FIELD(var, cls, literal, ...)       \
    SC_CHECK_FIELD_(literal, __VA_ARGS__);     \
    static SC_FIELD_TYPE_(literal, __VA_ARGS__) var{sc_bindings, cls, literal}

// SC_ICALL(variable, "[static] Type Namespace.Class::Name(Types)", CppType(CppTypes));
// An internal call of UnityPlayer.dll. A method of the same name does the same
// and is checked better; use this for calls that have no method of their own.
#define SC_ICALL(var, literal, ...)            \
    SC_CHECK_METHOD_(literal, __VA_ARGS__);    \
    static ::sc::Icall<__VA_ARGS__> var{sc_bindings, literal}

// An internal call UnityPlayer.dll has although the game's C# declares it no
// more (the build strips what the game does not use). Only its name can be
// checked, so take the types from Unity's published C# source for 2022.2: the
// engine's side of a struct method is "Name_Injected" with the struct and every
// other struct argument as pointers.
#define SC_ENGINE_ICALL(var, literal, ...) SC_ICALL(var, literal, __VA_ARGS__)

// SC_ENUM(kHeavy, "TheForest.World.WeatherSystem.RainType.Heavy", 3); defines
// an int32_t constant whose value check_bindings.py compares with the game.
#define SC_ENUM(var, name, value) [[maybe_unused]] static constexpr int32_t var = value

// The feature runs without these; test with if (var).
#define SC_OPTIONAL_CLASS(var, ns, name) static ::sc::ClassRef var{sc_bindings, ns, name, true}
#define SC_OPTIONAL_METHOD(var, cls, literal, ...) \
    SC_CHECK_METHOD_(literal, __VA_ARGS__);        \
    static ::sc::Method<__VA_ARGS__> var{sc_bindings, cls, literal, false, true}
#define SC_OPTIONAL_FIELD(var, cls, literal, ...)  \
    SC_CHECK_FIELD_(literal, __VA_ARGS__);         \
    static SC_FIELD_TYPE_(literal, __VA_ARGS__) var{sc_bindings, cls, literal, true}
