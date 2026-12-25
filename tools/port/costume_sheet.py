#!/usr/bin/env python3
"""The Wardrobe's costumes on every wearer, drawn without the game: a sheet to look at and a check to run
(docs/COSTUMES.md). It places each costume as port/src/common/costume_pc.c does (its kCostumes table and
costume_fit.inc's numbers are read from there), on the wearers' models as the game builds them.

  costume_sheet.py --disc DIR OUT.png [--on a_mario_r,...] [--costume NAME] [--anims A,B] [--scale 4]
      a row per costume, a column per animation (default: standing in each model)
  costume_sheet.py --disc DIR --check
      every costume, on every back-facing model, in every animation, at four frames of each: what sits on the
      wearer is seen from behind (at least SEEN of its picture, nothing of him in front of it) and on him (at least
      ON of it in the box round him); exit 1 if one isn't

DIR: the disc's extracted folder (files/a in it) or its a/ files.
"""
import argparse
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import char_sheet as S  # noqa: E402
import costume_back as CB  # noqa: E402
import gen_costume_fit as F  # noqa: E402
import luigi_pack  # noqa: E402
import ttyd_anim as T  # noqa: E402

SRC = os.path.join(REPO, "port", "src", "common", "costume_pc.c")
SEEN = 0.93
ON = 0.4
# the wearers drawn: (gen_costume_fit.WEARERS' prefix, whose fit, facing away, the animations a sheet shows)
FRONT = [("a_mario", 0, "M_S_1,M_W_1,M_J_1B,M_H_3A,M_I_1,M_D_6,M_W_7"), ("c_luigi", 1, "S_1,W_1,J_1A,S_1R"),
         ("c_peach", 2, "P_S_1,P_W_1,P_T_1"), ("c_koopa", 3, "KPA_S_1,KPA_W_1,KPA_T_1")]
BACK = [("a_mario_r", 0, "M_S_1R,M_W_1R,M_J_1BR,M_H_1R,M_H_2R,M_I_2R,M_U_2R,M_C_1R"),
        ("c_peach_r", 2, "P_S_1R,P_W_1R,P_T_1R,P_A_1R"), ("c_koopa_r", 3, "KPA_S_1,KPA_W_1,KPA_T_1")]


def table():
    """costume_pc.c's kCostumes: [(name, model, anim, parts, on, size, x, y, z, back)]"""
    text = open(SRC, encoding="utf-8").read()
    text = re.sub(r"/\*.*?\*/", "", text[text.index("} kCostumes[] = {"):], flags=re.S)
    text = text[text.index("{", 3) + 1:text.index("\n};")]
    out = []
    for m in re.finditer(r"\{(\"[^{}]*)\}", text):
        v = [x.strip() for x in re.findall(r"\"[^\"]*\"|[^,\"]+", m.group(1)) if x.strip()]
        s = lambda x: None if x == "NULL" else x.strip('"')  # noqa: E731
        f = [float(x.rstrip("f")) for x in v[7:11]]
        out.append((s(v[0]), s(v[3]), s(v[4]), s(v[5]), F.SLOT_NAMES.index(v[6]), *f, s(v[11])))
    if [c[0] for c in out] != F.COSTUMES:
        raise SystemExit("costume_sheet: kCostumes isn't gen_costume_fit.COSTUMES: %r" % [c[0] for c in out])
    return out


class Drawn:
    """a model with its pictures"""

    def __init__(self, data, images):
        self.md = F.Model(T.PoseFile.parse(data))
        self.images = images


