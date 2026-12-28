// stopwatch.h: how long, and how much of it was waiting.
#include "stopwatch.h"

#include <windows.h>

#include "test_framework.h"

using namespace sc;
using namespace sc_test;

TEST(Stopwatch_KnowsWaitingFromWorking) {
    Stopwatch watch;
    Sleep(60);
    CHECK(watch.Ms() >= 55);
    CHECK(watch.WaitedMs() > 0.8 * watch.Ms());
    CHECK(watch.Text().find("of them waiting") != std::string::npos);
    watch.Restart();
    CHECK(watch.Ms() < 30);
}
