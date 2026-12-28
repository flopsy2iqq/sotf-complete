// long_tracks: how long a footprint lives, borrowed and given back.
#include "fake_game.h"
#include "feature.h"
#include "runner.h"
#include "settings.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

constexpr const char* kSpawner = "Sons.Gameplay.FootprintDecalSpawner";

struct Snow {
    FakeGame game;
    sc::Feature* feature = nullptr;
    std::vector<Obj*> spawners;
    explicit Snow(std::vector<float> lives) {
        for (const float life : lives) Add(life);
        game.EnterWorld();
        game.frame.unseen = true;
        feature = &game.Only("long_tracks");
        game.Ticks(60, 0.1f);
        game.frame.unseen = false;
        game.Ticks(30, 0.1f);
    }
    void Add(float life) {
        spawners.push_back(game.Component(game.NewGameObject("Feet", {kSpawner}), kSpawner));
        game.Field<float>(spawners.back(), "_prefabLifespan") = life;
    }
    float Life(size_t i) { return game.Field<float>(spawners[i], "_prefabLifespan"); }
};

}  // namespace

TEST(LongTracks_LongerButNotForEver) {
    Snow s({10, 100, 600, 0});
    CHECK_EQ(s.Life(0), 60.0f);
    CHECK_EQ(s.Life(1), 180.0f);
    CHECK_EQ(s.Life(2), 600.0f);  // already longer
    CHECK_EQ(s.Life(3), 0.0f);
    s.game.Ticks(50, 0.1f);
    CHECK_EQ(s.Life(0), 60.0f);  // not six times again
    s.feature->Reset();
    CHECK_EQ(s.Life(0), 10.0f);
    CHECK_EQ(s.Life(1), 100.0f);
    CHECK_EQ(s.Life(2), 600.0f);
}

TEST(LongTracks_WithoutFootprintsNothingHappens) {
    Snow s({});
    CHECK(sc::runner::StatusOf(*s.feature).state == sc::runner::State::kRunning);
}
