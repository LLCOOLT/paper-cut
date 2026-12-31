#!/usr/bin/env python3
"""The places where several threads work on the same things, under clang's thread checker (-fsanitize=thread, which Windows'
clang hasn't got: there this runs itself inside WSL): the files' writer and its worker (threads_files_test.cpp), the remake
textures' read-ahead (threads_ahead_test.cpp) and an online link (threads_link_test.c). No game, no disc, nothing downloaded.

  threads_check.py [--only files,ahead,link] [--selftest] [--deps DIR] [--keep DIR]

--selftest puts a race that was once there back into a copy of the source and wants it found.
--deps: where Mbed TLS's sources are (the shared dependency cache, ~/.papercut-deps, or a build's _deps/mbedtls-src); without
them the link is left out and said so. --keep: a folder for the objects, kept (Mbed TLS takes a minute the first time).
Exit 0: no report and no failed check (--selftest: each race found); 1: some; 77: nothing run (no clang with the thread
checker here, or only the link asked for and no Mbed TLS).
"""
import argparse
import concurrent.futures
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
AT_ONCE = 4
FLAGS = ["-fsanitize=thread", "-O1", "-g", "-w", "-D_GNU_SOURCE", "-DTARGET_PC=1", "-DPORT_ONLINE_WS=1"]

# each: the test and the port's sources beside it (the link's test holds its source itself)
TESTS = {
    "files": ("tests/port/threads_files_test.cpp",
              ["port/src/common/file_pc.c", "port/src/common/file_write_pc.c", "port/src/common/bg_write_pc.cpp"]),
    "ahead": ("tests/port/threads_ahead_test.cpp",
              ["port/src/common/file_pc.c", "port/src/common/remake_names_pc.c", "port/settings/hd/remake_tex.cpp"]),
    "link": ("tests/port/threads_link_test.c", []),
}

# --selftest: (test, source, as it is, as it was)
RACES = [
    # how many files are held was counted without telling the threads that look at it
    ("files", "port/src/common/file_write_pc.c",
     "static _Atomic int sHeldCount;", "static int sHeldCount;"),
    # a texture read ahead and dropped was recognised by its name: one asked for again meanwhile got no bytes
    ("ahead", "port/settings/hd/remake_tex.cpp",
     "    if (!a->dropped) {\n      a->bytes = std::move(b);\n",
     "    if (const auto it = sAhead.find(aheadKey(a->path)); it != sAhead.end() && it->second == a) {\n"
     "      a->bytes = std::move(b);\n"),
    # what came in added to the link's buffer without its lock
    ("link", "port/src/common/online_ws_pc.c",
     "            SDL_LockMutex(sLock);\n            ok = c->link->in.len + len <= MAX_IN_BACKLOG && "
     "bufAdd(&c->link->in, p, len);\n            SDL_UnlockMutex(sLock);\n",
     "            ok = c->link->in.len + len <= MAX_IN_BACKLOG && bufAdd(&c->link->in, p, len);\n"),
]


def in_wsl():
    """Windows: this script again, inside WSL (77 when there is none)"""
    def there(p):
        p = os.path.abspath(p).replace("\\", "/")
        return f"/mnt/{p[0].lower()}{p[2:]}" if re.match(r"[A-Za-z]:/", p) else p
    wsl = shutil.which("wsl")
    if not wsl:
        print("threads_check: skipped: the thread checker needs Linux or macOS, and there is no WSL")
        return 77
    args, paths = [], ("--deps", "--keep")
    for i, a in enumerate(sys.argv[1:], 1):
        args.append(there(a) if sys.argv[i - 1] in paths and not (sys.argv[i - 1] == "--keep" and a.startswith("/")) else a)
    if "--deps" not in args:
        args += ["--deps", there(os.path.join(os.path.expanduser("~"), ".papercut-deps"))]
    try:
        probe = subprocess.run([wsl, "-e", "python3", "--version"], capture_output=True, timeout=60)
    except (OSError, subprocess.TimeoutExpired):
        probe = None
    if probe is None or probe.returncode:
        print("threads_check: skipped: WSL has no system with Python 3")
        return 77
    return subprocess.run([wsl, "-e", "python3", there(__file__), *args]).returncode


def compile_one(job):
    source, obj, extra = job
    cpp = source.endswith((".cpp", ".cc"))
    cmd = ["clang++" if cpp else "clang", "-std=" + ("c++20" if cpp else "gnu11"), *FLAGS, *extra, "-c", source, "-o", obj]
    p = subprocess.run(["nice", "-n", "10", *cmd], capture_output=True, text=True, errors="replace")
    return None if p.returncode == 0 else f"{source}:\n{p.stderr[:2000]}"


def compile_all(jobs):
    with concurrent.futures.ThreadPoolExecutor(AT_ONCE) as ex:
        bad = [b for b in ex.map(compile_one, jobs) if b]
    if bad:
        raise SystemExit("threads_check: doesn't compile: " + "\n".join(bad))


def mbedtls(deps, work):
    """Mbed TLS's objects with the checker (its own races count: the link's threads use it), or None without its sources"""
    found = [d for d in [os.path.join(deps, "library"), *sorted(glob.glob(os.path.join(deps, "src", "mbedtls-*", "library")))]
             if os.path.exists(os.path.join(d, "ssl_tls.c"))]
    if not found:
        return None, None
    include = os.path.join(os.path.dirname(found[-1]), "include")
    out = os.path.join(work, "mbedtls")
    os.makedirs(out, exist_ok=True)
    pairs = [(c, os.path.join(out, os.path.basename(c)[:-2] + ".o")) for c in sorted(glob.glob(os.path.join(found[-1], "*.c")))]
    compile_all([(c, o, ["-I" + include]) for c, o in pairs if not os.path.exists(o)])
    return [o for _, o in pairs], include


