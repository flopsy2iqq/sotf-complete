#pragma once
// Diagnostics for the log: which module a code address belongs to, and which
// modules outside the Windows folder are in the process. Only KERNEL32 and
// USER32 functions are used.
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace sc {

// The module that holds an address: the file name GetModuleFileNameW gives
// for the module GetModuleHandleExW(FROM_ADDRESS) finds, in UTF-8, and the
// address's offset from that module's base. path is "?" and rva 0 when no
// module holds the address (heap, generated code, an unloaded module).
struct ModuleAddress {
    std::string path = "?";
    uintptr_t rva = 0;
};
ModuleAddress ModuleOfAddress(const void* addr);
// "<path>+0x<rva>", or "? (<address>)" when no module holds it.
std::string ModuleAddressText(const void* addr);
// The same with the file name only: "GameAssembly.dll+0xB94C40".
std::string ShortAddressText(const void* addr);

// True when path lies in the Windows folder windowsDir (case-insensitive)
// but not in its DriverStore, where the GPU drivers' modules live.
bool IsWindowsModulePath(const std::wstring& path, const std::wstring& windowsDir);
// "<base> <path>" for every loaded module whose path IsWindowsModulePath
// does not skip, in the loader's order.
std::vector<std::string> NonWindowsModules();

// Every loaded module with its full path, in the loader's order; a module
// unloaded meanwhile is left out. Empty when the list cannot be read.
struct LoadedModule {
    HMODULE module = nullptr;
    std::wstring path;
};
std::vector<LoadedModule> LoadedModules();

std::string ToUtf8(const std::wstring& text);
std::wstring ToWide(const std::string& utf8);

}  // namespace sc
