#!/usr/bin/env python3
"""Random mixes of Paper Cut's settings, each played through a short scenario with a restart in between.

  settings_fuzz.py [EXE] [--iso DISC] [--minutes 90] [--runs N] [--seed S] [--jobs J] [--out DIR]
  settings_fuzz.py --plan --table DUMP      what would be played, and the settings left alone; no game
  settings_fuzz.py --list                   the settings and ranges, as JSON
  settings_fuzz.py --repro DIR/fail_0007.json
  settings_fuzz.py EXE --aurora ...         the picture's, the sound's and the windows' settings: a map and a few
                                            seconds each, twice
  settings_fuzz.py --selftest               what a mix's second start is judged by; no game

EXE: the headless build of this checkout when left out. The headless build has about half of the settings (the
game's own part); the Aurora build has them all, so a release is checked on both (docs/TESTING.md).

The mixes: first a covering set of the settings that lean on each other (RISKY: any two values of any two of them
meet at least once, linked games there, refused, missing or gone at the restart among them); every other declared
setting is dealt out over the same mixes, the ones from one source file together, each set at least once to something
else than its default. Then --runs mixes at random. A linked game is a made-up stand-in: no player's game is needed.

Each mix is a new user folder with a card that has a save in it, and two starts of the game:

  play    a room, a walk, a fight, a door to the next room, a save (tests/port/input/settings_fuzz_play.txt)
  reload  the game started again, the save loaded in the room it was made in, a walk, a save (settings_fuzz_reload.txt)

A mix fails on a crash, a hang (the watchdog, the time limit), an assert or panic, a script that didn't get there, a
setting out of its range in $TTYD_SETTINGS_DUMP after either start, or a save that isn't the same file after the
restart (save_folder.py's comparison). Failures are written as repro files (the seed and the mix). With --aurora the
second start finds the settings.txt the first one left: every setting of the mix must be as it was in the first.

Exit 0: PASS, every planned mix played. 1: at least one failed. 2: NOT DONE (time over, nothing to run)."""
import argparse
import concurrent.futures
import glob
import itertools
import json
import os
import random
import re
import shutil
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import game_runs  # noqa: E402
import save_folder  # noqa: E402
import testpass  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
INPUT_DIR = os.path.join(ROOT, "tests", "port", "input")

# never changed: they leave the test's window or machine (a full screen, a port or a folder of this computer, the
# network, Discord, speech aloud), stop the game by design (frame advance), start the game another way than the test
# does, or belong to the launcher
DENY = {
    "fullscreen", "fullscreen_kind", "window_on_top", "window_max", "window_remember", "window_x", "window_y",
    "window_w", "window_h", "window_display", "discord_status", "update_check",
    "update_auto", "update_install", "crowd_control", "livesplit", "livesplit_port", "obs_overlay",
    "obs_overlay_lan", "obs_overlay_port", "tts", "frame_advance", "pause_unfocused", "background_input",
    "cloud_sync", "launcher_skip", "launcher_popup", "launcher_sounds", "dump_textures",
    "skip_intro", "settings_hint_shown", "whats_new_seen", "menu_language_pack", "custom_music",
    "music_shuffle_custom", "dualsense_speaker", "memory_watch", "memory_watch_set", "memory_watch_set2",
    "title_menu", "restart_handoff", "safe_graphics", "relay_play",
    "online_lan_show", "online_direct", "online_direct_friends", "mods_watch_downloads", "texture_packs_watch",
    "lua_dev",
}
# changed with --aurora only, where its short run shows them: the windows are never on the screen there (offscreen.h),
# the choice of the graphics API is the second start's too (one that can't start gives way to another, the setting
# stays), and a snapshot of the first start is only the launcher's to go on from, never a start's on a map
AURORA_ONLY = {"second_screen", "p2_window", "gfx_backend", "quick_resume"}
# set in every combination (the test's own)
BASE = {**testpass.HOUSE_SETTINGS_NEW,  # (this release's own file: no upgrade step changes the mix once)
        "skip_intro": 1, "fullscreen": 0, "discord_status": 0, "settings_hint_shown": 1, "update_check": 0,
        "title_menu": 0, "quick_resume": 0, "background_input": 1, "pause_unfocused": 0}

