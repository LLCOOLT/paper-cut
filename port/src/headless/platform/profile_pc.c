/* $TTYD_PROFILE=<file> (headless, Windows; the turbo work's profiler): a
 * sampling profiler of the game's thread. Every millisecond a helper thread
 * stops it, reads its instruction pointer and lets it go on; the file gets
 * "address count" lines (addresses at the executable's preferred base, for
 * llvm-symbolizer --obj=ttyd-<region>.exe), rewritten every two seconds, as
 * the game leaves with _Exit (no exit handlers). Off: nothing runs.
 * $TTYD_PROFILE_FRAMES=FROM-TO: samples only while the retrace count is in [FROM, TO) (one screen of a run, the
 * Start menu's page held still: its own cost, not the start's).
 * $TTYD_PROFILE_ALL=1: every thread of the process sampled, not the game's alone (Aurora's command processor and
 * render workers, the remake's loaders: a frame's cost that the game thread only waits for); each line of the
 * .chains file then starts with "t<thread id>", and <file>.threads names them (their descriptions, where set). */
#include "port/file_pc.h"
#include "port/platform.h"
#include <dolphin/vi.h>
#if defined(_WIN32) && !defined(_M_ARM64) /* (x64 thread contexts; ARM64: off) */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <tlhelp32.h>
#include <stdint.h>
#pragma comment(lib, "winmm")
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TABLE (1u << 18)
static unsigned long long sAddr[TABLE];
static unsigned sCount[TABLE];
static HANDLE sGame;
static char sPath[1024];
static unsigned long long sBias; /* preferred base - loaded base */
static DWORD sStart;

static void add(unsigned long long a) {
    unsigned h = (unsigned)((a * 0x9E3779B97F4A7C15ull) >> 46) & (TABLE - 1);
    while (sAddr[h] != 0 && sAddr[h] != a) {
        h = (h + 1) & (TABLE - 1);
    }
    sAddr[h] = a;
    sCount[h]++;
}

static void dump(void) {
    FILE* f = portFopen(sPath, "w");
    unsigned i;
    FILETIME c0, c1, k, u;
    if (f == NULL) {
        return;
    }
    /* the game thread's CPU time (a busy machine's wall time says little) */
    if (GetThreadTimes(sGame, &c0, &c1, &k, &u)) {
        const unsigned long long ku = ((unsigned long long)k.dwHighDateTime << 32 | k.dwLowDateTime) +
                                      ((unsigned long long)u.dwHighDateTime << 32 | u.dwLowDateTime);
        fprintf(f, "# frames %u cpu_ms %llu wall_ms %lu\n", (unsigned)VIGetRetraceCount(), ku / 10000,
                (unsigned long)(GetTickCount() - sStart));
    }
    for (i = 0; i < TABLE; i++) {
        HMODULE m;
        char name[MAX_PATH];
        if (sAddr[i] == 0) {
            continue;
        }
        /* the executable's at its preferred base; another module's by name and offset */
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               (LPCSTR)(uintptr_t)sAddr[i], &m) &&
            m != GetModuleHandleW(NULL) && GetModuleFileNameA(m, name, sizeof(name)) > 0) {
            const char* slash = strrchr(name, '\\');
            fprintf(f, "%s+0x%llx %u\n", slash != NULL ? slash + 1 : name,
                    sAddr[i] - (unsigned long long)(uintptr_t)m, sCount[i]);
        } else {
            fprintf(f, "0x%llx %u\n", sAddr[i] + sBias, sCount[i]);
        }
    }
    fclose(f);
}

/* each sample's call chain (the stack unwound while the thread is stopped):
 * <file>.chains, one line per sample, the executable's frames at its
 * preferred base, another module's as 0 */
#define CHAIN_DEPTH 16
#define CHAIN_MAX (1u << 17)
#define CHAIN_MAX_ALL (1u << 20) /* ($TTYD_PROFILE_ALL: every thread's samples) */
static unsigned sChainMax = CHAIN_MAX;
static unsigned long long (*sChains)[CHAIN_DEPTH];
static DWORD* sChainTid; /* ($TTYD_PROFILE_ALL) each sample's thread */
static unsigned sChainCount;

