// A sound behind a wall is duller than one in the open: voices and steps of
// cannibals and creatures, fires, radios, traps, things that fall.
//
// The game's events know distance and direction but nothing about what stands
// between. There is no list of what plays, so the 2000 or so events that matter
// are asked in turn, 64 per tick, and those that play every tick. Four rays go
// to each source, one beside and one above the straight one: a tree hides one of
// them, a wall all four. Only then does the source get an equalizer. What
// nobody can hear, a radio 1700 m away, gets neither.
//
// Rain, wind, animals and water are left to indoor_muffle.
#include <algorithm>
#include <string>
#include <vector>

#include "feature.h"
#include "fmod.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("wall_muffle");

constexpr size_t kMostSources = 16;
constexpr size_t kAskPerTick = 64;
constexpr size_t kNamePerTick = 50;
constexpr int kRaysPerTick = 4;
constexpr double kRemember = 20;     // seconds an event is asked every tick after it was last heard
constexpr float kTooNear = 1.5f;     // the player's own hands
constexpr float kCutoffBehind = 1400;

// Farther away than this nobody hears a source. The distance the banks give an
// event is not enough: measured on 500 of them, one in seven is still heard just
// beyond it (an axe that hits a body 20 m away at -35 dB). At twice the distance,
// and 100 m at least, next to nothing is left of what fades. A few do not fade
// at all, among them voices of cannibals (300 m): from 600 m on they are not
// muffled.
float Earshot(float reach) { return std::max(2 * reach, 100.0f); }

bool Matters(const std::string& path) {
    if (path.find("BACKUP") != path.npos) return false;
    for (const char* s : {"event:/mutants/", "event:/SotF Events/Mutant", "event:/SotF Events/Virginia",
                          "event:/SotF Events/VO/Virginia", "event:/SotF Events/VO/Timmy", "event:/SotF Events/Robby",
                          "event:/SotF Events/Traps", "event:/SotF Events/Combat", "event:/fire/", "event:/combat/",
                          "event:/physics/", "event:/SotF_Music/Small Radio", "event:/SotF_Music/RadioTracks",
                          "event:/SotF_Music/cassettes", "event:/SotF_Music/BandTracks"})
        if (path.starts_with(s)) return true;
    return false;
}

class WallMuffle final : public Feature {
public:
    WallMuffle()
        : Feature({.id = "wall_muffle",
                   .section = "sound",
                   .title = {"Sounds behind walls", "Звуки за стеной"},
                   .help = {"Voices, steps, fires and radios are quieter and duller when a wall, a door or a hill is "
                            "between you and them.",
                            "Голоса, шаги, костры и радио звучат тише и глуше, если между вами стена, дверь или "
                            "холм."},
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready},
                   .yields = {compat::kSoundPhysics}}) {}

    Option<float> depth{this, "depth_db", 5, 0, 15,
                        {"How much quieter behind a wall, dB", "Насколько тише за стеной, дБ"}, 1};

    void Tick(const Frame& frame) override {
        if (!Sorted()) return;
        auto& space = sound::Space::Get();
        space.Update(frame);
        if (mask_ == 0) mask_ = unity::LayerMaskOf({"Default", "BasicCollider", "Prop", "Terrain"});
        AskInTurn(frame.now);
        for (Source& s : sources_) s.here = false;
        AskTheHeard(frame);
        Forget();
        CastRays(frame.cameraPos);
        // Through an open door more comes in than the straight line lets.
        const float inside = frame.room == Room::kNone ? 1.0f : 1 - 0.5f * space.Exposure();
        for (Source& s : sources_) Shape(&s, inside, frame.dt);
    }

    void Reset() override {
        for (Source& s : sources_) s.filter.Remove();
        sources_.clear();
        heard_.clear();
        events_.clear();
        unsorted_.clear();
        sorted_ = 0;
        turn_ = 0;
        round_ = 0;
        mask_ = 0;
        listed_ = false;
    }