class Sheet:
    def __init__(self, disc):
        self.adir = os.path.join(disc, "files", "a") if os.path.isdir(os.path.join(disc, "files", "a")) else disc
        self.disc = os.path.dirname(os.path.dirname(os.path.normpath(self.adir)))
        self.models, self.costumes = {}, table()
        self.back = Drawn(CB.model(), CB.art_images(self.disc))
        self.wearers = {w[0]: w for w in F.WEARERS}
        self.cache = {}

    def _read(self, name):
        with open(os.path.join(self.adir, name), "rb") as f:
            return f.read()

    def model(self, name):
        if name not in self.models:
            kind, what = self.wearers[name][1] if name in self.wearers else ("disc", name)
            if kind == "pack":
                data, tex = luigi_pack.merge_files(self.adir, luigi_pack.CHARS[what])
            else:
                data = self._read(what)
                tex = self._read(T.PoseFile.parse(data).texture_name + "-")
            self.models[name] = Drawn(data, [(w, h, r) for w, h, r, _s, _t in T.tpl_images(tex)])
        return self.models[name]

    def slot(self, prefix, on):
        if prefix not in self.cache:
            _p, how, rest, hat, body = self.wearers[prefix]
            rows = F.measure(prefix, how, rest, hat, body, self.adir, self.__dict__.setdefault("fitcache", {}))
            self.cache[prefix] = {r["slot"]: r for r in rows}
        return self.cache[prefix][on]

    def place(self, prefix, on, mats, names):
        """placeOn: the slot's middle, turn and squash now"""
        r = self.slot(prefix, on)
        for tag in ("", "2"):
            m = mats[names.index(r["group" + tag])]
            if m is None:
                continue
            s, turn = F._plane(m)
            if s <= 0 or s < 0.5 * r["scale" + tag]:
                continue
            x, y = r["x" + tag], r["y" + tag]
            return (m[0][0] * x + m[0][1] * y + m[0][3], m[1][0] * x + m[1][1] * y + m[1][3],
                    turn - r["turn" + tag], min(max(s / r["scale" + tag], 0.6), 1.4), r)
        return None

    def costume(self, c, prefix, pick, back, anim, frame, scale, ox, oy):
        """costumeDraw: the costume's triangles on the wearer at `frame`, None where it isn't worn"""
        name, model, canim, parts, on, size, cx, cy, cz, bparts = c
        fit = (F.BACK_FITS if back else F.FITS)[name][pick]
        if fit[0]:
            return None
        w = self.model(prefix)
        mats, _pos = w.md.at(anim, frame)
        at = self.place(prefix, on, mats, w.md.names)
        if at is None:
            return []
        ax, ay, turn, squash, r = at
        own = bparts is not None and (bparts[0] == "*" or (back and bparts[0] == "@"))
        d = self.back if own else self.model(model)
        an = d.md.pose.anim("Z_1" if own else canim)
        only = [bparts[1:]] if own else (bparts if back and bparts else parts)
        only = only.split(",") if isinstance(only, str) else only
        cm, cpos = d.md.at(an, an.start)
        box = d.md.box(cm, cpos, only or [n for n, g in zip(d.md.names, d.md.groups) if g.shape >= 0])
        bb = w.md.pose.bbox
        k = fit[1] if own else size * fit[1] * (bb[4] - bb[1]) / (box[4] - box[1])
        front = back or cz > 0
        z1 = max([r["z1"]] + ([w.md.box(mats, _pos, [n])[5] for n, g, m in zip(w.md.names, w.md.groups, mats)
                               if m is not None and g.shape >= 0] if back else []))
        z = max(abs(cz), z1 + 0.2) + fit[4] if front else min(cz, r["z0"] - 0.2) - fit[4]
        nx = (fit[2] if back else cx + fit[2]) * r["w"] * squash
        ny = (fit[3] if back else cy + fit[3]) * r["h"] * squash
        t = math.radians(turn)
        ax, ay = ax + math.cos(t) * nx - math.sin(t) * ny, ay + math.sin(t) * nx + math.cos(t) * ny
        k *= squash
        m = T._mul(T._mul(T._trans(ax, ay, z), T._rot("z", turn)), T._scale(k, k, k))
        m = T._mul(m, T._trans(-(box[0] + box[3]) / 2, -(box[1] + box[4]) / 2,
                               -box[2] if back else -(box[2] + box[5]) / 2))
        return S.pose_tris(d.md.pose, d.images, an, an.start, scale, ox, oy, d.md.ev, d.md.geo, root=m, only=only)

    def wearer(self, prefix, anim, frame, scale, ox, oy):
        w = self.model(prefix)
        return S.pose_tris(w.md.pose, w.images, anim, frame, scale, ox, oy, w.md.ev, w.md.geo)


