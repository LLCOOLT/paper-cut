#!/usr/bin/env python3
"""Play as from Super Paper Mario's sprites (docs/PLAY_AS.md, "With Super Paper Mario linked"): with the
player's own Super Paper Mario linked, Luigi, Peach and Bowser are drawn from that game's models of them
(p_luigi, p_peach, p_kuppa), each of Mario's animations played as the SPM animation of the same moment: its
hurt, its thinking, its sitting, its hammer, its stylish poses. Where SPM has nothing for one, the pick's
TTYD animation (today's) plays, as before.

The map below is ours (names and numbers only): for each of Mario's animations, the SPM animation (its code,
the character's prefix added: Luigi's are "luigi_S_1"), the part of it, turns, and per-character exceptions.
`recipes` writes it as recipes (tools/port/anim_recipe.py): the game makes the animations at link time
from the player's disc (port/src/common/spm_playas_pc.c), named as Mario's (battle ones "<name>@b", as the
packs'), with Mario's length and loop, so they take his clock. Nothing of the disc is written here.

  spm_playas.py recipes --disc SPM_DIR [--check]
      writes port/assets/luigi/art/recipes/spm_<char>.anim and port/src/common/spm_playas_<char>.inc
      (only the entries whose source the disc's model has); --check: fails if they differ
  spm_playas.py sheet --disc SPM_DIR --char luigi OUT.png [--anims M_D_1,...] [--frames 6]
      the made model's animations drawn (char_sheet.py), Mario's names
  spm_playas.py map [--disc SPM_DIR] [--md FILE]
      every one of Mario's animations and each pick's SPM counterpart (or "today's")

SPM_DIR: a Dolphin-extracted Super Paper Mario (the folder holding a/, or its DATA/files).
"""
import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import anim_parity_set  # noqa: E402

# Mario's animations that are the same in battle as in the field (luigi_pc.c kSameInBattle)
SAME_IN_BATTLE = {"M_S_3", "M_W_1", "M_R_1", "M_J_1B", "M_J_1C", "M_H_6", "M_H_6A", "M_H_6B", "M_B_1", "M_B_2",
                  "M_D_1", "M_D_2", "M_I_1", "M_I_2", "M_X_1", "M_U_2", "M_C_2", "M_B_3", "M_V_2", "M_N_7"}

# Peach's hammer is her parasol and Bowser's his fire breath (docs/PLAY_AS.md): SPM's hammer swings are Luigi's only
NO_HAMMER = {"H_1B": None, "H_1C": None, "H_1D": None}

# The characters: SPM's model, its animations' prefix, its codes where they differ from Luigi's (None: it has none
# of that moment: today's plays)
CHARS = {
    "luigi": {"model": "p_luigi", "prefix": "luigi_", "symbol": "kSpmLuigiRecipe", "codes": {}},
    "peach": {"model": "p_peach", "prefix": "", "symbol": "kSpmPeachRecipe",
              "codes": {"D_1": "D_1B", "AC_2": "AC_3", "AC_4": "AC_7", "U_6A": None, "U_6B": None,
                        "SI_1": None, "SI_2": None, "N_7": None, "S_4": "S_1B", **NO_HAMMER,
                        "J_2A": None, "J_2B": None}},  # (her J_2: SPM's parasol float, not a spring)
    "bowser": {"model": "p_kuppa", "prefix": "", "symbol": "kSpmBowserRecipe",
               # his Fire Breath's poses (fire_breath_pc.c names them by c_koopa's): SPM's own fire breath, at
               # c_koopa's lengths (the breath's clock sets their frames)
               "own": {"KPA_A_1A": ("A_1_a", 6.0, False), "KPA_A_1B": ("A_1_b", 8.0, False),
                       "KPA_A_1C": ("A_1_c", 12.0, True), "KPA_A_1D": ("A_1_d", 6.0, False),
                       "KPA_J_1A": ("J_1A", 2.0, False), "KPA_J_1B": ("J_1B", 8.0, True),
                       "KPA_S_1": ("S_1", 360.0, True)},
               "codes": {"AC_2": "AC_3", "AC_4": "AC_7", "U_6A": None, "U_6B": None, "SI_1": None, "SI_2": None,
                         "N_7": None, "S_4": "S_1B", **NO_HAMMER}},
}

