#pragma once
// Changing a value of the game that the game, or another mod, changes too.
//
// The mod never owns such a value, it borrows it: it remembers what it wrote,
// and when it finds something else there, that is the new base, because
// somebody else had a reason to write it. So a light that flickers keeps
// flickering, only dimmer, and another mod's setting is kept and not fought.
#include <cmath>
#include <cstdint>
#include <cstring>

namespace sc {

inline bool SameValue(float a, float b) { return std::fabs(a - b) <= 1e-4f * (1 + std::fabs(a)); }
inline bool SameValue(int32_t a, int32_t b) { return a == b; }
inline bool SameValue(bool a, bool b) { return a == b; }

//     Borrowed<float> range_;
//     range_.Update(GetRange(light), [&](float base) { return base * 0.8f; },
//                   [&](float v) { SetRange(light, v); });
//     ...
//     range_.Restore(GetRange(light), [&](float v) { SetRange(light, v); });
template <class T>
class Borrowed {
public:
    // current: what is there now. change(base) gives what should be there;
    // write is called only when that differs from current.
    template <class Change, class Write>
    void Update(T current, Change&& change, Write&& write) {
        if (!held_ || !SameValue(current, written_)) base_ = current;
        held_ = true;
        const T wanted = change(base_);
        // Too small a step is not written, and then what is there stays there. It
        // must not look like the game's own value the next time.
        const bool changes = !SameValue(wanted, current);
        if (changes) write(wanted);
        written_ = changes ? wanted : current;
    }
    // Puts the base back, unless somebody else has written since.
    template <class Write>
    void Restore(T current, Write&& write) {
        // Bit for bit: a base that differs by less than SameValue sees is still not what was there.
        if (held_ && SameValue(current, written_) && std::memcmp(&base_, &current, sizeof(T)) != 0) write(base_);
        held_ = false;
    }
    void Forget() { held_ = false; }  // the object is gone
    bool Held() const { return held_; }
    T Base() const { return base_; }

private:
    bool held_ = false;
    T base_{}, written_{};
};

}  // namespace sc
