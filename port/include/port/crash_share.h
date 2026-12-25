#ifndef PORT_CRASH_SHARE_H
#define PORT_CRASH_SHARE_H

/* Windows: what the game shares with Paper Cut.exe (port/windows/papercut_start.c) for a crash its own handler
 * never sees. A fast fail (0xC0000409: a security check, std::terminate in a library with its own C runtime, a
 * driver's), heap corruption (0xC0000374) and a stack overflow the handler had no stack for end the process at
 * once: no exception filter or signal runs, so crash_report.txt was never written and the next start showed an
 * older run's report as the last crash (a 0.7.0 player's report held 0.5.0's). Paper Cut.exe waits for the game
 * anyway; it makes a named memory block (PORT_CRASH_SHARE_NAME, its own process id) before the start, each game
 * program of the folder takes a slot there by its process id (crash_pc.c) and keeps in it where its report goes,
 * its version and build, where the game was and its last log lines. A game that ends with an exception status
 * and no report of its own (reported 0) and that didn't end on purpose (quitting 0) gets a report written from
 * the slot by Paper Cut.exe, in the same place and the same form, so the next start offers it as any crash.
 *
 * Plain C and Windows types only: papercut_start.c includes it without the game's headers. */

#define PORT_CRASH_SHARE_NAME L"Local\\PaperCutCrash-%lu"
#define PORT_CRASH_SHARE_MAGIC 0x50435331L /* "PCS1" */
#define PORT_CRASH_SHARE_SLOTS 8
#define PORT_CRASH_SHARE_LINES 24
#define PORT_CRASH_SHARE_LINE 240

typedef struct {
    volatile long pid;      /* the game's process id; 0 a free slot */
    volatile long reported; /* its own report written this run (crash_pc.c's reportBegin) */
    volatile long quitting; /* ending on purpose (portCrashQuitStarted) */
    volatile long next;     /* the log ring's next line (a count: next % PORT_CRASH_SHARE_LINES) */
    unsigned short path[1024]; /* crash_report.txt, UTF-16 (wchar_t on Windows) */
    char version[200];         /* "Paper Cut: 0.7.1 (Windows x86_64, Aurora)\n" */
    char build[160];           /* "version: US (G8ME01), built <date> <time>" */
    char context[200];         /* where the game was (portCrashSetContext) */
    char gpu[160];
    char log[PORT_CRASH_SHARE_LINES][PORT_CRASH_SHARE_LINE];
} PortCrashShareSlot;

typedef struct {
    volatile long magic;
    volatile long size;
    PortCrashShareSlot slot[PORT_CRASH_SHARE_SLOTS];
} PortCrashShare;

#endif
