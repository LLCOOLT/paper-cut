/* Paper Cut.exe: what the player starts on Windows. It starts the US build
 * (ttyd-us.exe, beside it) with the same arguments; that one shows the
 * launcher (port/settings/launcher_ui.cpp), which starts the build of the
 * disc's version (ttyd-jp.exe, ttyd-us.exe, ttyd-eu.exe). The builds keep
 * those names: code mods are linked against them.
 *
 * It waits for that start: one that the graphics driver ended while a graphics
 * API started (exit code PORT_EXIT_GPU_START, port/include/port/gpu_start.h) is
 * started again, and passes that API over; when every API has, a plain message
 * says what to do (a player's 2020 Intel driver crashed in Direct3D 12, so
 * nothing ever opened).
 *
 * A launcher that started Paper Cut.exe (RecompLauncher) watches this process alone and reads any status but 0 as
 * a crash (a RecompLauncher player: every quit counted as one). So:
 *  - it waits for every Paper Cut program started under it (a job object; the game's own programs ttyd-us/jp/eu.exe of this folder only, not a
 *    helper or a browser a page opened): a handover (the launcher's Play of another version, a restart, an update, the
 *    other-region start) keeps it running until the program handed to ends, as such a launcher expects; ended from
 *    outside (RecompLauncher's Close game ends this process only), the game sees it ($TTYD_STARTER_PID,
 *    quit_aurora.c) and quits as its window's close does: quick resume's save, and no "closed unexpectedly" at
 *    the next start, which ending the game at once (the job's kill on close) gave;
 *  - a quit on purpose (the window's close, Alt+F4, the Start menu's or the launcher's Quit, Windows ending the
 *    session) sets the event named in $TTYD_QUIT_EVENT first thing (port/include/port/quit.h: portQuitEventSet), so
 *    the status is 0 then, whatever the teardown after it does (a driver's fast fail on the way out, which no
 *    handler in the game sees); a handover clears it again. Else the status is the last one that wasn't 0 (a
 *    crash's, though the crash's message box ended with 0 after it), or 0.
 *
 * First of all it finishes an update that was cut off while its files were put in place (a power cut): the game's own
 * program or a library it needs may be the one missing then (port/include/port/update_moves.h). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>

#define PORT_GPU_START_EXIT_ONLY
#include "../include/port/gpu_start.h"
#include "../include/port/crash_share.h"
#include "../include/port/update_moves.h"

#ifndef PORT_VERSION
#define PORT_VERSION "dev" /* (CMakeLists.txt: the release's) */
#endif

/* Direct3D 12, Vulkan, Direct3D 11: a start each, then the message */
#define GPU_START_TRIES 3

/* programs of this folder waited for at once in one start (the game, the low-address start's own child, handovers;
   an ended one's slot is used again) */
#define TRACKED_MAX 64

static wchar_t sFolder[32768];
static HANDLE sQuitEvent;

/* a process's program is the game of this folder: ttyd-us.exe, ttyd-jp.exe or ttyd-eu.exe (a helper program that
 * lingers after the game must not keep this process, and so a launcher's view of it, alive) */
static BOOL fromThisFolder(HANDLE process) {
    static wchar_t path[32768];
    static const wchar_t* const games[] = {L"ttyd-us.exe", L"ttyd-jp.exe", L"ttyd-eu.exe"};
    DWORD n = (DWORD)(sizeof(path) / sizeof(path[0]));
    const size_t len = wcslen(sFolder);
    size_t i;
    if (!QueryFullProcessImageNameW(process, 0, path, &n)) {
        return FALSE;
    }
    if (n < len || CompareStringOrdinal(path, (int)len, sFolder, (int)len, TRUE) != CSTR_EQUAL) {
        return FALSE;
    }
    for (i = 0; i < sizeof(games) / sizeof(games[0]); i++) {
        const int gl = (int)wcslen(games[i]);
        if ((int)n == (int)len + gl && CompareStringOrdinal(path + len, gl, games[i], gl, TRUE) == CSTR_EQUAL) {
            return TRUE;
        }
    }
    return FALSE;
}

