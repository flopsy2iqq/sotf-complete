#include "diag_util.h"

#include <psapi.h>

#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <iterator>

namespace sc {
namespace {

std::string ToUtf8(const wchar_t* w, int n) {
    if (!w || n <= 0) return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) return {};
    std::string s(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, n, s.data(), bytes, nullptr, nullptr);
    return s;
}

std::string PointerText(const void* p) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%p", p);
    return buf;
}

}  // namespace

ModuleAddress ModuleOfAddress(const void* addr) {
    ModuleAddress m;
    if (!addr) return m;
    try {
        HMODULE module = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                static_cast<LPCWSTR>(addr), &module) ||
            !module)
            return m;
        wchar_t path[1024];
        const DWORD n = GetModuleFileNameW(module, path, static_cast<DWORD>(std::size(path)));
        if (n == 0) return m;  // unloaded meanwhile
        m.path = ToUtf8(path, static_cast<int>(std::min<DWORD>(n, static_cast<DWORD>(std::size(path)))));
        m.rva = reinterpret_cast<uintptr_t>(addr) - reinterpret_cast<uintptr_t>(module);
    } catch (...) {
        m = ModuleAddress();
    }
    return m;
}

std::string ModuleAddressText(const void* addr) {
    try {
        const ModuleAddress m = ModuleOfAddress(addr);
        char buf[40];
        if (m.path == "?") {
            std::snprintf(buf, sizeof(buf), "? (%p)", addr);
            return buf;
        }
        std::snprintf(buf, sizeof(buf), "+0x%llX", static_cast<unsigned long long>(m.rva));
        return m.path + buf;
    } catch (...) {
        return "?";
    }
}

std::string ShortAddressText(const void* addr) {
    const std::string full = ModuleAddressText(addr);
    const size_t sep = full.find_last_of("\\/");
    return sep == std::string::npos ? full : full.substr(sep + 1);
}

bool IsWindowsModulePath(const std::wstring& path, const std::wstring& windowsDir) {
    std::wstring dir = windowsDir;
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    if (dir.empty() || path.size() <= dir.size() + 1) return false;
    // The folder itself, not just a name that starts like it ("C:\WindowsApps").
    if (_wcsnicmp(path.c_str(), dir.c_str(), dir.size()) != 0 || (path[dir.size()] != L'\\' && path[dir.size()] != L'/'))
        return false;
    // The GPU drivers' user-mode modules live in System32\DriverStore.
    std::wstring lower = path;
    for (wchar_t& c : lower) c = static_cast<wchar_t>(towlower(c));
    return lower.find(L"\\driverstore\\") == std::wstring::npos;
}

std::vector<LoadedModule> LoadedModules() {
    std::vector<LoadedModule> out;
    try {
        std::vector<HMODULE> mods(512);
        DWORD needed = 0;
        for (int attempt = 0; attempt < 2; ++attempt) {
            const DWORD bytes = static_cast<DWORD>(mods.size() * sizeof(HMODULE));
            if (!K32EnumProcessModulesEx(GetCurrentProcess(), mods.data(), bytes, &needed, LIST_MODULES_ALL)) return out;
            if (needed <= bytes) break;
            mods.resize(needed / sizeof(HMODULE) + 32);
        }
        const size_t count = std::min<size_t>(needed / sizeof(HMODULE), mods.size());
        for (size_t i = 0; i < count; ++i) {
            wchar_t path[1024];
            const DWORD n = GetModuleFileNameW(mods[i], path, static_cast<DWORD>(std::size(path)));
            if (n == 0) continue;  // unloaded meanwhile
            out.push_back({mods[i], std::wstring(path, std::min<DWORD>(n, static_cast<DWORD>(std::size(path))))});
        }
    } catch (...) {
        out.clear();
    }
    return out;
}

std::vector<std::string> NonWindowsModules() {
    std::vector<std::string> out;
    try {
        wchar_t winDir[MAX_PATH] = {};
        const UINT wn = GetWindowsDirectoryW(winDir, MAX_PATH);
        const std::wstring windows(winDir, wn < MAX_PATH ? wn : 0);
        for (const LoadedModule& m : LoadedModules()) {
            if (IsWindowsModulePath(m.path, windows)) continue;
            out.push_back(PointerText(m.module) + " " + ToUtf8(m.path.c_str(), static_cast<int>(m.path.size())));
        }
    } catch (...) {
    }
    return out;
}

std::string ToUtf8(const std::wstring& text) { return ToUtf8(text.c_str(), static_cast<int>(text.size())); }

std::wstring ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), w.data(), n);
    return w;
}

}  // namespace sc
