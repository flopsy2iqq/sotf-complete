#pragma once
// Something kept for every playing instance of a few events of the game: an
// effect of its own, a borrowed volume. New instances are picked up on the tick
// after they appear, and what was kept for one that has ended is dropped.
#include <algorithm>
#include <span>
#include <vector>

#include "fmod.h"

namespace sc::sound {

// Every event of the banks with an object panner: they leave the mix before the
// buses, so an effect on a bus misses them and has to sit on the instance.
inline constexpr const char* kPastTheBus[] = {
    "event:/SotF Events/Ambient/Thunder/thunder_close",
    "event:/SotF Events/Ambient/Thunder/thunder_close_around",
    "event:/ambient/wind/wind_trees",
    "event:/ambient/wind/wind_trees_optimised",
    "event:/ambient/wind/wind_trees_small",
    "event:/ambient/wind/wind_trees_fir",
    "event:/ambient/wind/wind_trees_fir_optimised",
};

template <class State>
class Followers {
public:
    struct Item {
        fmod::Instance instance;
        State state{};
        bool here = true;
    };

    // visit(instance, state) for each playing instance; gone(instance, state)
    // for those that have ended. At most `most` are followed.
    template <class Visit, class Gone>
    void Step(std::span<const fmod::Event> events, size_t most, Visit&& visit, Gone&& gone) {
        for (Item& item : items_) item.here = false;
        fmod::Instance playing[32];
        for (const fmod::Event& event : events)
            for (const fmod::Instance& instance : event.Instances(playing)) {
                auto it = std::find_if(items_.begin(), items_.end(),
                                       [&](const Item& item) { return item.instance == instance; });
                if (it == items_.end()) {
                    if (items_.size() >= most) continue;
                    items_.push_back(Item{instance});
                    it = items_.end() - 1;
                }
                it->here = true;
                visit(it->instance, it->state);
            }
        for (size_t i = 0; i < items_.size();) {
            if (items_[i].here) {
                ++i;
                continue;
            }
            gone(items_[i].instance, items_[i].state);
            if (i + 1 < items_.size()) items_[i] = std::move(items_.back());
            items_.pop_back();
        }
    }
    template <class Gone>
    void Clear(Gone&& gone) {
        for (Item& item : items_) gone(item.instance, item.state);
        items_.clear();
    }
    size_t Count() const { return items_.size(); }

private:
    std::vector<Item> items_;
};

}  // namespace sc::sound
