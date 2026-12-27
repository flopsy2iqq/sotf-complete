#define FAKE_GAMEASSEMBLY_BUILD
#include "fake_gameassembly.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#define EXPORT extern "C" __declspec(dllexport)

struct FakeType {
    std::string name;
};
struct FakeField {
    std::string name;
    FakeType* type;
    int offset;
    int flags;
    FakeClass* owner;
};
struct FakeMethod {
    void* code;  // first, as in il2cpp's MethodInfo
    std::string name;
    FakeType* returns;
    std::vector<FakeType*> params;
    bool isStatic;
    FakeClass* owner;
};
struct FakeClass {
    std::string ns, name, full;  // name: the last part
    FakeClass* outer = nullptr;
    FakeClass* parent = nullptr;
    int valueSize = -1;
    std::deque<FakeMethod> methods;
    std::deque<FakeField> fields;
    std::vector<FakeClass*> nested;
    FakeObject* typeObject = nullptr;
    uint8_t statics[2048] = {};
    int staticsUsed = 0, valueUsed = 0;
    int inits = 0;
};
struct FakeObject {
    FakeClass* cls;
    void* monitor;
};

namespace {

constexpr int kStatic = 0x10;
constexpr int kHeader = 0x10;
constexpr size_t kObjectBytes = 0x4000;  // every field of every class has its own offset
constexpr int kArrayData = 0x20;

struct World {
    bool ready = true;
    std::map<std::string, std::unique_ptr<FakeClass>> classes;
    std::map<std::string, std::unique_ptr<FakeType>> types;
    std::map<std::string, void*> icalls;
    std::vector<std::unique_ptr<uint8_t[]>> memory;
    std::vector<FakeObject*> handles;
    std::map<const FakeObject*, std::string> exceptions;
    int liveHandles = 0, barriers = 0;
    int nextOffset = 0x20;
};
World* g = new World();

FakeType* TypeOf(const std::string& name) {
    auto& t = g->types[name];
    if (!t) t = std::make_unique<FakeType>(FakeType{name});
    return t.get();
}

FakeClass* Lookup(const std::string& full) {
    const auto it = g->classes.find(full);
    return it == g->classes.end() ? nullptr : it->second.get();
}

FakeClass* Make(const std::string& ns, const std::string& name) {
    const std::string full = ns.empty() ? name : ns + "." + name;
    if (FakeClass* c = Lookup(full)) return c;
    auto made = std::make_unique<FakeClass>();
    FakeClass* c = made.get();
    // "List<Ns.X>" is one name: a dot inside <> ends no class.
    const size_t dot = name.find('<') == std::string::npos ? name.rfind('.') : std::string::npos;
    c->ns = ns;
    c->full = full;
    c->name = dot == std::string::npos ? name : name.substr(dot + 1);
    g->classes[full] = std::move(made);
    if (dot != std::string::npos) {
        c->outer = Make(ns, name.substr(0, dot));
        c->outer->nested.push_back(c);
    }
    return c;
}

// The class of a type that was only named: a reference type.
FakeClass* ClassOfType(const std::string& name) {
    if (FakeClass* c = Lookup(name)) return c;
    const size_t end = name.find_first_of("<[");
    const size_t dot = name.rfind('.', end == std::string::npos ? end : end);
    return dot == std::string::npos ? Make("", name) : Make(name.substr(0, dot), name.substr(dot + 1));
}

uint8_t* Allocate(size_t bytes) {
    g->memory.push_back(std::make_unique<uint8_t[]>(bytes));
    return g->memory.back().get();
}

FakeObject* NewObject(FakeClass* cls, size_t bytes = kObjectBytes) {
    auto* o = reinterpret_cast<FakeObject*>(Allocate(bytes));
    o->cls = cls;
    return o;
}

void Reset(bool ready) {
    delete g;
    g = new World();
    g->ready = ready;
    const auto value = [](const char* name, int size) { Make("System", name)->valueSize = size; };
    value("Boolean", 1), value("SByte", 1), value("Byte", 1), value("Char", 2), value("Int16", 2), value("UInt16", 2);
    value("Int32", 4), value("UInt32", 4), value("Single", 4), value("Int64", 8), value("UInt64", 8);
    value("Double", 8), value("IntPtr", 8), value("UIntPtr", 8);
    for (const char* name : {"Object", "String", "Type", "Exception"}) Make("System", name);
    Lookup("System.String")->parent = Lookup("System.Object");
}

FakeClass* DefineClass(const char* ns, const char* name, const char* parent, int valueSize) {
    FakeClass* c = Make(ns, name);
    if (parent) c->parent = ClassOfType(parent);
    c->valueSize = valueSize;
    return c;
}

void DefineField(FakeClass* c, const char* name, const char* type, bool isStatic, int offset, int size) {
    for (FakeField& f : c->fields)
        if (f.name == name) return;  // named by two tables
    int& used = isStatic ? c->staticsUsed : c->valueSize >= 0 ? c->valueUsed : g->nextOffset;
    if (offset < 0) {
        const int align = size >= 8 ? 8 : size >= 4 ? 4 : 1;
        offset = (used + align - 1) / align * align;
        used = offset + size;
    }
    // il2cpp counts the header into the offsets of a value type too.
    if (!isStatic && c->valueSize >= 0) offset += kHeader;
    if (offset + size > static_cast<int>(kObjectBytes)) std::abort();
    c->fields.push_back({name, TypeOf(type), offset, isStatic ? kStatic : 0, c});
}

FakeMethod* DefineMethod(FakeClass* c, const char* name, const char* returns, const char* params, bool isStatic,
                         void* code) {
    std::vector<FakeType*> types;
    std::string list = params;
    for (size_t at = 0; at < list.size();) {
        size_t end = list.find(';', at);
        if (end == std::string::npos) end = list.size();
        types.push_back(TypeOf(list.substr(at, end - at)));
        at = end + 1;
    }
    for (FakeMethod& m : c->methods)
        if (m.name == name && m.params == types && m.returns == TypeOf(returns)) return &m;
    c->methods.push_back({code, name, TypeOf(returns), types, isStatic, c});
    return &c->methods.back();
}

FakeObject* Exception(const char* text) {
    FakeObject* e = NewObject(Lookup("System.Exception"));
    g->exceptions[e] = text;
    return e;
}

const FakeFunctions kFunctions = {
    &Reset,
    [](bool ready) { g->ready = ready; },
    &DefineClass,
    &DefineField,
    &DefineMethod,
    [](const char* name, void* code) { g->icalls[name] = code; },
    [](const char* full) { return Lookup(full); },
    [](FakeClass* c) { return c->full.c_str(); },
    [](const FakeMethod* m) { return m->name.c_str(); },
    [](const FakeMethod* m) { return m->owner; },
    [](const FakeMethod* m) { return m->isStatic; },
    [](FakeObject* type) { return *reinterpret_cast<FakeClass**>(reinterpret_cast<uint8_t*>(type) + kHeader); },
    [](FakeObject* o) { return o->cls; },
    [](FakeClass* c, const char* name) {
        for (; c; c = c->parent)
            for (FakeField& f : c->fields)
                if (f.name == name) return f.offset - (c->valueSize >= 0 && !(f.flags & kStatic) ? kHeader : 0);
        return -1;
    },
    [](FakeClass* c) { return c->statics; },
    &Exception,
    [] { return g->liveHandles; },
    [] { return g->barriers; },
    [](FakeClass* c) { return c->inits; },
};

char g_image;  // the one image, by its address

}  // namespace

