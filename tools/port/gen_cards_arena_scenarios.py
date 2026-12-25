#!/usr/bin/env python3
"""Write the test pass's scenarios for the Tattle card duels' stages (tests/port/testpass/cards_arena_*.json;
port/src/aurora/cards_arena_aurora.c): a duel on every stage to its end and back in the room, one after the other in
one game (its poses and memory in use logged before each), at each shape of screen and with the remake's look; the
stage picked by the card dealt; and online, both games on the same one, and the first one with an older game.

  gen_cards_arena_scenarios.py           (re)write them
  gen_cards_arena_scenarios.py --check   write nothing, exit 1 if a file differs
"""
import os
import re
import sys

import scenario_write
from gen_cards2_scenarios import BASE_ENV, BASE_SETTINGS, NO_FAULT, OUT, ROOT

SOURCE = os.path.join(ROOT, "port", "src", "aurora", "cards_arena_aurora.c")
WIDE = {"widescreen": 1, "window_w": 1280, "window_h": 720}


def arenas():
    """[(area, stage folder)] in their numbers' order, from the source"""
    text = open(SOURCE, encoding="utf-8").read()
    return [("gor", "stg_00_0")] + re.findall(r'^    \{"(\w+)", "(stg_\w+)", ', text, re.M)


def write(name, d):
    scenario_write.write_json(os.path.join(OUT, name + ".json"), dict({"groups": ["cards_arena"], "versions": ["us"],
                                                                       "new": True}, **d))


def every(name, desc, settings, env=None, build=None):
    """a duel on each stage, and one more on the first: the last asked for says the one before it ended and gave the
    room back, and what is in use then is like for like with the first"""
    all_ = arenas()
    e = dict(BASE_ENV)
    e.update({"TTYD_MODERUN_DUEL": "1", "TTYD_MODERUN_DUELS": str(len(all_) + 1), "TTYD_CARDS_ARENA": "all",
              "TTYD_CARDS_AUTO": "1", "TTYD_EXIT_FRAMES": 200000})
    e.update(env or {})
    inp, shots = ["wait 240"], []
    for i, (area, _) in enumerate(all_):
        shot = "%02d_%s" % (i, area)
        shots.append(shot)
        inp += ["until cards units=4 6000", "wait 30", "shot " + shot, "until cards over 12000"]
    d = {"desc": desc, "env": e, "settings": dict(BASE_SETTINGS, **settings),
         "input": inp + ["wait 600", "end"], "expect_shots": shots,
         "log_must": ["\\[cards2\\] arena %d %s \\(%s\\)" % (i, a, s) for i, (a, s) in enumerate(all_)] +
                     ["\\[cards2\\] back at the table",
                      "\\[moderun\\] duel %d of %d asked: " % (len(all_) + 1, len(all_) + 1)],
         "log_must_not": NO_FAULT + ["\\[moderun\\] control not back"], "timeout": 2400}
    if build:
        d["build"] = build
    write(name, d)


# (no A for 400 frames after an online duel: the results screen closes itself, and A there is Rematch)
def online(name, desc, host_env, guest_env, host_log, guest_log):
    tab = ["dev ifnot tab=online then pad 1 right 4", "dev wait 16"] * 10
    row = ["dev ifnot orow=Party... then pad 1 down 4", "dev wait 12"] * 14
    shut = ["dev ifnot menu closed then pad 1 cancel 4", "dev wait 30"] * 6
    host = ["wait_peer here 6000", "wait 300", "dev pad 1 attach", "dev wait 30", "dev pad 1 start 4",
            "dev until menu 600", "dev wait 40"] + tab + ["dev expect tab=online", "dev pad 1 confirm 4",
            "dev wait 60"] + row + ["dev expect orow=Party...", "dev pad 1 confirm 4", "dev wait 60"] + \
        ["dev pad 1 right 4", "dev wait 14"] * 4 + ["dev pad 1 confirm 4", "dev wait 60"] + shut + [
            "dev until cards units=4 6000", "wait 20", "shot host_duel", "dev until cards over 12000",
            "wait 400", "press_until_pick a 1 30000", "dev until control 3600", "wait 60", "shot host_back",
            "wait_peer field 3000", "wait 300"]
    guest = ["wait_peer here 6000", "press_until_pick none 14 9000", "dev until cards units=4 6000", "wait 20",
             "shot guest_duel", "dev until cards over 12000", "wait 400", "press_until_pick a 1 30000", "wait_seq 2 3000",
             "wait 120", "shot guest_back", "wait_peer field 3000", "wait 300"]
    env = {"TTYD_MAP": "gor_01,s_bero", "TTYD_STORY": "21", "TTYD_PARTY": "1,2", "TTYD_AUTO_TEXT": 1,
           "TTYD_EXIT_FRAMES": 40000, "TTYD_LABS": "online_party,cards_stage", "TTYD_SET_cards_classic": 0,
           "TTYD_MODERUN": "1", "TTYD_MODERUN_TATTLES": "all", "TTYD_CARDS_AUTO": "2", "TTYD_RESULTS_PICK": "leave"}
    write(name, {
        "desc": desc, "env": env, "settings": dict(WIDE, background_input=1),
        "online": {"link": "relay", "check": {"progress": False, "drift": False}, "players": [
            {"role": "host", "backend": "offscreen", "env": dict({"TTYD_SYNC_PICK": 1}, **host_env), "input": host,
             "log_must": host_log + ["^\\[cards2\\] the duel is over: ",
                                     "^\\[together\\] the party game is over: back to the adventure"],
             "log_must_not": ["\\[flows\\] FAIL", "couldn't start"], "allow_failures": ["stuck"],
             "expect_shots": ["host_duel", "host_back"]},
            {"role": "guest", "backend": "offscreen", "env": guest_env, "input": guest,
             "log_must": guest_log + ["^\\[cards2\\] the duel is over: ", "^\\[cards2\\] the show is over: back to gor_01"],
             "allow_failures": ["stuck"], "expect_shots": ["guest_duel", "guest_back"]}]},
        "timeout": 1800})