/* The modules' unwind tables (.pdata), read from their loaded images once at
 * the start: chain's lookup is this, never RtlLookupFunctionEntry, which takes
 * the loader's function-table lock, and the game thread may be stopped
 * holding it (a library loading): the sampler then waited on it forever. Each
 * module is pinned (never unloaded under the table); a frame in one loaded
 * later ends the chain there. */
#define UNWIND_MODULES 128
typedef struct UnwindModule {
    unsigned long long lo, hi;
    const RUNTIME_FUNCTION* table;
    DWORD count;
} UnwindModule;
static UnwindModule sModules[UNWIND_MODULES];
static int sModuleCount;
static unsigned long long sExeLo; /* the executable's loaded base */

static void addModule(HMODULE m) {
    const unsigned char* base = (const unsigned char*)m;
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    const IMAGE_NT_HEADERS* nt;
    const IMAGE_DATA_DIRECTORY* dir;
    HMODULE pinned;
    if (base == NULL || sModuleCount >= UNWIND_MODULES || dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return;
    }
    nt = (const IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXCEPTION) {
        return;
    }
    dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (dir->VirtualAddress == 0 || dir->Size < sizeof(RUNTIME_FUNCTION) ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (LPCWSTR)base, &pinned)) {
        return;
    }
    sModules[sModuleCount].lo = (unsigned long long)(uintptr_t)base;
    sModules[sModuleCount].hi = (unsigned long long)(uintptr_t)base + nt->OptionalHeader.SizeOfImage;
    sModules[sModuleCount].table = (const RUNTIME_FUNCTION*)(base + dir->VirtualAddress);
    sModules[sModuleCount].count = dir->Size / (DWORD)sizeof(RUNTIME_FUNCTION);
    sModuleCount++;
}

static void loadModules(void) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    MODULEENTRY32W e;
    if (snap == INVALID_HANDLE_VALUE) {
        addModule(GetModuleHandleW(NULL));
        return;
    }
    e.dwSize = sizeof(e);
    if (Module32FirstW(snap, &e)) {
        do {
            addModule(e.hModule);
        } while (Module32NextW(snap, &e));
    }
    CloseHandle(snap);
}

/* the module pc is in (NULL: none of those at the start) */
static const UnwindModule* moduleOf(DWORD64 pc) {
    int i;
    for (i = 0; i < sModuleCount; i++) {
        if (pc >= sModules[i].lo && pc < sModules[i].hi) {
            return &sModules[i];
        }
    }
    return NULL;
}

/* RtlLookupFunctionEntry's answer from m's table (no lock), or NULL (a leaf function) */
static PRUNTIME_FUNCTION lookupUnwind(const UnwindModule* m, DWORD64 pc, DWORD64* imageBase) {
    const DWORD rva = (DWORD)(pc - m->lo);
    DWORD lo = 0, hi = m->count;
    while (lo < hi) {
        const DWORD mid = lo + (hi - lo) / 2;
        const RUNTIME_FUNCTION* f = &m->table[mid];
        if (rva < f->BeginAddress) {
            hi = mid;
        } else if (rva >= f->EndAddress) {
            lo = mid + 1;
        } else {
            *imageBase = m->lo;
            /* (an entry that points at another, as the loader's lookup follows) */
            if (f->UnwindData & 1) {
                f = (const RUNTIME_FUNCTION*)(uintptr_t)(m->lo + (f->UnwindData & ~1u));
            }
            return (PRUNTIME_FUNCTION)f;
        }
    }
    return NULL;
}