FAKE_API const FakeFunctions* fake_functions() { return &kFunctions; }

// ---------------------------------------------------------------- il2cpp

EXPORT void* il2cpp_get_corlib() { return g->ready ? &g_image : nullptr; }
EXPORT void* il2cpp_domain_get() { return g->ready ? &g_image : nullptr; }
EXPORT void* il2cpp_thread_current() { return g->ready ? &g_image : nullptr; }
EXPORT const void** il2cpp_domain_get_assemblies(void*, size_t* count) {
    static const void* list[] = {&g_image};
    *count = 1;
    return list;
}
EXPORT void* il2cpp_assembly_get_image(void* assembly) { return assembly; }

EXPORT FakeClass* il2cpp_class_from_name(void*, const char* ns, const char* name) {
    const std::string full = *ns ? std::string(ns) + "." + name : name;
    FakeClass* c = Lookup(full);
    return c && !c->outer ? c : nullptr;
}
EXPORT FakeClass* il2cpp_class_get_nested_types(FakeClass* c, void** iter) {
    auto& at = *reinterpret_cast<uintptr_t*>(iter);
    return at < c->nested.size() ? c->nested[at++] : nullptr;
}
EXPORT const char* il2cpp_class_get_name(FakeClass* c) { return c->name.c_str(); }
EXPORT FakeClass* il2cpp_class_get_parent(FakeClass* c) { return c->parent; }
EXPORT bool il2cpp_class_is_valuetype(FakeClass* c) { return c->valueSize >= 0; }
EXPORT const FakeMethod* il2cpp_class_get_methods(FakeClass* c, void** iter) {
    auto& at = *reinterpret_cast<uintptr_t*>(iter);
    return at < c->methods.size() ? &c->methods[at++] : nullptr;
}
EXPORT const FakeType* il2cpp_class_get_type(FakeClass* c) { return TypeOf(c->full); }
EXPORT FakeClass* il2cpp_class_from_type(const FakeType* t) { return ClassOfType(t->name); }
EXPORT int32_t il2cpp_class_value_size(FakeClass* c, uint32_t*) { return c->valueSize; }
EXPORT void* il2cpp_class_get_static_field_data(FakeClass* c) { return c->statics; }
EXPORT void il2cpp_runtime_class_init(FakeClass* c) { ++c->inits; }
EXPORT FakeField* il2cpp_class_get_field_from_name(FakeClass* c, const char* name) {
    for (; c; c = c->parent)
        for (FakeField& f : c->fields)
            if (f.name == name) return &f;
    return nullptr;
}

