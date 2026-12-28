// read_ahead: the plan, listening to a program's reads (this one's), and the
// feature with files of its own.
#include <windows.h>

#include "../src/features/speed_read_ahead.h"

#include "loading.h"
#include "speed_test.h"
#include "temp_dir.h"
#include "test_framework.h"

using namespace sc_test;
using namespace sc::speed;

namespace {

constexpr uint64_t kMb = 1 << 20;

FileRead File(const wchar_t* path, uint64_t size) {
    FileRead f;
    f.path = path;
    f.size = size;
    f.written = 7;
    f.first.resize(static_cast<size_t>((size + kCell - 1) / kCell));
    return f;
}
void Touch(FileRead& f, uint64_t from, uint64_t to, uint32_t when) {
    for (uint64_t c = from / kCell; c <= (to - 1) / kCell; ++c) f.first[static_cast<size_t>(c)] = when;
}

template <class F>
bool Until(F&& done) {
    for (int i = 0; i < 1000 && !done(); ++i) Sleep(5);
    return done();
}

// Reads like the engine: a pointer that only moves forwards, or an offset.
void ReadLikeTheEngine(const std::filesystem::path& path, uint64_t offset, DWORD size, bool overlapped = false) {
    std::vector<char> to(size);
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    REQUIRE(f != INVALID_HANDLE_VALUE);
    DWORD n = 0;
    OVERLAPPED o{};
    o.Offset = static_cast<DWORD>(offset);
    LARGE_INTEGER at;
    at.QuadPart = static_cast<LONGLONG>(offset);
    if (!overlapped) SetFilePointerEx(f, at, nullptr, FILE_BEGIN);
    SetLastError(123);
    CHECK(ReadFile(f, to.data(), size, &n, overlapped ? &o : nullptr));
    CHECK_EQ(n, size);
    CHECK_EQ(GetLastError(), 123u);  // as if nobody listened
    if (!overlapped) {
        SetFilePointerEx(f, {}, &at, FILE_CURRENT);
        CHECK_EQ(static_cast<uint64_t>(at.QuadPart), offset + size);
    }
    CloseHandle(f);
}

}  // namespace

TEST(ReadAhead_ThePlanGoesForwardsInTheOrderOfNeed) {
    std::vector<FileRead> files = {File(L"C:\\a", 200 * kMb), File(L"C:\\b", 10 * kMb + 5)};
    Touch(files[0], 130 * kMb, 131 * kMb, 1);  // the third stretch of 64 MB comes first
    Touch(files[0], 128 * kMb, 129 * kMb, 9);
    Touch(files[1], 10 * kMb, 10 * kMb + 5, 6);
    Touch(files[0], 0, kMb, 50);
    Touch(files[0], kMb + 2 * kCell, 2 * kMb, 51);    // a short gap is read too
    Touch(files[0], 5 * kMb, 5 * kMb + 1, 52);        // a longer one is not
    const ReadPlan plan = MakePlan(files);
    const std::vector<Part> wanted = {{0, 128 * kMb, kMb}, {0, 130 * kMb, kMb}, {1, 10 * kMb, 5},
                                      {0, 0, 2 * kMb},     {0, 5 * kMb, kCell}};
    CHECK(plan.parts == wanted);
    CHECK_EQ(plan.Bytes(), 4 * kMb + 5 + kCell);
}

TEST(ReadAhead_ThePlanSurvivesAsText) {
    std::vector<FileRead> files = {File(L"H:\\Игры\\Sons Of The Forest\\level 1", 5000 * kMb)};
    Touch(files[0], 4999 * kMb, 5000 * kMb, 1);
    const ReadPlan plan = MakePlan(files);
    const auto back = ReadPlanText(PlanText(plan));
    REQUIRE(back.has_value());
    CHECK(back->parts == plan.parts);
    CHECK(back->files.size() == 1 && back->files[0].path == files[0].path && back->files[0].size == files[0].size &&
          back->files[0].written == 7);
    for (const char* bad : {"", "something else", "sotf-complete read_ahead 1\n0 0 5\n",
                            "sotf-complete read_ahead 1\nfile 10 1 C:\\a\n0 10 5\n",
                            "sotf-complete read_ahead 1\nfile 10 1 C:\\a\n0 x 5\n",
                            "sotf-complete read_ahead 1\nfile 10 1 C:\\a\n"})
        CHECK(!ReadPlanText(bad).has_value());
}

