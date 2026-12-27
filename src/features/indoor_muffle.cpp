// Rain, wind, birds and thunder are quieter and duller indoors.
//
// The game has all sounds of the surface on one bus and plays them indoors as
// it does outside. An equalizer on that bus takes the hiss away and its volume
// a little of everything; how much follows how closed in the head is
// (sound_space.h), without steps.
//
// Thunder and the wind in the trees leave the mix at their object panner, before
// the bus: its volume still counts for them, its effects do not. Their playing
// instances get an equalizer each, and so does running water, which is on buses
// of its own.
//
// The /Inside_buildings snapshot of the game would be the obvious way, but
// nothing plays it, and it only takes 5 dB off the rain (measured), all above
// 8 kHz.
#include <vector>

#include "feature.h"
#include "fmod.h"
#include "sound_instances.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("indoor_muffle");

// Every event of the banks with an object panner.
constexpr const char* kPastTheBus[] = {
    "event:/SotF Events/Ambient/Thunder/thunder_close",
    "event:/SotF Events/Ambient/Thunder/thunder_close_around",
    "event:/ambient/wind/wind_trees",
    "event:/ambient/wind/wind_trees_optimised",
    "event:/ambient/wind/wind_trees_small",
    "event:/ambient/wind/wind_trees_fir",
    "event:/ambient/wind/wind_trees_fir_optimised",
};
// Brooks, rapids and waterfalls outside, which the game has on other buses.
constexpr const char* kWater[] = {
    "event:/SotF Events/Ambient/Water/river_small",
    "event:/SotF Events/Ambient/Water/river_spot_gentle_babble",
    "event:/SotF Events/Ambient/Water/river_spot_rapids_small",
    "event:/SotF Events/Ambient/Water/stream_babbling",
    "event:/SotF Events/Ambient/Water/stream_babbling_gentle",
    "event:/SotF Events/Ambient/Water/water_spot_rapids",
    "event:/ambient/water/waterfall_large",
    "event:/ambient/water/waterfall_medium",
    "event:/ambient/water/waterfall_small",
};
constexpr size_t kMostInstances = 32;
constexpr float kDeepDb = -18;       // on top, in a bunker far below the rain
constexpr double kKeepSeconds = 10;  // in the open, before the effects are taken out

class IndoorMuffle final : public Feature {
public:
    IndoorMuffle()
        : Feature({.id = "indoor_muffle",
                   .section = "sound",
                   .title = {"Quiet indoors", "Тишина в доме"},
                   .help = {"Rain, wind, forest and water are quieter and duller indoors. An open door or window lets "
                            "them in again.",
                            "В доме дождь, ветер, лес и вода звучат тише и глуше. Открытая дверь или окно снова "
                            "впускает их внутрь."},
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready},
                   .yields = {compat::kSoundPhysics}}) {}

    Option<float> depth{this, "depth_db", 12, 3, 30,
                        {"How much quieter with everything closed, dB", "Насколько тише, когда всё закрыто, дБ"}, 1};
    Option<float> cutoff{this, "cutoff_hz", 1200, 300, 6000,
                         {"How dull: sounds above this are lost, Hz", "Насколько глухо: выше этой частоты не слышно, Гц"},
                         100};

    void Tick(const Frame& frame) override {
        auto& space = sound::Space::Get();
        space.Update(frame);
        if (!bus_) {
            if (missing_ || !(bus_ = fmod::FindBus(sound::kSurfaceBus))) {
                if (!missing_) LOGW("indoor_muffle: the banks have no bus for the sounds of the surface");
                missing_ = true;
                return;
            }
            for (const char* path : kPastTheBus)
                if (const fmod::Event event = fmod::Find(path)) past_.push_back(event);
            for (const char* path : kWater)
                if (const fmod::Event event = fmod::Find(path)) water_.push_back(event);
        }
        deep_ = Glide(deep_, space.Underground() && !frame.inCave ? 1.0f : 0.0f, 1.5f, frame.dt);
        const sound::Muffle now = sound::MuffleFor(space.Closed(), cutoff, depth);
        if (now.closed > 0) lastClosed_ = frame.now;
        if (now.closed <= 0 && deep_ < 0.01f && frame.now - lastClosed_ > kKeepSeconds) {
            // Out in the open the sound of the game goes its own way entirely.
            if (used_) Remove();
            return;
        }
        used_ = true;
        sound::g_muffle = now;
        now.Apply(&filter_);
        filter_.On(bus_);
        const bool attached = filter_.Update();
        volume_.Update(
            bus_.Volume(), [&](float base) { return base * now.volume * DbToGain(kDeepDb * deep_); },
            [&](float v) { bus_.SetVolume(v); });
        single_.Step(
            past_, kMostInstances,
            [&](const fmod::Instance& instance, fmod::Filter& filter) {
                filter.On(instance);
                now.Apply(&filter);
                filter.Update();
            },
            Drop);
        if (frame.inCave || deep_ > 0.5f) {
            brooks_.Clear(Drop);  // the water of the cave itself
        } else {
            brooks_.Step(
                water_, kMostInstances,
                [&](const fmod::Instance& instance, fmod::Filter& filter) {
                    filter.On(instance);
                    now.Apply(&filter);
                    // Everything one can hear, as the volume of the bus does.
                    filter.SetBand(2, fmod::Band::kHighShelf, 30, GainToDb(now.volume));
                    filter.Update();
                },
                Drop);
        }
        if (attached && !told_ && now.closed > 0.5f) {
            told_ = true;
            LOGI("indoor_muffle: indoors for the first time: %.0f %% closed, low-pass %.0f Hz, %zu trees and thunder "
                 "with an effect of their own",
                 now.closed * 100, now.cutoff, single_.Count());
        }
    }

    void Reset() override {
        Remove();
        bus_ = {};
        past_.clear();
        water_.clear();
        deep_ = 0;
        lastClosed_ = -1e9;
        missing_ = false;
    }

private:
    static void Drop(const fmod::Instance&, fmod::Filter& filter) { filter.Remove(); }

    void Remove() {
        filter_.Remove();
        if (volume_.Held()) volume_.Restore(bus_.Volume(), [&](float v) { bus_.SetVolume(v); });
        single_.Clear(Drop);
        brooks_.Clear(Drop);
        sound::g_muffle = {};
        used_ = false;
    }

    fmod::Bus bus_;
    fmod::Filter filter_;
    Borrowed<float> volume_;
    std::vector<fmod::Event> past_, water_;
    sound::Followers<fmod::Filter> single_, brooks_;
    double lastClosed_ = -1e9;
    float deep_ = 0;
    bool used_ = false, missing_ = false, told_ = false;
};

SC_FEATURE(IndoorMuffle);

}  // namespace
}  // namespace sc
