// Writes the default sotf-complete.ini: sc_write_ini <path>. The build runs it.
#include <cstdio>
#include <string>

#include "core/settings.h"

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) {
        std::fputs("usage: sc_write_ini <path>\n", stderr);
        return 1;
    }
    const std::string text = sc::settings::DefaultIni();
    FILE* f = nullptr;
    if (_wfopen_s(&f, argv[1], L"wb") != 0 || !f) {
        std::fwprintf(stderr, L"sc_write_ini: cannot write %s\n", argv[1]);
        return 1;
    }
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    return std::fclose(f) == 0 && ok ? 0 : 1;
}
