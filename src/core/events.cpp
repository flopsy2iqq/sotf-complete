#include "events.h"

#include <windows.h>

#include "diag_util.h"
#include "log.h"

namespace sc::events {
namespace {

struct Taken {
    std::string_view cls, method;  // method: whole name, or its beginning with '*'
    const char* why;
};
constexpr Taken kTaken[] = {
    {"GraphicsOptionsGui", "OnPostUpdate", "sotf-dlssg adds its settings there"},
    {"DLSSPass", "*", "sotf-dlssg takes the camera from InternalNVIDIARender"},
    {"HDRenderPipeline", "InternalRender*", "sotf-dlssg and the upscalers work inside of it"},
    {"HDRenderPipeline", "RenderScreenSpaceOverlayUI", "sotf-dlssg takes the picture without the interface there"},
    {"HDRenderPipeline.<>c", "<RenderScreenSpaceOverlayUI>*",
     "sotf-dlssg takes the picture without the interface there"},
    {"FMOD_StudioSystem", "Update", "the mod's own tick; use Feature::Tick"},
};

bool Matches(std::string_view pattern, std::string_view name) {
    if (!pattern.empty() && pattern.back() == '*') return name.starts_with(pattern.substr(0, pattern.size() - 1));
    return pattern == name;
}

// A function that ends within the patch: an empty method or a trivial getter.
// The linker keeps one copy for all methods that compile to the same bytes, so
// a hook on it would catch hundreds of others.
bool TooSmall(const void* code) {
    const auto* p = static_cast<const uint8_t*>(code);
    for (size_t at = 0; at < 5;) {
        if (p[at] == 0xC3 || p[at] == 0xC2) return true;
        std::string ignored;
        const size_t length = PrologueLength(p + at, 1, &ignored);
        if (length == 0) return false;  // Install will say what it does not understand
        at += length;
    }
    return false;
}

}  // namespace

const char* Forbidden(std::string_view className, std::string_view methodName) {
    for (const Taken& t : kTaken)
        if (t.cls == className && Matches(t.method, methodName)) return t.why;
    return nullptr;
}

bool detail::Place(InlineHook* hook, const MethodBase& method, void* detour, const char* reason, std::string* error) {
    const std::string name(ParseSignature(method.Literal()).name);
    const std::string full = std::string(method.Class().Name()) + "." + name;
    const auto refuse = [&](const std::string& why) {
        if (error) *error = "hook on " + full + ": " + why;
        return false;
    };
    if (const char* why = Forbidden(method.Class().Name(), name)) return refuse(std::string("not allowed: ") + why);
    if (!method || !method.Address()) return refuse("the method was not found");
    if (!LeadingJumpDestination(method.Address()) && TooSmall(method.Address()))
        return refuse("the function is too small and shared with others");
    std::string why;
    if (!hook->Install(method.Address(), detour, &why)) return refuse(why);
    LOGI("hook: %s at %s%s; %s", full.c_str(), ShortAddressText(method.Address()).c_str(),
         hook->Chained() ? (", chained before " + ShortAddressText(FinalJumpDestination(hook->Original()))).c_str() : "",
         reason);
    return true;
}

}  // namespace sc::events
