#!/usr/bin/env python3
"""The online rows in which the guests play (testpass group "online_play"). In "online_story" (gen_online_story.py)
a guest only follows; here every player has a part, nobody is unbeatable, and at the end every game must hold the
same world as the host's ("check": {"same_world": true}: story, room, HP, coins, items, badges, digests).

  onlplay_story_<segment>_<n>p   the host plays the story segment with its battles fought for real ($TTYD_HANDS: no
                                 god mode); each guest chooses its own unit's commands through the menus, guards,
                                 and, where the table says, has its turn in the field: a talk, a block, its
                                 partner's move, a swap ("wait_peer act:..."), the host waiting till they're done
  onlplay_boss_<chapter>_4p      the same with four players in each chapter's boss: guest 2's connection is down
                                 for 10 s in the fight, guest 3's game is killed in it and opened again (Rejoin)
  onlplay_faults_*               the *_faults rows as players play them (one adventure, the host's pick 1): a talk,
                                 room changes and battles at 3 and 4 players under drops, delays and disconnects
  onlplay_soak_<n>p              the same round again and again, half an hour of game time
  onlplay_partner_buttons_2p     player 2's X, R and L in the field: a partner's move, a swap on and a swap back
  onlplay_shop_guest_buys        the guest who plays Mario buys; the coins and the item are everyone's
  onlplay_jp_*, onlplay_eu_*     a story part, a battle and a rejoin, all games Japanese, or European in two languages
                                 (group "online_play_regions": not in the 0.7.1 round, US only)

    python tools/port/gen_online_play.py
    python tools/port/testpass.py run online_play --run NAME --versions us --jobs 1
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import full_run  # noqa: E402
import gen_online_story as story  # noqa: E402
import testpass  # noqa: E402

OUT = testpass.SCENARIOS
GROUP = "online_play"
PRE = "onlplay_"
GOD = ("TTYD_AUTO_BATTLE", "TTYD_GOD", "TTYD_GOD_POWER", "TTYD_VERSUS_CPU_SAC", "TTYD_FOE_HP")
CRASH = [r"\*\*\* crash", "OSPanic"]
BACK = "wait_seq 2 30000"

# The host's walk after a guest's talk, around the character talked to (it stands where the talk left it): the step it
# goes before, and the point
AROUND = {
    "48d_rawk_hawk": ("walk_to n_bero stop 600", "walk_to 0 130 600"),
}

# A fight the hands lose fairly at their usual 7 guards in 10: a careful player there (every hit guarded, healed at
# half HP); it can still be lost.
CAREFUL = {
    "91_shadow_queen": {"TTYD_HANDS_GUARD": "1", "TTYD_HANDS_GUARD_PCT": "100", "TTYD_HANDS_HEAL": "50"},
}

# Rows that fail now, and rightly: what each waits for, added to its description. Take a line out with the fix.
WAITS = {}

# segment: (what it is, the guests' turns). A turn: (the host's map, which of its "press_until_control" steps the
# turn comes after (0 the first), the acts each guest does); the steps counted from the
# guests' join on
STORY = {
    "19_hooktail": ("Hooktail's castle and Hooktail", []),
    "41_minors": ("the Glitz Pit's minor league", [("tou_10", 0, ["talk"])]),
    "48d_rawk_hawk": ("the Glitz Pit's title match, Rawk Hawk", [("tou_08", 0, ["talk"])]),
    "55_doopliss": ("Doopliss in the steeple", [("jin_04", 1, ["block"])]),
    "59d_doopliss_again": ("Doopliss's second fight and the Ruby Star", [("jin_04", 5, ["block"])]),
    "91_shadow_queen": ("the Shadow Queen", [("las_30", 1, ["block"])]),
}
# chapter: (its boss's segment, the boss's room, the boss)
BOSS = {
    "1_hooktail": ("19_hooktail", "gon_11"),
    "2_magnus": ("39_magnus", "mri_01"),
    "3_macho_grubba": ("49a_macho_grubba", "tou_03"),
    "4_doopliss": ("59d_doopliss_again", "jin_04"),
    "5_cortez": ("69b_cortez", "muj_12"),
    "6_smorg": ("77b_smorg", "rsh_06_a"),
    "7_magnus2": ("85_magnus", "aji_14"),
    "8_shadow_queen": ("91_shadow_queen", "las_29"),
}


def hands_env(seg):
    was, full_run.HANDS = full_run.HANDS, True
    try:
        return full_run.segment_env(os.path.join(full_run.SEG_DIR, seg + ".txt"))
    finally:
        full_run.HANDS = was


def guests(s):
    return s["online"]["players"][1:]


def after(lines, step, new):
    """`new` put after the first line that starts with `step`"""
    for i, ln in enumerate(lines):
        if ln.startswith(step):
            lines[i + 1:i + 1] = new
            return
    raise SystemExit(f"no step {step!r}")


def world_at_end(s):
    """every game's world line in the host's last pause, when nothing changes any more"""
    host = s["online"]["players"][0]
    i = host["input"].index("online last_pause")
    after_pause = next(k for k in range(i, len(host["input"])) if host["input"][k] == "wait 400")
    host["input"].insert(after_pause + 1, "wait_peer world")
    for g in guests(s):
        k = g["input"].index("wait_peer paused_last 60000")
        k = next((n for n in range(k, len(g["input"])) if g["input"][n].startswith("where coop")), k + 1)
        g["input"].insert(k + 1, "wait_peer world")
    s["online"]["check"]["same_world"] = True


def played(seg, name, players):
    """the story row with its battles fought, each guest its own unit's player"""
    s = story.story_row(seg, name, players=str(players))
    s["groups"] = [GROUP]
    for k in GOD:
        s["env"].pop(k, None)
    s["env"].update(hands_env(seg))
    s["env"].update(CAREFUL.get(seg, {}))
    s["env"]["TTYD_AUTO_BATTLE_ITEMS"] = 1  # (an item when one helps: the shared bag's, used by any player)
    for g in s["user_gen"]:
        g["args"].append("--hands")
    for p in s["online"]["players"]:
        p["log_must"] = p.get("log_must", []) + [r"^\[story\] test hooks: hands"]
        p["log_must_not"] = p.get("log_must_not", []) + CRASH
    # (the host's own fights take longer than the god chain's)
    s["timeout"] = 2700
    s["env"]["TTYD_EXIT_FRAMES"] = 120000
    world_at_end(s)
    return s


