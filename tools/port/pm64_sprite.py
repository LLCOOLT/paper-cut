#!/usr/bin/env python3
"""Paper Mario 64's NPC sprites, read from the player's own ROM for our tools (pm64_poses.py sheet): the rasters,
palettes and animations, played as the port plays them (port/src/common/pm64_sprite_anim.inc, one step a
60 fps frame). Nothing of the ROM is written or kept anywhere: everything stays in memory.

The ROM: $TTYD_PM64_ROM, --rom, else the first *.z64 beside this checkout.

  pm64_sprite.py info SPRITE [--rom ROM]        rasters, palettes, animations and each one's loop
Sprites by the ROM's NPC sprite number: 0..7 the field partners (Goombario, Kooper, Bombette, Parakarry, Bow,
Watt, Sushie, Lakilester), 8..15 their battle sprites (pm64_partner_pc.c kWho).
"""
import glob
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SPRITES_AT = 0x1943000  # (the ROM's sprite section)


def _be32(b, o):
    return struct.unpack_from(">I", b, o)[0]


def _be16(b, o):
    return struct.unpack_from(">H", b, o)[0]


def _sx16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def find_rom(path=None):
    for p in (path, os.environ.get("TTYD_PM64_ROM")):
        if p and os.path.isfile(p):
            return p
    for root in (os.path.dirname(REPO), REPO):
        hits = sorted(glob.glob(os.path.join(root, "*.z64")))
        if hits:
            return hits[0]
    return None


def yay0(s):
    if s[:4] != b"Yay0":
        raise ValueError("not Yay0")
    total, link, chunk = _be32(s, 4), _be32(s, 8), _be32(s, 12)
    d = bytearray()
    mp, bits, mask = 16, 0, 0
    while len(d) < total:
        if bits == 0:
            mask, mp, bits = _be32(s, mp), mp + 4, 32
        if mask & 0x80000000:
            d.append(s[chunk])
            chunk += 1
        else:
            v = _be16(s, link)
            link += 2
            dist = (v & 0xFFF) + 1
            n = v >> 12
            if n == 0:
                n = s[chunk] + 0x12
                chunk += 1
            else:
                n += 2
            for _ in range(n):
                if len(d) >= total:
                    break
                d.append(d[-dist])
        mask = (mask << 1) & 0xFFFFFFFF
        bits -= 1
    return bytes(d)


def _list(d, at, most=256):
    out = []
    while at + 4 <= len(d) and len(out) < most:
        v = _be32(d, at)
        if v == 0xFFFFFFFF:
            break
        out.append(v)
        at += 4
    return out


_ROMS = {}


SMOOTH_UP = 4  # texels a sprite pixel (pm64_pc.c PM64_SMOOTH_UP): two Scale2x steps


def _scale2x(lab):
    """Scale2x (EPX) on colour labels: each pixel four, a corner taking its two neighbours' label where they agree
    (and the other two differ), so a one-pixel feature (a pupil, a lid's line) stays and a diagonal step becomes a
    slope"""
    h, w = len(lab), len(lab[0])
    out = [[-1] * (2 * w) for _ in range(2 * h)]
    for y in range(h):
        for x in range(w):
            p = lab[y][x]
            a = lab[y - 1][x] if y > 0 else -1
            b = lab[y][x + 1] if x + 1 < w else -1
            c = lab[y][x - 1] if x > 0 else -1
            d = lab[y + 1][x] if y + 1 < h else -1
            e0 = a if (c == a and c != d and a != b) else p
            e1 = b if (a == b and a != c and b != d) else p
            e2 = c if (d == c and d != b and c != a) else p
            e3 = d if (b == d and b != a and d != c) else p
            out[2 * y][2 * x], out[2 * y][2 * x + 1], out[2 * y + 1][2 * x], out[2 * y + 1][2 * x + 1] = e0, e1, e2, e3
    return out


