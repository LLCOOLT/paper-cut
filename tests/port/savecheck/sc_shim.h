/* The save checker (tools/port/savecheck.py): included ahead of every file of the game it compiles. The C
 * library's file, heap, clock and print calls go to the checker's own (sc_world.cpp): a disk in memory, a heap
 * that is thrown away with the program, a clock that stands still between frames. Nothing else is changed. */
#pragma once
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <wchar.h>
#ifdef __cplusplus
/* (every standard header the C++ files use, before the names below are taken) */
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <climits>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
extern "C" {
#endif
FILE* sc_fopen(const char* path, const char* mode);
int sc_fclose(FILE* f);
size_t sc_fread(void* p, size_t size, size_t n, FILE* f);
size_t sc_fwrite(const void* p, size_t size, size_t n, FILE* f);
char* sc_fgets(char* out, int n, FILE* f);
int sc_fgetc(FILE* f);
int sc_fputs(const char* s, FILE* f);
int sc_fputc(int c, FILE* f);
int sc_puts(const char* s);
int sc_putchar(int c);
int sc_fseek(FILE* f, long at, int whence);
long sc_ftell(FILE* f);
int sc_fflush(FILE* f);
int sc_ferror(FILE* f);
int sc_feof(FILE* f);
int sc_fileno(FILE* f);
int sc_commit(int fd);
int sc_remove(const char* path);
int sc_rename(const char* from, const char* to);
int sc_printf(const char* fmt, ...);
int sc_vprintf(const char* fmt, va_list ap);
int sc_fprintf(FILE* f, const char* fmt, ...);
int sc_vfprintf(FILE* f, const char* fmt, va_list ap);
int sc_fscanf(FILE* f, const char* fmt, ...);
void* sc_malloc(size_t n);
void* sc_calloc(size_t n, size_t size);
void* sc_realloc(void* p, size_t n);
void sc_free(void* p);
char* sc_strdup(const char* s);
char* sc_getenv(const char* name);
time_t sc_time(time_t* out);
int sc_timespec_get(struct timespec* ts, int base);
int sc_rand(void);
void sc_srand(unsigned seed);
#ifdef __cplusplus
}
namespace std {
using ::sc_calloc;
using ::sc_fclose;
using ::sc_feof;
using ::sc_ferror;
using ::sc_fflush;
using ::sc_fgetc;
using ::sc_fgets;
using ::sc_fopen;
using ::sc_fprintf;
using ::sc_fputc;
using ::sc_fputs;
using ::sc_fread;
using ::sc_free;
using ::sc_fscanf;
using ::sc_fseek;
using ::sc_ftell;
using ::sc_fwrite;
using ::sc_getenv;
using ::sc_malloc;
using ::sc_printf;
using ::sc_putchar;
using ::sc_puts;
using ::sc_rand;
using ::sc_realloc;
using ::sc_remove;
using ::sc_rename;
using ::sc_srand;
using ::sc_time;
using ::sc_vfprintf;
using ::sc_vprintf;
} // namespace std
#endif
#define fopen sc_fopen
#define fclose sc_fclose
#define fread sc_fread
#define fwrite sc_fwrite
#define fgets sc_fgets
#define fgetc sc_fgetc
#define fputs sc_fputs
#define fputc sc_fputc
#define puts sc_puts
#undef putchar
#define putchar sc_putchar
#define fseek sc_fseek
#define ftell sc_ftell
#define fflush sc_fflush
#undef ferror
#define ferror sc_ferror
#undef feof
#define feof sc_feof
#define fileno sc_fileno
#define _fileno sc_fileno
#define _commit sc_commit
#ifndef __cplusplus /* (std::remove is the algorithm too; the C++ files use SDL's calls) */
#define remove(p) sc_remove(p)
#define rename(a, b) sc_rename(a, b)
#endif
#define printf sc_printf
#define vprintf sc_vprintf
#define fprintf sc_fprintf
#define vfprintf sc_vfprintf
#define fscanf sc_fscanf
#define malloc sc_malloc
#define calloc sc_calloc
#define realloc sc_realloc
#define free sc_free
#define strdup sc_strdup
#define _strdup sc_strdup
#define getenv sc_getenv
#define time(p) sc_time(p)
#define timespec_get sc_timespec_get
#define rand sc_rand
#define srand sc_srand
