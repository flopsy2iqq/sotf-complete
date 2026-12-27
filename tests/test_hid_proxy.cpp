// hid.dll as the game loads it: every export of the system copy, by name and
// ordinal, and the same answers.
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "test_framework.h"

namespace {

HMODULE Ours() {
    static const HMODULE m = LoadLibraryW(SC_HID_PATH);
    return m;
}
HMODULE System() {
    wchar_t path[MAX_PATH] = {};
    GetSystemDirectoryW(path, MAX_PATH);
    static const HMODULE m = LoadLibraryExW((std::wstring(path) + L"\\hid.dll").c_str(), nullptr,
                                            LOAD_WITH_ALTERED_SEARCH_PATH);
    return m;
}

// name -> ordinal, from the export directory of a loaded module.
std::map<std::string, WORD> Exports(HMODULE module) {
    std::map<std::string, WORD> out;
    const auto* base = reinterpret_cast<const BYTE*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    const auto* e = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + dir.VirtualAddress);
    const auto* names = reinterpret_cast<const DWORD*>(base + e->AddressOfNames);
    const auto* ordinals = reinterpret_cast<const WORD*>(base + e->AddressOfNameOrdinals);
    for (DWORD i = 0; i < e->NumberOfNames; ++i)
        out[reinterpret_cast<const char*>(base + names[i])] = static_cast<WORD>(ordinals[i] + e->Base);
    return out;
}

template <class F>
F Get(HMODULE m, const char* name) {
    return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name)));
}

// The parts of hidpi.h the test needs.
constexpr LONG kInvalidPreparsedData = static_cast<LONG>(0xC0110001);

}  // namespace

TEST(HidProxy_ExportsEveryNameAndOrdinalOfTheSystemCopy) {
    REQUIRE(Ours() && System() && Ours() != System());
    const auto ours = Exports(Ours());
    const auto system = Exports(System());
    CHECK(system.size() >= 44);
    CHECK_EQ(ours.size(), 44u);
    // A later Windows may add exports; every one we have must match.
    for (const auto& [name, ordinal] : ours) {
        const auto it = system.find(name);
        if (it == system.end() || it->second != ordinal) {
            std::printf("  %s @%u differs from the system copy\n", name.c_str(), ordinal);
            CHECK(false);
        }
    }
}

TEST(HidProxy_HidGuidIsTheSystemsOne) {
    using Fn = void(WINAPI*)(GUID*);
    GUID a{}, b{};
    Get<Fn>(Ours(), "HidD_GetHidGuid")(&a);
    Get<Fn>(System(), "HidD_GetHidGuid")(&b);
    CHECK(IsEqualGUID(a, b));
    CHECK(a.Data1 == 0x4D1E55B2);  // {4D1E55B2-F16F-11CF-88CB-001111000030}
}

TEST(HidProxy_FailuresMatchIncludingLastError) {
    using Fn = BOOLEAN(WINAPI*)(HANDLE, void*);
    BYTE attributes[2][16] = {{12}, {12}};
    SetLastError(0);
    const BOOLEAN a = Get<Fn>(Ours(), "HidD_GetAttributes")(INVALID_HANDLE_VALUE, attributes[0]);
    const DWORD ea = GetLastError();
    SetLastError(0);
    const BOOLEAN b = Get<Fn>(System(), "HidD_GetAttributes")(INVALID_HANDLE_VALUE, attributes[1]);
    const DWORD eb = GetLastError();
    CHECK_EQ(a, b);
    CHECK_EQ(ea, eb);
}

// Nine arguments (HidP_GetUsageValueArray) and eight (HidP_GetUsageValue)
// arrive: a report parser that is handed junk must give the same error.
TEST(HidProxy_StackArgumentsArePassedOn) {
    BYTE preparsed[256] = {};  // no signature, so it is refused
    char report[16] = {};
    ULONG value[2] = {7, 7};
    using Value = LONG(WINAPI*)(int, USHORT, USHORT, USHORT, ULONG*, void*, char*, ULONG);
    const LONG a = Get<Value>(Ours(), "HidP_GetUsageValue")(0, 1, 0, 0x30, &value[0], preparsed, report, 16);
    const LONG b = Get<Value>(System(), "HidP_GetUsageValue")(0, 1, 0, 0x30, &value[1], preparsed, report, 16);
    CHECK_EQ(a, b);
    CHECK_EQ(a, kInvalidPreparsedData);
    using Array = LONG(WINAPI*)(int, USHORT, USHORT, USHORT, char*, USHORT, void*, char*, ULONG);
    char out[8] = {};
    const LONG c = Get<Array>(Ours(), "HidP_GetUsageValueArray")(0, 1, 0, 0x30, out, 8, preparsed, report, 16);
    const LONG d = Get<Array>(System(), "HidP_GetUsageValueArray")(0, 1, 0, 0x30, out, 8, preparsed, report, 16);
    CHECK_EQ(c, d);
}

TEST(HidProxy_UsageListDifferenceComputesTheSame) {
    using Fn = LONG(WINAPI*)(USHORT*, USHORT*, USHORT*, USHORT*, ULONG);
    USHORT before[4] = {1, 2, 3, 0}, now[4] = {2, 3, 4, 0};
    USHORT broke[2][4] = {}, made[2][4] = {};
    const LONG a = Get<Fn>(Ours(), "HidP_UsageListDifference")(before, now, broke[0], made[0], 4);
    const LONG b = Get<Fn>(System(), "HidP_UsageListDifference")(before, now, broke[1], made[1], 4);
    CHECK_EQ(a, b);
    CHECK(std::memcmp(broke[0], broke[1], sizeof(broke[0])) == 0);
    CHECK(std::memcmp(made[0], made[1], sizeof(made[0])) == 0);
    CHECK(broke[0][0] == 1 && made[0][0] == 4);
}

// In a process that is not the game nothing of the mod runs: no log folder
// appears beside the test program.
TEST(HidProxy_DoesNothingInAnotherProgram) {
    REQUIRE(Ours());
    Sleep(300);
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    dir.resize(dir.find_last_of(L'\\'));
    CHECK(GetFileAttributesW((dir + L"\\sotf-complete").c_str()) == INVALID_FILE_ATTRIBUTES);
}
