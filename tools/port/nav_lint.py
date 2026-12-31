#!/usr/bin/env python3
"""Every key drawn by hand on Paper Cut's own pages is reached by a controller and the keyboard too.

Dear ImGui steers past an ImGui::InvisibleButton unless it is told not to: the mixer's speakers and the question before
Continue were the mouse's and a finger's alone. This lint (ctest nav_lint) goes through port/settings: an InvisibleButton
has ImGuiButtonFlags_EnableNav, a gamelook::button its last argument (nav) true, or a comment beside it (its line or the
four above) says why not: "(no nav: Start on a controller, H on the keyboard)".

  python tools/port/nav_lint.py [repo root]
  python tools/port/nav_lint.py --self-test
"""
import os
import re
import sys

CALL = re.compile(r"\b(ImGui::InvisibleButton|gamelook::button)\s*\(")
NAV_ARG = 6  # gamelook::button(id, label, px, enabled, atLeast, nav)


def arguments(text, at):
    """the call's arguments, at: just past its bracket"""
    depth, quote, start, out, i = 1, "", at, [], at
    while i < len(text) and depth:
        c = text[i]
        if quote:
            i += c == "\\"
            quote = "" if c == quote else quote
        elif c in "\"'":
            quote = c
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c == "," and depth == 1:
            out.append(text[start:i].strip())
            start = i + 1
        i += 1
    out.append(text[start:i - 1].strip())
    return out


def unreached(text):
    lines, out = text.split("\n"), []
    for m in CALL.finditer(text):
        n = text.count("\n", 0, m.start())
        if "//" in lines[n][:m.start() - text.rfind("\n", 0, m.start()) - 1]:
            continue  # (named in a comment)
        args = arguments(text, m.end())
        if m[1] == "gamelook::button":
            ok = len(args) >= NAV_ARG and args[NAV_ARG - 1] != "false"
        else:
            ok = "ImGuiButtonFlags_EnableNav" in args[-1]
        if not ok and "(no nav" not in "\n".join(lines[max(0, n - 4):n + 1]):
            out.append((n + 1, m[1]))
    return out


def self_test():
    bad = ['if (ImGui::InvisibleButton("mute", ImVec2(h, h))) {', 'gamelook::button("##a", portTr("Close, now"), u)',
           'gamelook::button("##a", b(1, 2), u, true, key, false)']
    good = ['ImGui::InvisibleButton("##tab", size, ImGuiButtonFlags_EnableNav)', '// (no nav: a finger\'s)\n' + bad[0],
            'gamelook::button("##a", label, px, true, key, true)', '// as ImGui::InvisibleButton("x", y) does']
    failed = [t for t in bad if len(unreached(t)) != 1] + [t for t in good if unreached(t)]
    for t in failed:
        print("SELF-TEST FAILED:", t)
    print("nav_lint self-test:", "FAILED" if failed else "ok")
    return bool(failed)


def main():
    if "--self-test" in sys.argv:
        return self_test()
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    found, files = 0, 0
    for base, _, names in os.walk(os.path.join(root, "port", "settings")):
        for name in sorted(names):
            if not name.endswith((".cpp", ".h", ".inc")):
                continue
            path = os.path.join(base, name)
            files += 1
            with open(path, encoding="utf-8") as f:
                for line, what in unreached(f.read()):
                    found += 1
                    print("%s:%d: %s: no controller and no arrow key reaches it (nav, or say why: \"(no nav: ...)\")" %
                          (os.path.relpath(path, root).replace("\\", "/"), line, what))
    print("nav_lint: %s (%d files)" % ("%d left out" % found if found else "OK", files))
    return bool(found)


if __name__ == "__main__":
    sys.exit(main())