static void chain(const CONTEXT* from, DWORD tid) {
    CONTEXT c = *from;
    const unsigned long long lo = sExeLo;
    int d;
    /* (no allocation and no lock here: the game thread may be stopped holding
     * the heap's lock, so sChains comes from portHeadlessProfileStart, or the
     * loader's, so the unwind tables are this file's own: lookupUnwind) */
    if (sChains == NULL || sChainCount >= sChainMax) {
        return;
    }
    if (sChainTid != NULL) {
        sChainTid[sChainCount] = tid;
    }
    for (d = 0; d < CHAIN_DEPTH && c.Rip != 0; d++) {
        DWORD64 imageBase;
        PRUNTIME_FUNCTION fn;
        PVOID handler;
        DWORD64 frame;
        const UnwindModule* m = moduleOf(c.Rip);
        sChains[sChainCount][d] = c.Rip >= lo && c.Rip < lo + 0x4000000 ? c.Rip + sBias : 1;
        if (m == NULL) {
            break; /* (a module loaded after the start, or not code: the chain ends there) */
        }
        fn = lookupUnwind(m, c.Rip, &imageBase);
        if (fn == NULL) {
            c.Rip = *(DWORD64*)(uintptr_t)c.Rsp; /* a leaf function: its return address on top */
            c.Rsp += 8;
        } else {
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, c.Rip, fn, &c, &handler, &frame, NULL);
        }
    }
    sChainCount++;
}

static void dumpChains(void) {
    char path[1100];
    FILE* f;
    unsigned i;
    int d;
    snprintf(path, sizeof(path), "%s.chains", sPath);
    if (sChains == NULL || (f = portFopen(path, "w")) == NULL) {
        return;
    }
    for (i = 0; i < sChainCount; i++) {
        if (sChainTid != NULL) {
            fprintf(f, "t%lu ", (unsigned long)sChainTid[i]);
        }
        for (d = 0; d < CHAIN_DEPTH && sChains[i][d] != 0; d++) {
            fprintf(f, d ? " %llx" : "%llx", sChains[i][d]);
        }
        fputc('\n', f);
    }
    fclose(f);
}

/* $TTYD_PROFILE_ALL: the process's threads (the sampler's own left out), looked up again every 2 s; and their names
 * into <file>.threads */
#define ALL_MAX 256
static HANDLE sAll[ALL_MAX];
static DWORD sAllTid[ALL_MAX];
static int sAllCount;

static void allThreads(void) {
    typedef HRESULT(WINAPI * DescFn)(HANDLE, PWSTR*);
    static DescFn sDesc;
    static int sDescLooked;
    const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    HANDLE snap;
    THREADENTRY32 e;
    char path[1100];
    FILE* f;
    int i;
    for (i = 0; i < sAllCount; i++) {
        CloseHandle(sAll[i]);
    }
    sAllCount = 0;
    if (!sDescLooked) {
        sDescLooked = 1;
        sDesc = (DescFn)(void*)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetThreadDescription");
    }
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return;
    }
    snprintf(path, sizeof(path), "%s.threads", sPath);
    f = portFopen(path, "w");
    e.dwSize = sizeof(e);
    if (Thread32First(snap, &e)) {
        do {
            HANDLE h;
            if (e.th32OwnerProcessID != pid || e.th32ThreadID == self || sAllCount >= ALL_MAX) {
                continue;
            }
            h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION |
                               THREAD_QUERY_LIMITED_INFORMATION, FALSE, e.th32ThreadID);
            if (h == NULL) {
                continue;
            }
            sAll[sAllCount] = h;
            sAllTid[sAllCount] = e.th32ThreadID;
            sAllCount++;
            if (f != NULL) {
                PWSTR name = NULL;
                FILETIME c0, c1, k, u;
                unsigned long long ms = 0;
                if (GetThreadTimes(h, &c0, &c1, &k, &u)) {
                    ms = (((unsigned long long)k.dwHighDateTime << 32 | k.dwLowDateTime) +
                          ((unsigned long long)u.dwHighDateTime << 32 | u.dwLowDateTime)) / 10000;
                }
                fprintf(f, "t%lu cpu_ms %llu %s", (unsigned long)e.th32ThreadID, ms,
                        GetThreadId(sGame) == e.th32ThreadID ? "game " : "");
                if (sDesc != NULL && SUCCEEDED(sDesc(h, &name)) && name != NULL) {
                    fprintf(f, "%ls", name);
                    LocalFree(name);
                }
                fputc('\n', f);
            }
        } while (Thread32Next(snap, &e));
    }
    if (f != NULL) {
        fclose(f);
    }
    CloseHandle(snap);
}

