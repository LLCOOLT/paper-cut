#!/usr/bin/env python3
"""The people a goal of ours needs really stand there in the story range they are offered in.

The game parks its people under the floor (y -1000) with the story, and a goal bound to one of them then can't be
finished: Rawk Hawk's card duel was offered "from chapter 3 on" by an NPC the game keeps under the Glitz Pit's lobby,
so "Beat every card player" had no end. This reads the same tables the game does and works the rooms' own scripts out
for every story value there is:

- the card players (port/src/aurora/cards_journey_aurora.c, kPlayers and the other places of kPlaces). For each story
  value from a player's first on: is that NPC placed on the floor by its init script (rels/<area>/src/<room>.c), or by
  the room's own init, or stood by us (kPlaces' put)? The last value of all, the finished game, must be a yes, not
  "if some flag"; a stretch before it without them is printed with --list and must end;
- the photo jobs (photo_jobs_aurora.c kJobs): their story point and area exist. Not whether the subject stands there:
  the rows storystuck_photo_* take each job's picture in play;
- the wanted posters (wanted_posters_aurora.c kPosters): we place these foes ourselves, on the line between two of
  the room's ways, so the room and both ways must exist, and the story point be one the game reaches.

What it can't see: a script that moves someone later (a scene), collision, a way there that is shut. The rows
storystuck_cards_* walk up to the ones we place.

usage: goal_places.py [--list]
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
UP, DOWN = "up", "down"
MAP = "map"  # no script says: where the room's own file puts them

# Where the room's own file (on the disc) puts the ones no script places, as the game shows it ("where npcs" in the
# room; rows cards3_story_window and storystuck_cards_*)
IN_ROOM_FILE = {
    ("gor_01", "キノじい"): UP,
    ("gor_01", "ボッタクール"): UP,
    ("tik_00", "ボロドー３"): UP,
    ("tik_00", "うらない師"): UP,
    ("usu_00", "村長"): UP,
    ("usu_01", "村人Ｆ"): UP,
    ("rsh_00", "運転手"): UP,
    ("tou_02", "チャンピョン"): DOWN,
    ("tou_10", "アイアン"): DOWN,
    ("pik_00", "サラリーマン"): DOWN,
    ("mri_01", "プニ族１"): DOWN,
    ("mri_01", "プニ族長老"): DOWN,
    ("mri_08", "トゲ族１"): DOWN,
}

# Players who can go for good, and what we do about it
KNOWN = {
    "puni": "there once Mario has left the Great Tree by its pipe after chapter 2, any time (mri_00.c out_dokan_1)",
    "puni_elder": "as the Puni villager",
    "jabbi": "as the Puni villager",
    "whacka": "gone after eight bumps: counts as done (whackaGone)",
}


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
        return f.read()


def story_values():
    """name -> value of the story's steps (include/evt/evt_story.h)"""
    return {m.group(1): int(m.group(2)) for m in
            re.finditer(r"\b(STORY_\w+)\s*=\s*(\d+)\s*,", read("include/evt/evt_story.h"))}


STORY = story_values()


def sjis(literal):
    """a C string of \\xNN escapes (the game's Shift-JIS) as text"""
    raw = re.sub(rb"\\x([0-9A-Fa-f]{2})", lambda m: bytes([int(m.group(1), 16)]), literal.encode("ascii"))
    return raw.decode("cp932")