def turns(s, table, n):
    """the guests' turns in the field, the host's script standing meanwhile"""
    host = s["online"]["players"][0]["input"]
    joined = next(i for i, ln in enumerate(host) if ln.startswith("wait_peer coop"))
    steps = [i for i, ln in enumerate(host) if i > joined and ln.startswith("press_until_control")]
    for mapname, nth, acts in table:
        host[steps[nth]] += "\n" + "\n".join([f"wait_peer acts:{len(acts) * (n - 1)} 20000",
                                              "press_until_control a 6000", "wait 60"])
        for g in guests(s):
            k = [i for i, ln in enumerate(g["input"]) if ln.startswith("wait_peer map=")][-1]
            g["input"][k:k] = [f"wait_peer map={mapname} 60000", "wait_peer room 6000", "wait 240"] + \
                [x for a in acts for x in (f"wait_peer act:{a} 12000", "wait 120")]
    s["online"]["players"][0]["input"] = "\n".join(host).split("\n")
    return s


def story_row(seg, n):
    what, table = STORY[seg]
    s = played(seg, f"{PRE}story_{seg}_{n}p", n)
    for g in guests(s):
        # (its own turns, entered in its own menus; never the computer's)
        g["log_must"].append(r"^\[hands\] ring \(the partner\): .*: A$")
        g["log_must_not"].append(r"^\[hands\] .*the computer enters it")
    s["online"]["players"][0]["log_must"].append(r"player 2's menu shown here closed \(chosen")
    if table:
        turns(s, table, n)
    if seg in AROUND:
        host = s["online"]["players"][0]["input"]
        talk = next(i for i, ln in enumerate(host) if ln.startswith("wait_peer acts"))
        at = next(i for i, ln in enumerate(host) if i > talk and ln == AROUND[seg][0])
        host.insert(at, AROUND[seg][1])
    s["desc"] = (f"Playing together with {n} players through {what} ({seg}), every battle fought for real (no god "
                 "mode, so it can be lost): the guests choose their own units' commands in the menus, time their "
                 "own action commands and guards and use the shared bag" +
                 ("; in the field each does its own part (" + ", ".join(a for t in table for a in t[2]) + ")"
                  if table else "") +
                 "; every room, scene and battle followed, and at the end every game holds the host's world")
    return s


