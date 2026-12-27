#pragma once
// Other mods. They are recognised by the file names in <game>\Mods; nothing of
// them is opened or called.
#include <string>
#include <vector>

namespace sc::compat {

// Names for FeatureInfo::yields. Compared with a file name without its
// extension, spaces, dots, dashes and underscores, in lower case: the file name
// has to contain it.
constexpr const char* kSoundPhysics = "soundphysics";
constexpr const char* kMoreThanLittleThings = "morethanlittle";
constexpr const char* kHideHud = "hidehud";
constexpr const char* kRealFog = "realfog";
constexpr const char* kRealWeather = "realweather";
constexpr const char* kRealisticSeasons = "realisticseasons";
constexpr const char* kFasterInventoryPanning = "inventorypanning";

// Looks at the folder; called once when the game is up.
void Detect(const std::wstring& gameDir);
bool Loaded(const char* name);
// Every mod file that was found, for the log: "SoundPhysicsSOTF.dll".
const std::vector<std::string>& Mods();
bool SotfDlssgLoaded();  // our own frame generation mod

// Tests.
std::string Normalize(const std::string& fileName);
void SetModsForTest(std::vector<std::string> files);
void SetSotfDlssgForTest(bool loaded);

}  // namespace sc::compat
