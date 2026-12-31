#!/usr/bin/env python3
"""The added partners through the story: rows pfull_* in tests/port/testpass, headless.

Three kinds, for the linked/added partners (Paper Mario 64's, Super Paper Mario's Pixls, Luigi's), with Sticker
Star's Kersti beside Mario in all of them:
  pfull_story_<segment>_<family>  a full-run segment (tests/port/full_run, its checkpoint and script, as the
      storyhands rows play it) whose script uses a field ability (X), with the family's partner joined and worn on
      every place before it starts: the story's own abilities and gates through the added partner
  pfull_field_<map>_<engine>  a room whose story or puzzle uses the place's ability (its hook in the map scripts:
      CASE_COND_BOBBERY, evt_cloud_ent, vivianGetStatus, evt_party_yoshi_ride; Koops' switches, Mowz, Goombella),
      every added partner on that place in turn: its ability used, and the host picked on the wheel and back, and
      another added partner, 2..30 frames into the move (the 12-15 crash report: a swap while an ability was out)
  pfull_boss_<boss>_<member>  each chapter's boss fought with an added partner out, every move it has used
      (the move sweep), the battle played out

python tools/port/gen_partners_full.py [--check]
"""
import json
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TP = os.path.join(REPO, "tests", "port", "testpass")
FR = os.path.join(REPO, "tests", "port", "full_run")
PREFIX = "pfull_"
GROUPS = ["partnersfull"]
# rows past what the tools can do, out of the groups above (one line each: why); run them by name or partnersfull_known
LOSE = "Game Over in a real battle (auto battler); its host row passes"
KNOWN = {
    "story_52_tree_trunk_pm64": LOSE + ": an Amazy Dayzee (19-20 a hit) at once; the computer gave Lakilester Cloud Nine 3 times",
    "story_63_bobbery_crew_pm64": LOSE + ": Parakarry 4.0, Bombette 2.8 damage a move against Bobbery's 3.6",
    "story_81_moon_pixl": LOSE + ": Thudley 7.5 damage a move against Bobbery's 1.4",
    "story_81_moon_pm64": LOSE + ": Bombette 1.3 damage a move against Bobbery's 1.4",
    "story_85c_dark_bones_pixl": LOSE + ": Dark Bones and his four met at 42 of 60 HP",
    "story_85c_dark_bones_pm64": LOSE + ": Dark Bones and his four met at 16 of 60 HP",
    "story_87_riddle_tower_pm64": LOSE + ": the hands cannot fill Squirt's PM64 meter (always its least, 3)",
}

# a segment's steps as one family plays them: (the script's lines, theirs instead). The row then has its own copy of the
# script, made here
STEPS = {
    # Jerry goes off where Luigi's throw lands, in the trench, a second after it (Bobbery walks to the switch first): the
    # bridge is out and back in the script's 230 frames, so here he goes as it starts to come out
    ("89e_palace_key", "luigi"): ("wait 230\nwhere\nwhere hits A_move_dai\n", "wait_hit A_move_dai z <= -5\n"),
}

# member ids (port/include/port/members.h) and their engines (members_pc.c kPm64Engine, kPixlEngine, kLuigiEngine)
PM64 = {8: ("Goombario", 1), 9: ("Kooper", 2), 10: ("Bombette", 3), 11: ("Parakarry", 4), 12: ("Bow", 7),
        13: ("Watt", 6), 14: ("Sushie", 5), 15: ("Lakilester", 6)}
PIXL = {16: ("Tippi", 1), 17: ("Thoreau", 2), 18: ("Boomer", 3), 19: ("Slim", 6), 20: ("Thudley", 3),
        21: ("Carrie", 4), 22: ("Fleep", 5), 23: ("Cudge", 6), 24: ("Dottie", 7), 25: ("Barry", 2),
        26: ("Dashell", 4), 27: ("Piccolo", 5), 28: ("Tiptron", 1)}
LUIGI = {29: ("Blooey", 1), 30: ("Jerry", 3), 31: ("Torque", 2), 32: ("Hayzee", 5), 33: ("Screamy", 6),
         34: ("Patty", 4)}
FAMILIES = {"pm64": PM64, "pixl": PIXL, "luigi": LUIGI}
MEMBERS = {**PM64, **PIXL, **LUIGI}
HOST = {1: "Goombella", 2: "Koops", 3: "Bobbery", 4: "Yoshi", 5: "Flurrie", 6: "Vivian", 7: "Ms. Mowz"}

ENV = {
    "TTYD_PM64_ROM": "{pm64rom}",
    "TTYD_PM64_LOG": 1,
    "TTYD_SPM_SOURCE": "{spmdisc}",
    "TTYD_SS_SOURCE": "{ssdisc}",
    "TTYD_LABS": "spm_link,spm_pixl_party",
}
SETTINGS = {"pm64_partners": 1, "pm64_join": 0, "pm64_met_all": 1, "luigi_partners": 1, "ss_kersti": 1,
            "background_input": 1}
