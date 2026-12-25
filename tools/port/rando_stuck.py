#!/usr/bin/env python3
"""rando_stuck.py: the randomizer, stuck on purpose (docs/TESTING.md, "Stuck on purpose").

    python tools/port/rando_stuck.py areas  --exe ... --min ... --out DIR   every area of tests/port/rando_stuck/areas.json
    python tools/port/rando_stuck.py trips  ...                             the one-way trips, played on to Rogueport
    python tools/port/rando_stuck.py cases  ...                             every odd case of cases.json
    python tools/port/rando_stuck.py mix N  ... [--from SEED]               N random mixes of both; each prints its seed
    python tools/port/rando_stuck.py one NAME[/STORY[/VARIANT[/SET]]] ...   one again

The rule: from any place where a player can save there is a way on, or a way back to Rogueport. Mario starts in the
area with exactly the fewest things the logic lets him in with (--min: the rando_stuck_min tool), and walks out by the
doors (port/src/test/rando_walk.c). Variants: plain; reload (saved there, the game started again from the card);
lost (saved, a fight lost, the file loaded again from the title). Headless, no window, no network."""
import argparse
import json
import os
import random
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace("\\", "/")
TABLES = REPO + "/tests/port/rando_stuck/"
GAME_SLOT = os.environ.get("GAME_SLOT", os.path.dirname(REPO) + "/game_slot.sh")
VARIANTS = ["plain", "reload", "lost"]
CARD = "USA/Card A/01-G8ME-mariost_save_file.gci"


def table(name):
    with open(TABLES + name, encoding="utf8") as f:
        return json.load(f)


def fewest(a, asked, tries=24):
    """{asked: [{stars, party, items, names}, ...]}: every smallest set the logic was found to let Mario in with"""
    out = subprocess.run([a.min, "--tries", str(tries)] + sorted(set(asked)), capture_output=True, text=True, check=True).stdout
    sets = {}
    for line in out.splitlines():
        p = line.split("|")
        if len(p) == 5:
            sets.setdefault(p[0], []).append({"stars": int(p[1]), "party": [int(x) for x in p[2].split(",") if x],
                                             "items": [int(x) for x in p[3].split(",") if x], "names": p[4]})
        else:
            sets[p[0]] = []
    return sets


def iso(version="G8ME01"):
    for d in ("%s/orig/%s" % (REPO, version), os.path.dirname(REPO) + "/ttyd-port/orig/" + version):
        if os.path.isdir(d):
            for f in sorted(os.listdir(d)):
                if f.lower().endswith((".iso", ".gcm", ".rvz", ".ciso")):
                    return d + "/" + f
    sys.exit("no disc in orig/" + version)


PLAYED = []  # seconds each game of this run took, its wait for a slot left out


def one_game(exe, disc, log, limit, stop):
    """the game itself, started once a slot is free; how it ended goes beside its log"""
    code, start = None, time.time()
    end = start + float(limit)
    with open(log, "wb") as f:
        p = subprocess.Popen([exe, disc], stdout=f, stderr=subprocess.STDOUT,
                             creationflags=0x4000 if os.name == "nt" else 0)  # (below normal: the PC is shared)
        with open(log + ".pid", "w") as g:
            g.write(str(p.pid))  # (so that a run given up can be ended: that game and no other)
        while code is None:
            try:
                code = p.wait(5)
                break
            except subprocess.TimeoutExpired:
                if time.time() > end:
                    code = "time limit"
                elif stop:
                    with open(log, "rb") as r:
                        if re.search(stop.encode(), r.read(), re.M):
                            code = "stopped"
            if code is not None:
                p.kill()
                p.wait()
    with open(log + ".code", "w") as f:
        f.write("%s %d" % (code, time.time() - start))
    return 0


