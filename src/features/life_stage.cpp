#include "life_stage.h"

#include <cstdio>

namespace sc::life {
namespace {

// The features are made before main begins, in no order.
std::vector<Stage*>& Stages() {
    static std::vector<Stage*> all;
    return all;
}

}  // namespace

Stage::Stage(const char* feature, std::vector<const char*> kinds) : feature_(feature), kinds_(std::move(kinds)) {
    Stages().push_back(this);
}

const std::vector<Stage*>& Stage::All() { return Stages(); }

Stage* Stage::Find(const std::string& feature) {
    for (Stage* stage : Stages())
        if (feature == stage->feature_) return stage;
    return nullptr;
}

bool Stage::Ask(const std::string& kind) {
    answer_.clear();
    refused_ = false;
    asked_ = -1;
    for (size_t i = 0; i < kinds_.size(); ++i)
        if (asked_ < 0 && (kind.empty() || kind == kinds_[i])) asked_ = static_cast<int>(i);
    return asked_ >= 0;
}

void Stage::Shown(int count, const char* what, float distance, float span) {
    char text[160];
    if (span > 0) {
        std::snprintf(text, sizeof text, "%d %s, %.1f m away: %.0f cm wide, %.0f pixels on a screen of 1080 lines", count, what,
                      static_cast<double>(distance), static_cast<double>(span * 100),
                      static_cast<double>(PixelsWide(span, distance)));
    } else {
        std::snprintf(text, sizeof text, "%s, %.0f m away", what, static_cast<double>(distance));
    }
    answer_ = text;
    refused_ = false;
    asked_ = -1;
}

void Stage::Refuse(const char* why) {
    answer_ = why;
    refused_ = true;
    asked_ = -1;
}

Vec3 InView(Vec3 eye, Vec3 forward, float distance, float lift) {
    const Vec3 level{forward.x, 0, forward.z};
    const float along = Length(level);
    // Straight up or down there is no level way: any will do.
    const Vec3 way = along > 0.05f ? level * (1 / along) : Vec3{0, 0, 1};
    const float rise = along > 0.05f ? std::clamp(forward.y / along, lift, std::max(lift, 1.2f)) : std::max(lift, 0.0f);
    return eye + Normalized(way + Vec3{0, rise, 0}) * distance;
}

}  // namespace sc::life