# Mario's animation -> (SPM code, part [a, b] or None (its whole loop range), turns or None, note).
# Back-facing names (M_W_1R) take the code's R (luigi_W_1R) where the model has it.
H = None
MAP = {
    # --- standing, walking, running, jumping
    "M_Z_1": ("Z_1", H, H, "idle"),
    "M_Z_9": ("Z_1", H, H, "a look round: his still idle"),
    "M_S_1": ("S_1", H, H, "stand"),
    "M_S_1@b": ("S_1", H, H, "stand (battle)"),
    "M_Z_1@b": ("Z_1", H, H, "idle (battle)"),
    "M_P_1@b": ("KJ_1B", H, H, "crouch before a jump (battle)"),
    "M_P_2@b": ("KJ_1A", H, H, "crouched (battle)"),
    "M_S_3": ("S_3", H, H, "low HP: bent over, panting"),
    "M_W_1": ("W_1", H, H, "walk"),
    "M_W_4A": ("W_1", H, H, "a scene's walk"),
    "M_R_1": ("R_1", H, H, "run"),
    "M_J_1A": ("J_1B", H, H, "jump: up"),
    "M_J_1B": ("J_1B", H, H, "jump: up"),
    "M_J_1C": ("J_1C", H, H, "jump: falling"),
    "M_J_5A": ("J_2A", H, H, "spring: launched"),
    "M_J_5B": ("J_2B", H, H, "spring: up, arms high"),
    "M_P_1": ("KJ_1B", H, H, "crouch before a jump"),
    "M_P_2": ("KJ_1A", H, H, "crouched"),
    # --- the hammer (SPM's own swing, with the hammer of the player's rank: spm_playas_pc.c). Its frames: H_1B the
    # wind-up (hammer in front, raised over and pulled back behind, leaning back: 24), H_1C the strike (from behind,
    # over the head, slammed down in front: 0..8, down at 5), H_1D raised and held overhead. As Mario's: his battle
    # wind-up raises it and pulls it back behind (24), holds it there through the command, then strikes (10)
    "M_H_1": ("H_1C", [0, 8], H, "field swing: from behind, over, slammed down in front"),
    "M_H_4": ("H_1C", [0, 8], H, "(Super)"),
    "M_H_7": ("H_1C", [0, 8], H, "(Ultra)"),
    "M_H_2": ("H_1C", [7, 8], H, "hammer meets a wall: held on the strike"),
    "M_H_5": ("H_1C", [7, 8], H, "(Super)"),
    "M_H_8": ("H_1C", [7, 8], H, "(Ultra)"),
    "M_H_3": ("H_1B", [24, 24], H, "spin hammer charge: pulled back behind"),
    "M_H_6": ("H_1B", [24, 24], H, "(Super)"),
    "M_H_9": ("H_1B", [24, 24], H, "(Ultra)"),
    "M_H_3A": ("H_1C", [5, 5], H, "spin hammer: hammer out in front"),
    "M_H_6A": ("H_1C", [5, 5], H, "(Super)"),
    "M_H_9A": ("H_1C", [5, 5], H, "(Ultra)"),
    "M_H_3B": ("H_1B", [17, 17], H, "spin hammer: hammer round behind"),
    "M_H_6B": ("H_1B", [17, 17], H, "(Super)"),
    "M_H_9B": ("H_1B", [17, 17], H, "(Ultra)"),
    "M_H_1A@b": ("H_1B", [0, 24], H, "battle hammer: the wind-up, raised and pulled back behind"),
    "M_H_5A@b": ("H_1B", [0, 24], H, "(Super)"),
    "M_H_9A@b": ("H_1B", [0, 24], H, "(Ultra)"),
    "M_H_17A@b": ("H_1B", [12, 24], H, "battle hammer moves: the quick wind-up"),
    "M_H_18A@b": ("H_1B", [12, 24], H, ""),
    "M_H_19A@b": ("H_1B", [12, 24], H, ""),
    "M_H_1B@b": ("H_1B", [24, 24], H, "battle hammer: held back behind, the command"),
    "M_H_5B@b": ("H_1B", [24, 24], H, ""),
    "M_H_9B@b": ("H_1B", [24, 24], H, ""),
    "M_H_17B@b": ("H_1B", [24, 24], H, ""),
    "M_H_18B@b": ("H_1B", [24, 24], H, ""),
    "M_H_19B@b": ("H_1B", [24, 24], H, ""),
    "M_H_1C@b": ("H_1C", [0, 8], H, "battle hammer: the strike"),
    "M_H_5C@b": ("H_1C", [0, 8], H, ""),
    "M_H_9C@b": ("H_1C", [0, 8], H, ""),
    "M_H_17C@b": ("H_1C", [0, 8], H, ""),
    "M_H_18C@b": ("H_1C", [0, 8], H, ""),
    "M_H_19C@b": ("H_1C", [0, 8], H, ""),
    "M_H_3@b": ("H_1C", [0, 8], H, "a hammer move's swing"),
    "M_H_7@b": ("H_1C", [0, 8], H, ""),
    "M_H_13@b": ("H_1C", [0, 8], H, "the overhead slam"),
    "M_H_14@b": ("H_1C", [0, 8], H, ""),
    "M_H_15@b": ("H_1C", [0, 8], H, ""),
    "M_H_4@b": ("H_1D", [4, 4], H, "hammer held up"),
    "M_H_8@b": ("H_1D", [4, 4], H, ""),
    # --- pushing, lifting, carrying
    "M_O_1": ("O_2B", H, H, "pushing sideways"),
    "M_O_2": ("O_3B", H, H, "pushing"),
    "M_U_2": ("U_6A", H, H, "lifting overhead"),
    "M_W_7": ("U_6B", H, H, "walking, carrying overhead"),
    "M_W_5": ("U_6B", H, H, "a scene's carry"),
    # --- hurt, down, up
    "M_D_1": ("D_2", H, H, "hurt, knocked back"),
    "M_D_2": ("D_4", H, H, "knocked flat"),
    "M_D_8": ("D_6", H, H, "collapsing"),
    "M_Z_11@b": ("D_7", H, H, "out of HP: lying"),
    "M_D_7": ("D_7", H, H, "lying, fallen"),
    "M_D_7@b": ("D_7", H, H, "lying, fallen"),
    "M_U_3": ("U_1", H, H, "getting up"),
    "M_U_3@b": ("U_1", H, H, "getting up"),
    "M_D_7B": ("U_1", H, H, "getting up"),
    "M_D_6": ("E_3", H, H, "hurt and worried, flailing"),
    "M_D_6@b": ("E_3", H, H, "hurt and worried, flailing"),
    "M_I_O": ("E_3", H, H, "flailing"),
    "M_I_O@b": ("E_3", H, H, "zero gravity: flailing"),
    # --- thinking, talking, items, the story's poses
    "M_X_1": ("P_1", H, H, "thinking (and dizzy, confused in battle)"),
    "M_I_2": ("T_1", H, H, "talking"),
    "M_I_3": ("T_1", H, H, "talking"),
    "M_N_B": ("T_2", H, H, "speaking up"),
    "M_N_C": ("T_2", H, H, "speaking up"),
    "M_N_C@b": ("T_2", H, H, "speaking up"),
    "M_I_1": ("I_1", H, H, "holding up an item"),
    "M_I_U": ("I_1", [4, 4], H, "item held up"),
    "M_S_5": ("SI_1", H, H, "sitting"),
    "M_N_11": ("SI_2", H, H, "sitting, nodding"),
    "M_N_1": ("N_1", H, H, "looking up"),
    "M_F_1": ("N_8", H, H, "hopping for joy"),
    "M_V_2": ("N_7", H, H, "the victory fist"),
    "M_V_1@b": ("N_2", H, H, "battle won: a bow, then the fist"),
    "M_C_2": ("N_8", H, 4, "a fist to the crowd: cheering"),
    "M_N_8@b": ("N_8", H, H, "the appeal: cheering"),
    "M_Z_10@b": ("Z_1", H, H, "stopped, frozen: still"),
    # --- stylish (battle): SPM's stylish poses, each held
    "M_A_3A@b": ("AC_2", H, H, "stylish: a kick out"),
    "M_A_3B@b": ("AC_6", H, H, "stylish: arms up"),
    "M_A_4@b": ("AC_5", H, H, "stylish: a spin"),
    "M_A_5@b": ("AC_5", H, H, "stylish: a fast spin"),
    "M_A_6@b": ("AC_4", H, H, "stylish: the pose"),
    # --- the command menu: SPM's ready stance
    "M_C_3@b": ("S_4", H, H, "waiting at the command menu: bobbing, ready"),
}

