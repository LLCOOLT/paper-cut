#!/usr/bin/env python3
"""Every setting new since the last release is each player's own online, the session's rule, or a shared battle's.

In a shared battle a guest plays on the host's settings, except the ones port/include/port/online_local.h lists as each
player's own; the Online page's Rules list shows every other one that differs as "the room plays on the host's". A new
look or text left off the list is swapped for the host's as a battle starts (0.7.1's Ponytail and Gold went that way).
This lint (ctest online_local_lint) reads the settings the sources declare, leaves out the ones the last release had
(tests/port/upgrade/<release>/keys.txt and EARLIER) and fails on one that is on neither of online_local.h's lists nor
in BATTLE below. A new setting: decide which it is and list it.

  python tools/port/online_local_lint.py [repo root]
"""
import os
import re
import sys

RELEASE = "0.7.0"
RULES = "port/settings/features/remake_rules.inc"
# host's in a shared battle and nowhere else: key -> what it changes there
BATTLE = {
    "battle_speed_guard": "how fast the enemies' attacks run while a guard is timed",
}
# settings the last release had that its keys.txt misses (declared through a constant or a table)
EARLIER = set("""
ac_auto_toggle_prev boss_rush_bosses character_pack hd_pace_ms hd_pace_total lab_hd_textures paper_notes_choice remix2_custom
rumble_switch2 streamer_mode video_height
""".split())
DECLARE = re.compile(r'portSettings(?:Declare|UpgradeOnce)\(\s*("[a-z][a-z0-9_]*"|k[A-Za-z0-9]*)')
ADD = re.compile(r'portSettingsAdd(?:Toggle|Choice|Slider)\(((?:[^;"]|"(?:[^"\\]|\\.)*")*)\);', re.S)


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def declared(root):
    """key -> a source that declares it"""
    out = {}
    for top in ("port/settings", "port/src", "port/mods"):
        for r, _, fs in os.walk(os.path.join(root, top)):
            for x in fs:
                if not x.endswith((".c", ".cpp", ".inc", ".h")):
                    continue
                text = read(os.path.join(r, x))
                rel = os.path.relpath(os.path.join(r, x), root).replace(os.sep, "/")
                for m in DECLARE.finditer(text):
                    k = m.group(1)
                    if k[0] != '"':  # (a constant of the file's: its string)
                        c = re.search(r'\b%s(?:\[\])?\s*=\s*"([a-z][a-z0-9_]*)"' % re.escape(k), text)
                        k = '"%s"' % c.group(1) if c else ""
                    if k:
                        out.setdefault(k.strip('"'), rel)
                for m in ADD.finditer(text):  # (tab, label, note, flags, key, ...: the first string that is a key)
                    parts = re.search(r',\s*(?:\d+|k?[A-Z][A-Za-z_| ]*|0)\s*,\s*"([a-z][a-z0-9_]*)"', m.group(1))
                    if parts:
                        out.setdefault(parts.group(1), rel)
    return out


def lists(root):
    """online_local.h's two lists of prefixes: (each player's own, the session's)"""
    text = re.sub(r"/\*.*?\*/", " ", read(os.path.join(root, "port/include/port/online_local.h")), flags=re.S)
    found = []
    for name in ("kPortOnlineLocalKeys", "kPortOnlineSessionKeys"):
        m = re.search(name + r"\[\]\s*=\s*\{(.*?)\};", text, re.S)
        found.append(tuple(re.findall(r'"([^"]+)"', m.group(1))) if m else ())
    return found


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    old = set(read(os.path.join(root, "tests/port/upgrade", RELEASE, "keys.txt")).split()) | EARLIER
    own, session = lists(root)
    keys = declared(root)
    if len(own) < 50 or len(session) < 20 or len(keys) < 300:
        print("online_local_lint: read too little (%d, %d, %d)" % (len(own), len(session), len(keys)))
        return 1
    new = sorted(k for k in keys if k not in old)
    bad = [k for k in new if not k.startswith(own) and not k.startswith(session) and k not in BATTLE]
    for k in bad:
        print("%s (%s): new since %s and on no list: each player's own or the session's (online_local.h), or a shared "
              "battle's (BATTLE in this lint)" % (k, keys[k], RELEASE))
    # a Remake rule changes what the game does, so its key is the session's (the host decides), never a player's own
    rules = [k for k in re.findall(r'REMAKE_RULE\("(\w+)"', read(os.path.join(root, RULES))) if k.startswith("rules_")]
    if len(rules) < 30:
        print("online_local_lint: read too few Remake rules (%d)" % len(rules))
        return 1
    for k in rules:
        if k.startswith(session) and not k.startswith(own):
            continue
        bad.append(k)
        print("%s: a Remake rule (%s) that isn't the session's alone (online_local.h)" % (k, RULES))
    print("online_local_lint: %s (%d settings, %d new since %s)" % ("%d problems" % len(bad) if bad else "OK",
                                                                    len(keys), len(new), RELEASE))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
