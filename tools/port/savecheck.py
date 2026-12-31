#!/usr/bin/env python3
"""The offline save checker: the game's real save code, driven through orders of a player's actions, without the game."""
import argparse, bisect, concurrent.futures, json, os, re, shlex, shutil, subprocess, sys, tarfile, tempfile

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
HERE = os.path.join(REPO, "tests", "port", "savecheck")
LOW = getattr(subprocess, "BELOW_NORMAL_PRIORITY_CLASS", 0)


# (an object made at its first use: no lock, and no note in the C library's list of what to undo at the end, which
# isn't put back with the program's memory: it grew, and was torn once more objects than it first holds were made)
STATICS = ["-fno-threadsafe-statics", "-fno-c++-static-destructors"]


def read_list(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        return [l.split("#")[0].strip() for l in f if l.split("#")[0].strip()]


def flags_of(build):
    """how the game's build compiles a game file, a port C file and a settings C++ file: ({kind: args}, its root)"""
    with open(os.path.join(build, "compile_commands.json"), encoding="utf-8") as f:
        db = json.load(f)
    want = {"game": "/statics/src/manager/cardmgr.c", "port": "/port/src/aurora/resume_aurora.c",
            "cpp": "/port/settings/features/save_files.cpp"}
    out, root = {}, None
    for e in db:
        file = e["file"].replace("\\", "/")
        for kind, end in want.items():
            if file.endswith(end) and kind not in out:
                args = e.get("arguments") or shlex.split(e["command"].replace("\\\"", "\x01").replace("\\", "/")
                                                         .replace("\x01", "\\\""))
                out[kind] = args
                if kind == "port":
                    root = file[:-len(end)]
    missing = set(want) - set(out)
    if missing:
        sys.exit("savecheck: %s has no compile command for %s (an Aurora build is needed)" % (build, ", ".join(missing)))
    return out, root


def compile_args(args, root, build, repo):
    """one of the build's command lines, for this checkout: no output, debug info or source; optimized"""
    keep, skip = [], 0
    build = build.replace("\\", "/")
    for i, a in enumerate(args[1:], 1):
        if skip:
            skip -= 1
            continue
        if a in ("-o", "-c"):
            skip = 1
            continue
        if a == "-Xclang":
            skip = 1
            continue
        if a.startswith("-g") or a.startswith("-O") or a.startswith("-Werror") or a.startswith("-flto"):
            continue
        # (the checkout's own files; the generated ones and the fetched ones stay the build's)
        if root.lower() in a.lower() and build.lower() not in a.lower():
            at = a.lower().index(root.lower())
            here = repo.replace("\\", "/") + a[at + len(root):]
            if os.path.exists(here): # (a commit's sources alone: the libraries' stay the build's)
                a = a[:at] + here
        keep.append(a)
    return keep


def run(cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
                          creationflags=LOW, **kw)


def modules(repo, any_gone=False):
    """(kind, its name, where it is): the checker's own files from here, the game's from the checkout checked"""
    out = []
    for line in read_list("modules.txt"):
        kind, path = line.split()
        maybe = path.endswith("?")
        path = path.rstrip("?")
        at = os.path.join(REPO if path.startswith("tests/") else repo, path)
        if os.path.exists(at):
            out.append((kind, path, at))
        elif not maybe and not any_gone: # (an older release had fewer)
            sys.exit("savecheck: %s is gone; mend tests/port/savecheck/modules.txt" % path)
    return out


def stale(obj, dep, stamp):
    """obj must be made again: a file it was made from (its depfile's) is newer, or the command line changed"""
    if not os.path.exists(obj) or not os.path.exists(dep):
        return True
    with open(dep, encoding="utf-8", errors="replace") as f:
        text = f.read()
    head, _, files = text.partition(": ")
    if not os.path.exists(obj + ".cmd") or open(obj + ".cmd", encoding="utf-8").read() != stamp:
        return True
    made = os.path.getmtime(obj)
    for p in re.findall(r"(?:[^\s\\]|\\ |\\(?!\n))+", files.replace("\\\n", " ")):
        try:
            if os.path.getmtime(p.replace("\\ ", " ")) > made:
                return True
        except OSError:
            return True
    return False


def compile_one(job):
    src, obj, cmd = job
    stamp = "\n".join(cmd)
    if not stale(obj, obj + ".d", stamp):
        return src, 0, "", False
    r = run(cmd)
    if r.returncode == 0:
        with open(obj + ".cmd", "w", encoding="utf-8") as f:
            f.write(stamp)
    return src, r.returncode, r.stdout, True


def compile_all(jobs, n):
    bad, made = [], 0
    with concurrent.futures.ThreadPoolExecutor(n) as ex:
        for src, code, out, did in ex.map(compile_one, jobs):
            made += did
            if code:
                bad.append(src)
                print("== %s\n%s" % (src, "\n".join([l for l in out.splitlines() if "error" in l][:12])))
    return bad, made


# the names among the stand-ins that are data, not functions: a block of zeroes each
DATA = re.compile(r"^(gPort\w+|badge_\w+_table\w*|badge\w+Table|ItemWeaponData_\w+|badgeWeapon_\w+|superActionTable|"
                  r"WinObjects|language_dir|_battleWorkPointer|partyCtrlNo|_return_home_event|mapDataPtr|portStoryNames|"
                  r"portStoryNamesCount|portGswfNames|portGswfNamesCount|\w*_table)$")


def stand_ins(names, path):
    """an assembly file with a stand-in for each name: a function that answers 0 (NULL, 0.0, an empty string where a
    std::string is returned), or a block of zeroes"""
    out = [".text\n"]
    data = []
    for n in names:
        q = '"%s"' % n
        if DATA.match(n):
            data.append(".globl %s\n.p2align 4\n%s:\n.zero 4096\n" % (q, q))
        elif re.search(r"@@Y[AQ]\?AV\?\$(basic_string|vector)@", n):
            out.append(".globl %s\n%s:\nxorps %%xmm0, %%xmm0\nmovups %%xmm0, (%%rcx)\nmovq $0, 16(%%rcx)\n%s"
                       "movq %%rcx, %%rax\nret\n" % (q, q, "movq $15, 24(%rcx)\n" if "basic_string" in n else ""))
        else:
            out.append(".globl %s\n%s:\nxorps %%xmm0, %%xmm0\nxorl %%eax, %%eax\nret\n" % (q, q))
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("".join(out) + ".data\n" + "".join(data))


def link(cxx, objs, out, base, extra=()):
    return run([cxx, "-shared", "-fuse-ld=lld", "-Wl,/incremental:no",
                "-Wl,/errorlimit:0", "-Wl,/demangle:no", "-Wl,/opt:noref", "-Wl,/base:" + base, "-Wl,/fixed",
                "-Wl,/map:" + out + ".map"] + list(objs) + list(extra) +
               ["-lmsvcrt", "-lucrt", "-lvcruntime", "-lmsvcprt", "-lkernel32", "-o", out])


def older(tag, out, at=None):
    """a commit's or an older release's sources, out of the repository's history into out; files that are the same
    already are left alone (and so are their objects)"""
    at = at or os.path.join(out, "src-" + tag)
    done = os.path.join(at, "done")
    if not os.path.exists(done) or open(done, encoding="utf-8").read() != tag:
        os.makedirs(at, exist_ok=True)
        dirs = ["src", "include", "port/src", "port/include", "port/archipelago", "port/settings"]
        if os.path.exists(done): # (another commit's: what changed between the two)
            was = open(done, encoding="utf-8").read()
            r = run(["git", "-C", REPO, "diff", "--no-renames", "--name-status", was, tag, "--"] + dirs)
            if r.returncode == 0:
                for line in r.stdout.splitlines():
                    how, _, name = line.partition("\t")
                    to = os.path.join(at, name)
                    if how == "D":
                        if os.path.exists(to):
                            os.remove(to)
                        continue
                    os.makedirs(os.path.dirname(to), exist_ok=True)
                    with open(to, "wb") as g:
                        subprocess.run(["git", "-C", REPO, "show", tag + ":" + name], stdout=g, check=True)
                with open(done, "w", encoding="utf-8") as f:
                    f.write(tag)
                return at.replace("\\", "/")
        tar = os.path.join(out, "src.tar")
        r = run(["git", "-C", REPO, "archive", "--format=tar", "-o", tar, tag] + dirs)
        if r.returncode:
            sys.exit("savecheck: %s: %s" % (tag, r.stdout))
        names = {"done"}
        with tarfile.open(tar) as f:
            for m in f:
                if not m.isfile():
                    continue
                to = os.path.join(at, m.name)
                names.add(m.name)
                data = f.extractfile(m).read()
                if os.path.exists(to):
                    with open(to, "rb") as g:
                        if g.read() == data:
                            continue
                os.makedirs(os.path.dirname(to), exist_ok=True)
                with open(to, "wb") as g:
                    g.write(data)
        for folder, _, files in os.walk(at):
            for n in files:
                p = os.path.join(folder, n)
                if os.path.relpath(p, at).replace("\\", "/") not in names:
                    os.remove(p) # (gone in this commit)
        os.remove(tar)
        with open(done, "w", encoding="utf-8") as f:
            f.write(tag)
    return at.replace("\\", "/")


def build(a, repo=None, out=None, base="0x200000000", search=True):
    """the game library (and, for this checkout's, the search): out/sc_game.dll, out/savecheck.exe"""
    a = argparse.Namespace(**{**vars(a), "repo": repo or a.repo, "out": out or a.out})
    flags, root = flags_of(a.build)
    os.makedirs(a.out, exist_ok=True)
    cc, cxx = flags["port"][0], flags["cpp"][0]
    shim = ["-include", os.path.join(HERE, "sc_shim.h")]
    jobs, objs = [], []
    for kind, path, at in modules(a.repo, not search):
        args = compile_args(flags["cpp" if kind == "world" else kind], root, a.build, a.repo)
        if kind == "game":
            args = [x for x in args if x not in ("-DPORT_MODS=1", "-DTTYD_SNAPSHOT_SECTION=1")]
        obj = os.path.join(a.out, path.replace("/", "_") + ".obj")
        cplus = kind in ("cpp", "world")
        jobs.append((path, obj, [cxx if cplus else cc] + ([] if kind == "world" else shim) + args +
                     ([] if search else ["-DSC_OLDER=1"]) + ["-O2", "-w", "-MD", "-MF", obj + ".d"] + (STATICS if cplus else []) +
                     ["-I" + HERE, "-I" + a.repo, "-c", at, "-o", obj]))
        objs.append(obj)
    bad, made = compile_all(jobs, a.jobs)
    if bad:
        sys.exit("savecheck: %d files didn't compile" % len(bad))
    dll = os.path.join(a.out, "sc_game.dll")
    r = link(cxx, objs, dll, base)
    names = sorted(set(re.findall(r"undefined symbol: (\S+)", r.stdout)))
    s, so = os.path.join(a.out, "stubs.s"), os.path.join(a.out, "stubs.obj")
    stand_ins(names, s)
    c = run([cc, "-c", s, "-o", so])
    if c.returncode:
        sys.exit("savecheck: the stand-ins: " + c.stdout[:2000])
    r = link(cxx, objs + [so], dll, base)
    if r.returncode:
        sys.exit("savecheck: the game library didn't link:\n" + r.stdout[:6000])
    if not search:
        return names
    exe = os.path.join(a.out, "savecheck.exe")
    src = os.path.join(HERE, "explore.cpp")
    if stale(exe, exe + ".d", "search " + src):
        r = run([cxx, "-std=gnu++20", "-O1", "-D_CRT_SECURE_NO_WARNINGS", "-MD", "-MF", exe + ".d", src, "-o", exe])
        if r.returncode:
            sys.exit("savecheck: the search:\n" + r.stdout[:6000])
        with open(exe + ".cmd", "w", encoding="utf-8") as f:
            f.write("search " + src)
    return names


def goes_wrong(r):
    """an order played: 1 it goes wrong, by the checker's own words; 0 it is well; None: neither was said, the checker
    itself failed (no memory left, the library not loaded), which says nothing about the save code"""
    if r.returncode == 0:
        return 0
    if re.search(r"^CRASH at |^   -> (?!well )|\(can't\)$|ways played, [1-9]\d* go wrong|the start itself breaks", r.stdout, re.M):
        return 1
    # (2: a step before the one with every fault broke, its words alone)
    return 1 if r.returncode == 2 and r.stdout.strip() and "savecheck: " not in r.stdout else None


def mistakes(a, search):
    """the checker checked: one deliberate mistake at a time in a copy of the save code (mistakes.json), each to be found
    by an order the code as it is passes. search(folder) runs the orders and returns their finds"""
    with open(os.path.join(HERE, "mistakes.json"), encoding="utf-8") as f:
        todo = [m for m in json.load(f) if not a.mistake or a.mistake in m["name"]]
    left = [m for m in todo if m.get("needs", a.old) != a.old]  # (found by an order that goes back to that release only)
    todo = [m for m in todo if m not in left]
    if left:
        print("%d of the mistakes need --old %s: not looked for" % (len(left), left[0]["needs"]))
    flags, root = flags_of(a.build)
    cc, cxx = flags["port"][0], flags["cpp"][0]
    mods = modules(a.repo)
    clean = set(search(a.out))
    missed = 0
    for m in todo:
        parts = [m] + m.get("also", [])  # (a guard behind the guard: both gone, or neither is missed)
        texts = []
        for p in parts:
            with open(os.path.join(a.repo, p["file"]), encoding="utf-8", newline="") as f:
                texts.append(f.read().replace("\r\n", "\n"))
        wrong = [(p["file"], t.count(p["old"])) for p, t in zip(parts, texts) if t.count(p["old"]) != 1]
        if wrong:
            print("- %s: %s has %d places for it (mend mistakes.json)" % (m["name"], wrong[0][0], wrong[0][1]))
            missed += 1
            continue
        at = os.path.join(a.out, "mistake" + ("-kept" if a.mistake else ""))
        made = {}
        for n, (p, text) in enumerate(zip(parts, texts)):
            copy = os.path.join(at, p["file"])
            os.makedirs(os.path.dirname(copy), exist_ok=True)
            with open(copy, "w", encoding="utf-8", newline="\n") as f:
                f.write(text.replace(p["old"], p["new"]))
            # (the files that include the whole of another: the copy found first)
            by = p.get("by", p["file"])
            kind, path, src = next(x for x in mods if x[1] == by)
            args = compile_args(flags["cpp" if kind == "world" else kind], root, a.build, a.repo)
            if kind == "game":
                args = [x for x in args if x not in ("-DPORT_MODS=1", "-DTTYD_SNAPSHOT_SECTION=1")]
            obj = made[by] = os.path.join(at, "mistake%d.obj" % n)
            r = run([cxx if kind == "cpp" else cc, "-include", os.path.join(HERE, "sc_shim.h"), "-I" + at,
                     "-I" + os.path.dirname(os.path.join(a.repo, p["file"]))] + args +
                    ["-O2", "-w"] + (STATICS if kind == "cpp" else []) +
                    ["-I" + HERE, "-I" + a.repo, "-c", copy if by == p["file"] else src, "-o", obj])
            os.remove(copy)
            if r.returncode:
                sys.exit("savecheck: the mistake \"%s\" doesn't compile:\n%s" % (m["name"], r.stdout[:3000]))
        objs = [made.get(x[1]) or os.path.join(a.out, x[1].replace("/", "_") + ".obj") for x in mods]
        r = link(cxx, objs + [os.path.join(a.out, "stubs.obj")], os.path.join(at, "sc_game.dll"), "0x200000000")
        if r.returncode:
            sys.exit("savecheck: the mistake \"%s\" doesn't link:\n%s" % (m["name"], r.stdout[:3000]))
        new = [f for f in search(at) if f not in clean]
        print("- %s: %s" % (m["name"], "FOUND: " + new[0].replace("\n", "\n    ") if new else "NOT FOUND"), flush=True)
        missed += not new
    print("%d of %d mistakes found" % (len(todo) - missed, len(todo)))
    return missed


def named(text, out):
    """a crash's addresses in the game library with their functions' names (its map)"""
    if "stack 0x" not in text:
        return text
    names = []
    with open(os.path.join(out, "sc_game.dll.map"), encoding="utf-8", errors="replace") as f:
        for l in f:
            m = re.match(r"\s*0001:[0-9a-f]+\s+(\S+)\s+([0-9a-f]{16})", l)
            if m:
                names.append((int(m[2], 16), m[1]))
    names.sort()
    keys = [n[0] for n in names]

    def name(m):
        i = bisect.bisect_right(keys, int(m[1], 16)) - 1
        return m[0] + ("  " + names[i][1] if i >= 0 and "sc_game" in m[0] else "")
    return re.sub(r"stack 0x([0-9a-f]+) \S*", name, text)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--repo", default=REPO, help="the checkout whose save code is checked (this one)")
    ap.add_argument("--rev", help="... or a commit of any branch, without a checkout of it")
    ap.add_argument("--build", default=os.environ.get("SAVECHECK_BUILD", ""),
                    help="an Aurora build folder of any checkout of the same age: its compile commands (only read)")
    ap.add_argument("--out", help="where the library is made (a folder of its own in the temporary folder)")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--depth", type=int, default=4, help="every order of actions up to this length")
    ap.add_argument("--world", type=int, action="append", help="0 a new player, 1 two finished files, 2 shared storage, 3 a one-life file, 4 New Game+, 5 autosave off, 6 the second is File 4, 7 as 6, autosave off")
    ap.add_argument("--faults", action="store_true", help="and each write cut off, refused or held, once an order")
    ap.add_argument("--fast-display", action="store_true", help="a display faster than the game")
    ap.add_argument("--old", metavar="TAG", help="an older release (v0.7.1, v0.7.0, v0.6.0) gone back to and updated from, among the actions")
    ap.add_argument("--devices", action="store_true", help="the save file taken to another device, among the actions")
    ap.add_argument("--random", type=float, default=0, help="seconds of long orders at random, after the short ones")
    ap.add_argument("--length", type=int, default=24, help="the longest of them")
    ap.add_argument("--seed", type=int, default=0, help="the same ones again (printed by each run)")
    ap.add_argument("--mistakes", action="store_true",
                    help="check the checker: deliberate mistakes put into a copy of the save code, each to be found")
    ap.add_argument("--mistake", help="with --mistakes: only those with this in their name; its library is kept")
    ap.add_argument("--limit", type=float, default=0, help="seconds, for each world")
    ap.add_argument("--order", help="one order only, told step by step (action:arg[:fault:at],...; "
                                      "one step action:arg:*[faults]: every fault at every change of it)")
    ap.add_argument("--log", action="store_true", help="with what the game's code says")
    ap.add_argument("--brief", action="store_true", help="the shortest order of each kind of find only")
    a = ap.parse_args()
    if a.rev:
        r = run(["git", "-C", REPO, "rev-parse", "--short=9", a.rev + "^{commit}"])
        if r.returncode:
            sys.exit("savecheck: no commit " + a.rev)
        a.out = a.out or os.path.join(tempfile.gettempdir(), "savecheck-rev")
        # (one folder for them all: only what changed between two commits is compiled again)
        a.repo = older(r.stdout.strip(), a.out, os.path.join(a.out, "src"))
    a.repo = os.path.abspath(a.repo).replace("\\", "/")
    if not a.build:
        here = os.path.join(a.repo, "build-pc-us-aurora")
        a.build = here if os.path.exists(os.path.join(here, "compile_commands.json")) else ""
    if not a.build:
        sys.exit("savecheck: name an Aurora build folder with --build (or $SAVECHECK_BUILD)")
    if not a.out:
        a.out = os.path.join(tempfile.gettempdir(), "savecheck-" + os.path.basename(a.repo))
    names = build(a)
    print("savecheck: %s, %d stand-ins" % (a.repo, len(names)))
    # a function new since the list was made answers 0 here and may hide what it is for (a new "is a file in play?"
    # answering no: nothing is ever kept, and nothing found): looked at first, then its file in modules.txt or here
    fresh = sorted(set(names) - set(read_list("standins.txt")))
    if fresh:
        print("NOT LOOKED AT: %d functions answer 0 here that tests/port/savecheck/standins.txt doesn't have:\n  %s\n"
              "Add the file each is in to modules.txt, or its name to standins.txt if 0 is right." %
              (len(fresh), "\n  ".join(fresh)))
    old = None
    if a.old:
        old = os.path.join(a.out, a.old)
        build(a, older(a.old, a.out), old, "0x240000000", False)
    notes = []
    with open(os.path.join(a.repo, "port", "include", "port", "save_words.h"), encoding="utf-8") as f:
        for m in re.finditer(r"X\(GSWF, (?:CHAPTER_REPLAY|SHARED_BOX), (\d+), (\d+)", f.read()):
            notes += ["--notes", m[1] + "-" + m[2]]
        f.seek(0)
        used = [(int(m[2]), int(m[3]), m[1]) for m in re.finditer(r"X\(GSWF, (\w+), (\d+), (\d+)", f.read())]
    with open(os.path.join(HERE, "sc_host.h"), encoding="utf-8") as f: # (the checker's own are this checkout's, with --rev too)
        its = dict(re.findall(r"#define (SC_FLAGS_\w+) (\d+)", f.read()))
    for k in [k for k in its if not k.endswith("_N")]:
        first, last = int(its[k]), int(its[k]) + int(its[k + "_N"]) - 1
        for lo, hi, name in used:
            if first <= hi and last >= lo:
                sys.exit(f"savecheck: its own flags {first}-{last} (sc_host.h, {k}) are {name}'s ({lo}-{hi}, save_words.h)")
        if last >= 8192 or first < 5667:
            sys.exit(f"savecheck: its own flags {first}-{last} (sc_host.h, {k}) aren't free ones of the save")

    if a.mistakes:
        def search(folder):
            finds = []
            for world, more in ((1, ["--depth", str(a.depth)]), (1, ["--depth", "2", "--faults"]),
                                (2, ["--depth", str(a.depth)])):
                r = run([os.path.join(a.out, "savecheck.exe")] + notes + ["--dll", os.path.join(folder, "sc_game.dll"), "--world",
                         str(world), "--quick"] + more)
                finds += [re.sub(r"019b[0-9a-f]+", "ID", re.split(r"\n(?:orders|\n)", t)[0].rstrip())
                          for t in r.stdout.split("FOUND: ")[1:]]
                if "CRASH at " in r.stdout:
                    finds.append("it stops: " + r.stdout[-300:])
                elif r.returncode not in (0, 1):
                    print("(the checker itself failed in world %d: %s)" % (world, r.stdout[-300:].strip()), flush=True)
            with open(os.path.join(HERE, "orders.json"), encoding="utf-8") as f:
                known = [o for o in json.load(f) if not o.get("from") and (not o.get("old") or a.old in o["old"].split())]
            def kept(o):
                for _ in range(3): # (again when the checker itself failed: too little memory left)
                    r = run([os.path.join(a.out, "savecheck.exe")] + notes + ["--dll", os.path.join(folder, "sc_game.dll"),
                             "--devices", "--world", str(o["world"]), "--order", o["order"]] +
                            (["--old", os.path.join(old, "sc_game.dll")] if o.get("old") else []))
                    if goes_wrong(r) is not None:
                        return goes_wrong(r)
                print("(the checker itself failed three times on the order kept for: %s)" % o["name"], flush=True)
                return 0
            with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
                finds += ["the order kept for: " + o["name"] for o, code in zip(known, ex.map(kept, known)) if code]
            return finds
        return mistakes(a, search)
    def one(world):
        cmd = [os.path.join(a.out, "savecheck.exe")] + notes + ["--dll", os.path.join(a.out, "sc_game.dll"), "--world", str(world),
               "--depth", str(a.depth)]
        cmd += ["--faults"] * a.faults + ["--fast-display"] * a.fast_display + ["--log"] * a.log
        cmd += ["--old", os.path.join(old, "sc_game.dll")] if old else []
        cmd += ["--devices"] * a.devices
        cmd += ["--random", str(a.random), "--length", str(a.length), "--seed", str(a.seed)] if a.random else []
        cmd += ["--limit", str(a.limit)] if a.limit else []
        cmd += ["--order", a.order] if a.order else []
        said = os.path.join(a.out, "world%d.txt" % world) # (to look at while it runs)
        with open(said, "w") as f:
            code = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT, creationflags=LOW).returncode
        with open(said, encoding="utf-8", errors="replace") as f:
            return world, code, named(f.read(), a.out)

    bad = len(fresh)
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        runs = list(ex.map(one, a.world or ([1] if a.order else [0, 1, 2, 3, 4, 5, 6, 7])))
    for world, code, text in runs:
        finds = [re.split(r"\n(?:orders|\n)", t)[0].rstrip() for t in text.split("FOUND: ")[1:]]
        if code not in (0, 1) or (code and not finds and not a.order):
            print("THE CHECKER STOPPED (exit %d) in world %d: the save code did something it has no stand-in for, or it "
                  "broke. Its last lines:" % (code, world))
        if a.order or code not in (0, 1) or (code and not finds):
            print(text)
        if not a.order:
            kinds = {}
            for f in finds:
                kinds.setdefault(f.split("\n")[0], []).append(f)
            print("== world %d: %d kinds of find, %d orders" % (world, len(kinds), len(finds)))
            for k, v in kinds.items():
                print("\n%s (%d)" % (k, len(v)))
                for f in v[:1 if a.brief else 6]:
                    print("\n".join(f.split("\n")[1:]) + "\n")
            print("\n".join([l for l in text.splitlines() if l.startswith(("orders", "seed"))][-3:]))
        bad |= code != 0
    # the orders that once lost or doubled something (orders.json): each must go well
    if not (a.order or a.world):
        with open(os.path.join(HERE, "orders.json"), encoding="utf-8") as f:
            known = json.load(f)
        wrong = 0
        left = [o for o in known if o.get("old") and a.old not in o["old"].split()] # (played with one of those releases at hand only)
        known = [o for o in known if o not in left]
        if left:
            print("== %d of the orders need --old %s: not played" % (len(left), left[0]["old"].replace(" ", " or ")))
        for o in known:
            disk = []
            if o.get("from"): # (a disk another world's order leaves: files never in the shared storage)
                disk = ["--disk", os.path.join(a.out, "from")]
                shutil.rmtree(disk[1], ignore_errors=True)
                run([os.path.join(a.out, "savecheck.exe")] + notes + ["--dll", os.path.join(a.out, "sc_game.dll"), "--world",
                     str(o["from"]["world"]), "--order", o["from"]["order"], "--dump", disk[1]])
            r = run([os.path.join(a.out, "savecheck.exe")] + notes + ["--dll", os.path.join(a.out, "sc_game.dll"), "--devices",
                     "--world", str(o["world"]), "--order", o["order"]] + disk + ["--fast-display"] * o.get("fast_display", False) +
                    (["--old", os.path.join(old, "sc_game.dll")] if o.get("old") else []))
            # (missing: all goes well up to the last load, which says that the finished story isn't on this device)
            steps = re.findall(r"^   -> (.*?) ?$", r.stdout, re.M)
            missing = (r.returncode == 1 and len(steps) == len(o["order"].split(",")) and set(steps) == {"well"})
            if not missing if o.get("missing") else r.returncode:
                wrong += 1
                print("\nSTILL THERE: %s\n%s" % (o["name"], "\n".join(
                    l for l in named(r.stdout, a.out).splitlines() if not re.match(r"\s+\w+ U/", l))))
        print("== orders once lost by: %d, %d still go wrong" % (len(known), wrong))
        bad |= wrong != 0
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