# Our own moments for a status Mario plays no animation of his own for (spm_playas_pc.c picks them): burned
EXTRA = {
    "SPM_BURN": ("D_5", H, H, "burned: hopping, smoking", True, 40.0),
}


def mario_set():
    """Mario's animations: (name as a pick's is named, its length, its loop), the battle-only ones "@b" """
    out = {}
    for f in ("a_mario", "a_mario_r", "e_mario"):
        for name, loop, length in anim_parity_set.FILES[f]:
            out.setdefault(name, (length, loop))
    for name, loop, length in anim_parity_set.FILES["b_mario"]:
        if name in SAME_IN_BATTLE:
            out.setdefault(name, (length, loop))
        else:
            out["%s@b" % name] = (length, loop)
    return out


def spm_anims(disc, model):
    import ttyd_anim as T
    path = model_path(disc, model)
    return {a.name: a for a in T.PoseFile.parse(open(path, "rb").read()).anims}


def model_path(disc, model):
    for d in (os.path.join(disc, "a"), os.path.join(disc, "files", "a"), os.path.join(disc, "DATA", "files", "a")):
        if os.path.exists(os.path.join(d, model)):
            return os.path.join(d, model)
    sys.exit("no a/%s in %s" % (model, disc))


def code_for(char, code):
    c = CHARS[char]["codes"]
    return c[code] if code in c else code