def game(a, out, env, steps, limit, fresh=True, settings=(), stop=None):
    """one headless game with an input script; returns (exit code or 'time limit', its log)"""
    if fresh:
        shutil.rmtree(out + "/user", ignore_errors=True)  # (this tool's own folder of that case)
    os.makedirs(out + "/user/" + os.path.dirname(CARD), exist_ok=True)
    if not os.path.exists(out + "/user/" + CARD):
        with open(out + "/user/" + CARD, "wb") as f:
            f.write(card_of({}, {}))  # (the headless game saves to a card that is there)
    with open(out + "/user/settings.txt", "w") as f:
        f.write("skip_intro=1\nfullscreen=0\n" + "".join(s + "\n" for s in settings))
    n = len([f for f in os.listdir(out) if re.match(r"log\d+\.txt$", f)])
    with open("%s/input%d.txt" % (out, n), "w", encoding="utf8") as f:
        f.write("\n".join(steps) + "\n")
    e = {k: v for k, v in os.environ.items() if not k.startswith("TTYD_")}
    e.update({"TTYD_FAST": "1", "TTYD_AUTO_TEXT": "1", "TTYD_AUTO_BATTLE": "1", "TTYD_AUTO_BATTLE_RUN": "1",
              "TTYD_WATCHDOG": "120", "TTYD_EXIT_FRAMES": "2000000", "TTYD_USER_DIR": out + "/user",
              "TTYD_INPUT": "%s/input%d.txt" % (out, n), "TTYD_RWALK": "1", "TTYD_RWALK_HOPS": "0" if a.strict else "1",
              "TTYD_RWALK_LEGS": a.legs})
    e.update({k: str(v) for k, v in env.items() if v is not None})
    for k in [k for k, v in env.items() if v is None]:
        e.pop(k, None)  # (a hook that is on as soon as it is named: left out)
    log = "%s/log%d.txt" % (out, n)
    how = log + ".code"
    one = [sys.executable, os.path.abspath(__file__), "--one-game", a.exe, a.disc, log, str(limit), stop or ""]
    if os.path.exists(GAME_SLOT):  # (the PC's games are shared out: the limit counts from the slot on)
        one = ["bash", GAME_SLOT] + [x.replace("\\", "/") for x in one[:-1]] + one[-1:]
    subprocess.run(one, env=e, cwd=out, stdin=subprocess.DEVNULL)
    code = "not started"
    if os.path.exists(how):
        with open(how) as f:
            code, secs = f.read().rsplit(" ", 1)
        PLAYED.append(int(secs))
        code = int(code) if code.lstrip("-").isdigit() else code
    with open(log, encoding="utf8", errors="replace") as f:
        return code, f.read()


FAHR_REACHED = 3884  # GSWF_BOM_FAHR_REACHED


def start_env(row, story, held):
    env = {"TTYD_MAP": row["room"] + ("," + row["way"] if row.get("way") else ""),
           "TTYD_STORY": story if row["chapter"] == 0 else row.get("hub", 21),
           "TTYD_PARTY": "1",
           "TTYD_OPEN_SEED": row.get("seed", "STUCK"), "TTYD_OPEN_POOLS": 31, "TTYD_GOD": 1, "TTYD_GOD_POWER": 4}
    # (the Plane Curse: the prologue's; the apworld's Progressive Boots and Hammer are the Super ones, twice the Ultra)
    items = [4] + [{6: 7, 9: 10}.get(i, i) for i in held["items"] if i != 4]
    env["TTYD_OPEN_ITEMS"] = ",".join(str(i) for i in items)
    if row["chapter"]:
        env["TTYD_OPEN_TRACKS"] = "%d:%d" % (row["chapter"], story)
    if held["stars"]:
        env["TTYD_OPEN_STARS"] = ",".join(str(s) for s in range(1, held["stars"] + 1))
    party = [p for p in dict.fromkeys([1] + held["party"]) if p not in row.get("lost", [])]
    env["TTYD_PARTY"] = ",".join(str(p) for p in party) if party else "1"
    flags = list(row.get("flags", []))
    for at, more in row.get("flags_at", {}).items():
        if story >= int(at):
            flags += more
    if row["chapter"] == 7 and story >= 352:  # (without it bom_00 plays the first visit, back to 352)
        flags.append(FAHR_REACHED)
    if flags:
        env["TTYD_GSWF"] = ",".join(str(f) for f in flags)
    return env


