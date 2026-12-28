// warm.h: code and names in memory before they are needed.
#include "warm.h"

#include <windows.h>

#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

TEST(Warm_BringsInAModuleAndReadsAFile) {
    const size_t whole = warm::BringIn(GetModuleHandleW(nullptr));
    CHECK(whole > 1 << 20);
    CHECK(warm::BringIn(GetModuleHandleW(L"ntdll.dll")) > 1 << 20);
    CHECK_EQ(warm::BringIn(nullptr), size_t{0});
    std::string none(4096, '\0');
    CHECK_EQ(warm::BringIn(none.data()), size_t{0});
    TempDir dir(L"warm");
    CHECK_EQ(warm::ReadThrough(dir.Write(L"a.dat", std::string(5000000, 'a')).wstring()), size_t{5000000});
    CHECK_EQ(warm::ReadThrough(dir.Str() + L"\\none"), size_t{0});
}