/* this process's standard handles, when it was given any (a pipe or a file: RecompLauncher's setup step, --prepare,
 * reads the game's "progress" and "wrong-input" lines from stdout), handed on to the game it starts; a start from
 * Explorer has none, and nothing changes then. TRUE when there are some (the game then inherits them) */
static BOOL passStdHandles(STARTUPINFOW* si) {
    static const DWORD kinds[] = {STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE};
    HANDLE got[3];
    BOOL any = FALSE;
    int i;
    for (i = 0; i < 3; i++) {
        got[i] = GetStdHandle(kinds[i]);
        if (got[i] == INVALID_HANDLE_VALUE || got[i] == NULL || GetFileType(got[i]) == FILE_TYPE_UNKNOWN) {
            got[i] = NULL;
            continue;
        }
        SetHandleInformation(got[i], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
        any = any || i > 0;
    }
    if (!any) {
        return FALSE;
    }
    si->dwFlags |= STARTF_USESTDHANDLES;
    si->hStdInput = got[0];
    si->hStdOutput = got[1];
    si->hStdError = got[2];
    return TRUE;
}

static BOOL quitOnPurpose(void) {
    return sQuitEvent != NULL && WaitForSingleObject(sQuitEvent, 0) == WAIT_OBJECT_0;
}

/* The game's crash details (port/include/port/crash_share.h): a game that ended with an exception's status and no
 * report of its own (a fast fail, heap corruption: nothing in it ran) gets one written here, where its own would
 * have gone, so the next start offers it as the last crash instead of an older run's. */
static PortCrashShare* sShare;

static void shareMake(void) {
    wchar_t name[64];
    HANDLE map;
    swprintf(name, sizeof(name) / sizeof(name[0]), PORT_CRASH_SHARE_NAME, (unsigned long)GetCurrentProcessId());
    map = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, (DWORD)sizeof(PortCrashShare), name);
    if (map == NULL) {
        return;
    }
    /* (the handle stays open for this process's life: the block lives while it does) */
    sShare = (PortCrashShare*)MapViewOfFile(map, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(PortCrashShare));
    if (sShare != NULL) {
        ZeroMemory(sShare, sizeof(*sShare));
        sShare->size = (long)sizeof(PortCrashShare);
        sShare->magic = PORT_CRASH_SHARE_MAGIC;
    }
}

static void putText(HANDLE f, const char* text) {
    DWORD n = 0, written;
    while (text[n] != '\0') {
        n++;
    }
    if (n > 0) {
        WriteFile(f, text, n, &written, NULL);
    }
}

/* the kind of end a status is, in the report's words */
static const char* statusWhat(DWORD code) {
    switch (code) {
    case 0xC0000409u:
        return "a fast fail (a security check, or a library or driver ending the game at once)";
    case 0xC0000374u:
        return "heap corruption";
    case 0xC00000FDu:
        return "a stack overflow";
    case 0xC0000005u:
        return "an access violation";
    case 0xC0000602u:
        return "a fail-fast exception";
    case 0xC000001Du:
        return "an illegal instruction";
    default:
        return "an exception";
    }
}

