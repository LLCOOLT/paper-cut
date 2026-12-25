#!/usr/bin/env python3
"""The Pit of 100 Trials played through, all 100 floors, and the Pit of 1000 past floor 100.

  gen_pit_full.py            (re)writes tests/port/testpass/pitfull_*.json

Pit of 100 rows: the full run's late-game file (90_grodus: ultra gear, every partner, HP 125), into the Pit by tik_06's pipe, every floor in turn:
a battle floor's enemy fought (`fight`: the field touch, the floor's own battle; the auto battler with god mode,
TTYD_GOD_POWER 10 as the battle-win hook), down the risen pipe; a rest floor's chest opened and down its pipe
(dokan_3); floor 100's Bonetail (his scene, his battle), his chest, and the pipe home to tik_06. No Mover
(TTYD_MODERUN_PITCOOP "N,menu": the test's own no-Mover switch, nothing started), so each floor is its battle.
Each row checks every floor reached (GSW_JON_FLOOR 0..99), every rest chest's badge and Return Postage, and no
crash, stall, refused or stuck fight.
The linked-foe rows and the Pit of 1000's run on the Aurora build offscreen: the modes' PM64 foes
(pm64_media_aurora.c) and the Pit of 1000 (pit1000_aurora.c) aren't in the headless build.
Variants: the game's own foes; Paper Mario 64's (the ROM linked, "pm64_enemies" with the full mix); Super Paper
Mario's (the disc, every fight picked); and a real-fight row (god mode for Mario's HP only, the damage his own)
over floors 91-100.
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "tests", "port", "testpass"))

# the chests' rewards, floor 10 to 100 (jon.c treasure_tbl: Sleepy Stomp ... Lucky Day, Return Postage)
TREASURE = {10: 245, 20: 252, 30: 287, 40: 306, 50: 1, 60: 254, 70: 255, 80: 322, 90: 303, 100: 291}

# onto the pipe (30 high, the middle of the room) by one aimed jump, then down it (a held up+A jump from in front
# overshot it on floor 89, landing behind it every time)
PIPE_DOWN = ["walk_to 0 65 900", "wait 20", "jump_to 0 0 150", "wait 20", "walk_to 0 0 60", "hold down 60"]


def pipe_down(f):
    """down the pipe from floor f, tried again (twice) while the floor counter isn't f yet: a jump onto the pipe
    can land short (floor 89 once: Mario beside it, the next floor's steps then played on the old one)"""
    s = PIPE_DOWN + ["wait 300"]
    for _ in range(2):
        s += ["unless gsw 1321=%d; %s" % (f, step) for step in ["until control 3000"] + PIPE_DOWN + ["wait 300"]]
    return s


def floor_steps(f):
    """input for floor f (1-based), arrived on it"""
    if f == 100:
        # Bonetail's scene starts the fight by itself (no control before it); then his chest and the pipe home
        return ["where gsw 1321", "until battle start 4000", "until battle over 150000", "until control 3000",
                "wait 120", "where mobjs", "walk_to 60 250 900", "walk_to 250 250 600", "walk_to 250 204 300", "wait 10", "press a", "wait 200",
                "press_until_control a 900", "wait 30", "walk_to dokan_1 3000", "wait_map tik_06 3000",
                "until control 1500", "where"]
    # (a floor's enemy can rush Mario as he lands: its battle first, then control)
    s = ["unless control; until battle over 30000", "until control 3000", "wait 30", "where gsw 1321"]
    if f % 10 == 0:
        # the chest (A facing it), then the blue switch left of the middle (hit from below) raises the pipe down
        # (from the left: Charlieton, when he is there, stands on the right and wanders; A by him would talk)
        s += ["walk_to -45 -55 600", "walk_to 0 -76 300", "wait 10", "press a", "wait 200", "press_until_control a 900", "wait 30",
              "walk_to -75 0 600", "wait 10", "press a", "wait 200", "until control 900", "wait 60"]
        s += pipe_down(f)
    else:
        s += ["fight 9000 any", "until control 1500", "wait 90"] + pipe_down(f)
    return s


def pit100(name, desc, first, settings, env_extra, groups, timeout, backend="headless", must_extra=(), last=100):
    env = {
        "TTYD_LOAD_SAVE": "{out}/user/start.gci",
        "TTYD_LOAD_SAVE_SLOT": "0",
        "TTYD_AUTO_BATTLE": "1",
        "TTYD_AUTO_BATTLE_TURNS": 300,
        "TTYD_GOD": "1",
        "TTYD_GOD_POWER": "10",
        "TTYD_AUTO_TEXT": "1",
        "TTYD_MODERUN_PITCOOP": "999,menu",
        "TTYD_EXIT_FRAMES": 4000 * (last + 1 - first) + (200000 if last == 100 else 40000),
    }
    env.update(env_extra)
    env = {k: v for k, v in env.items() if v is not None}
    ids = [TREASURE[f] for f in sorted(TREASURE) if first <= f <= last]
    have = ["where have " + " ".join(str(i) for i in ids[:5])] + (["where have " + " ".join(str(i) for i in ids[5:])]
                                                                  if ids[5:] else [])
    # the finished file loaded; floor 1 by tik_06's pipe (the way in), a later start warped onto its floor's pipe
    inp = ["until control 3000", "gsw 1321 %d" % (first - 1)]
    if first == 1:
        inp += ["practice warp tik_06", "wait_map tik_06 3000", "until control 1500"] + PIPE_DOWN + ["wait_map jon_00 3000"]
    else:
        m = "jon_06" if first == 100 else "jon_00" if first < 50 else "jon_01" if first < 80 else "jon_02"
        inp += ["practice warp %s dokan_2" % m, "wait_map %s 3000" % m]
    inp += have
    for f in range(first, last + 1):
        inp += floor_steps(f)
    inp += have + ["end"]
    must = ["\\[input\\] where gsw .*\\(1321\\) = %d$" % (f - 1) for f in range(first, last + 1)]
    must += ["(?s)where have %d = 0 .*where have %d = [1-9]" % (i, i) for i in ids]
    if last < 100:
        inp.insert(len(inp) - len(have) - 1, "until control 3000")
        inp.insert(len(inp) - len(have) - 1, "where gsw 1321")
        must += ["\\[input\\] where gsw .*\\(1321\\) = %d$" % last]
    must += list(must_extra) + (["\\[input\\] where: map 'tik_06'"] if last == 100 else []) + ["^\\[input\\] end$"]
    d = {
        "desc": desc,
        "groups": groups,
        "versions": ["us"],
        "backend": backend,
        "new": True,
        "user_gen": [{"script": "tools/port/full_run_card.py", "args": ["90_grodus"], "dest": "start.gci"}],
        "settings": dict({"skip_scenes": 1, "skip_any_scene": 1, "battle_speed": 2}, **settings),
        "env": env,
        "input": inp,
        "log_must": must,
        "log_must_not": [
            "\\[input\\] FAIL",
            "\\[flows\\] (FAIL|STUCK)",
            "\\[story\\] STUCK",
            "fight: no enemy NPC on this map",
            "walk_to \\S+.*: not reached",
            "running away",
            "OSPanic",
            "\\*\\*\\* crash",
            "\\bassert",
        ],
        "timeout": timeout,
    }
    with open(os.path.join(OUT, name + ".json"), "w", encoding="utf-8", newline="\n") as fh:
        json.dump(d, fh, indent=1, ensure_ascii=False)
        fh.write("\n")


def pit1000(name, desc, start, leave_on, settings, env_extra, must_extra, timeout):
    env = {
        "TTYD_LOAD_SAVE": "{out}/user/start.gci",
        "TTYD_LOAD_SAVE_SLOT": "0",
        "TTYD_AUTO_BATTLE": "1",
        "TTYD_AUTO_BATTLE_TURNS": 300,
        "TTYD_GOD": "1",
        "TTYD_GOD_POWER": "10",
        "TTYD_AUTO_TEXT": "1",
        "TTYD_PIT1000_EXIT": "300",
        "TTYD_PIT1000_TEST": "7,%d" % start,
        "TTYD_PIT1000_CARD": "90",
        "TTYD_ROGUE_PICK": "30",
        "TTYD_EXIT_FRAMES": 4000 * ((leave_on or 1001) - start) + 40000,
    }
    if leave_on:
        env["TTYD_PIT1000_LEAVE_ON"] = str(leave_on)
    env.update(env_extra)
    last = (leave_on - 1) if leave_on else 1000
    must = ["\\[pit1000\\] run from gor_01: seed 7, floor %d" % start]
    must += ["\\[pit1000\\] floor %d: (battle|rest|boss) \\(" % f for f in range(start, last + 1)]
    must += ["\\[pit1000\\] floor %d: battle over \\(1\\)" % f for f in range(start, last + 1) if f % 10 or f % 50 == 0]
    must += must_extra
    must += (["\\[pit1000\\] test: leaving on floor %d" % leave_on, "\\[pit1000\\] run left, kept on floor %d" % leave_on]
             if leave_on else ["\\[pit1000\\] run won on floor 1000"])
    must += ["\\[pit1000\\] the file's pouch back", "\\[pit1000\\] test done"]
    d = {
        "desc": desc,
        "groups": ["pitfull"],
        "versions": ["us"],
        "backend": "offscreen",
        "new": True,
        "user_gen": [{"script": "tools/port/full_run_card.py", "args": ["90_grodus"], "dest": "start.gci"}],
        "settings": dict({"skip_scenes": 1, "skip_any_scene": 1, "battle_speed": 2}, **settings),
        "env": env,
        # (the file loads in the palace, where the story keeps Mario: the run starts in Rogueport's plaza, 700 free
        # frames after he is there; TTYD_PIT1000_EXIT ends the game once it is over)
        "input": ["until control 3000", "practice warp gor_01", "wait_map gor_01 3000", "until control 1500",
                  "wait %d" % env["TTYD_EXIT_FRAMES"]],
        "log_must": must,
        "log_must_not": [
            "\\[pit1000\\] run lost",
            "\\[pit1000\\] test start refused",
            "\\[pit1000\\] the run couldn't be kept",
            "\\[flows\\] (FAIL|STUCK)",
            "\\[story\\] STUCK",
            "running away",
            "OSPanic",
            "\\*\\*\\* crash",
            "\\bassert",
        ],
        "timeout": timeout,
    }
    with open(os.path.join(OUT, name + ".json"), "w", encoding="utf-8", newline="\n") as fh:
        json.dump(d, fh, indent=1, ensure_ascii=False)
        fh.write("\n")


def main():
    base = ("The Pit of 100 Trials played through on the full run's late-game file (90_grodus: ultra gear, every partner, HP 125), floors %d-100 (tools/port/gen_pit_full.py): "
            "each battle floor's enemy touched in the field and its battle won (the auto battler, god mode%s), down "
            "the risen pipe; each rest floor's chest opened and down its pipe; floor 100's Bonetail fought, his "
            "chest (Return Postage) and the pipe home to tik_06. No Mover (the test's switch). %s")
    hook = ", TTYD_GOD_POWER as the battle-win hook"
    pit100("pitfull_pit100", base % (1, hook, "The game's own foes."), 1, {}, {}, ["pitfull"], 7200)
    pit100("pitfull_pit100_pm64", base % (1, hook, "Paper Mario 64's foes: the player's ROM linked, 'Paper Mario 64 "
           "enemies in the modes' on with the full mix (every fight PM64's where it can be)."), 1,
           {"pm64_enemies": 1, "pm64_enemies_mix": 3}, {"TTYD_PM64_ROM": "{pm64rom}", "TTYD_PM64_LOG": 1},
           ["pitfull", "pm64"], 7200, "offscreen",
           ["\\[pm64\\] modes: pit fight \\(depth 1\\) picked, [1-9]", "\\[pm64\\] modes: pit fight \\(depth 7\\) picked, [1-9]"])
    pit100("pitfull_pit100_spm", base % (1, hook, "Super Paper Mario's foes: the player's disc, every fight picked "
           "(TTYD_SPM_FOES_ALL)."), 1, {"spm_foes": 1}, {"TTYD_SPM_SOURCE": "{spmdisc}", "TTYD_SPM_FOES_ALL": "1"},
           ["pitfull", "spm"], 7200, "offscreen",
           ["^\\[spm-foes\\] pit fight: picked, [1-9]"])
    real = " for Mario's HP only: no battle-win hook, the damage his own"
    pit100("pitfull_pit100_real", base % (1, real, "Floors 1-10 fought for real (the row ends on floor 11)."), 1, {},
           {"TTYD_GOD_POWER": None}, ["pitfull"], 3600, last=10)
    pit100("pitfull_pit100_bonetail_real", base % (100, real, "Bonetail fought for real."), 100, {},
           {"TTYD_GOD_POWER": None, "TTYD_AUTO_BATTLE_TURNS": 600}, ["pitfull"], 5400)
    p1000 = ("Pit of 1000 past floor 100 (tools/port/gen_pit_full.py): the late-game file (90_grodus) lent, a run from floor %d (TTYD_PIT1000_TEST), every "
             "floor's battle won (the auto battler, god mode, TTYD_GOD_POWER as the battle-win hook), each rest's and "
             "boss's pick taken by itself, each hundredth floor's rule card closed by itself. %s")
    # (floors 1-99 are the Pit of 100's own sets, played through by the pitfull_pit100 rows above)
    pit1000("pitfull_pit1000_95_161", p1000 % (95, "Floors 95-160: Bonetail on 100 and his rule, the areas' fights "
            "past it, the rests of 110-140 and the boss of 150; leaves on 161."), 95, 161, {}, {},
            ["\\[pit1000\\] floor 100: a new rule: Charged enemies", "\\[pit1000\\] floor 150: boss \\("], 7200)
    pit1000("pitfull_pit1000_195_211", p1000 % (195, "Floors 195-210: floor 200's boss and its rule, No battle items; "
            "leaves on 211."), 195, 211, {}, {}, ["\\[pit1000\\] floor 200: a new rule: No battle items"], 3600)
    pit1000("pitfull_pit1000_pm64", p1000 % (95, "Paper Mario 64's foes (the ROM linked, the full mix), floors 95-125."),
            95, 126, {"pm64_enemies": 1, "pm64_enemies_mix": 3}, {"TTYD_PM64_ROM": "{pm64rom}", "TTYD_PM64_LOG": 1},
            ["\\[pm64\\] modes: pit fight \\(depth 8\\) picked, [1-9]"], 5400)
    pit1000("pitfull_pit1000_spm", p1000 % (95, "Super Paper Mario's foes (the disc, every fight picked), floors 95-125."),
            95, 126, {"spm_foes": 1}, {"TTYD_SPM_SOURCE": "{spmdisc}", "TTYD_SPM_FOES_ALL": "1"},
            ["^\\[spm-foes\\] pit fight: picked, [1-9]"], 5400)
    pit1000("pitfull_pit1000_bottom", p1000 % (991, "Floors 991-1000: every rule in play, Bonetail at the bottom, the "
            "run won."), 991, 0, {}, {}, ["\\[pit1000\\] floor 1000: boss \\(Bonetail"], 3600)

if __name__ == "__main__":
    main()
