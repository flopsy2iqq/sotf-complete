#include "speed_read_ahead.h"

#include <windows.h>

#include <winioctl.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <tuple>
#include <utility>

#include "diag_util.h"
#include "guard.h"
#include "host.h"
#include "ini.h"
#include "log.h"

namespace sc::speed {
namespace {

constexpr uint64_t kStretch = (64 << 20) / kCell;  // cells
constexpr uint64_t kGap = (512 << 10) / kCell;
constexpr std::string_view kHeading = "sotf-complete read_ahead 1";

using ReadFileFn = BOOL(WINAPI*)(HANDLE, void*, DWORD, DWORD*, OVERLAPPED*);

struct Ear {
    std::mutex lock;  // of everything but next and on
    std::atomic<bool> on = false;
    std::atomic<ReadFileFn> next = nullptr;
    void** slot = nullptr;
    std::wstring folder;  // in capitals, as the system names it
    std::map<std::pair<DWORD, uint64_t>, int> known;  // disk and number of a file -> its place in files, -1: not ours
    std::vector<FileRead> files;
    std::vector<std::vector<uint32_t>> bytes;  // of every file and cell, however often it was read
    uint32_t reads = 0, jumps = 0;
    double seconds = 0;  // in ReadFile, all threads together
    int lastFile = -1;
    uint64_t lastEnd = 0;
};
Ear& E() {
    static auto* e = new Ear();  // the engine's threads may be in here when the game ends
    return *e;
}

std::wstring Capitals(std::wstring s) {
    CharUpperBuffW(s.data(), static_cast<DWORD>(s.size()));
    return s;
}

// Without the "\\?\" in front.
std::wstring FinalPath(HANDLE file) {
    wchar_t path[1024];
    const DWORD n = GetFinalPathNameByHandleW(file, path, 1024, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    if (n == 0 || n >= 1024) return {};
    std::wstring s(path, n);
    return s.starts_with(L"\\\\?\\") ? s.substr(4) : s;
}

uint64_t Join(DWORD high, DWORD low) { return static_cast<uint64_t>(high) << 32 | low; }

void Note(HANDLE file, uint64_t offset, uint64_t size, double seconds) {
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(file, &info)) return;  // a pipe
    Ear& e = E();
    const std::lock_guard hold(e.lock);
    if (!e.on) return;
    const auto [at, isNew] =
        e.known.try_emplace({info.dwVolumeSerialNumber, Join(info.nFileIndexHigh, info.nFileIndexLow)}, -1);
    if (isNew) {
        FileRead f;
        f.path = FinalPath(file);
        f.size = Join(info.nFileSizeHigh, info.nFileSizeLow);
        f.written = Join(info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime);
        if (!f.path.empty() && f.size > 0 && Capitals(f.path).starts_with(e.folder)) {
            f.first.resize(static_cast<size_t>((f.size + kCell - 1) / kCell));
            e.bytes.emplace_back(f.first.size());
            at->second = static_cast<int>(e.files.size());
            e.files.push_back(std::move(f));
        }
    }
    if (at->second < 0) return;
    std::vector<uint32_t>& first = e.files[static_cast<size_t>(at->second)].first;
    ++e.reads;
    e.seconds += seconds;
    // Going on where the last read ended, or a little further, costs no jump.
    if (at->second != e.lastFile || offset < e.lastEnd || offset > e.lastEnd + kCell) ++e.jumps;
    e.lastFile = at->second;
    e.lastEnd = offset + size;
    for (uint64_t c = offset / kCell; c <= (offset + size - 1) / kCell && c < first.size(); ++c) {
        const size_t i = static_cast<size_t>(c);
        if (first[i] == 0) first[i] = e.reads;
        const uint64_t from = std::max(offset, c * kCell), to = std::min(offset + size, (c + 1) * kCell);
        e.bytes[static_cast<size_t>(at->second)][i] += static_cast<uint32_t>(to - from);
    }
}

// "12345 reads of 6162 MB, ..."
std::string Summary(const Ear& e) {
    uint64_t all = 0, again = 0;
    std::map<std::wstring, uint64_t> kinds;  // by the end of the name
    for (size_t f = 0; f < e.files.size(); ++f) {
        const std::wstring& path = e.files[f].path;
        const size_t dot = path.find_last_of(L".\\");
        uint64_t sum = 0;
        for (const uint32_t bytes : e.bytes[f]) {
            sum += bytes;
            if (bytes > kCell) again += bytes - kCell;
        }
        all += sum;
        kinds[dot != path.npos && path[dot] == L'.' ? path.substr(dot) : L"without an ending"] += sum;
    }
    char text[256];
    std::snprintf(text, sizeof(text),
                  "%u reads of %llu MB, at least %llu MB of that again, %u times from another place; its threads spent "
                  "%.0f s on it",
                  e.reads, static_cast<unsigned long long>(all >> 20), static_cast<unsigned long long>(again >> 20),
                  e.jumps, e.seconds);
    std::string out = text;
    for (const auto& [kind, bytes] : kinds) {
        std::snprintf(text, sizeof(text), "%s %s %llu MB", &kind == &kinds.begin()->first ? ";" : ",",
                      ToUtf8(kind).c_str(), static_cast<unsigned long long>(bytes >> 20));
        out += text;
    }
    return out;
}

double Seconds() {
    LARGE_INTEGER now, each;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&each);
    return static_cast<double>(now.QuadPart) / static_cast<double>(each.QuadPart);
}

BOOL WINAPI OnReadFile(HANDLE file, void* to, DWORD size, DWORD* read, OVERLAPPED* o) {
    Ear& e = E();
    const uint64_t offset = o ? Join(o->OffsetHigh, o->Offset) : 0;  // *o may be gone when the call is over
    const double start = Seconds();
    const BOOL ok = e.next.load()(file, to, size, read, o);
    if (!e.on.load(std::memory_order_relaxed) || size == 0) return ok;
    const DWORD error = GetLastError();
    const double took = Seconds() - start;
    if (o) {
        Note(file, offset, size, took);
    } else if (ok && read && *read > 0) {
        LARGE_INTEGER end;
        if (SetFilePointerEx(file, {}, &end, FILE_CURRENT) && end.QuadPart >= *read)
            Note(file, static_cast<uint64_t>(end.QuadPart) - *read, *read, took);
    }
    SetLastError(error);
    return ok;
}

// Where a module keeps the address of a function it imports by name.
void** ImportSlot(void* module, const char* function) {
    auto* base = static_cast<uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (!module || dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const DWORD at = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (at == 0) return nullptr;
    for (auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + at); d->Name != 0; ++d) {
        if (d->OriginalFirstThunk == 0) continue;
        const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
        for (; names->u1.AddressOfData != 0; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            const auto* name = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (std::strcmp(name->Name, function) == 0) return reinterpret_cast<void**>(&slots->u1.Function);
        }
    }
    return nullptr;
}

bool Point(void** slot, void* from, void* to) {
    DWORD before = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &before)) return false;
    const bool done = InterlockedCompareExchangePointer(slot, to, from) == from;
    VirtualProtect(slot, sizeof(void*), before, &before);
    return done;
}

