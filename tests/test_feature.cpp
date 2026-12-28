// feature.h: what SC_FEATURE makes is there until the process is gone.
//
// Unity ends with ExitProcess, which stops every thread but one before the
// destructors of a DLL run. A feature with a std::future would then wait for a
// thread that is no more, and one that lets go of an object of the game would
// call into a runtime that has shut down.
#include "feature.h"

#include "child_process.h"
#include "test_framework.h"

using namespace sc_test;

namespace {

struct Last {
    ~Last() {
        if (IsSelectedChildTest("Child_FeatureOutlivesTheProcess")) TerminateProcess(GetCurrentProcess(), 77);
    }
};
SC_FEATURE(Last);

}  // namespace

TEST(Child_FeatureOutlivesTheProcess) {}
TEST(Feature_IsNeverDestroyed) { CHECK_EQ(RunChildTest("Child_FeatureOutlivesTheProcess"), 0); }