def after(name, desc, env, settings, wear, play, over, before, back):
    """one duel on a new stage from a room and its end: the duel's own music on the stage, then the room's music, the
    partner who was out and Mario's control back ("in the room again", logged once he has been free a second)"""
    e = {k: v for k, v in BASE_ENV.items() if k != "TTYD_AUTO_TEXT"}
    e.update({"TTYD_AUTO_TEXT": "0", "TTYD_EXIT_FRAMES": 40000})
    e.update(env)
    write(name, {
        "desc": desc, "env": e, "settings": dict(BASE_SETTINGS, **dict(WIDE, **settings)),
        "input": ["wait_seq 2 3000"] + ([] if play else ["press_until_control b 3000"]) + wear +
                 (["wait 260", "press a", "wait 40", "press a"] if "TTYD_CARDS3_TALK" in env else []) +
                 ["until cards turn=0 6000" if play else "until cards units=1 6000", "wait 150", "shot duel"] + play +
                 ["until cards over 12000", "press_until_map b %s 20000" % back, "wait 240",
                  "press_until_control b 3000", "wait 90", "where", "shot back", "stick -100 0 30", "wait 10", "where", "shot walked", "end"],
        "expect_shots": ["duel", "back", "walked"],
        "log_must": ["\\[cards2\\] arena [1-9]\\d* ", "\\[cards2\\] leaving the room: track (?!none)\\S+, " + before,
                     "\\[cards2\\] in the duel: track BGM_CHUBOSS_BATTLE1, ",
                     "\\[cards2\\] the duel is over: " + over,
                     "\\[cards2\\] in the room again: track (?!none)\\S+ \\(the same\\), " + before +
                     " \\(the same\\), control 1", "^\\[input\\] end$"],
        "log_must_not": NO_FAULT + ["ANOTHER"], "timeout": 900})


