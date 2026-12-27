// Birds, frogs and insects fall silent in the rain and when something hunts.
//
// The bed of the forest is one event of the game, which knows the hour and the
// season by itself: birds by day, crickets at night. It knows neither rain nor
// cannibals. This turns it down, and the calls of single animals with it: fast
// when danger comes near, slowly back when it has gone.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "fmod.h"
#include "sound_instances.h"
#include "sound_space.h"

namespace sc {
namespace {

SC_BINDINGS("wildlife_hush");
SC_CLASS(ActorManager, "Sons.Ai.Vail", "VailActorManager");
SC_FIELD(Actors, ActorManager, "static Sons.Ai.Vail.VailActorManager _instance", Obj*);
SC_FIELD(ActiveActors, ActorManager, "System.Collections.Generic.List<Sons.Ai.Vail.VailActor> _activeActors", Obj*);
SC_CLASS(Actor, "Sons.Ai.Vail", "VailActor");
SC_METHOD(ClassOf, Actor, "Sons.Ai.Vail.VailActorClassId get_ClassId()", int32_t(Obj*));
SC_METHOD(PositionOf, Actor, "UnityEngine.Vector3 Position()", Vec3(Obj*));
SC_METHOD(IsDead, Actor, "System.Boolean IsDead()", bool(Obj*));
SC_ENUM(kCannibal, "Sons.Ai.Vail.VailActorClassId.Cannibal", 1);
SC_ENUM(kCreepy, "Sons.Ai.Vail.VailActorClassId.Creepy", 2);

constexpr const char* kVoices[] = {
    "event:/SotF Events/Ambient/Biomes/SotF_default_amb",
    "event:/SotF Events/Ambient/Animals/Frogs/frog_idle",
    "event:/SotF Events/Ambient/Birds/Seagulls/seagull_flying_call",
    "event:/SotF Events/Ambient/Birds/Seagulls/seagull_ground_call",
    "event:/SotF Events/Ambient/Birds/Ducks/bird_duck_quack",
    "event:/SotF Events/Ambient/Birds/Eagles/eagle_bald_cry",
    "event:/ambient/fauna/squirrels/squirrel_vox",
};
constexpr size_t kMostVoices = 24;

class WildlifeHush final : public Feature {
public:
    WildlifeHush()
        : Feature({.id = "wildlife_hush",
                   .section = "sound",
                   .title = {"The forest holds its breath", "Лес затихает"},
                   .help = {"Birds, frogs and insects fall silent in the rain and when cannibals or creatures are "
                            "near. When it is over they come back little by little.",
                            "Птицы, лягушки и насекомые замолкают в дождь и когда рядом каннибалы или твари. Когда "
                            "всё стихает, они понемногу возвращаются."},
                   .interval = 0.05f,
                   .bindings = &sc_bindings,
                   .needs = {fmod::Ready}}) {}

    Option<float> distance{this, "danger_m", 50, 0, 120,
                           {"Distance of a danger, metres; 0: rain only",
                            "Расстояние до опасности, метры; 0: только дождь"}, 5};
    Option<float> depth{this, "depth_db", 18, 6, 40,
                        {"How much quieter, dB", "Насколько тише, дБ"}, 1};

    void Tick(const Frame& frame) override {
        if (frame.now >= nextLook_) {
            nextLook_ = frame.now + 0.5;
            danger_ = distance > 0 && !frame.inCave ? Danger(frame.playerPos) : 0;
        }
        const float hush = std::max(danger_, InRain(frame));
        // Three seconds to fall silent, twenty until the first dares again.
        hush_ = Glide(hush_, hush, hush > hush_ ? 3.0f : 20.0f, frame.dt);
        if (hush_ < 0.01f) {
            voices_.Clear(PutBack);
            return;
        }
        if (events_.empty())
            for (const char* path : kVoices)
                if (const fmod::Event event = fmod::Find(path)) events_.push_back(event);
        if (danger_ > 0.5f && !told_) {
            told_ = true;
            LOGI("wildlife_hush: something is near, the forest falls silent");
        }
        const float gain = DbToGain(-depth * hush_);
        voices_.Step(
            events_, kMostVoices,
            [&](const fmod::Instance& voice, Borrowed<float>& volume) {
                volume.Update(voice.Volume(), [&](float base) { return base * gain; },
                              [&](float v) { voice.SetVolume(v); });
            },
            [](const fmod::Instance&, Borrowed<float>&) {});
    }

    void Reset() override {
        voices_.Clear(PutBack);
        events_.clear();
        hush_ = danger_ = 0;
        nextLook_ = 0;
    }

private:
    static void PutBack(const fmod::Instance& voice, Borrowed<float>& volume) {
        if (voice.Valid()) volume.Restore(voice.Volume(), [&](float v) { voice.SetVolume(v); });
    }

    static float InRain(const Frame& frame) {
        if (frame.snowing) return 0;
        switch (frame.rain) {
            case Rain::kLight: return 0.3f;
            case Rain::kMedium: return 0.6f;
            case Rain::kHeavy: return 0.9f;
            default: return 0;
        }
    }

    // 1 when a living enemy is half the distance away or closer, 0 beyond it.
    float Danger(Vec3 player) const {
        Obj* manager = Actors.Get();
        if (!unity::Alive(manager)) return 0;
        float nearest = 1e9f;
        for (Obj* actor : unity::ListItems(ActiveActors.Get(manager))) {
            if (!unity::Alive(actor)) continue;
            const int32_t kind = ClassOf(actor);
            if ((kind != kCannibal && kind != kCreepy) || IsDead(actor)) continue;
            nearest = std::min(nearest, Distance(PositionOf(actor), player));
        }
        return InverseLerp(distance, distance / 2, nearest);
    }

    std::vector<fmod::Event> events_;
    sound::Followers<Borrowed<float>> voices_;
    float hush_ = 0, danger_ = 0;
    double nextLook_ = 0;
    bool told_ = false;
};

SC_FEATURE(WildlifeHush);

}  // namespace
}  // namespace sc
