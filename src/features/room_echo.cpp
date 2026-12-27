// A room answers: steps, tools and shots in a house have a short echo.
//
// The game has an echo for its caves and plays the same sounds in a cabin as in
// a field. It ships eleven more reverb snapshots nothing plays; measured, the
// ones for offices and the control room change nothing at all, and those for the
// forest and open land stay 45 dB below the sound itself. So this is a reverb of
// the mod's own, on the bus of what the player does. Caves and bunkers are left
// to the game, tents have no echo.
//
// The length follows the room: 6 metres of logs give half a second.
#include <algorithm>

#include "feature.h"
#include "fmod.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("room_echo");

constexpr const char* kPlayerBus = "bus:/SFX/UnderwaterEffected/dying_mp/dying_sp";

// Parameters of FMOD's reverb, FMOD_DSP_SFXREVERB.
enum Reverb { kDecayMs, kEarlyMs, kLateMs, kHfReference, kHfDecay, kDiffusion, kDensity, kLowShelfHz, kLowShelfDb,
              kHighCut, kEarlyLateMix, kWetDb, kDryDb };

class RoomEcho final : public Feature {
public:
    RoomEcho()
        : Feature({.id = "room_echo",
                   .section = "sound",
                   .title = {"Echo in rooms", "Эхо в помещениях"},
                   .help = {"Your steps, tools and shots sound like in a room when you are in one: a short, soft echo "
                            "that grows with the size of the room.",
                            "В помещении ваши шаги, инструменты и выстрелы звучат как в помещении: короткое мягкое "
                            "эхо, тем длиннее, чем больше комната."},
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready},
                   .yields = {compat::kSoundPhysics}}) {}

    Option<float> level{this, "level_db", -10, -24, -3,
                        {"Loudness of the echo, dB", "Громкость эха, дБ"}, 1};

    void Tick(const Frame& frame) override {
        auto& space = sound::Space::Get();
        space.Update(frame);
        const sound::Roof roof = space.RoofAbove();
        const bool room = !frame.inCave && !frame.underwater && !space.Underground() &&
                          roof != sound::Roof::kNone && roof != sound::Roof::kCloth;
        amount_ = Glide(amount_, room ? InverseLerp(0.25f, 0.75f, space.Closed()) : 0.0f, 0.8f, frame.dt);
        if (amount_ < 0.01f) {
            filter_.Remove();  // nothing to mix in the open
            return;
        }
        if (!bus_) {
            bus_ = fmod::FindBus(kPlayerBus);
            if (!bus_) {
                if (!told_) LOGW("room_echo: the banks have no bus for the sounds of the player");
                told_ = true;
                return;
            }
        }
        // In steps: a length that changes all the time is heard itself.
        const float hard = roof == sound::Roof::kMetal ? 1.7f : roof == sound::Roof::kStone ? 1.9f : 1;
        const float wanted = std::clamp(180 + 45 * space.Width(), 250.0f, 900.0f) * hard;
        if (std::fabs(wanted - decay_) > decay_ * 0.2f) decay_ = wanted;
        Shape();
        filter_.On(bus_);
        if (filter_.Update() && !told_) {
            told_ = true;
            LOGI("room_echo: the first room, %.0f m wide, roof of %s: %.0f ms of echo", space.Width(),
                 sound::NameOf(roof), decay_);
        }
    }

    void Reset() override {
        filter_.Remove();
        bus_ = {};
        amount_ = 0;
        decay_ = 1;
    }

private:
    void Shape() {
        filter_.SetFloat(kDecayMs, decay_);
        filter_.SetFloat(kEarlyMs, 7);
        filter_.SetFloat(kLateMs, 11);
        filter_.SetFloat(kHfReference, 4000);
        filter_.SetFloat(kHfDecay, 40);  // wood swallows the highs
        filter_.SetFloat(kDiffusion, 90);
        filter_.SetFloat(kDensity, 85);
        filter_.SetFloat(kLowShelfHz, 250);
        filter_.SetFloat(kLowShelfDb, -4);
        filter_.SetFloat(kHighCut, 4500);
        filter_.SetFloat(kEarlyLateMix, 40);
        filter_.SetFloat(kWetDb, std::max(level + GainToDb(amount_), -80.0f));
        filter_.SetFloat(kDryDb, 0);  // the sound itself stays as it is
    }

    fmod::Bus bus_;
    fmod::Filter filter_{fmod::Effect::kReverb};
    float amount_ = 0, decay_ = 1;
    bool told_ = false;
};

SC_FEATURE(RoomEcho);

}  // namespace
}  // namespace sc