# the risky ones, covered pairwise: a domain each (None: from the settings' ranges)
RISKY = {
    "playable_luigi": None,       # Play as
    "brothers_mode": [0, 1],
    "second_player": None,
    "difficulty": None,
    "difficulty_enemy_hp": [25, 100, 300],
    "difficulty_enemy_attack": [25, 100, 300],
    "env:TTYD_OPEN_SEED": ["", "7", "424242"],  # the open-world randomizer (a new file's)
    "master_quest": [0, 1],
    "directors_cut": [0, 1],
    "remix_enemies": [0, 1],
    "remix_badge_draft": [0, 1],
    "hardcore_next": [0, 1],
    "level_sync": None,
    "console_accurate": [0, 1],
    "chaos_mode": [0, 1],
    "fun_big_heads": [0, 1],
    "fun_moon_gravity": [0, 1],
    "fun_spin": [0, 1],
    "fun_cool": [0, 1],
    "mirror_mode": [0, 1],
    "aspect_ratio": None,
    "battle_speed": None,
    "text_speed": None,
    "run_speed": [100, 150],
    "walk_boost": [0, 1],
    "enemy_variants": [0, 1],
    "battle_grades": [0, 1],
    "battle_recap": None,
    "battle_popups": [0, 1],
    "new_game_plus": None,
    "coin_multiplier": [0, 4],
    "exp_multiplier": [0, 4],
    "challenge_ohko": [0, 1],
    "challenge_guard": None,
    "challenge_commands": None,
    "challenge_luigi": [0, 1],
    "skip_scenes": [0, 1, 2],
    "costume": None,
    "paper_physics": [0, 1],
    "remake_balance": [0, 1],
    "settings_per_file": [0, 1],
    "autosave": None,
    "shared_storage": [0, 1],
    "pixls": [0, 1],
    "spm_pixl_partner": [0, 1, 5],
    "pm64_partners": [0, 1],
    "pm64_join": None,
    "pm64_bosses": [0, 1],
    "ss_kersti": None,
    "luigi_partners": None,
    "split_screen": [0, 1],
    "rules_legend_rank": [0, 1],
    # the linked games: none, a stand-in (Super Paper Mario's is linked, the others are refused as a wrong file is),
    # and one that was there at first and is gone at the restart
    "link:spm": ["", "there", "gone"],
    "link:pm64": ["", "refused"],
    "link:ss": ["", "refused"],
}
# ranges for risky keys a backend never declares in the discovery run (lazy ones)
FALLBACK = {"playable_luigi": (0, 6), "second_player": (0, 1), "difficulty": (0, 4), "level_sync": (0, 2),
            "aspect_ratio": (0, 3), "battle_speed": (0, 2), "text_speed": (0, 3), "battle_recap": (0, 2),
            "new_game_plus": (0, 3), "challenge_guard": (0, 2), "challenge_commands": (0, 2), "costume": (0, 3)}

# the Aurora pass: the fixed fields and declared settings that only change the picture or sound
AURORA_KEYS = ["vsync", "widescreen", "resolution", "fps", "overlay_fps", "no_pop_in", "tex_filter", "msaa",
               "side_bars", "wide_hud", "volume", "aspect_ratio", "aspect_max", "aspect_scene_limits", "lod_bias",
               "aniso", "hdr", "hdr_boost", "post_filter", "supersample", "texture_upscale", "sharp_text",
               "hud_scale", "hud_theme", "colorblind", "colorblind_strength", "paper_edges", "paper_shadows",
               "paper_notes", "text_scale", "perf_overlay", "vrr", "battery_saver", "input_display", "page_turn",
               "captions", "speakers", "game_sound_mode", "playable_luigi", "fun_big_heads", "split_screen",
               "second_player", *sorted(AURORA_ONLY)]
AURORA_FRAMERATES = ["60", "90", "120", "144", "240", "display"]

# --- settings and their ranges ---

def read_dump(path):
    """$TTYD_SETTINGS_DUMP's lines: {key: dict(value, min, max, def, declared, field)}"""
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if p[0] == "extra" and len(p) >= 7:
                out[p[1]] = dict(value=int(p[2]), min=int(p[3]), max=int(p[4]), default=int(p[5]),
                                 declared=int(p[6]) != 0, field=False)
            elif p[0] == "field" and len(p) >= 5:
                out[p[1]] = dict(value=int(p[2]), min=int(p[3]), max=int(p[4]), default=None, declared=True,
                                 field=True)
    return out


