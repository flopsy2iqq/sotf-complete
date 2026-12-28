#pragma once
// Deep thuds worked out from numbers, for what the banks of the game do not have:
// a heartbeat, and the weight under a hit. Used by heartbeat and hit_weight.
#include <cmath>
#include <vector>

namespace sc::sound {

struct Thud {
    float fromHz = 80, toHz = 50;  // it falls, as a skin that has been struck does
    float seconds = 0.05f;         // in which it loses 63 % of its strength
    float overtone = 0.3f;         // an octave higher, for speakers without bass
    float attack = 0.004f;
};

// 48 kHz, its peak at 1, silent at both ends.
inline std::vector<float> Samples(const Thud& t) {
    constexpr float kRate = 48000, kTurn = 6.2831853f;
    std::vector<float> out(static_cast<size_t>(kRate * t.seconds * 7));
    float phase = 0, peak = 1e-6f;
    for (size_t i = 0; i < out.size(); ++i) {
        const float at = static_cast<float>(i) / kRate;
        phase += kTurn * (t.toHz + (t.fromHz - t.toHz) * std::exp(-at / 0.03f)) / kRate;
        const float end = 1 - static_cast<float>(i) / static_cast<float>(out.size());
        const float loud = (1 - std::exp(-at / t.attack)) * std::exp(-at / t.seconds) * std::sqrt(end);
        out[i] = loud * (std::sin(phase) + t.overtone * std::sin(2 * phase));
        peak = std::max(peak, std::fabs(out[i]));
    }
    for (float& v : out) v /= peak;
    return out;
}

}  // namespace sc::sound
