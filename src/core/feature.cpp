#include "feature.h"

#include <algorithm>
#include <cstring>

namespace sc {
namespace {

std::vector<Feature*>& List() {
    static auto* list = new std::vector<Feature*>();
    return *list;
}

int SectionRank(const char* section) {
    constexpr const char* kOrder[] = {"sound", "light", "particles", "world", "building", "interface", "speed", "cinema"};
    for (size_t i = 0; i < std::size(kOrder); ++i)
        if (std::strcmp(section, kOrder[i]) == 0) return static_cast<int>(i);
    return static_cast<int>(std::size(kOrder));
}

}  // namespace

Feature::Feature(FeatureInfo info) : OptionOwner(info.section, info.id), info_(std::move(info)) {
    auto& list = List();
    const auto before = [](const Feature* a, const Feature* b) {
        const int ra = SectionRank(a->info_.section), rb = SectionRank(b->info_.section);
        if (ra != rb) return ra < rb;
        const int s = std::strcmp(a->info_.section, b->info_.section);
        return s != 0 ? s < 0 : std::strcmp(a->info_.id, b->info_.id) < 0;
    };
    list.insert(std::upper_bound(list.begin(), list.end(), this, before), this);
}

const std::vector<Feature*>& Feature::All() { return List(); }

Feature* Feature::Find(std::string_view id) {
    for (Feature* f : List())
        if (id == f->Id()) return f;
    return nullptr;
}

}  // namespace sc
