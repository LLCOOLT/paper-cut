#!/usr/bin/env python3
"""Mario can go without a partner (port/include/port/alone.h), which the game's own scenes past the prologue never
expect. Two things break then, and this finds every place that could:

  C      a partner read through the pointer partyGetPtr answered (NULL for an empty slot) before it is checked:
         a crash;
  loop   a script that waits in a loop on an answer about the partner (where, in what state, on what floor):
         a scene that never ends, or a trap that never springs.

Each place is one line of alone_scene_lint.txt with why it is safe, or is cured. What the scripts' party calls answer
for an empty slot is in src/event/evt_party.c (evt_party_get_pos: where Mario stands), so most loops go as with a
partner. (evt_mario_party_use_check, whose loops wait for the 0 it answers for nobody, isn't counted.) A place not in the list is an error, and so is a line of the list whose place is gone.

The list: <kind> <file> <function or script> | why

usage: alone_scene_lint.py [root] [--list]
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIST = os.path.join(HERE, "alone_scene_lint.txt")
READS = (r"CALL\(\s*(?:[LN]_)?(evt_party_(?:get_\w+|outofscreen|dokan|nokotaro_get_status)"
         r"|get_width|party_hit\w*|party_status\w*|get_party_\w+|check_party_\w+)\b")
CALLP = r"(?:partyGetPtr|GETPARTY)\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\)"


def strip(text):
    """comments out, the lines kept"""
    return re.sub(r'"(?:\\.|[^"\\\n])*"|/\*.*?\*/|//[^\n]*',
                  lambda m: m.group(0) if m.group(0)[0] == '"' else "\n" * m.group(0).count("\n"), text, flags=re.S)


def functions(text):
    """(name, body) of each brace block at the start of a line"""
    lines, start = text.split("\n"), None
    for i, line in enumerate(lines):
        if start is None and (line.startswith("{") or re.match(r"^[A-Za-z_].*\)\s*\{\s*$", line)):
            start = i
        elif start is not None and line.startswith("}"):
            j = start
            while j > 0 and lines[j - 1].strip() and not lines[j - 1].startswith(("}", "#", "/", " *")):
                j -= 1
            head = " ".join(lines[j:start + 1])
            m = re.search(r"(?:USER_FUNC|PORT_HOOKABLE)\((\w+)\)", head) or re.search(r"(\w+)\s*\(", head)
            yield (m.group(1) if m else "?"), "\n".join(lines[j:i + 1])
            start = None


def c_uses(text):
    """functions that go through a partner pointer nobody checked"""
    for name, body in functions(text):
        # (the console's half of a TARGET_PC switch isn't built here)
        body = re.sub(r"#ifndef TARGET_PC\n.*?#(?:else|endif)", "", body, flags=re.S)
        body = re.sub(r"(#ifdef TARGET_PC\n(?:(?!#endif|#if).)*?)#else\n.*?#endif", r"\1", body, flags=re.S)
        for m in re.finditer(CALLP, body):
            before, rest = body[:m.start()], body[m.end():]
            if re.match(r"\s*->", rest):
                # (asked in the same function first: if (partyGetPtr(0) != NULL) ...)
                if not re.search(re.escape(m.group(0)) + r"\s*[!=]=\s*NULL", before):
                    yield name
                    break
                continue
            v = re.search(r"([\w>.\[\]-]+)\s*=\s*(?:\([^()]*\)\s*)*$", before[-120:])
            if not v or v.group(1) == "return":
                continue
            e = re.escape(v.group(1))
            guard = re.search(r"(?<![\w>.])%s\s*[!=]=\s*(?:NULL|0)|!%s\b(?!->)|[(&|]\s*%s\s*(?:\)\s*[{&|]|&&|\|\|)"
                              r"|NULL\s*[!=]=\s*%s|%s\s*\?" % (e, e, e, e, e), rest)
            use = re.search(r"(?<![\w>.])%s->" % e, rest)
            if use and (not guard or guard.start() > use.start()):
                yield name
                break


def script_loops(text):
    """scripts with a loop that reads something about the partner"""
    for m in re.finditer(r"EVT_BEGIN\((\w+)\)(.*?)EVT_END\(", text, re.S):
        lines = [x.strip() for x in m.group(2).split("\n")]
        opened, labels, found = [], {}, False
        for i, s in enumerate(lines):
            if s.startswith("LOOP("):
                opened.append(i)
            elif s.startswith("LABEL("):
                labels[s] = i
            elif s.startswith("END_LOOP") and opened:
                a = opened.pop()
                found = found or any(re.search(READS, x) for x in lines[a:i])
            elif s.startswith("GOTO("):
                a = labels.get("LABEL(" + s[5:])
                found = found or (a is not None and any(re.search(READS, x) for x in lines[a:i]))
        if found:
            yield m.group(1)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    root = args[0] if args else os.path.dirname(os.path.dirname(HERE))
    found = {}
    for top in ("rels", "src"):
        for path in sorted(glob.glob(os.path.join(root, top, "**", "*.[ci]*"), recursive=True)):
            if not path.endswith((".c", ".inc")):
                continue
            with open(path, encoding="utf-8", errors="replace") as f:
                text = strip(f.read())
            rel = os.path.relpath(path, root).replace("\\", "/")
            for name in c_uses(text):
                found[("C", rel, name)] = 1
            for name in script_loops(text):
                found[("loop", rel, name)] = 1
    known, bad = {}, []
    with open(LIST, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            key, _, why = line.partition("|")
            key = tuple(key.split())
            if len(key) != 3 or not why.strip():
                bad.append("alone_scene_lint.txt:%d: not '<kind> <file> <name> | why'" % n)
                continue
            known[key] = why.strip()
    for key in sorted(found):
        if "--list" in sys.argv:
            print("%s %s %s | %s" % (key + (known.get(key, "?"),)))
        if key not in known:
            bad.append("%s: %s: %s. Cure it, or write why it is safe in alone_scene_lint.txt" % (
                key[1], key[2], "goes through a partner nobody checked for" if key[0] == "C" else
                "waits in a loop on an answer about the partner"))
    bad += ["alone_scene_lint.txt: %s %s %s is gone (or cured): take the line out" % k
            for k in sorted(set(known) - set(found))]
    for b in bad:
        print("alone_scene_lint: " + b)
    print("alone_scene_lint: %d places, %s" % (len(found), "%d problems" % len(bad) if bad else "each with its reason"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
