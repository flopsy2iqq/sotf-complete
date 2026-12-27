#include "il2cpp_api.h"

#include <cstring>

namespace sc {

namespace {

// Il2CppObject: the class pointer and the monitor. Field offsets of value
// types count it, although an unboxed struct does not have it.
constexpr int kObjectHeader = 16;

// module nullptr: executable code anywhere.
bool ExecutableIn(HMODULE module, const void* code) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!code || !VirtualQuery(code, &mbi, sizeof(mbi))) return false;
    constexpr DWORD kExecute =
        PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return (!module || mbi.AllocationBase == module) && mbi.State == MEM_COMMIT && (mbi.Protect & kExecute) != 0;
}

void Set(std::string* error, const std::string& text) {
    if (error) *error = text;
}

}  // namespace

struct Il2CppApi::Exports {
    const Il2CppImage* (*get_corlib)();
    void* (*domain_get)();
    void* (*thread_current)();
    const void** (*domain_get_assemblies)(const void* domain, size_t* count);
    const Il2CppImage* (*assembly_get_image)(const void* assembly);
    Il2CppClass* (*class_from_name)(const Il2CppImage*, const char* ns, const char* name);
    Il2CppClass* (*class_get_nested_types)(Il2CppClass*, void** iter);
    const char* (*class_get_name)(Il2CppClass*);
    Il2CppClass* (*class_get_parent)(Il2CppClass*);
    bool (*class_is_valuetype)(const Il2CppClass*);
    const Il2CppMethod* (*class_get_methods)(Il2CppClass*, void** iter);
    const Il2CppType* (*class_get_type)(Il2CppClass*);
    Il2CppClass* (*class_from_type)(const Il2CppType*);
    const char* (*method_get_name)(const Il2CppMethod*);
    uint32_t (*method_get_param_count)(const Il2CppMethod*);
    const Il2CppType* (*method_get_param)(const Il2CppMethod*, uint32_t index);
    const Il2CppType* (*method_get_return_type)(const Il2CppMethod*);
    char* (*type_get_name)(const Il2CppType*);
    void (*free)(void*);
    Il2CppField* (*class_get_field_from_name)(Il2CppClass*, const char* name);
    size_t (*field_get_offset)(Il2CppField*);
    int (*field_get_flags)(Il2CppField*);
    const Il2CppType* (*field_get_type)(Il2CppField*);
    void* (*resolve_icall)(const char* name);
    Il2CppObject* (*type_get_object)(const Il2CppType*);
    Il2CppClass* (*object_get_class)(Il2CppObject*);
    Il2CppObject* (*object_new)(const Il2CppClass*);
    void (*format_exception)(const Il2CppObject* exc, char* message, int size);
    Il2CppObject* (*string_new)(const char*);
    int32_t (*string_length)(Il2CppObject*);
    const wchar_t* (*string_chars)(Il2CppObject*);
    uintptr_t (*gchandle_new)(Il2CppObject*, bool pinned);
    Il2CppObject* (*gchandle_get_target)(uintptr_t);
    void (*gchandle_free)(uintptr_t);
    uint32_t (*array_object_header_size)();
    uint32_t (*array_length)(Il2CppObject*);
    Il2CppObject* (*array_new)(Il2CppClass* element, uintptr_t length);
    Il2CppClass* (*field_get_parent)(Il2CppField*);
    void* (*class_get_static_field_data)(const Il2CppClass*);
    void (*runtime_class_init)(Il2CppClass*);
    Il2CppClass* (*method_get_class)(const Il2CppMethod*);
    uint32_t (*method_get_flags)(const Il2CppMethod*, uint32_t* iflags);
    const Il2CppMethod* (*object_get_virtual_method)(Il2CppObject*, const Il2CppMethod*);
    int32_t (*class_value_size)(Il2CppClass*, uint32_t* align);
    void (*gc_wbarrier_set_field)(Il2CppObject* holder, void** address, void* value);
};

Il2CppApi& Il2CppApi::Get() {
    static Il2CppApi* api = new Il2CppApi();  // never destroyed: hooks may outlive the statics
    return *api;
}

