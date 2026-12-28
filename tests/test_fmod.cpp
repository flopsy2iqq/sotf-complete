// fmod.h on the game's real fmodstudio.dll and banks, mixed offline. Without
// the game these tests have nothing to run on and pass with a note.
#include "fmod.h"

#include <cmath>

#include "../tools/fmod_bench/bench.h"
#include "sound_bench.h"
#include "test_framework.h"

using namespace sc;

namespace {

constexpr const char* kRain = "event:/ambient/amb_streamed/rain";
constexpr const char* kThunder = "event:/SotF Events/Ambient/Thunder/thunder_distant";
constexpr const char* kSurface = "bus:/SFX/UnderwaterEffected/AMB/Surface";

bool Open(bench::Bench& b) {
    if (!bench::Bench::Available()) {
        std::printf("  the game is not installed: skipped\n");
        return false;
    }
    std::string error;
    const bool ok = b.Open(&error);
    if (!ok) std::printf("  %s\n", error.c_str());
    REQUIRE(ok);
    return true;
}

// Loudness of a bus while something plays, averaged over a second.
float Level(bench::Bench& b, const fmod::Bus& bus) {
    fmod::LevelDb(bus);
    float sum = 0;
    for (int i = 0; i < 10; ++i) {
        b.Seconds(0.1f);
        const float gain = DbToGain(fmod::LevelDb(bus));
        sum += gain * gain;
    }
    return GainToDb(std::sqrt(sum / 10));
}

}  // namespace

TEST(Fmod_WithoutASystemEverythingIsQuietlyNothing) {
    fmod::UseSystem(nullptr);
    CHECK(!fmod::Event{} && !fmod::Instance{}.Start() && !fmod::Bus{}.SetVolume(1));
    CHECK_EQ(fmod::Instance{}.Volume(), 0.0f);
    fmod::OwnEvent own;
    CHECK(!own.Start({}) && !own.IsPlaying());
    own.Stop();
    fmod::Filter filter;
    filter.SetBand(0, fmod::Band::kLowPass12, 900);
    CHECK(!filter.Update());
    filter.Remove();
}

TEST(Fmod_EventsAreFoundPlayedAndFreed) {
    bench::Bench b;
    if (!Open(b)) return;
    std::string error;
    CHECK(fmod::Ready(&error));
    const fmod::Event thunder = fmod::Find(kThunder);
    REQUIRE(thunder);
    CHECK(thunder.Path() == kThunder);
    CHECK(!thunder.IsSnapshot());
    CHECK(!fmod::Find("event:/no/such/event"));
    CHECK(fmod::LastError() == "event not found (74)");
    CHECK(fmod::AllEvents().size() > 500);

    fmod::OwnEvent own;
    REQUIRE(own.Start(thunder, {1, 2, 3}, 0.5f));
    CHECK_EQ(own.Get().Volume(), 0.5f);
    CHECK_EQ(own.Get().Position().z, 3.0f);
    CHECK(own.Get().Description() == thunder);
    b.Settle();
    b.Seconds(0.3f);
    CHECK(own.IsPlaying());
    fmod::Instance list[4];
    CHECK_EQ(thunder.InstanceCount(), 1);
    CHECK(thunder.Instances(list).size() == 1 && list[0] == own.Get());
    const fmod::Instance was = own.Get();
    own.Stop(false);
    b.Seconds(0.2f);
    CHECK(!was.Valid());
    CHECK_EQ(thunder.InstanceCount(), 0);
    CHECK(!was.SetVolume(1));  // a call on what has ended does no harm
}

TEST(Fmod_ALowPassOnABusMakesTheRainDullAndGoesAway) {
    bench::Bench b;
    if (!Open(b)) return;
    const fmod::Bus surface = fmod::FindBus(kSurface);
    REQUIRE(surface);
    fmod::OwnEvent rain;
    REQUIRE(rain.Start(fmod::Find(kRain)));
    b.Settle();
    b.Seconds(14);  // it fades in over some twelve seconds
    float open = Level(b, surface);
    // The recording comes from the disk in its own time, late on a busy computer.
    for (int i = 0; i < 40 && open <= -70; ++i) {
        Sleep(50);
        b.Seconds(1);
        open = Level(b, surface);
    }
    CHECK(open > -70);
    float dull = 0;
    {
        fmod::Filter filter;
        filter.SetBand(0, fmod::Band::kLowPass12, 300);
        filter.On(surface);
        b.Settle();
        CHECK(filter.Update());
        CHECK(filter.Update());
        b.Seconds(1);
        dull = Level(b, surface);
        std::printf("  rain %.1f dB, through a 300 Hz low-pass %.1f dB\n", open, dull);
        CHECK(dull < open - 6);  // the rain itself swells and fades by a few dB
        filter.SetBand(0, fmod::Band::kLowPass12, 20000);
        b.Seconds(1);
        CHECK(Level(b, surface) > dull + 6);
        filter.Remove();
        CHECK(!filter.Attached());
    }
    b.Seconds(1);
    CHECK(Level(b, surface) > dull + 6);
    rain.Stop(false);
}

