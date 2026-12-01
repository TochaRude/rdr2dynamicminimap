#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

using KeyboardHandler = void(*)(DWORD key, WORD repeats, BYTE scanCode, BOOL isExtended, BOOL isWithAlt, BOOL wasDownBefore, BOOL isUpNow);

#ifdef _MSC_VER

// Deliberately declared with C++ linkage (no extern "C") so MSVC x64 symbol
// mangling matches ScriptHookRDR2.dll exports defined in ScriptHookRDR2.def.
#define SH_IMPORT __declspec(dllimport)

SH_IMPORT void keyboardHandlerRegister(KeyboardHandler handler);
SH_IMPORT void keyboardHandlerUnregister(KeyboardHandler handler);

SH_IMPORT void scriptRegister(HMODULE module, void(*LP_SCRIPT_MAIN)());
SH_IMPORT void scriptRegisterAdditionalThread(HMODULE module, void(*LP_SCRIPT_MAIN)());
SH_IMPORT void scriptUnregister(HMODULE module);

SH_IMPORT void scriptWait(DWORD time);

SH_IMPORT void nativeInit(UINT64 hash);
SH_IMPORT void nativePush64(UINT64 val);
SH_IMPORT PUINT64 nativeCall();

SH_IMPORT PUINT64 getGlobalPtr(int globalId);

#undef SH_IMPORT

#else

// On MinGW-w64, ScriptHookRDR2_mingw.def uses dlltool import aliasing (`==`)
// so these C symbols import the exact MSVC-mangled exports from ScriptHookRDR2.dll.
extern "C" {
__declspec(dllimport) void sh_keyboardHandlerRegister(KeyboardHandler handler);
__declspec(dllimport) void sh_keyboardHandlerUnregister(KeyboardHandler handler);
__declspec(dllimport) void sh_scriptRegister(HMODULE module, void(*LP_SCRIPT_MAIN)());
__declspec(dllimport) void sh_scriptRegisterAdditionalThread(HMODULE module, void(*LP_SCRIPT_MAIN)());
__declspec(dllimport) void sh_scriptUnregister(HMODULE module);
__declspec(dllimport) void sh_scriptWait(DWORD time);
__declspec(dllimport) void sh_nativeInit(UINT64 hash);
__declspec(dllimport) void sh_nativePush64(UINT64 val);
__declspec(dllimport) PUINT64 sh_nativeCall();
__declspec(dllimport) PUINT64 sh_getGlobalPtr(int globalId);
}

inline void keyboardHandlerRegister(KeyboardHandler handler) { sh_keyboardHandlerRegister(handler); }
inline void keyboardHandlerUnregister(KeyboardHandler handler) { sh_keyboardHandlerUnregister(handler); }
inline void scriptRegister(HMODULE module, void(*LP_SCRIPT_MAIN)()) { sh_scriptRegister(module, LP_SCRIPT_MAIN); }
inline void scriptRegisterAdditionalThread(HMODULE module, void(*LP_SCRIPT_MAIN)()) { sh_scriptRegisterAdditionalThread(module, LP_SCRIPT_MAIN); }
inline void scriptUnregister(HMODULE module) { sh_scriptUnregister(module); }
inline void scriptWait(DWORD time) { sh_scriptWait(time); }
inline void nativeInit(UINT64 hash) { sh_nativeInit(hash); }
inline void nativePush64(UINT64 val) { sh_nativePush64(val); }
inline PUINT64 nativeCall() { return sh_nativeCall(); }
inline PUINT64 getGlobalPtr(int globalId) { return sh_getGlobalPtr(globalId); }

#endif

inline void WAIT(DWORD time)
{
    scriptWait(time);
}

inline void TERMINATE()
{
    WAIT(MAXDWORD);
}
