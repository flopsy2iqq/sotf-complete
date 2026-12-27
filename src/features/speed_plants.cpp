#include "speed_plants.h"

#include <windows.h>

#include <algorithm>

#include "bind.h"
#include "compat.h"
#include "ini.h"
#include "log.h"
#include "speed_rules.h"
#include "unity.h"

namespace sc::speed {
namespace {

SC_BINDINGS("speed: plants");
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

// Which of these is in use: 0 the base, 1 High to 4 Ultra Low; the base also
// for a step without values of its own for them.
SC_FIELD(QualityIndex, LodManager, "static System.Int32 _currentDrawDistanceQualitySettingIndex", int32_t);
SC_FIELD(OwnValues, Definition, "System.Boolean _overrideQuality", bool);
// Metres, below zero: how far before the end of its last step a plant begins
// to dissolve. The game writes it into the shaders on every frame.
SC_FIELD(FadeFrom, LodSettings, "System.Single _stippleNearOffset", float);

SC_ENUM(kTypeTrees, "Sons.Lodding.LodSettingsTypeEnum.Trees", 0);
SC_ENUM(kTypeBush, "Sons.Lodding.LodSettingsTypeEnum.Bush", 1);
SC_ENUM(kTypeSmallTree, "Sons.Lodding.LodSettingsTypeEnum.SmallTree", 2);
SC_ENUM(kTypePlant, "Sons.Lodding.LodSettingsTypeEnum.Plant", 4);
SC_ENUM(kTypeSmallBush, "Sons.Lodding.LodSettingsTypeEnum.SmallBush", 8);
SC_ENUM(kTypeSmallRocks, "Sons.Lodding.LodSettingsTypeEnum.SmallRocks", 9);
static_assert(kTypeTrees == kTrees && kTypeBush == kBush && kTypeSmallTree == kSmallTree && kTypePlant == kPlant &&
              kTypeSmallBush == kSmallBush && kTypeSmallRocks == kSmallRocks);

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

}  // namespace

bool PlantsReady(std::string* error) { return sc_bindings.Resolve(error); }

template <class T>
T& PlantTable::Find(std::vector<T>& list, Obj* object) {
    for (T& known : list)
        if (known.object.Get() == object) return known;
    T& added = list.emplace_back();
    added.object.Set(object);
    return added;
}

int PlantTable::Apply(const Reach& reach, const Fade& fade) {
    Obj* manager = unity::OrNull(Manager.Get());
    if (!manager) return 0;
    int kinds = 0;
    for (Obj* settings : unity::ListItems(AllSettings.Get(manager))) {
        if (!unity::Alive(settings)) continue;
        const int32_t type = PlantType.Get(settings);
        if (!IsPlant(type) && type != kSmallRocks) continue;
        Obj* ranges = Ranges.Get(settings);
        Obj* const steps[] = {Lod00.Get(ranges), Lod01.Get(ranges), Lod02.Get(ranges)};
        bool changed = false;
        for (int i = 0; i < 3; ++i) {
            if (!steps[i]) continue;
            Step& step = Find(steps_, steps[i]);
            float* const values[] = {BaseEnd.In(steps[i]), HighEnd.In(steps[i]), MediumEnd.In(steps[i]),
                                     LowEnd.In(steps[i]), UltraLowEnd.In(steps[i])};
            for (size_t v = 0; v < step.ranges.size(); ++v) {
                step.ranges[v].Update(
                    *values[v], [&](float game) { return reach(type, i, game); }, [&](float to) { *values[v] = to; });
                changed |= !SameValue(step.ranges[v].Base(), *values[v]);
            }
            if (i < 2 || !fade) continue;
            const size_t used = OwnValues.Get(steps[i]) ? static_cast<size_t>(std::clamp(QualityIndex.Get(), 0, 4)) : 0;
            Find(edges_, settings).fade.Update(
                FadeFrom.Get(settings),
                [&](float game) { return fade(type, step.ranges[used].Base(), *values[used], game); },
                [&](float to) { FadeFrom.Set(settings, to); });
        }
        kinds += changed;
    }
    return kinds;
}

void PlantTable::Restore() {
    for (Step& step : steps_) {
        Obj* d = step.object.Get();
        if (!d) continue;
        float* const values[] = {BaseEnd.In(d), HighEnd.In(d), MediumEnd.In(d), LowEnd.In(d), UltraLowEnd.In(d)};
        for (size_t v = 0; v < step.ranges.size(); ++v)
            step.ranges[v].Restore(*values[v], [&](float value) { *values[v] = value; });
    }
    steps_.clear();
    for (Edge& edge : edges_)
        if (Obj* settings = unity::OrNull(edge.object.Get()))
            edge.fade.Restore(FadeFrom.Get(settings), [&](float value) { FadeFrom.Set(settings, value); });
    edges_.clear();
}

bool OtherModsPlants::Thinned(double now) {
    if (!compat::SotfDlssgLoaded() || now < askAt_) return other_;
    askAt_ = now + 30;
    const std::wstring path = OtherModsSettings();
    const uint64_t written = WrittenAt(path);
    if (written == written_) return other_;
    written_ = written;
    const bool other = written != 0 && ThinsPlants(path);
    if (other && !other_) LOGI("%s: sotf-dlssg thins the plants already, left to it", who_);
    return other_ = other;
}

void OtherModsPlants::Reset() {
    other_ = false;
    askAt_ = 0;
    written_ = 0;
}

}  // namespace sc::speed
