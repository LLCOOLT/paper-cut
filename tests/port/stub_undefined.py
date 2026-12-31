#!/usr/bin/env python3
"""Stubs for a native test that links the game's real files: every symbol the given objects use and none of them (nor the
C library) defines becomes a function that says its name and ends the test. The test itself defines the few it plays.

  python stub_undefined.py <nm> <out.c> <object>...
"""
import re
import subprocess
import sys

# the C library's, math's and the compiler's, which the link brings
LIBC = set("""
abort abs acos acosf asin asinf atan atan2 atan2f atanf atof atoi atol atoll bsearch calloc ceil ceilf clock cos cosf cosl
errno exit exp exp2 exp2f expf fabs fabsf fclose feof ferror fflush fgets floor floorf fmod fmodf fopen fprintf fputc fputs
fread free freopen frexp fscanf fseek ftell fwrite getc getenv gmtime hypot hypotf isalnum isalpha isdigit isspace ldexp
llround localtime log log10 log2 logf longjmp lrintf lround lroundf malloc memchr memcmp memcpy memmove memset mktime modf
modff pow powf printf putc putchar puts qsort rand realloc remove rename rint rintf round roundf scanf setjmp setvbuf sin
sinf snprintf sprintf sqrt sqrtf srand sscanf stderr stdin stdout strcasecmp strcat strchr strcmp strcpy strcspn strdup
strerror strftime strlen strncasecmp strncat strncmp strncpy strpbrk strrchr strspn strstr strtod strtof strtok strtol
strtoll strtoul strtoull system tan tanf time tolower toupper trunc truncf vfprintf vprintf vsnprintf vsprintf
""".split())
# Windows' own (kernel32, always linked: the C library brings some of them in itself)
LIBC |= set("CloseHandle CreateThread GetCurrentProcessId QueryPerformanceCounter QueryPerformanceFrequency Sleep".split())
COMPILER = re.compile(r"^(__|_[A-Z]|\?|\.|_?(fltused|tls_|errno|stricmp|strnicmp|putenv|setjmp|time64|localtime64|gmtime64|wassert|"
                      r"DYNAMIC|GLOBAL_OFFSET)|llvm\.)")
# (and what tests with folders, clocks and threads bring)
LIBC |= set("""
atexit clock_gettime closedir fgetc fstat islower isupper isxdigit mkdir nanosleep opendir readdir stat timespec_get wcslen
_beginthreadex _invalid_parameter_noinfo _invalid_parameter_noinfo_noreturn _mkdir _timespec64_get
""".split())


def symbols(nm, objects):
    used, defined = set(), set()
    for i in range(0, len(objects), 20):
        out = subprocess.run([nm, "-g"] + objects[i:i + 20], capture_output=True, text=True, check=True).stdout
        for line in out.splitlines():
            m = re.match(r"^\s*(?:[0-9a-fA-F]+\s+|-+\s+)?([A-Za-z?])\s+(\S+)$", line)
            if m:
                (used if m.group(1) in "Uw" else defined).add(m.group(2))
    return used, defined


def main():
    nm, out, objects = sys.argv[1], sys.argv[2], sys.argv[3:]
    used, defined = symbols(nm, objects)
    if sys.platform == "darwin":
        used, defined = {u[1:] for u in used}, {d[1:] for d in defined}
    need = sorted(u for u in used - defined if u not in LIBC and not COMPILER.match(u))
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("/* made by tests/port/stub_undefined.py */\nextern int printf(const char*, ...);\nextern void exit(int);\n")
        f.write('static void stub(const char* n) {\n    printf("the test plays no %s: FAILED\\n", n);\n    exit(3);\n}\n')
        for n in need:
            f.write('void %s(void) { stub("%s"); }\n' % (n, n))
    print("stub_undefined: %d stubs" % len(need))


if __name__ == "__main__":
    main()