def play_area(a, job):
    row, story, variant, held = job["row"], job["story"], job["variant"], job["held"]
    out = "%s/%s_%s_%s_%d" % (a.out, row["name"], story, variant, job["set"])
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    env = start_env(row, story, held)
    begin = ["wait_seq 2 6000", "press_until_control a 9000"] + ["leave %d" % p for p in row.get("lost", []) if p == 1]
    room = row["room"][:6]
    walk = ["rstuck to %s %d" % (("gor_,gor_01,gor_02,gor_03" if row["out"] == "gor_" else row["out"]), a.walk), "end"]
    t = time.time()
    if variant == "plain":
        code, text = game(a, out, env, begin + ["rstuck see"] + walk, a.limit)
    else:
        if variant == "lost":  # saved, a fight lost, the file loaded again from the title and saved, as a player would
            env.pop("TTYD_GOD")
            env["TTYD_AUTO_BATTLE"] = 0
            begin1 = begin + ["save", "wait 60"] + LOSE + ["press_until_map a %s 6000" % room] + begin + ["rstuck see"]
        else:
            begin1 = begin
        code, text = game(a, out, env, begin1 + ["save", "wait 60", "end"], a.limit)
        if "[input] save: " in text and code == 0:
            env2 = {"TTYD_LOAD_SAVE": out + "/user/" + CARD, "TTYD_LOAD_SAVE_SLOT": 0, "TTYD_GOD": 1, "TTYD_GOD_POWER": 4}
            code, more = game(a, out, env2, ["wait_map %s 6000" % room] + begin + ["rstuck see"] + walk, a.limit, fresh=False)
            text += more
        else:
            text += "\n[rstuck] FAIL: not saved and loaded (%s)\n" % code
    return dict(job, code=code, secs=time.time() - t, out=out, **judge(code, text, row, story))


def judge(code, text, row, story):
    out = re.findall(r"^\[rstuck\] OUT.*$", text, re.M)
    stuck = re.findall(r"^\[(?:rstuck|rwalk)\] (?:STUCK|FAIL|other ways).*$", text, re.M)
    why = stuck[-6:]
    why += re.findall(r"^\*\*\* crash.*$|^OSPanic.*$|^\[input\] FAIL.*$|^\[story\] (?:STUCK|NO CONTROL).*$", text, re.M)[:3]
    ways = re.findall(r"^\[rwalk\] (\S+ -> \S+) by", text, re.M)
    hops = re.findall(r"^\[rwalk\] HOP in (\S+) to (.*)$", text, re.M)
    none = re.search(r"^\[input\] battle: area (\w+) has no battle.*$", text, re.M)
    if none:
        return {"ok": None, "why": ["no fight to lose: " + none.group(0)], "ways": ways, "hops": hops}
    if row.get("trip") and story < row["trip"] and not out:
        return {"ok": None, "why": ["a one-way trip not ended: its way on is its chapter's end (tool `trips`)"], "ways": ways, "hops": hops}
    fell = falls(text)
    why += fell
    ok = bool(out) and code == 0 and not fell and not re.search(r"^\*\*\* crash|^OSPanic", text, re.M)
    if not ok and not why:
        why = ["exit %s, no verdict; last: %s" % (code, " / ".join(text.strip().splitlines()[-2:])[:300])]
    return {"ok": ok, "why": [] if ok else why, "ways": ways, "hops": hops}


# --- the one-way trips: with the fewest things in hand the full run (fullrun, on foot) plays the way on ---
TRIP_ENDS = r"^\[open\] Rogueport: "


def play_trip(a, job):
    row, story, held = job["row"], job["story"], job["held"]
    out = "%s/trip_%s_%s_%d" % (a.out, row["name"], story, job["set"])
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    env = dict(start_env(row, story, held), TTYD_FULLRUN_SEGMENTS=REPO + "/tests/port/full_run;" + REPO + "/tests/port/fullrun_open",
               TTYD_EXIT_FRAMES=8000000, TEMP=out)
    t = time.time()
    code, text = game(a, out, env, ["wait_seq 2 6000", "press_until_control a 9000", "fullrun", "end"], a.trip_limit, stop=TRIP_ENDS)
    ok = code == "stopped" and not falls(text)
    last = re.findall(r"^\[(?:rwalk|fullrun|open|input)\].*$", text, re.M)[-4:]
    why = [] if ok else ["exit %s" % code] + falls(text) + re.findall(r"^\*\*\* crash.*$|^\[rwalk\] over: .*$", text, re.M)[:3] + last
    slip = re.search(r"^\[fullrun\] segment step ran out: .*$|^\[rwalk\] HOP in .*$", text, re.M)
    if not ok and slip and code != 5 and not re.search(r"^\*\*\* crash", text, re.M):
        ok, why = None, ["not judged: the full run's own hands slipped first: " + slip.group(0)]
    return dict(job, code=code, secs=time.time() - t, out=out, ok=ok, why=why,
                ways=re.findall(r"^\[rwalk\] (\S+ -> \S+) by", text, re.M), hops=re.findall(r"^\[rwalk\] HOP in (\S+) to (.*)$", text, re.M))


