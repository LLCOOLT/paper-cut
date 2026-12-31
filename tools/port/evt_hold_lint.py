#!/usr/bin/env python3
"""A script of Paper Cut's that goes round doesn't take Mario's keys once more each time.

evt_mario_key_onoff and evt_mario_cont_onoff count: each 0 takes, each 1 gives one back, and Mario moves only at zero. A
script that jumps back over its own "take" with the keys still taken is one short at its end for every round, and he stands
there for good (the Trouble Center's board did, a page of it each).

This follows every way through each script of port/src (IF, SWITCH, LOOP, GOTO, the child scripts called) and fails when
the count at one place has no end. ctest evt_hold_lint.

  python tools/port/evt_hold_lint.py [repo root]
"""
import glob
import os
import re
import sys

HOLDS = ("evt_mario_key_onoff", "evt_mario_cont_onoff")
MOST = 5  # (none is ever five deep; one that is goes on for ever)
TOKEN = re.compile(r"\b([A-Z][A-Z_0-9]+)\s*(?:\(((?:[^()]|\((?:[^()]|\((?:[^()]|\([^()]*\))*\))*\))*)\))?")


def bare(text):
    """no comments, the #else sides left out"""
    text = re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    out, on = [], []
    for line in text.split("\n"):
        m = re.match(r"\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b", line)
        if m:
            if m.group(1).startswith("if"):
                on.append(True)
            elif m.group(1) == "endif" and on:
                on.pop()
            elif on:
                on[-1] = False
        out.append(line if all(on) and not m else "")
    return "\n".join(out)


def scripts(root):
    """name -> [(file, line, body)]"""
    out = {}
    for path in sorted(p for x in ("c", "inc") for p in glob.glob(os.path.join(root, "port/src/**/*." + x), recursive=True)):
        with open(path, encoding="utf-8", errors="replace") as f:
            text = f.read().replace("\r\n", "\n")
        if "EVT_BEGIN" in text:
            read_scripts(os.path.relpath(path, root).replace("\\", "/"), text, out)
    return out


def read_scripts(name, text, out):
    text = bare(text)
    for m in re.finditer(r"\bEVT_BEGIN\((\w+)\)(.*?)\bEVT_END\(\)", text, re.S):
        out.setdefault(m.group(1), []).append((name, text.count("\n", 0, m.start()) + 1, m.group(2)))


def program(body):
    """the instructions, those of inline events (scripts beside this one) left out, and where each block goes"""
    prog, deep = [], 0
    for op, args in TOKEN.findall(body):
        if op.startswith("BEGIN_") and "EVENT" in op:
            deep += 1
        elif op in ("END_INLINE_EVENT", "END_EVENT"):
            deep -= 1
        elif deep == 0:
            prog.append((op, args.strip()))
    label, other, end, cases, start, open_ = {}, {}, {}, {}, {}, []
    for i, (op, args) in enumerate(prog):
        top = open_[-1] if open_ else None
        if op == "LABEL":
            label[args] = i
        elif op.startswith("IF_") or op == "LOOP" or op.startswith("SWITCH") and op != "SWITCH_BREAK":
            open_.append(i)
            cases[i] = []
        elif op == "ELSE" and top is not None:
            other[top] = i
        elif op.startswith("CASE_") and op != "CASE_END" and top is not None:
            cases[top].append(i)
        elif op in ("END_IF", "END_LOOP", "END_SWITCH") and top is not None:
            open_.pop()
            end[top] = i
            start[i] = top
            for k in cases[top] + ([other[top]] if top in other else []):
                end[k] = i
    return prog, label, other, end, cases, start


def around(i, end, prog, what):
    """the innermost block of that kind i stands in"""
    best = None
    for s, e in end.items():
        if s < i < e and prog[s][0].startswith(what) and (best is None or s > best):
            best = s
    return best