def run(name, work, tls, swap=None):
    """build and run one test; swap: (source, its text) in place of the port's own. (failed checks, reports by place, the output)"""
    test, sources = TESTS[name]
    out = os.path.join(work, name + ("_race" if swap else ""))
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    inc = ["-I" + os.path.join(ROOT, "port", "include"), "-I" + os.path.join(ROOT, "port", "src", "common"),
           "-I" + os.path.join(ROOT, "port", "settings", "hd")] + (["-I" + tls[1]] if name == "link" else [])
    text = open(os.path.join(ROOT, test), encoding="utf-8").read()
    jobs = []
    for s in sources:
        path = os.path.join(ROOT, s)
        if swap and swap[0] == s:
            path = os.path.join(out, os.path.basename(s))
            open(path, "w", encoding="utf-8").write(swap[1])
        jobs.append((path, os.path.join(out, os.path.basename(s) + ".o"), inc))
    if swap and swap[0] not in sources:  # (the link's source is a part of its test)
        path = os.path.join(out, os.path.basename(swap[0]))
        open(path, "w", encoding="utf-8").write(swap[1])
        text = text.replace(f'"../../{swap[0]}"', f'"{path}"')
    text = text.replace('"../../port/', f'"{ROOT}/port/')
    path = os.path.join(out, os.path.basename(test))
    open(path, "w", encoding="utf-8").write(text)
    jobs.append((path, path + ".o", inc))
    compile_all(jobs)
    exe = os.path.join(out, name + "_test")
    link = subprocess.run(["clang++", "-fsanitize=thread", "-g", *[j[1] for j in jobs], *(tls[0] if name == "link" else []),
                           "-o", exe, "-lpthread"], capture_output=True, text=True, errors="replace")
    if link.returncode:
        raise SystemExit("threads_check: doesn't link: " + link.stderr[:2000])
    env = dict(os.environ, TSAN_OPTIONS="halt_on_error=0:second_deadlock_stack=1:exitcode=0")
    try:
        p = subprocess.run([exe, os.path.join(out, "files")], capture_output=True, text=True, errors="replace", env=env,
                           timeout=300)
        said, code = p.stdout + p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:
        said, code = str(e.stdout or "") + "\n  FAIL: not done after 300 s\n", 1
    reports = {}
    for block in re.split(r"(?m)^={18}$", said):
        if "ThreadSanitizer" in block and (place := re.search(r"SUMMARY: ThreadSanitizer: (.*)", block)):
            place = place.group(1).replace(ROOT + "/", "").replace(out + "/", "")
            reports.setdefault(place, block.strip())
    fails = re.findall(r"(?m)^  FAIL: .*$", said)
    if code and not fails:
        fails = [f"  ended with status {code}"]
    return fails, reports, said


def works(work):
    """clang here makes a program with the thread checker, and it starts (not on every kernel)"""
    c, exe = os.path.join(work, "probe.c"), os.path.join(work, "probe")
    open(c, "w").write("int main(void) { return 0; }\n")
    try:
        return (subprocess.run(["clang", "-fsanitize=thread", c, "-o", exe], capture_output=True).returncode == 0
                and subprocess.run(["clang++", "--version"], capture_output=True).returncode == 0
                and subprocess.run([exe], capture_output=True).returncode == 0)
    except OSError:
        return False


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--only", default="files,ahead,link")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--deps", default=os.path.join(os.path.expanduser("~"), ".papercut-deps"))
    ap.add_argument("--keep")
    a = ap.parse_args()
    if os.name == "nt":
        return in_wsl()
    work = a.keep or tempfile.mkdtemp(prefix="papercut-threads-")
    os.makedirs(work, exist_ok=True)
    try:
        if not works(work):
            print("threads_check: skipped: no clang with the thread checker here (or it can't run on this system)")
            return 77
        names, bad = a.only.split(","), 0
        tls = (None, None)
        if "link" in names:
            tls = mbedtls(a.deps, work)
            if tls[0] is None:
                print(f"threads_check: the online link left out: no Mbed TLS sources in {a.deps}")
                names.remove("link")
        if not names:
            return 77
        if a.selftest:
            for name, source, now, was in RACES:
                if name not in names:
                    continue
                text = open(os.path.join(ROOT, source), encoding="utf-8").read()
                if text.count(now) != 1:
                    print(f"threads_check: selftest: {source} no longer reads as this script expects: mend RACES")
                    bad += 1
                    continue
                fails, reports, _ = run(name, work, tls, (source, text.replace(now, was)))
                print(f"threads_check: selftest: {name}: {'found' if fails or reports else 'NOT FOUND'} "
                      f"({len(fails)} failed checks, {len(reports)} reports)")
                bad += not (fails or reports)
            return 1 if bad else 0
        for name in names:
            fails, reports, _ = run(name, work, tls)
            for place, block in reports.items():
                print(f"--- {place}\n" + "\n".join(block.split("\n")[:40]))
            for f in fails[:10]:
                print(f)
            print(f"threads_check: {name}: {'ok' if not fails and not reports else 'FAIL'} "
                  f"({len(fails)} failed checks, {len(reports)} reports)")
            bad += bool(fails or reports)
        return 1 if bad else 0
    finally:
        if not a.keep:
            shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