def smooth_labels(lab, w, h, col):
    """lab: rows of colour labels (-1 clear), col: label -> RGBA. The (w + 2) x (h + 2) pixels about it (a clear
    pixel round), SMOOTH_UP texels each (Scale2x twice): (W, H, rows of RGBA)"""
    big = [[-1] * (w + 2)] + [[-1] + list(r) + [-1] for r in lab] + [[-1] * (w + 2)]
    big = _scale2x(_scale2x(big))
    W, H = (w + 2) * SMOOTH_UP, (h + 2) * SMOOTH_UP
    return W, H, [[tuple(col[v]) if v >= 0 else (0, 0, 0, 0) for v in r] for r in big]


class Sprite:
    def __init__(self, index, rom=None):
        path = find_rom(rom)
        if path is None:
            raise SystemExit("pm64_sprite: no PM64 ROM ($TTYD_PM64_ROM or --rom)")
        if path not in _ROMS:
            _ROMS[path] = open(path, "rb").read()
        spr = _ROMS[path][SPRITES_AT:]
        t = spr[_be32(spr, 0x18) + 0x10:]
        a, b = _be32(t, index * 4), _be32(t, index * 4 + 4)
        self.d = d = yay0(t[a:b])
        self.rasters = _list(d, _be32(d, 0))
        self.palettes = _list(d, _be32(d, 4))
        self.anims = _list(d, 0x10)

    def raster(self, i):
        """(pixel offset, width, height, its own palette)"""
        r = self.d[self.rasters[i]:]
        return _be32(r, 0), r[4], r[5], r[6]

    def colours(self, pal):
        po = self.palettes[pal]
        out = []
        for k in range(16):
            v = _be16(self.d, po + k * 2)
            out.append((((v >> 11) & 31) * 255 // 31, ((v >> 6) & 31) * 255 // 31, ((v >> 1) & 31) * 255 // 31,
                        255 if v & 1 else 0))
        return out

    def indices(self, i):
        """(w, h, rows of palette indices)"""
        off, w, h, _p = self.raster(i)
        rows = []
        for y in range(h):
            row = []
            for x in range(w):
                at = y * w + x
                c = self.d[off + (at >> 1)]
                row.append(c & 15 if at & 1 else c >> 4)
            rows.append(row)
        return w, h, rows

    def rgba(self, i, pal=-1):
        """(w, h, rows of RGBA tuples) in palette pal (-1: its own)"""
        _off, _w, _h, own = self.raster(i)
        cols = self.colours(own if pal < 0 or pal >= len(self.palettes) else pal)
        w, h, idx = self.indices(i)
        return w, h, [[cols[c] for c in row] for row in idx]

    def cut(self, i, pal=-1, rect=None, idx=None, edge=None, not_near=None, whole=None):
        """the rect of raster i (default all) with only idx's pixels and every opaque one inside whole (x y w h, when
        given), and edge's touching one of those and none of not_near's, as (w, h, rows of RGBA): pm64_pc.c
        portPm64RasterTextureCut, cropped"""
        w, h, ci = self.indices(i)
        _w, _h, px = self.rgba(i, pal)
        keep_all = not idx and not edge
        idx, edge, nn = set(idx or range(16)), set(edge or ()), set(not_near or ())
        x0, y0, rw, rh = rect if rect and rect[2] > 0 else (0, 0, w, h)

        def base(x, y):
            # (idx's pixels, and every opaque one inside whole; an edge pixel touching one of them is kept too)
            return ci[y][x] in idx or (whole is not None and whole[0] <= x < whole[0] + whole[2] and
                                       whole[1] <= y < whole[1] + whole[3] and px[y][x][3] > 0)
        out = []
        for y in range(y0, y0 + rh):
            row = []
            for x in range(x0, x0 + rw):
                if not (0 <= x < w and 0 <= y < h):
                    row.append((0, 0, 0, 0))
                    continue
                c = ci[y][x]
                keep = keep_all or base(x, y)
                if not keep and c in edge:
                    nb = [(x + dx, y + dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                          if (dx or dy) and 0 <= x + dx < w and 0 <= y + dy < h]
                    keep = any(base(*q) for q in nb) and not any(ci[q[1]][q[0]] in nn for q in nb)
                row.append(px[y][x] if keep else (0, 0, 0, 0))
            out.append(row)
        return rw, rh, out

    def cut_smooth(self, i, pal=-1, rect=None, idx=None, edge=None, not_near=None, whole=None, tone=None):
        """cut()'s pixels at the model's resolution: the rect and a clear pixel round it, SMOOTH_UP texels a pixel
        (Scale2x twice), so a feature's pixel steps become slopes and its one-pixel lines stay (pm64_pc.c
        portPm64RasterTextureSmooth, the same steps); tone: [(index, r, g, b)], those indices' colours instead
        (the model's own). (w, h, rows of RGBA)"""
        w, h, ci = self.indices(i)
        rw_, rh_, cut = self.cut(i, pal, rect, idx, edge, not_near, whole if whole and whole[2] > 0 else None)
        x0, y0 = (rect[0], rect[1]) if rect and rect[2] > 0 else (0, 0)
        lab = [[ci[y0 + y][x0 + x] if cut[y][x][3] else -1 for x in range(rw_)] for y in range(rh_)]
        col = {}
        for y in range(rh_):
            for x in range(rw_):
                if lab[y][x] >= 0:
                    col[lab[y][x]] = cut[y][x]
        for c, r, g, b in tone or ():
            if c in col:
                col[c] = (r, g, b, col[c][3])
        return smooth_labels(lab, rw_, rh_, col)

    def comps(self, anim):
        out = []
        for c in _list(self.d, self.anims[anim], 32):
            at, nbytes = _be32(self.d, c), _be16(self.d, c + 4)
            base = (_sx16(_be16(self.d, c + 6)), _sx16(_be16(self.d, c + 8)), _sx16(_be16(self.d, c + 10)))
            out.append(([_be16(self.d, at + 2 * k) for k in range(nbytes // 2)], base))
        return out


_MOST_PARTS = 16
_LONGEST_HOLD = 4095
_MOST_COMMANDS = 1024  # in one reading, so that a list that never holds comes to an end


def _signed(value, bits):
    value &= (1 << bits) - 1
    return value - (1 << bits) if value >> (bits - 1) else value


class _Part:
    """One flat piece of the sprite, with its own list of commands."""

    def __init__(self, words, rest):
        self.words = words
        self.rest = rest
        self.at = 0            # the word that is read next
        self.wait = 0          # ticks left of the hold
        self.repeats_left = 0  # 0: not in a repeat
        self.parent = -1
        self.picture = -1
        self.palette = -1
        self.shift = (0, 0, 0)
        self.turn = (0, 0, 0)
        self.size = (1.0, 1.0, 1.0)
        self.moved = (0, 0, 0)  # its shift together with its parents'

    def step(self, ticks):
        """Lets the hold run down and reads on once it is over."""
        self.wait -= ticks
        if self.wait > 0:
            return
        self.wait = 0
        named = {}
        if self._read(named):
            # a new hold: what wasn't named goes back to rest
            self.shift, self.turn, self.size = (0, 0, 0), (0, 0, 0), (1.0, 1.0, 1.0)
        self.shift = named.get("shift", self.shift)
        self.turn = named.get("turn", self.turn)
        if "size" in named:
            self.size = tuple(round(percent / 100, 2) for percent in named["size"])

    def _read(self, named):
        """Reads commands up to a hold (True) or another end of the reading (False)."""
        words, last_jump = self.words, None
        for _ in range(_MOST_COMMANDS):
            at = self.at
            if not 0 <= at < len(words):
                self.at = 0  # past the end: from the top on the next step
                return False
            kind, value = words[at] >> 12, words[at] & 0xFFF
            left = len(words) - at - 1  # words behind this one
            self.at = at + 1
            if kind == 0:  # hold
                self.wait = value or _LONGEST_HOLD
                return True
            if kind == 1:  # picture, in its own colours
                self.picture = -1 if value == 0xFFF else value
                self.palette = -1
            elif kind == 2:  # go on elsewhere
                target = _signed(value, 12)
                if target == last_jump:
                    self.at, self.wait = 0, 1  # round and round without a hold
                    return False
                self.at = last_jump = target
            elif kind == 3:  # shift
                if value & 0xF <= 1 and left >= 3:
                    named["shift"] = tuple(_signed(w, 16) for w in words[at + 1:at + 4])
                    self.at = at + 4
            elif kind == 4:  # turn
                if left >= 2:
                    named["turn"] = (_signed(value, 12), _signed(words[at + 1], 16), _signed(words[at + 2], 16))
                    self.at = at + 3
                else:
                    self.at = len(words)
            elif kind == 5:  # size: all three ways, or along one axis
                if left >= 1:
                    size = named.setdefault("size", [100, 100, 100])
                    way = value & 0xF
                    for axis in range(3):
                        if way in (0, axis + 1):
                            size[axis] = words[at + 1]
                    self.at = at + 2
            elif kind == 6:  # other colours
                self.palette = -1 if value == 0xFFF else value
            elif kind == 7:  # repeat
                if self.repeats_left == 0:
                    self.repeats_left = words[at + 1] if left >= 1 else 0
                    self.at = _signed(value, 12)
                else:
                    self.repeats_left -= 1
                    self.at = _signed(value, 12) if self.repeats_left else at + 2
            elif kind == 8:  # hang on another part; the rest was for the original game
                if value >> 8 == 1:
                    self.parent = value & 0xFF
            else:  # not a command
                self.at, self.wait = 0, 1
                return False
        return False


def _add(a, b):
    return tuple(p + q for p, q in zip(a, b))


def play(spr, anim, ticks):
    """What animation `anim` shows on each of `ticks` ticks (60 a second), the first picture first.

    One list per tick, in it one tuple per part: (picture, palette, x, y, z, (rx, ry, rz), (sx, sy, sz)).
    A picture of -1 is none, a palette of -1 the picture's own."""
    parts = [_Part(words, rest) for words, rest in spr.comps(anim)[:_MOST_PARTS]]
    shown = []
    for tick in range(ticks):
        for part in parts:
            part.step(1 if tick else 0)
        # in the list's order: a part that hangs on a later one trails it by a tick
        for part in parts:
            part.moved = part.shift
            if 0 <= part.parent < len(parts):
                part.moved = _add(part.moved, parts[part.parent].moved)  # itself: its shift counts twice
        shown.append([(p.picture, p.palette) + _add(p.moved, p.rest) + (p.turn, p.size) for p in parts])
    return shown


def period(states, start=90):
    n = len(states)
    for per in range(1, (n - start) // 2 + 1):
        if all(states[t] == states[t + per] for t in range(start, n - per)):
            return per
    return -1


def main(argv):
    if len(argv) < 2 or argv[0] != "info":
        print(__doc__)
        return 2
    rom = argv[argv.index("--rom") + 1] if "--rom" in argv else None
    s = Sprite(int(argv[1]), rom)
    print("rasters %d, palettes %d, animations %d" % (len(s.rasters), len(s.palettes), len(s.anims)))
    for i in range(len(s.rasters)):
        _o, w, h, p = s.raster(i)
        print("  raster %d: %dx%d, palette %d" % (i, w, h, p))
    for a in range(len(s.anims)):
        st = play(s, a, 420)
        print("  anim %d: %d components, loop %d" % (a, len(s.comps(a)), period(st)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
