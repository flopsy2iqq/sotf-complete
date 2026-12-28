// The fires of the villages can be seen from afar.
//
// Every village has a fire that its people light. The game switches the flames
// and their light off 50 m away from the player, and the smoke at 700 m, so the
// night has no lights in it. This feature leaves the flames of a burning fire
// on, and its smoke, over a longer distance. Whether a fire burns is the game's
// business: a village without people has none, and guests know it from the host
// as they always did.
//
// From a hill the flames are smaller than a pixel. So by night a glow stands over
// a burning fire, which never gets smaller than a few pixels: that is how a real
// fire looks from afar.
//
// Only what this player sees changes; every computer decides this for itself.
#include <algorithm>
#include <vector>

#include "feature.h"
#include "life_fx.h"

namespace sc {
namespace {

SC_BINDINGS("distant_camps");
// Every zone of the world registers itself there, and a village is one.
SC_CLASS(Simulation, "Sons.Ai.Vail", "VailWorldSimulation");
SC_FIELD(SimulationInstance, Simulation, "static Sons.Ai.Vail.VailWorldSimulation _instance", Obj*);
SC_FIELD(Zones, Simulation, "System.Collections.Generic.List<Sons.Ai.Vail.VailZoneBase> _vailZoneBases", Obj*);
SC_CLASS(Village, "Sons.Characters", "CannibalVillage");
SC_FIELD(FireOf, Village, "Sons.Ai.Vail.StimuliTypes.CampFireStimuli _campFireStimuli", Obj*);
SC_FIELD(ObjectsOf, Village, "System.Collections.Generic.List<Sons.Characters.VillageObject> _villageObjects", Obj*);
SC_FIELD(SmokeShown, Village, "System.Boolean _lastSmokeVisible", bool);
SC_CLASS(CampFire, "Sons.Ai.Vail.StimuliTypes", "CampFireStimuli");
SC_FIELD(Lit, CampFire, "System.Boolean _lit", bool);
// Next to the fire: what switches its flames off, and what it switches.
SC_CLASS(DistanceSwitch, "Sons.Utils", "DistanceActivationBase");
SC_FIELD(FlamesShown, DistanceSwitch, "System.Boolean _isActive", bool);
SC_CLASS(FlameSwitch, "Sons.Gameplay", "ActiveWorldLocationDistanceDisabler");
SC_FIELD(FlamesOf, FlameSwitch, "System.Collections.Generic.List<UnityEngine.GameObject> _targetGameObjects", Obj*);
SC_CLASS(VillageObject, "Sons.Characters", "VillageObject");
SC_FIELD(StimuliOf, VillageObject, "Sons.Ai.Vail.MonoBehaviourStimuli _stimuli", Obj*);
SC_FIELD(SmokeOf, VillageObject, "UnityEngine.GameObject[] _smokeRenderGos", Obj*);
SC_CLASS(LodGroup, "UnityEngine", "LODGroup");
SC_METHOD(LodSize, LodGroup, "System.Single get_size()", float(Obj*));
SC_METHOD(SetLodSize, LodGroup, "System.Void set_size(System.Single)", void(Obj*, float));

SC_CLASS(Renderer, "UnityEngine", "Renderer");

// The camera of the game leaves out everything on the layer "Default" that is
// further away than 150 m, and nothing on "CullingNone".
constexpr int32_t kDefaultLayer = 0, kNeverTooFar = 13;

// The smoke disappears when it is smaller than a share of the screen, at some
// 600 m. While it is shown further away it counts as this much bigger.
constexpr float kSmokeSize = 4;

constexpr float kInterval = 0.5f;
constexpr float kGlowNear = 45, kGlowWhole = 110;  // metres; nearer than that the flames are enough
constexpr float kGlowFurther = 2;                  // times as far as the flames
const life::Recipe kGlow{.look = {.name = "sotf-complete village glow",
                                  .maxParticles = 120,
                                  .rate = 0,
                                  .fade = 0.5f,
                                  .fadeOut = 0.5f},
                         .glows = true,
                         .tint = {62, 22, 3, 1},
                         .soft = 1.5f,
                         .largest = 0.15f,
                         .landmark = true};

constexpr size_t kZonesPerTick = 64;
constexpr double kZonesEvery = 30;  // seconds between two looks at the zones

class DistantCamps final : public Feature {
public:
    DistantCamps()
        : Feature({.id = "distant_camps",
                   .section = "world",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"Village fires from afar", "Огни деревень видны издалека"},
                   .help = {"The fires of inhabited villages can be seen from a hill at night, and their smoke by day",
                            "Костры обитаемых деревень видны ночью с холма, а их дым — днём"},
                   .interval = kInterval,
                   .bindings = &sc_bindings,
                   .needs = {life::Ready}}) {}

