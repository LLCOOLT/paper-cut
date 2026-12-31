#!/usr/bin/env python3
"""Who is with Mario now is asked of one function: port/members.h's portMemberAvailable (or by a game's own number,
portPm64PartnerAvailable, portSpmPixlAvailable, portLuigiPartnerAvailable). It asks a mode's lend first and the file only
when nothing is lent. A place that asked the file's own marks instead listed friends a run didn't have, and refused the
ones it had (the Pit of 1000 continued on another file, a raid's guest, the roguelike).

The questions below are about the FILE (met in its story, found by its randomizer, a boss's mark). Each source that asks
one is listed here with how often and what for; this lint (ctest friend_question_lint) fails on another. A new one: ask
portMemberAvailable if it lists or picks a friend; if it really is about the file's story, list it with its reason.

  python tools/port/friend_question_lint.py [repo root]
"""
import os
import re
import sys

RAW = ("portMemberFileJoined", "portPm64PartnerMet", "portSpmPixlMet", "portRandoPoolFree", "PORT_GSWF_MEMBER_JOINED_FIRST",
       "PORT_GSWF_PIXL_JOINED_FIRST", "PORT_GSWF_LUIGI_PARTNERS_FIRST", "PM64_GSW_MET", "PM64_GSW_MET2", "GSW_MET_OLD")
# (question, source) -> (how often, what for)
KNOWN = {
    ("portMemberFileJoined", "port/src/common/members_pc.c"):
        (2, "the one answer itself, with nothing lent; whom a drafted run may offer, met on the file"),
    ("portMemberFileJoined", "port/src/common/pm64_partner_pc.c"):
        (1, "met in the story: portPm64PartnerMet"),
    ("portMemberFileJoined", "port/src/common/spm_pixl_party_pc.c"):
        (1, "met in the story: portSpmPixlMet"),
    ("portMemberFileJoined", "port/src/common/rando_pool_pc.c"):
        (3, "found on the file: portRandoPoolFree; whose gate the file opens: one drawn in a run isn't met"),
    ("portPm64PartnerMet", "port/src/common/pm64_partner_pc.c"):
        (3, "about to join with nothing lent; the file holds PM64 content; the joining marked"),
    ("portPm64PartnerMet", "port/src/aurora/pm64_haven_aurora.c"):
        (1, "who stands in Star Haven: those met in the story"),
    ("portPm64PartnerMet", "port/src/aurora/pm64_story_aurora.c"):
        (1, "a boss's badge: whom his win still frees"),
    ("portSpmPixlMet", "port/src/common/spm_pixl_party_pc.c"):
        (5, "about to join with nothing lent (one met before, though another stands in its partner's place now); whom a "
            "boss's win still frees; the joining marked (twice)"),
    ("portRandoPoolFree", "port/src/common/members_pc.c"):
        (2, "the one answer itself: who needs no place, on the file and as one joins during a lend"),
    ("portRandoPoolFree", "port/src/common/pm64_partner_pc.c"):
        (1, "the file's joinings (hostJoined)"),
    ("portRandoPoolFree", "port/src/common/spm_pixl_party_pc.c"):
        (1, "about to join with nothing lent"),
    ("PORT_GSWF_MEMBER_JOINED_FIRST", "port/src/common/members_pc.c"):
        (1, "a member's flag"),
    ("PORT_GSWF_LUIGI_PARTNERS_FIRST", "port/src/common/members_pc.c"):
        (4, "Luigi's partners' flags"),
    ("GSW_MET_OLD", "port/src/common/members_pc.c"):
        (3, "an old file's migration"),
    ("PM64_GSW_MET", "port/src/common/pm64_partner_pc.c"):
        (4, "portPm64PartnerMet and its mark"),
    ("PM64_GSW_MET2", "port/src/common/pm64_partner_pc.c"):
        (2, "portPm64PartnerMet and its mark"),
}
TOPS = ("port/src", "port/settings", "port/mods", "port/archipelago", "src", "rels")
WORD = re.compile(r"\b(%s)\b" % "|".join(RAW))
# comments and strings aside; a preprocessor line and the function's own head aren't an asking
SKIP = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"|^[ \t]*#[^\n]*|^(?:static |extern )?int (?:%s)\([^;{]*[;{]'
                  r"|^_Static_assert\(.*?\);" % "|".join(RAW), re.S | re.M)


def asked(root):
    found = {}
    for top in TOPS:
        for r, _, files in os.walk(os.path.join(root, top)):
            for x in files:
                if not x.endswith((".c", ".cpp", ".h", ".inc")):
                    continue
                path = os.path.join(r, x)
                with open(path, encoding="utf-8", errors="replace") as f:
                    text = f.read()
                if not WORD.search(text):
                    continue
                text = SKIP.sub(lambda m: "\n" * m.group(0).count("\n"), text)
                rel = os.path.relpath(path, root).replace(os.sep, "/")
                for n, line in enumerate(text.split("\n"), 1):
                    for m in WORD.finditer(line):
                        found.setdefault((m.group(1), rel), []).append(n)
    return found


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    found = asked(root)
    bad = 0
    for key in sorted(set(found) | set(KNOWN)):
        lines, known = found.get(key, []), KNOWN.get(key, (0, ""))
        if len(lines) == known[0]:
            continue
        bad += 1
        print("%s: %s asked %d times (lines %s), %d known%s. Who is with Mario now is portMemberAvailable's to say "
              "(port/members.h); a question about the file goes on this lint's list"
              % (key[1], key[0], len(lines), ", ".join(map(str, lines)) or "none", known[0],
                 " (%s)" % known[1] if known[1] else ""))
    if "portMemberFileJoined" not in {k[0] for k in found}:
        print("friend_question_lint: read too little")
        bad += 1
    print("friend_question_lint: %s (%d sources of the file's own marks)" % ("%d problems" % bad if bad else "OK", len(found)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
