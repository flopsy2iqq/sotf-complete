// The game's hid.dll. DllMain runs under the loader lock at process start, so
// it only starts one thread; everything else happens in core/host.cpp.
#include <windows.h>

#include "core/host.h"

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID /*reserved*/) {
    if (reason == DLL_PROCESS_ATTACH) sc::host::Start(module);
    // Nothing on DLL_PROCESS_DETACH: the module stays until the process ends.
    return TRUE;
}
