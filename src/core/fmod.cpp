#include "fmod.h"

#include <windows.h>

#include <cmath>

#include "bind.h"
#include "log.h"
#include "unity.h"

namespace sc {

struct StudioHandle {
    void* handle;
};
SC_VALUE_TYPE(StudioHandle, "FMOD.Studio.System", 8);

namespace fmod {
namespace {

SC_BINDINGS("core: fmod");
SC_CLASS(StudioSystem, "", "FMOD_StudioSystem");
SC_FIELD(StudioInstance, StudioSystem, "static FMOD_StudioSystem _instance", Obj*);
SC_FIELD(StudioHandleField, StudioSystem, "FMOD.Studio.System System", StudioHandle);
SC_FIELD(StudioInitialized, StudioSystem, "System.Boolean isInitialized", bool);

// ---- The C interface of FMOD 2.00.07, as far as it is used.

struct Attributes3D {
    Vec3 position, velocity, forward, up;
};
struct MeteringInfo {
    int samples;
    float peak[32];
    float rms[32];
    short channels;
};
using H = void*;
// FMOD_CREATESOUNDEXINFO; FMOD refuses another size.
struct SoundInfo {
    int size = sizeof(SoundInfo);
    unsigned bytes = 0, fileOffset = 0;
    int channels = 0, frequency = 0, format = 0;
    unsigned decodeBuffer = 0;
    int initialSubsound = 0, subsounds = 0;
    int* inclusions = nullptr;
    int inclusionCount = 0;
    H pcmRead = nullptr, pcmSetPosition = nullptr, nonBlock = nullptr;
    const char *dlsName = nullptr, *encryptionKey = nullptr;
    int maxPolyphony = 0;
    H userData = nullptr;
    int suggestedType = 0;
    H fileOpen = nullptr, fileClose = nullptr, fileRead = nullptr, fileSeek = nullptr, fileAsyncRead = nullptr,
      fileAsyncCancel = nullptr, fileUserData = nullptr;
    int fileBufferSize = 0, channelOrder = 0;
    H soundGroup = nullptr;
    unsigned initialSeek = 0, initialSeekUnit = 0;
    int ignoreFileSystem = 0;
    unsigned audioQueuePolicy = 0, midiGranularity = 0;
    int nonBlockThread = 0;
    H fsbGuid = nullptr;
};
static_assert(sizeof(SoundInfo) == 224);

// name in the DLL, result, arguments
#define SC_FMOD_FUNCTIONS(X)                                                           \
    X(FMOD_Studio_System_GetCoreSystem, (H, H*))                                       \
    X(FMOD_Studio_System_GetEvent, (H, const char*, H*))                               \
    X(FMOD_Studio_System_GetBus, (H, const char*, H*))                                 \
    X(FMOD_Studio_System_GetParameterByName, (H, const char*, float*, float*))         \
    X(FMOD_Studio_System_SetParameterByName, (H, const char*, float, int))             \
    X(FMOD_Studio_System_GetListenerAttributes, (H, int, Attributes3D*, Vec3*))        \
    X(FMOD_Studio_System_GetBankCount, (H, int*))                                      \
    X(FMOD_Studio_System_GetBankList, (H, H*, int, int*))                              \
    X(FMOD_Studio_Bank_GetEventCount, (H, int*))                                       \
    X(FMOD_Studio_Bank_GetEventList, (H, H*, int, int*))                               \
    X(FMOD_Studio_EventDescription_GetPath, (H, char*, int, int*))                     \
    X(FMOD_Studio_EventDescription_Is3D, (H, int*))                                    \
    X(FMOD_Studio_EventDescription_IsSnapshot, (H, int*))                              \
    X(FMOD_Studio_EventDescription_GetMaximumDistance, (H, float*))                    \
    X(FMOD_Studio_EventDescription_GetInstanceCount, (H, int*))                        \
    X(FMOD_Studio_EventDescription_GetInstanceList, (H, H*, int, int*))                \
    X(FMOD_Studio_EventDescription_CreateInstance, (H, H*))                            \
    X(FMOD_Studio_EventInstance_IsVirtual, (H, int*))                                  \
    X(FMOD_Studio_EventInstance_GetDescription, (H, H*))                               \
    X(FMOD_Studio_EventInstance_Start, (H))                                            \
    X(FMOD_Studio_EventInstance_Stop, (H, int))                                        \
    X(FMOD_Studio_EventInstance_Release, (H))                                          \
    X(FMOD_Studio_EventInstance_GetPlaybackState, (H, int*))                           \
    X(FMOD_Studio_EventInstance_GetVolume, (H, float*, float*))                        \
    X(FMOD_Studio_EventInstance_SetVolume, (H, float))                                 \
    X(FMOD_Studio_EventInstance_GetPitch, (H, float*, float*))                         \
    X(FMOD_Studio_EventInstance_SetPitch, (H, float))                                  \
    X(FMOD_Studio_EventInstance_SetPaused, (H, int))                                   \
    X(FMOD_Studio_EventInstance_GetProperty, (H, int, float*))                         \
    X(FMOD_Studio_EventInstance_GetParameterByName, (H, const char*, float*, float*))  \
    X(FMOD_Studio_EventInstance_SetParameterByName, (H, const char*, float, int))      \
    X(FMOD_Studio_EventInstance_Get3DAttributes, (H, Attributes3D*))                   \
    X(FMOD_Studio_EventInstance_Set3DAttributes, (H, const Attributes3D*))             \
    X(FMOD_Studio_EventInstance_GetTimelinePosition, (H, int*))                        \
    X(FMOD_Studio_EventInstance_SetTimelinePosition, (H, int))                         \
    X(FMOD_Studio_EventInstance_GetChannelGroup, (H, H*))                              \
    X(FMOD_Studio_Bus_GetVolume, (H, float*, float*))                                  \
    X(FMOD_Studio_Bus_SetVolume, (H, float))                                           \
    X(FMOD_Studio_Bus_SetMute, (H, int))                                               \
    X(FMOD_Studio_Bus_LockChannelGroup, (H))                                           \
    X(FMOD_Studio_Bus_UnlockChannelGroup, (H))                                         \
    X(FMOD_Studio_Bus_GetChannelGroup, (H, H*))                                        \
    X(FMOD_System_CreateSound, (H, const void*, unsigned, SoundInfo*, H*))             \
    X(FMOD_System_PlaySound, (H, H, H, int, H*))                                       \
    X(FMOD_Sound_Release, (H))                                                         \
    X(FMOD_Channel_SetVolume, (H, float))                                              \
    X(FMOD_Channel_SetPitch, (H, float))                                               \
    X(FMOD_Channel_SetPaused, (H, int))                                                \
    X(FMOD_System_CreateDSPByType, (H, int, H*))                                       \
    X(FMOD_ChannelGroup_AddDSP, (H, int, H))                                           \
    X(FMOD_ChannelGroup_RemoveDSP, (H, H))                                             \
    X(FMOD_ChannelGroup_GetDSP, (H, int, H*))                                          \
    X(FMOD_DSP_Release, (H))                                                           \
    X(FMOD_DSP_SetParameterFloat, (H, int, float))                                     \
    X(FMOD_DSP_SetParameterInt, (H, int, int))                                         \
    X(FMOD_DSP_SetMeteringEnabled, (H, int, int))                                      \
    X(FMOD_DSP_GetMeteringInfo, (H, MeteringInfo*, MeteringInfo*))

struct Functions {
#define X(name, args) int(__stdcall* name) args;
    SC_FMOD_FUNCTIONS(X)
#undef X
    // The three that answer with a truth value instead of a result.
    int(__stdcall* FMOD_Studio_EventInstance_IsValid)(H);
};
Functions g_f;
bool g_loaded = false;
void* g_ownSystem = nullptr;
int g_lastError = 0;

constexpr int kHead = -1;  // FMOD_CHANNELCONTROL_DSP_HEAD
constexpr int kTail = -3;  // FMOD_CHANNELCONTROL_DSP_TAIL

bool Ok(int result) {
    if (result != 0) g_lastError = result;
    return result == 0;
}

const char* ErrorText(int e) {
    switch (e) {
        case 0: return "no error";
        case 1: return "bad command";
        case 28: return "internal error";
        case 30: return "invalid handle";
        case 31: return "invalid parameter";
        case 46: return "not ready";
        case 74: return "event not found";
        case 75: return "studio system not initialized";
        case 76: return "studio object not loaded";
        default: return "error";
    }
}

}  // namespace

bool LoadFrom(void* module, std::string* error) {
    if (g_loaded) return true;
    const auto dll = static_cast<HMODULE>(module);
    std::string missing;
    const auto get = [&](const char* name, auto& fn) {
        void* p = reinterpret_cast<void*>(GetProcAddress(dll, name));
        if (!p) missing += (missing.empty() ? "" : ", ") + std::string(name);
        std::memcpy(&fn, &p, sizeof(p));
    };
#define X(name, args) get(#name, g_f.name);
    SC_FMOD_FUNCTIONS(X)
#undef X
    get("FMOD_Studio_EventInstance_IsValid", g_f.FMOD_Studio_EventInstance_IsValid);
    if (!missing.empty()) {
        if (error) *error = "fmodstudio.dll has no " + missing;
        return false;
    }
    return g_loaded = true;
}

bool Ready(std::string* error) {
    if (g_ownSystem) return g_loaded;
    if (!sc_bindings.Resolve(error)) return false;
    if (g_loaded) return true;
    const HMODULE dll = GetModuleHandleW(L"fmodstudio.dll");
    if (!dll) {
        if (error) *error = "fmodstudio.dll is not loaded";
        return false;
    }
    return LoadFrom(dll, error);
}

void UseSystem(void* studioSystem) { g_ownSystem = studioSystem; }

void* System() {
    if (g_ownSystem) return g_ownSystem;
    if (!g_loaded || !sc_bindings.Resolved()) return nullptr;
    Obj* holder = StudioInstance.Get();
    return unity::Alive(holder) && StudioInitialized.Get(holder) ? StudioHandleField.Get(holder).handle : nullptr;
}

void* CoreSystem() {
    void* core = nullptr;
    H system = System();
    return system && Ok(g_f.FMOD_Studio_System_GetCoreSystem(system, &core)) ? core : nullptr;
}

std::string LastError() { return std::string(ErrorText(g_lastError)) + " (" + std::to_string(g_lastError) + ")"; }

// ---- Events

std::string Event::Path() const {
    char text[512] = {};
    int length = 0;
    return handle && Ok(g_f.FMOD_Studio_EventDescription_GetPath(handle, text, sizeof(text), &length)) ? text : "";
}
bool Event::Is3D() const {
    int v = 0;
    return handle && Ok(g_f.FMOD_Studio_EventDescription_Is3D(handle, &v)) && v;
}
bool Event::IsSnapshot() const {
    int v = 0;
    return handle && Ok(g_f.FMOD_Studio_EventDescription_IsSnapshot(handle, &v)) && v;
}
float Event::MaxDistance() const {
    float v = 0;
    return handle && Ok(g_f.FMOD_Studio_EventDescription_GetMaximumDistance(handle, &v)) ? v : 0;
}
int Event::InstanceCount() const {
    int n = 0;
    return handle && Ok(g_f.FMOD_Studio_EventDescription_GetInstanceCount(handle, &n)) ? n : 0;
}
std::span<Instance> Event::Instances(std::span<Instance> out) const {
    static_assert(sizeof(Instance) == sizeof(H));
    int n = 0;
    if (!handle || out.empty() ||
        !Ok(g_f.FMOD_Studio_EventDescription_GetInstanceList(handle, reinterpret_cast<H*>(out.data()),
                                                             static_cast<int>(out.size()), &n)))
        return {};
    return out.first(static_cast<size_t>(n));
}
Instance Event::Create() const {
    Instance i;
    if (handle && !Ok(g_f.FMOD_Studio_EventDescription_CreateInstance(handle, &i.handle))) i.handle = nullptr;
    return i;
}

bool Instance::Valid() const { return handle && g_f.FMOD_Studio_EventInstance_IsValid(handle) != 0; }
Event Instance::Description() const {
    Event e;
    if (handle && !Ok(g_f.FMOD_Studio_EventInstance_GetDescription(handle, &e.handle))) e.handle = nullptr;
    return e;
}
bool Instance::Start() const { return handle && Ok(g_f.FMOD_Studio_EventInstance_Start(handle)); }
bool Instance::Stop(bool fade) const { return handle && Ok(g_f.FMOD_Studio_EventInstance_Stop(handle, fade ? 0 : 1)); }
bool Instance::Release() const { return handle && Ok(g_f.FMOD_Studio_EventInstance_Release(handle)); }
Playing Instance::State() const {
    int s = static_cast<int>(Playing::kStopped);
    if (!handle || !Ok(g_f.FMOD_Studio_EventInstance_GetPlaybackState(handle, &s))) return Playing::kStopped;
    return static_cast<Playing>(s);
}
bool Instance::IsVirtual() const {
    int v = 0;
    return handle && Ok(g_f.FMOD_Studio_EventInstance_IsVirtual(handle, &v)) && v;
}
float Instance::Volume() const {
    float v = 0;
    return handle && Ok(g_f.FMOD_Studio_EventInstance_GetVolume(handle, &v, nullptr)) ? v : 0;
}
bool Instance::SetVolume(float gain) const { return handle && Ok(g_f.FMOD_Studio_EventInstance_SetVolume(handle, gain)); }
float Instance::Pitch() const {
    float v = 0;
    return handle && Ok(g_f.FMOD_Studio_EventInstance_GetPitch(handle, &v, nullptr)) ? v : 0;
}
bool Instance::SetPitch(float pitch) const { return handle && Ok(g_f.FMOD_Studio_EventInstance_SetPitch(handle, pitch)); }
bool Instance::SetPaused(bool paused) const { return handle && Ok(g_f.FMOD_Studio_EventInstance_SetPaused(handle, paused)); }
float Instance::MaxDistance() const {
    constexpr int kMaximumDistance = 4;  // FMOD_STUDIO_EVENT_PROPERTY_MAXIMUM_DISTANCE
    float own = -1;                      // and that stays when it has none of its own
    if (handle && Ok(g_f.FMOD_Studio_EventInstance_GetProperty(handle, kMaximumDistance, &own)) && own >= 0) return own;
    return Description().MaxDistance();
}
float Instance::Get(const char* parameter) const {
    float v = 0;
    return handle && Ok(g_f.FMOD_Studio_EventInstance_GetParameterByName(handle, parameter, &v, nullptr)) ? v : 0;
}
bool Instance::Set(const char* parameter, float value) const {
    return handle && Ok(g_f.FMOD_Studio_EventInstance_SetParameterByName(handle, parameter, value, 0));
}
Vec3 Instance::Position() const {
    Attributes3D a{};
    return handle && Ok(g_f.FMOD_Studio_EventInstance_Get3DAttributes(handle, &a)) ? a.position : Vec3{};
}
bool Instance::SetPosition(Vec3 position, Vec3 velocity) const {
    const Attributes3D a{position, velocity, {0, 0, 1}, {0, 1, 0}};
    return handle && Ok(g_f.FMOD_Studio_EventInstance_Set3DAttributes(handle, &a));
}
int Instance::TimelineMs() const {
    int v = 0;
    return handle && Ok(g_f.FMOD_Studio_EventInstance_GetTimelinePosition(handle, &v)) ? v : 0;
}
bool Instance::SetTimelineMs(int position) const {
    return handle && Ok(g_f.FMOD_Studio_EventInstance_SetTimelinePosition(handle, position));
}

Event Find(const char* path) {
    Event e;
    H system = System();
    if (system && !Ok(g_f.FMOD_Studio_System_GetEvent(system, path, &e.handle))) e.handle = nullptr;
    return e;
}

std::vector<Event> AllEvents() {
    std::vector<Event> out;
    H system = System();
    int banks = 0;
    if (!system || !Ok(g_f.FMOD_Studio_System_GetBankCount(system, &banks)) || banks <= 0) return out;
    std::vector<H> list(static_cast<size_t>(banks));
    if (!Ok(g_f.FMOD_Studio_System_GetBankList(system, list.data(), banks, &banks))) return out;
    list.resize(static_cast<size_t>(banks));
    for (H bank : list) {
        int n = 0;
        if (!Ok(g_f.FMOD_Studio_Bank_GetEventCount(bank, &n)) || n <= 0) continue;
        const size_t at = out.size();
        out.resize(at + static_cast<size_t>(n));
        static_assert(sizeof(Event) == sizeof(H));
        if (!Ok(g_f.FMOD_Studio_Bank_GetEventList(bank, reinterpret_cast<H*>(out.data() + at), n, &n))) n = 0;
        out.resize(at + static_cast<size_t>(n));
    }
    return out;
}

Instance PlayOnce(const Event& event, Vec3 position, float gain) {
    const Instance i = event.Create();
    if (!i) return i;
    i.SetPosition(position);
    if (gain != 1) i.SetVolume(gain);
    i.Start();
    i.Release();
    return i;
}

bool OwnEvent::Start(const Event& event, Vec3 position, float gain) {
    Stop(false);
    instance_ = event.Create();
    if (!instance_) return false;
    instance_.SetPosition(position);
    instance_.SetVolume(gain);
    if (instance_.Start()) return true;
    Stop(false);
    return false;
}
void OwnEvent::Stop(bool fade) {
    if (instance_) {
        instance_.Stop(fade);
        instance_.Release();
    }
    instance_ = {};
}

// ---- Locks. FMOD has one for each bus and refuses a second, so everything the
// mod puts on a bus or plays through it shares one.

namespace {

struct BusLock {
    H bus;
    int users;
};
std::vector<BusLock> g_locks;
void* g_locksIn = nullptr;  // the Studio system they belong to

bool LockBus(H bus) {
    if (g_locksIn != System()) {
        g_locks.clear();
        g_locksIn = System();
    }
    for (BusLock& lock : g_locks)
        if (lock.bus == bus) {
            ++lock.users;
            return true;
        }
    if (!Ok(g_f.FMOD_Studio_Bus_LockChannelGroup(bus))) return false;
    g_locks.push_back({bus, 1});
    return true;
}

void UnlockBus(H bus) {
    if (g_locksIn != System()) return;
    for (size_t i = 0; i < g_locks.size(); ++i) {
        if (g_locks[i].bus != bus) continue;
        if (--g_locks[i].users == 0) {
            Ok(g_f.FMOD_Studio_Bus_UnlockChannelGroup(bus));
            g_locks.erase(g_locks.begin() + static_cast<std::ptrdiff_t>(i));
        }
        return;
    }
}

}  // namespace

// ---- Sounds that are no events

bool OwnSound::Make(std::span<const float> samples) {
    Release();
    H core = CoreSystem();
    if (!core || samples.empty()) return false;
    constexpr unsigned k2D = 0x8, kSample = 0x100, kMemory = 0x800, kRaw = 0x1000;  // FMOD_MODE
    SoundInfo info;
    info.bytes = static_cast<unsigned>(samples.size_bytes());
    info.channels = 1;
    info.frequency = 48000;
    info.format = 5;  // FMOD_SOUND_FORMAT_PCMFLOAT
    if (!Ok(g_f.FMOD_System_CreateSound(core, samples.data(), k2D | kSample | kMemory | kRaw, &info, &sound_))) {
        sound_ = nullptr;
        return false;
    }
    system_ = System();
    return true;
}
OwnSound::operator bool() const { return sound_ && system_ == System(); }

bool OwnSound::Play(const Bus& bus, float gain, float pitch) {
    if (!*this) return false;
    if (bus.handle != bus_) {
        if (bus_) UnlockBus(bus_);
        // Without the lock a bus has a mixer channel only while something plays.
        bus_ = bus.handle && LockBus(bus.handle) ? bus.handle : nullptr;
    }
    // A moment after it was asked for: until then nothing plays.
    H group = nullptr, channel = nullptr;
    if (!bus_ || !Ok(g_f.FMOD_Studio_Bus_GetChannelGroup(bus_, &group)) || !group) return false;
    if (!Ok(g_f.FMOD_System_PlaySound(CoreSystem(), sound_, group, 1, &channel))) return false;
    Ok(g_f.FMOD_Channel_SetVolume(channel, gain));
    Ok(g_f.FMOD_Channel_SetPitch(channel, pitch));
    return Ok(g_f.FMOD_Channel_SetPaused(channel, 0));
}

void OwnSound::Release() {
    if (sound_ && System() == system_ && system_) {
        Ok(g_f.FMOD_Sound_Release(sound_));
        if (bus_) UnlockBus(bus_);
    }
    sound_ = bus_ = system_ = nullptr;
}

// ---- Buses and global parameters

Bus FindBus(const char* path) {
    Bus b;
    H system = System();
    if (system && !Ok(g_f.FMOD_Studio_System_GetBus(system, path, &b.handle))) b.handle = nullptr;
    return b;
}
float Bus::Volume() const {
    float v = 0;
    return handle && Ok(g_f.FMOD_Studio_Bus_GetVolume(handle, &v, nullptr)) ? v : 0;
}
bool Bus::SetVolume(float gain) const { return handle && Ok(g_f.FMOD_Studio_Bus_SetVolume(handle, gain)); }
bool Bus::SetMute(bool mute) const { return handle && Ok(g_f.FMOD_Studio_Bus_SetMute(handle, mute)); }

float Global(const char* parameter) {
    float v = 0;
    H system = System();
    return system && Ok(g_f.FMOD_Studio_System_GetParameterByName(system, parameter, &v, nullptr)) ? v : 0;
}
bool SetGlobal(const char* parameter, float value) {
    H system = System();
    return system && Ok(g_f.FMOD_Studio_System_SetParameterByName(system, parameter, value, 0));
}
Vec3 ListenerPosition() {
    Attributes3D a{};
    H system = System();
    return system && Ok(g_f.FMOD_Studio_System_GetListenerAttributes(system, 0, &a, nullptr)) ? a.position : Vec3{};
}

// ---- Effects

Filter& Filter::operator=(Filter&& o) noexcept {
    if (this == &o) return *this;
    Remove();
    effect_ = o.effect_;
    bus_ = std::exchange(o.bus_, nullptr);
    instance_ = std::exchange(o.instance_, nullptr);
    group_ = std::exchange(o.group_, nullptr);
    dsp_ = std::exchange(o.dsp_, nullptr);
    system_ = o.system_;
    parameters_ = std::move(o.parameters_);
    return *this;
}

void Filter::On(const Bus& bus) { Target(bus.handle, nullptr); }
void Filter::On(const Instance& instance) { Target(nullptr, instance.handle); }

void Filter::Target(void* bus, void* instance) {
    if (bus == bus_ && instance == instance_) return;
    Remove();
    // Without the lock a bus has a mixer channel only while something plays.
    if (bus && !LockBus(bus)) return;
    bus_ = bus;
    instance_ = instance;
    system_ = System();
}

void* Filter::CurrentGroup() const {
    void* group = nullptr;
    if (bus_ && !Ok(g_f.FMOD_Studio_Bus_GetChannelGroup(bus_, &group))) return nullptr;
    if (instance_ && !Ok(g_f.FMOD_Studio_EventInstance_GetChannelGroup(instance_, &group))) return nullptr;
    return group;
}

bool Filter::Update() {
    if (!bus_ && !instance_) return false;
    if (System() != system_) {  // everything was in a system that is no more
        bus_ = instance_ = group_ = dsp_ = nullptr;
        return false;
    }
    void* group = CurrentGroup();
    if (group == group_) return group_ != nullptr;
    // A new channel, or none. FMOD took the effect out of the old one when it
    // freed that.
    group_ = nullptr;
    if (!group) return false;
    if (!dsp_) {
        H core = CoreSystem();
        if (!core || !Ok(g_f.FMOD_System_CreateDSPByType(core, static_cast<int>(effect_), &dsp_))) {
            dsp_ = nullptr;
            return false;
        }
        for (size_t i = 0; i < parameters_.size(); ++i) Send(i);
    }
    // On an event at its input side: thunder and the wind in trees leave the mix at
    // their object panner, and what sits behind that never hears them.
    if (!Ok(g_f.FMOD_ChannelGroup_AddDSP(group, instance_ ? kTail : 0, dsp_))) return false;
    group_ = group;
    return true;
}

void Filter::Remove() {
    if ((bus_ || instance_) && System() == system_ && system_) {
        // Only from the channel it sits in now: an old one may be freed.
        if (group_ && dsp_ && CurrentGroup() == group_) Ok(g_f.FMOD_ChannelGroup_RemoveDSP(group_, dsp_));
        if (dsp_) Ok(g_f.FMOD_DSP_Release(dsp_));
        if (bus_) UnlockBus(bus_);
    }
    bus_ = instance_ = group_ = dsp_ = nullptr;
}

void Filter::Send(size_t i) {
    const Parameter& p = parameters_[i];
    if (p.isInt) {
        Ok(g_f.FMOD_DSP_SetParameterInt(dsp_, p.index, static_cast<int>(p.value)));
    } else {
        Ok(g_f.FMOD_DSP_SetParameterFloat(dsp_, p.index, p.value));
    }
}

void Filter::SetFloat(int index, float value) {
    for (size_t i = 0; i < parameters_.size(); ++i) {
        if (parameters_[i].index != index) continue;
        if (parameters_[i].value == value && !parameters_[i].isInt) return;
        parameters_[i] = {index, false, value};
        if (dsp_) Send(i);
        return;
    }
    parameters_.push_back({index, false, value});
    if (dsp_) Send(parameters_.size() - 1);
}

void Filter::SetInt(int index, int value) {
    const float v = static_cast<float>(value);
    for (size_t i = 0; i < parameters_.size(); ++i) {
        if (parameters_[i].index != index) continue;
        if (parameters_[i].value == v && parameters_[i].isInt) return;
        parameters_[i] = {index, true, v};
        if (dsp_) Send(i);
        return;
    }
    parameters_.push_back({index, true, v});
    if (dsp_) Send(parameters_.size() - 1);
}

void Filter::SetBand(int band, Band type, float hz, float gainDb, float q) {
    if (effect_ != Effect::kEqualizer || band < 0 || band > 4) return;
    SetInt(band * 4, static_cast<int>(type));
    SetFloat(band * 4 + 1, std::clamp(hz, 20.0f, 22000.0f));
    SetFloat(band * 4 + 2, std::clamp(q, 0.1f, 10.0f));
    SetFloat(band * 4 + 3, std::clamp(gainDb, -30.0f, 30.0f));
}

float LevelDb(const Bus& bus) {
    void *group = nullptr, *head = nullptr;
    if (!bus.handle || !Ok(g_f.FMOD_Studio_Bus_GetChannelGroup(bus.handle, &group)) || !group ||
        !Ok(g_f.FMOD_ChannelGroup_GetDSP(group, kHead, &head)))
        return -100;
    MeteringInfo out{};
    const bool measured = Ok(g_f.FMOD_DSP_GetMeteringInfo(head, nullptr, &out)) && out.channels > 0;
    Ok(g_f.FMOD_DSP_SetMeteringEnabled(head, 0, 1));
    if (!measured) return -100;
    float power = 0;
    for (int i = 0; i < out.channels && i < 32; ++i) power += out.rms[i] * out.rms[i];
    return GainToDb(std::sqrt(power / static_cast<float>(out.channels)));
}

}  // namespace fmod
}  // namespace sc
