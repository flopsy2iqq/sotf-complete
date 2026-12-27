#pragma once
// A hook on a function of the game, for the rare feature that cannot do with
// looking at the state on every tick.
//
// Ask first whether it can: a value that changed since the last tick is an
// event too, costs nothing when nothing happens, and cannot collide with
// another mod. A hook is right when the moment itself matters and leaves no
// trace, or when an argument has to be changed on its way.
//
//     SC_METHOD(PlayHit, Impact, "System.Void Play(UnityEngine.Vector3)", void(Obj*, Vec3));
//     events::Hook<void(Obj*, Vec3)> hit_;
//     static void OnHit(Obj* self, Vec3 at, const void* method) {
//         ...                                  // short, no exceptions: wrap work in Guarded
//         instance->hit_.Original()(self, at, method);
//     }
//     bool Resolve(std::string* error) override {
//         return hit_.Place(PlayHit, &OnHit, "the position of a hit is kept nowhere", error);
//     }
//
// Place it in Resolve, leave it for the session, and have the detour do nothing
// while the feature is off: taking hooks out while other mods sit on the same
// function is what breaks stacks of mods. Hooks of other mods on the same
// function keep working, whoever came first (inline_hook.h).
#include <string>

#include "bind.h"
#include "inline_hook.h"

namespace sc::events {

// Functions that belong to somebody: sotf-dlssg's hooks, and whole modules
// where frame generation and overlays live. nullptr when it is free, else why
// not.
const char* Forbidden(std::string_view className, std::string_view methodName);

namespace detail {
bool Place(InlineHook* hook, const MethodBase& method, void* detour, const char* reason, std::string* error);
}

template <class F>
class Hook;
template <class R, class... A>
class Hook<R(A...)> {
public:
    using Fn = R (*)(A..., const void* method);
    // On the main thread, once. reason goes to the log. false with *error when
    // the function is forbidden, was not found, or cannot be patched.
    bool Place(const Method<R(A...)>& method, Fn detour, const char* reason, std::string* error) {
        return detail::Place(&hook_, method, reinterpret_cast<void*>(detour), reason, error);
    }
    bool Placed() const { return hook_.Active(); }
    Fn Original() const { return reinterpret_cast<Fn>(hook_.Original()); }
    void Remove() { hook_.Remove(); }

private:
    InlineHook hook_;
};

}  // namespace sc::events
