// What a holder holds, seen from a few metres: "Stick 14 of 40" under the
// crosshair.
//
// The game shows the number only to somebody who stands so close that they could
// put something in, so one walks from rack to rack to find the one with room.
// The number is the game's own, from the same place it reads it from, and close
// up its own display takes over.
//
// An open rack is four posts and much air, and nothing else as long as it is
// empty. What one looks at then is the box around it in which the game lets the
// player use it: a trigger on the layer of the things to pick up.
#include <algorithm>
#include <cstdio>
#include <vector>

#include "build_items.h"
#include "build_text.h"
#include "feature.h"
#include "settings.h"
#include "ui_kit.h"

namespace sc {
namespace {

SC_BINDINGS("storage_look");
SC_CLASS(Holder, "Sons.Inventory", "InWorldLayoutItemGroup");
SC_FIELD(OffersKeys, Holder, "System.Boolean _uiIsActive", bool);
SC_CLASS(ScrewStructure, "Sons.Crafting.Structures", "IScrewStructure");

constexpr float kFade = 0.18f;     // s
constexpr float kAsk = 0.12f;      // s between two looks
constexpr float kCount = 0.4f;     // s between two counts of the same holder
constexpr float kSlips = 0.4f;     // s the eye may be off it
constexpr size_t kMostNamed = 3;   // kinds of things in one line
constexpr size_t kMostPlaces = 60; // of one piece of furniture

class StorageLook final : public Feature {
public:
    StorageLook()
        : Feature({.id = "storage_look",
                   .section = "building",
                   .kind = Kind::kLocal,
                   .mode = Mode::kOn,
                   .title = {"See how full a holder is", "Видно, сколько в хранилище"},
                   .help = {"Look at a rack, a shelf or another holder from a few metres, and a few words under the "
                            "crosshair say what is in it and how much fits",
                            "Посмотрите на стойку, полку или другое хранилище с нескольких метров, и пара слов под "
                            "прицелом скажет, что там лежит и сколько влезет"},
                   .bindings = &sc_bindings,
                   .needs = {ui::Ready, build::TextReady, build::ItemsReady}}) {}

    Option<int> range{this, "range_m", 7, 3, 12, {"From how far, metres", "С какого расстояния, метров"}};

    void Tick(const Frame& frame) override {
        const bool may = !frame.inInventory && !frame.paused && !frame.constructing && !frame.unseen;
        if (!may) {
            Forget();
        } else if (frame.now >= look_) {
            look_ = frame.now + kAsk;
            Look(frame);
        }
        if (!places_.empty() && frame.now >= count_) {
            count_ = frame.now + kCount;
            ui::FollowGameLanguage(frame.now);
            const std::string now = Words();
            has_ = !now.empty();
            if (has_) text_ = now;
        }
        const bool show = may && !places_.empty() && has_;
        alpha_ = Clamp01(alpha_ + (show ? frame.dt : -frame.dt) / kFade);
        label_.Show(text_, alpha_ * 0.92f, frame.now);
        if (show && !said_) {
            said_ = true;
            LOGI("storage_look: the first holder has %zu places", places_.size());
        }
    }

    void Reset() override {
        label_.Destroy();
        Forget();
        text_.clear();
        alpha_ = 0;
        look_ = 0;
        bare_ = 0;
        said_ = false;
    }

private:
    void Forget() {
        thing_.Reset();
        places_.clear();
        has_ = false;
        count_ = seen_ = 0;
    }

    void Look(const Frame& frame) {
        if (!mask_) {
            mask_ = unity::LayerMaskOf({"Default", "Prop", "BasicCollider", "Terrain"});
            reach_ = unity::LayerMaskOf({"PickUp"});
        }
        RaycastHit hit{};
        float limit = static_cast<float>(range);
        Obj* thing = nullptr;
        if (unity::Raycast(frame.cameraPos, frame.cameraForward, limit, mask_, &hit)) {
            limit = hit.distance;
            thing = FurnitureOf(hit);
        }
        if ((!thing || unity::InstanceId(thing) == bare_) &&
            unity::Raycast(frame.cameraPos, frame.cameraForward, limit, reach_, &hit, true))
            if (Obj* around = FurnitureOf(hit)) thing = around;
        if (!thing) {
            if (seen_ > 0 && frame.now - seen_ > kSlips) Forget();
            return;
        }
        seen_ = frame.now;
        if (thing == thing_.Get()) return;
        Forget();
        seen_ = frame.now;
        thing_.Set(thing);
        for (Obj* place : unity::GetComponentsInChildren(thing, Holder)) {
            if (places_.size() >= kMostPlaces) break;
            places_.emplace_back().Set(place);
        }
        if (places_.empty()) bare_ = unity::InstanceId(thing);
    }
    static Obj* FurnitureOf(const RaycastHit& hit) {
        Obj* collider = unity::HitCollider(hit);
        return collider ? unity::GetComponentInParent(collider, ScrewStructure) : nullptr;
    }

    std::string Words() const {
        std::vector<build::Holding> found;
        size_t kinds = 0;
        for (const ManagedRef& ref : places_) {
            Obj* place = unity::OrNull(ref.Get());
            build::Holding now;
            if (!place || !unity::IsActive(place)) continue;
            if (OffersKeys.Get(place)) return {};  // the game says it itself
            if (!build::Read(place, &now) || now.most <= 0) continue;
            const bool seen = std::any_of(found.begin(), found.end(), [&](const build::Holding& h) {
                return h.item == now.item && h.store == now.store;
            });
            if (seen) continue;
            ++kinds;
            found.push_back(now);
        }
        // A shelf has a place for every kind there is; the empty ones are no news.
        if (kinds > 1) std::erase_if(found, [](const build::Holding& h) { return h.count <= 0; });
        // The same thing on several boards of a shelf is one line.
        std::vector<build::Holding> sums;
        for (const build::Holding& h : found) {
            const auto at = std::find_if(sums.begin(), sums.end(), [&](const auto& s) { return s.item == h.item; });
            if (at == sums.end()) {
                sums.push_back(h);
            } else {
                at->count += h.count;
                at->most += h.most;
            }
        }
        std::stable_sort(sums.begin(), sums.end(), [](const auto& a, const auto& b) { return a.count > b.count; });
        std::string line;
        for (size_t i = 0; i < sums.size() && i < kMostNamed; ++i) {
            const std::string name = build::ItemName(sums[i].item);
            if (name.empty()) continue;
            char part[160];
            static constexpr Text kOf{"%s %d of %d", "%s %d из %d"};
            std::snprintf(part, sizeof(part), settings::Say(kOf), name.c_str(), sums[i].count, sums[i].most);
            line += (line.empty() ? "" : "   ") + std::string(part);
        }
        if (sums.size() > kMostNamed) line += "   ...";
        return line;
    }

    build::CrosshairText label_;
    ManagedRef thing_;
    std::vector<ManagedRef> places_;
    std::string text_;
    int32_t mask_ = 0, reach_ = 0;
    int32_t bare_ = 0;  // the last piece of furniture that holds nothing
    float alpha_ = 0;
    double look_ = 0, count_ = 0, seen_ = 0;
    bool has_ = false, said_ = false;
};
SC_FEATURE(StorageLook);

}  // namespace
}  // namespace sc