def boss_row(chapter, seg, room):
    s = played(seg, f"{PRE}boss_{chapter}_4p", 4)
    g1, g2, g3 = guests(s)
    fight = [f"wait_peer map={room} 90000", "wait_peer battle 90000", "wait_seq 4 9000"]
    g2["env"]["TTYD_NET_FAULTS"] = "offline_battle:4000000000-10000"
    g3_end = [ln for ln in g3["input"] if ln not in ("wait_seq 2 4000", "wait_peer here 12000", "end")]
    for g, how in ((g2, ["wait 900", "wait_peer drop"]), (g3, ["wait 1500", "wait_peer kill"])):
        after(g["input"], "wait_peer here", fight + how)
    g3["relaunch"] = {"env": {"TTYD_SYNC_JOIN_ROOM": None, "TTYD_SYNC_RESUME": 1, "TTYD_LOAD_SAVE": None},
                      "input": ["wait_peer here 60000"] + g3_end}
    g2["log_must"] += [r"\[netfaults\] offline at frame", r"\[netfaults\] online again"]
    g3["log_must"] += [r"test: the system ends the app", r"\[testpass\] guest3: the program ended",
                       r"resume: back in the room"]
    s["online"]["players"][0]["log_must"] = s["online"]["players"][0].get("log_must", []) + [
        r"player \d is back"]
    s["online"]["check"]["follow"] = False  # (guest 3's log is two games': its rooms can't be lined up)
    s["desc"] = (f"Four players in chapter {chapter[0]}'s boss fight ({seg}), fought for real: in the fight the third "
                 "player's connection is down for 10 s and the fourth's game is killed and opened again (Rejoin); "
                 "the fight is won, the story goes on, and at the end all four games hold the host's world")
    return s


FAULTS = "drop:3,dup:2,reorder:3,delay:20-90,quiet:3000,disconnect_at:3500/9000"


