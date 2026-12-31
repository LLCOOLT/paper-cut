// The save checker's world for the game's code: the C library's and SDL's files on a disk in memory, a heap that goes
// with the program, a clock that only the search moves (sc_shim.h names them for the game's files).
#define SC_LIBRARY 1
#include "sc_host.h"
#include "port/file_pc.h"
#include <SDL3/SDL.h>
#include <windows.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <new>
#include <string>
/* (told by the search: where, and by which order) */
#define abort() (*(volatile int*)16 = 1)

// --- the search's side (kept out of the program's own memory: its section isn't copied) ---
#pragma section("schost", read, write)
#define HOST __attribute__((section("schost")))
HOST static ScDisk sDisk = {};
HOST static long long sNow = 1;
extern "C" {
HOST jmp_buf gScDead = {};
HOST int gScLog = 0;
}
HOST static int sDying = 0;

static const long long kEpoch = 1767225600000LL; // 2026-01-01, ms

[[noreturn]] static void die() {
  sDying = 1;
  reinterpret_cast<_JUMP_BUFFER*>(gScDead)->Frame = 0; // (no unwinding: the program is simply gone)
  longjmp(gScDead, 1);
}
static int answered(int r) {
  if (r == SC_DEAD) {
    die();
  }
  return r;
}

extern "C" SC_API void sc_set_disk(const ScDisk* d) {
  sDisk = *d;
  gScLog = d->log != nullptr;
}
extern "C" SC_API void sc_set_clock(long long ms) { sNow = ms; }
extern "C" long long sc_now(void) { return sNow; }

