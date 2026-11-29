/* Test-only FFVIIHook stand-in used by the isolated XInput forwarding probe. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
DWORD WINAPI XInputGetState(DWORD user,void *state) {(void)user;(void)state;return 0x1234;}
DWORD WINAPI XInputSetState(DWORD user,void *state) {(void)user;(void)state;return 0x5678;}
