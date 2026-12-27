#include "compat.h"

#include <windows.h>

#include "diag_util.h"

namespace sc::compat {
namespace {

std::vector<std::string> g_mods;
std::vector<std::string> g_normalized;
bool g_dlssg = false;

void Add(const std::string& file) {
    for (const std::string& known : g_mods)
        if (known == file) return;
    g_mods.push_back(file);
    g_normalized.push_back(Normalize(file));
}

void AddFolder(const std::wstring& dir, bool folders) {
    WIN32_FIND_DATAW found;
    const HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring name = found.cFileName;
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            // RedLoader keeps a mod's assets in a folder of its name; a mod may
            // also sit in one.
            if (folders && name != L"." && name != L"..") AddFolder(dir + L"\\" + name, false);
        } else if (name.size() > 4 && _wcsicmp(name.c_str() + name.size() - 4, L".dll") == 0) {
            Add(ToUtf8(name));
        }
    } while (FindNextFileW(h, &found));
    FindClose(h);
}

}  // namespace

std::string Normalize(const std::string& fileName) {
    std::string out;
    std::string s = fileName;
    if (s.size() > 4 && _stricmp(s.c_str() + s.size() - 4, ".dll") == 0) s.resize(s.size() - 4);
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c != ' ' && c != '.' && c != '-' && c != '_') out += c;
    }
    return out;
}

void Detect(const std::wstring& gameDir) {
    g_mods.clear();
    g_normalized.clear();
    AddFolder(gameDir + L"\\Mods", true);
    // It is the game's dxgi.dll and keeps its files in a folder of its name.
    g_dlssg = GetFileAttributesW((gameDir + L"\\sotf-dlssg").c_str()) != INVALID_FILE_ATTRIBUTES &&
              GetModuleHandleW((gameDir + L"\\dxgi.dll").c_str()) != nullptr;
}

bool Loaded(const char* name) {
    for (const std::string& mod : g_normalized)
        if (mod.find(name) != std::string::npos) return true;
    return false;
}

const std::vector<std::string>& Mods() { return g_mods; }

bool SotfDlssgLoaded() { return g_dlssg; }
void SetSotfDlssgForTest(bool loaded) { g_dlssg = loaded; }

void SetModsForTest(std::vector<std::string> files) {
    g_mods.clear();
    g_normalized.clear();
    for (const std::string& f : files) Add(f);
}

}  // namespace sc::compat
