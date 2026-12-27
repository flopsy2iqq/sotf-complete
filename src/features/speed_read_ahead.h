#pragma once
// What a world reads from the game's files, for read_ahead.cpp: listening to it
// once, and the plan to read the same before the game asks for it.
//
// A hard disk reads 140 MB/s when it goes forward, and 1 MB/s when it has to
// look for every texture. The plan has the same parts in long pieces.
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sc::speed {

// Files are looked at in cells of this size.
constexpr uint64_t kCell = 256 << 10;

struct FileRead {
    std::wstring path;
    uint64_t size = 0;
    uint64_t written = 0;         // when it was changed last, a FILETIME
    std::vector<uint32_t> first;  // for every cell the number of the read that needed it first; 0: none did
};

struct Part {
    uint32_t file = 0;  // of ReadPlan::files
    uint64_t offset = 0, size = 0;
    bool operator==(const Part&) const = default;
};
struct ReadPlan {
    std::vector<FileRead> files;  // without `first`
    std::vector<Part> parts;      // in the order to read them in
    uint64_t Bytes() const;
};

// In stretches of 64 MB, the ones that were needed first come first, and in
// each of them forwards. A gap shorter than what the disk passes in the time of
// a jump is read too.
ReadPlan MakePlan(std::vector<FileRead> files);
// No more than so many bytes from its start.
void Shorten(ReadPlan* plan, uint64_t bytes);

// As text, for a file next to the log.
std::string PlanText(const ReadPlan& plan);
std::optional<ReadPlan> ReadPlanText(std::string_view text);
// Whether the files are the same as they were: an update moves everything.
bool StillTrue(const ReadPlan& plan);

// ---- Listening
//
// The engine reads through one pointer to ReadFile, that in the import table of
// UnityPlayer.dll. While a world loads for the first time it leads through here.

// Notes what `module` reads from files inside of `folder`. False with the
// reason when there is no such pointer.
bool Listen(void* module, const std::wstring& folder, std::string* error);
bool Listening();
// Puts the pointer back and returns what was read since.
std::vector<FileRead> StopListening();

// Whether the disk this path is on loses time by moving its head.
bool HasMovingHead(const std::wstring& path);

// ---- Reading

// What the thread that reads and the game tell each other.
struct ReadJob {
    std::atomic<bool> stop = false;
    std::atomic<bool> hurry = false;     // a world loads: no longer after everybody else
    std::atomic<uint64_t> read = 0, all = 0;  // bytes; all: 0 until the plan is known
    std::atomic<bool> noPlan = false;    // there is none, or the files are others now
    std::atomic<bool> done = false;
};
// Reads everything the plan in `file` names, and throws it away: Windows keeps
// it. `leave`: bytes of free memory that stay free.
std::shared_ptr<ReadJob> StartReading(const std::wstring& file, uint64_t leave, bool hurry);

// ---- What read_ahead.cpp works with; tests have their own.
struct Surroundings {
    std::wstring game;     // its folder
    std::wstring plan;     // the file
    void* engine = nullptr;  // the module that reads
    bool movingHead = false;
    uint64_t leave = 3ull << 30;
    uint64_t least = 256ull << 20;  // bytes; a world that needed less was none
};
void SetSurroundingsForTest(const Surroundings* s);  // nullptr: the real ones
Surroundings LookAround();

}  // namespace sc::speed
