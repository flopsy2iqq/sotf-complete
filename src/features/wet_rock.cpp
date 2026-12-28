// The rock of the caves is wet and shines in the light of a lamp.
//
// The game's shader for rock, which the walls and floors of all caves use, can be
// wet. How wet is one global value, and the game takes it from the weather: a cave
// is dry as dust in dry weather and dripping wet only while it rains above it. Here
// it is never less than damp, summer or winter. The game does the same for its
// golden hall.
//
// The value is what TerrainEnvironmentWetness makes of the wetness of the weather,
// from `off` when it is dry to `on` in the rain. It writes it only while the weather
// changes. So `off` is raised for as long as the player is in a cave, which counts
// for whatever the game writes, and the value itself is written as well, for when
// the game writes nothing. The rain and the puddles have values of their own.
//
// Seen from inside, the world before the entrance would be wet too. So the shine
// comes and goes with the distance to it, and at the mouth itself there is none.
#include "cave_space.h"
#include "borrow.h"

namespace sc {
namespace {

SC_BINDINGS("wet_rock");
SC_CLASS(WeatherSystem, "TheForest.World", "WeatherSystem");
SC_FIELD(WeatherInstance, WeatherSystem, "static TheForest.World.WeatherSystem Instance", Obj*);
SC_FIELD(WetnessNow, WeatherSystem, "System.Single _wetnessCurrent", float);
SC_FIELD(Receivers, WeatherSystem,
         "System.Collections.Generic.List<Sons.Environment.IEnvironmentWetnessAndRainReceiver> _wetnessAndRainReceivers",
         Obj*);
SC_CLASS(TerrainWetness, "TheForest.World", "TerrainEnvironmentWetness");
SC_FIELD(DryValue, TerrainWetness, "System.Single _wetnessOff", float);
SC_FIELD(WetValue, TerrainWetness, "System.Single _wetnessOn", float);
SC_FIELD(StandingWater, TerrainWetness, "System.Single _staticWaterAmount", float);
SC_CLASS(Shader, "UnityEngine", "Shader");
SC_METHOD(SetGlobalVector, Shader, "static System.Void SetGlobalVectorImpl(System.Int32, UnityEngine.Vector4)",
          void(int32_t, Vec4));
SC_METHOD(GetGlobalVector, Shader, "static UnityEngine.Vector4 GetGlobalVectorImpl(System.Int32)", Vec4(int32_t));

constexpr float kDryUntil = 4, kWetFrom = 18;  // metres from the entrance
constexpr float kSeconds = 4;                  // from dry to wet, whatever happens
constexpr float kLeap = 25;

class WetRock final : public Feature {
public:
    WetRock()
        : Feature({.id = "wet_rock",
                   .section = "light",
                   .title = {"Wet rock in the caves", "Мокрый камень в пещерах"},
                   .help = {"The walls and floors of the caves are damp and shine in the light of your lamp, not only when "
                            "it rains above",
                            "Стены и пол пещер влажные и блестят в свете вашего фонаря, а не только когда наверху идёт "
                            "дождь"},
                   .interval = 0.05f,
                   .bindings = &sc_bindings,
                   .needs = {cave::AreaReady}}) {}

    Option<float> wetness{this, "wetness", 0.6f, 0.1f, 1, {"How wet the rock is", "Насколько мокрый камень"}, 0.05f};

    void Tick(const Frame& frame) override {
        const bool rock = cave::InRock(frame);
        const bool elsewhere = Distance(frame.playerPos, last_) > kLeap;
        last_ = frame.playerPos;
        if (!rock && shine_ <= 0) return Done();
        if (rock && frame.now >= measureAt_) {
            measureAt_ = frame.now + 0.25;
            deep_ = SmoothStep(InverseLerp(kDryUntil, kWetFrom, cave::ToMouth(frame.cameraPos, kWetFrom)));
        }
        const float wanted = rock ? wetness * deep_ : 0;
        // Whoever dies or is carried away wakes up elsewhere at once.
        shine_ = elsewhere ? wanted : MoveTowards(shine_, wanted, frame.dt / kSeconds);
        if (shine_ <= 0) return Done();
        Obj* terrain = Terrain(frame);
        if (!terrain) return;
        const float dry = DryValue.Get(terrain);
        dry_.Update(dry, [&](float base) { return std::max(base, shine_); }, [&](float v) { DryValue.Set(terrain, v); });
        wet_ = WetValue.Get(terrain);
        standing_ = StandingWater.Get(terrain);
        Write(DryValue.Get(terrain));
        if (!told_)
            LOGI("wet_rock: the rock of the cave becomes %.0f %% wet; the weather alone makes it %.0f %%", wetness * 100,
                 Weather() * 100);
        told_ = true;
    }

    void Reset() override {
        shine_ = 0;
        Done();
        terrain_.Reset();
        askAt_ = measureAt_ = -1e9;
        deep_ = 0;
        warned_ = false;
    }

private:
    static float Weather() {
        Obj* weather = WeatherInstance.Get();
        return unity::Alive(weather) ? Clamp01(WetnessNow.Get(weather)) : 0;
    }

    // As the game works it out.
    void Write(float dry) const {
        const float x = Lerp(dry, wet_, Weather());
        Vec4 v = GetGlobalVector(id_);
        if (SameValue(v.x, x)) return;
        v.x = x;
        v.y = std::max(x, standing_);
        SetGlobalVector(id_, v);
    }

    // The game's own value again, also when the world has gone: the menu has rock too.
    void Done() {
        if (!dry_.Held()) return;
        float dry = dry_.Base();
        if (Obj* terrain = terrain_.Get(); unity::Alive(terrain)) {
            dry_.Restore(DryValue.Get(terrain), [&](float v) { DryValue.Set(terrain, v); });
            dry = DryValue.Get(terrain);
        }
        dry_.Forget();
        Write(dry);
    }

    // It registers itself with the weather when the world begins.
    Obj* Terrain(const Frame& frame) {
        Obj* known = terrain_.Get();
        if (unity::Alive(known)) return known;
        if (frame.now < askAt_) return nullptr;
        askAt_ = frame.now + 5;
        Done();
        if (Obj* weather = unity::OrNull(WeatherInstance.Get()))
            for (Obj* receiver : unity::ListItems(Receivers.Get(weather)))
                if (receiver && Il2CppApi::Get().ClassOf(receiver) == TerrainWetness.Get() && unity::Alive(receiver)) {
                    terrain_.Set(receiver);
                    return receiver;
                }
        if (!warned_) LOGW("wet_rock: the game has nothing that sets the wetness of the rock");
        warned_ = true;
        return nullptr;
    }

    bool Resolve(std::string*) override {
        id_ = unity::PropertyId("_Global_WetnessParams");
        return true;
    }

    int32_t id_ = 0;
    ManagedRef terrain_;
    Borrowed<float> dry_;
    Vec3 last_{};
    float shine_ = 0, deep_ = 0, wet_ = 1, standing_ = 0;
    double askAt_ = -1e9, measureAt_ = -1e9;
    bool told_ = false, warned_ = false;
};
SC_FEATURE(WetRock);

}  // namespace
}  // namespace sc