def recipe(char, have):
    """the recipe for char (only entries whose source `have` has), and the map's rows"""
    ch = CHARS[char]
    mario = mario_set()
    anims, rows = {}, []

    def add(name, code, rng, turns, end, loop):
        src = ch["prefix"] + code
        if src not in have:
            return None
        spec = {"from": src, "end": float(end), "loop": bool(loop)}
        if rng is not None:
            spec["range"] = [float(rng[0]), float(rng[1])]
        if turns is not None:
            spec["turns"] = turns
        anims[name] = spec
        return src

    for name, (code, rng, turns, note) in MAP.items():
        base = name.split("@")[0]
        if name not in mario:
            raise SystemExit("%s: not one of Mario's (as a pick's is named)" % name)
        end, loop = mario[name]
        code2 = code_for(char, code)
        src = add(name, code2, rng, turns, end, loop) if code2 else None
        rows.append((name, src, note))
        # its back-facing one (M_W_1 -> M_W_1R from luigi_W_1R), where Mario has one
        back = base + "R"
        if "@" not in name and back in mario and code2:
            bend, bloop = mario[back]
            bsrc = add(back, code2 + "R", rng, turns, bend, bloop)
            rows.append((back, bsrc, note + " (from behind)"))
    for name, (code, end, loop) in ch.get("own", {}).items():
        rows.append((name, add(name, code, None, None, end, loop), "his own pose (Fire Breath)"))
    for name, (code, rng, turns, note, loop, end) in EXTRA.items():
        code2 = code_for(char, code)
        src = add(name, code2, rng, turns, end, loop) if code2 else None
        rows.append((name, src, note))
    return {"_help": "Play as %s from the player's own Super Paper Mario (%s): made at link time by "
                     "port/src/common/spm_playas_pc.c. Written by tools/port/spm_playas.py from its map: don't edit."
                     % (char.capitalize(), ch["model"]),
            "model": ch["model"], "anims": anims}, rows


