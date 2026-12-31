#!/usr/bin/env python3
"""path_lint: a file path is never made from, or turned into, plain text in the system's code page.

Paper Cut's paths are UTF-8. On Windows std::filesystem::path(std::string), its string() and a stream opened by a
std::string read and write the system's code page instead: a user folder named José was another folder there, and on a
Japanese, Korean or Chinese Windows a name its code page can't take threw std::system_error, which nothing caught.

The rule, in port/settings, port/mods and port/archipelago (.cpp, .inc, .h):
  - port/settings/hd: `namespace fs = hdfs;` (hd_path.h), whose paths are UTF-8 both ways; std::filesystem::path only in
    files that make it from a std::u8string;
  - elsewhere: fs::path( ... ) from a std::u8string (or wide text) only, no .string() or .generic_string() of a path,
    and no stream opened by plain text;
  - everywhere: portFopen (port/file_pc.h) or portfile's, never std::fopen of a path that isn't a fixed one (the notes of
    built effects were written but never read back under such a name). OPENS has the files that may.
A line that is right for a reason says so: // path_lint: <why>. Files for phones only are in PHONES.

  python tools/port/path_lint.py [--selftest]
"""
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ROOTS = ["port/settings", "port/mods", "port/archipelago"]
PHONES = {"port/settings/features/app_data_core.cpp": "the phones' backups: UTF-8 is their systems' own",
          "port/archipelago/rando_fullrun.cpp": "a test tool"}
OPENS = {"port/settings/tr.cpp": "$TTYD_TR_MISS, a test's list",
         "port/settings/features/gpu_driver.cpp": "Android's, and a test's feed",
         "port/settings/features/update_check.cpp": "a test's feed",
         "port/settings/features/room_light_termdump.cpp": "a test's pictures",
         "port/settings/features/sample_prof.cpp": "a measuring run's list",
         "port/settings/hd/remake_3d.cpp": "a check's dump",
         "port/settings/hd/remake_3d_stage.inc": "a check's dump",
         "port/settings/hd/remake_fx.cpp": "a check's dump"}
OPEN = re.compile(r'\b(?:std::)?fopen\(\s*(?!")')
STD = re.compile(r'namespace\s+fs\s*=\s*(::)?std::filesystem\s*;')
HDFS = re.compile(r'namespace\s+fs\s*=\s*hdfs\s*;')
MADE = re.compile(r'\b(?:fs|filesystem)::path(?:\s+\w+)?\s*[({](?!\s*(?:[)}]|const\b))')
FINE = re.compile(r'u8string|char8_t|wstring|wchar_t|lpRemoteName|L"')
BACK = re.compile(r'(?:\.|->)(?:generic_)?string\(\)')
STREAM = re.compile(r'std::[io]?fstream\s+\w+\s*[({]\s*([^;]*)')


def code_of(src):
    """comments out, lines kept; the lines that say why they are right are dropped too"""
    src = re.sub(r'[^\n]*// path_lint: [^\n]*', '', src)
    return re.sub(r'/\*.*?\*/|//[^\n]*', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), src, flags=re.S)


def check(rel, src, hdfs):
    """[(line, what)]; hdfs: fs is hdfs in this file (an .inc of port/settings/hd is part of such a file)"""
    out = []
    code = code_of(src)
    in_hd = rel.startswith("port/settings/hd/")
    if in_hd and rel.endswith("hd_path.h"):
        return out
    for no, line in enumerate(code.split('\n'), 1):
        std_path = re.search(r'std::filesystem::path\b', line)
        m = MADE.search(line)
        if m and not FINE.search(line) and (std_path or not hdfs):
            out.append((no, "a path made from plain text"))
        if not hdfs and BACK.search(line) and re.search(r'path|filename|dir|stem|extension', line, re.I):
            out.append((no, "a path turned into plain text"))
        s = STREAM.search(line)
        if s and not re.search(r'path|Path|\bat\(', s.group(1)) and s.group(1).strip() and not s.group(1).startswith('"'):
            out.append((no, "a stream opened by plain text"))
        if OPEN.search(line) and rel not in OPENS:
            out.append((no, "a file opened by plain text (portFopen, port/file_pc.h)"))
    return out


def main():
    bad, files = [], 0
    for root in ROOTS:
        for folder, dirs, names in os.walk(os.path.join(REPO, root)):
            dirs.sort()
            for name in sorted(names):
                if not name.endswith((".cpp", ".inc", ".h")):
                    continue
                path = os.path.join(folder, name)
                rel = os.path.relpath(path, REPO).replace(os.sep, "/")
                if rel in PHONES:
                    continue
                with open(path, encoding="utf-8", errors="replace") as f:
                    src = f.read()
                files += 1
                in_hd = rel.startswith("port/settings/hd/")
                hdfs = bool(HDFS.search(src)) or (in_hd and name.endswith(".inc"))
                if in_hd and STD.search(src) and "u8string" not in src:
                    bad.append(f"{rel}: fs is std::filesystem (use hd_path.h's hdfs)")
                bad += [f"{rel}:{no}: {what}" for no, what in check(rel, src, hdfs)]
    for b in bad:
        print(b)
    print(f"path_lint: {files} files, {len(bad)} plain paths" if bad else f"path_lint: ok ({files} files)")
    return 1 if bad else 0


def selftest():
    hd, other = "port/settings/hd/x.cpp", "port/mods/x.cpp"
    told = [(hd, "const std::filesystem::path p(text);", True), (other, "const fs::path p(text);", False),
            (other, "fs::exists(fs::path(dir), ec);", False), (other, "out = it->path().filename().string();", False),
            (other, "std::ifstream in(file);", False),
            (other, 'if (FILE* f = std::fopen(sPath.c_str(), "rb")) {', False), (hd, "  std::ifstream in(f);", True)]
    fine = [(hd, "const fs::path p = fs::path(root()) / \"map\";", True), (hd, "return p.string();", True),
            (hd, "std::ifstream in{fs::path(f)};", True), (other, "return fs::path(std::u8string(s.begin(), s.end()));", False),
            (other, "std::ofstream f(u8path(tmp), std::ios::binary);", False), (other, "// fs::path(text)", False),
            (other, 'FILE* f = portFopen(sPath.c_str(), "rb");', False), (other, 'std::fopen("/proc/meminfo", "r")', False),
            (other, "const std::string s = stream.string();", False), (other, "void at(const fs::path& p);", False),
            (other, "fs::path toPath(const std::string& s) {", False)]
    ok = True
    for rel, line, hdfs in told:
        if not check(rel, line, hdfs):
            print("not told:", line)
            ok = False
    for rel, line, hdfs in fine:
        if check(rel, line, hdfs):
            print("told, and fine:", line, check(rel, line, hdfs))
            ok = False
    print("path_lint selftest:", "ok" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(selftest() or main() if "--selftest" in sys.argv else main())