def sheet(sh, out, on, costumes, anims, scale):
    cols = []
    for prefix, pick, default in FRONT + BACK:
        if on and prefix not in on:
            continue
        back = (prefix, pick, default) in BACK
        for a in anims or default.split(","):
            cols.append((prefix, pick, back, a))
    rows = [c for c in sh.costumes if not costumes or c[0] in costumes]
    cw, ch = int(40 * scale), int(36 * scale)
    if any(p.startswith("c_koopa") for p, *_ in cols):
        cw, ch = int(64 * scale), int(60 * scale)
    W, H = cw * len(cols), ch * len(rows)
    img = [[[250, 250, 250, 255] if (x // cw + y // ch) % 2 else [214, 220, 226, 255] for x in range(W)]
           for y in range(H)]
    for j, c in enumerate(rows):
        for i, (prefix, pick, back, a) in enumerate(cols):
            an = sh.model(prefix).md.pose.anim(a)
            f = an.start + (an.end - an.start) * 0.5 if j % 2 else an.start
            ox, oy = cw * (i + 0.5), ch * (j + 0.86)
            tris = sh.wearer(prefix, an, f, scale, ox, oy)
            tris += sh.costume(c, prefix, pick, back, an, f, scale, ox, oy) or []
            S.draw_tris(tris, img, W, H)
    T.write_png(out, [[tuple(p) for p in r] for r in img])
    print("rows: " + ", ".join(c[0] for c in rows))
    print("columns: " + ", ".join("%s %s" % (c[0], c[3]) for c in cols))


def _ink(tris, W, H):
    img = [[None] * W for _ in range(H)]
    S.draw_tris(tris, img, W, H)
    return {(x, y): tuple(p) for y, r in enumerate(img) for x, p in enumerate(r) if p is not None}


def check(sh, scale=1.0):
    bad = n = 0
    W = H = int(90 * scale)
    for prefix, pick, _default in BACK:
        for an in sh.model(prefix).md.pose.anims:
            if getattr(an, "model_offset", None) is not None or not an.keys:
                continue
            for f in F._frames(an):
                body = sh.wearer(prefix, an, f, scale, W / 2, H * 0.8)
                him = _ink(body, W, H)
                if not him:
                    continue
                # (the box round him, not his ink: Peach unseen after the potion is a dress and a crown)
                x0, x1 = min(p[0] for p in him), max(p[0] for p in him)
                y0, y1 = min(p[1] for p in him), max(p[1] for p in him)
                for c in sh.costumes:
                    tris = sh.costume(c, prefix, pick, True, an, f, scale, W / 2, H * 0.8)
                    if not tris:
                        continue
                    n += 1
                    piece, both = _ink(tris, W, H), _ink(body + tris, W, H)
                    seen = sum(both.get(p) == v for p, v in piece.items()) / max(1, len(piece))
                    over = sum(x0 <= p[0] <= x1 and y0 <= p[1] <= y1 for p in piece) / max(1, len(piece))
                    why = []
                    if seen < SEEN:
                        why.append("%.0f%% of it seen" % (100 * seen))
                    if over < ON:
                        why.append("%.0f%% of it on the wearer" % (100 * over))
                    if why:
                        bad += 1
                        print("%s, %s on %s at %g: %s" % (c[0], an.name, prefix, f, ", ".join(why)))
    print("costume_sheet: %d costumes drawn from behind, %d wrong" % (n, bad))
    return 1 if bad or not n else 0


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", nargs="?")
    ap.add_argument("--disc", required=True)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--on")
    ap.add_argument("--costume")
    ap.add_argument("--anims")
    ap.add_argument("--scale", type=float, default=4.0)
    a = ap.parse_args(argv)
    sh = Sheet(a.disc)
    if a.check:
        return check(sh)
    if not a.out:
        ap.error("OUT.png, or --check")
    sheet(sh, a.out, a.on and a.on.split(","), a.costume and a.costume.split(","), a.anims and a.anims.split(","),
          a.scale)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