def cmd_recipes(a):
    import anim_recipe
    bad = 0
    for char, ch in CHARS.items():
        have = spm_anims(a.disc, ch["model"])
        r, _rows = recipe(char, have)
        jpath = os.path.join(REPO, "port", "assets", "luigi", "art", "recipes", "spm_%s.anim" % char)
        ipath = os.path.join(REPO, "port", "src", "common", "spm_playas_%s.inc" % char)
        jtext = json.dumps(r, indent=1) + "\n"
        itext = anim_recipe.cinc_text(r, ch["symbol"], "port/assets/luigi/art/recipes/spm_%s.anim" % char)
        for path, text in ((jpath, jtext), (ipath, itext)):
            old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
            if a.check:
                if old != text:
                    print("%s: out of date" % path)
                    bad = 1
            elif old != text:
                with open(path, "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
                print("wrote %s (%d animations)" % (path, len(r["anims"])))
    return bad


def cmd_sheet(a):
    import tempfile
    ch = CHARS[a.char]
    tmp = tempfile.mkdtemp()
    jpath = os.path.join(REPO, "port", "assets", "luigi", "art", "recipes", "spm_%s.anim" % a.char)
    adir = os.path.dirname(model_path(a.disc, ch["model"]))
    out = os.path.join(tmp, "m")
    subprocess.check_call([sys.executable, os.path.join(HERE, "anim_recipe.py"), "make", os.path.dirname(adir), jpath,
                           "--out", out])
    # (the gear SPM hides from code: its space helmet and sprout)
    m = bytearray(open(out, "rb").read())
    hide_gear(m)
    open(out, "wb").write(m)
    names = a.anims or ",".join(json.load(open(jpath))["anims"].keys())
    args = [sys.executable, os.path.join(HERE, "char_sheet.py"), out, os.path.join(adir, ch["model"] + "-"), a.out,
            "--anims", names, "--frames", str(a.frames), "--cols", str(a.cols), "--scale", str(a.scale)]
    return subprocess.call(args)


def hide_gear(m):
    import struct

    def be(o):
        return struct.unpack(">i", bytes(m[o:o + 4]))[0]
    count, vis, groups = be(0x144), be(0x1A0), be(0x1A8)

    def sub(g, d):
        if g < 0 or g >= count or d > 16:
            return
        e = groups + g * 0x58
        v = be(e + 0x4C)
        if v >= 0:
            m[vis + v] = 0
        c, steps = be(e + 0x44), 0
        while 0 <= c < count and steps < count:
            sub(c, d + 1)
            c, steps = be(groups + c * 0x58 + 0x40), steps + 1
    for g in range(count):
        if bytes(m[groups + g * 0x58:groups + g * 0x58 + 0x40]).split(b"\0")[0] in (b"Sp_boushi|all", b"Kinome|all"):
            sub(g, 0)


def cmd_map(a):
    lines = ["# Play as from Super Paper Mario: the map", "",
             "Made by `tools/port/spm_playas.py map`. Each of Mario's animations (as a pick's is named: battle-only "
             "ones `@b`) and the SPM animation each pick plays for it; `today's` where SPM has none (the pick's TTYD "
             "animation plays, as without the link).", "",
             "| Mario's | Moment | Luigi | Peach | Bowser |", "|---|---|---|---|---|"]
    per = {}
    for char, ch in CHARS.items():
        have = spm_anims(a.disc, ch["model"]) if a.disc else None
        _r, rows = recipe(char, have if have is not None else _Every())
        per[char] = {n: s for n, s, _note in rows}
        notes = {n: note for n, _s, note in rows}
    mario = mario_set()
    counts = {c: 0 for c in CHARS}
    for name in list(mario) + list(EXTRA):
        row = [per[c].get(name) for c in CHARS]
        for c, s in zip(CHARS, row):
            counts[c] += s is not None
        lines.append("| `%s` | %s | %s |" % (name, notes.get(name, ""), " | ".join("`%s`" % s if s else "today's"
                                                                                for s in row)))
    lines += ["", "SPM's: " + ", ".join("%s %d of %d" % (c, counts[c], len(mario) + len(EXTRA)) for c in CHARS)]
    text = "\n".join(lines) + "\n"
    if a.md:
        with open(a.md, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    else:
        sys.stdout.write(text)
    return 0


class _Every:
    def __contains__(self, k):
        return True


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("recipes")
    r.add_argument("--disc", required=True)
    r.add_argument("--check", action="store_true")
    s = sub.add_parser("sheet")
    s.add_argument("--disc", required=True)
    s.add_argument("--char", required=True, choices=list(CHARS))
    s.add_argument("out")
    s.add_argument("--anims")
    s.add_argument("--frames", type=int, default=6)
    s.add_argument("--cols", type=int, default=2)
    s.add_argument("--scale", type=float, default=3.0)
    m = sub.add_parser("map")
    m.add_argument("--disc")
    m.add_argument("--md")
    a = ap.parse_args(argv)
    return {"recipes": cmd_recipes, "sheet": cmd_sheet, "map": cmd_map}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