# --- the odd cases ---
def card_of(files, outs):
    """a card with several files: {file: 'N' | 'checkpoint:NAME' | a .gci}"""
    sys.path.insert(0, REPO + "/tools/port")
    import full_run
    slots = {}
    for n, src in files.items():
        if src.isdigit():
            src = outs[int(src)]
        elif src.startswith("checkpoint:"):
            src = REPO + "/tests/port/full_run/checkpoints/us/" + src[11:] + ".sav"
        else:
            src = REPO + "/" + src
        with open(src, "rb") as f:
            data = f.read()
        slots[int(n)] = data if len(data) == full_run.SLOT else full_run.slot_of(data, 0)
    whole = bytearray(full_run.gci_from_slot(None, "us"))
    for copy in range(2):
        for n, data in slots.items():
            at = full_run.GCI_HEADER + full_run.META + full_run.SLOT * (n + 4 * copy)
            whole[at:at + full_run.SLOT] = data
    return bytes(whole)


# a fight lost: Mario at 1 HP, the foes' HP up once his menu is there, A pressed till the title's back
LOSE = ["hp 1", "battle 1", "wait_seq 4 1200", "wait_command mario 6000", "foe_hp 90", "press_until_seq a 1 30000",
        "press_until_seq start 6 2400", "wait 600"]