CRASH = ["OSPanic", "\\bassert", "SIGSEGV", "\\*\\*\\* crash", "\\[flows\\] FAIL", "\\[story\\] STUCK",
         "\\[movesweep\\] .*STUCK"]


def wear_line(m):
    return f"^\\[input\\] practice member {m} wear: joined 1, .*worn 1"


def swap_rx(e, m):
    """one swap that showed: a field move began, then the partner out went and came back in its new look, then m is worn;
    nothing of another swap in between (each ends in its own 'show')"""
    same = "(?:(?!\\[input\\] practice member)[^\\n]*\\n)*?"
    return (f"^\\[party\\] field move: [^\\n]*\\n{same}\\[pswap\\] partner {e}: comes back in its new look\\n{same}"
            f"\\[input\\] practice member {m} show: [^\\n]*worn 1")


def wheel_id(m):
    """a member's id on the Partner wheel (gameplus_pc.c quickSwapPoll): the partner's own, 8 + a PM64 partner, 17 + a
    Pixl, 32 + one of Luigi's"""
    return m if m < 8 else m + 1 if m in PM64 else m + 2 if m in PIXL else m + 4


def worn_for(family, engine, turn):
    """the family's member on that place: alternates by turn where the family has two"""
    ms = sorted(m for m, (_, e) in FAMILIES[family].items() if e == engine)
    return ms[turn % len(ms)] if ms else None


# --- story segments: every full-run segment whose script uses a field ability (X)
def x_uses(text):
    return sum(1 for ln in text.splitlines() if re.match(r"\s*(press|hold|stick)\b.*\bx\b", ln.split("#", 1)[0]))


def story_rows():
    rows = {}
    for turn, name in enumerate(sorted(f[:-4] for f in os.listdir(FR) if f.endswith(".txt") and f[0].isdigit())):
        text = open(os.path.join(FR, name + ".txt"), encoding="utf-8").read()
        base = os.path.join(TP, f"storyhands_{name}.json")
        if x_uses(text) == 0 or not os.path.exists(base):
            continue
        sh = json.load(open(base, encoding="utf-8"))
        m = re.search(r"^#start .*\bparty=(\d)", text, re.M)
        out = int(m.group(1)) if m else 0
        for family in FAMILIES:
            picks = [worn_for(family, e, turn) for e in range(1, 8)]
            picks = [p for p in picks if p is not None]
            # (their ranks as a player who had them along would have them by then: Super Blocks, the story's)
            st = re.search(r"^#start .*\bstory=(\d+)", text, re.M)
            rank = 0 if not st or int(st.group(1)) < 150 else 1 if int(st.group(1)) < 300 else 2
            pre = ["wait_seq 2 3000"] + [f"practice member {p} join" for p in picks] + \
                  [f"practice member {p} rank {rank}" for p in picks if rank] + \
                  [f"practice member {p} wear" for p in picks] + ["wait 30"]
            must = list(sh.get("log_must", []))
            o = worn_for(family, out, turn) if out else None
            if o is not None:
                must.append(wear_line(o))
            who = ", ".join(MEMBERS[p][0] for p in picks)
            script = {"input_pre": pre, "input": f"tests/port/full_run/{name}.txt"}
            if (name, family) in STEPS:
                old, new = STEPS[name, family]
                if text.count(old) != 1:
                    sys.exit(f"gen_partners_full: {name}.txt hasn't the {family} partners' step once: {old!r}")
                steps = [ln.split("#", 1)[0].rstrip() for ln in text.replace(old, new).splitlines()]
                script = {"input": pre + [ln for ln in steps if ln]}
            rows[f"{PREFIX}story_{name}_{family}"] = {
                "desc": f"The added partners through the story: full-run segment {name} (its script uses a field "
                        f"ability {x_uses(text)}x) played as storyhands_{name} does, with the {family} partners "
                        f"joined and worn on their places first ({who}; Kersti beside Mario): the story's own "
                        f"abilities and gates through them, no crash or stuck story; written by "
                        f"tools/port/gen_partners_full.py",
                "groups": GROUPS + [f"partnersfull_story_{family}"],
                "versions": ["us"],
                "backend": "headless",
                "new": True,
                "user_gen": sh["user_gen"],
                "env": {**sh["env"], **ENV},
                "settings": dict(SETTINGS),
                **script,
                "log_must": must,
                "log_must_not": list(sh.get("log_must_not", [])) + [c for c in CRASH if "STUCK" not in c],
                "allow_failures": sh.get("allow_failures", []),
                "timeout": sh.get("timeout", 2400),
                # (a Pixl's stand and walk anims logged as each walk_to starts and ends)
                "repeat_ok": ["^\\[spm\\] Pixl \\S+: (field|battle) \\S+ plays ", "^\\[spm\\] Pixl \\S+: rate: "],
            }
    return rows


