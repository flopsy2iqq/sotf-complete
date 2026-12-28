// stunned_ears: what is heard after a blast is dull and comes back; a pistol does
// it only in a closed room; nothing stays on the bus.
#include "../src/features/sound_space.h"
#include "sound_house.h"
#include "sound_valley.h"

using namespace sc;
using namespace sc_test;

namespace {

// Noise to listen to, because it is even; the bang itself is played silently.
struct Ears : Valley {
    fmod::OwnSound noise;
    bool Begin() {
        if (!Start("stunned_ears", {kBomb, kPistol})) return false;
        std::vector<float> samples(48000 * 60);
        uint32_t x = 1;
        for (float& v : samples) {
            x ^= x << 13, x ^= x >> 17, x ^= x << 5;
            v = 0.1f * (static_cast<float>(x >> 8) / 8388608.0f - 1);
        }
        const fmod::Bus bus = fmod::FindBus("bus:/SFX");
        REQUIRE(noise.Make(samples));
        noise.Play(bus, 0);  // opens the way into the mix
        Run(0.1f);
        REQUIRE(noise.Play(bus));
        Run(0.1f);
        return true;
    }
    ~Ears() { noise.Release(); }
    void Bang(const char* path, Vec3 at, float upgrade = 0) {
        const fmod::Instance i = fmod::Find(path).Create();
        REQUIRE(i);
        i.SetPosition(at);
        i.SetVolume(0);
        if (upgrade > 0) i.Set("upgrade", upgrade);
        i.Start();
        i.Release();
        game.Ticks(1, 0.001f);
        bench.Update(1);
    }
};

}  // namespace

TEST(StunnedEars_DullAfterABlastAndBackAgain) {
    Ears e;
    if (!e.Begin()) return;
    const Levels before = e.Listen(2);
    e.Bang(kBomb, {0, 0, 5});
    e.Run(0.25f);
    const Levels deaf = e.Listen(0.8f);
    e.Run(5);
    const Levels after = e.Listen(2);
    before.Print("noise");
    deaf.Print("after a blast 5 m away");
    after.Print("six seconds later");
    CHECK(deaf.High() < before.High() - 25);
    CHECK(deaf.all < before.all - 5);
    CHECK(deaf.all > before.all - 30);
    CHECK(std::fabs(after.High() - before.High()) < 1.5f);
    e.Bang(kBomb, {0, 0, 30});  // far enough
    e.Run(0.25f);
    CHECK(std::fabs(e.Listen(1).High() - before.High()) < 1.5f);
}

// The wind in the trees leaves the mix before the bus.
TEST(StunnedEars_TheWindInTheTreesToo) {
    Valley v;
    constexpr const char* kTrees = "event:/ambient/wind/wind_trees";
    if (!v.Start("stunned_ears", {kTrees, kBomb})) return;
    fmod::SetGlobal("wind", 0.9f);
    fmod::OwnEvent trees;
    REQUIRE(trees.Start(fmod::Find(kTrees), {6, 4, 6}));
    v.Settle();
    v.Run(6);
    const Levels before = v.Listen(2);
    v.Play(kBomb, {0, 0, 4}).SetVolume(0);
    v.Run(0.3f);
    const Levels deaf = v.Listen(0.6f);
    v.Run(7);
    const Levels after = v.Listen(2);
    before.Print("wind in the trees");
    deaf.Print("after a blast");
    after.Print("seven seconds later");
    CHECK(deaf.High() < before.High() - 20);
    CHECK(std::fabs(after.High() - before.High()) < 8);
}

TEST(StunnedEars_AShotOnlyInAClosedRoom) {
    Ears e;
    if (!e.Begin()) return;
    const Levels before = e.Listen(2);
    const auto shoot = [&](float upgrade = 0) {
        e.Bang(kPistol, {0, 0, 1}, upgrade);
        e.Run(0.1f);
        const Levels l = e.Listen(0.4f);
        e.Run(3);
        return l;
    };
    CHECK(std::fabs(shoot().High() - before.High()) < 1.5f);
    House house(e.game);
    e.game.frame.openness = 0;
    e.game.frame.room = Room::kSealed;
    e.Run(3);
    const Levels room = shoot();
    room.Print("after a shot in a cabin");
    CHECK(room.High() < before.High() - 7);
    CHECK(std::fabs(shoot(0.2f).High() - before.High()) < 1.5f);  // a silencer
    // Shot after shot it does not get worse and worse.
    for (int i = 0; i < 8; ++i) {
        e.Bang(kPistol, {0, 0, 1});
        e.Run(0.2f);
    }
    const Levels many = e.Listen(0.3f);
    many.Print("after eight shots");
    CHECK(many.all > before.all - 12);
}

TEST(StunnedEars_LeavesNothing) {
    Ears e;
    if (!e.Begin()) return;
    const Levels before = e.Listen(2);
    for (int i = 0; i < 10; ++i) {
        e.Switch("stunned_ears", true);
        e.Run(0.1f);
        e.Bang(kBomb, {0, 0, 4});
        e.Run(0.3f);
        CHECK(e.Runs("stunned_ears"));
        e.Switch("stunned_ears", false);
        e.Run(0.05f);
    }
    // The bombs themselves hiss for some seconds more, a little differently each time.
    e.Run(8);
    const Levels off = e.Listen(2);
    CHECK(std::fabs(off.High() - before.High()) < 1.5f);
    CHECK(std::fabs(off.all - before.all) < 1.5f);
}

TEST(StunnedEars_RingsOnlyWhenAsked) {
    Ears e;
    if (!e.Begin()) return;
    const fmod::Event ring = fmod::Find("event:/combat/bombs/concussed");
    REQUIRE(ring);
    e.Bang(kBomb, {0, 0, 5});
    e.Run(0.3f);
    CHECK_EQ(ring.InstanceCount(), 0);
    e.Run(6);
    for (OptionBase* o : Feature::Find("stunned_ears")->Options())
        if (std::string(o->Key()) == "ringing") CHECK(o->Set("0.6"));
    runner::SettingsChanged();
    e.Bang(kBomb, {0, 0, 5});
    e.Run(0.3f);
    CHECK_EQ(ring.InstanceCount(), 1);
    e.Switch("stunned_ears", false);
    e.Run(0.2f);
    CHECK_EQ(ring.InstanceCount(), 0);
}