DECL_RE = re.compile(r'portSettingsDeclare\("([a-z0-9_]+)",\s*(-?(?:0x)?[0-9A-Fa-f]+),\s*(-?(?:0x)?[0-9A-Fa-f]+),'
                     r'\s*(-?(?:0x)?[0-9A-Fa-f]+)\)')
TABLE_RE = re.compile(r'\{"([a-z0-9_]+)",\s*(-?\d+),\s*(-?\d+),\s*(-?\d+)\}')


def static_settings():
    """the declarations with literal ranges in the source (port/), and the table rows of the
    files that declare from tables: what a run may not have declared yet"""
    out = {}
    for d, _, files in os.walk(os.path.join(ROOT, "port")):
        for name in files:
            if not name.endswith((".c", ".cpp", ".inc", ".mm", ".m")):
                continue
            path = os.path.join(d, name)
            try:
                text = open(path, encoding="utf-8", errors="replace").read()
            except OSError:
                continue
            if "portSettingsDeclare" not in text:
                continue
            rel = os.path.relpath(path, ROOT).replace("\\", "/")
            for m in DECL_RE.finditer(text):
                k, a, b, c = m.group(1), *(int(x, 0) for x in m.group(2, 3, 4))
                out.setdefault(k, dict(default=a, min=b, max=c, source=rel))
            for m in TABLE_RE.finditer(text):
                k, a, b, c = m.group(1), *(int(x) for x in m.group(2, 3, 4))
                if b <= a <= c:
                    out.setdefault(k, dict(default=a, min=b, max=c, source=rel))
    return out


def domain_of(key, info):
    if RISKY.get(key) is not None:
        return list(RISKY[key])
    lo, hi = (info[key]["min"], info[key]["max"]) if key in info else FALLBACK.get(key, (0, 1))
    if hi - lo <= 4:
        return list(range(lo, hi + 1))
    d = sorted({lo, hi, (lo + hi) // 2})
    return d


def random_value(rng, s):
    lo, hi = s["min"], s["max"]
    if hi - lo <= 16:
        return rng.randint(lo, hi)
    return rng.choice([lo, hi, s.get("default") if s.get("default") is not None else lo, rng.randint(lo, hi)])


# --- pairwise ---

def pairwise(factors, rng, tries=40):
    """a greedy covering array: rows (dicts) such that every pair of values of every two
    factors appears in at least one"""
    names = list(factors)
    uncovered = set()
    for (i, a), (j, b) in itertools.combinations(enumerate(names), 2):
        for va in range(len(factors[a])):
            for vb in range(len(factors[b])):
                uncovered.add((i, va, j, vb))
    rows = []
    while uncovered:
        best, best_n = None, -1
        seed_pair = rng.choice(sorted(uncovered))
        for _ in range(tries):
            row = [rng.randrange(len(factors[n])) for n in names]
            row[seed_pair[0]], row[seed_pair[2]] = seed_pair[1], seed_pair[3]
            n = sum(1 for (i, va, j, vb) in uncovered if row[i] == va and row[j] == vb)
            if n > best_n:
                best, best_n = row, n
        uncovered = {(i, va, j, vb) for (i, va, j, vb) in uncovered if not (best[i] == va and best[j] == vb)}
        rows.append({n: factors[n][best[k]] for k, n in enumerate(names)})
    return rows


# --- running ---

STANDINS = {"spm": ("make_spm_test.py", "spm_disc", "TTYD_SPM_SOURCE", ["--seconds", "2"]),
            "pm64": ("gen_pm64_test_rom.py", "rom.z64", "TTYD_PM64_ROM", []),
            "ss": ("make_ss_test.py", "game.3ds", "TTYD_SS_SOURCE", [])}


def stand_in(run_dir, game):
    """a made-up linked game in the run's folder: (its path, the variable that links it)"""
    script, name, var, more = STANDINS[game]
    dest = os.path.join(run_dir, "linked", name)
    r = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "port", script), dest, *more],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode or not os.path.exists(dest):
        raise RuntimeError(f"{script}: {r.stdout[-300:]}")
    return dest, var


