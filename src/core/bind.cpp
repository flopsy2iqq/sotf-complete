#include "bind.h"

namespace sc {

detail::TestCall detail::g_testCall = nullptr;

namespace {

BindTable* g_tables = nullptr;  // zero-initialised before any table registers

std::string Text(std::string_view v) { return std::string(v); }

}  // namespace

// ---- Tables

Binding::Binding(BindTable& table, const char* literal, bool optional) : literal_(literal), optional_(optional) {
    if (table.last_) {
        table.last_->next_ = this;
    } else {
        table.first_ = this;
    }
    table.last_ = this;
}

BindTable::BindTable(const char* owner) : owner_(owner), next_(g_tables) { g_tables = this; }

const BindTable* BindTable::All() { return g_tables; }

void BindTable::ForgetAll() {
    for (BindTable* t = g_tables; t; t = t->next_) t->Forget();
}

void BindTable::Forget() {
    for (Binding* b = first_; b; b = b->next_) b->Forget();
    state_ = 0;
    error_.clear();
}

bool BindTable::Resolve(std::string* error) {
    if (state_ == 0) {
        state_ = 1;
        // Classes come before their members in the file, and so in the list.
        for (Binding* b = first_; b; b = b->next_) {
            std::string why;
            if (b->Resolve(&why) || b->optional_) continue;
            state_ = -1;
            if (why.empty()) continue;  // follows from a class that is missing
            error_ += (error_.empty() ? "" : "; ") + why;
        }
    }
    if (state_ != 1 && error) *error = error_;
    return state_ == 1;
}

// ---- Classes

bool ClassRef::Resolve(std::string* error) {
    cls_ = Il2CppApi::Get().FindClass(ns_, literal_, error);
    return resolved_ = cls_ != nullptr;
}

void ClassRef::Forget() {
    type_.Reset();
    cls_ = nullptr;
    resolved_ = false;
}

Obj* ClassRef::Type() const {
    if (!type_) type_.Set(Il2CppApi::Get().TypeObject(cls_));
    return type_.Get();
}

bool FieldClassRef::Resolve(std::string* error) {
    resolved_ = false;
    if (!holder_) return false;
    const Signature s = ParseSignature(literal_);
    FieldInfo f;
    if (!Il2CppApi::Get().FindField(holder_.Get(), Text(s.name).c_str(), Text(s.type).c_str(), s.isStatic, &f, error))
        return false;
    cls_ = f.type;
    return resolved_ = cls_ != nullptr;
}

// ---- Methods

bool MethodBase::Resolve(std::string* error) {
    resolved_ = false;
    if (!cls_) return false;
    const Il2CppApi& api = Il2CppApi::Get();
    const Signature s = ParseSignature(literal_);
    MethodSpec spec;
    spec.name = Text(s.name);
    if (!spec.name.empty() && spec.name.back() == '*') {  // "<Render>b__*": the compiler numbers it
        spec.name.pop_back();
        spec.prefix = true;
    }
    spec.returns = Text(s.type);
    spec.isStatic = s.isStatic ? 1 : 0;
    for (int i = 0; i < s.count; ++i) spec.params.push_back(Text(s.params[static_cast<size_t>(i)]));
    info_ = api.FindMethod(cls_.Get(), spec, error);
    if (!info_) return false;
    code_ = api.MethodCode(info_, virtual_ ? nullptr : error);
    if (!code_ && !virtual_) return false;
    return resolved_ = true;
}

void MethodBase::Forget() {
    info_ = nullptr;
    code_ = nullptr;
    ready_ = resolved_ = false;
}

void MethodBase::Prepare() const {
    if (!resolved_) throw std::runtime_error(std::string("not found: ") + cls_.Name() + ": " + literal_);
    Il2CppApi::Get().InitClass(cls_.Get());
    ready_ = true;
}

// ---- Fields

bool FieldBase::Resolve(std::string* error) {
    resolved_ = false;
    if (!cls_) return false;
    const Il2CppApi& api = Il2CppApi::Get();
    const Signature s = ParseSignature(literal_);
    if (!api.FindField(cls_.Get(), Text(s.name).c_str(), Text(s.type).c_str(), s.isStatic, &info_, error)) return false;
    // A struct or an enum of another size than the C++ type would corrupt what
    // lies behind it.
    const int size = api.ValueSize(info_.type);
    if (size >= 0 ? size != size_ : size_ != static_cast<int>(sizeof(void*))) {
        if (error)
            *error = std::string("field ") + cls_.Name() + "." + Text(s.name) + " has " + std::to_string(size) +
                     " bytes, not " + std::to_string(size_);
        return false;
    }
    return resolved_ = true;
}

void FieldBase::Forget() {
    info_ = FieldInfo();
    static_ = nullptr;
    resolved_ = false;
}

uint8_t* FieldBase::StaticAddress() const {
    if (static_) return static_;
    if (!resolved_) throw std::runtime_error(std::string("not found: ") + cls_.Name() + ": " + literal_);
    const Il2CppApi& api = Il2CppApi::Get();
    api.InitClass(info_.owner);
    uint8_t* data = api.StaticData(info_.owner);
    if (!data) throw std::runtime_error(std::string("no static data: ") + cls_.Name() + ": " + literal_);
    return static_ = data + info_.offset;
}

// ---- Internal calls

bool IcallBase::Resolve(std::string* error) {
    const std::string name = Text(ParseSignature(literal_).name);
    code_ = Il2CppApi::Get().ResolveIcall(name.c_str());
    if (!code_ && error) *error = "internal call " + name + " not found";
    return resolved_ = code_ != nullptr;
}

void IcallBase::Forget() {
    code_ = nullptr;
    resolved_ = false;
}

}  // namespace sc