EXPORT const char* il2cpp_method_get_name(const FakeMethod* m) { return m->name.c_str(); }
EXPORT uint32_t il2cpp_method_get_param_count(const FakeMethod* m) { return static_cast<uint32_t>(m->params.size()); }
EXPORT const FakeType* il2cpp_method_get_param(const FakeMethod* m, uint32_t i) { return m->params[i]; }
EXPORT const FakeType* il2cpp_method_get_return_type(const FakeMethod* m) { return m->returns; }
EXPORT FakeClass* il2cpp_method_get_class(const FakeMethod* m) { return m->owner; }
EXPORT uint32_t il2cpp_method_get_flags(const FakeMethod* m, uint32_t*) { return m->isStatic ? kStatic : 0; }

EXPORT char* il2cpp_type_get_name(const FakeType* t) { return _strdup(t->name.c_str()); }
EXPORT void il2cpp_free(void* p) { std::free(p); }
EXPORT FakeObject* il2cpp_type_get_object(const FakeType* t) {
    FakeClass* c = ClassOfType(t->name);
    if (!c->typeObject) {
        c->typeObject = NewObject(Lookup("System.Type"));
        *reinterpret_cast<FakeClass**>(reinterpret_cast<uint8_t*>(c->typeObject) + kHeader) = c;
    }
    return c->typeObject;
}

EXPORT size_t il2cpp_field_get_offset(FakeField* f) { return static_cast<size_t>(f->offset); }
EXPORT int il2cpp_field_get_flags(FakeField* f) { return f->flags; }
EXPORT const FakeType* il2cpp_field_get_type(FakeField* f) { return f->type; }
EXPORT FakeClass* il2cpp_field_get_parent(FakeField* f) { return f->owner; }