# --- rooms whose story or puzzle uses a place's ability (map, story, engine; map,entrance where foes would reach the
# room's middle, or it is water: Mario is a boat there and no partner is out; a story where the room itself takes nobody
# away: Twilight Town's shadow, evt_kagemario.c, does from 201 to 205)
FIELD = [
    ("gor_01", 405, 1), ("hei_01", 70, 2), ("gon_04,w_bero_1", 60, 2), ("tik_01", 405, 2),
    ("gor_03", 405, 3), ("tik_00", 200, 3), ("muj_05", 405, 3), ("dou_09,w_bero", 250, 3), ("moo_00", 361, 3),
    ("las_09,w_bero", 391, 3), ("tou_04", 134, 4), ("usu_00", 219, 4), ("pik_03,s_bero", 337, 4), ("gor_02", 405, 5),
    ("hei_02", 40, 5), ("tou_06", 405, 5), ("mri_06", 405, 5), ("gra_02", 405, 5), ("eki_01", 318, 5),
    ("las_19,w_bero", 405, 5), ("jin_08", 405, 6), ("usu_01", 405, 6), ("las_04,w_bero", 405, 6), ("gor_01", 405, 7),
]


def field_rows():
    rows = {}
    for mp, story, e in FIELD:
        ms = sorted(m for m, (_, en) in MEMBERS.items() if en == e)
        room = mp.split(",")[0]
        # A foe that walks into Mario is fought by the auto battler, then the field again (before, a row stood in the
        # battle's menu to its end and passed with nothing swapped). B: the way out of a Veil, a ride, a rest of a move.
        free = ["press_until_control b 1800"]

        def swap(d, m):
            """X, then m picked d frames into the move as the Partner wheel picks him (the pick waits for the field up
            to a second and a half, else "Not now."); Mario free again, m picked again if he wasn't taken, and worn"""
            pick = f"companion partner {wheel_id(m)}"
            return (["press x", f"wait {d} # timed", pick, "wait 150"] + free + [pick, "wait 90"] + free +
                    ["where", f"practice member {m} show"])

        inp = ["wait_seq 2 3000", "press_until_control b 20000", "wait 120"]
        inp += [f"practice member {m} join" for m in ms]
        must = []
        swaps = dict.fromkeys([e] + ms, 0)  # who was picked, how often
        for k, m in enumerate(ms):
            other = ms[(k + 1) % len(ms)]
            inp += [f"practice member {m} wear", "wait 90"] + free + ["where"]
            for d in (2, 30):
                inp += swap(d, e) + swap(d, m)
                swaps[e] += 1
                swaps[m] += 1
            if other != m:
                inp += swap(15, other) + [f"practice member {m} wear", "wait 90"] + free
                swaps[other] += 1
            must.append(wear_line(m))
        inp += ["press x", "wait 60", f"companion partner {wheel_id(e)}", "wait 120"] + free + ["where", "end"]
        who = ", ".join(MEMBERS[m][0] for m in ms)
        rows[f"{PREFIX}field_{room}_{e}"] = {
            "desc": f"The added partners in a room whose story or puzzle uses {HOST[e]}'s ability: {room} (story "
                    f"{story}), {HOST[e]} out, each added partner on her place in turn ({who}): its ability used, "
                    f"{HOST[e]} picked as on the Partner wheel and back 2 and 30 frames into the move, and the next "
                    f"added partner 15 frames in; each time Mario is free again and the one picked is out (Kersti "
                    f"beside Mario; a foe that comes is fought by the auto battler); written by "
                    f"tools/port/gen_partners_full.py",
            "groups": GROUPS + ["partnersfull_field"],
            "versions": ["us"],
            "backend": "headless",
            "new": True,
            "env": {**ENV, "TTYD_MAP": mp, "TTYD_STORY": str(story),
                    "TTYD_PARTY": ",".join(str(x) for x in [e] + [i for i in range(1, 8) if i != e]),
                    "TTYD_GOD": 1, "TTYD_GOD_POWER": 4, "TTYD_AUTO_BATTLE": 1, "TTYD_AUTO_TEXT": 1, "TTYD_EXIT_FRAMES": 60000},
            "settings": dict(SETTINGS),
            "input": inp,
            "log_must": must + ["^\\[input\\] where: map '" + room, "^\\[input\\] end$"],
            # (a swap a battle fell on shows nothing: every one in the field, and Mario on his feet after it: left in
            # the Veil's motion, 28, he has his controls and can't move; and somebody of this place out with him each
            # time, 'show' only knows who was picked)
            "log_must_not": CRASH + ["STUCK", "^\\[input\\] where: map .*, sequence (?!2,)",
                                     "^\\[input\\] where: map .*, motion (?!0,)", "^\\[input\\] FAIL",
                                     f"^\\[input\\] where: map .*, partner (?!{e} )",
                                     "^\\[input\\] practice member \\d+ show: .*worn 0"],
            # (every swap seen: 'show' and 'where' name who was picked, and are right too when nobody went or came)
            "log_count": [{"rx": swap_rx(e, m), "min": n, "max": n} for m, n in swaps.items()],
            "timeout": 1800,
        }
    return rows


