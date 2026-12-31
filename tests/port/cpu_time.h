/* The seconds this program has worked itself: how long a reader takes is told by them, however busy the computer is
 * (Windows' clock() counts the time on the wall, and a test that waited its turn for three seconds failed for it). */
#ifndef TESTS_PORT_CPU_TIME_H
#define TESTS_PORT_CPU_TIME_H

#ifdef _WIN32
#ifdef __cplusplus
extern "C" {
#endif
struct _FILETIME;
__declspec(dllimport) void* __stdcall GetCurrentProcess(void);
__declspec(dllimport) int __stdcall GetProcessTimes(void*, struct _FILETIME*, struct _FILETIME*, struct _FILETIME*, struct _FILETIME*);
#ifdef __cplusplus
}
#endif
static inline double cpuSeconds(void) {
    unsigned long long t[4] = {0, 0, 0, 0}; /* (begun, ended, in the system, its own: tenths of a microsecond) */
    GetProcessTimes(GetCurrentProcess(), (struct _FILETIME*)&t[0], (struct _FILETIME*)&t[1], (struct _FILETIME*)&t[2],
                    (struct _FILETIME*)&t[3]);
    return (double)(t[2] + t[3]) / 1e7;
}
#else
#include <time.h>
static inline double cpuSeconds(void) {
    return (double)clock() / CLOCKS_PER_SEC;
}
#endif

#endif
