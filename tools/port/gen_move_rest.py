#!/usr/bin/env python3
"""Writes the move rest check as test pass scenarios: tests/port/testpass/move_rest_{all,sushie}.json, group "move_rest"
(a report: Sushie stayed tipped over after her Belly Flop, in her waiting pose and in her victory).

One game. Every partner that isn't the game's own (Paper Mario 64's eight, the Pixls, Luigi's partners) is put out in
turn and fights the Petal Meadows Goombas (hei_01, battle 4: a flyer among them, for the moves that need one). Each
of its moves is used through the battle menu once a way: the action command done right, left alone, every hit dodged,
a spiky and electric foe touched, hit by something else a quarter, a half and three quarters through, confused, and
last with the foe it is aimed at down to 1 HP, until the fight is won. After each, its unit (place, facing, turn, turning point, size, drawn
offset, opacity, colour, flags, pose, animation speed, a PM64 row or a Pixl look still on) must be as it was before
its first move, and in the victory upright, at its size and in its colours: story_test_aurora.c, $TTYD_MOVE_SWEEP_WAYS.

usage: gen_move_rest.py [--check]   (--check: exit 1 if a written scenario is out of date)
"""
import json
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(REPO, "tests", "port", "testpass")

# member ids (port/include/port/members.h) and the TTYD partner whose place each takes (members_pc.c)
PM64 = {8: 1, 9: 2, 10: 3, 11: 4, 12: 7, 13: 6, 14: 5, 15: 6}
PIXL = {}
LUIGI = {29: 1, 30: 3, 31: 2, 32: 5, 33: 6, 34: 4}


def engines():
    """kPixlEngine, and the two lists above checked against members_pc.c"""
    import re
    src = open(os.path.join(REPO, "port", "src", "common", "members_pc.c"), encoding="utf-8").read()
    def row(name):
        m = re.search(name + r"\[[^\]]*\]\s*=\s*\{([^}]*)\}", src)
        return [int(x) for x in re.findall(r"\d+", re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S))]
    for name, first, want in (("kPm64Engine", 8, PM64), ("kLuigiEngine", 29, LUIGI)):
        got = {first + i - 1: e for i, e in enumerate(row(name)) if i > 0}
        if got != want:
            sys.exit(f"{name} is {got}, this file says {want}")
    PIXL.update({16 + i - 1: e for i, e in enumerate(row("kPixlEngine")) if i > 0 and e > 0})


def scenario(key, members, desc):
    lines = ["wait 160", "maxfp 99", "fp 99", "rank 2"]
    for m, e in members.items():
        lines += [f"practice member {m} join", f"practice member {m} wear", f"practice member {m} rank 2", "wait 60",
                  f"swap_to {e} 900", "wait 90", "battle 4", "wait_seq 4 2500", "wait_seq 2 200000", "wait 60"]
    return {
        "desc": desc + ": each move each way (done right, left alone, dodged, countered, hit in the middle, confused, "
                "the fight won with it) leaves its user as it was: story_test_aurora.c's $TTYD_MOVE_SWEEP_WAYS. "
                "Written by tools/port/gen_move_rest.py",
        "groups": ["move_rest", "pm64"],
        "versions": ["us"],
        "new": True,
        "env": {
            "TTYD_MAP": "hei_01",
            "TTYD_STORY": 405,
            "TTYD_PARTY": "1,2,3,4,5,6,7",
            "TTYD_PARTY_RANK": 2,
            "TTYD_PM64_ROM": "{pm64rom}",
            "TTYD_LABS": "spm_link,spm_pixl_party",
            "TTYD_SPM_SOURCE": "{spmdisc}",
            "TTYD_AUTO_BATTLE": 1,
            "TTYD_AUTO_BATTLE_ASSIST": 2,
            "TTYD_AUTO_BATTLE_TURNS": 100000,
            "TTYD_AUTO_TEXT": 1,
            "TTYD_MOVE_SWEEP": 1,
            "TTYD_MOVE_SWEEP_IMMUNE": 1,
            "TTYD_MOVE_SWEEP_WAYS": "ok,fail,miss,counter,hurt,ally,ko",
            "TTYD_MOVE_REST_SHOTS": 1,
            "TTYD_GOD": 1,
            "TTYD_FOE_HP": 999,
        },
        "settings": {
            "pm64_join": 0,
            "pm64_partners": 1,
            "pm64_met_all": 1,
            "luigi_partners": 1,
            "playable_luigi": 1,
        },
        "input": lines + ["end"],
        "log_must": ["\\[pm64\\] TTYD_PM64_ROM: linked"]
                    + ([] if len(members) > 1 else ["^\\[moverest\\] .*, victory: as before$"]),
        "log_must_count": None,
        "log_must_not": [
            "^\\[moverest\\] .*NOT BACK",
            "^\\[moverest\\] .*: \\d+ uses, [1-9]\\d* not back",
            "\\[movesweep\\] .*STUCK",
            "\\[story\\] STUCK",
            "after the move: NOT BACK",
        ],
        **({"backend": "headless"} if len(members) > 1 else {}),
        "timeout": 7200 if len(members) > 1 else 900,
    }


def main():
    engines()
    everyone = {13: PM64[13], **PM64, **PIXL, **LUIGI} # (the reported one first)
    made = {
        "move_rest_all": scenario("all", everyone, "Every partner that isn't the game's own"),
        "move_rest_sushie": scenario("sushie", {13: 6}, "Sushie"),
    }
    made["move_rest_all"]["log_must"].append("^\\[moverest\\] \\S.*: \\d+ uses, 0 not back$")
    bad = 0
    for name, s in made.items():
        s.pop("log_must_count")
        path = os.path.join(OUT, name + ".json")
        text = json.dumps(s, indent=1, ensure_ascii=False) + "\n"
        if "--check" in sys.argv:
            if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
                print("out of date:", name)
                bad = 1
        else:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
            print("wrote", name)
    return bad


if __name__ == "__main__":
    sys.exit(main())
