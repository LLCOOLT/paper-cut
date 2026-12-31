#!/usr/bin/env python3
"""What the game does as it is put away, ended or quit really happens, and its end waits for no thread.

SDL gives a phone's six app events (SDL_EVENT_WILL_ENTER_BACKGROUND, DID_ENTER_BACKGROUND, TERMINATING, LOW_MEMORY,
WILL_ENTER_FOREGROUND, DID_ENTER_FOREGROUND) to its event watches only and never queues them, and Aurora's exit
(portQuitNow, port/src/aurora/quit_aurora.c) comes before SDL_EVENT_QUIT is handed on: a handler that is fed from the
queue (portSettingsEvent, an overlay's event, vi_aurora.c's handleEvents) waits for them in vain. 0.7.1 wrote quick
resume there, and on no phone was it ever written as the app was put away. This lint (ctest leaving_lint) fails when

- one of the seven is asked for in a function its file doesn't give to SDL_AddEventWatch (making one, ".type = ..." or tellWatches, is fine);
- a std::condition_variable of a file's own is an object, not a reference to one made with new: exit() destroys it, and
  glibc's then waits for the thread that waits on it, for good. The same in a struct of which such an object is made;
- a function that ends the run as asked (portQuitMark) in the game doesn't first write what the file's records have
  counted (portFileRecordsSave with portBgFlush or portBgFlushFor, or portFileRecordsFlush).

  python tools/port/leaving_lint.py [repo root]
  python tools/port/leaving_lint.py --self-test
"""
import os
import re
import sys

EVENTS = ("SDL_EVENT_WILL_ENTER_BACKGROUND", "SDL_EVENT_DID_ENTER_BACKGROUND", "SDL_EVENT_TERMINATING",
          "SDL_EVENT_LOW_MEMORY", "SDL_EVENT_WILL_ENTER_FOREGROUND", "SDL_EVENT_DID_ENTER_FOREGROUND", "SDL_EVENT_QUIT")
ASKED = re.compile(r"\b(%s)\b" % "|".join(EVENTS))
MADE = re.compile(r"(?:\.type\s*=\s*|\btellWatches\()$")  # (tellWatches: quit_aurora.c's, for tests)
FUNCTION = re.compile(r"^(?![#/ }\t])[^;=]*?([A-Za-z_]\w*)\s*\([^;]*$")
WAITER = re.compile(r"^(?:static\s+|inline\s+)*std::condition_variable(?:_any)?\s+[A-Za-z_]")


ENDS = re.compile(r"(?<!void )\bportQuitMark\s*\((?!\s*\"closed at the disc picker)") # (that one: no game yet)


def bare(text):
    """without its comments, lines kept"""
    keep = lambda m: re.sub(r"[^\n]", " ", m[0])
    return re.sub(r"//[^\n]*", keep, re.sub(r"/\*.*?\*/", keep, text, flags=re.S))


def holders(text):
    """the structs a std::condition_variable is in: their names, and the objects made of one as it is written. (Not one
    whose end waits for its threads first)"""
    names, objects = set(), []
    if "condition_variable" not in text:
        return names, objects
    for m in re.finditer(r"^([^\S\n]*(?:static\s+|inline\s+)*)(?:struct|class)\b[^\S\n]*(\w*)[^;{}()=]*\{", text, re.M):
        depth, end = 1, m.end()
        while end < len(text) and depth:
            depth += {"{": 1, "}": -1}.get(text[end], 0)
            end += 1
        inside = text[m.end():end]
        if re.search(r"\bstd::condition_variable(?:_any)?\s+\w", inside) and not re.search(r"~\w+\(\)[^~]*\.join\(", inside):
            if m[2]:
                names.add(m[2])
            made = re.match(r"\s*([A-Za-z_]\w*)\s*[;,={\[]", text[end:])
            if made and "typedef" not in m[1]:
                objects.append((text.count("\n", 0, end) + 1, made[1]))
    return names, objects


