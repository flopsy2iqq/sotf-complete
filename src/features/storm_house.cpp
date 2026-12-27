// A wooden house creaks and a tent flaps when the wind is strong.
//
// Both recordings ship with the game and nothing plays them:
// wind_wood_structure_creaking and tent_flaps. A house creaks now and then,
// each time from another corner of the roof, more often the stronger the wind; a
// tent flaps all the time.
#include <algorithm>
#include <random>

#include "feature.h"
#include "fmod.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("storm_house");

constexpr const char* kCreaks = "event:/ambient/wind/wind_wood_structure_creaking";
constexpr const char* kFlaps = "event:/ambient/wind/tent_flaps";
constexpr float kFullWind = 0.95f;

class StormHouse final : public Feature {
public:
    StormHouse()
        : Feature({.id = "storm_house",
                   .section = "sound",
                   .title = {"The house in a storm", "Дом в бурю"},
                   .help = {"In a strong wind a wooden house creaks now and then, and a tent flaps.",
                            "В сильный ветер деревянный дом время от времени поскрипывает, а палатка хлопает."},
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<float> volume{this, "volume", 1, 0.1f, 2, {"Loudness", "Громкость"}, 0.05f};
    Option<float> fromWind{this, "from_wind", 0.45f, 0.1f, 0.9f,
                           {"Wind from which it begins, 0 to 1", "С какого ветра начинается, от 0 до 1"}, 0.05f};

    void Tick(const Frame& frame) override {
        const float wind = InverseLerp(fromWind, kFullWind, frame.wind);
        auto& space = sound::Space::Get();
        if (wind > 0) space.Update(frame);
        const bool inside = wind > 0 && !frame.inCave && !frame.underwater && !space.Underground();
        const bool tent = inside && (frame.room == Room::kTent || space.RoofAbove() == sound::Roof::kCloth);
        const bool house = inside && !tent && space.RoofAbove() == sound::Roof::kWood && space.Closed() > 0.35f;
        Tent(frame, tent, wind);
        House(frame, house, wind);
    }

    void Reset() override {
        flaps_.Stop(false);
        creaks_.Stop(false);
        flapping_ = 0;
        until_ = next_ = 0;
        missing_ = false;
    }

private:
    void Tent(const Frame& frame, bool on, float wind) {
        flapping_ = Glide(flapping_, on ? 0.4f + 0.6f * wind : 0.0f, 1.5f, frame.dt);
        if (flapping_ < 0.01f) {
            if (flaps_.Get()) flaps_.Stop(false);
            return;
        }
        if (!flaps_.Get() && !Start(&flaps_, kFlaps, frame.cameraPos)) return;
        // On the bus above the surface's: indoor_muffle does not touch it.
        flaps_.Get().SetPosition(frame.cameraPos + Vec3{0.6f, 1.1f, 0.4f});
        flaps_.Get().SetVolume(0.6f * volume * flapping_);
        flaps_.Get().Set("wind", frame.wind);  // the recordings know calm and storm themselves
    }

    void House(const Frame& frame, bool on, float wind) {
        if (!on) {
            if (creaks_.Get()) creaks_.Stop();  // fades
            until_ = 0;
            next_ = std::max(next_, frame.now + 2);  // not in the very moment one comes in
            return;
        }
        if (until_ > 0) {
            creaks_.Get().SetVolume((1.4f + 1.4f * wind) * volume / std::max(sound::g_muffle.volume, 0.1f));
            creaks_.Get().Set("wind", frame.wind);
            if (frame.now < until_) return;
            creaks_.Stop();
            until_ = 0;
            next_ = frame.now + Lerp(35, 9, wind) * Random(0.6f, 1.4f);
            return;
        }
        if (frame.now < next_) return;
        const float turn = Random(0, 6.2831853f), out = Random(1.2f, 2.8f);
        const Vec3 corner = frame.cameraPos + Vec3{std::cos(turn) * out, sound::Space::Get().RoofHeight(),
                                                   std::sin(turn) * out};
        if (!Start(&creaks_, kCreaks, corner)) {
            next_ = frame.now + 60;
            return;
        }
        until_ = frame.now + Random(5, 11);
    }

    bool Start(fmod::OwnEvent* own, const char* path, Vec3 at) {
        if (own->Start(fmod::Find(path), at, 0)) {
            if (!told_) LOGI("storm_house: %s", path == kFlaps ? "the first tent flaps" : "the first house creaks");
            told_ = true;
            return true;
        }
        if (!missing_) LOGW("storm_house: cannot play %s: %s", path, fmod::LastError().c_str());
        missing_ = true;
        return false;
    }

    float Random(float low, float high) { return std::uniform_real_distribution<float>(low, high)(random_); }

    fmod::OwnEvent creaks_, flaps_;
    std::minstd_rand random_{20240222};
    float flapping_ = 0;
    double until_ = 0, next_ = 0;
    bool missing_ = false, told_ = false;
};

SC_FEATURE(StormHouse);

}  // namespace
}  // namespace sc