def follow(name, where, all_, memo, depth=0):
    """(the counts it can end with, the instruction whose count has no end or None)"""
    key = (where, name)
    if key in memo:
        return memo[key]
    memo[key] = ({(0, 0)}, None)
    found = all_.get(name, [])
    here = [s for s in found if s[0] == where] or found
    if not here or depth > 6:
        return memo[key]
    prog, label, other, end, cases, start = program(here[0][2])
    ends, seen, todo, grows = set(), set(), [(0, (0, 0))], None
    while todo:
        i, n = todo.pop()
        if i >= len(prog):
            ends.add(n)
            continue
        if (i, n) in seen:
            continue
        seen.add((i, n))
        if max(abs(n[0]), abs(n[1])) >= MOST:
            grows = grows or "%s(%s)" % prog[i]
            continue
        op, args = prog[i]
        nexts = [i + 1]
        if op == "CALL":
            a = [x.strip() for x in args.split(",")]
            if a[0] in HOLDS and len(a) > 1 and a[1] in ("0", "1"):
                d = 1 if a[1] == "0" else -1
                n = (n[0] + d, n[1]) if a[0] == HOLDS[0] else (n[0], n[1] + d)
        elif op == "CALL_CHILD":
            for r in follow(re.sub(r"PTR\((\w+)\)", r"\1", args), here[0][0], all_, memo, depth + 1)[0]:
                todo.append((i + 1, (n[0] + r[0], n[1] + r[1])))
            nexts = []
        elif op in ("RETURN", "FINISH"):
            ends.add(n)
            nexts = []
        elif op == "GOTO":
            nexts = [label[args]] if args in label else []
        elif op.startswith("IF_"):
            nexts.append(other.get(i, end.get(i, i)) + 1)
        elif op == "ELSE" or op.startswith("CASE_") and op != "CASE_END":
            nexts = [end.get(i, i) + 1]
        elif op == "END_LOOP" and i in start:
            nexts.append(start[i] + 1)
        elif op in ("BREAK_LOOP", "CONTINUE_LOOP"):
            s = around(i, end, prog, "LOOP")
            nexts = [] if s is None else [end[s] + 1 if op == "BREAK_LOOP" else s + 1]
        elif op == "SWITCH_BREAK":
            s = around(i, end, prog, "SWITCH")
            nexts = [] if s is None else [end[s] + 1]
        elif op.startswith("SWITCH"):
            nexts = [k + 1 for k in cases.get(i, [])] + [end.get(i, i) + 1]
        todo += [(k, n) for k in nexts]
    memo[key] = (ends, grows)
    return memo[key]


def check(all_):
    bad, memo = [], {}
    for name in sorted(all_):
        for where, line, _ in all_[name]:
            grows = follow(name, where, all_, memo)[1]
            if grows:
                bad.append("%s:%d: %s goes round with Mario held once more (or once less) each time: at %s"
                           % (where, line, name, grows))
    return bad


BOARD = """EVT_BEGIN(a)
    LABEL(0)
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_msg_select, 0, STRING("x"))
    IF_INT_EQUAL(LW(2), 5)
        %s
        GOTO(0)
    END_IF
    CALL(evt_mario_key_onoff, 1)
    RETURN
EVT_END()"""
SELF = [  # (a script, whether it's found)
    (BOARD % "", 1),
    (BOARD % "CALL(evt_mario_key_onoff, 1)", 0),
    ("EVT_BEGIN(a) LOOP(0) CALL(evt_mario_cont_onoff, 0) CALL_CHILD(b) END_LOOP RETURN EVT_END()\n"
     "EVT_BEGIN(b) CALL(evt_mario_cont_onoff, 1) RETURN EVT_END()", 0),
    ("EVT_BEGIN(a) LOOP(0) SWITCH(LW(0)) CASE_EQUAL(1) CALL(evt_mario_key_onoff, 0) CASE_ETC() WAIT_FRAMES(1) END_SWITCH "
     "END_LOOP RETURN EVT_END()", 1),
]


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    all_ = scripts(root)
    bad = check(all_)
    for i, (text, want) in enumerate(SELF):
        got = {}
        read_scripts("self-test", text, got)
        if bool(check(got)) != bool(want):
            bad.append("self-test %d: %s" % (i, "not found" if want else "found, and is none"))
    n = sum(len(s) for s in all_.values())
    if n < 300:
        bad.append("only %d scripts read: EVT_BEGIN isn't what this looks for any more" % n)
    for b in bad:
        print(b)
    print("evt_hold_lint: %s (%d scripts)" % ("%d problems" % len(bad) if bad else "OK", n))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
