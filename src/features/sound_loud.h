#pragma once
// The loud sounds of the world - shots, blasts, falling trees, axes on wood - as
// they start, and copies of them that reach the listener from afar. Shared by
// valley_echo, far_sounds, stunned_ears and gun_smoke; whichever of them runs
// first in a frame does the work.
//
// No hook: features run just before the game hands its sound commands to FMOD, so
// an instance that is new in the list of its event has not been heard yet. That
// also finds the sounds of other players and of cannibals, whoever started them.
// A new sound is in New() for one frame, so whoever reads it says everyFrame = true:
// a feature that the runner calls less often, to save time, would miss shots.
// Nothing here reaches other players or the ears of an enemy: the game tells its
// cannibals about noise by a way of its own (VailAudioManager), not through FMOD.
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

#include "fmod.h"
#include "frame.h"
#include "types.h"

namespace sc::sound {

inline constexpr float kSpeedOfSound = 340;  // metres per second

enum class Noise { kShot, kBlast, kTree, kChop };

struct LoudEvent {
    const char* path;
    Noise noise;
    // Measured with the game's banks: the loudest 0.1 s, in dB, at kHeardAt metres.
    std::array<float, 6> db;
};
inline constexpr std::array<float, 6> kHeardAt{2, 5, 16, 40, 80, 120};

#define SC_WEAPONS "event:/SotF Events/player sounds/Weapons/"
inline constexpr LoudEvent kLoudEvents[] = {
    {SC_WEAPONS "PistolTactical/PistoltacticalFire", Noise::kShot, {-6, -9, -20, -30, -42, -55}},
    {SC_WEAPONS "PistolTacticalNPC/PistolTacticalFire_npc", Noise::kShot, {-9, -15, -25, -29, -31, -43}},
    {SC_WEAPONS "PistolTacticalNPC/PistolTacticalFireBig_npc", Noise::kShot, {-7, -14, -25, -35, -43, -53}},
    {SC_WEAPONS "Rifle/rifle_fire", Noise::kShot, {-6, -8, -9, -14, -20, -34}},
    {SC_WEAPONS "RevolverTactical/RevolverTactical_fire", Noise::kShot, {-3, -8, -20, -30, -33, -44}},
    {"event:/SotF Events/player sounds/Shotgun_combat", Noise::kShot, {-7, -9, -13, -21, -35, -120}},
    {"event:/combat/bombs/explosion", Noise::kBlast, {-5, -3, -4, -5, -21, -42}},
    // The game lets these three end at 20 to 30 m.
    {SC_WEAPONS "ArrowsUpgraded/ArrowExplosive_Explosion", Noise::kBlast, {-3, -4, -13, -120, -120, -120}},
    {"event:/SotF Events/props/PropaneExplosion", Noise::kBlast, {-4, -8, -31, -120, -120, -120}},
    {"event:/SotF Events/Traps/UberTrap/Uber_Explosion", Noise::kBlast, {-5, -9, -31, -120, -120, -120}},
    {"event:/player/build/tree_ground", Noise::kTree, {-5, -4, -11, -17, -26, -37}},
    {"event:/physics/wood/structure_fall", Noise::kTree, {-11, -10, -16, -22, -30, -35}},
    {"event:/combat/weapons/axe/axe_hits_tree", Noise::kChop, {-10, -15, -20, -36, -106, -120}},
    {"event:/combat/weapons/axe/axe_rusty_hits_tree", Noise::kChop, {-14, -13, -22, -32, -42, -120}},
    {"event:/player/actions/impacts/axe_tree", Noise::kChop, {-13, -19, -44, -120, -120, -120}},
    {"event:/player/actions/impacts/machete_hit_tree", Noise::kChop, {-15, -17, -36, -120, -120, -120}},
    {"event:/combat/weapons/rock/rock_hits_tree", Noise::kChop, {-5, -9, -30, -120, -120, -120}},
    {"event:/combat/weapons/guitar/guitar_hits_tree", Noise::kChop, {-10, -8, -17, -30, -52, -65}},
    {"event:/SotF Events/player sounds/Build Sounds/build_split_log_chop", Noise::kChop,
     {-13, -21, -31, -120, -120, -120}},
};
#undef SC_WEAPONS

// How loud the game itself lets it be heard at this distance.
inline float LoudnessAt(const LoudEvent& what, float metres) {
    if (metres <= kHeardAt.front()) return what.db.front();
    for (size_t i = 1; i < kHeardAt.size(); ++i) {
        if (metres > kHeardAt[i]) continue;
        const float t = std::log(metres / kHeardAt[i - 1]) / std::log(kHeardAt[i] / kHeardAt[i - 1]);
        return Lerp(what.db[i - 1], what.db[i], t);
    }
    return std::max(what.db.back() - 40 * std::log2(metres / kHeardAt.back()), -120.0f);
}

// How loud it would arrive in open country, in dB: what far_sounds makes of it.
inline float Carried(Noise noise, float metres) {
    const float at50 = noise == Noise::kBlast ? -11.0f : noise == Noise::kShot ? -23.0f : -19.0f;
    return at50 - 20 * std::log10(std::max(metres, 10.0f) / 50) - metres / 60;
}

class Loud {
public:
    struct Sound {
        fmod::Instance instance;
        fmod::Event event;
        const LoudEvent* what = nullptr;
        Vec3 position{};
        float distance = 0;       // from the camera
        bool suppressed = false;  // a pistol with a silencer: the game sets "upgrade" to 0.2
    };

