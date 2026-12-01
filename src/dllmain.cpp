#include "Script.h"
#include "../sdk/main.h"

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hModule);
        SetModModuleHandle(hModule);
        keyboardHandlerRegister(OnKeyboardMessage);
        scriptRegister(hModule, ScriptMain);
        break;

    case DLL_PROCESS_DETACH:
        keyboardHandlerUnregister(OnKeyboardMessage);
        scriptUnregister(hModule);
        break;
    }
    return TRUE;
}
