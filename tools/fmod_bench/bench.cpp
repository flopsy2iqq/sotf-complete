#include "bench.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "diag_util.h"
#include "fmod.h"

namespace sc::bench {
namespace {

constexpr wchar_t kDefaultGame[] = L"H:\\SteamLibrary\\steamapps\\common\\Sons Of The Forest";
constexpr unsigned kHeaderVersion = 0x00020007;
constexpr int kNoSoundNrt = 4, kWavWriterNrt = 5;  // FMOD_OUTPUTTYPE_*_NRT: as fast as Update is called
constexpr int kBlock = 1024, kRate = 48000;

HMODULE Dll() {
    static const HMODULE dll =
        LoadLibraryExW((GameDir() + L"\\SonsOfTheForest_Data\\Plugins\\x86_64\\fmodstudio.dll").c_str(), nullptr,
                       LOAD_WITH_ALTERED_SEARCH_PATH);
    return dll;
}
template <class... A>
int Call(const char* name, A... args) {
    const auto fn = reinterpret_cast<int(__stdcall*)(A...)>(reinterpret_cast<void*>(GetProcAddress(Dll(), name)));
    return fn ? fn(args...) : -1;
}

std::vector<std::wstring> Banks(const std::wstring& dir) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW found;
    const HANDLE h = FindFirstFileW((dir + L"\\*.bank").c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return out;
    do out.push_back(found.cFileName);
    while (FindNextFileW(h, &found));
    FindClose(h);
    // The strings give the paths, the master bank the buses.
    const auto rank = [](const std::wstring& n) {
        return n == L"Master Bank.strings.bank" ? 0 : n == L"Master Bank.bank" ? 1 : 2;
    };
    std::stable_sort(out.begin(), out.end(), [&](const auto& a, const auto& b) { return rank(a) < rank(b); });
    return out;
}

}  // namespace

std::wstring GameDir() {
    wchar_t dir[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"SC_GAME", dir, MAX_PATH);
    const std::wstring path = n && n < MAX_PATH ? dir : kDefaultGame;
    const std::wstring dll = path + L"\\SonsOfTheForest_Data\\Plugins\\x86_64\\fmodstudio.dll";
    return GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES ? path : std::wstring();
}

bool Bench::Open(std::string* error, const std::wstring& wav) {
    const auto fail = [&](const std::string& what) {
        if (error) *error = what;
        return false;
    };
    if (!Available()) return fail("the game is not installed");
    if (!wav.empty()) {
        wchar_t full[1024] = {};
        GetFullPathNameW(wav.c_str(), 1024, full, nullptr);
        if (!wcsstr(full, L"\\.work\\")) return fail("a rendered file may only be written below .work");
    }
    if (!Dll() || !fmod::LoadFrom(Dll(), error)) return fail(error && !error->empty() ? *error : "no fmodstudio.dll");
    void* core = nullptr;
    const std::string file = ToUtf8(wav);
    if (Call("FMOD_Studio_System_Create", &studio_, kHeaderVersion) != 0) return fail("the system was not created");
    if (Call("FMOD_Studio_System_GetCoreSystem", studio_, &core) != 0 ||
        Call("FMOD_System_SetOutput", core, wav.empty() ? kNoSoundNrt : kWavWriterNrt) != 0 ||
        Call("FMOD_Studio_System_Initialize", studio_, 256, 4u /* synchronous update */, 0u,
             wav.empty() ? nullptr : const_cast<char*>(file.c_str())) != 0)
        return fail("the system was not initialised");
    const std::wstring dir = GameDir() + L"\\SonsOfTheForest_Data\\StreamingAssets";
    int loaded = 0;
    for (const std::wstring& name : Banks(dir)) {
        void* bank = nullptr;
        loaded += Call("FMOD_Studio_System_LoadBankFile", studio_, ToUtf8(dir + L"\\" + name).c_str(), 0u, &bank) == 0;
    }
    if (loaded < 2) return fail("the banks were not loaded");
    fmod::UseSystem(studio_);
    Update(2);
    return true;
}

Bench::~Bench() {
    if (!studio_) return;
    fmod::UseSystem(nullptr);
    Call("FMOD_Studio_System_Release", studio_);
}

void Bench::Update(int blocks) {
    for (int i = 0; i < blocks; ++i) {
        Call("FMOD_Studio_System_Update", studio_);
        if (i % 4 == 3) Sleep(1);  // streams are read by a thread that needs its turn
    }
}
void Bench::Seconds(float seconds) { Update(static_cast<int>(std::ceil(seconds * kRate / kBlock))); }
void Bench::Settle() {
    Call("FMOD_Studio_System_FlushCommands", studio_);
    Call("FMOD_Studio_System_FlushSampleLoading", studio_);
    Update(4);
}

std::vector<std::string> Bench::BusPaths() const {
    std::vector<std::string> out;
    int banks = 0;
    Call("FMOD_Studio_System_GetBankCount", studio_, &banks);
    std::vector<void*> list(static_cast<size_t>(std::max(banks, 0)));
    Call("FMOD_Studio_System_GetBankList", studio_, list.data(), banks, &banks);
    for (void* bank : list) {
        int n = 0;
        Call("FMOD_Studio_Bank_GetBusCount", bank, &n);
        std::vector<void*> buses(static_cast<size_t>(std::max(n, 0)));
        Call("FMOD_Studio_Bank_GetBusList", bank, buses.data(), n, &n);
        for (void* bus : buses) {
            char path[512] = {};
            int length = 0;
            if (Call("FMOD_Studio_Bus_GetPath", bus, static_cast<char*>(path), 512, &length) == 0) out.push_back(path);
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

}  // namespace sc::bench