    static Loud& Get() {
        static Loud loud;
        return loud;
    }

    void Update(const Frame& f) {
        if (f.number == number_ && f.now == now_) return;
        // Nobody asked for a second, or this is another world: what plays by now
        // has been heard.
        const bool fresh = number_ == 0 || f.now < now_ || f.now - now_ > 1.0 || system_ != fmod::System();
        if (fresh) {
            *this = Loud();
            system_ = fmod::System();
            for (const LoudEvent& what : kLoudEvents)
                if (const fmod::Event event = fmod::Find(what.path)) events_.push_back({event, &what});
        }
        number_ = f.number;
        now_ = f.now;
        new_.clear();
        for (Known& k : known_) k.here = false;
        fmod::Instance playing[24];
        for (const Source& source : events_)
            for (const fmod::Instance& instance : source.event.Instances(playing)) Look(source, instance, fresh, f);
        std::erase_if(known_, [](const Known& k) { return !k.here; });
    }

    // What has started since the last frame, before it is heard.
    std::span<const Sound> New() const { return new_; }
    // How many of the events the banks have.
    int Events() const { return static_cast<int>(events_.size()); }
    // A copy the mod has made: it is no new sound of the world.
    void Ours(const fmod::Instance& copy) { known_.push_back({copy, true, true}); }

    // True once in every world: a sound to rehearse with, see Rehearsal.
    bool TakeRehearsal(Sound* sound) {
        if (rehearsed_ || events_.empty()) return false;
        rehearsed_ = true;
        *sound = {};
        sound->event = events_.front().event;
        sound->what = events_.front().what;
        return true;
    }

    // far_sounds is on, so the sound itself takes its time as well, and is carried on.
    void DirectIsLate(double now, bool carried) {
        lateAt_ = now;
        carried_ = carried;
    }
    bool IsDirectLate() const { return now_ - lateAt_ < 0.5; }
    // How loud the listener hears it, with that.
    float Heard(const Sound& s) const {
        const float itself = LoudnessAt(*s.what, s.distance);
        return IsDirectLate() && carried_ && s.what->noise != Noise::kChop
                   ? std::max(itself, Carried(s.what->noise, s.distance))
                   : itself;
    }

private:
    struct Source {
        fmod::Event event;
        const LoudEvent* what;
    };
    struct Known {
        fmod::Instance instance;
        bool told = false, here = true;
        int tries = 0;
    };

    void Look(const Source& source, const fmod::Instance& instance, bool fresh, const Frame& f) {
        auto k = std::find_if(known_.begin(), known_.end(), [&](const Known& o) { return o.instance == instance; });
        if (k == known_.end()) {
            known_.push_back({instance, fresh});
            k = known_.end() - 1;
        }
        k->here = true;
        const fmod::Playing state = instance.State();
        const bool stopped = state == fmod::Playing::kStopped || state == fmod::Playing::kStopping;
        if (k->told) {
            if (stopped) k->told = false;  // one that the game keeps and starts again
            return;
        }
        if (stopped) return;
        const Vec3 at = instance.Position();
        // Some get their place a moment after they were started.
        const bool nowhere = at.x == 0 && at.y == 0 && at.z == 0;
        if (nowhere && ++k->tries < 3) return;
        k->told = true;
        if (nowhere) return;
        new_.push_back({instance, source.event, source.what, at, Distance(at, f.cameraPos),
                        source.what->noise == Noise::kShot && instance.Get("upgrade") > 0.1f});
    }

