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
#include "ini.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <vector>

#include "speed_rules.h"

namespace sc {
namespace {

SC_BINDINGS("foliage");
SC_CLASS(LodManager, "Sons.Lodding", "LodManager");
SC_FIELD(Manager, LodManager, "static Sons.Lodding.LodManager instance", Obj*);
SC_FIELD(AllSettings, LodManager, "System.Collections.Generic.List<Sons.Lodding.LodSettings> _lodSettings", Obj*);
SC_CLASS(LodSettings, "Sons.Lodding", "LodSettings");
SC_FIELD(PlantType, LodSettings, "Sons.Lodding.LodSettingsTypeEnum _settingsType", int32_t);
SC_FIELD(Ranges, LodSettings, "Sons.Lodding.LodRange _lodRanges", Obj*);
SC_CLASS(LodRange, "Sons.Lodding", "LodRange");
SC_FIELD(Lod00, LodRange, "Sons.Lodding.LodRangeDefinition _lod00", Obj*);
SC_FIELD(Lod01, LodRange, "Sons.Lodding.LodRangeDefinition _lod01", Obj*);
SC_FIELD(Lod02, LodRange, "Sons.Lodding.LodRangeDefinition _lod02", Obj*);
SC_CLASS(Definition, "Sons.Lodding", "LodRangeDefinition");
// The base distance, and one for each draw distance setting below Ultra.
SC_FIELD(BaseEnd, Definition, "System.Single _baseEndRange", float);
SC_FIELD(HighEnd, Definition, "System.Single _highQualityEndRange", float);
SC_FIELD(MediumEnd, Definition, "System.Single _mediumQualityEndRange", float);
SC_FIELD(LowEnd, Definition, "System.Single _lowQualityEndRange", float);
SC_FIELD(UltraLowEnd, Definition, "System.Single _ultraLowQualityEndRange", float);

SC_ENUM(kTrees, "Sons.Lodding.LodSettingsTypeEnum.Trees", 0);
SC_ENUM(kBush, "Sons.Lodding.LodSettingsTypeEnum.Bush", 1);
SC_ENUM(kSmallTree, "Sons.Lodding.LodSettingsTypeEnum.SmallTree", 2);
SC_ENUM(kPlant, "Sons.Lodding.LodSettingsTypeEnum.Plant", 4);
SC_ENUM(kSmallBush, "Sons.Lodding.LodSettingsTypeEnum.SmallBush", 8);
static_assert(kTrees == speed::kTrees && kBush == speed::kBush && kSmallTree == speed::kSmallTree &&
              kPlant == speed::kPlant && kSmallBush == speed::kSmallBush);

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

std::wstring OtherModsSettings() {
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    std::wstring dir(path, n);
    dir.resize(dir.find_last_of(L'\\') + 1);
    return dir + L"sotf-dlssg\\sotf-dlssg.ini";
}

// When the file was written last; 0 when there is none.
uint64_t WrittenAt(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
    return static_cast<uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32 | data.ftLastWriteTime.dwLowDateTime;
}

// The row of sotf-dlssg, when that build has one and it is in use.
bool ThinsPlants(const std::wstring& path) {
    const auto ini = IniFile::Load(path);
    const auto level = ini ? ini->Get("bridge", "foliage") : std::nullopt;
    return level && !level->empty() && _stricmp(level->c_str(), "game") != 0;
}

class Foliage final : public Feature {
public:
    Foliage()
        : Feature({.id = "foliage",
                   .section = "speed",
                   .kind = Kind::kLocal,
                   .title = {"Fewer plants", "Меньше растений"},
                   .help = {"Trees become flat pictures closer to you, bushes and grass reach less far. "
                            "Auto does this only when the quality is low; the other levels do it always",
                            "Деревья ближе становятся плоскими картинками, кусты и трава видны не так далеко. "
                            "Авто включает это только при низком качестве, остальные уровни действуют всегда"},
                   .interval = 0.5f,
                   .bindings = &sc_bindings}) {}

    Choice level{this, "level", 0, {"auto", "game", "less", "low", "minimum"}, {"Level", "Уровень"}};