    Option<float> flames{this, "flames_metres", 500, 50, 1000,
                         {"How far flames can be seen; 50 in the plain game", "Как далеко видно пламя; в обычной игре 50"}};
    Option<float> smoke{this, "smoke_metres", 1300, 700, 2500,
                        {"How far smoke can be seen; 700 in the plain game", "Как далеко виден дым; в обычной игре 700"}};

    void Tick(const Frame& frame) override {
        glow_.WarmUp(kGlow, frame);
        LookForVillages(frame.now);
        for (size_t i = 0; i < camps_.size();) {
            if (unity::Alive(camps_[i].village.Get()) && unity::Alive(camps_[i].fire.Get())) {
                Update(frame, camps_[i++]);
                continue;
            }
            camps_[i] = std::move(camps_.back());
            camps_.pop_back();
        }
    }

    void Reset() override {
        for (Camp& camp : camps_) {
            // What the game shows by itself right now stays.
            if (camp.flames.ours) ShowFlames(camp, false);
            if (Obj* village = camp.village.Get(); camp.smoke.ours && unity::Alive(village))
                ShowSmoke(camp, SmokeShown.Get(village), false);
        }
        camps_.clear();
        glow_.Destroy();
        nextZone_ = 0;
        zonesAt_ = 0;
        said_ = false;
    }

private:
    // Something the game shows near the player and this feature further away.
    struct Shown {
        bool ours = false;  // it is on because of us
    };
    struct Camp {
        ManagedRef village, fire, flameSwitch, smokeObject, smokeLod;
        int32_t id;
        Vec3 at;
        Shown flames, smoke;
        Borrowed<float> lodSize;
        std::vector<ManagedRef> moved;  // parts of the flames that are on another layer now
    };

    void LookForVillages(double now) {
        if (nextZone_ == 0 && now < zonesAt_) return;
        Obj* simulation = unity::OrNull(SimulationInstance.Get());
        const auto zones = unity::ListItems(simulation ? Zones.Get(simulation) : nullptr);
        for (size_t n = 0; n < kZonesPerTick && nextZone_ < zones.size(); ++n, ++nextZone_)
            if (Obj* zone = zones[nextZone_]; unity::Alive(zone) && Village.Is(zone)) Take(zone);
        if (nextZone_ < zones.size()) return;
        nextZone_ = 0;
        zonesAt_ = now + (camps_.empty() ? 2 : kZonesEvery);  // they register while the world comes up
    }

    void Take(Obj* village) {
        const int32_t id = unity::InstanceId(village);
        if (std::any_of(camps_.begin(), camps_.end(), [&](const Camp& c) { return c.id == id; })) return;
        Obj* fire = FireOf.Get(village);
        if (!unity::Alive(fire)) return;
        Camp camp{};
        camp.id = id;
        camp.at = unity::Position(unity::TransformOf(fire));
        camp.village.Set(village);
        camp.fire.Set(fire);
        camp.flameSwitch.Set(unity::GetComponent(fire, FlameSwitch));
        for (Obj* object : unity::ListItems(ObjectsOf.Get(village))) {
            if (!unity::Alive(object) || StimuliOf.Get(object) != fire) continue;
            for (Obj* smokeObject : unity::ArrayItems(SmokeOf.Get(object))) {
                if (!unity::Alive(smokeObject)) continue;
                camp.smokeObject.Set(smokeObject);
                camp.smokeLod.Set(unity::GetComponent(smokeObject, LodGroup));
            }
        }
        camps_.push_back(std::move(camp));
    }

