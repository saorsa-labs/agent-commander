// Bringing this app to the front on Windows. That is allowed because the click that asks for it came to this program.
#include "desktop.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// What stands over the other apps is ours too, and never takes the keyboard. It is not what is looked for.
static BOOL CALLBACK look(HWND window, LPARAM found) {
    LONG_PTR kind = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) || (kind & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW))) return TRUE;
    *(HWND *)found = window;
    return FALSE;
}

void desktop_come(void) {
    HWND window = NULL;
    EnumThreadWindows(GetCurrentThreadId(), look, (LPARAM)&window);
    if (!window) return;
    if (IsIconic(window)) ShowWindow(window, SW_RESTORE);
    SetForegroundWindow(window);
}