def steps_of(steps):
    """the table's short words as an input script's steps"""
    out, at = [], 0
    for s in steps:
        w = s.split()
        if w[0] == "@free":
            out += ["wait_seq 2 6000", "press_until_control a 9000"]
        elif w[0] == "@every":  # where Mario is, every N frames, M times
            out += ["wait " + w[1], "where"] * int(w[2])
        elif w[0] == "@title":
            out += ["press_until_seq a 1 9000", "press_until_seq start 6 2400", "wait 600"]
            at = 0
        elif w[0] == "@file":  # file N (0-3, two rows of two) of the file select, its room
            want = int(w[1])
            if want % 2 != at % 2:
                out += ["press " + ("right" if want % 2 else "left"), "wait 30"]
            if want // 2 != at // 2:
                out += ["press " + ("down" if want // 2 else "up"), "wait 30"]
            out += ["press_until_map a %s 6000" % w[2], "wait 60", "press_until_control a 9000"]
        elif w[0] == "@die":  # a fight lost, the title, the file select again
            out += LOSE
            at = 0
        else:
            out.append(s)
    return out


def play_case(a, case):
    out, t = "%s/case_%s" % (a.out, case["name"]), time.time()
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    why, saved, texts = [], {}, []
    for n, g in enumerate(case["games"]):
        shutil.rmtree(out + "/user", ignore_errors=True)
        os.makedirs(out + "/user/" + os.path.dirname(CARD))
        if "card" in g:
            with open(out + "/user/" + CARD, "wb") as f:
                f.write(card_of(g["card"], saved))
        env = {"TTYD_AUTO_BATTLE": 0} if "@die" in g["steps"] else {}
        env.update({"TTYD_STORY": 21, "TTYD_PARTY": 1} if "TTYD_MAP" in g.get("env", {}) else {})
        env.update(g.get("env", {}))
        code, text = game(a, out, env, steps_of(g["steps"]), a.limit, fresh=False, settings=g.get("settings", []))
        texts.append(text)
        if os.path.exists(out + "/user/" + CARD):
            saved[n] = "%s/card%d.gci" % (out, n)
            shutil.copy(out + "/user/" + CARD, saved[n])
        if code != 0:
            why.append("game %d: exit %s" % (n, code))
        why += ["game %d: %s" % (n, x) for x in re.findall(
            r"^\*\*\* crash.*$|^OSPanic.*$|^\[input\] FAIL.*$|^\[rstuck\] (?:FAIL|STUCK|REFUSED).*$", text, re.M)[:4]]
        why += ["game %d: not there: %s" % (n, p) for p in g.get("must", []) if not re.search(p, text, re.M)]
        why += ["game %d: there: %s" % (n, m.group(0)) for p in g.get("must_not", []) for m in [re.search(p, text, re.M)] if m]
        if "lines" in g:  # what this game printed, file after file, is what those games printed alone
            mine = re.findall(g["lines"], text, re.M)
            its = [x for of in g["as"] for x in re.findall(g["lines"], texts[of], re.M)]
            if not its or mine != its:
                why.append("game %d: %s, not %s as in games %s" % (n, mine[:4], its[:4], g["as"]))
    return {"name": case["name"], "ok": not why, "why": why, "secs": time.time() - t, "out": out}


# --- the chapters in odd orders ---
MOVES = [2, 3, 4, 5, 7, 7, 10, 10]  # the four curses, the Super Boots and Hammer twice (the Ultra ones)


def falls(text):
    """the stories that fell back: a chapter's or Rogueport's written lower than it was"""
    return [m.group(0) for m in re.finditer(r"^\[open\] chapter \d+: story (\d+) -> (\d+).*$", text, re.M)
            if int(m.group(2)) < int(m.group(1))]


SEE = re.compile(r"^\[rstuck\] see: .*?, (story .*)$", re.M)  # (all but where Mario stands)


def play_order(a, o):
    out, t = "%s/order_%s" % (a.out, o["name"]), time.time()
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    env = {"TTYD_MAP": "gor_01,s_bero", "TTYD_STORY": o["hub"], "TTYD_PARTY": "1,2,3,4,5,6", "TTYD_OPEN_SEED": "ORDER",
           "TTYD_OPEN_POOLS": 31, "TTYD_GOD": 1, "TTYD_GOD_POWER": 4, "TTYD_OPEN_TRACKS": ",".join("%s:%d" % x for x in o["tracks"].items()),
           "TTYD_OPEN_ITEMS": ",".join(map(str, MOVES)), "TTYD_OPEN_STARS": ",".join(map(str, o["stars"]))}
    if int(o["tracks"].get("7", 0)) >= 352:  # (been to Fahr Outpost: without it bom_00 plays the first visit, back to 352)
        env["TTYD_OPEN_FLAGS"] = FAHR_REACHED
    steps = ["wait_seq 2 6000", "press_until_control a 9000", "rstuck see"]
    for r in o["route"]:
        steps += ["rstuck to %s %d" % (r, a.walk), "press_until_control a 9000"]
    lost = []
    if "reload" in a.variants.split(","):  # saved after every leg, the next one played from that save
        code, text = game(a, out, env, steps[:3] + ["save", "wait 60", "rstuck see", "end"], a.limit)
        for r in o["route"]:
            if code != 0:
                break
            env2 = {"TTYD_LOAD_SAVE": out + "/user/" + CARD, "TTYD_LOAD_SAVE_SLOT": 0, "TTYD_GOD": 1, "TTYD_GOD_POWER": 4}
            code, more = game(a, out, env2, ["wait_seq 2 6000", "press_until_control a 9000", "rstuck see", "rstuck to %s %d" % (r, a.walk),
                                             "press_until_control a 9000", "save", "wait 60", "rstuck see", "end"], a.limit, fresh=False)
            before, after = SEE.findall(text), SEE.findall(more)
            if before and after and before[-1] != after[0]:
                lost.append("saved: %s; loaded: %s" % (before[-1], after[0]))
            text += more
    else:
        code, text = game(a, out, env, steps + ["rstuck see", "end"], a.limit)
    why = lost + falls(text) + re.findall(r"^\[(?:rstuck|rwalk)\] (?:STUCK|FAIL).*$|^\*\*\* crash.*$|^OSPanic.*$|^\[input\] FAIL.*$", text, re.M)[:6]
    if code != 0:
        why.append("exit %s" % code)
    reached = len(re.findall(r"^\[rstuck\] OUT", text, re.M))
    if reached < len(o["route"]):
        why.append("%d of %d rooms reached" % (reached, len(o["route"])))
    seen = re.findall(r"^\[rstuck\] see: .*?chapters ([\d ]+)\)", text, re.M)
    if len(seen) > 1:
        first, last = (list(map(int, x.split())) for x in (seen[0], seen[-1]))
        why += ["chapter %d's story %d at the start, %d at the end" % (i + 1, x, y) for i, (x, y) in enumerate(zip(first, last)) if y < x]
    return {"name": o["name"], "ok": not why, "why": why, "secs": time.time() - t}


def random_orders(n, start):
    r, places, out = random.Random(start), table("orders.json")["places"], []
    for k in range(n):
        chapters = r.sample(sorted(places), r.randint(2, len(places)))
        tracks = {c: r.choice(places[c]["stories"]) for c in chapters}
        done = {"1": 63, "2": 119, "4": 219}
        route = []
        for _ in range(r.randint(3, 6)):
            c = r.choice(chapters)
            route += [r.choice(places[c]["rooms"]), "gor_01"]
        out.append({"name": "%s_%d" % (start, k), "hub": 21, "tracks": tracks, "route": route,
                    "stars": [int(c) for c in chapters if tracks[c] >= done.get(c, 999)]})
    return out


def run_named(a, play, rows, what):
    bad, left, t = 0, 0, time.time()

    def once(o):
        done = "%s/verdicts/%s_%s.json" % (a.out, what, o["name"])
        if a.resume and os.path.exists(done):
            with open(done, encoding="utf8") as f:
                return json.load(f)
        if a.minutes and time.time() - t > 60 * a.minutes:
            return None
        r = play(a, o)
        os.makedirs(os.path.dirname(done), exist_ok=True)
        with open(done, "w", encoding="utf8") as f:
            json.dump({k: r[k] for k in ("name", "ok", "why", "secs")}, f)
        return r

    with ThreadPoolExecutor(a.jobs) as pool:
        for r in pool.map(once, rows):
            if r is None:
                left += 1
                continue
            bad += not r["ok"]
            print("%s %s %-29s %4d s" % ("PASS" if r["ok"] else "FAIL", what, r["name"], r["secs"]))
            for w in r["why"]:
                print("      " + w[:420])
            sys.stdout.flush()
    if left:
        print("%d %ss left for the next batch" % (left, what))
        return 3
    print("%d of %d %ss passed, %d s" % (len(rows) - bad, len(rows), what, time.time() - t))
    return 1 if bad else 0


def area_jobs(a, rows, variants, all_sets):
    sets = fewest(a, sorted({r.get("ask", r["room"]) for r in rows if not r.get("held")}))
    jobs = []
    # (every area at one story first, then its others: a run cut short has seen every place)
    for r, story in sorted(((r, s) for r in rows for s in r["stories"]), key=lambda x: x[0]["stories"].index(x[1])):
        few = [r["held"]] if r.get("held") else sets.get(r.get("ask", r["room"])) or [{"stars": 0, "party": [], "items": [], "names": "(nothing asked by the logic)"}]
        for v in variants:
            for i, held in enumerate(few if all_sets else few[:1]):
                jobs.append({"row": r, "story": story, "variant": v, "set": i, "held": held})
    return jobs


def name_of(j):
    return "%s/%s/%s/%d" % (j["row"]["name"], j["story"], j["variant"], j["set"])


def run(a, jobs, play=play_area):
    bad, skipped, hopped, spots, left, t = [], 0, 0, {}, 0, time.time()

    def once(j):
        """played, or with --resume what an earlier run into the same folder found"""
        done = "%s/verdicts/%s_%s_%s_%d.json" % (a.out, j["row"]["name"], j["story"], j["variant"], j["set"])
        if a.resume and os.path.exists(done):
            with open(done, encoding="utf8") as f:
                return dict(j, **json.load(f))
        if a.minutes and time.time() - t > 60 * a.minutes:
            return None
        r = play(a, j)
        os.makedirs(os.path.dirname(done), exist_ok=True)
        with open(done, "w", encoding="utf8") as f:
            json.dump({k: r[k] for k in ("ok", "why", "ways", "hops", "secs", "code")}, f)
        return r

    with ThreadPoolExecutor(a.jobs) as pool:
        for f in as_completed([pool.submit(once, j) for j in jobs]):
            r = f.result()
            if r is None:
                left += 1
                continue
            verdict = "PASS" if r["ok"] else "SKIP" if r["ok"] is None else "FAIL"
            print("%s %-34s %4d s  with %s%s" % (verdict, name_of(r), r["secs"], r["held"]["names"] or "nothing",
                                                "" if r["ok"] is None else ", %d doors, %d hops" % (len(r["ways"]), len(r["hops"]))))
            if a.show_hops:
                for h in r["hops"]:
                    print("      hop in %s to %s" % (h[0], h[1][:200]))
            hopped += bool(r["ok"] and r["hops"])
            for h in r["hops"]:
                spots.setdefault((h[0], h[1].split(":")[0]), []).append((name_of(r), r["held"]["names"] or "nothing", h[1]))
            for w in r["why"]:
                print("      " + w[:420])
            if r["ok"] is None:
                skipped += 1
            elif not r["ok"]:
                bad.append(r)
            sys.stdout.flush()
    if left:
        print("%d rows left for the next batch" % left)
        return 3
    if spots:  # the walker's fault or a place a player can't leave either: each is to be looked at
        print("hopped over, %d places:" % len(spots))
        for (room, what), who in sorted(spots.items()):
            print("  %s %s, in %d rows; first %s with %s: %s" % (room, what, len(who), who[0][0], who[0][1], who[0][2][:200]))
    print("%d of %d passed (%d of them helped by a hop somewhere), %d not judged, %d s, %d s of it played in %d games" % (
        len(jobs) - len(bad) - skipped, len(jobs), hopped, skipped, time.time() - t, sum(PLAYED), len(PLAYED)))
    return 1 if bad else 0


def main():
    if sys.argv[1:2] == ["--one-game"]:
        return one_game(*sys.argv[2:7])
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("set", choices=["areas", "trips", "cases", "orders", "mix", "one", "arrivals"])
    ap.add_argument("what", nargs="*")
    ap.add_argument("--exe", required=True)
    ap.add_argument("--min", required=True, help="the rando_stuck_min program")
    ap.add_argument("--out", required=True)
    ap.add_argument("--from", dest="start", default="")
    ap.add_argument("--variants", default="plain")
    ap.add_argument("--all-sets", action="store_true", help="every smallest set, not the first alone")
    ap.add_argument("--strict", action="store_true",
                    help="a way the walk can't cross is not hopped (without it each hop is said, and the case counted apart)")
    ap.add_argument("--legs", default=REPO + "/tests/port/rando_legs", help="the walked legs that belong to --exe")
    ap.add_argument("--minutes", type=int, default=0, help="start no new row after so many minutes (exit code 3: some are left; again with --resume)")
    ap.add_argument("--resume", action="store_true", help="keep what an earlier run into the same --out found")
    ap.add_argument("--show-hops", action="store_true")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--limit", type=int, default=600, help="seconds a game may take")
    ap.add_argument("--trip-limit", type=int, default=2400, help="seconds a one-way trip may take")
    ap.add_argument("--walk", type=int, default=1800, help="seconds of game time the way out may take")
    a = ap.parse_args()
    a.out = os.path.abspath(a.out).replace("\\", "/")
    a.exe, a.min, a.disc = os.path.abspath(a.exe), os.path.abspath(a.min), iso()
    rows = table("areas.json")["areas"]
    if a.set == "areas":
        rows = [r for r in rows if not a.what or r["name"] in a.what]
        return run(a, area_jobs(a, rows, a.variants.split(","), a.all_sets))
    if a.set == "arrivals":  # each with nothing in hand, unless the logic is asked
        bare = {"stars": 0, "party": [], "items": [], "names": "(nothing)"}
        rows = [r if r.get("ask") else dict(r, held=dict(bare, **r.get("held", {}))) for r in table("arrivals.json")["arrivals"]]
        return run(a, area_jobs(a, [r for r in rows if not a.what or r["name"] in a.what], a.variants.split(","), a.all_sets))
    if a.set == "trips":
        rows = [dict(r, stories=[x for x in r["stories"] if x < r["trip"]]) for r in rows if r.get("trip") and (not a.what or r["name"] in a.what)]
        return run(a, area_jobs(a, rows, ["trip"], a.all_sets), play_trip)
    if a.set == "cases":
        return run_named(a, play_case, [c for c in table("cases.json")["cases"] if not a.what or c["name"] in a.what], "case")
    if a.set == "orders":
        return run_named(a, play_order, [o for o in table("orders.json")["orders"] if not a.what or o["name"] in a.what], "order")
    if a.set == "one":
        jobs = []
        for w in a.what:
            p = w.split("/") + [""] * 4
            some = area_jobs(a, [r for r in rows if r["name"] == p[0]], [p[2] or "plain"], bool(p[3]))
            jobs += [j for j in some if (not p[1] or str(j["story"]) == p[1]) and (not p[3] or j["set"] == int(p[3]))]
        return run(a, jobs)
    start = a.start or "%08X" % random.SystemRandom().getrandbits(32)
    print("mix from --from %s" % start)
    r = random.Random(start)
    n = int((a.what or ["10"])[0])
    every = area_jobs(a, rows, VARIANTS, True)
    bad = run(a, r.sample(every, min(len(every), n)))
    return run_named(a, play_order, random_orders(max(1, n // 4), start), "order") or bad


if __name__ == "__main__":
    sys.exit(main())
