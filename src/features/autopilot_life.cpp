// The autopilot's command for the animals of the mod:
//
//   animal FEATURE [KIND]   lets one appear in front of the camera now, whatever the
//                           hour, the season and the weather, and logs how far away
//                           it is and how large on the screen
//
// Which kinds there are, the features say themselves (life_stage.h); without one it
// is the first. The feature has to be on, and the player in the open.
#include "autopilot_tools.h"
#include "life_stage.h"
#include "log.h"

namespace sc::autopilot {
namespace {

std::string Joined(const std::vector<const char*>& words) {
    std::string text;
    for (const char* word : words) text += (text.empty() ? "" : ", ") + std::string(word);
    return text;
}

bool Animal(const Args& a, const Frame&, const Step& s) {
    life::Stage* stage = life::Stage::Find(a[0]);
    if (!stage) {
        std::vector<const char*> known;
        for (const life::Stage* each : life::Stage::All()) known.push_back(each->Feature());
        Fail("animals have: " + Joined(known));
    }
    if (s.first && !stage->Ask(a.size() > 1 ? Lower(a[1]) : "")) Fail(a[0] + " has: " + Joined(stage->Kinds()));
    s.note = a[0] + " does not answer: it is off, or the player is not in the open";
    if (stage->Asked() >= 0) {
        // Nothing may turn up later, in the middle of something else.
        if (s.elapsed < s.limit - 0.5) return false;
        stage->Drop();
        Fail(s.note);
    }
    if (stage->Refused()) Fail(a[0] + ": " + stage->Answer());
    LOGI("autopilot:   %s: %s", a[0].c_str(), stage->Answer().c_str());
    return true;
}

}  // namespace

std::vector<MoreCommand> LifeCommands() { return {{"animal", 1, 2, 10, true, &Animal, "animal FEATURE [KIND]"}}; }

}  // namespace sc::autopilot