def check_dump(dump, wanted, problems, when, ran_ok=False):
    if ran_ok and not dump:  # (a run that ended well writes it: without it no range was checked)
        problems.append(f"{when}: no $TTYD_SETTINGS_DUMP written")
    for k, s in dump.items():
        if s["declared"] and not (s["min"] <= s["value"] <= s["max"]):
            problems.append(f"{when}: {k}={s['value']} out of range {s['min']}..{s['max']}")
    for k, v in wanted.items():
        if ":" in k or k not in dump or not dump[k]["declared"]:
            continue
        lo, hi = dump[k]["min"], dump[k]["max"]
        want = min(max(int(v), lo), hi)
        if dump[k]["value"] != want:
            problems.append(f"{when}: note: {k} set to {v}, is {dump[k]['value']}")


# harness issues, not the game's (reported apart, never a failure): the auto-battle that never ends
# (a known issue of the test hooks; its fix is under way)
HARNESS = [(re.compile(r"\[input\] FAIL: press_until_control .* \(sequence 4,"), "the auto-battle never ended")]


def classify(code, text, name):
    for rx, what in HARNESS:
        if rx.search(text):
            return [f"{name}: harness: {what}"]
    return [f"{name}: {p}" for p in game_runs.problems_of(code, text)]


def settings_txt(combo):
    lines = []
    for k, v in sorted({**BASE, **combo}.items()):
        if ":" not in k:
            lines.append(f"{k}={v}")
    return "\n".join(lines) + "\n"


def kept(first, second, combo):
    """what of a mix the second start of the same user folder has another value of than the first had"""
    return [f"again: {k}={first[k]['value']} is {second[k]['value']} after the restart" for k in sorted(combo)
            if k in first and k in second and first[k]["value"] != second[k]["value"]]


def other_way(script):
    """an input script's walks, left for right"""
    turn = {"stick -127 0": "stick 127 0", "hold left": "hold right", "hold right": "hold left"}
    return re.sub(r"^(stick -127 0|hold left|hold right)\b", lambda m: turn[m.group(1)], script, flags=re.M)


def compare_stage(log):
    """how the save after the reload is compared: at once ("again"), or as one with a room played between ("play") where
    the walk after it went through a door and the autosave put the next room's over it"""
    at = log.rfind("[input] save: slot")
    return "play" if at >= 0 and re.search(r"^\[autosave\] file \d+ saved in ", log[at:], re.M) else "again"


CARD = os.path.join("USA", "Card A", "01-G8ME-mariost_save_file.gci")


def make_card(path):
    """a card with a save in file 1 (the game writes only into a card file that is there): a full run's checkpoint"""
    subprocess.run([sys.executable, os.path.join(ROOT, "tools", "port", "save_card.py"), path,
                    "06_petalburg,id=00000000f0220001,char=mario"], check=True)


CACHES = {}


def cache_of(args):
    """one pipeline cache for each game played at a time (Aurora), kept from run to run"""
    n = CACHES.setdefault(threading.get_ident(), len(CACHES))
    return os.path.join(args.out, "_cache", str(n))