EXPORT void* il2cpp_resolve_icall(const char* name) {
    const auto it = g->icalls.find(name);
    return it == g->icalls.end() ? nullptr : it->second;
}

EXPORT FakeClass* il2cpp_object_get_class(FakeObject* o) { return o->cls; }
EXPORT FakeObject* il2cpp_object_new(FakeClass* c) { return NewObject(c); }
EXPORT const FakeMethod* il2cpp_object_get_virtual_method(FakeObject* o, const FakeMethod* m) {
    for (FakeClass* c = o->cls; c; c = c->parent)
        for (const FakeMethod& own : c->methods)
            if (own.name == m->name && own.params == m->params) return &own;
    return m;
}
EXPORT void il2cpp_format_exception(const FakeObject* e, char* out, int size) {
    const auto it = g->exceptions.find(e);
    std::snprintf(out, static_cast<size_t>(size), "%s", it == g->exceptions.end() ? "?" : it->second.c_str());
}

// Strings and arrays lie in memory as il2cpp's do.
EXPORT FakeObject* il2cpp_string_new(const char* utf8) {
    std::wstring wide;
    for (const char* p = utf8; *p; ++p) wide += static_cast<wchar_t>(static_cast<unsigned char>(*p));  // Latin only
    FakeObject* s = NewObject(Lookup("System.String"), 0x14 + (wide.size() + 1) * 2);
    auto* raw = reinterpret_cast<uint8_t*>(s);
    *reinterpret_cast<int32_t*>(raw + 0x10) = static_cast<int32_t>(wide.size());
    std::memcpy(raw + 0x14, wide.c_str(), (wide.size() + 1) * 2);
    return s;
}
EXPORT int32_t il2cpp_string_length(FakeObject* s) {
    return *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(s) + 0x10);
}
EXPORT const wchar_t* il2cpp_string_chars(FakeObject* s) {
    return reinterpret_cast<const wchar_t*>(reinterpret_cast<uint8_t*>(s) + 0x14);
}
EXPORT FakeObject* il2cpp_array_new(FakeClass* element, uintptr_t length) {
    const size_t each = element->valueSize >= 0 ? static_cast<size_t>(element->valueSize) : sizeof(void*);
    FakeObject* a = NewObject(ClassOfType(element->full + "[]"), kArrayData + length * each + 1);
    *reinterpret_cast<uintptr_t*>(reinterpret_cast<uint8_t*>(a) + 0x18) = length;
    return a;
}
EXPORT uint32_t il2cpp_array_length(FakeObject* a) {
    return static_cast<uint32_t>(*reinterpret_cast<uintptr_t*>(reinterpret_cast<uint8_t*>(a) + 0x18));
}
EXPORT uint32_t il2cpp_array_object_header_size() { return kArrayData; }

// System.Type objects are kept for good, once per class (ClassRef::Type).
static bool Counts(FakeObject* o) { return o->cls != Lookup("System.Type"); }
EXPORT uintptr_t il2cpp_gchandle_new(FakeObject* o, bool) {
    g->handles.push_back(o);
    if (Counts(o)) ++g->liveHandles;
    return g->handles.size();
}
EXPORT FakeObject* il2cpp_gchandle_get_target(uintptr_t h) { return h && h <= g->handles.size() ? g->handles[h - 1] : nullptr; }
EXPORT void il2cpp_gchandle_free(uintptr_t h) {
    if (!h || h > g->handles.size() || !g->handles[h - 1]) return;
    if (Counts(g->handles[h - 1])) --g->liveHandles;
    g->handles[h - 1] = nullptr;
}
EXPORT void il2cpp_gc_wbarrier_set_field(FakeObject*, void** address, void* value) {
    *address = value;
    ++g->barriers;
}