static DWORD WINAPI sampler(LPVOID unused) {
    DWORD last = GetTickCount();
    unsigned from = 0, to = 0xFFFFFFFFu;
    const char* frames = getenv("TTYD_PROFILE_FRAMES");
    (void)unused;
    if (frames != NULL && sscanf(frames, "%u-%u", &from, &to) < 1) {
        from = 0;
    }
    timeBeginPeriod(1);
    if (sChainTid != NULL) {
        allThreads();
    }
    for (;;) {
        _Alignas(16) CONTEXT c; /* (x64: GetThreadContext wants it aligned) */
        const unsigned now = (unsigned)VIGetRetraceCount();
        Sleep(1);
        if (sChainTid != NULL) {
            int i;
            for (i = 0; i < sAllCount && now >= from && now < to; i++) {
                if (SuspendThread(sAll[i]) == (DWORD)-1) {
                    continue;
                }
                c.ContextFlags = CONTEXT_FULL;
                if (GetThreadContext(sAll[i], &c)) {
                    if (sAllTid[i] == GetThreadId(sGame)) {
                        add(c.Rip);
                    }
                    chain(&c, sAllTid[i]);
                }
                ResumeThread(sAll[i]);
            }
        } else if (now >= from && now < to && SuspendThread(sGame) != (DWORD)-1) {
            c.ContextFlags = CONTEXT_FULL;
            if (GetThreadContext(sGame, &c)) {
                add(c.Rip);
                chain(&c, 0);
            }
            ResumeThread(sGame);
        }
        if (GetTickCount() - last >= 2000) {
            last = GetTickCount();
            dump();
            dumpChains();
            if (sChainTid != NULL) {
                allThreads();
            }
        }
    }
    return 0;
}

void portHeadlessProfileStart(void) {
    const char* path = getenv("TTYD_PROFILE");
    const unsigned char* base = (const unsigned char*)GetModuleHandleW(NULL);
    const IMAGE_NT_HEADERS* nt;
    if (path == NULL || path[0] == '\0') {
        return;
    }
    /* (the loader writes the loaded base into the image's own header: the file's says the preferred one) */
    {
        char exe[MAX_PATH];
        unsigned char head[4096];
        FILE* f;
        unsigned long long preferred = 0x140000000ull;
        if (GetModuleFileNameA(NULL, exe, sizeof(exe)) > 0 && (f = portFopen(exe, "rb")) != NULL) {
            if (fread(head, 1, sizeof(head), f) == sizeof(head)) {
                const LONG at = ((const IMAGE_DOS_HEADER*)head)->e_lfanew;
                if (at > 0 && at + (LONG)sizeof(IMAGE_NT_HEADERS) <= (LONG)sizeof(head)) {
                    nt = (const IMAGE_NT_HEADERS*)(head + at);
                    preferred = nt->OptionalHeader.ImageBase;
                }
            }
            fclose(f);
        }
        sBias = preferred - (unsigned long long)(uintptr_t)base;
    }
    snprintf(sPath, sizeof(sPath), "%s", path);
    if (getenv("TTYD_PROFILE_ALL") != NULL && getenv("TTYD_PROFILE_ALL")[0] == '1') {
        sChainMax = CHAIN_MAX_ALL;
        sChainTid = calloc(sChainMax, sizeof(*sChainTid));
    }
    sChains = calloc(sChainMax, sizeof(*sChains)); /* before any sample (see chain) */
    sExeLo = (unsigned long long)(uintptr_t)base;
    loadModules(); /* (the unwind tables, before any sample too) */
    sStart = GetTickCount();
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &sGame,
                    THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, 0);
    CreateThread(NULL, 0, sampler, NULL, 0, NULL);
}
#else
void portHeadlessProfileStart(void) {}
#endif
