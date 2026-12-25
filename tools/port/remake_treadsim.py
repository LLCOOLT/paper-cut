#!/usr/bin/env python3
"""Remake rooms, the stairs fit (port/settings/hd/remake_autofit.inc, fitTreads and step 4b) worked out offline.

The fit moves the drawn treads onto the GameCube's ramp, vertex by vertex. A "tread" can be a patch of a big floor that
lies flat over sloping GameCube ground: moving that patch's corners alone pulled the floor's large faces up with them,
over whatever lies on the floor (Petalburg's road was buried under a fold of the grass and drew black). This lists,
room by room, the flat drawn faces whose corners the fit would move by different amounts, and what treadsOnFloors, the
game's rule against it, leaves of them.

  python -I tools/port/remake_treadsim.py [--rooms nok_01,gor_01] [--verts]

Reads the player's own files ($PAPERCUT_REMAKE_DIR or $TTYD_REMAKE_ROMFS, and the GameCube disc); without them it says
so and exits 77. Approximations: the GameCube's hit tree at rest, no hand bends (kVertBend, kFloorBend).
"""
import argparse
import collections
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import local_paths  # noqa: E402,F401  (this machine's paths: git-ignored local-docs/paths.env)
import remake_part_match as pm  # noqa: E402
import remake_buried as rb  # noqa: E402
import numpy as np  # noqa: E402

CELL, REACH, KMIN, CLAMP = 4.0, 25.0, 0.75, 16.0


def placements():
    out = {}
    d = os.path.join(rb.ROOT, "port", "src", "common")
    num = r"(-?[\d.]+)f?"
    for f in sorted(os.listdir(d)):
        if f.startswith("remake_3d_rooms_") and f.endswith(".inc"):
            for m in re.finditer(r'\{"(\w+)",\s*"(\w+)",\s*' + r",\s*".join([num] * 5),
                                 rb.read("port", "src", "common", f)):
                out[m.group(1)] = (m.group(2),) + tuple(float(m.group(i)) for i in range(3, 8))
    return out


def raster(T, big=1 << 30):
    """triangles over cell middles: yields (cx, cz, y, triangle)"""
    for i, t in enumerate(T):
        dd = (t[1, 2] - t[2, 2]) * (t[0, 0] - t[2, 0]) + (t[2, 0] - t[1, 0]) * (t[0, 2] - t[2, 2])
        if abs(dd) < 1e-6:
            continue
        cx = np.arange(math.floor(t[:, 0].min() / CELL), math.floor(t[:, 0].max() / CELL) + 1)
        cz = np.arange(math.floor(t[:, 2].min() / CELL), math.floor(t[:, 2].max() / CELL) + 1)
        if len(cx) * len(cz) > big:
            continue
        gx, gz = np.meshgrid(cx, cz)
        x, z = (gx + 0.5) * CELL, (gz + 0.5) * CELL
        a = ((t[1, 2] - t[2, 2]) * (x - t[2, 0]) + (t[2, 0] - t[1, 0]) * (z - t[2, 2])) / dd
        b = ((t[2, 2] - t[0, 2]) * (x - t[2, 0]) + (t[0, 0] - t[2, 0]) * (z - t[2, 2])) / dd
        c = 1 - a - b
        ok = (a >= -0.01) & (b >= -0.01) & (c >= -0.01)
        y = a * t[0, 1] + b * t[1, 1] + c * t[2, 1]
        for q in zip(gx[ok].tolist(), gz[ok].tolist(), y[ok].tolist()):
            yield q + (i,)


def flatness(T):
    n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    ln = np.linalg.norm(n, axis=1)
    return np.where(ln > 1e-6, n[:, 1] / np.maximum(ln, 1e-9), 0.0)