def look(name, text, structs=frozenset()):
    finds = []
    text = bare(text)
    names, objects = holders(text)
    structs = structs - set(re.findall(r"\b(?:struct|class)\s+(\w+)[^;{}()]*\{", text)) if structs else structs  # (its own of that name)
    made = re.compile(r"^(?:(?:static\s+|inline\s+)*|\s+static\s+)(?:\w+::)*(?:%s)\s+[A-Za-z_]\w*\s*(?:\[[^]]*\]\s*)?[;,={]"
                      % "|".join(sorted(names | structs) or [r"(?!)"]))
    for i, what in objects:
        finds.append("%s:%d: %s has a std::condition_variable that exit() destroys while a thread may wait on it: a "
                     "reference to one made with new" % (name, i, what))
    watched = set(re.findall(r"SDL_AddEventWatch\s*\(\s*([A-Za-z_]\w*)", text))
    inside, began = "", 0
    lines = text.split("\n")
    for i, line in enumerate(lines, 1):
        m = FUNCTION.match(line)
        if m:
            inside, began = m[1], i
        if ENDS.search(line):
            end = next((k for k in range(i, len(lines)) if lines[k].startswith("}")), len(lines))
            body = "\n".join(lines[max(began - 1, 0):end])
            if "portFileRecordsFlush(" not in body and not ("portFileRecordsSave(" in body and "portBgFlush" in body):
                finds.append("%s:%d: %s ends the run without what the file's records have counted: portFileRecordsFlush"
                             % (name, i, inside or "?"))
        for e in ASKED.finditer(line):
            if not MADE.search(line[:e.start()]) and inside not in watched:
                finds.append("%s:%d: %s asks for %s, which never comes from the queue: SDL_AddEventWatch, or "
                             "settings_aurora.c's leaving() and quit_aurora.c's portQuitNow" % (name, i, inside or "?", e[1]))
        if WAITER.match(line) or made.match(line):
            finds.append("%s:%d: a std::condition_variable that exit() destroys while a thread may wait on it: a reference "
                         "to one made with new" % (name, i))
    return finds


def self_test():
    bad = [
        "static int onEvent(const SDL_Event* e) {\n  switch (e->type) {\n  case SDL_EVENT_DID_ENTER_BACKGROUND:\n    save();\n",
        "int event(const void* e) {\n  if (e->type == SDL_EVENT_QUIT) {\n",
        "std::condition_variable sWake;\n",
        "static std::condition_variable sWake, sIdle;\n",
        "struct Shared {\n  std::mutex lock;\n  std::condition_variable wake;\n};\nShared sShared;\n",
        "struct Shared {\n  std::condition_variable wake;\n};\nShared& shared() {\n  static Shared s;\n  return s;\n}\n",
        "static struct {\n  std::condition_variable wake;\n} sShared;\n",
        "void quitNow(const char* why) {\n  portQuitMark(why);\n  portBgFlush();\n}\n",
    ]
    good = [
        "static bool SDLCALL watch(void* u, SDL_Event* e) {\n  if (e->type == SDL_EVENT_TERMINATING) {\n  }\n}\n"
        "void init(void) {\n  SDL_AddEventWatch(watch, NULL);\n}\n",
        "void ask(void) {\n  quit.type = SDL_EVENT_QUIT;\n}\n",
        "// (SDL_EVENT_QUIT comes here never)\n",
        "void quitNow(const char* why) {\n  portQuitMark(why);\n  portFileRecordsSave();\n  portBgFlushFor(2);\n}\n",
        "std::condition_variable& sWake = *new std::condition_variable;\n",
        "struct Shared {\n  std::condition_variable wake;\n};\n",
        "struct Shared {\n  std::condition_variable wake;\n};\nShared& sShared = *new Shared;\nvoid run(Shared* s) {\n  Shared* t = s;\n}\n",
        "struct One {\n  int a;\n};\nOne sOne;\n",
        "struct Job {\n  std::condition_variable cv;\n  ~Job() {\n    for (auto& t : threads) {\n      t.join();\n    }\n  }\n};\nJob sJob;\n",
    ]
    wrong = [t for t in bad if not look("bad", t)] + [t for t in good if look("good", t)]
    for t in wrong:
        print("self-test: judged wrongly:\n" + t)
    print("leaving_lint: self-test %s" % ("FAILED" if wrong else "ok"))
    return 1 if wrong else 0


def main():
    if "--self-test" in sys.argv:
        return self_test()
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    finds, texts, structs = [], [], set()
    for folder, _, files in os.walk(os.path.join(root, "port")):
        for f in files:
            if f.endswith((".c", ".cpp", ".inc", ".m", ".mm", ".h")):
                path = os.path.join(folder, f)
                with open(path, encoding="utf-8", errors="replace") as h:
                    texts.append((os.path.relpath(path, root).replace("\\", "/"), h.read()))
    for name, text in texts:  # (a struct of a header's, its object in another file)
        structs |= holders(bare(text))[0] if "condition_variable" in text and name.endswith(".h") else set()
    for name, text in texts:
        finds += look(name, text, structs)
    n = len(texts)
    print("\n".join(finds))
    print("leaving_lint: %d files, %d finds" % (n, len(finds)))
    return 1 if finds else 0


if __name__ == "__main__":
    sys.exit(main())