// --- the heap: at one fixed place, so every run's memory is the same ---
// (a place of its own for each library, by where it was linked to: two are loaded at once with --old)
extern "C" const char __ImageBase;
#define HEAP_BASE reinterpret_cast<unsigned char*>(0x300000000000ull + reinterpret_cast<uintptr_t>(&__ImageBase))
#define HEAP_CAP (64u << 20)
static size_t sHeapTop;
static void* sFree[28]; // by size: 16 << i
struct Head {
  size_t size;
  size_t kind;
};
extern "C" void* sc_malloc(size_t n) {
  int k = 0;
  while ((size_t(16) << k) < n) {
    k++;
  }
  const size_t size = size_t(16) << k;
  if (sFree[k] != nullptr) {
    void* p = sFree[k];
    sFree[k] = *static_cast<void**>(p);
    memset(p, 0, sizeof(void*));
    reinterpret_cast<Head*>(static_cast<unsigned char*>(p) - sizeof(Head))->size = n;
    return p;
  }
  if (sHeapTop == 0) {
    // (kept if there already: the program started again)
    VirtualAlloc(HEAP_BASE, HEAP_CAP, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
  }
  if (sHeapTop + size + sizeof(Head) > HEAP_CAP) {
    fprintf(stderr, "savecheck: the game's heap is full\n");
    abort();
  }
  Head* h = reinterpret_cast<Head*>(HEAP_BASE + sHeapTop);
  sHeapTop += size + sizeof(Head);
  h->size = n;
  h->kind = size_t(k);
  memset(h + 1, 0, size);
  return h + 1;
}
extern "C" void sc_free(void* p) {
  if (p == nullptr) {
    return;
  }
  Head* h = reinterpret_cast<Head*>(static_cast<unsigned char*>(p) - sizeof(Head));
  memset(p, 0, size_t(16) << h->kind);
  h->size = 0;
  *static_cast<void**>(p) = sFree[h->kind];
  sFree[h->kind] = p;
}
extern "C" void* sc_calloc(size_t n, size_t size) { return sc_malloc(n * size); }
extern "C" void* sc_realloc(void* p, size_t n) {
  if (p == nullptr) {
    return sc_malloc(n);
  }
  void* q = sc_malloc(n);
  const size_t old = reinterpret_cast<Head*>(static_cast<unsigned char*>(p) - sizeof(Head))->size;
  memcpy(q, p, old < n ? old : n);
  sc_free(p);
  return q;
}
extern "C" char* sc_strdup(const char* s) {
  char* p = static_cast<char*>(sc_malloc(strlen(s) + 1));
  strcpy(p, s);
  return p;
}
extern "C" SC_API int sc_heap(void** base, size_t* used, size_t* cap) {
  *base = HEAP_BASE;
  *used = sHeapTop;
  *cap = HEAP_CAP;
  return 1;
}
void* operator new(size_t n) { return sc_malloc(n); }
void* operator new[](size_t n) { return sc_malloc(n); }
void operator delete(void* p) noexcept { sc_free(p); }
void operator delete[](void* p) noexcept { sc_free(p); }
void operator delete(void* p, size_t) noexcept { sc_free(p); }
void operator delete[](void* p, size_t) noexcept { sc_free(p); }

// --- files ---
// (paths as the game makes them: "U/..." the user folder; '\' as '/', no doubled ones)
static const char* clean(const char* path, char* out, size_t size) {
  size_t n = 0;
  for (const char* p = path; *p != '\0' && n + 1 < size; p++) {
    const char c = *p == '\\' ? '/' : *p;
    if (c == '/' && n > 0 && out[n - 1] == '/') {
      continue;
    }
    out[n++] = c;
  }
  while (n > 1 && out[n - 1] == '/') {
    n--;
  }
  out[n] = '\0';
  return out;
}
struct File {
  int used, write, append, err, eof, synced, stream; // (stream: SDL's in memory, no file)
  char path[600];
  unsigned char* data;
  size_t len, pos, cap;
};
static File sFiles[24];

static File* openFile(const char* path, const char* mode) {
  char at[600];
  clean(path, at, sizeof(at));
  File* f = nullptr;
  for (File& k : sFiles) {
    if (!k.used) {
      f = &k;
      break;
    }
  }
  if (f == nullptr) {
    fprintf(stderr, "savecheck: more than 24 files open (a file never closed?) at %s\n", at);
    abort();
  }
  const void* data = nullptr;
  size_t size = 0;
  long long when = 0;
  const bool there = sDisk.read(sDisk.me, at, &data, &size, &when) != 0;
  memset(f, 0, sizeof(*f));
  snprintf(f->path, sizeof(f->path), "%s", at);
  if (mode[0] == 'r') {
    if (!there || sDisk.open(sDisk.me, at) != SC_OK) {
      return nullptr;
    }
    f->write = strchr(mode, '+') != nullptr;
  } else {
    f->write = 1;
    f->append = mode[0] == 'a';
    if (mode[0] == 'w') {
      // (emptied, or made, as it is opened: a crash from here on leaves it so)
      if (answered(sDisk.write(sDisk.me, at, "", 0, 0)) == SC_FAIL) {
        return nullptr;
      }
      size = 0;
    }
  }
  f->used = 1;
  f->cap = size + 256;
  f->data = static_cast<unsigned char*>(sc_malloc(f->cap));
  if (size > 0) {
    memcpy(f->data, data, size);
  }
  f->len = size;
  f->pos = f->append ? size : 0;
  return f;
}
static size_t put(File* f, const void* p, size_t n) {
  if (!f->write) {
    f->err = 1;
    return 0;
  }
  if (f->pos + n > f->cap) {
    const size_t cap = (f->pos + n) * 2;
    f->data = static_cast<unsigned char*>(sc_realloc(f->data, cap));
    f->cap = cap;
  }
  memcpy(f->data + f->pos, p, n);
  f->pos += n;
  f->len = f->pos > f->len ? f->pos : f->len;
  return n;
}
static int closeFile(File* f) {
  int ok = !f->err;
  if (f->write && !f->stream) {
    ok = answered(sDisk.write(sDisk.me, f->path, f->data, f->len, f->synced)) == SC_OK && ok;
  }
  sc_free(f->data);
  memset(f, 0, sizeof(*f));
  return ok;
}
#define F(p) reinterpret_cast<File*>(p)
static bool isStd(FILE* f) { return f == stdout || f == stderr; }
static void say(const char* text) {
  if (gScLog && sDisk.log != nullptr) {
    sDisk.log(sDisk.me, text);
  }
}
extern "C" {
FILE* sc_fopen(const char* path, const char* mode) { return reinterpret_cast<FILE*>(openFile(path, mode)); }
int sc_fclose(FILE* f) { return closeFile(F(f)) ? 0 : EOF; }
size_t sc_fread(void* p, size_t size, size_t n, FILE* fp) {
  File* f = F(fp);
  size_t want = size * n;
  if (size == 0) {
    return 0;
  }
  if (want > f->len - f->pos) {
    want = f->len - f->pos;
    f->eof = 1;
  }
  memcpy(p, f->data + f->pos, want);
  f->pos += want;
  return want / size;
}
size_t sc_fwrite(const void* p, size_t size, size_t n, FILE* f) {
  return isStd(f) ? n : size == 0 ? 0 : put(F(f), p, size * n) / size;
}
int sc_fgetc(FILE* fp) {
  File* f = F(fp);
  if (f->pos >= f->len) {
    f->eof = 1;
    return EOF;
  }
  return f->data[f->pos++];
}
char* sc_fgets(char* out, int n, FILE* f) {
  int i = 0, c;
  while (i + 1 < n && (c = sc_fgetc(f)) != EOF) {
    out[i++] = char(c);
    if (c == '\n') {
      break;
    }
  }
  out[i] = '\0';
  return i > 0 ? out : nullptr;
}
int sc_fputs(const char* s, FILE* f) {
  if (isStd(f)) {
    say(s);
    return 0;
  }
  return put(F(f), s, strlen(s)) == strlen(s) ? 0 : EOF;
}
int sc_fputc(int c, FILE* f) {
  const char k = char(c);
  return isStd(f) ? c : put(F(f), &k, 1) == 1 ? c : EOF;
}
int sc_puts(const char* s) {
  say(s);
  return 0;
}
int sc_putchar(int c) { return c; }
int sc_fseek(FILE* fp, long at, int whence) {
  File* f = F(fp);
  const long long to = (whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (long long)f->pos : (long long)f->len) + at;
  if (to < 0) {
    return -1;
  }
  f->pos = size_t(to) > f->len ? f->len : size_t(to);
  f->eof = 0;
  return 0;
}
long sc_ftell(FILE* f) { return long(F(f)->pos); }
int sc_fflush(FILE* f) { return f == nullptr || isStd(f) || !F(f)->err ? 0 : EOF; }
int sc_ferror(FILE* f) { return !isStd(f) && F(f)->err; }
int sc_feof(FILE* f) { return !isStd(f) && F(f)->eof; }
int sc_fileno(FILE* f) { return isStd(f) ? 1 : int(F(f) - sFiles) + 100; }
int sc_commit(int fd) {
  if (fd >= 100 && fd < 124) {
    sFiles[fd - 100].synced = 1;
  }
  return 0;
}
int sc_remove(const char* path) {
  char at[600];
  return answered(sDisk.remove(sDisk.me, clean(path, at, sizeof(at)))) == SC_OK ? 0 : -1;
}
int sc_rename(const char* from, const char* to) {
  char a[600], b[600];
  return answered(sDisk.rename(sDisk.me, clean(from, a, sizeof(a)), clean(to, b, sizeof(b)))) == SC_OK ? 0 : -1;
}
int sc_vprintf(const char* fmt, va_list ap) {
  if (gScLog) {
    char text[4096];
    vsnprintf(text, sizeof(text), fmt, ap);
    say(text);
  }
  return 1;
}
int sc_printf(const char* fmt, ...) {
  if (gScLog) {
    va_list ap;
    va_start(ap, fmt);
    sc_vprintf(fmt, ap);
    va_end(ap);
  }
  return 1;
}
int sc_vfprintf(FILE* f, const char* fmt, va_list ap) {
  if (isStd(f)) {
    return sc_vprintf(fmt, ap);
  }
  char text[8192];
  const int n = vsnprintf(text, sizeof(text), fmt, ap);
  if (n < 0 || n >= int(sizeof(text))) {
    fprintf(stderr, "savecheck: a line of %d bytes printed to a file\n", n);
    abort();
  }
  put(F(f), text, size_t(n));
  return n;
}
int sc_fprintf(FILE* f, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  const int n = sc_vfprintf(f, fmt, ap);
  va_end(ap);
  return n;
}
int sc_fscanf(FILE* fp, const char* fmt, ...) {
  // (every argument is a pointer: they are taken off the list, and one more told where the reading ended)
  File* f = F(fp);
  char text[2048], all[256];
  const size_t n = f->len - f->pos < sizeof(text) - 1 ? f->len - f->pos : sizeof(text) - 1;
  memcpy(text, f->data + f->pos, n);
  text[n] = '\0';
  if (n == 0) {
    return EOF;
  }
  void* to[12] = {};
  int count = 0, end = -1;
  for (const char* p = fmt; *p; p++) {
    if (*p == '%') {
      p++;
      count += *p != '%' && *p != '*';
    }
  }
  if (count > 10 || strlen(fmt) + 3 > sizeof(all)) {
    fprintf(stderr, "savecheck: fscanf of %s\n", fmt);
    abort();
  }
  va_list ap;
  va_start(ap, fmt);
  for (int i = 0; i < count; i++) {
    to[i] = va_arg(ap, void*);
  }
  va_end(ap);
  to[count] = &end;
  snprintf(all, sizeof(all), "%s%%n", fmt);
  const int got = sscanf(text, all, to[0], to[1], to[2], to[3], to[4], to[5], to[6], to[7], to[8], to[9], to[10], to[11]);
  f->pos = end >= 0 ? f->pos + static_cast<size_t>(end) : f->len; // (not all there: the callers read no further)
  return got;
}
// ($TTYD_LOAD_SAVE and its slot, which Restart now gives the next program: a file on the disk, one start's, sc_game.c)
char gScLoadSave[600], gScLoadSlot[4];
int gScRecord; // (... and $TTYD_REPLAY_RECORD)
char* sc_getenv(const char* name) {
  static char one[] = "1";
  return gScLoadSave[0] == '\0'                           ? nullptr
         : strcmp(name, "TTYD_LOAD_SAVE") == 0      ? gScLoadSave
         : strcmp(name, "TTYD_LOAD_SAVE_SLOT") == 0 ? gScLoadSlot
         : strcmp(name, "TTYD_REPLAY_RECORD") == 0 && gScRecord ? one
                                                                : nullptr;
}
time_t sc_time(time_t* out) {
  const time_t t = time_t((kEpoch + sNow) / 1000);
  if (out != nullptr) {
    *out = t;
  }
  return t;
}
int sc_timespec_get(struct timespec* ts, int base) {
  ts->tv_sec = (kEpoch + sNow) / 1000;
  ts->tv_nsec = long((kEpoch + sNow) % 1000) * 1000000;
  return base;
}
static unsigned sRand = 1;
int sc_rand(void) { return int((sRand = sRand * 1103515245u + 12345u) >> 16) & 0x7FFF; }
void sc_srand(unsigned seed) { sRand = seed; }

int sc_disk_read(const char* path, unsigned char* out, size_t cap) {
  const void* data;
  size_t size;
  long long when;
  if (!sDisk.read(sDisk.me, path, &data, &size, &when)) {
    return -1;
  }
  memcpy(out, data, size < cap ? size : cap);
  return int(size);
}
// (aurora's GCI folder: written whole to a file beside, on the disk, then renamed over it)
int sc_disk_write(const char* path, const void* data, size_t n) {
  char tmp[600];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  return answered(sDisk.write(sDisk.me, tmp, data, n, 1)) == SC_OK && answered(sDisk.rename(sDisk.me, tmp, path)) == SC_OK;
}
// the writer thread's (port/bg_write.h): done at once here, whole or not at all as there
void portBgReplace(const char* path, const char* data, size_t n) {
  const std::string part = std::string(path) + ".new";
  if (sc_disk_write(part.c_str(), data, n)) {
    portRename(part.c_str(), path);
  }
}
void portBgReplaceSynced(const char* path, const char* data, size_t n) { portBgReplace(path, data, n); }

// --- the port's own file calls (port/include/port/file_pc.h) ---
#ifndef PORT_FILE_READ // (an older release: every file where it is)
#define PORT_FILE_READ 0
#define PORT_FILE_WRITE 1
#define PORT_FILE_TAKE 2
#define PORT_FILE_REMOVE 3
#endif
#ifndef PORT_FILE_HELD
#define PORT_FILE_HELD 3
#endif
int (*gPortFileElsewhere)(int op, const char* path, char* out, size_t size);
// (NULL: held)
static const char* placeOf(int op, const char* path, char* out, size_t size) {
  const int where = gPortFileElsewhere != nullptr ? gPortFileElsewhere(op, path, out, size) : 0;
  return where == PORT_FILE_HELD ? nullptr : where == 1 ? out : path;
}
FILE* portFopen(const char* path, const char* mode) {
  char at[1200];
  path = placeOf(mode[0] == 'r' ? PORT_FILE_READ : PORT_FILE_WRITE, path, at, sizeof(at));
  return path != nullptr ? sc_fopen(path, mode) : nullptr;
}
int portRemove(const char* path) {
  char at[1200];
  const int where = gPortFileElsewhere != nullptr ? gPortFileElsewhere(PORT_FILE_REMOVE, path, at, sizeof(at)) : 0;
  return where == 2 ? 0 : where == PORT_FILE_HELD ? -1 : sc_remove(where == 1 ? at : path);
}
int portRename(const char* from, const char* to) {
  char a[1200], b[1200];
  from = placeOf(PORT_FILE_TAKE, from, a, sizeof(a));
  to = placeOf(PORT_FILE_WRITE, to, b, sizeof(b));
  return from != nullptr && to != nullptr ? sc_rename(from, to) : -1;
}
int portRenameQuick(const char* from, const char* to) { return portRename(from, to); }
FILE* portFopenSoon(const char* path, const char* mode) { return portFopen(path, mode); }
void portFileWait(int) {} // (a file another program holds is held as long as the move is)
static bool madeFolder(const char* path) {
  char at[600];
  return sDisk.mkdir(sDisk.me, clean(path, at, sizeof(at))) == SC_OK;
}
int portMkdir(const char* path) { return madeFolder(path) ? 0 : -1; }
long long portFileSize(const char* path) {
  char at[600], there[1200];
  if ((path = placeOf(PORT_FILE_READ, path, there, sizeof(there))) == nullptr) {
    return -1;
  }
  const void* data;
  size_t size;
  long long when;
  return sDisk.read(sDisk.me, clean(path, at, sizeof(at)), &data, &size, &when) ? (long long)size : -1;
}
int portPathKind(const char* path) {
  char at[600], there[1200];
  if (portFileSize(path) >= 0 || placeOf(PORT_FILE_READ, path, there, sizeof(there)) == nullptr) {
    return 1;
  }
  return sDisk.list(sDisk.me, clean(path, at, sizeof(at)), 0) != nullptr ? 2 : 0;
}

// --- SDL's ---
static char sError[256];
bool SDL_SetError(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(sError, sizeof(sError), fmt, ap);
  va_end(ap);
  return false;
}
const char* SDL_GetError(void) { return sError; }
void SDL_Log(const char* fmt, ...) {
  if (gScLog) {
    va_list ap;
    va_start(ap, fmt);
    sc_vprintf(fmt, ap);
    va_end(ap);
  }
}
void* SDL_malloc(size_t n) { return sc_malloc(n); }
void* SDL_calloc(size_t n, size_t s) { return sc_calloc(n, s); }
void* SDL_realloc(void* p, size_t n) { return sc_realloc(p, n); }
void SDL_free(void* p) { sc_free(p); }
char* SDL_strdup(const char* s) { return sc_strdup(s); }
const char* SDL_getenv(const char* name) { return sc_getenv(name); }
Uint64 SDL_GetTicks(void) { return Uint64(sNow); }
Uint64 SDL_GetTicksNS(void) { return Uint64(sNow) * 1000000u; }
bool SDL_GetCurrentTime(SDL_Time* t) {
  *t = (kEpoch + sNow) * 1000000;
  return true;
}
// (an id is the time and these bits: a counter, so no two are ever the same and every run's are)
static Uint32 sBits;
Uint32 SDL_rand_bits(void) { return ++sBits; }
bool SDL_TimeToDateTime(SDL_Time t, SDL_DateTime* dt, bool) {
  const long long s = t / 1000000000, day = s / 86400, sec = s % 86400;
  memset(dt, 0, sizeof(*dt));
  // (civil from days)
  long long z = day + 719468, era = z / 146097;
  const unsigned doe = unsigned(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365,
                 doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  dt->day = int(doy - (153 * mp + 2) / 5 + 1);
  dt->month = int(mp < 10 ? mp + 3 : mp - 9);
  dt->year = int(yoe + era * 400) + (dt->month <= 2);
  dt->hour = int(sec / 3600);
  dt->minute = int(sec / 60 % 60);
  dt->second = int(sec % 60);
  return true;
}
int SDL_GetAtomicInt(SDL_AtomicInt* a) { return a->value; }
int SDL_SetAtomicInt(SDL_AtomicInt* a, int v) {
  const int old = a->value;
  a->value = v;
  return old;
}
int SDL_AddAtomicInt(SDL_AtomicInt* a, int v) {
  const int old = a->value;
  a->value += v;
  return old;
}
SDL_Mutex* SDL_CreateMutex(void) { return reinterpret_cast<SDL_Mutex*>(&sError); }
void SDL_LockMutex(SDL_Mutex*) SDL_NO_THREAD_SAFETY_ANALYSIS {}
void SDL_UnlockMutex(SDL_Mutex*) SDL_NO_THREAD_SAFETY_ANALYSIS {}
bool SDL_IsMainThread(void) { return true; }
// (one thread: a lock asked for again while it is held would be waited for without end)
void SDL_LockSpinlock(SDL_SpinLock* l) {
  if (*l != 0) {
    fprintf(stderr, "savecheck: a lock taken twice\n");
    *reinterpret_cast<volatile int*>(16) = 1;
  }
  *l = 1;
}
bool SDL_TryLockSpinlock(SDL_SpinLock* l) {
  const bool free = *l == 0;
  *l = 1;
  return free;
}
void SDL_UnlockSpinlock(SDL_SpinLock* l) { *l = 0; }
// (the system's word that the app is put away or ended: SDL gives it to the watchers only and never queues it, so what
// waits for it in the queue does nothing, here as there)
static SDL_EventFilter sWatch[8];
bool SDL_AddEventWatch(SDL_EventFilter fn, void*) {
  for (SDL_EventFilter& w : sWatch) {
    if (w == nullptr || w == fn) {
      w = fn;
      return true;
    }
  }
  return false;
}
void sc_app_event(int type) {
  SDL_Event e;
  memset(&e, 0, sizeof(e));
  e.type = static_cast<Uint32>(type);
  for (SDL_EventFilter w : sWatch) {
    if (w != nullptr) {
      w(nullptr, &e);
    }
  }
}
// (no threads: the game's code then does the work at once itself; but one that writes and ends is run here, at once)
SDL_Thread* SDL_CreateThreadRuntime(SDL_ThreadFunction fn, const char* name, void* arg, SDL_FunctionPointer,
                                    SDL_FunctionPointer) {
  if (strcmp(name, "settings copy") != 0) {
    return nullptr;
  }
  fn(arg);
  return reinterpret_cast<SDL_Thread*>(&sError);
}
SDL_Condition* SDL_CreateCondition(void) { return reinterpret_cast<SDL_Condition*>(&sError); }
void SDL_DetachThread(SDL_Thread*) {}
void* SDL_LoadFile(const char* path, size_t* n) {
  char at[600];
  const void* data;
  size_t size;
  long long when;
  if (!sDisk.read(sDisk.me, clean(path, at, sizeof(at)), &data, &size, &when) || sDisk.open(sDisk.me, at) != SC_OK) {
    SDL_SetError("no such file: %s", at);
    if (n != nullptr) {
      *n = 0;
    }
    return nullptr;
  }
  char* p = static_cast<char*>(sc_malloc(size + 1));
  memcpy(p, data, size);
  p[size] = '\0';
  if (n != nullptr) {
    *n = size;
  }
  return p;
}
SDL_IOStream* SDL_IOFromFile(const char* path, const char* mode) {
  File* f = openFile(path, mode);
  if (f == nullptr) {
    SDL_SetError("could not open %s", path);
  }
  return reinterpret_cast<SDL_IOStream*>(f);
}
SDL_IOStream* SDL_IOFromDynamicMem(void) {
  for (File& f : sFiles) {
    if (!f.used) {
      memset(&f, 0, sizeof(f));
      f.used = f.write = f.stream = 1;
      f.cap = 16384;
      f.data = static_cast<unsigned char*>(sc_malloc(f.cap));
      return reinterpret_cast<SDL_IOStream*>(&f);
    }
  }
  abort();
}
size_t SDL_WriteIO(SDL_IOStream* f, const void* p, size_t n) { return put(F(f), p, n); }
size_t SDL_ReadIO(SDL_IOStream* f, void* p, size_t n) { return sc_fread(p, 1, n, reinterpret_cast<FILE*>(f)); }
size_t SDL_IOprintf(SDL_IOStream* f, const char* fmt, ...) {
  char text[8192];
  va_list ap;
  va_start(ap, fmt);
  const int n = vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);
  return put(F(f), text, size_t(n));
}
Sint64 SDL_TellIO(SDL_IOStream* f) { return Sint64(F(f)->pos); }
Sint64 SDL_SeekIO(SDL_IOStream* f, Sint64 at, SDL_IOWhence w) {
  sc_fseek(reinterpret_cast<FILE*>(f), long(at), w == SDL_IO_SEEK_SET ? SEEK_SET : w == SDL_IO_SEEK_CUR ? SEEK_CUR : SEEK_END);
  return Sint64(F(f)->pos);
}
bool SDL_FlushIO(SDL_IOStream* f) {
  F(f)->synced = 1; // (Windows': on the disk)
  return !F(f)->err;
}
bool SDL_CloseIO(SDL_IOStream* f) { return closeFile(F(f)) != 0; }
bool SDL_RenamePath(const char* a, const char* b) { return sc_rename(a, b) == 0 || SDL_SetError("could not rename"); }
bool SDL_RemovePath(const char* p) { return sc_remove(p) == 0 || SDL_SetError("could not remove"); }
bool SDL_CreateDirectory(const char* path) { return madeFolder(path) || SDL_SetError("no room for a folder"); }
int SDL_strcasecmp(const char* a, const char* b) { return _stricmp(a, b); }
bool SDL_CopyFile(const char* a, const char* b) {
  size_t n = 0;
  void* data = SDL_LoadFile(a, &n);
  if (data == nullptr) {
    return false;
  }
  File* f = openFile(b, "wb");
  const bool ok = f != nullptr && put(f, data, n) == n;
  const bool closed = f != nullptr && closeFile(f);
  sc_free(data);
  return ok && closed;
}
bool SDL_GetPathInfo(const char* path, SDL_PathInfo* info) {
  char at[600];
  const void* data;
  size_t size;
  long long when = 0;
  SDL_PathInfo k = {};
  if (sDisk.read(sDisk.me, clean(path, at, sizeof(at)), &data, &size, &when)) {
    k.type = SDL_PATHTYPE_FILE;
    k.size = size;
    k.create_time = k.modify_time = k.access_time = (kEpoch + when) * 1000000;
  } else if (sDisk.list(sDisk.me, at, 0) != nullptr) {
    k.type = SDL_PATHTYPE_DIRECTORY;
  } else {
    return SDL_SetError("no such path");
  }
  if (info != nullptr) {
    *info = k;
  }
  return true;
}
bool SDL_EnumerateDirectory(const char* path, SDL_EnumerateDirectoryCallback each, void* user) {
  char at[600], name[600];
  clean(path, at, sizeof(at));
  for (int i = 0;; i++) {
    const char* n = sDisk.list(sDisk.me, at, i);
    if (n == nullptr) {
      return i > 0 || SDL_SetError("no such folder");
    }
    snprintf(name, sizeof(name), "%s", n);
    if (each(user, path, name) != SDL_ENUM_CONTINUE) {
      return true;
    }
  }
}
static bool like(const char* s, const char* p) {
  if (*p == '\0') {
    return *s == '\0';
  }
  return *p == '*' ? like(s, p + 1) || (*s != '\0' && like(s + 1, p)) : *s == *p && like(s + 1, p + 1);
}
char** SDL_GlobDirectory(const char* dir, const char* pattern, SDL_GlobFlags, int* count) {
  char at[600];
  clean(dir, at, sizeof(at));
  char** out = static_cast<char**>(sc_calloc(257, sizeof(char*))); // (one block: SDL_free frees the names too)
  size_t bytes = 0;
  int n = 0;
  for (int pass = 0; pass < 2; pass++) {
    n = 0;
    for (int i = 0; n < 256; i++) {
      const char* name = sDisk.list(sDisk.me, at, i);
      if (name == nullptr) {
        break;
      }
      if (pattern != nullptr && !like(name, pattern)) {
        continue;
      }
      if (pass == 0) {
        bytes += strlen(name) + 1;
      } else {
        strcpy(reinterpret_cast<char*>(out) + 257 * sizeof(char*) + bytes, name);
        out[n] = reinterpret_cast<char*>(out) + 257 * sizeof(char*) + bytes;
        bytes += strlen(name) + 1;
      }
      n++;
    }
    if (pass == 0) {
      sc_free(out);
      out = static_cast<char**>(sc_calloc(1, 257 * sizeof(char*) + bytes));
      bytes = 0;
    }
  }
  if (count != nullptr) {
    *count = n;
  }
  return out;
}
} // extern "C"