def sim(g, place, mv, root):
    import floor_census as fc
    rem, k, tx, ty, tz, ry = place
    p = os.path.join(root, "map", "field", rem + ".bfres.zst")
    if not os.path.exists(p):
        return None
    H, _, _, _ = fc.gc_hits(g)
    if not len(H):
        return None
    H = H[flatness(H) > 0.0]
    floor = collections.defaultdict(list)
    for cx, cz, y, _ in raster(H):
        floor[(cx, cz)].append(y)

    def under(cx, cz, top):
        # (searchUnder2 looks from 37 over its start)
        best = [y for y in floor.get((cx, cz), ()) if y <= top + 37.0]
        return max(best) if best else None

    shapes, bones = pm.bfres_shapes(p)
    names, parents, _ = bones[0]
    dy = collections.defaultdict(float)
    for bone, d in mv:
        gb = next((i for i, n in enumerate(names) if n == bone or rb.key(n) == bone), -1)
        for i in range(len(names)):
            up = i
            while up >= 0:
                if up == gb:
                    dy[i] += d
                    break
                up = parents[up]
    c, s = math.cos(math.radians(ry)), math.sin(math.radians(ry))
    use = []
    for sh in shapes:
        if sh["model"] != 0 or not sh["vis"] or not sh["tris"]:
            continue
        if re.search("Decal|Shadow|Water|Mask|Dispos|Sky", sh["mat"]):
            continue
        P = np.array(sh["pts"])
        W = np.stack([tx + k * (c * P[:, 0] + s * P[:, 2]), ty + k * P[:, 1] + dy[sh["bone"]],
                      tz + k * (-s * P[:, 0] + c * P[:, 2])], 1)
        use.append((sh, W, np.array(sh["tris"])))
    decks = collections.defaultdict(list)  # [y, ny, gc, h, stair, grp, tread, s]
    for sh, W, I in use:
        T = W[I]
        ny = np.abs(flatness(T))
        keep = ny >= 0.7
        nk = ny[keep]
        for cx, cz, y, i in raster(T[keep]):
            v = decks[(cx, cz)]
            for e in v:
                if abs(e[0] - y) < 3.0:
                    if y > e[0]:
                        e[0], e[1] = y, float(nk[i])
                    break
            else:
                if len(v) < 8:
                    v.append([y, float(nk[i]), False, 0.0, False, -1, -1, 0.0])

    def slope(cx, cz, top, h):
        o = []
        for a, b in (((-1, 0), (1, 0)), ((0, -1), (0, 1))):
            q, r = under(cx + a[0], cz + a[1], top), under(cx + b[0], cz + b[1], top)
            ok = q is not None and r is not None and abs(q - r) < 6 and abs(q - h) < 4 and abs(r - h) < 4
            o.append(abs(q - r) if ok else 0.0)
        return max(o) / 8.0

    for (cx, cz), v in decks.items():
        for e in v:
            h = under(cx, cz, e[0] + REACH)
            if h is None or e[0] - h > REACH:
                continue
            e[2], e[3] = True, h
            if abs(h - e[0]) < KMIN:
                continue
            gs, fl = slope(cx, cz, e[0] + REACH, h), e[1] > 0.985
            if (gs > 0.12 and fl) or (gs < 0.02 and not fl):
                e[4] = True
    near = lambda e: e[4] and abs(e[3] - e[0]) <= CLAMP
    groups = []
    for kk, v in list(decks.items()):
        for e0 in v:
            if not near(e0) or e0[5] >= 0:
                continue
            gid = len(groups)
            grp = [(kk, e0)]
            groups.append(grp)
            e0[5] = gid
            for (cx, cz), e in grp:
                for a in (-1, 0, 1):
                    for b in (-1, 0, 1):
                        for o in decks.get((cx + a, cz + b), ()):
                            if near(o) and abs(o[0] - e[0]) <= 12 and o[5] < 0:
                                o[5] = gid
                                grp.append(((cx + a, cz + b), o))
    treads = []
    for gi, grp in enumerate(groups):
        for kk, e in grp:
            if e[6] >= 0 or e[1] <= 0.985:
                continue
            tid, y0 = len(treads), e[0]
            q, lo, hi, anch = [(kk, e)], 1e9, -1e9, False
            e[6] = tid
            for (cx, cz), d in q:
                lo, hi = min(lo, d[3] - d[0]), max(hi, d[3] - d[0])
                for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nk = (cx + a, cz + b)
                    for o in decks.get(nk, ()):
                        if o[6] >= 0 or abs(o[0] - y0) >= KMIN:
                            continue
                        if o[4]:
                            if o[5] == gi and o[1] > 0.985:
                                o[6] = tid
                                q.append((nk, o))
                            continue
                        if not o[2] or o[1] <= 0.985 or abs(o[3] - o[0]) > CLAMP:
                            continue
                        if slope(nk[0], nk[1], o[0] + REACH, o[3]) > 0.12:
                            o[6], o[5] = tid, gi
                            q.append((nk, o))
                            grp.append((nk, o))
                        else:
                            anch = True
            mvd = 0.0
            if not anch and hi - lo <= 2 * CLAMP:
                mvd = max(-CLAMP, min(CLAMP, 0.5 * (lo + hi)))
                mvd = 0.0 if abs(mvd) < 0.25 else mvd
            for _, d in q:
                d[7] = mvd
            treads.append([y0, mvd, len(q), kk])
    # step 4b: which tread each corner follows
    #  a tread whose move would fold flat faces of more area than a fringe of its own stays (treadsOnFloors)
    out, moved, part = [], set(), []
    for sh, W, I in use:
        tr = np.full(len(W), -1)
        for vi, (x, y, z) in enumerate(W):
            cx, cz, best = math.floor(x / CELL), math.floor(z / CELL), 1e9
            for a in (-1, 0, 1):
                for b in (-1, 0, 1):
                    for o in decks.get((cx + a, cz + b), ()):
                        if abs(o[0] - y) <= 0.6:
                            d = ((cx + a + .5) * CELL - x) ** 2 + ((cz + b + .5) * CELL - z) ** 2
                            if d < best:
                                best, tr[vi] = d, o[6]
        fl = np.abs(flatness(W[I])) > 0.985
        part += [(tr[t], abs(np.cross(W[t[1]] - W[t[0]], W[t[2]] - W[t[0]])[1]) / 2) for t, f in zip(I, fl) if f]
        s_ = np.array([treads[i][1] if i >= 0 else 0.0 for i in tr])
        if not s_.any():
            continue
        moved |= {int(i) for i, q in zip(tr, s_) if q}
        for t, f in zip(I, fl):
            if f and np.ptp(s_[t]) > 0.05:
                area = abs(np.cross(W[t[1]] - W[t[0]], W[t[2]] - W[t[0]])[1]) / 2
                out.append((sh["name"], names[sh["bone"]], area, float(np.ptp(s_[t])),
                            {int(i) for i in tr[t] if i >= 0 and treads[i][1]}, W[t].mean(0)))
    mv_, left = [t[1] for t in treads], 0.0
    part = [(t, a) for t, a in part if len({int(i) for i in t}) > 1]
    while True:
        folded, left = collections.Counter(), 0.0
        for t, a in part:
            q = [mv_[i] if i >= 0 else 0.0 for i in t]
            if max(q) - min(q) > 0.05:
                left += a
                for i in {int(i) for i, v in zip(t, q) if v}:
                    folded[i] += a
        stay = [i for i, a in folded.items() if a > max(2.0, 0.25 * treads[i][2]) * CELL * CELL]
        if not stay:
            break
        for i in stay:
            mv_[i] = 0.0
    kept = sum(1 for i in moved if mv_[i] == 0.0)
    return treads, moved, out, kept, left


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rooms", default="")
    ap.add_argument("--verts", action="store_true", help="each room's folded shapes too")
    a = ap.parse_args()
    root = os.environ.get("PAPERCUT_REMAKE_DIR") or os.environ.get("TTYD_REMAKE_ROMFS") or ""
    if not os.path.isdir(os.path.join(root, "map", "field")):
        print("remake_treadsim: no remake files on this PC, skipped")
        return 77
    mv, pl = rb.moves(), placements()
    n = 0
    for g in sorted(pl):
        if a.rooms and g not in a.rooms.split(","):
            continue
        try:
            r = sim(g, pl[g], mv.get(g, []), root)
        except Exception as e:  # noqa: BLE001  (a room with no hit file)
            print("%s: not read (%s)" % (g, type(e).__name__))
            continue
        if r is None:
            continue
        treads, moved, bad, kept, left = r
        if not moved:
            continue
        fold = set().union(*[b[4] for b in bad]) if bad else set()
        area = sum(b[2] for b in bad)
        n += area > 2000
        print("%s: %d treads moved, %d of them corners of a floor that runs on; %d faces folded, area %.0f, up to %.1f; "
              "now %d stay as drawn, area left %.0f"
              % (g, len(moved), len(fold & moved), len(bad), area, max([b[3] for b in bad] or [0]), kept, left), flush=True)
        if a.verts:
            by = collections.defaultdict(lambda: [0, 0.0, 0.0, None])
            for nm, bn, ar, d, _, at in bad:
                q = by[rb.key(nm)]
                q[0] += 1
                q[1] += ar
                if d > q[2]:
                    q[2], q[3] = d, at
            for nm, q in sorted(by.items(), key=lambda x: -x[1][1])[:6]:
                print("    %s: %d faces, area %.0f, up to %.1f at %.0f %.0f %.0f" % ((nm, q[0], q[1], q[2]) + tuple(q[3])))
    print("remake_treadsim: %d room(s) with large faces folded by the fit as it was" % n)
    return 0


if __name__ == "__main__":
    sys.exit(main())
