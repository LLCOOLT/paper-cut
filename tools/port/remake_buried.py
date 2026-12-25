#!/usr/bin/env python3
"""Remake rooms: a floor moved onto the GameCube's height must take along what lies on it.

The hand rows kBoneMove, kFloorFit and kFloorFitCol (port/settings/hd) lift or lower one bone of a remake room. A road,
carpet or stain lies a finger's breadth over its floor on a bone of its own: with the floor lifted and the road not, the
road is buried and what shows is the ground under it, which the remake baked black (Petalburg's road). This check puts
every up-facing face of the room on a grid, before and after the rows, and lists each pair of bones whose order turned
round: a sheet that lay on a floor and is under it now, by the room's share of cells.

  python -I tools/port/remake_buried.py [--rooms nok_01,gor_03] [--cells 60] [--all]

Reads the player's own remake files ($PAPERCUT_REMAKE_DIR or $TTYD_REMAKE_ROMFS; none: skipped, exit 77). Exit 1 when a
pair is listed that isn't in OK below. Bones are printed as the tables write them (keys).
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import local_paths  # noqa: E402,F401  (this machine's paths: git-ignored local-docs/paths.env)
import remake_part_match as pm  # noqa: E402
import numpy as np  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GAP = 6.0   # GameCube units: a sheet this near over a floor (or nearer) lies on it
STEP = 4.0  # the grid, GameCube units

# looked at, and right as they are: (room, the bone under, the bone over) -> why
OK = {("gor_04", "#he8e772dd0fbe582e", "#haa8ae5b78c2a8f2f"): "kFloorBend lifts the platform's part of it"}


def key(s):
    h = 0xCBF29CE484222325
    for c in s.encode("utf-8"):
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return "#h%016x" % h


def read(*p):
    with open(os.path.join(ROOT, *p), encoding="utf-8") as f:
        return f.read()


def moves():
    """{GameCube room: [(bone as written, dy)]} as moveSetup reads them (a part bent instead isn't moved)"""
    out = {}
    for name, f in (("kBoneMove", "remake_3d.cpp"), ("kFloorFit", "remake_floorfit.inc"),
                    ("kFloorFitCol", "remake_floorfit_col.inc")):
        t = read("port", "settings", "hd", f)
        t = t[t.index("const BoneMove %s[] = {" % name):]
        t = re.sub(r"//[^\n]*", "", t[:t.index("\n};")])
        for m in re.finditer(r'\{"(\w+)",\s*"([^"]+)",\s*(-?[\d.]+)f(,\s*true)?\}', t):
            if not m.group(4):
                out.setdefault(m.group(1), []).append((m.group(2), float(m.group(3))))
    return out


def rows():
    """{GameCube room: (remake room, scale)}"""
    out = {}
    d = os.path.join(ROOT, "port", "src", "common")
    for f in sorted(os.listdir(d)):
        if f.startswith("remake_3d_rooms_") and f.endswith(".inc"):
            for m in re.finditer(r'\{"(\w+)",\s*"(\w+)",\s*(-?[\d.]+)f?,', read("port", "src", "common", f)):
                out[m.group(1)] = (m.group(2), float(m.group(3)))
    return out


def grid(tris, step):
    """up-facing triangles (n x 3 x 3) on the grid: {(ix, iz): [heights]}"""
    out = {}
    e1, e2 = tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]
    n = np.cross(e1, e2)
    ln = np.linalg.norm(n, axis=1)
    up = n[:, 1] > 0.7 * np.maximum(ln, 1e-9)
    for t in tris[up & (ln > 1e-6)]:
        x0, x1 = t[:, 0].min(), t[:, 0].max()
        z0, z1 = t[:, 2].min(), t[:, 2].max()
        ix = np.arange(np.ceil(x0 / step), np.floor(x1 / step) + 1)
        iz = np.arange(np.ceil(z0 / step), np.floor(z1 / step) + 1)
        if len(ix) == 0 or len(iz) == 0:
            continue
        gx, gz = np.meshgrid(ix, iz)
        X, Z = gx * step, gz * step
        (ax, ay, az), (bx, by, bz), (cx, cy, cz) = t
        d = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz)
        if abs(d) < 1e-9:
            continue
        u = ((bz - cz) * (X - cx) + (cx - bx) * (Z - cz)) / d
        v = ((cz - az) * (X - cx) + (ax - cx) * (Z - cz)) / d
        w = 1.0 - u - v
        ok = (u >= 0) & (v >= 0) & (w >= 0)
        for a, b, h in zip(gx[ok], gz[ok], (u * ay + v * by + w * cy)[ok]):
            out.setdefault((int(a), int(b)), []).append(float(h))
    return out


