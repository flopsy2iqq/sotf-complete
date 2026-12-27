// hitches.h: which frames count, and whom they are put down to.
#include "hitches.h"

#include "loading.h"
#include "speed_test.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

struct Play {
    FakeGame game;
    TempDir dir{L"hitches"};
    int32_t collections = 0;
    Play() {
        sc::hitches::ForgetForTest();
        sc::loading::ForgetForTest();
        sc::LogOpen(dir.Str() + L"\\log.txt", sc::LogLevel::Info);
        game.On("System.GC::CollectionCount", [this](Call& c) { c.Return(collections); });
        game.EnterWorld();
        game.frame.unseen = false;
    }
    ~Play() {
        sc::LogClose();
        sc::hitches::ForgetForTest();
        sc::loading::ForgetForTest();
    }
    void Frames(int count, double ms, double busyMs = 0) {
        for (int i = 0; i < count; ++i) {
            game.frame.now += ms / 1000;
            sc::loading::Update(game.frame);
            sc::hitches::Update(game.frame, busyMs);
        }
    }
    std::string Log() {
        sc::LogClose();
        return ReadAll(dir.Path() / L"log.txt");
    }
};

}  // namespace

TEST(Hitches_AreCountedByTheirCause) {
    Play p;
    p.Frames(200, 16);
    p.Frames(1, 80);       // the game
    p.Frames(10, 16, 14);  // the mod is slow, and nobody can feel it
    p.Frames(1, 50, 25);   // the mod
    p.collections = 1;
    p.Frames(1, 45);
    p.collections = 2;
    p.Frames(5, 16);
    p.Frames(1, 40);
    p.game.SetStatic("Sons.Loading.LoadScene", "IsLoading", true);  // a cave
    p.Frames(1, 120);
    p.game.SetStatic("Sons.Loading.LoadScene", "IsLoading", false);
    p.game.frame.paused = true;
    p.Frames(3, 500);
    p.game.frame.paused = false;
    p.Frames(1, 16);
    p.Frames(4000, 16);
    const std::string log = p.Log();
    CHECK(log.find("hitches: 5 of ") != log.npos);
    CHECK(log.find("(worst 120): 1 by the mod, 1 while the game loaded a place, 1 with a memory clean-up, 2 by") !=
          log.npos);
}

TEST(Hitches_ASlowComputerHasNoneAndSaysNothing) {
    Play p;
    p.Frames(3000, 45);
    p.game.frame.unseen = true;  // the black screen
    p.Frames(5, 900);
    p.game.frame.unseen = false;
    p.Frames(3000, 45);
    CHECK(p.Log().find("hitches") == std::string::npos);
}