    void Tick(const Frame& frame) override {
        PlantLevel wanted = speed::PlantLevelFor(level, frame.tier);
        if (wanted != PlantLevel::kGame && LeftToOther(frame.now)) wanted = PlantLevel::kGame;
        // Nothing was ever changed: nothing to look after.
        if (wanted == PlantLevel::kGame) {
            if (applied_ != PlantLevel::kGame) Restore();
            return;
        }
        const int kinds = ApplyRanges(wanted);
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
        askOtherAt_ = 0;
        otherWritten_ = 0;
        other_ = false;
    }

private:
    // Looks every half a minute whether the settings of sotf-dlssg have
    // changed. Reading them takes some 17 ms, so that happens only then.
    bool LeftToOther(double now) {
        if (!compat::SotfDlssgLoaded() || now < askOtherAt_) return other_;
        askOtherAt_ = now + 30;
        const std::wstring path = OtherModsSettings();
        const uint64_t written = WrittenAt(path);
        if (written == otherWritten_) return other_;
        otherWritten_ = written;
        const bool other = written != 0 && ThinsPlants(path);
        if (other && !other_) LOGI("foliage: sotf-dlssg thins the plants already, left to it");
        return other_ = other;
    }

    struct Step {
        ManagedRef object;  // a LodRangeDefinition: plain C#, it lives as long as this does
        std::array<Borrowed<float>, 5> ranges;
    };

    // How many kinds of plants are changed now.
    int ApplyRanges(PlantLevel wanted) {
        Obj* manager = unity::OrNull(Manager.Get());
        if (!manager) return 0;
        int kinds = 0;
        for (Obj* settings : unity::ListItems(AllSettings.Get(manager))) {
            if (!unity::Alive(settings)) continue;
            const int32_t type = PlantType.Get(settings);
            if (!speed::IsPlant(type)) continue;
            Obj* ranges = Ranges.Get(settings);
            Obj* const steps[] = {Lod00.Get(ranges), Lod01.Get(ranges), Lod02.Get(ranges)};
            for (int i = 0; i < 3; ++i) {
                if (!steps[i]) continue;
                Step& step = Find(steps[i]);
                float* const values[] = {BaseEnd.In(steps[i]), HighEnd.In(steps[i]), MediumEnd.In(steps[i]),
                                         LowEnd.In(steps[i]), UltraLowEnd.In(steps[i])};
                for (size_t v = 0; v < step.ranges.size(); ++v)
                    step.ranges[v].Update(
                        *values[v], [&](float game) { return speed::PlantRange(type, i, game, wanted); },
                        [&](float value) { *values[v] = value; });
            }
            ++kinds;
        }
        return kinds;
    }

    Step& Find(Obj* definition) {
        for (Step& step : steps_)
            if (step.object.Get() == definition) return step;
        Step& step = steps_.emplace_back();
        step.object.Set(definition);
        return step;
    }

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
        for (Step& step : steps_) {
            Obj* d = step.object.Get();
            if (!d) continue;
            float* const values[] = {BaseEnd.In(d), HighEnd.In(d), MediumEnd.In(d), LowEnd.In(d), UltraLowEnd.In(d)};
            for (size_t v = 0; v < step.ranges.size(); ++v)
                step.ranges[v].Restore(*values[v], [&](float value) { *values[v] = value; });
        }
        steps_.clear();
        Obj* grass = grassKnown_ ? unity::OrNull(Grass()) : nullptr;
        if (grass && unity::InstanceId(grass) == grassId_) {
            if (Same(ReadGrass(grass), grassWritten_) && !Same(grassBase_, grassWritten_)) WriteGrass(grass, grassBase_);
            if (hidden_) DrawGrass.Set(grass, true);
        }
        grassKnown_ = hidden_ = false;
        grassId_ = 0;
        applied_ = PlantLevel::kGame;
    }

    std::vector<Step> steps_;
    GrassValues grassBase_{}, grassWritten_{};
    int32_t grassId_ = 0;
    bool grassKnown_ = false, hidden_ = false;
    PlantLevel applied_ = PlantLevel::kGame;
    bool other_ = false;
    double askOtherAt_ = 0;
    uint64_t otherWritten_ = 0;
};
SC_FEATURE(Foliage);

}  // namespace
}  // namespace sc