TEST(Fmod_AnEffectOnAnEventReachesThunderAndOneOnItsBusDoesNot) {
    // Thunder has an object panner: its sound leaves the mix before the buses.
    sc_test::SoundWorld w;
    if (!w.Open()) return;
    const fmod::Event thunder = fmod::Find("event:/SotF Events/Ambient/Thunder/thunder_close");
    const auto play = [&](int where) {
        fmod::Filter filter;
        filter.SetBand(0, fmod::Band::kLowPass12, 300);
        fmod::OwnEvent own;
        REQUIRE(own.Start(thunder, {0, 700, 700}));
        w.Settle();
        if (where == 1) filter.On(fmod::FindBus(kSurface));
        if (where == 2) filter.On(own.Get());
        w.bench.Update(4);
        CHECK(filter.Update() == (where != 0));
        const sc_test::Levels heard = w.Listen(3);
        heard.Print(where == 0 ? "thunder" : where == 1 ? "300 Hz low-pass on the bus" : "300 Hz low-pass on the event");
        filter.Remove();
        own.Stop(false);
        w.Run(0.3f);
        return heard;
    };
    const sc_test::Levels plain = play(0), onBus = play(1), onEvent = play(2);
    CHECK(onBus.band[2] > plain.band[2] - 6);
    CHECK(onEvent.band[2] < plain.band[2] - 12);
}

TEST(Fmod_VolumesAndGlobalParametersKeepWhatTheyAreGiven) {
    bench::Bench b;
    if (!Open(b)) return;
    const fmod::Bus surface = fmod::FindBus(kSurface);
    CHECK_EQ(surface.Volume(), 1.0f);
    CHECK(surface.SetVolume(0.4f));
    CHECK_EQ(surface.Volume(), 0.4f);
    CHECK(fmod::SetGlobal("wind", 0.7f));
    CHECK_EQ(fmod::Global("wind"), 0.7f);
    CHECK(!fmod::SetGlobal("no such parameter", 1));
    CHECK(fmod::FindBus("bus:/"));
}

TEST(Fmod_SamplesOfTheModsOwnGoThroughABus) {
    sc_test::SoundWorld w;
    if (!w.Open()) return;
    std::vector<float> tone(9600);  // 0.2 s
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * std::sin(6.2831853f * 500 * static_cast<float>(i) / 48000);
    const fmod::Bus bus = fmod::FindBus("bus:/SFX");
    REQUIRE(bus);
    fmod::OwnSound sound;
    CHECK(!sound.Play(bus));  // there is none yet
    CHECK(!sound.Make({}));
    REQUIRE(sound.Make(tone));
    sound.Play(bus, 0);  // opens the way into the mix
    w.Run(0.1f);
    CHECK(sound.Play(bus));
    const sc_test::Levels whole = w.Peak(0.4f);
    CHECK(sound.Play(bus, 0.1f));
    const sc_test::Levels soft = w.Peak(0.4f);
    CHECK(bus.SetVolume(0.1f));
    w.Run(0.1f);
    CHECK(sound.Play(bus));
    const sc_test::Levels turnedDown = w.Peak(0.4f);
    bus.SetVolume(1);
    whole.Print("a tone of 0.5");
    CHECK(std::fabs(whole.all + 9) < 4);
    CHECK(std::fabs(whole.all - soft.all - 20) < 1);
    CHECK(std::fabs(whole.all - turnedDown.all - 20) < 1);
    w.Run(0.1f);
    CHECK(sound.Play(bus));
    sound.Release();  // while it plays
    CHECK(!sound);
    CHECK(w.Peak(0.3f).all < -90);
}

// Two features on one bus: FMOD itself refuses the second lock.
TEST(Fmod_TwoFiltersAndASoundShareABus) {
    sc_test::SoundWorld w;
    if (!w.Open()) return;
    std::vector<float> tone(48000 * 4);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * std::sin(6.2831853f * 6000 * static_cast<float>(i) / 48000);
    const fmod::Bus bus = fmod::FindBus("bus:/SFX");
    fmod::OwnSound sound;
    REQUIRE(sound.Make(tone));
    sound.Play(bus, 0);
    w.Run(0.1f);
    REQUIRE(sound.Play(bus));
    fmod::Filter first, second;
    for (fmod::Filter* f : {&first, &second}) {
        f->SetBand(0, fmod::Band::kLowPass24, 3000);
        f->On(bus);
    }
    const auto level = [&] {
        for (int i = 0; i < 4; ++i) {
            first.Update();
            second.Update();
            w.Run(0.05f);
        }
        return w.Peak(0.2f).all;
    };
    const float both = level();
    CHECK(first.Attached() && second.Attached());
    first.Remove();
    const float one = level();
    second.Remove();
    const float none = level();
    std::printf("  %.1f dB through two, %.1f through one, %.1f through none\n", both, one, none);
    CHECK(both < one - 20);
    CHECK(one < none - 20);
    CHECK(none > -14);
    sound.Release();
}

TEST(Bench_RendersOnlyBelowDotWork) {
    if (!bench::Bench::Available()) return;
    bench::Bench b;
    std::string error;
    CHECK(!b.Open(&error, L"C:\\out.wav"));
    CHECK(error.find(".work") != error.npos);
}
