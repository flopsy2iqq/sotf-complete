// hid.dll's exports, forwarded to the system copy.
//
// UnityPlayer.dll imports hid.dll for controllers, and the loader gives every
// later user of that name in the process (dinput8.dll, for one) this module
// too. So every export of Windows 10 and 11 exists here by name, and each goes
// straight to System32\hid.dll. Nothing of the mod is involved: when all of it
// fails, controllers still work.
//
// The system copy is loaded on the first call, by its full path, never in
// DllMain. Every function takes integers and pointers only, at most nine of
// them, so one forwarder shape serves all: extra arguments are read from the
// caller's stack and ignored by the callee.
#include <windows.h>

#include <atomic>
#include <cstdint>

namespace {

using Generic = uintptr_t(WINAPI*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                                   uintptr_t, uintptr_t);

// What a call returns when the system copy has no such function.
constexpr uintptr_t kFalse = 0;                          // BOOLEAN, or nothing
constexpr uintptr_t kZero = 0;                           // a count
constexpr uintptr_t kNotImplemented = 0xC0110020;        // HIDP_STATUS_NOT_IMPLEMENTED
constexpr uintptr_t kVersionOne = 0x00110000;            // HIDP_STATUS_SUCCESS, and version 1

uintptr_t WINAPI ReturnFalse(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                             uintptr_t) {
    return 0;
}
uintptr_t WINAPI ReturnNotImplemented(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                                      uintptr_t, uintptr_t) {
    return kNotImplemented;
}

// hidpi.h takes a hid.dll without HidP_GetVersionInternal for version 1. Ours has
// it always, so on Windows 10 it has to say so itself.
uintptr_t WINAPI ReturnVersionOne(uintptr_t version, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                                  uintptr_t, uintptr_t) {
    if (version) *reinterpret_cast<ULONG*>(version) = 1;
    return kVersionOne;
}

HMODULE SystemHid() {
    static std::atomic<HMODULE> cached{nullptr};
    if (const HMODULE m = cached.load(std::memory_order_acquire)) return m;
    wchar_t path[MAX_PATH + 16] = {};
    const UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return nullptr;
    lstrcatW(path, L"\\hid.dll");
    // The full path: by name the loader would return this module.
    const HMODULE m = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (m) cached.store(m, std::memory_order_release);
    return m;
}

Generic Resolve(const char* name, uintptr_t missing) {
    // A caller may look at GetLastError after the call; loading must not add to it.
    const DWORD before = GetLastError();
    const HMODULE system = SystemHid();
    auto fn = system ? reinterpret_cast<Generic>(reinterpret_cast<void*>(GetProcAddress(system, name))) : nullptr;
    if (!fn) fn = missing == kNotImplemented ? &ReturnNotImplemented : missing == kVersionOne ? &ReturnVersionOne : &ReturnFalse;
    SetLastError(before);
    return fn;
}

}  // namespace

#define SC_HID_EXPORT(ordinal, name, missing)                                                                      \
    extern "C" uintptr_t WINAPI Fwd_##name(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d, uintptr_t e,        \
                                           uintptr_t f, uintptr_t g, uintptr_t h, uintptr_t i) {                   \
        static std::atomic<Generic> target{nullptr};                                                               \
        Generic fn = target.load(std::memory_order_relaxed);                                                       \
        if (!fn) {                                                                                                 \
            fn = Resolve(#name, missing);                                                                          \
            target.store(fn, std::memory_order_relaxed);                                                           \
        }                                                                                                          \
        return fn(a, b, c, d, e, f, g, h, i);                                                                      \
    }
#include "hid_exports.inc"
#undef SC_HID_EXPORT