static void shareReport(DWORD pid, DWORD code) {
    PortCrashShareSlot* slot = NULL;
    int i;
    if (sShare == NULL) {
        return;
    }
    for (i = 0; i < PORT_CRASH_SHARE_SLOTS; i++) {
        if ((DWORD)sShare->slot[i].pid == pid) {
            slot = &sShare->slot[i];
            break;
        }
    }
    if (slot == NULL) {
        return;
    }
    /* an exception's status (0xC...), not a status the game ended with itself, nor a crash it reported, nor one in
       a quit on purpose's teardown */
    if ((code & 0xF0000000u) == 0xC0000000u && code != PORT_EXIT_GPU_START && !slot->reported && !slot->quitting &&
        !quitOnPurpose() && slot->path[0] != 0) {
        HANDLE f = CreateFileW((const wchar_t*)slot->path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            char line[400];
            const long next = slot->next;
            long k, first = next > PORT_CRASH_SHARE_LINES ? next - PORT_CRASH_SHARE_LINES : 0;
            slot->version[sizeof(slot->version) - 1] = '\0';
            slot->build[sizeof(slot->build) - 1] = '\0';
            slot->context[sizeof(slot->context) - 1] = '\0';
            slot->gpu[sizeof(slot->gpu) - 1] = '\0';
            putText(f, slot->version);
            putText(f, "Paper Cut crash report\n");
            putText(f, slot->build);
            putText(f, "\ngame: ");
            putText(f, slot->context[0] != '\0' ? slot->context : "?");
            putText(f, "\n");
            if (slot->gpu[0] != '\0') {
                putText(f, "gpu: ");
                putText(f, slot->gpu);
                putText(f, "\n");
            }
            putText(f, "written by: Paper Cut.exe (the game ended before its own crash report could be written)\n");
            wsprintfA(line, "\n*** crash: the game ended with status 0x%08lx, %s; where in the game isn't known\n",
                      (unsigned long)code, statusWhat(code));
            putText(f, line);
            if (next > 0) {
                putText(f, "\nlast log lines:\n");
                for (k = first; k < next; k++) {
                    char* l = slot->log[(unsigned long)k % PORT_CRASH_SHARE_LINES];
                    l[PORT_CRASH_SHARE_LINE - 1] = '\0';
                    putText(f, l);
                    putText(f, "\n");
                }
            }
            FlushFileBuffers(f);
            CloseHandle(f);
        }
    }
    ZeroMemory(slot, sizeof(*slot)); /* (the pid's slot free for the next program) */
}

/* a tracked program ended: its status kept when it isn't 0 */
static void ended(HANDLE* handle, DWORD pid, DWORD* failed) {
    DWORD code = 0;
    WaitForSingleObject(*handle, INFINITE);
    if (GetExitCodeProcess(*handle, &code) && code != 0) {
        *failed = code;
    }
    shareReport(pid, code);
    CloseHandle(*handle);
    *handle = NULL;
}

/* the start's program and every program of this folder started under it, waited for to the last; the status as
 * above. *started FALSE when the program couldn't be started at all. */