    void Update(const Frame& frame, Camp& camp) {
        const float dx = camp.at.x - frame.cameraPos.x, dz = camp.at.z - frame.cameraPos.z;
        const float distance = std::sqrt(dx * dx + dz * dz);
        const bool lit = frame.inOutsideWorld && Lit.Get(camp.fire.Get());
        if (Obj* first = FirstFlame(camp))
            Step(camp.flames, FlamesShown.Get(camp.flameSwitch.Get()), lit && distance < Reach(flames, camp.flames), first,
                 [&](bool, bool on) { ShowFlames(camp, on); });
        if (Obj* object = camp.smokeObject.Get(); unity::Alive(object))
            Step(camp.smoke, SmokeShown.Get(camp.village.Get()), lit && distance < Reach(smoke, camp.smoke), object,
                 [&](bool game, bool on) { ShowSmoke(camp, game, on); });
        if (lit && frame.night) Glow(frame, camp, distance);
        if (!said_ && (camp.flames.ours || camp.smoke.ours)) {
            LOGI("%s: %zu village fires are known; one burns %.0f m away and is shown", Id(), camps_.size(), distance);
            said_ = true;
        }
    }

    // Each one lives for two ticks and is brightest in the middle of its life:
    // together they are a steady light that flickers a little.
    void Glow(const Frame& frame, const Camp& camp, float distance) {
        const float away = InverseLerp(kGlowNear, kGlowWhole, distance);
        const float reached = 1 - InverseLerp(0.8f, 1.0f, distance / (flames * kGlowFurther));
        const float strength = away * reached * dice_.In(0.7f, 1);
        if (strength <= 0 || !glow_.Make(kGlow, frame.now)) return;
        const float size = std::max(0.9f, distance * 0.006f) * dice_.In(0.85f, 1.15f);
        const Vec3 at = camp.at + Vec3{dice_.Around(0.2f), 1.1f, dice_.Around(0.2f)};
        for (const bool halo : {false, true})
            glow_.Put({.position = at,
                       .velocity = {0, 0.1f, 0},
                       .size = halo ? size * 6 : size,
                       .lifetime = 2 * kInterval,
                       .rotation = 0,
                       .color = {1, 1, 1, strength * (halo ? 0.012f : 0.9f)}});
    }

    // Goes a little further away than it came, so that nothing flickers at the edge.
    static float Reach(float metres, const Shown& shown) { return shown.ours ? metres * 1.05f : metres; }

    // The game switches only when its own answer changes, and may do that twice
    // between two ticks. So what is wanted is compared with what is there.
    template <class Call>
    static void Step(Shown& shown, bool game, bool wanted, Obj* object, Call&& call) {
        const bool on = wanted && !game;
        if (on == shown.ours && !(on && !unity::IsActive(object))) return;
        shown.ours = on;
        call(game, on);
    }

    static Obj* FirstFlame(const Camp& camp) {
        Obj* it = camp.flameSwitch.Get();
        if (!unity::Alive(it)) return nullptr;
        const auto objects = unity::ListItems(FlamesOf.Get(it));
        return objects.empty() ? nullptr : unity::OrNull(objects[0]);
    }

    static void ShowFlames(Camp& camp, bool on) {
        for (ManagedRef& part : camp.moved)
            if (Obj* object = part.Get(); unity::Alive(object) && unity::Layer(object) == kNeverTooFar)
                unity::SetLayer(object, kDefaultLayer);
        camp.moved.clear();
        Obj* it = camp.flameSwitch.Get();
        // Off only when the game does not want them either.
        if (!unity::Alive(it) || (!on && FlamesShown.Get(it))) return;
        for (Obj* object : unity::ListItems(FlamesOf.Get(it))) {
            if (!unity::Alive(object)) continue;
            unity::SetActive(object, on);
            if (!on) continue;
            for (Obj* renderer : unity::GetComponentsInChildren(object, Renderer, true)) {
                Obj* part = unity::GameObjectOf(renderer);
                if (unity::Layer(part) != kDefaultLayer) continue;
                unity::SetLayer(part, kNeverTooFar);
                camp.moved.emplace_back().Set(part);
            }
        }
    }

    static void ShowSmoke(Camp& camp, bool game, bool on) {
        if (Obj* lod = camp.smokeLod.Get(); unity::Alive(lod)) {
            const auto write = [&](float size) { SetLodSize(lod, size); };
            if (on)
                camp.lodSize.Update(LodSize(lod), [](float base) { return base * kSmokeSize; }, write);
            else
                camp.lodSize.Restore(LodSize(lod), write);
        }
        if (Obj* object = camp.smokeObject.Get(); unity::Alive(object) && (on || !game)) unity::SetActive(object, on);
    }

    size_t nextZone_ = 0;
    double zonesAt_ = 0;
    std::vector<Camp> camps_;
    life::Emitter glow_;
    life::Dice dice_;
    bool said_ = false;
};
SC_FEATURE(DistantCamps);

}  // namespace
}  // namespace sc
