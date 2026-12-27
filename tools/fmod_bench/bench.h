#pragma once
// The game's own sound engine and banks without the game, for developing and
// testing sound features: loads fmodstudio.dll and the banks from the game's
// folder (read only), mixes faster than real time, and lets core/fmod.h work on
// it. Whatever is heard there is the game's audio: never publish a rendered
// file, and never write one outside of .work.
//
//     sc::bench::Bench bench;
//     std::string error;
//     if (!bench.Available()) return;                 // the game is not installed
//     REQUIRE(bench.Open(&error));
//     const auto rain = sc::fmod::PlayOnce(sc::fmod::Find("event:/ambient/amb_streamed/rain"), {});
//     bench.Seconds(3);
//     float level = sc::fmod::LevelDb(bus);
#include <string>
#include <vector>

namespace sc::bench {

// $SC_GAME, or where the developer's copy is; "" when there is no game.
std::wstring GameDir();

class Bench {
public:
    Bench() = default;
    ~Bench();
    Bench(const Bench&) = delete;
    Bench& operator=(const Bench&) = delete;

    static bool Available() { return !GameDir().empty(); }
    // All banks loaded, nothing playing. wav: also write the mix to this file,
    // which must lie in a folder named .work.
    bool Open(std::string* error, const std::wstring& wav = {});
    void Update(int blocks = 1);  // 1024 samples each, 48000 per second
    void Seconds(float seconds);
    void Settle();                // waits until the sounds of started events are loaded
    std::vector<std::string> BusPaths() const;

private:
    void* studio_ = nullptr;
};

}  // namespace sc::bench