TEST(ReadAhead_ListensToWhatThisProgramReads) {
    TempDir dir(L"listen"), other(L"listen_other");
    const auto a = dir.Write(L"a.assets", std::string(3 * kMb, 'a'));
    const auto b = dir.Write(L"sub\\b.resS", std::string(2 * kMb, 'b'));
    const auto c = other.Write(L"c.assets", std::string(kMb, 'c'));
    std::string why;
    CHECK(!Listen(GetModuleHandleW(L"ntdll.dll"), dir.Str(), &why));  // it imports nothing
    CHECK(!why.empty());
    REQUIRE(Listen(GetModuleHandleW(nullptr), dir.Str(), &why));
    CHECK(Listening());
    CHECK(!Listen(GetModuleHandleW(nullptr), dir.Str(), &why));  // once is enough
    ReadLikeTheEngine(a, 2 * kMb, 1000);
    ReadLikeTheEngine(b, kMb + 10, 300 << 10, true);
    ReadLikeTheEngine(c, 0, 10);
    ReadLikeTheEngine(a, 10, 10);
    ReadLikeTheEngine(b, kMb, 512 << 10);
    std::string summary;
    const auto files = StopListening(&summary);
    // 1000 + 300 K + 10 + 512 K, and of b's fifth cell 256 K - 10 came twice.
    CHECK(summary.starts_with("4 reads of 0 MB, at least 0 MB of that again, 4 times from another place"));
    CHECK(summary.find("; .assets 0 MB, .resS 0 MB") != summary.npos);
    ReadLikeTheEngine(a, kMb, 10);  // nobody hears it
    CHECK(!Listening());
    REQUIRE(files.size() == 2);
    CHECK(files[0].path.ends_with(L"a.assets") && files[0].size == 3 * kMb && files[1].path.ends_with(L"b.resS"));
    std::vector<uint32_t> first(12);
    first[8] = 1;
    first[0] = 3;
    CHECK(files[0].first == first);
    CHECK(files[1].first == (std::vector<uint32_t>{0, 0, 0, 0, 2, 2, 0, 0}));
    CHECK(StopListening().empty());
    ReadPlan plan = MakePlan(files);
    CHECK(StillTrue(plan));
    dir.Write(L"a.assets", "updated");
    CHECK(!StillTrue(plan));
}

TEST(ReadAhead_ReadsThePlanAndStopsWhenAsked) {
    TempDir dir(L"reading");
    const auto a = dir.Write(L"a.assets", std::string(9 * kMb, 'a'));
    std::string why;
    REQUIRE(Listen(GetModuleHandleW(nullptr), dir.Str(), &why));
    ReadLikeTheEngine(a, 0, 9 * kMb);
    const ReadPlan plan = MakePlan(StopListening());
    const auto file = dir.Write(L"plan.txt", PlanText(plan));
    const auto job = StartReading(file.wstring(), 0, false);
    CHECK(Until([&] { return job->read == 9 * kMb; }));
    CHECK(job->all == 9 * kMb && job->moved == 9 * kMb && !job->noPlan && !job->done);
    job->stop = true;
    CHECK(Until([&] { return job->done.load(); }));
    // What there was no room for in the menu comes while the world loads, and
    // what the engine has not asked for by then is kept in memory.
    const auto noRoom = StartReading(file.wstring(), ~0ull, false);
    CHECK(Until([&] { return noRoom->all == 9 * kMb; }));
    Sleep(100);
    CHECK(noRoom->read == 0 && noRoom->moved == 0 && !noRoom->done);
    noRoom->hurry = true;
    CHECK(Until([&] { return noRoom->read == 9 * kMb; }));
    CHECK(Until([&] { return noRoom->moved >= 18 * kMb; }));
    ReadLikeTheEngine(a, 0, 9 * kMb);  // the engine is through
    ReadLikeTheEngine(a, 0, 4 * kMb);
    Sleep(2200);  // a round that had begun
    const uint64_t moved = noRoom->moved;
    Sleep(2200);
    CHECK_EQ(noRoom->moved, moved);
    noRoom->stop = true;
    CHECK(Until([&] { return noRoom->done.load(); }));
    std::filesystem::remove(a);
    const auto gone = StartReading(file.wstring(), 0, true);
    CHECK(Until([&] { return gone->done.load(); }));
    CHECK(gone->noPlan && gone->read == 0);
}

