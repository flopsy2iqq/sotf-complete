#pragma once
// Runs a piece of a feature so that nothing it does can take the game down.
#include <string>
#include <type_traits>

namespace sc {

enum class Fault {
    kNone,
    kException,  // a C# or C++ exception: the code gave up cleanly
    kCrash,      // an access violation or its like: memory was not what we thought
};

struct GuardResult {
    Fault fault = Fault::kNone;
    std::string what;     // the exception's text, or "access violation at GameAssembly.dll+0x..., reading 0x18"
    explicit operator bool() const { return fault == Fault::kNone; }
};

GuardResult RunGuarded(void (*fn)(void*), void* context);

template <class F>
GuardResult Guarded(F&& fn) {
    return RunGuarded([](void* f) { (*static_cast<std::remove_reference_t<F>*>(f))(); }, &fn);
}

}  // namespace sc