bool Il2CppApi::Bind(HMODULE module, std::string* error) {
    if (module_) return module_ == module;
    static Exports exports;
    std::string missing;
    const auto get = [&](const char* name, auto& fn) {
        const std::string full = std::string("il2cpp_") + name;
        void* p = reinterpret_cast<void*>(GetProcAddress(module, full.c_str()));
        if (!p) missing += (missing.empty() ? "" : ", ") + full;
        std::memcpy(&fn, &p, sizeof(p));
    };
#define SC_GET(member) get(#member, exports.member)
    SC_GET(get_corlib);
    SC_GET(domain_get);
    SC_GET(thread_current);
    SC_GET(domain_get_assemblies);
    SC_GET(assembly_get_image);
    SC_GET(class_from_name);
    SC_GET(class_get_nested_types);
    SC_GET(class_get_name);
    SC_GET(class_get_parent);
    SC_GET(class_is_valuetype);
    SC_GET(class_get_methods);
    SC_GET(class_get_type);
    SC_GET(class_from_type);
    SC_GET(method_get_name);
    SC_GET(method_get_param_count);
    SC_GET(method_get_param);
    SC_GET(method_get_return_type);
    SC_GET(type_get_name);
    SC_GET(free);
    SC_GET(class_get_field_from_name);
    SC_GET(field_get_offset);
    SC_GET(field_get_flags);
    SC_GET(field_get_type);
    SC_GET(resolve_icall);
    SC_GET(type_get_object);
    SC_GET(object_get_class);
    SC_GET(object_new);
    SC_GET(format_exception);
    SC_GET(string_new);
    SC_GET(string_length);
    SC_GET(string_chars);
    SC_GET(gchandle_new);
    SC_GET(gchandle_get_target);
    SC_GET(gchandle_free);
    SC_GET(array_object_header_size);
    SC_GET(array_length);
    SC_GET(array_new);
    SC_GET(field_get_parent);
    SC_GET(class_get_static_field_data);
    SC_GET(runtime_class_init);
    SC_GET(method_get_class);
    SC_GET(method_get_flags);
    SC_GET(object_get_virtual_method);
    SC_GET(class_value_size);
    SC_GET(gc_wbarrier_set_field);
#undef SC_GET
    if (!missing.empty()) {
        Set(error, "GameAssembly.dll does not export " + missing);
        return false;
    }
    e_ = &exports;
    module_ = module;
    return true;
}

void Il2CppApi::Unbind() {
    module_ = nullptr;
    e_ = nullptr;
    ++generation_;
}

bool Il2CppApi::RuntimeReady() const {
    // il2cpp_init sets the core library first and attaches its thread last.
    return e_ && e_->get_corlib() && e_->domain_get() && e_->thread_current();
}

std::string Il2CppApi::TypeName(const Il2CppType* type) const {
    if (!type) return {};
    char* raw = e_->type_get_name(type);
    if (!raw) return {};
    std::string name = NormalizeTypeName(raw);
    e_->free(raw);
    return name;
}

std::string Il2CppApi::Signature(const Il2CppMethod* method) const {
    constexpr uint32_t kStatic = 0x10;  // METHOD_ATTRIBUTE_STATIC
    std::string s = (e_->method_get_flags(method, nullptr) & kStatic) ? "static " : "";
    s += TypeName(e_->method_get_return_type(method)) + " " + e_->method_get_name(method) + "(";
    const uint32_t n = e_->method_get_param_count(method);
    for (uint32_t i = 0; i < n; ++i) s += (i ? ", " : "") + TypeName(e_->method_get_param(method, i));
    return s + ")";
}

Il2CppClass* Il2CppApi::FindClass(const std::string& ns, const std::string& name, std::string* error) const {
    if (!e_) return nullptr;
    size_t dot = name.find('.');
    const std::string outer = name.substr(0, dot);
    size_t count = 0;
    const void** assemblies = e_->domain_get_assemblies(e_->domain_get(), &count);
    Il2CppClass* cls = nullptr;
    for (size_t i = 0; i < count && !cls; ++i) {
        const Il2CppImage* image = e_->assembly_get_image(assemblies[i]);
        if (image) cls = e_->class_from_name(image, ns.c_str(), outer.c_str());
    }
    while (cls && dot != std::string::npos) {
        const size_t next = name.find('.', dot + 1);
        const std::string inner = name.substr(dot + 1, next == std::string::npos ? next : next - dot - 1);
        dot = next;
        void* iter = nullptr;
        Il2CppClass* found = nullptr;
        while (Il2CppClass* c = e_->class_get_nested_types(cls, &iter)) {
            if (inner == e_->class_get_name(c)) {
                found = c;
                break;
            }
        }
        cls = found;
    }
    if (!cls) Set(error, "class " + ns + (ns.empty() ? "" : ".") + name + " not found");
    return cls;
}