// "12 345 ..." from the front of a line.
bool Number(std::string_view* s, uint64_t* out) {
    while (!s->empty() && s->front() == ' ') s->remove_prefix(1);
    const auto r = std::from_chars(s->data(), s->data() + s->size(), *out);
    if (r.ec != std::errc()) return false;
    s->remove_prefix(static_cast<size_t>(r.ptr - s->data()));
    return true;
}

std::wstring FromUtf8(std::string_view s) {
    std::wstring w(s.size(), L'\0');
    const int n = s.empty() ? 0
                            : MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(),
                                                  static_cast<int>(w.size()));
    w.resize(static_cast<size_t>(std::max(n, 0)));
    return w;
}

constexpr uint64_t kPiece = 4 << 20;       // bytes for one read, 30 ms of a hard disk
constexpr uint64_t kTooLittle = 1ull << 30;  // free memory: the world needs it more
constexpr ULONGLONG kRoundMs = 2000;       // the least time for going through what is still to come

uint64_t FreeMemory() {
    MEMORYSTATUSEX m{};
    m.dwLength = sizeof(m);
    return GlobalMemoryStatusEx(&m) ? m.ullAvailPhys : 0;
}

// Low: after everything that anybody else wants from the disk.
void Rank(HANDLE file, bool hurry) {
    alignas(8) FILE_IO_PRIORITY_HINT_INFO info{hurry ? IoPriorityHintNormal : IoPriorityHintLow};
    SetFileInformationByHandle(file, FileIoPriorityHintInfo, &info, sizeof(info));
}