def tour(name, n, rounds, faults=None, link="relay", frames=60000, timeout=1500, backend="headless", version="us"):
    """one adventure (the host's pick 1), round after round: a talk the guests see, a room change, a battle, the
    room change back; coins and an item each round"""
    one = ["talk 0 1800", "press_until_control a 3000", "coins {coins}", "give 148",
           "walk_to w_bero 2400", "press_until_map a hei_01 3000", "press_until_control a 6000",
           f"wait_peer room{n - 1} 20000", "wait 60",
           "battle 4", "wait_seq 4 3000", "wait_seq 2 30000", "press_until_control a 6000", "wait 60",
           "walk_to e_bero 2400", "press_until_map a nok_00 3000", "press_until_control a 6000",
           f"wait_peer room{n - 1} 20000", "wait 60"]
    end = [f"wait_peer fresh{n - 1} 60000", "where coop 900", "online last_pause", "press start", "wait 400",
           "wait_peer world", f"wait_peer here{n - 1} 60000", "wait 2400", "press b", "press_until_control b 600",
           "wait_peer !last_seen 60000", "wait 600", "end"]
    host = ["wait_seq 2 3000", "press_until_control a 3000", f"wait_peer coop{n - 1} 20000",
            f"wait_peer room{n - 1} 6000", "wait 120"] + [
                ln.replace("{coins}", str(57 + 7 * r)) for r in range(rounds) for ln in one] + end
    follow = ["wait_seq 2 6000", "wait_peer here 12000", "wait_peer paused_last 200000", "wait 120",
              "where coop 2000", "wait_peer world", "wait_peer !paused 60000", "wait 300", "end"]
    # ("wait_battle"-free: the shared battle's own end says it was played on every screen)
    ends = [{"rx": r"the shared battle ends \(back in the field\)", "min": rounds}]
    players = [{"role": "host", "env": {"TTYD_SYNC_PICK": 1}, "input": host, "log_count": ends}]
    for i in range(1, n):
        players.append({"role": "guest" if i == 1 else f"guest{i}", "env": {"TTYD_SYNC_END_PICK": "own"},
                        "input": list(follow),
                        "log_count": [{"rx": r"^\[sync\].*the shared battle begins", "min": rounds}]})
    s = {"groups": [GROUP], "versions": [version], "backend": backend,
         "env": {"TTYD_AUTO_BATTLE": 1, "TTYD_GOD": 1, "TTYD_AUTO_TEXT": 1, "TTYD_MAP": "nok_00", "TTYD_STORY": 26,
                 "TTYD_PARTY": "1,2,5", "TTYD_SYNC_BATTLE_LOG": 1, "TTYD_ONLINE_FOLLOW": 1, "TTYD_LABS": "none",
                 "TTYD_EXIT_FRAMES": frames},
         "timeout": timeout,
         "online": {"link": link, "players": players, "pace": 240,
                    "check": {"progress": False, "same_where": True, "same_world": True, "same_hits": not faults,
                              "battle_ended": True, "follow": not faults}}}
    for g in players[1:]:
        # (the talk in the town, on this guest's screen too)
        g["log_must"] = [r"scene \d+: here in nok_00 beside the other player, held while their scene plays"]
    if faults:
        s["online"]["faults"] = faults
        for g in players[1:]:
            g["log_must"].append(r"^\[netfaults\] the connection dropped at frame")
    return s


def shop_row():
    """the guest in Mario's seat buys at Rogueport's shop"""
    s = {"desc": "Playing together, the guest plays Mario and buys from the shelf of Rogueport's shop: the question "
                 "comes on the guest's screen, its Yes buys, and the coins and the item are the same in both games",
         "groups": [GROUP], "versions": ["us"], "backend": "headless",
         "env": {"TTYD_AUTO_TEXT": 1, "TTYD_MAP": "gor_01", "TTYD_STORY": "380", "TTYD_PARTY": "1", "TTYD_GSWF": "0",
                 "TTYD_RULE_TRACE": "1", "TTYD_EXIT_FRAMES": 12000, "TTYD_LABS": "none"},
         "settings": {"shop_qty": 0, "playable_luigi": 0},
         "timeout": 600,
         "online": {"link": "relay", "pace": 120, "players": [
             {"role": "host", "env": {"TTYD_SYNC_PICK": 1, "TTYD_SYNC_SEAT_YES": 1,
                                      "TTYD_STORY_KICK": "case:A_ie_02_f1_doa01",
                                      "TTYD_STORY_KICK_AFTER": 1200, "TTYD_STORY_KICK_ROUNDS": 1, "TTYD_AUTO_CHOICE": "*:p"},
              "input": ["wait_peer coop1 6000", "wait 900", "coins 500", "wait 120", "wait_peer world", "wait 3000",
                        "where coop 900", "wait_peer world", "wait 900"],
              "log_must": [r"co-op: the seats changed: 1:2 2:1", r"^\[rule\] shop_qty off: buying item \d+ at \d+ coins: one"]},
             {"role": "guest", "env": {"TTYD_SYNC_SEAT_ASK_AT": "900:1", "TTYD_AUTO_CHOICE": "*:0"},
              "input": ["wait_peer here 6000", "wait 1750", "where",
                        # (from the door's inside, -114 -124, to the shelf's first place, A_item_01, -176 -149; the
                        # camera in there looks along x: right is -z, up is -x)
                        "stick 100 0 20", "stick 0 100 60", "wait 30 # dwell (the host's Mario comes to a stand)", "where", "press a",
                        "wait 1500", "where coop 2400", "wait_peer world", "wait 1200"],
              "log_must": [r"co-op: seats now 1:2 2:1"]}],
             "check": {"progress": False, "same_world": True}}}
    return s


