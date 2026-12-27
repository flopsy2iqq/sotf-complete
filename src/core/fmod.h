#pragma once
// The game's sound engine: FMOD Studio 2.00.07, through the C functions of the
// fmodstudio.dll the game has loaded, on the Studio system the game made. The
// same code runs on the real banks without the game in tools/fmod_bench.
//
// Handles are plain values, free to copy. Studio checks them itself: a call on
// an event that has ended does nothing and gives false or zero. A call costs
// around a microsecond; looking something up by its path costs more, so keep
// the handle.
//
// Everything a feature adds has to be gone after Reset: use OwnEvent and
// Filter, and put back volumes through Borrowed<float> (borrow.h).
//
// Paths of buses, events and snapshots: `fmod_bench list`.
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "types.h"

namespace sc::fmod {

bool Ready(std::string* error);  // for FeatureInfo::needs
void* System();                  // FMOD_STUDIO_SYSTEM*; nullptr while there is none
// The last error FMOD gave, as text: "invalid handle (30)".
std::string LastError();

// ---- Events

struct Instance;

struct Event {  // an event description
    void* handle = nullptr;
    explicit operator bool() const { return handle != nullptr; }
    bool operator==(const Event&) const = default;
    std::string Path() const;  // slow
    bool Is3D() const;
    bool IsSnapshot() const;
    float MaxDistance() const;
    int InstanceCount() const;
    // The instances that exist now, playing or not, at most out.size().
    std::span<Instance> Instances(std::span<Instance> out) const;
    Instance Create() const;  // you have to Release it
};

enum class Playing { kPlaying = 0, kSustaining = 1, kStopped = 2, kStarting = 3, kStopping = 4 };

struct Instance {
    void* handle = nullptr;
    explicit operator bool() const { return handle != nullptr; }
    bool operator==(const Instance&) const = default;
    bool Valid() const;
    Event Description() const;
    bool Start() const;
    bool Stop(bool fade = true) const;
    bool Release() const;  // freed once it has stopped
    Playing State() const;
    bool IsPlaying() const { return Valid() && State() != Playing::kStopped; }
    bool IsVirtual() const;  // too quiet to be mixed
    float Volume() const;
    bool SetVolume(float gain) const;
    float Pitch() const;
    bool SetPitch(float pitch) const;
    bool SetPaused(bool paused) const;
    // How far it is heard: that of its event, or its own when the game gave it one.
    float MaxDistance() const;
    float Get(const char* parameter) const;
    bool Set(const char* parameter, float value) const;
    Vec3 Position() const;
    bool SetPosition(Vec3 position, Vec3 velocity = {}) const;
    int TimelineMs() const;
    bool SetTimelineMs(int position) const;
};

Event Find(const char* path);  // "event:/...", "snapshot:/..."; keep it
// Every event of the loaded banks. Slow: once, or when a bank was loaded.
std::vector<Event> AllEvents();
// Starts an event and forgets it: it is freed when it ends. For one-shots only.
Instance PlayOnce(const Event& event, Vec3 position, float gain = 1);

// An event of the mod's own that goes on until the mod stops it.
class OwnEvent {
public:
    bool Start(const Event& event, Vec3 position = {}, float gain = 1);
    const Instance& Get() const { return instance_; }
    bool IsPlaying() const { return instance_ && instance_.IsPlaying(); }
    void Stop(bool fade = true);  // and frees it

private:
    Instance instance_;
};

// ---- Sounds that are no events: samples the mod has worked out itself

struct Bus;

class OwnSound {
public:
    OwnSound() = default;
    ~OwnSound() = default;  // Reset has called Release; FMOD may be gone by now
    OwnSound(const OwnSound&) = delete;
    OwnSound& operator=(const OwnSound&) = delete;

    // Mono, -1..1, 48 kHz. The samples are copied.
    bool Make(std::span<const float> samples);
    explicit operator bool() const;
    // Once, without a place in the world, through this bus: its volume and what
    // sits on it count.
    bool Play(const Bus& bus, float gain = 1, float pitch = 1);
    void Release();  // also stops what still plays

private:
    void* sound_ = nullptr;
    void* bus_ = nullptr;     // kept alive while the sound is there
    void* system_ = nullptr;  // the Studio system it was made in
};

// ---- Buses and global parameters

struct Bus {
    void* handle = nullptr;
    explicit operator bool() const { return handle != nullptr; }
    float Volume() const;
    bool SetVolume(float gain) const;
    bool SetMute(bool mute) const;
};
Bus FindBus(const char* path);  // "bus:/SFX/UnderwaterEffected/AMB/Surface"; "bus:/" is the master

float Global(const char* parameter);  // "Seasons", "wind", "time", ...
bool SetGlobal(const char* parameter, float value);
Vec3 ListenerPosition();

// ---- Effects

// FMOD_DSP_TYPE of 2.00; the numbers are part of its interface.
enum class Effect { kEcho = 6, kCompressor = 18, kReverb = 19, kDelay = 21, kEqualizer = 36 };
// Filter types of a band of the equalizer.
enum class Band { kOff = 0, kLowPass12 = 1, kLowPass24 = 2, kLowPass48 = 3, kHighPass12 = 4, kHighPass24 = 5,
                  kHighPass48 = 6, kLowShelf = 7, kHighShelf = 8, kPeak = 9 };

// An effect the mod puts on a bus or on one playing event.
//
// FMOD makes the mixer channel of a bus or event a moment after it was asked
// for, and makes a new one when banks are loaded again. So call Update once per
// tick: it attaches the effect as soon as that is possible, and again when it
// has to. Parameters may be set at any time; they are remembered.
//
// An effect on a bus does not reach events with an object panner, which leave the
// mix before the buses: thunder_close and wind_trees*. The volume of a bus does,
// and so does an effect on the instance.
class Filter {
public:
    explicit Filter(Effect effect = Effect::kEqualizer) : effect_(effect) {}
    ~Filter() = default;  // Reset has called Remove; FMOD may be gone by now
    Filter(const Filter&) = delete;
    Filter& operator=(const Filter&) = delete;
    Filter(Filter&& o) noexcept { *this = std::move(o); }
    Filter& operator=(Filter&& o) noexcept;

    void On(const Bus& bus);
    void On(const Instance& instance);
    bool Update();  // true while it is in the signal path
    bool Attached() const { return group_ != nullptr; }
    void Remove();

    // The equalizer: five bands, 0..4, in a row.
    void SetBand(int band, Band type, float hz, float gainDb = 0, float q = 0.707f);
    // Any parameter of the effect by its FMOD index.
    void SetFloat(int index, float value);
    void SetInt(int index, int value);

private:
    void Target(void* bus, void* instance);
    void* CurrentGroup() const;
    void Send(size_t i);
    struct Parameter {
        int index;
        bool isInt;
        float value;
    };
    Effect effect_;
    void* bus_ = nullptr;
    void* instance_ = nullptr;
    void* group_ = nullptr;   // where the effect sits
    void* dsp_ = nullptr;
    void* system_ = nullptr;  // the Studio system it was made in
    std::vector<Parameter> parameters_;
};

// ---- For the bench and the tests

// Takes the functions from this module instead of the game's.
bool LoadFrom(void* module, std::string* error);
// Works on this Studio system instead of the game's; nullptr: the game's again.
void UseSystem(void* studioSystem);
void* CoreSystem();
// Loudness of what goes through a bus, in dB, -100 for silence. The first call
// switches the measuring on and gives -100.
float LevelDb(const Bus& bus);

}  // namespace sc::fmod