// ---- The feature

namespace {

struct Disk {
    TempDir dir{L"read_ahead"};
    std::filesystem::path a = dir.Write(L"game\\a.assets", std::string(4 * kMb, 'a'));
    std::filesystem::path plan = dir.Path() / L"logs" / L"read-ahead.txt";
    Surroundings around;
    FakeGame game;
    sc::Feature* feature;
    explicit Disk(bool movingHead = true, std::vector<std::string> omit = {}) : game(std::move(omit)) {
        around.game = dir.Str() + L"\\game";
        around.plan = plan.wstring();
        around.engine = GetModuleHandleW(nullptr);
        around.movingHead = movingHead;
        around.leave = 0;
        around.least = 1;
        SetSurroundingsForTest(&around);
        sc::loading::ForgetForTest();
        game.On("UnityEngine.SceneManagement.SceneManager::GetSceneByName", [this](Call& c) { c.Return(scene); });
        feature = &game.Only("read_ahead");
        Fast(true);  // without it the feature rests
    }
    ~Disk() {
        feature->Reset();
        sc::loading::ForgetForTest();
        SetSurroundingsForTest(nullptr);
    }
    static void Fast(bool on) { sc::settings::SetMode(*sc::Feature::Find("fast_loading"), on ? sc::Mode::kOn : sc::Mode::kOff); }
    int32_t scene = 0;
    void Run(double seconds) {
        for (double t = 0; t < seconds - 0.05; t += 0.1) {
            sc::loading::Update(game.frame);
            game.Ticks(1, 0.1f);
        }
    }
    void World(bool wait = true) {
        game.SetStatic("Sons.Loading.LoadScene", "IsLoading", true);
        scene = 5;
        Run(0.3);
        if (wait) Until([&] { return Run(0.1), Listening(); });
        ReadLikeTheEngine(a, kMb, 1000);
        game.SetStatic("Sons.Loading.LoadScene", "IsLoading", false);
        game.EnterWorld();
        Run(4);
        scene = 0;
    }
};

}  // namespace

TEST(ReadAhead_TheFirstWorldIsNotedAndTheNextOneReadBefore) {
    Disk d;
    d.Run(3);
    d.World();
    CHECK(!Listening());
    CHECK(Until([&] { return std::filesystem::exists(d.plan); }));
    // Whoever looks at every new file, like a virus scanner, may hold it for a moment.
    auto plan = ReadPlanText(ReadAll(d.plan));
    Until([&] { return plan.has_value() || (plan = ReadPlanText(ReadAll(d.plan))).has_value(); });
    REQUIRE(plan.has_value());
    CHECK(plan->parts == (std::vector<Part>{{0, kMb, kCell}}));
    const auto written = std::filesystem::last_write_time(d.plan);
    d.game.LeaveWorld();
    TempDir log(L"read_ahead_log");
    sc::LogOpen(log.Str() + L"\\log.txt", sc::LogLevel::Info);
    d.Run(3);  // the menu
    const auto text = [&] { return ReadAll(log.Path() / L"log.txt"); };
    CHECK(Until([&] { return text().find("a world reads 0 MB in 1 parts of 1 files") != std::string::npos; }));
    Sleep(50);
    d.World(false);
    sc::LogClose();
    CHECK(text().find("read_ahead with 0 of 0 MB ready") != std::string::npos);
    CHECK(text().find("were read ahead of the engine") != std::string::npos);
    CHECK(!Listening());
    CHECK(std::filesystem::last_write_time(d.plan) == written);
}

