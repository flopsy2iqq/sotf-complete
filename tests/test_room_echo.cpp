// room_echo: a step on wood rings on for a moment in a room and not in a field.
#include "../src/features/sound_space.h"

#include "sound_bench.h"
#include "sound_house.h"

using namespace sc;
using namespace sc_test;

namespace {

struct Heard {
    Levels step, tail;  // the first tenth of a second, and 0.15 to 0.45 s
    float Echo() const { return tail.all - step.all; }
};

Heard Step(SoundWorld& w, const char* what) {
    static const char* const kStep = "event:/player/foots/foot_wood";
    // The first one loads the recording.
    for (int i = 0; i < 2; ++i) {
        fmod::PlayOnce(fmod::Find(kStep), {0, -1.6f, 0});
        w.Settle();
        w.Run(1.5f);
    }
    fmod::PlayOnce(fmod::Find(kStep), {0, -1.6f, 0});
    const auto start = w.Now();
    w.Run(1);
    const Heard h{w.Measure(start, start + 4800 * 2), w.Measure(start + 7200, start + 21600)};
    std::printf("  %-28s step %6.1f dB, afterwards %6.1f dB\n", what, h.step.all, h.tail.all);
    return h;
}

}  // namespace

TEST(RoomEcho_InARoomAndNotInAField) {
    SoundWorld w;
    if (!w.Open()) return;
    House house(w.game);
    w.game.Only("room_echo");
    w.Run(1);
    const Heard field = Step(w, "field");
    w.game.frame.openness = 0;
    w.game.frame.room = Room::kSealed;
    w.Run(4);
    const Heard room = Step(w, "cabin");
    // Every step is another recording: the echo is measured against its own step.
    CHECK(room.Echo() > field.Echo() + 20);
    CHECK(room.Echo() < -20 && room.Echo() > -40);  // a room, not a cathedral
    w.game.frame.inCave = true;  // the game has its own there
    w.Run(4);
    const Heard cave = Step(w, "cave");
    CHECK(cave.Echo() < room.Echo() - 8);
    w.game.frame.inCave = false;
    w.Run(4);
    for (int i = 0; i < 10; ++i) {
        settings::SetMode(*Feature::Find("room_echo"), Mode::kOff);
        runner::SettingsChanged();
        w.Run(0.2f);
        if (i < 9) w.game.Only("room_echo");
        w.Run(0.5f);
    }
    const Heard off = Step(w, "cabin, switched off");
    CHECK(off.Echo() < room.Echo() - 8);
}