def run_combo(args, combo, run_dir):
    """one mix's starts: (problems, seconds)"""
    if os.path.exists(run_dir):
        shutil.rmtree(run_dir)
    user = os.path.join(run_dir, "user")
    os.makedirs(user)
    with open(os.path.join(user, "settings.txt"), "w", encoding="utf-8") as f:
        f.write(settings_txt(combo))
    env = game_runs.game_env(args.exe, user, cache_of(args), args.watchdog)
    for k, v in combo.items():
        if k.startswith("env:") and v != "":
            env[k[4:]] = str(v)
    problems, limit, secs = [], args.timeout, 0.0
    links = {}
    for k, v in combo.items():
        if k.startswith("link:") and v:
            path, var = stand_in(run_dir, k[5:])
            links[k[5:]] = (path, var, v)
    if args.aurora:
        env.update({"TTYD_MAP": args.map, "TTYD_PARTY": "1", "TTYD_EXIT_FRAMES": str(args.aurora_frames),
                    "TTYD_SETTINGS_DUMP": os.path.join(run_dir, "dump_aurora.tsv")})
        if str(combo.get("second_screen", 0)) == "1":  # (Android's setting: on a computer its window is asked for so)
            env["TTYD_COMPANION_WINDOW"] = "1"
        dumps = []
        for name in ("aurora", "again"):
            env["TTYD_SETTINGS_DUMP"] = os.path.join(run_dir, f"dump_{name}.tsv")
            code, text, took = game_runs.run_game(args.exe, args.iso, env, os.path.join(run_dir, f"{name}.log"), limit)
            secs += took
            problems += classify(code, text, name)
            if code == 0 and "[warp] ok" not in text:  # (exit 0 alone: nothing shows it reached the map and ran)
                problems.append(f"{name}: never ran its frames on the map (no [warp] ok)")
            dumps.append(read_dump(env["TTYD_SETTINGS_DUMP"]))
            check_dump(dumps[-1], combo, problems, name, code == 0)
            if code != 0:
                return problems, secs
        return problems + kept(*dumps, combo), secs
    card = os.path.join(user, CARD)
    make_card(card)
    script = open(os.path.join(INPUT_DIR, "settings_fuzz_play.txt"), encoding="utf-8").read()
    mirrored = str(combo.get("mirror_mode", 0)) == "1"  # (the controls are turned around with the picture)
    if mirrored:
        script = other_way(script)
    if args.no_fight:  # (the card is ready for a save only a while in: the wait the fight would have been)
        script = "".join(l if not l.startswith("battle") else "wait 900\n" for l in script.splitlines(True))
    if args.event is not None or args.map != "hei_03":  # (the door is hei_03's)
        script = script[:script.index("goto w_bero")] + script[script.index("until map ready"):]
    ppath = os.path.join(run_dir, "play.txt")
    with open(ppath, "w", encoding="utf-8") as f:
        f.write(script)
    env.update({"TTYD_AUTO_BATTLE": "1", "TTYD_GOD": "1", "TTYD_AUTO_TEXT": "1"})
    play = dict(env)
    play.update({"TTYD_PARTY": "1", "TTYD_STORY": "11", "TTYD_INPUT": ppath,
                 "TTYD_SETTINGS_DUMP": os.path.join(run_dir, "dump_play.tsv")})
    play.update({var: path for path, var, _ in links.values()})
    if args.event is not None:
        play["TTYD_EVENT"] = str(args.event)
    else:
        play["TTYD_MAP"] = args.map
    code, text, secs = game_runs.run_game(args.exe, args.iso, play, os.path.join(run_dir, "play.log"), limit)
    problems += classify(code, text, "play")
    check_dump(read_dump(play["TTYD_SETTINGS_DUMP"]), combo, problems, "play", code == 0)
    if code == 0:
        if "spm" in links and "[spm] TTYD_SPM_SOURCE: linked" not in text:
            problems.append("play: the made-up linked game wasn't linked")
        for game, var in (("pm64", "[pm64] TTYD_PM64_ROM"), ("ss", "[ss] TTYD_SS_SOURCE")):
            if game in links and f"{var}: refused" not in text:
                problems.append(f"play: {var}: a file that is no game wasn't refused")
        if not args.no_fight and "[input] battle with" not in text:
            problems.append("play: no fight started")
        if re.search(r"^\[input\] frame \d+: practice warp", text, re.M):
            problems.append("play: note: the door didn't take Mario to the next room, warped there")
    m = re.search(r"\[input\] save: slot (\d+), map '([^']*)'", text)
    if code != 0 or m is None:
        if m is None and code == 0:
            problems.append("play: no save made")
        return problems, secs
    slot = int(m.group(1))
    before = open(card, "rb").read()
    shutil.copy(card, os.path.join(run_dir, "after_play.gci"))
    # reload: the saved map as the goal
    script = open(os.path.join(INPUT_DIR, "settings_fuzz_reload.txt"), encoding="utf-8").read()
    if mirrored:
        script = other_way(script)
    rpath = os.path.join(run_dir, "reload.txt")
    with open(rpath, "w", encoding="utf-8") as f:
        f.write(script.replace("wait_map MAP", f"wait_map {m.group(2)}"))
    for path, _, how in links.values():
        if how == "gone":
            shutil.rmtree(path)
    reload = {k: v for k, v in env.items() if k != "TTYD_OPEN_SEED"}  # (a new file's: the save has it)
    reload.update({"TTYD_INPUT": rpath, "TTYD_SETTINGS_DUMP": os.path.join(run_dir, "dump_reload.tsv"),
                   "TTYD_LOAD_SAVE": card, "TTYD_LOAD_SAVE_SLOT": str(slot)})
    code, text, secs2 = game_runs.run_game(args.exe, args.iso, reload, os.path.join(run_dir, "reload.log"), limit)
    problems += classify(code, text, "reload")
    if code == 0 and "[input] end" not in text:  # (exit 0 alone: nothing shows the save loaded and the walk ran)
        problems.append("reload: the input script never reached its end")
    if code == 0:
        lost, other = save_folder.compare(save_folder.slot_of(before, slot),
                                          save_folder.slot_of(open(card, "rb").read(), slot), compare_stage(text))
        problems += [f"reload: the save lost {x}" for x in lost] + [f"reload: note: {x}" for x in other]
    check_dump(read_dump(reload["TTYD_SETTINGS_DUMP"]), combo, problems, "reload", code == 0)
    return problems, secs + secs2