def main():
    if "--check" in sys.argv:
        scenario_write.start_check()
    every("cards_arena_all", "Tattle card duels: one on each area's stage to its end and back in the room, at 16:9, "
          "the computer on both sides; poses and memory in use before each", WIDE)
    every("cards_arena_43", "Tattle card duels: every stage at 4:3", {"aspect_ratio": 1, "window_w": 960,
                                                                       "window_h": 720})
    every("cards_arena_219", "Tattle card duels: every stage at 21:9", {"aspect_ratio": 4, "window_w": 1680,
                                                                         "window_h": 720})
    every("cards_arena_phone_port", "Tattle card duels: every stage on a phone held upright, the touch controls shown",
          {"widescreen": 1}, env={"TTYD_TOUCH_DEVICE": "1170x2532@460,0,141,0,102"}, build="touch")
    every("cards_arena_remake", "Tattle card duels: every stage with the remake's look",
          dict(WIDE, remake_models_on=1, remake_maps_on=1, texture_remake_icons=1, texture_remake_ui=1,
               texture_remake_hud=1, texture_remake_battle=1, texture_remake_tattle=1, remake_look=1),
          env={"TTYD_REMAKE_ROOT": "{remakedir}", "TTYD_REMAKE_MODELS": "1", "TTYD_REMAKE_MAPS": "1"})
    laps = 3 * len(arenas()) + 1
    e = dict(BASE_ENV)
    e.update({"TTYD_MODERUN_DUEL": "1", "TTYD_MODERUN_DUELS": str(laps), "TTYD_CARDS_ARENA": "all",
              "TTYD_CARDS_AUTO": "1", "TTYD_EXIT_FRAMES": 500000})
    write("cards_arena_laps", {
        "desc": "Tattle card duels: three times round every stage in one game; the poses and memory in use, logged "
                "before each duel, level off once every stage has been seen",
        "env": e, "settings": dict(BASE_SETTINGS, **WIDE),
        "input": ["wait 240"] + ["until cards units=1 6000", "until cards over 12000"] * (laps - 1) + ["wait 600", "end"],
        "log_must": ["\\[moderun\\] duel %d of %d asked: 28 poses, " % (laps, laps)],
        "log_must_not": NO_FAULT, "timeout": 5400})
    e = dict(BASE_ENV)
    e.update({"TTYD_MODERUN_DUEL": "2", "TTYD_MODERUN_DUELS": "8", "TTYD_CARDS_AUTO": "1", "TTYD_EXIT_FRAMES": 90000})
    write("cards_arena_pick", {
        "desc": "Tattle card duels: eight in a row against the champion, each on the stage of the area its strongest "
                "card with one home is from, as the Tattle Log has it",
        "env": e, "settings": dict(BASE_SETTINGS, **WIDE),
        "input": ["wait 240"] + ["until cards units=1 6000", "until cards over 12000"] * 7 +
                 ["wait 600", "end"],
        "log_must": ["\\[cards2\\] arena: the strongest card with a home is \\d+ \\(5 stars\\): \\w+",
                     "\\[cards2\\] arena [1-9]\\d* \\w+ \\(stg_", "\\[moderun\\] duel 8 of 8 asked: "],
        "log_must_not": NO_FAULT, "timeout": 1200})
    online("cards_arena_online", "A Tattle card duel online (a relay room): the host's game picks the stage and both "
           "play on it", {"TTYD_CARDS_ARENA": "7"}, {},
           ["^\\[cards2\\] arena 7 gra \\(stg_04_1\\)$"], ["^\\[cards2\\] arena 7 gra \\(stg_04_1\\), the host's pick$"])
    online("cards_arena_online_old", "A Tattle card duel online against a game from before the stages: both play on the "
           "first one", {"TTYD_CARDS_ARENA": "7"}, {"TTYD_SYNC_OLD_CARDS": "1"},
           ["^\\[cards2\\] arena: player 2's game knows one stage only$", "^\\[cards2\\] arena 0 gor \\(stg_00_0\\)$"],
           ["^\\[cards2\\] arena 0 gor \\(stg_00_0\\), the host's pick$"])
    after("cards_arena_after_win", "A Tattle card duel won against the Petalburg Koopa on the Great Tree's stage: "
          "Petalburg's music, Goombella and Mario's control back after it",
          {"TTYD_MAP": "nok_00", "TTYD_PARTY": "1", "TTYD_CARDS3_TALK": "petal_koopa", "TTYD_CARDS_AUTO": "1",
           "TTYD_CARDS_LOSER": "1", "TTYD_CARDS_ARENA": "5"}, {}, [], [], "side 0 wins", "partner 1", "nok_00")
    after("cards_arena_after_loss", "A Tattle card duel lost to the Petalburg Koopa on the Palace's stage with Kooper "
          "(a linked Paper Mario 64) out: Petalburg's music, Kooper and Mario's control back after it",
          {"TTYD_MAP": "nok_00", "TTYD_PARTY": "2,1", "TTYD_CARDS3_TALK": "petal_koopa", "TTYD_CARDS_AUTO": "1",
           "TTYD_CARDS_LOSER": "0", "TTYD_CARDS_ARENA": "17", "TTYD_PM64_ROM": "{pm64rom}", "TTYD_PM64_LOG": "1"},
          {"pm64_partners": 1, "pm64_met_all": 1, "pm64_join": 0}, ["practice member 9 wear"], [],
          "side 1 wins", "partner 9", "nok_00")
    after("cards_arena_after_quit", "A Westside duel on the Glitz Pit's stage left partway with Z, Koops out: the "
          "Westside's music, Koops and Mario's control back after it",
          {"TTYD_MODERUN_DUEL": "1", "TTYD_PARTY": "2,1", "TTYD_CARDS_ARENA": "6"}, {}, [],
          ["press z"], "side 1 wins", "partner 2", "gor_02")
    if scenario_write.checking():
        return scenario_write.finish_check("gen_cards_arena_scenarios")
    print("written")
    return 0


if __name__ == "__main__":
    sys.exit(main())
