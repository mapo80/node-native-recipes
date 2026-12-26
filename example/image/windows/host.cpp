// The import library names node.exe. A packaged application usually has another name.
// Answer the delay loader with the module of the running process.
#include <windows.h>
#include <delayimp.h>
#include <cstring>

static FARPROC WINAPI useHost(unsigned event, DelayLoadInfo *info) {
    if (event != dliNotePreLoadLibrary || _stricmp(info->szDll, "node.exe") != 0) return nullptr;
    return reinterpret_cast<FARPROC>(GetModuleHandleW(nullptr));
}

extern "C" {
#ifdef _MSC_VER
const PfnDliHook __pfnDliNotifyHook2 = useHost;
#else
PfnDliHook __pfnDliNotifyHook2 = useHost;
#endif
}
