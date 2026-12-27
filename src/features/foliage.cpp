// Fewer plants than the game's lowest settings draw, for weak graphics cards.
//
// The game decides from a table of distances (LodManager._lodSettings) how far
// a tree, a bush or a plant is drawn as a model; beyond it a tree is a flat
// picture and a bush is not drawn. The feature lowers the numbers of that table
// and asks the grass renderer, with the game's own function, for a shorter and
// thinner carpet. The tree in front of the player, rocks, buildings and items
// keep the game's distances.
//
// sotf-dlssg has test builds with the same row; when one is set to something
// else than "game" there, this feature leaves the plants to it.
#include "feature.h"

#include "speed_plants.h"
#include "speed_rules.h"

namespace sc {
namespace {

SC_BINDINGS("foliage");
SC_CLASS(GrassManager, "AdvancedTerrainGrass", "GrassManager");
SC_METHOD(Grass, GrassManager, "static AdvancedTerrainGrass.GrassManager GetInstance()", Obj*());
SC_METHOD(RefreshGrass, GrassManager,
          "System.Void RefreshGrassRenderingSettings(System.Single, System.Single, System.Single, System.Single, "
          "System.Single, System.Single, System.Single, System.Single, System.Single, System.Single, System.Single, "
          "System.Single, System.Boolean)",
          void(Obj*, float, float, float, float, float, float, float, float, float, float, float, float, bool));
SC_FIELD(DrawGrass, GrassManager, "System.Boolean DoRenderGrass", bool);
// What the grass renderer works with now, in the order of RefreshGrass.
SC_FIELD(Density, GrassManager, "System.Single CurrentDetailDensity", float);
SC_FIELD(CullDistance, GrassManager, "System.Single CurrentCullDistance", float);
SC_FIELD(FadeLength, GrassManager, "System.Single CurrentFadeLength", float);
SC_FIELD(CacheDistance, GrassManager, "System.Single CurrentCacheDistance", float);
SC_FIELD(SmallStart, GrassManager, "System.Single CurrentSmallDetailFadeStart", float);
SC_FIELD(SmallLength, GrassManager, "System.Single CurrentSmallDetailFadeLength", float);
SC_FIELD(DetailStart, GrassManager, "System.Single CurrentDetailFadeStart", float);
SC_FIELD(DetailLength, GrassManager, "System.Single CurrentDetailFadeLength", float);
SC_FIELD(ShadowStart, GrassManager, "System.Single CurrentShadowStart", float);
SC_FIELD(ShadowLength, GrassManager, "System.Single CurrentShadowFadeLength", float);
SC_FIELD(FoliageStart, GrassManager, "System.Single CurrentShadowStartFoliage", float);
SC_FIELD(FoliageLength, GrassManager, "System.Single CurrentShadowFadeLengthFoliage", float);

using speed::GrassValues;
using speed::PlantLevel;

GrassValues ReadGrass(Obj* grass) {
    return {Density.Get(grass),     CullDistance.Get(grass), FadeLength.Get(grass),   CacheDistance.Get(grass),
            SmallStart.Get(grass),  SmallLength.Get(grass),  DetailStart.Get(grass),  DetailLength.Get(grass),
            ShadowStart.Get(grass), ShadowLength.Get(grass), FoliageStart.Get(grass), FoliageLength.Get(grass)};
}

void WriteGrass(Obj* grass, const GrassValues& v) {
    // The last argument asks for simpler blades; every profile of the game says no.
    RefreshGrass(grass, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], false);
}

bool Same(const GrassValues& a, const GrassValues& b) {
    for (size_t i = 0; i < a.size(); ++i)
        if (!SameValue(a[i], b[i])) return false;
    return true;
}

class Foliage final : public Feature {
public:
    Foliage()
        : Feature({.id = "foliage",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .upTo = Tier::kLow,
                   .title = {"Fewer plants", "Меньше растений"},
                   .help = {"Trees become flat pictures closer to you, bushes and grass reach less far",
                            "Деревья ближе становятся плоскими картинками, кусты и трава видны не так далеко"},
                   .interval = 0.5f,
                   .bindings = &sc_bindings,
                   .needs = {speed::PlantsReady}}) {}

    Choice level{this, "level", 1, {"less", "low", "minimum"}, {"How many are left", "Сколько остаётся"}};

    void Tick(const Frame& frame) override {
        const PlantLevel wanted = other_.Thinned(frame.now) ? PlantLevel::kGame : static_cast<PlantLevel>(level + 1);
        // Nothing was ever changed: nothing to look after.
        if (wanted == PlantLevel::kGame) {
            if (applied_ != PlantLevel::kGame) Restore();
            return;
        }
        const int kinds = table_.Apply(
            [&](int32_t type, int step, float game) { return speed::PlantRange(type, step, game, wanted); });
        const bool grass = ApplyGrass(wanted);
        if (wanted != applied_ && (kinds > 0 || grass)) {
            applied_ = wanted;
            LOGI("foliage: level %s, %d kinds of plants reach less far, grass %.0f m instead of %.0f m",
                 speed::PlantLevelName(wanted), kinds, static_cast<double>(hidden_ ? 0 : grassWritten_[1]),
                 static_cast<double>(grassBase_[1]));
        }
    }

    void Reset() override {
        Restore();
        other_.Reset();
    }

private:
    bool ApplyGrass(PlantLevel wanted) {
        Obj* grass = unity::OrNull(Grass());
        if (!grass) return false;
        const int32_t id = unity::InstanceId(grass);
        if (id != grassId_) {
            grassId_ = id;
            grassKnown_ = hidden_ = false;
        }
        const GrassValues now = ReadGrass(grass);
        if (!(now[1] > 0)) return false;  // the game sets it up later
        if (!grassKnown_ || !Same(now, grassWritten_)) grassBase_ = now;
        grassKnown_ = true;
        const bool hide = wanted == PlantLevel::kMinimum;
        // Grass that is not drawn costs nothing at any length: left as it is.
        const GrassValues want = hide ? now : speed::ThinGrass(grassBase_, wanted);
        if (!Same(want, now)) WriteGrass(grass, want);
        grassWritten_ = ReadGrass(grass);
        if (hide && DrawGrass.Get(grass)) {
            DrawGrass.Set(grass, false);
            hidden_ = true;
        } else if (!hide && hidden_) {
            DrawGrass.Set(grass, true);
            hidden_ = false;
        }
        return true;
    }

    void Restore() {
        table_.Restore();
        Obj* grass = grassKnown_ ? unity::OrNull(Grass()) : nullptr;
        if (grass && unity::InstanceId(grass) == grassId_) {
            if (Same(ReadGrass(grass), grassWritten_) && !Same(grassBase_, grassWritten_)) WriteGrass(grass, grassBase_);
            if (hidden_) DrawGrass.Set(grass, true);
        }
        grassKnown_ = hidden_ = false;
        grassId_ = 0;
        applied_ = PlantLevel::kGame;
    }

    speed::PlantTable table_;
    speed::OtherModsPlants other_{"foliage"};
    GrassValues grassBase_{}, grassWritten_{};
    int32_t grassId_ = 0;
    bool grassKnown_ = false, hidden_ = false;
    PlantLevel applied_ = PlantLevel::kGame;
};
SC_FEATURE(Foliage);

}  // namespace
}  // namespace sc