const Il2CppMethod* Il2CppApi::FindMethod(Il2CppClass* cls, const MethodSpec& spec, std::string* error) const {
    if (!e_ || !cls) return nullptr;
    std::string others;
    for (Il2CppClass* c = cls; c; c = e_->class_get_parent(c)) {
        void* iter = nullptr;
        while (const Il2CppMethod* m = e_->class_get_methods(c, &iter)) {
            const char* name = e_->method_get_name(m);
            if (!name) continue;
            if (spec.prefix ? std::strncmp(name, spec.name.c_str(), spec.name.size()) != 0 : spec.name != name) continue;
            constexpr uint32_t kStatic = 0x10;  // METHOD_ATTRIBUTE_STATIC
            const int isStatic = (e_->method_get_flags(m, nullptr) & kStatic) ? 1 : 0;
            bool same = (spec.isStatic < 0 || spec.isStatic == isStatic) &&
                        e_->method_get_param_count(m) == spec.params.size() &&
                        TypeName(e_->method_get_return_type(m)) == NormalizeTypeName(spec.returns);
            for (uint32_t i = 0; same && i < spec.params.size(); ++i)
                same = TypeName(e_->method_get_param(m, i)) == NormalizeTypeName(spec.params[i]);
            if (same) return m;
            others += (others.empty() ? "" : "; ") + Signature(m);
        }
    }
    Set(error, "method " + ClassName(cls) + "." + spec.name +
                   (others.empty() ? " not found" : " has another signature: " + others));
    return nullptr;
}

void* Il2CppApi::MethodCode(const Il2CppMethod* method, std::string* error) const {
    void* code = nullptr;
    if (!method || !SafeRead(method, &code, sizeof(code)) || !ExecutableIn(any_code_ ? nullptr : module_, code)) {
        Set(error, std::string("method ") + (method ? e_->method_get_name(method) : "?") +
                       " has no compiled code in GameAssembly.dll");
        return nullptr;
    }
    return code;
}

int Il2CppApi::FieldOffset(Il2CppClass* cls, const char* name, const char* type, std::string* error) const {
    FieldInfo f;
    return FindField(cls, name, type, false, &f, error) ? f.offset : -1;
}

bool Il2CppApi::FindField(Il2CppClass* cls, const char* name, const char* type, bool isStatic, FieldInfo* out,
                          std::string* error) const {
    *out = FieldInfo();
    if (!e_ || !cls) return false;
    const std::string where = "field " + ClassName(cls) + "." + name;
    const auto fail = [&](const std::string& why) {
        Set(error, where + why);
        return false;
    };
    Il2CppField* f = e_->class_get_field_from_name(cls, name);
    if (!f) return fail(" not found");
    constexpr int kStatic = 0x10;   // FIELD_ATTRIBUTE_STATIC
    constexpr int kLiteral = 0x40;  // FIELD_ATTRIBUTE_LITERAL: a constant has no storage
    const int flags = e_->field_get_flags(f);
    if (flags & kLiteral) return fail(" is a constant");
    if (((flags & kStatic) != 0) != isStatic) return fail(isStatic ? " is not static" : " is static");
    const std::string got = TypeName(e_->field_get_type(f));
    if (type && got != NormalizeTypeName(type)) return fail(" is a " + got + ", not a " + type);
    int offset = static_cast<int>(e_->field_get_offset(f));
    // Offsets of value types count an object header that a raw struct lacks.
    if (!isStatic && e_->class_is_valuetype(cls)) offset -= kObjectHeader;
    if (offset < 0 || offset > 0x100000) return fail(" has no usable offset");
    out->offset = offset;
    out->isStatic = isStatic;
    out->owner = e_->field_get_parent(f);
    out->type = e_->class_from_type(e_->field_get_type(f));
    return true;
}

void* Il2CppApi::ResolveIcall(const char* name) const { return e_ ? e_->resolve_icall(name) : nullptr; }

std::string Il2CppApi::ClassName(Il2CppClass* cls) const {
    const char* n = e_ && cls ? e_->class_get_name(cls) : nullptr;
    return n ? n : "";
}

Il2CppClass* Il2CppApi::ParentClass(Il2CppClass* cls) const {
    return e_ && cls ? e_->class_get_parent(cls) : nullptr;
}

void Il2CppApi::InitClass(Il2CppClass* cls) const {
    if (e_ && cls) e_->runtime_class_init(cls);
}

