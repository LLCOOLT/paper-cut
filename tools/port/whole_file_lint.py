#!/usr/bin/env python3
"""A file that is read whole and written back whole is read the way that tells "none" from "not now".

Another program can hold a file for a moment (a virus scanner, a backup, a cloud folder that hasn't brought it yet). A
list read with a plain fopen, SDL_LoadFile or portfile::readFile is then an empty one, and the next change writes that
over what the player had: his notes, his bests, his discs, his settings from before. There is one way for such a file:

  C     portKeptOpen, portKeptHeld (port/include/port/file_write.h); a record with a copy beside it: portRecordOpen
        (port/include/port/record_file.h)
  C++   portfile::readKept, readKeptSoon (port/settings/file_util.h)

They answer "there, and not read"; the reader asks again when it next needs it and joins what came meanwhile, and until
then neither side's writers put anything over the file. This lint (ctest whole_file_lint) goes through the port's sources
and fails when a file is both read by a plain call and written whole in the same source, unless one of the calls above
reads it there. Two paths are the same file when they end in the same name ("bests.txt"), or come from the same function
(defaultsPath()). What is no list of the player's (a cache made again, a note written fresh each time) stands in FINE, with
the reason. A file read in one source and written in another isn't seen: keep the two together.

  python tools/port/whole_file_lint.py [repo root] [--all]    --all: each file it knows, and how it is read
  python tools/port/whole_file_lint.py --self-test
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from leaving_lint import bare  # noqa: E402

FOLDERS = ("port/src", "port/settings", "port/mods", "port/archipelago", "port/touch")

# (source, file): why a plain read is right there
MADE_AGAIN = "made again from the disc or the linked game when it isn't there"
CHOICE = "one choice, written only as the player makes it anew; what was read is no part of it"
NOTE = "a note the program writes fresh each time; what was read is no part of it"
FINE = {
    ("port/settings/features/app_data_core.cpp", "import.txt"): NOTE,
    ("port/settings/features/app_data_core.cpp", "journalPath()"): "the move's own journal: held, it is no finished move (recover)",
    ("port/settings/features/app_data_core.cpp", "restore.txt"): NOTE,
    ("port/settings/features/crowd_control.cpp", "channelFile()"): CHOICE,
    ("port/settings/features/crowd_control.cpp", "youtubeKeyFile()"): CHOICE,
    ("port/settings/features/daily.cpp", "namePath()"): CHOICE,
    ("port/settings/features/file_browser.cpp", "lastFile()"): CHOICE,
    ("port/settings/features/level_code.cpp", "portLevelsDir()"): "a level that can't be read isn't shared; a code's is written to a name of its own",
    ("port/settings/features/mem_guard.cpp", "sRecord"): NOTE,
    ("port/settings/features/mods_browse.cpp", "cachePath()"): "the site's list as last fetched: fetched again",
    ("port/settings/features/raid.cpp", "namePath()"): CHOICE,
    ("port/settings/features/remake_icons.cpp", "makingPath()"): MADE_AGAIN,
    ("port/settings/features/remake_icons.cpp", "readyPath()"): MADE_AGAIN,
    ("port/settings/features/remake_ui.cpp", "genDir()"): MADE_AGAIN,
    ("port/settings/features/remake_ui.cpp", "makingPath()"): MADE_AGAIN,
    ("port/settings/features/remake_ui.cpp", "readyPath()"): MADE_AGAIN,
    ("port/settings/features/replay.cpp", "sidecarPath()"): "a replay's ghost, made again by watching it: whole, never joined",
    ("port/settings/features/report_problem.cpp", "userFile()"): "read into a report; what it writes is the report's own",
    ("port/settings/features/restorations.cpp", "cachePath()"): MADE_AGAIN,
    ("port/settings/features/save_files.cpp", "becamePath()"): "one id, written fresh; not read, a warp's file is the one it was made of",
    ("port/settings/features/save_files.cpp", "besideAt()"): "copied by copyRecord, which refuses a source not read whole",
    ("port/settings/features/save_files.cpp", "besidePath()"): "copied by copyRecord, which refuses a source not read whole",
    ("port/settings/features/save_files.cpp", "empty()"): "borrowedReads: opened only to see that nothing holds it",
    ("port/settings/features/save_files.cpp", "info.txt"): CHOICE,
    ("port/settings/features/save_files.cpp", "nextRunPath()"): "one start's word for the next, which takes it away; not read, it stays for the one after",
    ("port/settings/features/save_files.cpp", "r.path"): "a slot's record: read for its name here, moved whole (the game's own reader has portRecordOpen)",
    ("port/settings/features/save_files.cpp", "save.bin"): "written from the card's image; adopt() keeps one that is there and reads short",
    ("port/settings/features/save_files.cpp", "seenPath()"): NOTE,
    ("port/settings/features/save_manager.cpp", "allDir()"): "a mark beside a backup, written with it",
    ("port/settings/features/save_transfer.cpp", "portResumePath()"): "read to be sent, written whole as received",
    ("port/settings/features/saves.cpp", "cardDir()"): "a save that can't be read isn't copied, and one written over is backed up first (backUp)",
    ("port/settings/features/texture_packs.cpp", "cacheDir()"): "made again from the pack's own file",
    ("port/settings/features/translations.cpp", "files.txt"): "written with its new folder, before that has its name",
    ("port/settings/features/translations.cpp", "translation.txt"): "written with its new folder, before that has its name",
    ("port/settings/features/update_install.cpp", "files.txt"): "the program's own files, listed afresh by each update",
    ("port/settings/features/worker_pipelines.cpp", "sNotePath"): "the pipelines built before, kept to build them ahead: noted again",
    ("port/settings/launcher_ui.cpp", "disc_probe_2.txt"): "what the discs say, kept to look less often: looked at again",
    ("port/settings/launcher_ui.cpp", "l.lastFile"): CHOICE,
    ("port/settings/tr.cpp", "pack.txt"): "written only where there is none",
    ("port/mods/mods.cpp", "startingPath()"): NOTE,
    ("port/src/aurora/disc_aurora.c", "disc.txt"): CHOICE,
    ("port/src/aurora/folder_sync_aurora.c", "path()"): "a save there that can't be read is counted as failed, and nothing written (save_sync_aurora.c one)",
    ("port/src/aurora/gpu_start_aurora.c", "sPath"): "the graphics APIs that ended a start: not read, each is tried again",
    ("port/src/aurora/resume_aurora.c", "job->txt"): NOTE,
    ("port/src/aurora/resume_aurora.c", "portResumePath()"): "quick resume's save, written whole from the game; a held one is waited for (portFopenSoon)",
    ("port/src/aurora/save_sync_aurora.c", "%s.gci"): "a kept copy under a new name, read back to see that it is whole",
    ("port/src/aurora/settings_aurora.c", "%s%ssettings.txt"): "its own way: PORT_HOLD_SAVES_UNREAD (loadWhole)",
    ("port/src/aurora/settings_aurora.c", "sPath"): "its own way: PORT_HOLD_SAVES_UNREAD (loadWhole)",
    ("port/src/aurora/settings_aurora.c", "settings.txt"): "its own way: PORT_HOLD_SAVES_UNREAD (loadWhole)",
    ("port/src/aurora/story_recap_aurora.c", "playedPath()"): NOTE,
    ("port/src/common/achievements_pc.c", "%s.txt"): "another slot's whole record copied to this one's",
    ("port/src/common/char_pack_pc.c", "choicePath()"): CHOICE,
    ("port/src/common/more_music_pc.c", "tracks.txt"): "written only where there is none",
    ("port/src/common/pm64_pc.c", "cachePath()"): MADE_AGAIN,
    ("port/src/common/pm64_pc.c", "checkedPath()"): MADE_AGAIN,
    ("port/src/common/pm64_pc.c", "sourcePath()"): CHOICE,
    ("port/src/common/pm64_poses_pc.cpp", "cachePath()"): MADE_AGAIN,
    ("port/src/common/remake_msg_voice_pc.c", "cachePath()"): MADE_AGAIN,
    ("port/src/common/remake_music_pc.c", "foundPath()"): MADE_AGAIN,
    ("port/src/common/remake_music_pc.c", "remake_music_folder.txt"): CHOICE,
    ("port/src/common/remake_sound_tables_pc.c", "cachePath()"): MADE_AGAIN,
    ("port/src/common/remake_subswitch_pc.cpp", "cachePath()"): MADE_AGAIN,
    ("port/src/common/sfx_levels_pc.c", "filePath()"): MADE_AGAIN,
    ("port/src/common/sfx_levels_pc.c", "sHash"): "no path: its own readFile and writeFile take the table's number",
    ("port/src/common/spm_pc.c", "source.txt"): CHOICE,
    ("port/src/common/sticker_star_pc.c", "source.txt"): CHOICE,
}

# what opens or reads a whole file: name, the path's place among the arguments, the mode's (None: always a read)
READS = [("portFopen", 0, 1), ("portFopenSoon", 0, 1), ("openUtf8", 0, 1), ("fopen", 0, 1), ("SDL_IOFromFile", 0, 1),
         ("SDL_LoadFile", 0, None), ("readFile", 0, None), ("readAll", 0, None), ("readText", 0, None),
         ("readHostFile", 0, None), ("portTracksFileRead", 0, None)]
KEPT = [("portKeptOpen", 0, None), ("readKept", 0, None), ("readKeptSoon", 0, None), ("portRecordOpen", 0, None)]
WRITES = [("portFileWriteOpen", 0, None), ("portFileWriteAll", 0, None), ("writeAll", 0, None), ("writeFile", 0, None),
          ("SDL_SaveFile", 0, None), ("portRename", 1, None), ("portRenameQuick", 1, None), ("SDL_RenamePath", 1, None),
          ("portFileWriteClose", 1, None), ("portFileWriteCloseQuick", 1, None), ("portFileWriteCloseLater", 1, None),
          ("writeText", 0, None), ("portBgReplace", 0, None), ("portFileWriteAllSdl", 0, None),
          ("portFileWriteAllSdlQuick", 0, None)]
NAME = re.compile(r'"[^"]*?([\w%.-]+\.(?:txt|json|ini|bin|gci|dat|csv|lst|cfg|toml|vdf|tsv|ini|yaml|sav|state|log))"')
MAKER = re.compile(r"\b((?!snprintf|sizeof|std|string|c_str|data|size|portSettingsUserPath|portPracticeUserDir|userDir|"
                   r"portTr\w*|if|for|while|return|SDL_\w+|resolvePath|storePath|dirOf|join|move|to_string)[A-Za-z_]\w*)\s*\(")


def comments_out(text):
    """the comments' text blank, the strings kept"""
    out = []
    for m in re.finditer(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|//[^\n]*|/\*.*?\*/|[^"\'/]+|/', text, re.S):
        s = m[0]
        out.append(re.sub(r"[^\n]", " ", s) if s.startswith(("//", "/*")) else s)
    return "".join(out)


def arguments(text, at):
    """the arguments of the call whose bracket opens at at"""
    out, depth, start, i = [], 0, at + 1, at
    while i < len(text):
        c = text[i]
        if c in "\"'":
            q = i + 1
            while q < len(text) and text[q] != c:
                q += 2 if text[q] == "\\" else 1
            i = q
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                out.append(text[start:i].strip())
                return out
        elif c == "," and depth == 1:
            out.append(text[start:i].strip())
            start = i + 1
        i += 1
    return out


HEAD = re.compile(r"\b([A-Za-z_]\w*)\s*\(((?:[^()]|\([^()]*\))*)\)\s*(?:const|noexcept|override|\s)*$")


def functions(text):
    """(start, end, name, its parameters' names) of each function's body, by the brackets: a namespace's, a struct's and
    extern "C"'s are gone into"""
    found, i, stack = [], 0, []
    for m in re.finditer(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|[{}]', text):
        if m[0] == "{":
            head = text[max(text.rfind(";", 0, m.start()), text.rfind("}", 0, m.start()), text.rfind("{", 0, m.start())) + 1:m.start()]
            outer = not stack or stack[-1] == "into"
            into = outer and re.search(r"\b(namespace|struct|class|enum|union)\b[^()]*$|extern\s+\"C\"\s*$", head)
            if outer and not into:
                own = HEAD.search(head)
                names = [re.search(r"([A-Za-z_]\w*)\s*(?:\[[^\]]*\]\s*)?(?:=.*)?$", p.strip(), re.S) for p in own[2].split(",")] if own else []
                stack.append((m.start(), own[1] if own else "", [n[1] if n else "" for n in names]))
            else:
                stack.append("into" if into else "in")
        elif m[0] == "}" and stack:
            began = stack.pop()
            if isinstance(began, tuple):
                found.append((began[0], m.end()) + began[1:])
    return found


def ends_in(expr, body, before, depth=0):
    """what the path in expr is known by: the file's name in it, or the function that makes it; None not known"""
    names = NAME.findall(expr)
    if names:
        return names[-1]
    makers = [x for x in MAKER.findall(expr)]
    if makers:
        # (a maker that takes a name of its own: userFile(file, sizeof(file), "tracks.txt") has it above)
        return makers[-1] + "()"
    var = re.match(r"^[&*(]*([A-Za-z_][\w.>-]*?)(?:\.c_str\(\))?\)*$", expr.strip())
    if var is None or depth > 3:
        return None
    v = var[1]
    # the last thing put in the variable before the call: "v = ...;", "T v(...)", a function given it, first or after a
    # file's name (userFile("x.bin", v, sizeof(v)))
    best = None
    for m in re.finditer(r"(?<![\w.])%s\s*(?:\[[^\]]*\]\s*)?=\s*([^;=][^;]*);|\b(\w+)\s*\(\s*(?:\"[^\"]*\"\s*,\s*)?%s\s*,|"
                         r"\bstd::string\s+%s\s*\(([^;]*)\)\s*;" % (re.escape(v), re.escape(v), re.escape(v)), body[:before]):
        if m[1] is not None:
            best = (m[1], m.start())
        elif m[3] is not None:
            best = (m[3], m.start())
        elif m[2] not in ("sizeof", "if", "strlen", "portRemove", "portMkdir", "portFopen", "portPathKind") and not any(
                m[2] == x[0] for x in READS + KEPT + WRITES):
            args = arguments(body, body.index("(", m.start()))
            if not any("sizeof" in a or re.match(r"^\w*(size|cap|len|n)$", a) for a in args):
                continue  # (it is handed the path, and doesn't make it)
            text = ", ".join(a for a in args if a != v)
            names = NAME.findall(text)
            best = ('"%s"' % names[-1] if names else m[2] + "()", m.start()) if m[2] != "snprintf" or names else best
    if best is None:
        return v if re.match(r"s[A-Z]\w*$", v) or "." in v or "->" in v else None  # (a file-wide path, a member's)
    return ends_in(best[0], body, best[1], depth + 1) if best[0] != expr else None


def any_of(table):
    return re.compile(r"(?<![\w.>])(?:portfile::)?(%s)\s*\(" % "|".join(x[0] for x in table))


ANY = {id(t): any_of(t) for t in (READS, KEPT, WRITES)}


def calls(text, table, body, base, own=()):
    """(what file, the line, its path's own words) of each call in body of one of table, or of own (its source's own)"""
    places = {x[0]: x[1:] for x in list(own) + table}
    for m in (any_of(list(own) + table) if own else ANY[id(table)]).finditer(body):
        place, mode = places[m[1]]
        args = arguments(body, m.end() - 1)
        if len(args) <= max(place, mode or 0):
            continue
        if mode is not None and not re.match(r'^"r', args[mode]):
            continue
        key, line = ends_in(args[place], body, m.start()), text.count("\n", 0, base + m.start()) + 1
        yield key, line, args[place]
        everywhere = re.match(r"^(s[A-Z]\w*)(?:\.c_str\(\))?$", args[place])
        if everywhere and everywhere[1] != key:
            yield everywhere[1], line, args[place]  # (a file-wide path, set here, used under its own name elsewhere)


def of_its_own(text, bodies, table):
    """the source's functions that hand a path of theirs on to one of table: readPairs(path) opens it"""
    out = []
    for start, end, name, params in bodies:
        if name == "" or any(name == x[0] for x in READS + KEPT + WRITES):
            continue
        body = text[start:end]
        for _, _, said in calls(text, table, body, start):
            var = re.match(r"^([A-Za-z_]\w*)(?:\.c_str\(\))?$", said)
            if var and var[1] in params and re.search(r"(?<![\w.])%s\s*=[^=]" % var[1], body) is None:
                out.append((name, params.index(var[1]), None))
                break
    return out


def look(name, text):
    plain, kept, whole = {}, set(), {}
    if ANY[id(WRITES)].search(text) is None:
        return plain, kept, whole
    text = comments_out(text)
    bodies = functions(text)
    tables = [(t, of_its_own(text, bodies, t)) for t in (READS, KEPT, WRITES)]
    asks = {x[0] for x in tables[1][1]}  # (a function that reads it either way asks again)
    tables[0] = (READS, [x for x in tables[0][1] if x[0] not in asks])
    for start, end, _, _ in bodies:
        body = text[start:end]
        for (table, own), found in zip(tables, (plain, {}, whole)):
            for key, line, _ in calls(text, table, body, start, own):
                if key is not None:
                    found.setdefault(key, line)
                    if table is KEPT:
                        kept.add(key)
    return plain, kept, whole


def judge(name, text):
    plain, kept, whole = look(name, text)
    return ["%s:%d: %s is read by a plain call and written whole at line %d: held by another program it is taken for an "
            "empty one, and what the player had is written over (portKeptOpen, portfile::readKept)" %
            (name, plain[k], k, whole[k]) for k in sorted(plain) if k in whole and k not in kept and (name, k) not in FINE]


def sources(root):
    for folder in FOLDERS:
        for at, _, files in os.walk(os.path.join(root, folder)):
            for f in sorted(files):
                if f.endswith((".c", ".cpp", ".inc", ".h", ".mm", ".m")):
                    path = os.path.join(at, f)
                    with open(path, encoding="utf-8", errors="replace") as h:
                        yield os.path.relpath(path, root).replace("\\", "/"), h.read()


def self_test():
    bad = [
        # a list in C, its path made by a function
        'static void path(char* out, size_t n) {\n  snprintf(out, n, "%s/x.txt", portPracticeUserDir());\n}\n'
        'static void rd(void) {\n  char p[99];\n  path(p, sizeof(p));\n  f = portFopen(p, "r");\n}\n'
        'static void wr(void) {\n  char p[99];\n  path(p, sizeof(p));\n  if ((f = portFileWriteOpen(p, "w")) != NULL) {\n  }\n}\n',
        # the same by its name, renamed over
        'static void rd(void) {\n  snprintf(p, sizeof(p), "%s/mail.txt", dir);\n  f = portFopen(p, "rb");\n}\n'
        'static void wr(void) {\n  snprintf(p, sizeof(p), "%s/mail.txt", dir);\n  portRename(tmp, p);\n}\n',
        # C++
        'namespace {\nstd::string file() { return dir + "/a.json"; }\nvoid rd() {\n  const std::string t = portfile::readFile(file());\n}\n'
        'void wr() {\n  portfile::writeAll(file(), t.data(), t.size());\n}\n}\n',
        'void add() {\n  const std::string path = modsDir() + "/mods.txt";\n  std::string text = portfile::readFile(path);\n'
        '  portfile::writeAll(path, text);\n}\n',
        # the name first; by functions of the source's own
        'static void rd(void) {\n  userFile("c.bin", p, sizeof(p));\n  f = portFopen(p, "rb");\n}\n'
        'static void wr(void) {\n  userFile("c.bin", p, sizeof(p));\n  portFileWriteAll(p, &s, sizeof(s));\n}\n',
        # a path set where it is read, and written by its variable alone elsewhere
        'void init() {\n  sPath = user + "/a.json";\n  void* d = SDL_LoadFile(sPath.c_str(), &n);\n}\n'
        'void save() {\n  portfile::writeAll(sPath, t);\n}\n',
        'Pairs readPairs(const std::string& path) {\n  FILE* f = portFopen(path.c_str(), "r");\n}\n'
        'void put(const std::string& path, const std::string& t) {\n  portfile::writeAll(path, t);\n}\n'
        'void swap() {\n  auto a = readPairs(defaultsPath());\n  put(defaultsPath(), a);\n}\n',
    ]
    good = [
        'static void rd(void) {\n  path(p, sizeof(p));\n  f = portKeptOpen(p, "r", &sRead);\n}\n'
        'static void wr(void) {\n  path(p, sizeof(p));\n  f = portFileWriteOpen(p, "w");\n}\n',
        'void rd() {\n  t = portfile::readKept(file(), read);\n}\nvoid wr() {\n  portfile::writeAll(file(), t);\n}\n',
        'void rd() {\n  t = portfile::readFile(one());\n}\nvoid wr() {\n  portfile::writeAll(other(), t);\n}\n',
        # (said in a comment)
        'void rd() {\n  // portFopen(file(), "r")\n}\nvoid wr() {\n  portfile::writeAll(file(), t);\n}\n',
    ]
    wrong = [t for t in bad if not judge("bad", t)] + [t for t in good if judge("good", t)]
    for t in wrong:
        print("self-test: judged wrongly:\n" + t)
    print("whole_file_lint: self-test %s" % ("FAILED" if wrong else "ok"))
    return 1 if wrong else 0


def main():
    if "--self-test" in sys.argv:
        return self_test()
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    root = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    finds, n, files, seen = [], 0, 0, set()
    for name, text in sources(root):
        plain, kept, whole = look(name, text)
        files += 1
        n += len([k for k in whole if k in kept])
        finds += judge(name, text)
        seen |= {(name, k) for k in plain if k in whole and k not in kept}
        if "--all" in sys.argv:
            for k in sorted(whole):
                print("%-9s %s %s" % ("kept" if k in kept else "plain" if k in plain else "not read", name, k))
    finds += ["tools/port/whole_file_lint.py: FINE has %s, %s, which is read and written so no more: take it out" % k
              for k in FINE if k not in seen]
    print("\n".join(finds))
    print("whole_file_lint: %d sources, %d files read the way that asks again, %d finds" % (files, n, len(finds)))
    return 1 if finds else 0


if __name__ == "__main__":
    sys.exit(main())
