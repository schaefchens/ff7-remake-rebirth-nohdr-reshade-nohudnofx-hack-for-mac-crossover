#define WIN32_LEAN_AND_MEAN
#include <windows.h>
__declspec(dllimport) DWORD WINAPI XInputGetState(DWORD user, void *state);
__declspec(dllimport) DWORD WINAPI XInputSetState(DWORD user, void *vibration);
DWORD WINAPI proxy_XInputGetState(DWORD user, void *state) {return XInputGetState(user,state);}
DWORD WINAPI proxy_XInputSetState(DWORD user, void *vibration) {return XInputSetState(user,vibration);}
