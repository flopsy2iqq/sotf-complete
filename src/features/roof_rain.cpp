// Rain drums on the roof above the player.
//
// The game knows rain on leaves, puddles and tarps, but nothing for a roof, and
// it plays the same recording for light and for heavy rain. The banks have what
// is needed: "rain on leaves" is a soft patter with a body, which an equalizer
// turns into rain on logs; "rain on tarps" ships with the game and is never
// played; "rain on hollow metal" is what its name says.
//
// One sound of the mod's own hangs above the head, as high as the roof. It goes
// through the bus indoor_muffle makes quieter, so it is given back what that
// takes away.
#include <algorithm>

#include "feature.h"
#include "fmod.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("roof_rain");

struct Material {
    const char* event;
    float gain;  // brings the recordings to the same loudness
};
constexpr Material kWood{"event:/SotF Events/Ambient/Water/rainOnProps/rain on leaves", 0.5f};
constexpr Material kCloth{"event:/SotF Events/Ambient/Water/rainOnProps/rain on tarps", 0.35f};
constexpr Material kMetal{"event:/SotF Events/Ambient/Water/rainOnProps/rain on hollow metal2_5", 0.3f};

const Material& For(sound::Roof roof) {
    return roof == sound::Roof::kCloth ? kCloth : roof == sound::Roof::kMetal ? kMetal : kWood;
}

float Strength(const Frame& f) {
    if (f.snowing) return 0;
    switch (f.rain) {
        case Rain::kLight: return 0.32f;
        case Rain::kMedium: return 0.6f;
        case Rain::kHeavy: return 1;
        default: return 0;
    }
}

class RoofRain final : public Feature {
public:
    RoofRain()
        : Feature({.id = "roof_rain",
                   .section = "sound",
                   .title = {"Rain on the roof", "Дождь по крыше"},
                   .help = {"Rain drums on the roof above you: logs, a tarp and metal each sound their own way, and "
                            "heavy rain is louder than light rain.",
                            "Дождь стучит по крыше над головой: брёвна, брезент и металл звучат по-своему, сильный "
                            "дождь громче слабого."},
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<float> volume{this, "volume", 1, 0.1f, 2, {"Loudness", "Громкость"}, 0.05f};

    void Tick(const Frame& frame) override {
        const float rain = Strength(frame);
        auto& space = sound::Space::Get();
        if (rain > 0) space.Update(frame);  // nobody needs to know the roof when it is dry
        const float wanted = rain > 0 && !frame.inCave && !frame.underwater ? rain * space.Drum() : 0;
        // The rain itself takes some seconds to come and go; a roof is there at once.
        rain_ = Glide(rain_, wanted, wanted > rain_ ? 0.8f : 0.5f, frame.dt);
        if (rain_ < 0.01f) {
            if (own_.Get()) Stop(false);  // the recordings take ten seconds to fade by themselves
            return;
        }
        const sound::Roof roof = space.RoofAbove() == sound::Roof::kNone ? roof_ : space.RoofAbove();
        if (!own_.Get() || roof != roof_) {
            if (own_.Get()) Stop(true);
            if (!Start(roof, frame)) return;
        }
        // Not farther away than the walls let it seem.
        const float height = std::clamp(space.RoofHeight() + 0.2f, 0.8f, 3.5f);
        own_.Get().SetPosition(frame.cameraPos + Vec3{0, height, 0});
        own_.Get().SetVolume(rain_ * For(roof_).gain * volume * GiveBack());
        filter_.Update();
    }

    void Reset() override {
        Stop(false);
        rain_ = 0;
        roof_ = sound::Roof::kNone;
        missing_ = false;
    }

private:
    // What indoor_muffle takes from this sound, most of which lies below 1 kHz.
    static float GiveBack() {
        const sound::Muffle& m = sound::g_muffle;
        return DbToGain(-m.shelfDb * 0.25f) / std::max(m.volume, 0.1f);
    }

    bool Start(sound::Roof roof, const Frame& frame) {
        roof_ = roof;
        const fmod::Event event = fmod::Find(For(roof).event);
        if (!event || !own_.Start(event, frame.cameraPos + Vec3{0, 2, 0}, 0)) {
            if (!missing_) LOGW("roof_rain: cannot play %s: %s", For(roof).event, fmod::LastError().c_str());
            missing_ = true;
            return false;
        }
        // Logs are thick: what comes through is the knock and not the splash.
        const bool wood = &For(roof) == &kWood;
        filter_.SetBand(0, wood ? fmod::Band::kLowPass12 : fmod::Band::kOff, 2600);
        filter_.SetBand(1, wood ? fmod::Band::kLowShelf : fmod::Band::kOff, 320, 6);
        filter_.On(own_.Get());
        if (!told_) {
            told_ = true;
            LOGI("roof_rain: rain on a roof of %s, %.1f m above the head", sound::NameOf(roof),
                 sound::Space::Get().RoofHeight());
        }
        return true;
    }

    void Stop(bool fade) {
        filter_.Remove();
        own_.Stop(fade);
    }

    fmod::OwnEvent own_;
    fmod::Filter filter_;
    sound::Roof roof_ = sound::Roof::kNone;
    float rain_ = 0;
    bool missing_ = false, told_ = false;
};

SC_FEATURE(RoofRain);

}  // namespace
}  // namespace sc