// Reads any place of a plan.
class Reader {
public:
    Reader(ReadJob& job, const ReadPlan& plan) : job_(job), plan_(plan), to_(kPiece), files_(plan.files.size()) {
        uint64_t sum = 0;
        for (const Part& p : plan.parts) {
            starts_.push_back(sum);
            sum += p.size;
        }
    }
    ~Reader() {
        for (const File& f : files_)
            if (f.handle && f.handle != INVALID_HANDLE_VALUE) CloseHandle(f.handle);
    }
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;

    // One piece from `place` on, in bytes from the start of the plan. Returns
    // where the next one starts.
    uint64_t Piece(uint64_t place) {
        const size_t i = static_cast<size_t>(std::upper_bound(starts_.begin(), starts_.end(), place) - starts_.begin()) - 1;
        const Part& part = plan_.parts[i];
        const uint64_t at = part.offset + (place - starts_[i]);
        const DWORD size = static_cast<DWORD>(std::min<uint64_t>(kPiece, part.offset + part.size - at));
        File& f = files_[part.file];
        if (!f.handle)
            f.handle = CreateFileW(plan_.files[part.file].path.c_str(), GENERIC_READ,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0,
                                   nullptr);
        if (f.handle != INVALID_HANDLE_VALUE) {
            const int hurry = job_.hurry ? 1 : 0;
            if (std::exchange(f.hurry, hurry) != hurry) Rank(f.handle, hurry == 1);
            OVERLAPPED o{};
            o.Offset = static_cast<DWORD>(at);
            o.OffsetHigh = static_cast<DWORD>(at >> 32);
            DWORD n = 0;
            if (ReadFile(f.handle, to_.data(), size, &n, &o)) job_.moved += n;
        }
        if (job_.read < place + size) job_.read = place + size;
        return place + size;
    }

private:
    struct File {
        HANDLE handle = nullptr;
        int hurry = -1;
    };
    ReadJob& job_;
    const ReadPlan& plan_;
    std::vector<uint8_t> to_;
    std::vector<File> files_;
    std::vector<uint64_t> starts_;  // of the parts, in bytes from the start of the plan
};

// Bytes this process has read, without the job's own.
uint64_t EngineHasRead(const ReadJob& job) {
    IO_COUNTERS io{};
    const uint64_t own = job.moved;
    return GetProcessIoCounters(GetCurrentProcess(), &io) && io.ReadTransferCount > own ? io.ReadTransferCount - own : 0;
}

void ReadInTheMenu(ReadJob& job, Reader& reader, uint64_t leave) {
    for (uint64_t place = 0; !job.stop && !job.hurry;) {
        // What the job has read counts as free, because it can go at any time.
        const uint64_t free = FreeMemory();
        if (place < job.all && free > kTooLittle && free > leave && place < free - leave) place = reader.Piece(place);
        else Sleep(20);
    }
}

void ReadWhileTheWorldLoads(ReadJob& job, Reader& reader) {
    const uint64_t before = EngineHasRead(job);
    while (!job.stop) {
        const ULONGLONG round = GetTickCount64() + kRoundMs;
        // The engine keeps to the order of the plan roughly, so some of what it
        // should have by now is read as well.
        const auto engine = [&] { return (EngineHasRead(job) - before) / 10 * 9; };
        for (uint64_t place = engine(); place < job.all && !job.stop; place = std::max(place, engine())) {
            const uint64_t free = FreeMemory();
            // Any further, and it would be gone again before it is needed.
            if (free < kTooLittle || place > engine() + (free - kTooLittle)) break;
            place = reader.Piece(place);
        }
        while (!job.stop && GetTickCount64() < round) Sleep(20);
    }
}

