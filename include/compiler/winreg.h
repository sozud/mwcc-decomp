#ifndef COMPILER_WINREG_H
#define COMPILER_WINREG_H

#include "compiler/win32.h"

#ifdef __cplusplus
extern "C" {
#endif

struct HKEY__ {
    int unused;
};
typedef struct HKEY__* HKEY;
typedef DWORD REGSAM;

#define HKEY_LOCAL_MACHINE ((HKEY)(ULONG_PTR)(LONG)0x80000002)
#define KEY_READ 0x20019
#define ERROR_SUCCESS 0L

__declspec(dllimport) LONG __stdcall RegCloseKey(HKEY hKey);
__declspec(dllimport) LONG __stdcall RegOpenKeyExA(
    HKEY hKey, LPCSTR lpSubKey, DWORD ulOptions, REGSAM samDesired, HKEY* phkResult
);
__declspec(dllimport) LONG __stdcall RegQueryValueExA(
    HKEY hKey,
    LPCSTR lpValueName,
    LPDWORD lpReserved,
    LPDWORD lpType,
    LPBYTE lpData,
    LPDWORD lpcbData
);

#ifdef __cplusplus
}
#endif

#endif