uint8_t* Il2CppApi::StaticData(Il2CppClass* cls) const {
    return e_ && cls ? static_cast<uint8_t*>(e_->class_get_static_field_data(cls)) : nullptr;
}

Il2CppClass* Il2CppApi::MethodClass(const Il2CppMethod* method) const {
    return e_ && method ? e_->method_get_class(method) : nullptr;
}

const Il2CppMethod* Il2CppApi::VirtualMethod(Obj* object, const Il2CppMethod* method) const {
    return e_ && object && method ? e_->object_get_virtual_method(object, method) : nullptr;
}

int Il2CppApi::ValueSize(Il2CppClass* cls) const {
    if (!e_ || !cls || !e_->class_is_valuetype(cls)) return -1;
    return e_->class_value_size(cls, nullptr);
}

Il2CppClass* Il2CppApi::ClassOf(Il2CppObject* object) const {
    return e_ && object ? e_->object_get_class(object) : nullptr;
}

bool Il2CppApi::IsA(Il2CppObject* object, Il2CppClass* cls) const {
    if (!cls) return false;
    for (Il2CppClass* c = ClassOf(object); c; c = e_->class_get_parent(c))
        if (c == cls) return true;
    return false;
}

Il2CppObject* Il2CppApi::TypeObject(Il2CppClass* cls) const {
    return e_ && cls ? e_->type_get_object(e_->class_get_type(cls)) : nullptr;
}

Il2CppObject* Il2CppApi::NewString(const char* utf8) const { return e_ ? e_->string_new(utf8) : nullptr; }

std::string Il2CppApi::StringText(Il2CppObject* string) const {
    if (!e_ || !string) return {};
    const int len = e_->string_length(string);
    const wchar_t* chars = e_->string_chars(string);
    if (len <= 0 || !chars) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, chars, len, nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, chars, len, s.data(), n, nullptr, nullptr);
    return s;
}

Il2CppObject* Il2CppApi::NewArray(Il2CppClass* element, size_t length) const {
    return e_ && element ? e_->array_new(element, length) : nullptr;
}

size_t Il2CppApi::ArrayLength(Il2CppObject* array) const { return e_ && array ? e_->array_length(array) : 0; }

uint8_t* Il2CppApi::ArrayData(Il2CppObject* array) const {
    return e_ && array ? reinterpret_cast<uint8_t*>(array) + e_->array_object_header_size() : nullptr;
}

void Il2CppApi::WriteReference(Il2CppObject* holder, void* address, Il2CppObject* value) const {
    if (e_ && address) e_->gc_wbarrier_set_field(holder, static_cast<void**>(address), value);
}

std::string Il2CppApi::ExceptionText(Il2CppObject* exception) const {
    if (!e_ || !exception) return "an exception";
    char text[512] = {};
    e_->format_exception(exception, text, static_cast<int>(sizeof(text)) - 1);
    for (char& c : text)
        if (c == '\r' || c == '\n') c = ' ';
    return text;
}

Il2CppObject* Il2CppApi::NewObject(Il2CppClass* cls) const { return e_ && cls ? e_->object_new(cls) : nullptr; }

uintptr_t Il2CppApi::NewHandle(Il2CppObject* object) const {
    return e_ && object ? e_->gchandle_new(object, false) : 0;
}
Il2CppObject* Il2CppApi::HandleTarget(uintptr_t handle) const {
    return e_ && handle ? e_->gchandle_get_target(handle) : nullptr;
}
void Il2CppApi::FreeHandle(uintptr_t handle) const {
    if (e_ && handle) e_->gchandle_free(handle);
}

void ManagedRef::Set(Il2CppObject* object) {
    Reset();
    handle_ = Il2CppApi::Get().NewHandle(object);
}
Il2CppObject* ManagedRef::Get() const { return Il2CppApi::Get().HandleTarget(handle_); }
void ManagedRef::Reset() {
    if (handle_) Il2CppApi::Get().FreeHandle(handle_);
    handle_ = 0;
}

std::string NormalizeTypeName(std::string name) {
    std::string out;
    for (size_t i = 0; i < name.size(); ++i) {
        if (name[i] == '`') {
            while (i + 1 < name.size() && name[i + 1] >= '0' && name[i + 1] <= '9') ++i;
        } else if (name[i] != ' ') {
            out += name[i] == '+' || name[i] == '/' ? '.' : name[i];
        }
    }
    return out;
}

bool SafeRead(const void* from, void* to, size_t size) {
    __try {
        std::memcpy(to, from, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace sc