def moves_row():
    """player 2's X, R and L in the field: the partner's move, the next partner, that one's move, the one before again"""
    done = r"fieldact: the host's word on "
    return {
        "desc": "Playing together, player 2 uses their partner's buttons in Rogueport's plaza: X (Goombella's Tattle), "
                "R (to Koops), X (Koops's shell), L (back to Goombella, not on to Flurrie): each is shown on their own "
                "screen, done in the host's game, and both games end in the same world",
        "groups": [GROUP], "versions": ["us"], "backend": "headless",
        "env": {"TTYD_AUTO_TEXT": 1, "TTYD_MAP": "gor_01,s_bero", "TTYD_STORY": "21", "TTYD_PARTY": "1,2,3",
                "TTYD_LABS": "none", "TTYD_EXIT_FRAMES": 14000},
        "settings": {"playable_luigi": 0},
        "timeout": 600,
        "online": {"link": "relay", "pace": 120, "players": [
            {"role": "host", "env": {"TTYD_SYNC_PICK": 1},
             "input": ["wait_peer coop1 6000", "wait_peer room1 6000", "wait_peer acts:4 9000", "wait 300",
                       "where coop 900", "wait_peer world", "wait 900", "end"],
             "log_must": [r"fieldact: player 2's swap #\d+ \(2\): begun here, watched",
                          r"fieldact: player 2's swap #\d+ \(1\): begun here, watched"],
             "log_must_not": CRASH,
             "log_count": [{"rx": r"\[coop\] player 2's X \(an online guest's action\) goes to the partner's field move",
                            "min": 2},
                           {"rx": r"fieldact: player 2's swap #\d+: swapped here", "min": 2}]},
            {"role": "guest", "env": {"TTYD_SYNC_END_PICK": "own"},
             "input": ["wait_peer here 6000", "wait_peer room1 6000", "wait 300", "stick 127 0 20",
                       "wait 60 # dwell (its character comes to a stand)"] +
                      [x for act in ("x", "r", "x", "l") for x in
                       (f"wait_peer act:{act} 2400", "wait 360 # dwell (the move's text or shell over)")] +
                      ["where coop 1200", "wait_peer world", "wait 600", "end"],
             "log_must": [r"co-op: this guest walks its own character \(seat 2\)",
                          r"\[coop\] this guest's partner is 2 here at once",
                          r"\[coop\] this guest's partner is 1 here at once"],
             "log_must_not": CRASH,
             "log_count": [{"rx": done + r"ability #\d+: done \(started\)", "min": 2},
                           {"rx": done + r"swap #\d+: done \(swapped\)", "min": 2}]}],
            "check": {"progress": False, "same_where": True, "same_world": True}}}


def region_rows():
    rows = {}
    for v, langs in (("jp", None), ("eu", ("fr", "de"))):
        what = "Japanese" if v == "jp" else "European (the host in French, the guest in German)"
        r = {}
        r[f"{PRE}{v}_story"] = tour(None, 2, 1, version=v, backend="offscreen", frames=30000)
        r[f"{PRE}{v}_story"]["desc"] = f"Two {what} games play together: a talk in Petalburg, the road out, its " \
                                       "battle and back; the same story, items, coins, HP and room in both"
        r[f"{PRE}{v}_battle"] = battle_row(v)
        r[f"{PRE}{v}_battle"]["desc"] = f"Two {what} games in one shared battle: the same hits and HP in both, and " \
                                        "the same world after it"
        r[f"{PRE}{v}_rejoin"] = rejoin_row(v)
        r[f"{PRE}{v}_rejoin"]["desc"] = f"Two {what} games: the guest's is killed, opened again and back in its " \
                                        "seat, with what the host did meanwhile"
        for s in r.values():
            s["groups"] = [GROUP + "_regions"]  # (not in this round of tests: the US rows alone, Dec 23)
            s["desc"] += ". Written, not part of the 0.7.1 test round (US only)"
            if langs:
                for p, lang in zip(s["online"]["players"], langs):
                    p.setdefault("settings", {})["language"] = lang
        rows.update(r)
    return rows


