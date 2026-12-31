#!/usr/bin/env python3
"""Writes the Attack FX badges' sound rows (tests/port/testpass/attackfx_*.json): Mario fights in Petal Meadows with
the badges worn, and tools/port/audio_oracle.py says from the recorded mix alone which badge's sound each hit made
(its "attack_fx" check, against the Paper Mario sounds the run itself renders from the tester's ROM).

  python tools/port/gen_attackfx_rows.py          write them
  python tools/port/gen_attackfx_rows.py --check  exit 1 when one on disk differs
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "tests", "port", "testpass")

# (letter: item, its Paper Mario sound: port/src/common/pm64_badges_pc.c)
PM = {"a": (0x1A0, "BADGE_FX_CHIME"), "b": (0x1A1, "BADGE_FX_WHISTLE"), "c": (0x1A2, "BADGE_FX_BUMP"),
      "d": (0x1A3, "BADGE_FX_BELL"), "e": (0x1A4, "BADGE_FX_YOSHI")}
SOUNDS = [s for _, s in PM.values()]


def row(desc, badges, oracle, settings=None, rom=True, must=(), must_not=(), env=None, frames=11000, battle=12):
    e = {
        "TTYD_AUDIO_WAV": "{out}/audio.wav",
        "TTYD_AUDIO_RATE": 48000,
        "TTYD_MUSIC_LOG": 1,
        "TTYD_SFX_LOG": 1,
        "TTYD_PM64_SFX_LOG": 1,
        "TTYD_MAP": "hei_01",
        "TTYD_STORY": "405",  # (battle 12: a Bald Cleft and a Spiky Goomba, so Mario both jumps and hammers)
        "TTYD_PARTY": "1",
        "TTYD_AUTO_TEXT": "1",
        "TTYD_AUTO_BATTLE": "1",
        "TTYD_AUTO_BATTLE_TURNS": "400",
        "TTYD_GOD": "1",
        "TTYD_FOE_HP": "99",
        "TTYD_BADGES": badges,
        "TTYD_EXIT_FRAMES": frames + 2000,
    }
    if rom:
        e["TTYD_PM64_ROM"] = "{pm64rom}"
        e["TTYD_PM64_SFX_DUMP"] = "{out}|" + ",".join(SOUNDS)
    e.update(env or {})
    s = {"music_volume": 0, "ambience_volume": 0}
    s.update(settings or {})
    return {
        "desc": desc,
        "groups": ["audio", "audio_oracle", "pm64sfx", "pm64_attackfx"],
        "versions": ["us"],
        "backend": "headless",
        "new": True,
        "env": e,
        "settings": s,
        "input": ["wait_seq 2 3000", "wait 120", f"battle {battle}", "wait_seq 4 1500", f"wait {frames - 3000}", "end"],
        "log_must": ["^\\[input\\] end$"] + list(must),
        "log_must_not": ["STUCK", "OSPanic", "\\[input\\] FAIL"] + list(must_not),
        "timeout": 900,
        "audio_oracle": {"music": False, "attack_fx": oracle},
    }


ALL_PM = ",".join("0x%X" % PM[k][0] for k in "abcde")
ALL_TTYD = "0x13B,0x13C,0x13D,0x13E,0x13F"


def rows():
    out = {}
    each = {n: 1 for n in SOUNDS}
    remake = {"TTYD_REMAKE_MUSIC_DIR": "{remakedir}", "TTYD_REMAKE_ROOMS_DEV": 1, "TTYD_REMAKE_SFX": "1"}
    ear = "heard in the mix, jumps and hammers"
    for k, (item, sound) in PM.items():
        out[f"attackfx_{k}_heard"] = row(
            f"PM64 Attack FX {k.upper()} alone, its ROM linked and no PM64 setting touched (PM64 badges at its default, "
            f"Off): every hit is {sound}, {ear}", "0x%X" % item,
            {"min_hits": 12, "heard": {sound: 12}, "only": True, "moves": True})
        if k != "b":  # (against B's: TTYD's own sound, silent under it, not heard)
            o = out[f"attackfx_{k}_heard"]["audio_oracle"]
            o["attack_fx"]["pair"] = o["sfx_baseline"] = "attackfx_b_heard"
    out["attackfx_five_heard"] = row(
        f"PM64 Attack FX A to E worn together, no PM64 setting touched: each of the five {ear}, none TTYD's", ALL_PM,
        {"min_hits": 12, "heard": each, "ttyd": [0, 0], "moves": True})
    ten = {"min_hits": 12, "heard": each, "ttyd": [0.25, 0.75], "moves": True, "second_pm64": 2}
    both = ALL_TTYD + "," + ALL_PM
    out["attackfx_ten_heard"] = row(
        "All ten Attack FX badges worn, PM64 badges On: each of Paper Mario's five heard, about half the hits "
        "theirs", both, ten, {"pm64_badges": 1})
    out["attackfx_ten_jumps"] = row(
        "All ten Attack FX badges worn, PM64 badges On, Mario only jumping: a jump's second hit is Paper Mario's at times too "
        "(it was always TTYD's, the first always Paper Mario's)", both,
        {"min_hits": 12, "ttyd": [0.25, 0.75], "second_pm64": 2}, {"pm64_badges": 1}, battle=15, frames=14000)
    out["attackfx_ten_settings_off"] = row(
        "All ten Attack FX badges worn with PM64 badges and PM64 sounds Off, the ROM linked (a player's playtest 2 report: "
        "only TTYD's were ever heard): as attackfx_ten_heard", both, ten,
        {"pm64_badges": 0, "pm64_sfx": 0, "pm64_sfx_general": 0, "pm64_sfx_jump": 0, "pm64_sfx_hammer": 0})
    out["attackfx_ten_remake"] = row(
        "All ten Attack FX badges worn with the remake's sounds on: Paper Mario's five still heard, not the remake's over "
        "them", both, ten, {"remake_music": 1}, env=remake, must=["^\\[remake sfx\\] SFX_MARIO_HAMMER_PIKKYO_"])
    out["attackfx_ten_console"] = row(
        "All ten Attack FX badges worn in Console-accurate mode: TTYD's own sounds only", both,
        {"min_hits": 12, "ttyd": [1, 1]}, {"console_accurate": 1})
    texts = {"R": "chirp like a cricket", "Y": "ring like a bell that rises in pitch", "B": "squeak like a mouse",
             "G": "giggle like a princess", "P": "growl like the Koopa King"}
    page = ["press_until_menu start 600", "wait 50", "press_until_tab right badges 600", "wait 30", "press a", "wait 40",
            "press a", "wait 40"]

    def look(name):  # the Badges page's list, each of the five under the cursor (P, Y, G, B, R: the game's order)
        steps = list(page)
        for c in "PYGBR":
            steps += [f"shot {name}_{c}", "press down", "wait 30"]
        return steps + ["press_until_control b 900", "wait 30"]

    def desc(what, inp, settings, must, must_not=(), shots=()):
        return {
            "desc": what,
            "groups": ["pm64_attackfx", "attackfx_text"],
            "versions": ["us"],
            "backend": "offscreen",
            "new": True,
            "env": {"TTYD_MAP": "gor_01", "TTYD_STORY": "405", "TTYD_PARTY": "1", "TTYD_BADGES": ALL_TTYD,
                    "TTYD_EXIT_FRAMES": 20000},
            "settings": dict({"background_input": 1}, **settings),
            "input": ["wait_seq 2 3000", "press_until_control b 3000", "wait 30"] + inp + ["end"],
            "expect_shots": list(shots),
            "log_must": ["^\\[input\\] end$"] + list(must),
            "log_must_not": ["OSPanic", "\\[input\\] FAIL", "\\[flows\\] FAIL"] + list(must_not),
            "timeout": 900,
        }
    out["attackfx_text_badges"] = desc(
        "TTYD's own Attack FX R, B, G, Y and P each say which sound they make on the Badges page", look("menu"), {},
        [f"^\\[attackfx\\] text menu_pikkyoro_{c}: Mario's attacks {t}\\.$" for c, t in texts.items()],
        shots=[f"menu_{c}" for c in "PYGBR"])
    out["attackfx_text_shop"] = desc(
        "The shops' and pick-ups' text for TTYD's own Attack FX badges (msg_pikkyoro_*) says the sound too; R a frog's "
        "with Hooktail fears frogs",
        [x for c in "PYGBR" for x in (f"msg msg_pikkyoro_{c}", "wait 90", f"shot shop_{c}", "press_until_control a 900",
                                      "wait 20")]
        + ["setting pg_jp_hooktail_frogs 1", "wait 10", "msg msg_pikkyoro_R", "wait 90", "shot shop_frog",
           "press_until_control a 900"], {},
        [f"^\\[attackfx\\] text msg_pikkyoro_{c}: Mario's attacks {t}\\.$" for c, t in texts.items()]
        + ["^\\[attackfx\\] text msg_pikkyoro_R: Mario's attacks croak like a frog\\.$"],
        shots=[f"shop_{c}" for c in "PYGBR"] + ["shop_frog"])
    langs = {"de": 2, "fr": 3, "es": 4, "it": 5, "ja": 6, "ptbr": 7, "ru": 8, "pl": 9, "nl": 10, "zh": 11, "ko": 12}
    out["attackfx_text_langs"] = desc(
        "TTYD's own Attack FX badges on the Badges page in every menu language, each text inside the help box",
        [x for n, v in langs.items() for x in [f"setting menu_language {v}", "wait 10"] + look(n)], {},
        ["^\\[attackfx\\] text menu_pikkyoro_P: "], shots=[f"{n}_{c}" for n in langs for c in "PYGBR"])
    out["attackfx_text_console"] = desc(
        "Console-accurate mode keeps the game's own text for its Attack FX badges", look("console"),
        {"console_accurate": 1}, [], ["^\\[attackfx\\] text "], [f"console_{c}" for c in "PYGBR"])
    out["attackfx_text_unread"] = desc(
        "A linked ROM whose sounds can't be read (its sound part taken out of the cache): the log says why, and Attack FX A, which "
        "plays TTYD's sound then, says to link the ROM again",
        ["press a", "wait 60"] + page + ["shot unread_A", "press_until_control b 900", "wait 30"], {"pm64_sfx_jump": 1},
        ["^\\[pm64\\] sounds \\(US\\): the cache's sound part couldn't be read$"], shots=["unread_A"])
    out["attackfx_text_unread"]["env"].update(TTYD_BADGES="0x1A0", TTYD_PM64_ROM="{pm64rom}", TTYD_PM64_CACHE_STRIP="SBN keep")
    return out


def main():
    check = "--check" in sys.argv[1:]
    bad = 0
    for name, r in rows().items():
        p = os.path.join(OUT, name + ".json")
        text = json.dumps(r, indent=1, ensure_ascii=False) + "\n"
        old = open(p, encoding="utf-8").read() if os.path.isfile(p) else None
        if check:
            if old != text:
                print(f"{name}.json: not as gen_attackfx_rows.py writes it")
                bad = 1
        elif old != text:
            with open(p, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
            print("wrote", name)
    return bad


if __name__ == "__main__":
    sys.exit(main())
