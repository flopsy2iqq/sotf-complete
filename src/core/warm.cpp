#include "warm.h"

#include <windows.h>

#include <algorithm>
#include <thread>

#include "guard.h"
#include "host.h"
#include "log.h"
#include "stopwatch.h"

namespace sc::warm {
namespace {

constexpr size_t kPiece = 4 << 20;
constexpr size_t kPage = 4096;

// Asks for a range at once; Windows 8 and later. Without it every page is
// touched, which brings it in as well.
using PrefetchFn = BOOL(WINAPI*)(HANDLE, ULONG_PTR, WIN32_MEMORY_RANGE_ENTRY*, ULONG);

HMODULE Self() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<const wchar_t*>(&Self), &module);
    return module;
}

}  // namespace

size_t BringIn(void* module) {
    auto* base = static_cast<uint8_t*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    static const auto prefetch = reinterpret_cast<PrefetchFn>(reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "PrefetchVirtualMemory")));
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    size_t all = 0;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        // What is not in the file needs nothing from the disk; relocations are done.
        const size_t size = std::min(section->Misc.VirtualSize, section->SizeOfRawData);
        if (size == 0 || (section->Characteristics & IMAGE_SCN_MEM_DISCARDABLE)) continue;
        uint8_t* from = base + section->VirtualAddress;
        for (size_t at = 0; at < size; at += kPiece) {
            const size_t piece = std::min(kPiece, size - at);
            WIN32_MEMORY_RANGE_ENTRY range{from + at, piece};
            // It stays out of the working set: only what is used counts as the game's.
            if (prefetch && prefetch(GetCurrentProcess(), 1, &range, 0)) continue;
            if (section->Characteristics & IMAGE_SCN_MEM_READ)
                for (size_t p = 0; p < piece; p += kPage) (void)*static_cast<volatile const uint8_t*>(from + at + p);
        }
        all += size;
    }
    return all;
}

size_t ReadThrough(const std::wstring& path) {
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return 0;
    std::vector<uint8_t> to(kPiece);
    size_t all = 0;
    DWORD n = 0;
    while (ReadFile(f, to.data(), static_cast<DWORD>(to.size()), &n, nullptr) && n > 0) all += n;
    CloseHandle(f);
    return all;
}

void Start() {
    std::thread([] {
        // Low for the disk and the processor. That would make its pages the
        // first ones to go, so those are set back to normal.
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
        MEMORY_PRIORITY_INFORMATION stay{MEMORY_PRIORITY_NORMAL};
        SetThreadInformation(GetCurrentThread(), ThreadMemoryPriority, &stay, sizeof(stay));
        const GuardResult r = Guarded([] {
            const Stopwatch watch;
            size_t bytes = BringIn(Self());
            bytes += ReadThrough(host::GameDir() + L"\\SonsOfTheForest_Data\\il2cpp_data\\Metadata\\global-metadata.dat");
            for (const wchar_t* name : {L"GameAssembly.dll", L"UnityPlayer.dll"}) bytes += BringIn(GetModuleHandleW(name));
            LOGI("warm: %zu MB of code and names are in memory, after %.1f s", bytes >> 20, watch.Ms() / 1000);
        });
        if (!r) LOGW("warm: %s", r.what.c_str());
    }).detach();
}

}  // namespace sc::warm