def room(path, scale, mv, cells, everything):
    shapes, bones = pm.bfres_shapes(path)
    names, parents, _ = bones[0]
    dy = {}
    for bone, d in mv:
        gb = [i for i, n in enumerate(names) if n == bone or key(n) == bone]
        for i in range(len(names)):
            up = i
            while up >= 0:
                if gb and up == gb[0]:
                    dy[i] = dy.get(i, 0.0) + d
                    break
                up = parents[up]
    if not dy:
        return []
    lay = []
    for s in shapes:
        if s["model"] != 0 or not s["vis"] or not s["tris"] or re.search("Shadow|Decal", s["mat"]):
            continue
        g = grid(np.array(s["pts"])[np.array(s["tris"])] * scale, STEP)
        if g:
            lay.append((s["bone"], dy.get(s["bone"], 0.0), g))
    found = {}
    # the tops of the room now: what is buried under a third thing anyway counts for nothing
    top = {}
    for _, d, g in lay:
        for c, hs in g.items():
            top[c] = max(top.get(c, -1e9), max(hs) + d)
    for i, (ba, da, ga) in enumerate(lay):
        for bb, db, gb in lay[i + 1:]:
            if abs(da - db) < 0.05:
                continue
            for c in ga.keys() & gb.keys():
                for ha in ga[c]:
                    for hb in gb[c]:
                        lo, hi, dl, dh = (ha, hb, da, db) if ha < hb else (hb, ha, db, da)
                        if 0.02 < hi - lo <= GAP and lo + dl > hi + dh + 0.02:
                            u, o = (ba, bb) if ha < hb else (bb, ba)
                            f = found.setdefault((u, o), [0, 0, [], dl, dh])
                            f[0] += 1
                            f[1] += lo + dl >= top[c] - 30.0
                            f[2].append(hi - lo)
    out = []
    for (u, o), (n, seen, gaps, dl, dh) in sorted(found.items(), key=lambda x: -x[1][0]):
        if n >= cells or everything:
            out.append((names[u], names[o], n, seen, float(np.median(gaps)), dl, dh))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rooms", default="")
    ap.add_argument("--cells", type=int, default=12, help="cells (4 x 4 GameCube units) a pair needs to be listed")
    ap.add_argument("--all", action="store_true", help="every pair, however small")
    a = ap.parse_args()
    root = os.environ.get("PAPERCUT_REMAKE_DIR") or os.environ.get("TTYD_REMAKE_ROMFS") or ""
    if not os.path.isdir(os.path.join(root, "map", "field")):
        print("remake_buried: no remake files on this PC, skipped")
        return 77
    mv, rw = moves(), rows()
    bad = 0
    for g in sorted(mv):
        if a.rooms and g not in a.rooms.split(","):
            continue
        rem, scale = rw.get(g, (g, 10.0))
        p = os.path.join(root, "map", "field", rem + ".bfres.zst")
        if not os.path.exists(p):
            print("%s: no file of the remake's" % g)
            continue
        for u, o, n, seen, gap, dl, dh in room(p, scale, mv[g], a.cells, a.all):
            why = OK.get((g, key(u), key(o)))
            print("%s: %s lay %.1f over %s and is under it now on %d cells (%d in sight): moved %.1f and %.1f%s" %
                  (g, key(o), gap, key(u), n, seen, dh, dl, "  [ok: %s]" % why if why else ""))
            bad += why is None
    print("remake_buried: %d room(s) with moved floors, %d finding(s)" % (len(mv), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
