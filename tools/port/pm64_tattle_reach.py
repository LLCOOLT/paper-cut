#!/usr/bin/env python3
"""Where each Paper Mario 64 enemy of the Journal's Tattle Log can be met (port/src/common/pm64_enemy_pc.c's
kEnemies), from the decomp's battle tables: an enemy is met when its variant spawns (enemy_variant_pc.c:
portPm64EnemyHp marks it), which happens in a picked fight of a mode whose formation has its host kind (or a kind
it stands in for) or summons it; or when it joins a mode's fight with its own moves (pm64_bosses/story_foes.c's
newcomers: Shy Guy, the Hyper Goombas...: marked as they are drawn, pm64_bosses_aurora.c portPm64BossDraw), in a
mode whose depth reaches its PM64 home chapter less 2 (pm64_bosses_aurora.c modeFoePick).

  python tools/port/pm64_tattle_reach.py          the table; exit 1 if an enemy has no place in normal play
  python tools/port/pm64_tattle_reach.py --check  also checks each enemy's "Not met yet" hint
                                                  (port/src/common/pm64_tattle_where_pc.c) names a place it has

Places (the modes with "pm64_enemies" on, port/src/aurora/pm64_media_aurora.c):
  pit     the Pit of 100 Trials (rels/jon; also the Paper Tower's and the roguelike's floors, the Pit of 1000's first
          100), with the floors (tens) its kind is in
  mq      Master Quest: the story's areas (their battle tables, plus the curated set's "fight" lines)
  glitz   the endless Glitz Pit (btlsetup_tou_tbl 1-22)
  pit1000 the Pit of 1000 past floor 100 (every area's ordinary fights)
Normal play: pit, mq or glitz. The boss entries after the enemies (30 with the US ROM: 73 pages in all) are each
tattled in its own fight (the Paper Mario boss list and board in Star Haven, the boss rush); the in-game row
pm64tattle_journal_pages logs every page.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
AREA_OF_REL = {"tou2": "tou"}
STORY = ["jon", "tik", "hei", "gon", "win", "mri", "tou", "jin", "gra", "dou", "muj", "eki", "bom", "moo", "aji", "las"]


def read(p):
    with open(os.path.join(ROOT, p), encoding="utf-8", errors="replace") as f:
        return f.read()


def unit_names():
    h = read("include/battle/battle_unit.h")
    names = {}
    for m in re.finditer(r"^\s*(UNIT_\w+)[^/\n]*//\s*0x([0-9A-Fa-f]+)", h, re.M):
        names.setdefault(int(m.group(2), 16), m.group(1))
    return names


def rel_kinds(names):
    """{area: {kind: set(party names)}} and {area: set(kinds defined but in no party: summoned)}"""
    parties, summoned = {}, {}
    for rel_dir in sorted(glob.glob(os.path.join(ROOT, "rels", "*"))):
        rel = os.path.basename(rel_dir)
        area = AREA_OF_REL.get(rel, rel)
        sym = {}
        for f in glob.glob(os.path.join(rel_dir, "src", "unit", "*.c")):
            t = open(f, encoding="utf-8", errors="replace").read()
            for m in re.finditer(r"BattleUnitKind (\w+) = \{\s*(\w+),", t):
                k = m.group(2)
                sym[m.group(1)] = names.get(int(k)) if k.isdigit() else k
        dbs = glob.glob(os.path.join(rel_dir, "src", "data", "battle", "battle_database_*.c"))
        used = set()
        for db in dbs:
            t = open(db, encoding="utf-8", errors="replace").read()
            for m in re.finditer(r"BattleUnitSetup (btlparty_\w+)\[\d*\] = \{(.*?)\n\};", t, re.S):
                for u in re.findall(r"&(unit_\w+), // unitKindParams", m.group(2)):
                    kind = sym.get(u)
                    if kind:
                        used.add(u)
                        parties.setdefault(area, {}).setdefault(kind, set()).add(m.group(1))
        if dbs:
            for u, kind in sym.items():
                if u not in used and kind and kind not in parties.get(area, {}):
                    summoned.setdefault(area, set()).add(kind)
    return parties, summoned


def enemies():
    t = read("port/src/common/pm64_enemy_pc.c")
    body = t[t.index("static const Pm64EnemyInfo kEnemies[] = {"):]
    body = body[: body.index("\n};")]
    out = [(m.group(1), m.group(2)) for m in re.finditer(r'\{"([^"]+)",[^}]*?(UNIT_\w+),', body)]
    stand = {}
    if "kStandFor[]" in t:
        sb = t[t.index("kStandFor[]"):]
        sb = sb[: sb.index("\n};")]
        for m in re.finditer(r'\{"([^"]+)", (UNIT_\w+)\}', sb):
            stand.setdefault(m.group(1), []).append(m.group(2))
    return out, stand


def mq_kinds():
    t = read("port/src/common/master_quest_curated.inc")
    out = {}
    for m in re.finditer(r'"fight (\w+) (\w+) = ([\w ]+)\\n"', t):
        for u in [m.group(2)] + m.group(3).split():
            out.setdefault(m.group(1), set()).add("UNIT_" + u)
    return out


def jon_floors(party_names):
    tens = set()
    for p in party_names:
        m = re.match(r"btlparty_jon_jon_(\d)(\d)", p)
        if m:
            tens.add(int(m.group(1)))
    return sorted(tens)


def hints():
    p = "port/src/common/pm64_tattle_where_pc.c"
    if not os.path.exists(os.path.join(ROOT, p)):
        return {}
    t = read(p)
    return {m.group(1): (m.group(2), int(m.group(3)))
            for m in re.finditer(r'\{"([^"]+)", (WHERE_\w+), (\d+)\}', t)}


def newcomers():
    """{english: home chapter} of pm64_bosses/story_foes.c's units"""
    t = read("port/src/aurora/pm64_bosses/story_foes.c")
    out = {}
    for m in re.finditer(r'/\* \d+ \*/ \{"([^"]+)",(.*?)\.sounds', t, re.S):
        nums = re.findall(r"(-?\d+)\s*,\s*$", m.group(2).rstrip())
        tail = re.findall(r"\},\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*$", m.group(2))
        if tail:
            out[m.group(1)] = int(tail[-1][3])
    return out


