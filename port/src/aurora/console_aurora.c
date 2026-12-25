/* The game programs (ttyd-us.exe and the other regions') are console programs, so stdout and stderr work in tests and
 * from a terminal. Started by Paper Cut.exe they get a hidden console (papercut_start.c: CREATE_NO_WINDOW). Started
 * by double click or by another launcher, Windows 11 24H2 on makes them none (port/windows/console.manifest). Older
 * Windows gives them a console window of their own, hidden here when this program is the only one in it (from a
 * terminal or a test run another program shares it, and it stays). That console is kept, not freed, so programs this
 * one starts (a restart, a crash report) don't each get a window of their own. Where an older Windows 11 opens consoles
 * in Windows Terminal, hiding doesn't reach the terminal's window; Paper Cut.exe's start opens none there either. */
#ifdef _WIN32
#include <windows.h>

void portHideOwnConsole(void);

void portHideOwnConsole(void) {
    DWORD pids[2];
    HWND window = GetConsoleWindow();
    if (window != NULL && GetConsoleProcessList(pids, 2) == 1) {
        ShowWindow(window, SW_HIDE);
    }
}
#else
void portHideOwnConsole(void);
void portHideOwnConsole(void) {}
#endif
