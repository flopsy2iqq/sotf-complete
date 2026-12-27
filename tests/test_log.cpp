// The logs of earlier starts: a crash must still be on record after the game
// was started again.
#include <fstream>
#include <sstream>
#include <string>

#include "log.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc;
using namespace sc_test;

namespace {

std::string Read(const std::wstring& path) {
    std::ifstream in(path.c_str());
    std::stringstream out;
    out << in.rdbuf();
    return out.str();
}
void Start(const std::wstring& path, int number, int count) {
    LogKeep(path, count);
    LogOpen(path, LogLevel::Info);
    LOGI("start %d", number);
    LogClose();
}

}  // namespace

TEST(Log_KeepsTheLastStarts) {
    TempDir dir{L"log"};
    const std::wstring base = dir.Str() + L"\\sotf-complete";
    Start(base + L".log", 1, 2);
    CHECK(Read(base + L".1.log").empty());  // nothing to keep yet
    for (int i = 2; i <= 5; ++i) Start(base + L".log", i, 2);
    CHECK(Read(base + L".log").find("start 5") != std::string::npos);
    CHECK(Read(base + L".1.log").find("start 4") != std::string::npos);
    CHECK(Read(base + L".2.log").find("start 3") != std::string::npos);
    CHECK(Read(base + L".3.log").empty());
    CHECK(Read(base + L".log").find("start 4") == std::string::npos);
}