void ReadAll(ReadJob& job, const std::wstring& path, uint64_t leave) {
    const auto text = ReadText(path);
    auto plan = text ? ReadPlanText(*text) : std::nullopt;
    if (!plan || !StillTrue(*plan)) {
        job.noPlan = true;
        LOGI("read_ahead: %s", plan ? "the files of the game are others than they were: the next world is noted anew"
                                    : "nothing is known yet about what a world reads: the next one is noted");
        return;
    }
    job.all = plan->Bytes();
    const uint64_t free = FreeMemory();
    LOGI("read_ahead: a world reads %llu MB in %zu parts of %zu files; there is memory for %llu MB of them now",
         job.all >> 20, plan->parts.size(), plan->files.size(),
         std::min<uint64_t>(job.all, free > leave ? free - leave : 0) >> 20);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Reader reader(job, *plan);
    ReadInTheMenu(job, reader, leave);
    if (job.hurry) ReadWhileTheWorldLoads(job, reader);
}

const Surroundings* g_surroundings = nullptr;

}  // namespace

uint64_t ReadPlan::Bytes() const {
    uint64_t sum = 0;
    for (const Part& p : parts) sum += p.size;
    return sum;
}

ReadPlan MakePlan(std::vector<FileRead> files) {
    struct Stretch {
        double when;  // the mean number of the reads that needed its cells first
        uint32_t file;
        size_t begin;
        bool operator<(const Stretch& o) const { return std::tie(when, file, begin) < std::tie(o.when, o.file, o.begin); }
    };
    std::vector<Stretch> stretches;
    for (uint32_t i = 0; i < files.size(); ++i) {
        const std::vector<uint32_t>& first = files[i].first;
        for (size_t begin = 0; begin < first.size(); begin += kStretch) {
            double sum = 0;
            int n = 0;
            for (size_t c = begin; c < std::min<size_t>(begin + kStretch, first.size()); ++c)
                if (first[c]) sum += first[c], ++n;
            if (n > 0) stretches.push_back({sum / n, i, begin});
        }
    }
    std::sort(stretches.begin(), stretches.end());
    ReadPlan plan;
    for (const Stretch& s : stretches) {
        const std::vector<uint32_t>& first = files[s.file].first;
        const uint64_t size = files[s.file].size;
        const size_t end = std::min<size_t>(s.begin + kStretch, first.size());
        size_t from = 0, to = 0;  // cells of the part that is being made
        const auto add = [&] {
            if (to == from) return;
            const uint64_t offset = from * kCell;
            plan.parts.push_back({s.file, offset, std::min<uint64_t>(to * kCell, size) - offset});
        };
        for (size_t c = s.begin; c < end; ++c) {
            if (!first[c]) continue;
            if (to == from || c - to > kGap) {
                add();
                from = c;
            }
            to = c + 1;
        }
        add();
    }
    for (FileRead& f : files) f.first.clear();
    plan.files = std::move(files);
    return plan;
}

std::string PlanText(const ReadPlan& plan) {
    std::string out(kHeading);
    out += "\r\n";
    for (const FileRead& f : plan.files)
        out += "file " + std::to_string(f.size) + " " + std::to_string(f.written) + " " + ToUtf8(f.path) + "\r\n";
    for (const Part& p : plan.parts)
        out += std::to_string(p.file) + " " + std::to_string(p.offset) + " " + std::to_string(p.size) + "\r\n";
    return out;
}

std::optional<ReadPlan> ReadPlanText(std::string_view text) {
    ReadPlan plan;
    bool first = true;
    while (!text.empty()) {
        const size_t end = std::min(text.find('\n'), text.size());
        std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (std::exchange(first, false)) {
            if (line != kHeading) return std::nullopt;
        } else if (line.starts_with("file ")) {
            line.remove_prefix(5);
            FileRead f;
            if (!Number(&line, &f.size) || !Number(&line, &f.written) || line.size() < 2) return std::nullopt;
            f.path = FromUtf8(line.substr(1));
            plan.files.push_back(std::move(f));
        } else if (!line.empty()) {
            Part p;
            uint64_t file = 0;
            if (!Number(&line, &file) || !Number(&line, &p.offset) || !Number(&line, &p.size) ||
                file >= plan.files.size() || p.size == 0 || p.offset >= plan.files[static_cast<size_t>(file)].size)
                return std::nullopt;
            p.file = static_cast<uint32_t>(file);
            plan.parts.push_back(p);
        }
    }
    return plan.parts.empty() ? std::nullopt : std::optional(std::move(plan));
}

