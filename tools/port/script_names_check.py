#!/usr/bin/env python3
"""No script of the port's uses a name it hasn't got (a list taken out while one function still read it: Python says so only
when that function runs, hours into a CI run or a release).

  script_names_check.py [--selftest] [FILE...]    every script of tools/ and tests/port/, or these
Exit 0: none; 1: each as "file:line: name"."""
import ast
import builtins
import glob
import os
import symtable
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ALWAYS = set(dir(builtins)) | {"__file__", "__annotations__", "__conditional_annotations__"}


def scopes(table):
    yield table
    for child in table.get_children():
        yield from scopes(child)


def missing(text, name):
    """[(line, a name read and nowhere made)] of one script; none when it takes in all of another's names"""
    tree = ast.parse(text, name)
    if any(isinstance(n, ast.ImportFrom) and any(a.name == "*" for a in n.names) for n in ast.walk(tree)):
        return []
    top = symtable.symtable(text, name, "exec")
    made = {s.get_name() for s in top.get_symbols() if s.is_assigned() or s.is_imported() or s.is_namespace()}
    asked = set()
    for scope in scopes(top):
        for s in scope.get_symbols():
            if scope is not top and s.is_declared_global() and (s.is_assigned() or s.is_imported()):
                made.add(s.get_name())
            # (symtable takes a function of the name "top" for the script itself: its own names aren't asked of the script)
            if s.is_referenced() and (scope is top or s.is_global() and not (s.is_assigned() or s.is_parameter())):
                asked.add(s.get_name())
    wrong = asked - made - ALWAYS
    lines = {}
    for n in ast.walk(tree):
        if isinstance(n, ast.Name) and n.id in wrong:
            lines[n.id] = min(n.lineno, lines.get(n.id, n.lineno))
    return sorted((lines.get(w, 0), w) for w in wrong)


def selftest():
    good = "import os\nA = [1]\ndef top(x):\n    global B\n    B = y = x\n    return [A for _ in os.listdir(x)], B, len(x), __file__\n"
    bad = "import os\ndef f(d):\n    return f'{os.sep.join(LIST)} {d}'\n"
    ok = missing(good, "good") == [] and missing(bad, "bad") == [(3, "LIST")]
    print("script_names_check: selftest " + ("ok" if ok else "FAILED"))
    return ok


def main():
    if "--selftest" in sys.argv and not selftest():
        return 1
    files = [a for a in sys.argv[1:] if not a.startswith("--")] or sorted(
        glob.glob(os.path.join(ROOT, "tools", "**", "*.py"), recursive=True) + glob.glob(os.path.join(ROOT, "tests", "port", "**", "*.py"), recursive=True))
    bad = 0
    for path in files:
        for line, name in missing(open(path, encoding="utf-8-sig").read(), path):
            print(f"{os.path.relpath(path, ROOT)}:{line}: {name}")
            bad += 1
    print(f"script_names_check: {len(files)} scripts, {bad} names missing")
    return 1 if bad or not files else 0


if __name__ == "__main__":
    sys.exit(main())