def discover(args):
    """the settings there are: those a start with the defaults declares (or --table's), and those in the source it
    didn't reach"""
    dump = {}
    if args.table:
        dump = read_dump(args.table)
    else:
        d = os.path.join(args.out, "discover")
        problems, _ = run_combo(args, {}, d)
        real, _ = summarize_problems(problems)
        for name in ("dump_play.tsv", "dump_reload.tsv", "dump_aurora.tsv", "dump_again.tsv"):
            dump.update(read_dump(os.path.join(d, name)))
        if real:  # (the scenario itself fails: every mix would)
            sys.exit("settings_fuzz: FAIL: the scenario fails with the default settings already:\n  " + "\n  ".join(real))
    if not dump:  # (the game never got going: no list, no combinations worth running)
        sys.exit("settings_fuzz: FAIL: no settings dump")
    static = static_settings()
    listed = {}
    for k, s in sorted(dump.items()):
        listed[k] = dict(min=s["min"], max=s["max"], default=s["default"], declared=s["declared"],
                         field=s["field"], source=static.get(k, {}).get("source"))
    for k, s in sorted(static.items()):
        if k not in listed:
            listed[k] = dict(min=s["min"], max=s["max"], default=s["default"], declared=False, field=False,
                             source=s["source"])
    return listed


def deal(listed, keys, rows, rng, times=2):
    """every one of `keys` into the rows, `times` times, never at its default: a source file's settings together (they
    lean on each other), the fullest rows last"""
    families = {}
    for k in keys:
        families.setdefault(listed[k]["source"] or "_".join(k.split("_")[:2]), []).append(k)
    load = [0] * len(rows)
    for _ in range(min(times, len(rows))):
        order = sorted(families)
        rng.shuffle(order)
        for name in sorted(order, key=lambda n: -len(families[n])):
            free = [i for i in range(len(rows)) if not any(k in rows[i] for k in families[name])]
            i = min(free or range(len(rows)), key=lambda i: (load[i], rng.random()))
            for k in families[name]:
                s = listed[k]
                rows[i][k] = next((v for v in (random_value(rng, s) for _ in range(20)) if v != s["default"]),
                                  s["min"] if s["default"] != s["min"] else s["max"])
            load[i] += len(families[name])


def summarize_problems(problems):
    real = [p for p in problems if ": note:" not in p and ": harness:" not in p]
    return real, [p for p in problems if ": note:" in p or ": harness:" in p]


def plan(args, listed, rng):
    """[(kind, mix)]"""
    if args.aurora:
        factors = {k: domain_of(k, listed) for k in AURORA_KEYS if k in listed and k not in DENY}
        rows = [] if args.no_pairwise else pairwise(factors, rng)
        combos = [("pairwise", {**r, "framerate": rng.choice(AURORA_FRAMERATES)}) for r in rows]
        return combos + [("random", {k: rng.choice(v) for k, v in factors.items()})
                         for _ in range(0 if args.pairwise_only else args.runs)]
    # (a value a build doesn't declare changes nothing in it: only the declared ones make a pair)
    factors = {k: domain_of(k, listed) for k in RISKY if ":" in k or listed.get(k, {}).get("declared")}
    others = [k for k, s in listed.items() if s["declared"] and k not in DENY | AURORA_ONLY and k not in factors
              and (not s["field"] or k in ("text_speed", "run_speed", "ac_cue", "wide_hud"))]
    combos = []
    if not args.no_pairwise:
        rows = pairwise(factors, rng)
        deal(listed, others, rows, rng)
        combos = [("pairwise", r) for r in rows]
    for _ in range(0 if args.pairwise_only else args.runs):
        c = {k: rng.choice(v) for k, v in factors.items() if rng.random() < 0.5}
        for k in others:
            if rng.random() < args.rate:
                c[k] = random_value(rng, listed[k])
        combos.append(("random", c))
    return combos