bool StillTrue(const ReadPlan& plan) {
    for (const FileRead& f : plan.files) {
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (!GetFileAttributesExW(f.path.c_str(), GetFileExInfoStandard, &d) ||
            Join(d.nFileSizeHigh, d.nFileSizeLow) != f.size ||
            Join(d.ftLastWriteTime.dwHighDateTime, d.ftLastWriteTime.dwLowDateTime) != f.written)
            return false;
    }
    return !plan.files.empty();
}

bool Listen(void* module, const std::wstring& folder, std::string* error) {
    Ear& e = E();
    const std::lock_guard hold(e.lock);
    const auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (e.on) return fail("it is listening already");
    void** slot = ImportSlot(module, "ReadFile");
    if (!slot) return fail("the engine does not import ReadFile");
    const HANDLE dir = CreateFileW(folder.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                   OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    e.folder = dir == INVALID_HANDLE_VALUE ? folder : FinalPath(dir);
    if (dir != INVALID_HANDLE_VALUE) CloseHandle(dir);
    e.folder = Capitals(e.folder);
    if (e.folder.empty()) return fail("the folder of the game has no name");
    if (e.folder.back() != L'\\') e.folder += L'\\';
    e.known.clear();
    e.files.clear();
    e.bytes.clear();
    e.reads = e.jumps = 0;
    e.seconds = 0;
    e.lastFile = -1;
    void* now = *slot;
    if (now != reinterpret_cast<void*>(&OnReadFile)) {
        e.next = reinterpret_cast<ReadFileFn>(now);
        if (!Point(slot, now, reinterpret_cast<void*>(&OnReadFile))) return fail("the import table cannot be written");
    }  // else somebody put their pointer over ours and took it away again
    e.slot = slot;
    e.on = true;
    return true;
}

bool Listening() { return E().on; }

std::vector<FileRead> StopListening(std::string* summary) {
    Ear& e = E();
    const std::lock_guard hold(e.lock);
    if (!e.on.exchange(false)) return {};
    // When somebody has put another pointer there since, ours stays below it and only passes on.
    Point(e.slot, reinterpret_cast<void*>(&OnReadFile), reinterpret_cast<void*>(e.next.load()));
    if (summary) *summary = Summary(e);
    e.known.clear();
    return std::move(e.files);
}

bool HasMovingHead(const std::wstring& path) {
    if (path.size() < 2 || path[1] != L':') return false;
    const wchar_t name[] = {L'\\', L'\\', L'.', L'\\', path[0], L':', 0};
    const HANDLE disk = CreateFileW(name, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (disk == INVALID_HANDLE_VALUE) return false;
    STORAGE_PROPERTY_QUERY ask{StorageDeviceSeekPenaltyProperty, PropertyStandardQuery, {}};
    DEVICE_SEEK_PENALTY_DESCRIPTOR answer{};
    DWORD n = 0;
    const bool ok = DeviceIoControl(disk, IOCTL_STORAGE_QUERY_PROPERTY, &ask, sizeof(ask), &answer, sizeof(answer), &n,
                                    nullptr);
    CloseHandle(disk);
    return ok && n >= sizeof(answer) && answer.IncursSeekPenalty;
}

std::shared_ptr<ReadJob> StartReading(const std::wstring& file, uint64_t leave, bool hurry) {
    auto job = std::make_shared<ReadJob>();
    job->hurry = hurry;
    std::thread([job, file, leave] {
        const GuardResult r = Guarded([&] { ReadAll(*job, file, leave); });
        if (!r) LOGW("read_ahead: %s", r.what.c_str());
        job->done = true;
    }).detach();  // the game may end at any time, and nothing is lost then
    return job;
}

void SetSurroundingsForTest(const Surroundings* s) { g_surroundings = s; }

Surroundings LookAround() {
    if (g_surroundings) return *g_surroundings;
    Surroundings s;
    s.game = host::GameDir();
    s.plan = host::ModDir() + L"\\logs\\read-ahead.txt";
    s.engine = GetModuleHandleW(L"UnityPlayer.dll");
    s.movingHead = HasMovingHead(s.game);
    return s;
}

}  // namespace sc::speed