CHAPTER = {"tik": 0, "hei": 1, "gon": 1, "win": 2, "mri": 2, "tou": 3, "gra": 4, "jin": 4, "muj": 5, "dou": 5,
           "eki": 6, "bom": 7, "moo": 7, "aji": 7, "las": 8}


def hint_ok(hint, places):
    """the hint (pm64_tattle_where_pc.c: kind, arg) names only places the enemy has"""
    if hint is None:
        return False
    kind, arg = hint
    pit, mq = places.get("pit", set()), places.get("mq", set())
    floors = "%d1-%d9" % (arg, arg) if arg else "1-9"
    if kind == "WHERE_PIT_MQ":
        return bool(pit) and bool(mq)
    if kind == "WHERE_PIT":
        return floors in pit
    if kind == "WHERE_MQ":
        return any(CHAPTER.get(a) == arg for a in mq)
    if kind == "WHERE_MQ_SEWERS":
        return "tik" in mq
    if kind == "WHERE_GLITZ":
        return "glitz" in places and "tou" in mq
    if kind == "WHERE_GLITZ_PIT":
        return "glitz" in places and "summoned" in pit
    return False


def main():
    names = unit_names()
    parties, summoned = rel_kinds(names)
    table, stand = enemies()
    mq = mq_kinds()
    h = hints()
    joins = newcomers()
    bad = 0
    rows = []
    for i, (name, host) in enumerate(table):
        kinds = [host] + stand.get(name, [])
        places = {}
        for kind in kinds:
            jon = parties.get("jon", {}).get(kind)
            if jon:
                places.setdefault("pit", set()).update("%d1-%d9" % (d, d) if d else "1-9" for d in jon_floors(jon))
            elif kind in summoned.get("jon", set()):
                places.setdefault("pit", set()).add("summoned")
            for area in STORY:
                if kind in parties.get(area, {}) or kind in mq.get(area, set()) or kind in summoned.get(area, set()):
                    places.setdefault("mq", set()).add(area)
                    places.setdefault("pit1000", set()).add(area)
            if kind in parties.get("tou", {}) or kind in summoned.get("tou", set()):
                places.setdefault("glitz", set()).add("tou")
        if name in joins:
            # a newcomer in the modes' plain fights: the Pit's floors whose depth (1 + floor * 7 / 100) reaches its
            # home less 2, Master Quest's chapters likewise, the endless Glitz Pit (depth 3 and up)
            home = joins[name]
            first = next(f for f in range(1, 101) if 1 + f * 7 // 100 >= home - 2)
            places.setdefault("pit", set()).add("joins from floor %d" % first)
            places.setdefault("mq", set()).update(a for a, c in CHAPTER.items() if c >= home - 2 and a != "tou")
            if home - 2 <= 8:
                places.setdefault("glitz", set()).add("joins")
        normal = [p for p in ("pit", "mq", "glitz") if p in places]
        ok = bool(normal)
        hint = h.get(name)
        if "--check" in sys.argv:
            if not hint_ok(hint, places):
                ok = False
        bad += not ok
        rows.append((i + 1, name, "+".join(kinds), places, hint, ok))
    for no, name, kinds, places, hint, ok in rows:
        where = "; ".join("%s %s" % (p, ",".join(sorted(places[p]))) for p in ("pit", "mq", "glitz", "pit1000")
                          if p in places)
        print("%s %2d %-17s %-48s %s%s" % ("ok " if ok else "BAD", no, name, kinds, where or "NOWHERE",
                                          (" [%s %d]" % hint) if hint else ""))
    print("enemies %d, reachable in normal play%s %d (the boss entries after them: each tattled in its own fight on "
          "the Paper Mario boss list, the pm64_tattle_boss_* rows)" % (len(rows), " with a true hint" if "--check" in
                                                                      sys.argv else "", len(rows) - bad))
    # the newcomers' pages (pm64_newcomers_pc.c, after the enemies): every story foe with no enemy page has one, at
    # story_foes.c's home chapter; its hint (the Pit from the first floor whose depth reaches home - 2, Master Quest
    # from that chapter) is worked out from that home, so the same rule as the enemies' newcomers above
    names = {n for n, _ in table}
    own = {m.group(1): int(m.group(2))
           for m in re.finditer(r'\{"([^"]+)", 0x[0-9A-Fa-f]+, (\d+),', read("port/src/common/pm64_newcomers_pc.c"))}
    nbad = 0
    for name, home in sorted(joins.items(), key=lambda x: x[1]):
        if name in names:
            continue
        ok = own.get(name) == home
        first = next(f for f in range(1, 101) if 1 + f * 7 // 100 >= home - 2)
        print("%s    %-17s newcomer page, home %d: pit joins from floor %d; mq from chapter %d%s" % (
            "ok " if ok else "BAD", name, home, first, max(home - 2, 1),
            "" if ok else " (pm64_newcomers_pc.c has %s)" % own.get(name, "no page")))
        nbad += not ok
    for name in own:
        if name not in joins or name in names:
            print("BAD    %-17s newcomer page, but no story foe of that name (or it has an enemy page)" % name)
            nbad += 1
    print("newcomers with their own page %d, %d bad" % (len(own), nbad))
    return 1 if bad or nbad else 0


if __name__ == "__main__":
    sys.exit(main())