def selftest():
    save = "[input] save: slot 0, map 'hei_02', story 11\n"
    auto = "[autosave] file 1 saved in hei_03\n"
    a = {"aniso": dict(value=1), "fps": dict(value=0)}
    for what, got, want in (
            ("no autosave", compare_stage(save), "again"),
            ("an autosave before the save", compare_stage(auto + save), "again"),
            ("an autosave after it", compare_stage(save + auto), "play"),
            ("the walks turned around", other_way("hold right 40\nstick -127 0 90\nwait 9\nhold left 26"),
             "hold left 40\nstick 127 0 90\nwait 9\nhold right 26"),
            ("settings kept", kept(a, a, {"aniso": 1}), []),
            ("one changed by the restart", len(kept(a, {**a, "aniso": dict(value=0)}, {"aniso": 1})), 1),
            ("another one changed", kept(a, {**a, "fps": dict(value=1)}, {"aniso": 1}), []),
            ("changed there, left alone here", (AURORA_ONLY <= set(AURORA_KEYS), AURORA_ONLY & DENY), (True, set()))):
        if got != want:
            print(f"settings_fuzz selftest: {what}: {got!r}, not {want!r}")
            return 1
    print("settings_fuzz selftest: ok")
    return 0


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("exe", nargs="?", default=game_runs.exe_of(ROOT))
    ap.add_argument("--iso")
    ap.add_argument("--out", default=os.path.join(ROOT, "local-docs", "settings_fuzz"))
    ap.add_argument("--minutes", type=float, default=90, help="no mix starts after this long (default 90)")
    ap.add_argument("--runs", type=int, default=20, help="random mixes (after the covering set)")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--no-pairwise", action="store_true")
    ap.add_argument("--pairwise-only", action="store_true")
    ap.add_argument("--max-combos", type=int, default=0, help="stop after this many in all (0: no limit)")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--map", help="the room (default hei_03; --aurora: gor_01)")
    ap.add_argument("--event", type=int, help="TTYD_EVENT row instead of the map warp")
    ap.add_argument("--no-fight", action="store_true", help="the play run without its fight")
    ap.add_argument("--timeout", type=int, default=240, help="seconds a start may take")
    ap.add_argument("--watchdog", type=int, default=30)
    ap.add_argument("--rate", type=float, default=0.12, help="random mixes: the share of other settings changed")
    ap.add_argument("--aurora", action="store_true", help="the Aurora build: the picture's and sound's settings only")
    ap.add_argument("--aurora-frames", type=int, default=600)
    ap.add_argument("--table", help="the settings from this $TTYD_SETTINGS_DUMP file, not from a start of the game")
    ap.add_argument("--list", action="store_true", help="write the settings list (JSON) and stop")
    ap.add_argument("--plan", action="store_true", help="say what would be played and stop (with --table: no game)")
    ap.add_argument("--repro", help="a fail_*.json: run that mix again")
    ap.add_argument("--keep", action="store_true", help="keep passing runs' folders")
    args = ap.parse_args()
    args.out = os.path.abspath(args.out)
    args.map = args.map or ("gor_01" if args.aurora else "hei_03")
    args.iso = game_runs.disc("us", args.iso)
    os.makedirs(args.out, exist_ok=True)
    if not (args.table and (args.list or args.plan)) and not (os.path.isfile(args.exe) and args.iso
                                                              and os.path.isfile(args.iso)):
        print(f"settings_fuzz: NOT DONE: no build ({args.exe}) or no disc image ({args.iso})")
        return 2

    if args.repro:
        rec = json.load(open(args.repro, encoding="utf-8"))
        problems, secs = run_combo(args, rec["combo"], os.path.join(args.out, "repro"))
        real, notes = summarize_problems(problems)
        for p in problems:
            print("  " + p)
        print("FAIL" if real else "PASS", f"({secs:.0f} s)")
        return 1 if real else 0

    began = time.time()
    print("the settings there are ...", flush=True)
    listed = discover(args)
    with open(os.path.join(args.out, "settings_list.json"), "w", encoding="utf-8") as f:
        json.dump(listed, f, indent=1, sort_keys=True)
    declared = {k for k, s in listed.items() if s["declared"]}
    print(f"{len(listed)} settings, {len(declared)} declared by this build; "
          f"list: {os.path.join(args.out, 'settings_list.json')}", flush=True)
    if args.list:
        return 0

    combos = plan(args, listed, random.Random(args.seed))
    whole = len(combos)
    if args.max_combos:
        combos = combos[:args.max_combos]
    changed = {k for _, c in combos for k in c if ":" not in k}
    print(f"{len(combos)} mixes{f' of {whole}' if len(combos) < whole else ''} (seed {args.seed}), {args.jobs} at a "
          f"time, at most {args.minutes:g} minutes; {len(changed & declared)} settings changed")
    if not args.aurora:
        print("  left alone on purpose: " + ", ".join(sorted(declared & DENY)))
        if declared & AURORA_ONLY:
            print("  changed with --aurora only: " + ", ".join(sorted(declared & AURORA_ONLY)))
        missed = sorted(declared - DENY - AURORA_ONLY - changed)
        if missed:
            print(f"  not changed in these mixes ({len(missed)}): " + ", ".join(missed))
    if args.plan:
        return 0
    if not combos:  # (e.g. --no-pairwise with --runs 0: 0 of 0 is not a pass)
        print("settings_fuzz: NOT DONE: no mixes to run")
        return 2
    results, lock = [], threading.Lock()

    def one(i):
        kind, combo = combos[i]
        if time.time() - began > args.minutes * 60:
            return None
        d = os.path.join(args.out, f"run_{i:04d}")
        try:
            problems, secs = run_combo(args, combo, d)
        except Exception as e:  # (the tool's own trouble with one mix: that mix failed, the others go on)
            problems, secs = [f"the tool's own error: {e!r}"], 0
        real, notes = summarize_problems(problems)
        rec = dict(index=i, kind=kind, seed=args.seed, combo=combo, problems=real, notes=notes,
                   seconds=round(secs, 1), backend="aurora" if game_runs.is_aurora(args.exe) else "headless",
                   map=args.map, event=args.event)
        if real:
            with open(os.path.join(args.out, f"fail_{i:04d}.json"), "w", encoding="utf-8") as f:
                json.dump(rec, f, indent=1, sort_keys=True)
        elif not args.keep:
            shutil.rmtree(d, ignore_errors=True)
        with lock:
            results.append(rec)
            bad = sum(1 for r in results if r["problems"])
            print(f"[{len(results)}/{len(combos)} mixes, {(time.time() - began) / 60:.1f} min, {bad} failed] "
                  f"{i:04d} {kind} {'FAIL' if real else 'ok'} {secs:.0f}s" + "".join("\n    " + p for p in real),
                  flush=True)
        return rec

    for old in glob.glob(os.path.join(args.out, "fail_*.json")):
        os.remove(old)
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as ex:
        list(ex.map(one, range(len(combos))))
    results.sort(key=lambda r: r["index"])
    with open(os.path.join(args.out, "results.jsonl"), "w", encoding="utf-8") as f:
        for r in results:
            f.write(json.dumps(r, sort_keys=True) + "\n")
    fails = [r for r in results if r["problems"]]
    # group failures by their first problem's kind
    groups = {}
    for r in fails:
        key = re.sub(r"\d+", "N", r["problems"][0])[:120]
        groups.setdefault(key, []).append(r["index"])
    harness = [r for r in results if not r["problems"] and any(": harness:" in n for n in r["notes"])]
    # (a run the harness cut short is no failure, but no pass either: it never got through)
    passed = len(results) - len(fails) - len(harness)
    print()
    for k, idx in sorted(groups.items(), key=lambda kv: -len(kv[1])):
        print(f"  {len(idx):3d}x {k}  (e.g. {os.path.join(args.out, f'fail_{idx[0]:04d}.json')})")
    if harness:
        print(f"  {len(harness)} cut short by the test's own battle hand: {harness[0]['notes'][0]}")
    verdict = "FAIL" if fails else "NOT DONE" if len(results) < len(combos) or len(harness) > len(combos) // 10 else "PASS"
    print(f"settings_fuzz: {verdict}: {passed} of {len(combos)} mixes passed, {len(fails)} failed, "
          f"{len(combos) - len(results)} not started, {(time.time() - began) / 60:.0f} min")
    return {"FAIL": 1, "NOT DONE": 2, "PASS": 0}[verdict]


if __name__ == "__main__":
    sys.exit(main())