    uint64_t number_ = 0;
    double now_ = 0, lateAt_ = -1e9;
    bool carried_ = false, rehearsed_ = false;
    void* system_ = nullptr;
    std::vector<Source> events_;
    std::vector<Known> known_;
    std::vector<Sound> new_;
};

// A copy of a loud sound that comes to the listener from afar: later, duller, and
// from the side of a point in the world. It plays a few metres from the ear, where
// its loudness is known, because the game's own curves end long before such a
// sound would.
class Distant {
public:
    struct Way {
        Vec3 from{};         // a point in the world
        float wait = 0;      // seconds from now
        float db = -30;      // loudness at the ear
        float cutoff = 2000; // Hz
        float smear = -80;   // dB of reverberation; -80: none
    };

    Distant() = default;
    Distant(Distant&&) = default;
    Distant& operator=(Distant&&) = default;

    // Not for a suppressed shot: nothing of that is heard far away.
    bool Start(const Loud::Sound& sound, const Way& way, const Frame& frame) {
        copy_ = sound.event.Create();
        if (!copy_) return false;
        Loud::Get().Ours(copy_);
        from_ = way.from;
        wait_ = way.wait;
        Place(frame);
        copy_.SetVolume(DbToGain(std::min(way.db - LoudnessAt(*sound.what, kNear), 6.0f)));
        copy_.Start();
        copy_.SetPaused(true);  // until the effects are in its way, and the time has come
        copy_.Release();        // it is freed when it ends
        dull_.SetBand(0, fmod::Band::kLowPass12, way.cutoff);
        dull_.SetBand(1, fmod::Band::kLowPass12, way.cutoff * 1.6f);
        dull_.On(copy_);
        if (way.smear > -60) {
            smeared_ = true;
            smear_.SetFloat(0, 1400);  // ms until it has died away
            smear_.SetFloat(1, 30);
            smear_.SetFloat(2, 45);
            smear_.SetFloat(4, 40);    // % of that time for the highs
            smear_.SetFloat(9, 3000);  // Hz
            smear_.SetFloat(11, way.smear);
            smear_.SetFloat(12, 0);
            smear_.On(copy_);
        }
        return true;
    }

    // Every tick; false when it has ended.
    bool Tick(const Frame& frame) {
        if (!copy_.IsPlaying()) {
            Stop();
            return false;
        }
        if (!frame.paused) wait_ -= frame.dt;
        Place(frame);
        const bool ready = dull_.Update() & (smeared_ ? smear_.Update() : true);
        if (!going_ && wait_ <= 0 && (ready || wait_ < -0.3f)) going_ = copy_.SetPaused(false);
        return true;
    }

    void Stop() {
        dull_.Remove();
        smear_.Remove();
        if (copy_) copy_.Stop(false);
        copy_ = {};
    }

private:
    static constexpr float kNear = 5;  // metres from the ear
    void Place(const Frame& frame) const {
        copy_.SetPosition(frame.cameraPos + Normalized(from_ - frame.cameraPos) * kNear);
    }

    fmod::Instance copy_;
    fmod::Filter dull_, smear_{fmod::Effect::kReverb};
    Vec3 from_{};
    float wait_ = 0;
    bool smeared_ = false, going_ = false;
};

// The first copy of all took 20 ms, in the frame of the shot: FMOD makes a
// reverberation, and its code comes from the disk. So a copy that nobody can hear
// is made and dropped behind the black screen, or in the pause menu when the mod
// was switched on in a game. Once in every world for all features together.
class Rehearsal {
public:
    // On every tick, after Loud::Update.
    void Tick(const Frame& frame) {
        if (left_ > 0) {
            if (--left_ == 0 || !copy_.Tick(frame)) Stop();
            return;
        }
        Loud::Sound sound;
        if (!(frame.unseen || frame.paused) || !Loud::Get().TakeRehearsal(&sound)) return;
        copy_ = Distant();
        // It stays paused: its time would come in some days.
        const Distant::Way way{frame.cameraPos + frame.cameraForward * 5.0f, 1e6f, -200, 2000, -7};
        if (copy_.Start(sound, way, frame)) left_ = kTicks;
    }
    void Stop() {
        copy_.Stop();
        left_ = 0;
    }

private:
    static constexpr int kTicks = 8;  // the effects are in the signal path after two or three
    Distant copy_;
    int left_ = 0;
};

// Steps them all and drops those that have ended.
inline void TickAll(std::vector<Distant>* copies, const Frame& frame) {
    for (size_t i = 0; i < copies->size();) {
        if ((*copies)[i].Tick(frame)) {
            ++i;
            continue;
        }
        if (i + 1 < copies->size()) (*copies)[i] = std::move(copies->back());
        copies->pop_back();
    }
}

}  // namespace sc::sound