private:
    struct Known {
        fmod::Event event;
        float reach = 0;  // metres
        bool heard = false;
    };
    struct Heard {
        size_t event;
        double last;
    };
    struct Source {
        fmod::Instance instance;
        fmod::Filter filter;
        Vec3 at{};
        float distance = 0;
        bool blocked[4] = {};
        int cast = 0;         // rays so far, up to four
        int next = 0;
        float behind = -1;    // 0 in the open, 1 behind a wall; -1 not known yet
        bool here = true;
    };

    // The names cost most: a few per tick in the first second in a world.
    bool Sorted() {
        if (!listed_) {
            unsorted_ = fmod::AllEvents();
            listed_ = true;
            if (unsorted_.empty()) LOGW("wall_muffle: the banks list no events");
        }
        if (sorted_ >= unsorted_.size()) return !events_.empty();
        for (size_t n = 0; n < kNamePerTick && sorted_ < unsorted_.size(); ++n, ++sorted_) {
            const fmod::Event& event = unsorted_[sorted_];
            if (event.Is3D() && Matters(event.Path())) events_.push_back({event, event.MaxDistance()});
        }
        if (sorted_ >= unsorted_.size())
            LOGI("wall_muffle: listens to %zu of %zu events", events_.size(), unsorted_.size());
        return false;
    }

    void AskInTurn(double now) {
        for (size_t n = std::min(kAskPerTick, events_.size()); n > 0; --n) {
            Known& known = events_[turn_];
            if (!known.heard && known.event.InstanceCount() > 0) {
                known.heard = true;
                heard_.push_back({turn_, now});
            }
            turn_ = (turn_ + 1) % events_.size();
        }
    }

    void AskTheHeard(const Frame& frame) {
        fmod::Instance playing[8];
        for (size_t i = 0; i < heard_.size();) {
            Heard& h = heard_[i];
            const auto list = events_[h.event].event.Instances(playing);
            if (!list.empty()) h.last = frame.now;
            if (frame.now - h.last > kRemember) {
                events_[h.event].heard = false;
                heard_[i] = heard_.back();
                heard_.pop_back();
                continue;
            }
            for (const fmod::Instance& instance : list)
                Meet(instance, events_[h.event].reach, frame.cameraPos);
            ++i;
        }
    }

    void Meet(const fmod::Instance& instance, float reach, Vec3 ear) {
        const Vec3 at = instance.Position();
        const float distance = Distance(at, ear);
        // Out of earshot; looked at again on the next tick. A reach of 0 is not
        // known, and the game can give a source another one than its event has.
        if (reach > 0 && distance > Earshot(reach) && distance > Earshot(instance.MaxDistance())) return;
        auto it = std::find_if(sources_.begin(), sources_.end(),
                               [&](const Source& s) { return s.instance == instance; });
        if (it == sources_.end()) {
            if (distance < kTooNear) return;
            if (sources_.size() >= kMostSources) {  // the farthest makes room for a nearer one
                it = std::max_element(sources_.begin(), sources_.end(),
                                      [](const Source& a, const Source& b) { return a.distance < b.distance; });
                if (it->distance < distance + 2) return;
                it->filter.Remove();
                *it = Source();
            } else {
                sources_.emplace_back();
                it = sources_.end() - 1;
            }
            it->instance = instance;
        }
        it->here = true;
        it->at = at;
        it->distance = distance;
    }

    void Forget() {
        for (size_t i = 0; i < sources_.size();) {
            if (sources_[i].here) {
                ++i;
                continue;
            }
            sources_[i].filter.Remove();
            if (i + 1 < sources_.size()) sources_[i] = std::move(sources_.back());
            sources_.pop_back();
        }
    }

    void CastRays(Vec3 ear) {
        int left = kRaysPerTick;
        // A voice is short: a new source gets all of its rays at once.
        for (Source& s : sources_)
            for (; s.cast < 4 && left > 0; --left) Cast(&s, ear);
        if (left < kRaysPerTick || sources_.empty()) return;
        for (size_t n = std::min<size_t>(2, sources_.size()); n > 0; --n) {
            round_ = (round_ + 1) % sources_.size();
            Cast(&sources_[round_], ear);
        }
    }

    void Cast(Source* s, Vec3 ear) {
        // Events sit at the feet of who makes them.
        const Vec3 to = s->at + Vec3{0, 0.9f, 0};
        const Vec3 ahead = Normalized(to - ear);
        const Vec3 side = Normalized(Cross({0, 1, 0}, ahead));
        const Vec3 off = s->next == 0   ? Vec3{0, 0, 0}
                         : s->next == 1 ? side * 0.8f
                         : s->next == 2 ? side * -0.8f
                                        : Vec3{0, 1.1f, 0};
        // From the ear itself, so that no ray starts beyond the wall one leans
        // on; not quite to the end, where the source has colliders of its own.
        const Vec3 way = to + off - ear;
        const float length = Length(way) - 0.8f;
        s->blocked[s->next] = length > 0.3f && unity::Raycast(ear, Normalized(way), length, mask_);
        s->next = (s->next + 1) % 4;
        s->cast = std::min(s->cast + 1, 4);
    }

    void Shape(Source* s, float inside, float dt) {
        if (s->cast < 4) return;
        const int blocked = s->blocked[0] + s->blocked[1] + s->blocked[2] + s->blocked[3];
        float wanted = blocked == 4 ? inside : blocked == 3 ? 0.5f * inside : 0;
        if (s->distance < kTooNear) wanted = 0;
        s->behind = s->behind < 0 ? wanted : Glide(s->behind, wanted, 0.5f, dt);
        if (s->behind < 0.01f) {
            s->filter.Remove();
            return;
        }
        s->filter.SetBand(0, fmod::Band::kLowPass12, 22000 * std::pow(kCutoffBehind / 22000, std::pow(s->behind, 0.8f)));
        s->filter.SetBand(1, fmod::Band::kHighShelf, 40, -depth * s->behind);  // everything one can hear
        s->filter.On(s->instance);
        if (s->filter.Update() && !told_) {
            told_ = true;
            LOGI("wall_muffle: the first sound behind something: %s, %.0f m away",
                 s->instance.Description().Path().c_str(), s->distance);
        }
    }

    std::vector<fmod::Event> unsorted_;
    std::vector<Known> events_;
    std::vector<Heard> heard_;
    std::vector<Source> sources_;
    size_t sorted_ = 0, turn_ = 0, round_ = 0;
    int32_t mask_ = 0;
    bool listed_ = false, told_ = false;
};

SC_FEATURE(WallMuffle);

}  // namespace
}  // namespace sc