// Alone it makes loading slower: the disk then serves two masters.
TEST(ReadAhead_RestsWhileFastLoadingIsOff) {
    Disk d;
    d.Run(3);
    d.World();
    CHECK(Until([&] { return std::filesystem::exists(d.plan); }));
    d.game.LeaveWorld();
    TempDir log(L"read_ahead_rests");
    sc::LogOpen(log.Str() + L"\\log.txt", sc::LogLevel::Info);
    const auto text = [&] { return ReadAll(log.Path() / L"log.txt"); };
    Disk::Fast(false);
    d.Run(3);
    Sleep(50);
    CHECK(text().find("nothing is read") != std::string::npos);
    CHECK(text().find("a world reads") == std::string::npos);
    Disk::Fast(true);
    d.Run(3);
    CHECK(Until([&] { return text().find("a world reads") != std::string::npos; }));
    sc::LogClose();
}

// Switched on, but this version of the game does not have what it needs.
TEST(ReadAhead_RestsWhenFastLoadingCannotRun) {
    TempDir log(L"read_ahead_alone");
    sc::LogOpen(log.Str() + L"\\log.txt", sc::LogLevel::Info);
    Disk d(true, {"UnityEngine.Application::set_backgroundLoadingPriority"});
    d.Run(3);
    sc::LogClose();
    CHECK(ReadAll(log.Path() / L"log.txt").find("nothing is read") != std::string::npos);
}

TEST(ReadAhead_AfterAnUpdateItListensAgain) {
    Disk d;
    d.Run(3);
    d.World();
    CHECK(Until([&] { return std::filesystem::exists(d.plan); }));
    d.game.LeaveWorld();
    d.dir.Write(L"game\\a.assets", std::string(5 * kMb, 'b'));
    d.Run(3);
    d.World();  // waits until it listens
    CHECK(Until([&] {
        const auto plan = ReadPlanText(ReadAll(d.plan));
        return plan && plan->files[0].size == 5 * kMb;
    }));
}

TEST(ReadAhead_SwitchedOffWhileListeningLeavesNothingBehind) {
    Disk d;
    d.Run(3);
    d.game.SetStatic("Sons.Loading.LoadScene", "IsLoading", true);
    d.scene = 5;
    CHECK(Until([&] { return d.Run(0.1), Listening(); }));
    Switch(d.game, *d.feature, false);
    CHECK(!Listening());
    CHECK(!std::filesystem::exists(d.plan));
}

// In a version of the game whose loader is another one, nobody says that a world
// loads. What was begun in the menu must not go on reading in play.
TEST(ReadAhead_WithAnUnknownLoaderItEndsInTheWorld) {
    Disk d(true, {"Sons.Loading.LoadScene::get_IsLoading"});
    std::string why;
    REQUIRE(Listen(GetModuleHandleW(nullptr), d.around.game, &why));
    ReadLikeTheEngine(d.a, 0, 4 * kMb);
    d.dir.Write(L"logs\\read-ahead.txt", PlanText(MakePlan(StopListening())));
    // The thread keeps the file open until it is told to stop.
    const auto closed = [&] {
        const HANDLE h = CreateFileW(d.a.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        CloseHandle(h);
        return true;
    };
    d.Run(3);
    CHECK(Until([&] { return !closed(); }));
    d.game.EnterWorld();
    d.Run(1);
    CHECK(Until(closed));
    CHECK(StateOf(*d.feature) == sc::runner::State::kRunning);
}

TEST(ReadAhead_DoesNothingWithoutAMovingHead) {
    Disk d(false);
    d.Run(3);
    d.World(false);
    CHECK(!Listening() && !std::filesystem::exists(d.plan));
    CHECK(StateOf(*d.feature) == sc::runner::State::kRunning);
}