def battle_row(version):
    s = tour(None, 2, 1, version=version, backend="offscreen", frames=20000)
    s["env"].update(TTYD_MAP="hei_03", TTYD_STORY=11)
    host = s["online"]["players"][0]["input"]
    i, j = host.index("talk 0 1800"), host.index("wait_peer fresh1 60000")
    s["online"]["players"][1].pop("log_must")  # (no talk here)
    host[i:j] = ["give 148", "battle 4", "wait_seq 4 3000", "wait_seq 2 30000", "press_until_control a 6000", "wait 60"]
    return s


def rejoin_row(version):
    s = battle_row(version)
    host, guest = s["online"]["players"]
    i = host["input"].index("battle 4")
    host["input"][i:i] = ["wait_peer !here 30000", "coins 40", "give 149", "wait_peer coop1 60000", "wait 300"]
    follow = guest["input"][2:]
    guest["input"] = ["wait_seq 2 6000", "wait_peer here 12000", "where coop 3000", "wait 300", "wait_peer kill"]
    guest["relaunch"] = {"env": {"TTYD_SYNC_JOIN_ROOM": None, "TTYD_SYNC_RESUME": 1},
                         "input": ["wait_peer here 60000"] + follow}
    guest["log_must"] = [r"resume: back in the room this game was in \(player 2, seat 2\)"]
    s["online"]["check"]["follow"] = False
    return s


def main():
    rows = {}
    for seg in STORY:
        for n in (2, 4):
            rows[f"{PRE}story_{seg}_{n}p"] = story_row(seg, n)
    for ch, (seg, room) in BOSS.items():
        rows[f"{PRE}boss_{ch}_4p"] = boss_row(ch, seg, room)
    for n in (3, 4):
        s = tour(None, n, 2, FAULTS)
        s["desc"] = (f"{n} players in one adventure under faults (3% loss, doubles, reordering, 20-90 ms delays, two "
                     "disconnects each): a talk, room changes and battles, twice; every battle shared by all, and the "
                     "same world in every game at the end")
        rows[f"{PRE}faults_{n}p"] = s
        s = tour(None, n, 14, "drop:2,dup:1,reorder:2,delay:60-150,disconnect_at:15000/45000/75000", frames=150000,
                 timeout=5400)
        s["groups"] = [GROUP + "_soak"]
        s["desc"] = (f"Long soak: {n} players in one adventure for about half an hour of game time under internet-like "
                     "faults with three disconnects each: a talk, room changes and a shared battle, fourteen times; "
                     "the same world in every game at the end")
        rows[f"{PRE}soak_{n}p"] = s
    s = tour(None, 4, 2)
    s["desc"] = ("4 players in one adventure on a clean link: a talk, room changes and battles, twice; the same hits "
                 "in every game and the same world at the end")
    rows[f"{PRE}tour_4p"] = s
    rows[f"{PRE}shop_guest_buys"] = shop_row()
    rows[f"{PRE}partner_buttons_2p"] = moves_row()
    rows.update(region_rows())
    for f in os.listdir(OUT):
        if f.startswith(PRE) and f.endswith(".json") and f[:-5] not in rows:
            os.unlink(os.path.join(OUT, f))
    for name, why in WAITS.items():
        rows[PRE + name]["desc"] += f" Fails until fixed: {why}."
    for name, s in rows.items():
        s = {"desc": s["desc"], **{k: v for k, v in s.items() if k not in ("desc", "name")}}
        with open(os.path.join(OUT, name + ".json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(s, f, indent=1, ensure_ascii=False)
            f.write("\n")
    print(f"{len(rows)} rows in group {GROUP}")


if __name__ == "__main__":
    main()