def strip(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def number(word):
    word = word.strip()
    if word in STORY:
        return STORY[word]
    try:
        return int(word, 0)
    except ValueError:
        m = re.match(r"FLOAT\((-?[\d.]+)f?\)", word)
        return float(m.group(1)) if m else None


def args_of(line):
    """the top-level arguments of MACRO(...)"""
    at = line.find("(")
    out, depth, cur, quote = [], 0, "", False
    for c in line[at + 1:]:
        if c == '"':
            quote = not quote
        if not quote:
            if c in "([{":
                depth += 1
            elif c in ")]}":
                if depth == 0:
                    break
                depth -= 1
            elif c == "," and depth == 0:
                out.append(cur.strip())
                cur = ""
                continue
        cur += c
    return out + [cur.strip()]


COMPARE = {
    "EQUAL": lambda a, b: a == b, "NOT_EQUAL": lambda a, b: a != b, "LESS": lambda a, b: a < b,
    "GREATER": lambda a, b: a > b, "LESS_OR_EQUAL": lambda a, b: a <= b, "GREATER_OR_EQUAL": lambda a, b: a >= b,
}


class Room:
    def __init__(self, path):
        self.text = strip(read(path))
        self.scripts = {}
        for m in re.finditer(r"EVT_BEGIN\((\w+)\)(.*?)EVT_END\w*\(\)", self.text, re.S):
            self.scripts[m.group(1)] = [s.strip() for s in m.group(2).split("\n") if re.match(r"\s*[A-Z_]{2,}", s)]

    def init_of(self, name):
        """the NPC's init script's name ("" none), or None: not in this room's tables"""
        m = re.search(r'\{\s*"%s"\s*,([^{}"]*?),\s*([^{},]+?)\s*,\s*([^{},]+?)\s*,\s*([^{},]+?)\s*,' % re.escape(name), self.text)
        if m is None:
            return None
        init = m.group(3).strip()
        return "" if init in ("NULL", "0") else init

    def run(self, script, name, story, state, depth=0):
        """the heights `name` can have after the script at this story value: (states going on, states returned)"""
        lines = self.scripts.get(script, [])
        on, done = self.block(lines, 0, len(lines), name, story, {state}, depth)
        return on | done

    def end(self, lines, i, stop):
        """the index of the line closing the block opened at i, and its ELSE's or CASEs' indexes"""
        pairs = {"IF": "END_IF", "SWITCH": "END_SWITCH", "LOOP": "END_LOOP", "BEGIN_INLINE": "END_INLINE",
                 "BEGIN_SIBLING": "END_SIBLING"}
        kind = next(k for k in pairs if lines[i].startswith(k))
        depth, marks = 0, []
        for j in range(i + 1, stop):
            s = lines[j]
            if any(s.startswith(k) for k in pairs):
                depth += 1
            elif s.startswith("END_") and any(s.startswith(e) for e in pairs.values()):
                if depth == 0:
                    return j, marks
                depth -= 1
            elif depth == 0 and ((kind == "IF" and re.match(r"ELSE\b", s)) or
                                 (kind == "SWITCH" and s.startswith("CASE_") and not s.startswith("CASE_END"))):
                marks.append(j)
        return stop, marks

    def truth(self, op, left, right, story):
        if "GSW_STORY_PROGRESS" not in left:
            return None
        value = number(right)
        return None if value is None else COMPARE[op](story, value)

    def block(self, lines, i, stop, name, story, states, depth):
        done = set()
        while i < stop and states:
            s = lines[i]
            word = re.match(r"\w+", s).group(0)
            if word == "RETURN":
                return set(), done | states
            if word.startswith("IF_"):
                j, marks = self.end(lines, i, stop)
                mid = marks[0] if marks else j
                a = args_of(s)
                m = re.match(r"IF_INT_(\w+)$", word)
                t = self.truth(m.group(1), a[0], a[1], story) if m and len(a) > 1 else None
                out = set()
                for wanted, lo, hi in ((True, i + 1, mid), (False, mid + 1 if marks else j, j)):
                    if t is None or t == wanted:
                        go, ret = self.block(lines, lo, hi, name, story, set(states), depth)
                        out |= go
                        done |= ret
                states, i = out, j + 1
                continue
            if word.startswith("SWITCH"):
                j, marks = self.end(lines, i, stop)
                ours = "GSW_STORY_PROGRESS" in s
                out, taken = set(), False
                edges = marks + [j]
                for k, at in enumerate(marks):
                    c = re.match(r"CASE_(\w+)", lines[at]).group(1)
                    a = args_of(lines[at]) if "(" in lines[at] else []
                    if c == "DEFAULT":
                        t = True
                    elif not ours:
                        t = None
                    elif c == "BETWEEN":
                        lo, hi = number(a[0]), number(a[1])
                        t = None if lo is None or hi is None else lo <= story <= hi
                    elif c == "OR_EQUAL":
                        t = number(a[0]) == story
                    else:
                        v = number(a[0]) if a else None
                        t = COMPARE[c](story, v) if v is not None and c in COMPARE else None
                    if t is False or taken:
                        continue
                    hi = edges[k + 1]
                    kk = k
                    while c == "OR_EQUAL" and kk + 1 < len(marks) and lines[marks[kk + 1]].startswith("CASE_OR_EQUAL"):
                        kk += 1  # (several values, one body: to the group's end)
                        hi = edges[kk + 1]
                    go, ret = self.block(lines, at + 1, hi, name, story, set(states), depth)
                    out |= go
                    done |= ret
                    taken = t is True
                if not taken:
                    out |= states
                states, i = out, j + 1
                continue
            if word.startswith("BEGIN_"):
                i = self.end(lines, i, stop)[0] + 1  # (runs beside: later moves, not the setting up)
                continue
            if word == "CALL":
                a = args_of(s)
                if a[0] == "evt_npc_set_position" and len(a) >= 5 and a[1] in ('STRING("me")' if name == "me" else "",
                                                                             'STRING("%s")' % self.who):
                    y = number(a[3])
                    states = {DOWN if y is not None and y < -500 else UP}
            elif word == "CALL_CHILD" and depth < 4:
                child = args_of(s)[0]
                if child in self.scripts:
                    out = set()
                    for st in states:
                        out |= self.run(child, name, story, st, depth + 1)
                    states = out
            i += 1
        return states, done

    def stands(self, who, story, room):
        """UP, DOWN or "if" (some flag decides) for the NPC at this story value; None: not in the room's tables"""
        init = self.init_of(who)
        if init is None:
            return None
        self.who = who
        states = {IN_ROOM_FILE.get((room, who), MAP)}
        # the NPC's init, then what the room's own sets itself
        if init:
            states = set().union(*[self.run(init, "me", story, s) for s in states])
        if room + "_init_evt" in self.scripts:
            states = set().union(*[self.run(room + "_init_evt", who, story, s) for s in states])
        return next(iter(states)) if len(states) == 1 else "if"


ROOMS = {}


def rooms_of(prefix):
    """the area's script files for a room or a room's parts (rsh_04: rsh_04.c)"""
    path = "rels/%s/src/%s.c" % (prefix[:3], prefix[:6])
    if prefix[:3] == "tou" and not os.path.exists(os.path.join(ROOT, path)):
        path = "rels/tou2/src/%s.c" % prefix[:6]
    if not os.path.exists(os.path.join(ROOT, path)):
        return None
    if path not in ROOMS:
        ROOMS[path] = Room(path)
    return ROOMS[path]


def cards(bad, listing):
    text = read("port/src/aurora/cards_journey_aurora.c")
    table = text[text.index("static const Player kPlayers[]"):text.index("#define PLAYERS")]
    names = {"AREA_" + m.group(1): m.group(2) for m in re.finditer(r'#define AREA_(\w+) "([^"]*)"', text)}
    players = []
    for m in re.finditer(r'\{"(\w+)", (AREA_\w+), "(\w+)", (NULL|"[^"]*")(?:\s*/\*.*?\*/)?,\s*"([^"]*)",\s*"([^"]*)",\s*(\d+), (\d+),',
                         table):
        players.append(dict(key=m.group(1), area=names.get(m.group(2)), map=m.group(3), npc=m.group(4),
                            name=m.group(5), story=int(m.group(7)), last=int(m.group(8))))
    count = len(re.findall(r"^    \{\"\w+\", AREA_", table, re.M))
    if len(players) != count or count < 20:
        bad.append("card players: %d of %d rows read" % (len(players), count))
    places = {}
    body = text[text.index("static const Place kPlaces[]"):text.index("#define PLACES")]
    for m in re.finditer(r'\{"(\w+)", "(\w+)", ("[^"]*"), (\d),\s*(-?\d+), (-?\d+), (-?\d+), \d+, (\w+)\}', strip(body)):
        places.setdefault(m.group(1), []).append(
            dict(map=m.group(2), npc=m.group(3), put=m.group(4) == "1", start=number(m.group(8)) or 0))
    keys = {p["key"] for p in players}
    bad += ["kPlaces names %s, no card player" % k for k in places if k not in keys]
    steps = sorted(set(STORY.values()))
    for p in players:
        if p["npc"] == "NULL":
            continue  # (stood by us in their room: xnautFrame)
        spots = [dict(map=p["map"], npc=p["npc"], put=False, start=0)] + places.get(p["key"], [])
        found = False
        line = []
        for s in [x for x in steps if x >= p["story"]]:
            best = DOWN
            for q in spots:
                room = rooms_of(q["map"])
                st = room.stands(sjis(q["npc"][1:-1]), s, q["map"][:6]) if room else None
                if st is None:
                    continue
                found = True
                if q["put"] and s >= q["start"] and s != STORY["STORY_STG8_END_AFTER_THE_BATTLE"]:
                    st = UP
                best = next(k for k in (UP, "if", MAP, DOWN) if k in (st, best))
            line.append((s, best))
        if not found:
            bad.append("card player %s: nobody by that name in %s's people" % (p["name"], p["map"]))
            continue
        runs = []
        for s, st in line:
            if runs and runs[-1][2] == st:
                runs[-1][1] = s
            else:
                runs.append([s, s, st])
        if listing:
            print("%-24s %s %s" % (p["name"], "+".join(q["map"] for q in spots),
                                   ", ".join("%d-%d %s" % tuple(r) for r in runs)))
        if runs[-1][2] != UP and p["key"] not in KNOWN:
            bad.append("card player %s (%s): %s from story %d on, the finished game too" %
                       (p["name"], p["map"], {DOWN: "not there", MAP: "only the room's file says (IN_ROOM_FILE)"}
                        .get(runs[-1][2], "there only by some flag"), runs[-1][0]))
    return len(players)


def posters(bad):
    text = strip(read("port/src/aurora/wanted_posters_aurora.c"))
    table = text[text.index("static const Poster kPosters[]"):text.index("#define POSTERS")]
    gen = read("port/src/common/area_maps_gen.c")
    rooms = re.search(r"portAreaRooms\[\] = \{(.*?)\n\};", gen, re.S).group(1)
    names = re.findall(r'\{"(\w+)",', rooms)
    ways = {(names[int(m.group(1))], m.group(2)) for m in re.finditer(r'\{(\d+), "([^"]+)", "[^"]*", -?\d+, \d+\}', gen)
            if int(m.group(1)) < len(names)}
    n = 0
    for m in re.finditer(r'\{"([^"]+)", "(\w+)", "(\w+)", "(\w+)", "(\w+)"', table):
        n += 1
        for way in (m.group(4), m.group(5)):
            if (m.group(3), way) not in ways:
                bad.append("wanted poster %s: %s has no way %s" % (m.group(1), m.group(3), way))
    if n < 8:
        bad.append("wanted posters: only %d rows read" % n)
    return n


def photos(bad):
    text = strip(read("port/src/aurora/photo_jobs_aurora.c"))
    table = text[text.index("static const Job kJobs[]"):text.index("#define JOBS")]
    rows = re.findall(r'\{"([^"]*)", "(\w+)", (\d+), (NULL|"\w+"), (\w+),', table)
    for title, _model, _count, area, step in rows:
        if step not in STORY:
            bad.append('photo job "%s": no story step %s' % (title, step))
        if area != "NULL" and not glob.glob(os.path.join(ROOT, "rels", area.strip('"'), "src", "*.c")):
            bad.append('photo job "%s": no area %s' % (title, area))
    if len(rows) < 10:
        bad.append("photo jobs: only %d rows read" % len(rows))
    return len(rows)


def main():
    bad = []
    n = cards(bad, "--list" in sys.argv), posters(bad), photos(bad)
    for b in bad:
        print("goal_places: " + b)
    if not bad:
        print("goal_places: %d card players, %d wanted posters, %d photo jobs, all right" % n)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