static DWORD runTracked(const wchar_t* exe, wchar_t* line, BOOL* started) {
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    JOBOBJECT_ASSOCIATE_COMPLETION_PORT link;
    HANDLE job, port = NULL;
    HANDLE handles[TRACKED_MAX];
    DWORD pids[TRACKED_MAX];
    DWORD failed = 0;
    BOOL inherit;
    int count, alive, i;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    inherit = passStdHandles(&si);
    *started = FALSE;
    if (sQuitEvent != NULL) {
        ResetEvent(sQuitEvent);
    }
    job = CreateJobObjectW(NULL, NULL);
    if (job != NULL) {
        port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
        link.CompletionKey = job;
        link.CompletionPort = port;
        if (port == NULL ||
            !SetInformationJobObject(job, JobObjectAssociateCompletionPortInformation, &link, sizeof(link))) {
            CloseHandle(job);
            job = NULL;
        }
    }
    if (!CreateProcessW(exe, line, NULL, NULL, inherit, CREATE_SUSPENDED | CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        if (job != NULL) {
            CloseHandle(job);
        }
        if (port != NULL) {
            CloseHandle(port);
        }
        return 1;
    }
    *started = TRUE;
    if (job == NULL || !AssignProcessToJobObject(job, pi.hProcess)) {
        /* (not allowed here: the start's program alone, as before). Started again without $TTYD_STARTER_PID: this
           process ends with the start's program then, though a handover's program runs on, which must not quit */
        if (job != NULL) {
            CloseHandle(job);
            job = NULL;
        }
        TerminateProcess(pi.hProcess, 0);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        SetEnvironmentVariableW(L"TTYD_STARTER_PID", NULL);
        if (!CreateProcessW(exe, line, NULL, NULL, inherit, CREATE_SUSPENDED | CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            *started = FALSE;
            if (port != NULL) {
                CloseHandle(port);
            }
            return 1;
        }
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    handles[0] = pi.hProcess;
    pids[0] = pi.dwProcessId;
    count = alive = 1;
    /* the job's news, in order: a program started (always before its starter's end, so no handover is missed), a
       program ended; until the last program of this folder has */
    while (job != NULL && alive > 0) {
        DWORD msg = 0, pid;
        ULONG_PTR key = 0;
        LPOVERLAPPED data = NULL;
        if (!GetQueuedCompletionStatus(port, &msg, &key, &data, INFINITE)) {
            break;
        }
        pid = (DWORD)(ULONG_PTR)data;
        if (msg == JOB_OBJECT_MSG_NEW_PROCESS && alive < TRACKED_MAX) {
            HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (h != NULL && fromThisFolder(h)) {
                /* an ended program's slot taken again (a long session's handovers: never more than TRACKED_MAX
                   running at once, however many came and went) */
                int slot = count;
                for (i = 0; i < count; i++) {
                    if (handles[i] == NULL) {
                        slot = i;
                        break;
                    }
                }
                handles[slot] = h;
                pids[slot] = pid;
                if (slot == count) {
                    count++;
                }
                alive++;
            } else if (h != NULL) {
                CloseHandle(h);
            }
        } else if (msg == JOB_OBJECT_MSG_EXIT_PROCESS || msg == JOB_OBJECT_MSG_ABNORMAL_EXIT_PROCESS) {
            for (i = 0; i < count; i++) {
                if (pids[i] == pid && handles[i] != NULL) {
                    ended(&handles[i], pids[i], &failed);
                    alive--;
                    break;
                }
            }
        } else if (msg == JOB_OBJECT_MSG_ACTIVE_PROCESS_ZERO) {
            break;
        }
    }
    for (i = 0; i < count; i++) {
        if (handles[i] != NULL) {
            ended(&handles[i], pids[i], &failed); /* (no job, or its news stopped: waited for as before) */
        }
    }
    if (job != NULL) {
        CloseHandle(job);
    }
    if (port != NULL) {
        CloseHandle(port);
    }
    return quitOnPurpose() ? 0 : failed;
}

/* an update's moves that were cut off, gone on with or taken back (update_install.cpp does the rest: the game's next step
 * is the first start of what is in place now). Nothing without update/moving, nor under RecompLauncher, which installs
 * the game itself */
static void finishUpdate(void) {
    static wchar_t root[PUM_PATH], dir[PUM_PATH], list[PUM_PATH];
    wchar_t launcher[4];
    PumLock lock;
    DWORD marks;
    int moved;
    const size_t n = wcslen(sFolder); /* (with its last backslash) */
    if (n < 2 || n >= PUM_PATH ||
        (GetEnvironmentVariableW(L"RECOMPLAUNCHER", launcher, 4) == 1 && launcher[0] == L'1')) {
        return;
    }
    wcscpy(root, sFolder);
    root[n - 1] = L'\0';
    if (!pumJoin(dir, root, "update", NULL) || !pumJoin(list, dir, "moving", NULL)) {
        return;
    }
    marks = GetFileAttributesW(dir);
    if (marks == INVALID_FILE_ATTRIBUTES || (marks & FILE_ATTRIBUTE_REPARSE_POINT) != 0 || !pumThere(list) ||
        portUpdateLock(dir, &lock) != 1) {
        return;
    }
    portUpdateMoves(dir, root, PORT_VERSION, &moved);
    portUpdateUnlock(lock);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR args, int show) {
    static wchar_t exe[32768], line[32768];
    wchar_t* slash;
    wchar_t name[64];
    DWORD code = 0;
    BOOL started;
    int tries;
    DWORD n = GetModuleFileNameW(NULL, exe, (DWORD)(sizeof(exe) / sizeof(exe[0])));
    (void)instance, (void)previous, (void)show;
    if (n == 0 || n >= sizeof(exe) / sizeof(exe[0])) {
        return 1;
    }
    slash = wcsrchr(exe, L'\\');
    if (slash == NULL) {
        return 1;
    }
    slash[1] = L'\0';
    if (wcslen(exe) + 16 >= sizeof(exe) / sizeof(exe[0])) {
        return 1;
    }
    wcscpy(sFolder, exe);
    finishUpdate();
    wcscat(exe, L"ttyd-us.exe");
    shareMake(); /* (before the first start: each game program takes its slot as it starts) */
    /* the clean quit's event, by name for every program started under this one (port/include/port/quit.h) */
    swprintf(name, sizeof(name) / sizeof(name[0]), L"Local\\PaperCutQuit-%lu", (unsigned long)GetCurrentProcessId());
    sQuitEvent = CreateEventW(NULL, TRUE, FALSE, name);
    if (sQuitEvent != NULL) {
        SetEnvironmentVariableW(L"TTYD_QUIT_EVENT", name);
    }
    /* this process, for the game to quit with should it be ended from outside (quit_aurora.c) */
    swprintf(name, sizeof(name) / sizeof(name[0]), L"%lu", (unsigned long)GetCurrentProcessId());
    SetEnvironmentVariableW(L"TTYD_STARTER_PID", name);
    /* (the game knows this starts it again after a crash while an API starts: no message box for those but the
       last, below; port/include/port/boot_fail.h) */
    SetEnvironmentVariableW(L"TTYD_START_TRIES", L"1");
    for (tries = 0; tries < GPU_START_TRIES; tries++) {
        swprintf(line, sizeof(line) / sizeof(line[0]), L"\"%ls\" %ls", exe, args != NULL ? args : L"");
        code = runTracked(exe, line, &started);
        if (!started) {
            MessageBoxW(NULL,
                        L"Paper Cut could not start ttyd-us.exe. It should be in the same folder as Paper Cut.exe.",
                        L"Paper Cut", MB_OK | MB_ICONERROR);
            return (int)PORT_EXIT_GAME_MISSING; /* (its own status for a launcher's exit_codes: recomplauncher.json) */
        }
        if (code != PORT_EXIT_GPU_START) {
            return (int)code;
        }
    }
    /* every API ended it: the game's own message box (port/include/port/boot_fail.h: translated, Try Safe graphics,
       the log folder, where to get help), shown by it with no window or GPU */
    SetEnvironmentVariableW(L"TTYD_START_TRIES", NULL);
    swprintf(line, sizeof(line) / sizeof(line[0]), L"\"%ls\" --boot-fail gpu-all", exe);
    /* waited for as a start is (runTracked): the box's own status once closed (PORT_EXIT_BOOT_FAIL), or, when its Try
       Safe graphics starts the game again, that game's, as for any handover */
    code = runTracked(exe, line, &started);
    if (started) {
        return (int)code;
    }
    MessageBoxW(NULL,
                L"Paper Cut could not start its graphics: the graphics driver stopped it each time (with Direct3D 12, "
                L"Vulkan and Direct3D 11).\n\n"
                L"Update your graphics driver from the maker of your graphics card or PC (Intel, AMD, NVIDIA), then "
                L"start Paper Cut again. If it still closes, please report it with last_crash.txt from the ttyd "
                L"folder in %APPDATA%.",
                L"Paper Cut", MB_OK | MB_ICONERROR);
    return PORT_EXIT_BOOT_FAIL;
}
