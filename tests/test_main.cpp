#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <string>

#include "child_process.h"
#include "test_framework.h"

namespace sc_test {

std::vector<TestCase>& Registry() {
    static std::vector<TestCase> tests;
    return tests;
}

int g_failures_in_test = 0;

}  // namespace sc_test

namespace {

// Runs one test body; C++ failures are handled here, SEH ones in RunGuarded.
void RunBody(void* ctx) {
    auto* tc = static_cast<sc_test::TestCase*>(ctx);
    try {
        tc->fn();
    } catch (const sc_test::RequireFailed&) {
        // Already counted by REQUIRE.
    } catch (const std::exception& e) {
        sc_test::Fail(__FILE__, __LINE__, std::string("unexpected exception: ") + e.what());
    } catch (...) {
        sc_test::Fail(__FILE__, __LINE__, "unexpected non-standard exception");
    }
}

// A crash (access violation and the like) in one test must not take down the
// whole run. __try cannot share a function with C++ objects that need unwinding.
DWORD RunGuarded(void (*body)(void*), void* ctx) {
    __try {
        body(ctx);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return GetExceptionCode();
    }
    return 0;
}

}  // namespace

// These work with the folder of the mod beside this program, one after another:
// part 0, which ctest runs when the others are through.
static bool NeedsTheFolder(const char* test) {
    return std::strncmp(test, "Host_", 5) == 0 || std::strncmp(test, "HidProxy_", 9) == 0;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const char* filter = argc > 1 ? argv[1] : nullptr;
    // "--part 2/8": every eighth test, from the second. ctest runs the parts side
    // by side; together they are all tests, each once.
    int part = 1, parts = 1;
    if (filter && std::strcmp(filter, "--part") == 0) {
        const char* of = argc > 2 ? std::strchr(argv[2], '/') : nullptr;
        part = of ? std::atoi(argv[2]) : -1;
        parts = of ? std::atoi(of + 1) : 0;
        if (part < 0 || part > parts || parts < 2) {
            std::printf("--part NUMBER/OF\n");
            return 100;
        }
        filter = nullptr;
    }
    int number = 0;

    int passed = 0;
    int failed = 0;
    int skipped = 0;
    for (auto& tc : sc_test::Registry()) {
        const bool mine = parts == 1 || (NeedsTheFolder(tc.name) ? part == 0 : number++ % parts == part - 1);
        if (!mine || (filter && !std::strstr(tc.name, filter))) {
            ++skipped;
            continue;
        }
        // Child_ tests run only in the fresh process RunChildTest starts for them.
        if (std::strncmp(tc.name, sc_test::kChildTestPrefix, sizeof(sc_test::kChildTestPrefix) - 1) == 0 &&
            !sc_test::IsSelectedChildTest(tc.name)) {
            ++skipped;
            continue;
        }
        sc_test::g_failures_in_test = 0;
        const ULONGLONG begun = GetTickCount64();
        const DWORD seh = RunGuarded(&RunBody, &tc);
        const ULONGLONG took = GetTickCount64() - begun;
        if (seh != 0) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "SEH exception 0x%08lX", static_cast<unsigned long>(seh));
            sc_test::Fail(__FILE__, __LINE__, buf);
        }
        if (sc_test::g_failures_in_test == 0) {
            ++passed;
            if (took >= 1000) std::printf("PASS %s (%.1f s)\n", tc.name, static_cast<double>(took) / 1000);
            else std::printf("PASS %s\n", tc.name);
        } else {
            ++failed;
            std::printf("FAIL %s\n", tc.name);
        }
    }
    std::printf("\n%d passed, %d failed, %d filtered out\n", passed, failed, skipped);
    // A child started for a test that does not exist (a renamed or misspelt
    // Child_ test) ran nothing; that must not count as a pass in the parent.
    if (sc_test::IsChildProcess() && passed + failed != 1) {
        std::printf("child process ran %d tests instead of exactly 1\n", passed + failed);
        return failed > 0 ? failed : 100;
    }
    return failed;
}