# --- each chapter's boss (area map with an NPC, story, the area's battle table entry: its boss music)
BOSSES = [
    ("hooktail", "gon_04", 60, 20), ("magnus", "mri_01", 405, 20), ("rawk_hawk", "tou_03", 405, 22),
    ("grubba", "tou_03", 405, 23), ("doopliss", "jin_00", 200, 6), ("cortez", "muj_01", 405, 4),
    ("smorg", "rsh_01_a", 405, 1), ("magnus2", "aji_01", 405, 5), ("gloomtail", "las_09", 405, 14),
    ("grodus", "las_28", 405, 15), ("bowser", "las_28", 405, 13), ("shadow_queen", "las_01", 405, 16),
    ("bonetail", "jon_06", 405, 51),
]


def boss_rows():
    rows = {}
    ids = sorted(MEMBERS)
    for b, (boss, mp, story, entry) in enumerate(BOSSES):
        for k in range(3):
            m = ids[(b * 3 + k) % len(ids)]
            name, e = MEMBERS[m]
            rows[f"{PREFIX}boss_{boss}_{name.lower()}"] = {
                "desc": f"The added partners at each chapter's boss: {boss} ({mp}'s battle {entry}, story {story}) "
                        f"with {name} out on {HOST[e]}'s place, rank 2, every move of its own used once (the move "
                        f"sweep), the battle played out (god mode); written by tools/port/gen_partners_full.py",
                "groups": GROUPS + ["partnersfull_boss"],
                "versions": ["us"],
                "backend": "headless",
                "new": True,
                "env": {**ENV, "TTYD_MAP": mp, "TTYD_STORY": str(story),
                        "TTYD_PARTY": ",".join(str(x) for x in [e] + [i for i in range(1, 8) if i != e]),
                        "TTYD_PARTY_RANK": 2, "TTYD_AUTO_BATTLE": 1, "TTYD_AUTO_BATTLE_ASSIST": 2,
                        "TTYD_AUTO_BATTLE_TURNS": 200, "TTYD_AUTO_TEXT": 1, "TTYD_MOVE_SWEEP": 1, "TTYD_GOD": 1,
                        "TTYD_EXIT_FRAMES": 60000},
                "settings": {**SETTINGS, "skip_scenes": 1, "skip_any_scene": 1, "battle_speed": 2},
                "input": ["wait_seq 2 3000", "wait 60", f"practice member {m} join", f"practice member {m} rank 2",
                          f"practice member {m} wear", "wait 90", "maxfp 99", "fp 99", f"battle {entry}",
                          "wait_seq 4 2500", "wait_seq 2 40000", "wait 30", "where", "end"],
                "log_must": [wear_line(m), f"^\\[input\\] battle {entry} of ", "^\\[movesweep\\] rank \\d+: all \\d+ moves used",
                             "^\\[input\\] end$"],
                "log_must_not": CRASH + ["^\\[movesweep\\] .*: not usable now"],
                "timeout": 1500,
            }
    return rows


def main():
    rows = {**story_rows(), **field_rows(), **boss_rows()}
    for key, why in KNOWN.items():
        s = rows[PREFIX + key]
        s["groups"] = ["partnersfull_known"]
        s["desc"] += f". Not in the partnersfull groups: {why}"
    check = "--check" in sys.argv
    old = {f[:-5] for f in os.listdir(TP) if f.startswith(PREFIX) and f.endswith(".json")}
    bad = 0
    for name, s in rows.items():
        text = json.dumps(s, indent=1, ensure_ascii=False) + "\n"
        path = os.path.join(TP, name + ".json")
        if check:
            if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
                print(f"stale: {name}")
                bad += 1
        else:
            open(path, "w", encoding="utf-8", newline="\n").write(text)
    for name in sorted(old - set(rows)):
        if check:
            print(f"left over: {name}")
            bad += 1
        else:
            os.remove(os.path.join(TP, name + ".json"))
    print(f"{len(rows)} rows" + (f", {bad} stale" if check else " written"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
