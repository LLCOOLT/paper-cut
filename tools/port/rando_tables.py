#!/usr/bin/env python3
"""The randomizer's tables checked against the game's own map sources, line by line (docs/TESTING.md).

rando_solve plays seeds with the generator's tables (which place is in which region, which regions lead to which, which
doors a shuffle moves), so a wrong line in them fools both. This reads what the rooms' own scripts say instead (every
BeroEntry in rels/*/src, and the room whose script gives each place) and compares:

  1. rooms:   the room a place's item is given in, against the region the logic has it in: a room in two regions, an
              area's odd one out;
  2. ways:    every edge of pc_world.h against the doors: two regions joined by the logic with no door between their
              rooms (the logic would count on a way that isn't there); and every door between two regions with no edge
              (a way in the logic doesn't know);
  3. doors:   pc_doors.h's room doors, ways and rides, and pcGateRegions: the doors exist, lead to each other, their
              rooms are the regions' named, and a way is the only door from its region to the next;
  4. return:  every room has doors all the way back to Rogueport, or its region is inside a one-way trip pc_world.h
              lists (else Mario could be stranded and no guard would ask first).
Not here: what a way asks for (story, locks, blocks, partners: tools/port/rando_proof) and gaps and heights.

    python tools/port/rando_tables.py             # what doesn't agree and isn't explained; exit 1 if anything
    python tools/port/rando_tables.py --all       # with the explained ones
    python tools/port/rando_tables.py --plant     # wrong lines put into each table: each must be found

    python tools/port/rando_tables.py --bare      # the explained ones without the reasons, for a second judgement

Every explained difference has its reason in the tables below, by hand; one that is no longer there fails too."""
import collections
import glob
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rando_facts  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
AP = os.path.join(ROOT, "port", "archipelago")


NOT_A_ROOM = ("aaa", "kpa", "yuu", "jon", "end", "sys", "tit")
# sys.c's evt_start: the title cards, and the room each goes on to (`cards` checks them against it)
CARDS = {"stg_1": ("hei_00", "dokan_2"), "stg_2": ("win_06", "dokan1"), "stg_3": ("tou_20", ""), "stg_4": ("usu_00", "dokan_1"),
         "stg_5": ("muj_20", ""), "stg_6": ("rsh_02", ""), "stg_7": ("bom_00", "dokan"), "stg_8": ("las_00", "w_bero")}
FACTS = None


def script_facts():
    global FACTS
    if FACTS is None:
        FACTS = rando_facts.facts(rando_facts.port_scripts(rando_facts.Game("us")))
    return FACTS


def cards():
    with open(os.path.join(ROOT, "rels", "sys", "src", "sys.c"), encoding="utf-8") as f:
        t = f.read()
    n = {int(a): (b[:6], c) for a, b, c in re.findall(
        r'CASE_EQUAL\((\d)\)\s*CALL\(evt_bero_mapchange, STRING\("(\w+)"\), (?:STRING\("(\w*)"\)|0)\)', t)}
    return [k for k, v in CARDS.items() if n.get(int(k[4:])) != v]


def never(when):
    """a scene that isn't Mario's going about in the open world: Peach's, Bowser's and the ending's"""
    for q in when:
        if q[0] == "entered" and q[2] and q[1] in ("sekai_yami1", "sekai_yami2", "minnnanokoe", "epilogue2"):
            return True
        if q[0] == "story" and q[1] == "EQUAL" and q[2] in (400, 402):
            return True
    return False


def plain_world(t):
    return re.sub(r"//[^\n]*", "", t)


def read(name):
    with open(os.path.join(AP, name), encoding="utf-8") as f:
        return f.read()


class Tables:
    def __init__(self):
        logic, data, world, doors = read("ttyd_rando_logic.h"), read("ttyd_ap_data.h"), read("pc_world.h"), read("pc_doors.h")
        body = re.search(r"kTtydRandoRegions\[\] = \{(.*?)\n\};", logic, re.S).group(1)
        self.regions = re.findall(r'"((?:[^"\\]|\\.)*)"', body)
        targets = re.search(r"kTtydApTargets\[\] = \{(.*?)\n\};", data, re.S).group(1)
        block = re.search(r"#elif defined\(VERSION_G8ME01\)(.*?)#e(?:lse|lif|ndif)", targets, re.S)
        rows = re.findall(r'^\s*\{"([^"]*)", "([^"]*)", ', block.group(1) if block else targets, re.M)
        self.shelves = {r[0] for r in rows}
        self.places = {}
        locs = re.search(r"kTtydApLocations\[\] = \{(.*?)\n\};", data, re.S).group(1)
        for i, name, first, count in re.findall(
                r'^\s*\{(\d+), "((?:[^"\\]|\\.)*)", -?\d+, -?\d+, -?\d+, -?\d+, (\d+), (\d+), -?\d+', locs, re.M):
            self.places[int(i)] = [name.replace('\\"', '"'), None, [r[0] for r in rows[int(first):int(first) + int(count)]]]
        body = re.search(r"kTtydRandoLocations\[\] = \{(.*?)\n\};", logic, re.S).group(1)
        for i, region in re.findall(r"^\s*\{(\d+), -?\d+, (\d+), ", body, re.M):
            if int(i) in self.places:
                self.places[int(i)][1] = self.regions[int(region)]
        plain = re.sub(r"//[^\n]*", "", world)
        w = plain[plain.index("static const PcWorld w = {"):plain.index("inline const char* const* pcGateRegions")]
        self.world_regions = re.findall(r'"([^"]+)"', re.search(r"\{\s*3,\s*\{(.*?)\}", w, re.S).group(1))
        named = set(self.regions)
        self.edges = [(a, b) for a, b in re.findall(r'\{"([^"]+)",\s*"([^"]+)",\s*(?:pc|k[A-Z])', w) if a in named and b in named]
        self.gates = re.findall(r'"([^"]+)"', re.search(r"r\[4\] = \{(.*?)\};", plain, re.S).group(1))
        plain = re.sub(r"//[^\n]*", "", doors)
        self.room_doors = re.findall(r'\{\{"(\w+)", "(\w+)"\}, \{"(\w+)", "(\w+)"\}, "([^"]+)", "([^"]+)"\}', plain)
        self.ways = re.findall(r'\{\{"(\w+)", "(\w+)"\}, \{"(\w+)", "(\w+)"\}, "([^"]+)", "([^"]+)",\s*"([^"]+)"\}', plain)
        self.rides = re.findall(r'\{"([^"]+)", "([^"]+)", pc', plain[plain.index("pcRides()"):])
        entry = re.search(r"pcEntryRegions\(\).*?r = \{(.*?)\n  \};", plain_world(world), re.S)  # (rooms the logic has a region of its own for)
        self.entries = [(n, a, b, re.findall(r'"(\w+)"', rooms)) for n, a, b, rooms in re.findall(
            r'\{"([^"]+)", "([^"]+)", "([^"]+)", \{([^}]*)\}\}', entry.group(1))] if entry else []
        self.later = set()
        self.bero, self.how = collections.defaultdict(lambda: collections.defaultdict(set)), {}
        for room, f in script_facts().items():
            a = room[:6]
            for way in f["ways"]:
                b, by = way["to"][:6], way["entrance"]
                if b == "sys_01" and by in CARDS:  # (a chapter's title card: on to its first room)
                    b, by = CARDS[by]
                if b[:3] in NOT_A_ROOM or never(way["when"]):
                    continue
                name = way["door"] or "scene"
                self.bero[a][name].add((way["kind"], b, by))
                self.how.setdefault((a, name, b), way)
            self.bero[a]
            # the doors a script shuts, hides or turns elsewhere until something is done: not there on the first visit
            opens = {(s["name"], s["by"][-1]) for s in f["shuts"] if s["what"] == "on" or s.get("on")}
            for s in f["shuts"]:
                if (s["name"], s["by"][-1]) in opens:
                    continue  # (shut and opened again by one scene)
                until = [q for q in s["when"] if q[0] == "flag" and not q[2] or q[0] == "story" and q[1] in ("LESS", "LESS_OR_EQUAL")]
                if any(q[0] == "story" and (q[1] in ("EQUAL", "GREATER", "GREATER_OR_EQUAL")) or q[0] == "flag" and q[2] for q in s["when"]):
                    continue  # (only for a stretch later in the story: "can he leave" asks for every step)
                if until and (s["what"] in ("off", "table") or s["what"] == "wall" and not s.get("on")):
                    who = re.sub(r"^a_", "", s["name"].lower())
                    for door in self.bero[a]:
                        if door.lower() == who or who == "dokan" and door.lower().startswith("dokan"):
                            self.later.add((a, door))
        self.trips = []
        for m in re.finditer(r'\{"([^"]+)", \{((?:"[^"]+"(?:, )?)+)\},', w):
            self.trips.append((m.group(1), re.findall(r'"([^"]+)"', m.group(2))))
        self.rooms = self.room_regions()
        # the classic randomizer's (and the apworld's) edges, with the rooms as it counts them
        body = re.search(r"kTtydRandoEdges\[\] = \{(.*?)\n\};", logic, re.S).group(1)
        self.classic = [(self.regions[int(a)], self.regions[int(b)]) for a, b in re.findall(r"^\s*\{(\d+), (\d+), ", body, re.M)]
        self.classic_rooms = self.room_regions(())

    def room_regions(self, entries=None):
        """{room: regions}: from the places given there; a room without one by its area, else by its neighbours"""
        out = collections.defaultdict(set)
        for name, region, targets in self.places.values():
            for m in {x[:6] for x in targets if x[6:8] == "::"}:
                out[m].add(region)
        for _, _, to, ms in self.entries if entries is None else entries:  # (rooms on a way between areas, regions of their own to the logic: past the way)
            for m in ms:
                out[m] = {to}
        area = collections.defaultdict(set)
        for m, r in out.items():
            area[m[:3]] |= r
        left = [m for m in self.bero if m not in out]
        for m in list(left):
            if m in ROOM_OF:
                out[m] = {ROOM_OF[m]}
            elif len(area[m[:3]]) == 1:
                out[m] = set(area[m[:3]])
        for m in left:
            if m not in out:
                near = [frozenset(out[b]) for b in self.leads(m) if b in out]
                if near and len(set(near)) == 1 and len(near[0]) == 1:
                    out[m] = set(near[0])
        return out

    def leads(self, room):
        return {b for s in self.bero.get(room, {}).values() for _, b, _ in s if b != room}


# rooms where nothing is given, in an area of several regions: the region a way there belongs to
ROOM_OF = {
    "las_00": "Palace of Shadow", "las_09": "Palace of Shadow", "las_10": "Palace of Shadow",  # (before las_19, the tower's end)
    "pik_02": "Poshley Heights", "tik_08": "Rogueport Sewers Westside",  # (tik_07's north door, over the gap)
    "muj_10": "Pirate's Grotto", "muj_20": "Keelhaul Key",  # (the grotto's harbor; the ship at sea)
}
# rooms that are no place on Mario's way
NO_ROOM = {"gor_11": "the ending", "gor_12": "the ending", "muj_21": "the ending", "hei_bt": "a battle's stage",
           "gon_bt": "a battle's stage", "gor_10": "the prologue's bunk"}

# (region, region): an edge no door shows: (the regions it goes through, each step a door this checks; why)
WITHOUT_DOOR = {
    ("Menu", "Rogueport"): ((), "the start of the file, not a door: Mario stands in Rogueport after the prologue"),
    ("Rogueport", "Rogueport Sewers Westside"): (
        ("Rogueport (Westside)",), "the apworld's one edge for several ways round: over the west side (gor_03 to tik_07), or by "
        "the sewers' own doors (tik_01 to tik_12, tik_16 to tik_17); its rule is any of theirs"),
    ("Rogueport", "Rogueport Sewers Westside Ground"): (
        ("Rogueport (Westside)",), "as the one above, to tik_07's floor"),
    ("Rogueport Sewers Westside Ground", "Twilight Town"): (
        ("Rogueport Sewers Westside",), "tik_07 is both regions (its floor and its walkway): up to the walkway by a spin jump, "
        "then tik_08's pipe"),
    ("Rogueport Sewers", "Poshley Heights"): (
        ("Rogueport Sewers Westside",), "tik_16's west doors to tik_17 and its pipe; what tik_17 asks for is the edge's rule"),
    ("Rogueport", "Palace of Shadow"): (("Rogueport Sewers",), "classic: down to the Thousand-Year Door in tik_05, counted from Rogueport"),
    ("Rogueport", "Fahr Outpost"): (("Rogueport (Westside)", "Rogueport Sewers Westside"), "classic: tik_07's pipe, from Rogueport"),
    ("Rogueport Sewers", "Keelhaul Key"): (("Rogueport Sewers Westside",), "classic: tik_17's pipe to muj_02, by its switch (flag "
                                           "1349), through tik_16"),
    ("Palace of Shadow (Post-Riddle Tower)", "Shadow Queen"): (
        (), "the last battle, in las_28 and las_29: the logic's word for having won, not a room"),
}

BACK = "the way back of an edge the logic has: regions once open stay open, so it never needs this one"
# (region, region): what doors and scenes do that the logic has no edge for: it only knows less than the game allows, so
# no item is ever placed counting on it. Whether Mario can be shut in by it is another question (`return`, and "can he
# leave" from the scripts)
NOT_IN_LOGIC = {
    ("Boggly Woods", "Rogueport Sewers"): BACK + "; mri_00's pipe is there only once tik_16's switch was pressed (flag 1345)",
    ("Great Tree", "Rogueport Sewers"): "mri_00 is the far side of the way to the Great Tree; its pipe to tik_16 is there only once "
        "tik_16's switch was pressed (flag 1345)",
    ("Rogueport Sewers", "Great Tree"): "the same pipe the other way: one more way to mri_00 the logic doesn't count; it leads back too",
    ("Twilight Trail", "Twilight Town"): BACK + "; Doopliss's ambush in gra_00 (story 202 to 209) throws Mario out by the same door, "
        "and with the gate's way moved that is turned round with it (portOpenDoorLead: the same room, target and entrance)",
    ("Creepy Steeple", "Twilight Trail"): BACK + "; also the Boos' throw-out (a pair the shuffle turns round too)",
    ("Creepy Steeple", "Twilight Town"): "the scene after Doopliss's first battle (story 201), on to gra_06 at once. With the ways "
        "mixed that shut Mario in without the Tube Curse: cured in 0.7.1",
    ("Twilight Town", "Rogueport Sewers Westside"): BACK,
    ("Poshley Heights", "X-Naut Fortress"): "pik_02's door as Mario leaves with the Garnet Star (story 338, 339): Peach's interlude",
    ("Palace of Shadow", "Rogueport Sewers"): BACK,
    ("Palace of Shadow (Post-Riddle Tower)", "Palace of Shadow"): BACK + " (inside the palace, las_19 to las_10)",
    ("Fahr Outpost", "Rogueport Sewers Westside"): BACK,
    ("Fahr Outpost", "Rogueport Sewers Westside Ground"): BACK + " (tik_07 is both regions)",
    ("Glitzville", "Rogueport (Westside)"): BACK + ": the blimp home, whatever the story",
    ("Great Tree", "Boggly Woods"): BACK,
    ("Hooktail's Castle", "Petal Meadows (Left)"): BACK,
    ("Keelhaul Key", "Rogueport"): BACK + ": the ship home, from story 267; before that the trip's own check keeps Mario from "
        "sailing unprepared (pc_world.h's trips)",
    ("Keelhaul Key", "Rogueport Sewers Westside"): "muj_02's pipe, there only once tik_17's switch was pressed (flag 1349)",
    ("Rogueport Sewers Westside", "Keelhaul Key"): "tik_17's pipe to muj_02, by its switch (flag 1349): an early way in the logic "
        "doesn't count; the same pipe leads back",
    ("Petal Meadows (Left)", "Rogueport Sewers"): BACK,
    ("Petal Meadows (Right)", "Rogueport Sewers"): "nok_01's pipe, there only once tik_16's switch was pressed (flag 1346)",
    ("Rogueport Sewers", "Petal Meadows (Right)"): "tik_16's pipe to nok_01, by its switch (flag 1346). The apworld has this edge, "
        "pc_world.h doesn't: the open world counts on less; the same pipe leads back",
    ("Pirate's Grotto", "Keelhaul Key"): BACK,
    ("Pit of 100 Trials", "Rogueport Sewers"): "the pit isn't among the open world's regions: nothing is placed there",
    ("Pit of 100 Trials", "Rogueport Sewers Westside Ground"): "as above: tik_06's pipe to tik_18",
    ("Rogueport Sewers", "Pit of 100 Trials"): "as above: tik_05 to tik_06",
    ("Rogueport Sewers Westside Ground", "Pit of 100 Trials"): "as above: tik_18's pipe",
    ("Poshley Heights", "Rogueport Sewers Westside"): BACK + "; pik_01's pipe is there only once tik_17's switch was pressed (flag "
        "1348): with the ways mixed Mario came another way and was shut in, cured in 0.7.1",
    ("Rogueport Sewers Westside", "Poshley Heights"): "the edge Rogueport Sewers to Poshley Heights is this pipe (tik_17)",
    ("Riverside Station", "Excess Express"): BACK,
    ("Excess Express", "Rogueport (Westside)"): BACK + ": the ride home's end (rsh_01's second script, flag 3461), from story 339 on",
    ("Riverside Station", "Rogueport (Westside)"): "the train's ride home past the station (hom_10), after chapter 6",
    ("Rogueport (Westside)", "Rogueport"): BACK,
    ("Rogueport (Westside)", "Rogueport Sewers Westside Ground"): "gor_03's pipe and gutter come out in tik_07, both regions: the "
        "logic has the walkway, and the floor by its own edge from Rogueport",
    ("Rogueport Sewers", "Rogueport"): BACK,
    ("Rogueport Sewers", "Rogueport Sewers Westside"): "tik_01 to tik_12 and tik_16 to tik_17: in the edge from Rogueport",
    ("Rogueport Sewers", "Rogueport Sewers Westside Ground"): "tik_00 to tik_07 and tik_15 to tik_20: in the edge from Rogueport",
    ("Rogueport Sewers Westside", "Rogueport (Westside)"): BACK,
    ("Rogueport Sewers Westside", "Rogueport Sewers"): BACK,
    ("Rogueport Sewers Westside", "Rogueport Sewers Westside Ground"): "down to the floor: in the edge from Rogueport",
    ("Rogueport Sewers Westside Ground", "Rogueport Sewers"): BACK,
    ("Rogueport Sewers Westside Ground", "Rogueport Sewers Westside"): "tik_18 to tik_17: in the edge from Rogueport",
    ("Rogueport Sewers", "X-Naut Fortress"): "tik_00's teleporter, in the fourth house: its door opens from outside only once Mario came out of "
        "it (flag 1327, tik_00.c's evt_door_stg7_open), or from the end of chapter 7 on: the logic counts the cannon only",
    ("Rogueport Sewers Westside", "X-Naut Fortress"): "as above (tik_00 is both regions)",
    ("X-Naut Fortress", "Rogueport Sewers"): "the teleporter back, and the way out once the fortress is done: the trip's end",
    ("X-Naut Fortress", "Rogueport Sewers Westside"): "as above (tik_00 is both regions)",
}
# regions that share a room with no edge between them
TWO_REGIONS = {
    ("Excess Express", "Poshley Heights"): "pik_00 has one place of the train's: the ring's 30 Coins, paid there when they weren't on "
        "the train; the way there is the edge from Riverside Station",
    ("Rogueport Sewers", "Rogueport Sewers Westside"): "tik_00, the underground town: its east half by tik_01, its west half by tik_07; "
        "both are edges from Rogueport",
    ("Rogueport Sewers Westside", "Rogueport Sewers Westside Ground"): "tik_07's walkway and its floor: both are edges from Rogueport",
}
# the same for the classic randomizer's edges only
NOT_IN_CLASSIC = {
    ("Rogueport Sewers", "Palace of Shadow"): "the Thousand-Year Door (tik_05): the edge from Rogueport is this one",
    ("Rogueport Sewers Westside", "Fahr Outpost"): "tik_07's pipe behind the Ultra Hammer stone: the edge from Rogueport is this one",
    ("Rogueport Sewers Westside Ground", "Fahr Outpost"): "as above (tik_07 is both regions)",
}
# (in WITHOUT_DOOR for the classic edges alone)
CLASSIC_ONLY = {("Rogueport", "Palace of Shadow"), ("Rogueport", "Fahr Outpost"), ("Rogueport Sewers", "Keelhaul Key")}
# scenes that are Peach's, Bowser's or a Crystal Star's, by the names of the scripts they run from
INTERLUDE = re.compile(r"koopa|peach|starstone|^gra00_2witch|^dai3_beat_back$")

# (room, door, room): every way from outside into a one-way trip (pc_world.h's trips), and who asks there whether it can be
# finished (portEvtOpenTripReady: "asked", looked for in that room's file) or why nobody has to
INTO_TRIP = {
    ("pik_00", "n_bero", "rsh_01"): "asked",  # (the platform's door: portEvtOpenStationDoor)
    ("gor_00", "scene", "muj_20"): "asked",  # (Flavio's departure)
    ("gor_04", "scene", "rsh_02"): "asked",  # (the attendant)
    ("bom_01", "scene", "moo_03"): "asked",  # (the mayor's cannon)
    ("gor_00", "scene", "muj_00"): "Cortez's ferry: he is at the harbor only once chapter 5 is done, and sails both ways",
    ("tik_17", "dokan_2", "muj_02"): "the pipe the switch in tik_17 raises: it stands on both sides, so he goes back by it",
    ("gor_04", "n_bero", "rsh_01"): "open only with the train standing there from Poshley (entered as resha_return, or flag 3578 set): "
                                    "the first ride is over, and rsh_01's door back is open from story 333 on",
    ("pik_00", "scene", "rsh_01"): "the train's own arrival (entered as resha): the trip is going on",
    ("pik_00", "scene", "rsh_02"): "the arrival too; and the ride home with the ticket, from story 339 on: the first ride is over",
    ("tik_00", "scene", "aji_07"): "the teleporter's house opens only once he came home by it (flag 1327), or once chapter 7 is done",
    ("pik_02", "s_bero", "aji_10"): "Peach's interlude after the Garnet Star (story 338, 339)",
}
# pik_00 belongs to Poshley here: it has a place of the train's, but he stands on the platform
TRIP_ROOM = {"pik_00": "Poshley Heights"}

# (region, region): (what the ways there ask for in the scripts: story steps, flags, items; and how the edge's rule, or the
# open world itself, answers each). A way that asks for something else than is judged here is a difference
FAHR = (("story GREATER_OR_EQUAL 349", "story LESS 352"), "the pipe's first scene: it hides the way out and puts it back itself; chapter 7 "
        "starts at 351 in the open world")
ASKS = {
    ("Rogueport", "Rogueport (Westside)"): (("flag 1187 0", "flag 1188 0"), "Zess T.'s gate until she has her lens: kLens, or the "
        "ways round through the sewers"),
    ("Rogueport Sewers", "Petal Meadows (Left)"): (("story LESS 23",), "the pipe's first scene hides the way out and puts it back"),
    ("Rogueport Sewers", "Boggly Woods"): (("flag 1345 0",), "tik_16's pipe to mri_00, by its switch: a second way (classic counts "
        "mri_00 to the woods); the edge is tik_03's pipe, which asks nothing itself"),
    ("Boggly Woods", "Great Tree"): (("story LESS_OR_EQUAL 87",), "mri_00's door opens in Flurrie's scene (87 to 88): the rule asks for "
        "Flurrie and her place"),
    ("Rogueport (Westside)", "Glitzville"): (("story GREATER_OR_EQUAL 127", "story LESS 127"), "only where the blimp lands; the "
        "attendant asks for the Blimp Ticket in his own talk, and the rule has it"),
    ("Rogueport Sewers Westside", "Twilight Town"): (("story GREATER_OR_EQUAL 176", "story LESS 178", "story LESS_OR_EQUAL 175"),
        "Darkly's scenes at the pipe hide the way out and put it back; chapter 4 starts at 176 in the open world"),
    ("Twilight Town", "Twilight Trail"): (("flag 1925 1", "story EQUAL 180", "story LESS 181"), "the gatekeeper leaves once Mario spoke "
        "to him, the mayor and the shopkeeper: all in the town, nothing to hold. The Tube in the rule is for gra_02"),
    ("Twilight Trail", "Creepy Steeple"): (("flag 2227 1",), "only after the Boos carried Mario out (jin_00): the scene of his landing"),
    ("Rogueport", "Keelhaul Key"): (("story EQUAL 228", "story GREATER_OR_EQUAL 227", "story NOT_EQUAL 223", "story NOT_EQUAL 224"),
        "chapter 5's story at the harbor, begun by the Old Letter in hand (harborIsChapter5): the rule has the letter; Flavio's steps "
        "to 228 are talks in Rogueport"),
    ("Keelhaul Key", "Pirate's Grotto"): (("story LESS 242",), "Skull Rock's wall until the Skull Gem is set: the rule has the gem"),
    ("Rogueport (Westside)", "Excess Express"): (("flag 3578 0", "flag 3578 1", "item 53 1", "story LESS 282"), "the Train Ticket "
        "(53) in hand, as the rule asks; the platform's own door only while the train from Poshley stands there"),
    ("Excess Express", "Riverside Station"): (("flag 3444 1", "flag 3461 1", "flag 3579 0", "flag 3579 1", "flag 3580 0", "flag 3581 0",
        "story GREATER_OR_EQUAL 339", "story LESS 339"), "before 339 the train stops there in Zip Toad's scene (the rule's list); later "
        "rides stop by themselves"),
    ("Riverside Station", "Poshley Heights"): (("flag 3578 0",), "the ride there, not the ride home"),
    ("Rogueport Sewers Westside", "Fahr Outpost"): FAHR,
    ("Rogueport Sewers Westside Ground", "Fahr Outpost"): FAHR,
    ("Fahr Outpost", "X-Naut Fortress"): (("story LESS 357",), "the cannon is that one scene: the rule asks for Goldbob's go-ahead (355) "
        "and Bobbery"),
    ("Rogueport Sewers", "Palace of Shadow"): (("story EQUAL 15", "story EQUAL 380", "story GREATER_OR_EQUAL 378",
        "story GREATER_OR_EQUAL 380", "story LESS 380", "story LESS_OR_EQUAL 379", "story NOT_EQUAL 119", "story NOT_EQUAL 15",
        "story NOT_EQUAL 173", "story NOT_EQUAL 220", "story NOT_EQUAL 270", "story NOT_EQUAL 346", "story NOT_EQUAL 63"), "the Thousand-Year "
        "Door from the pedestal's scene (378) on: chapter 8's story, begun with the goal's Crystal Stars (doorIsChapter8); the other "
        "steps are the map's scenes after each chapter, which the way there passes"),
    ("Palace of Shadow", "Palace of Shadow (Post-Riddle Tower)"): (("flag 4331 0", "item 37 1", "story LESS 389"), "the tower's eight "
        "locks, a Palace Key (Tower) each: the rule has eight"),
    ("Rogueport Sewers", "Petal Meadows (Right)"): (("flag 1346 0",), "classic: tik_16's pipe, by its switch (a spin jump)"),
}

# (room, list by name): shop lists that aren't the shuffled shelves'
SHOP_LISTS = {
    ("gor_01", r"goods_luigi\d"): "a Super Luigi book in the first shelf's stead, from chapter 4's end on (Rogueport's story): the "
                                  "other five shelves are copied into it from the list with the places as the shop is set up "
                                  "(port_shop_book_shelves), and the book waits while the first shelf's own item is unsold",
}

# rooms with no door way back to Rogueport outside the listed trips, and how Mario gets back
NO_WAY_BACK = {
    "gon_07": "the ceiling trap: w_bero is shut only as its countdown ends, with the game over (item_evt); until "
              "then he walks out by it",
    "gon_13": "reached from gon_07 by the bombed wall, and back the same way (flag 1495 stays set)",
}


def asked(t, e):
    """what the doors and scenes of an edge ask for: the literals of the scripts, once each"""
    out = set()
    for a in t.bero:
        for hit in t.bero[a]:
            for _, b, _ in t.bero[a][hit]:
                x, y = t.classic_rooms, t.classic_rooms
                if e[0] not in x.get(a, ()) or e[1] not in y.get(b, ()) or x[a] & y[b]:
                    if e[0] not in t.rooms.get(a, ()) or e[1] not in t.rooms.get(b, ()) or t.rooms[a] & t.rooms[b]:
                        continue
                if hit == "scene" and any(INTERLUDE.search(n) for n in t.how[(a, hit, b)]["by"]):
                    continue
                rows = [t.how[(a, hit, b)]["when"]]
                for room, f in script_facts().items():
                    if room[:6] == a:
                        for s in f["shuts"]:
                            who = re.sub(r"^a_", "", s["name"].lower())
                            if who == hit.lower() or who == "dokan" and hit.startswith("dokan"):
                                rows.append(s["when"])
                for when in rows:
                    out |= {"%s %s" % (q[0], " ".join(map(str, q[1:]))) for q in when if q[0] in ("story", "flag", "item", "partner")}
    return sorted(out)


def asks(room):
    with open(os.path.join(ROOT, "rels", room[:3], "src", room + ".c"), encoding="utf-8") as f:
        return re.search(r"portEvtOpenTripReady|portEvtOpenStationDoor", f.read()) is not None


def way_check(t, table, rooms, what, bad, used):
    """an edge list against the doors and scenes: {(region, region): [the ways that lead there]}"""
    doors = collections.defaultdict(list)
    for a in sorted(t.bero):
        for hit in sorted(t.bero[a]):
            for _, b, _ in t.bero[a][hit]:
                for x in rooms.get(a, ()):
                    for y in rooms.get(b, ()):
                        if x != y and not (hit == "scene" and any(INTERLUDE.search(n) for n in t.how[(a, hit, b)]["by"])):
                            doors[(x, y)].append("%s.%s -> %s" % (a, hit, b))
    for e in table:
        if e in doors:
            continue
        shared = [m for m, r in rooms.items() if e[0] in r and e[1] in r]
        if shared:
            continue
        if e in WITHOUT_DOOR:
            used.add(e)
            way = (e[0],) + WITHOUT_DOOR[e][0] + (e[1],)
            for x, y in zip(way, way[1:]) if len(way) > 2 else ():
                if (x, y) not in doors and not any(x in r and y in r for r in rooms.values()):
                    bad.append((what, "%s -> %s was said to go by %s, no door does" % (e[0], e[1], y)))
        else:
            bad.append((what, "the logic goes %s -> %s, no door does" % e))
    edges = set(table)
    for e, d in sorted(doors.items()):
        if e in edges:
            continue
        # (a room in both regions: the door is inside one of them)
        d = [x for x in d if not (rooms[x[:6]] & rooms[x[-6:]])]
        if not d:
            continue
        if e in NOT_IN_LOGIC or what == "classic" and e in NOT_IN_CLASSIC:
            used.add(e)
        else:
            bad.append((what, "%s: %s -> %s, not in the logic" % (d[0], e[0], e[1])))
    return doors


def check(t):
    """[(table, line)] of what doesn't agree"""
    bad, used = [], set()
    known = set(t.regions)
    for a, b in t.edges:
        for r in (a, b):
            if r not in known or r not in t.world_regions:
                bad.append(("ways", "an edge with a region the stage doesn't have: %s" % r))
    # 1. rooms
    for m in sorted(t.bero):
        if m not in t.rooms and m not in NO_ROOM:
            bad.append(("rooms", "no region for %s (leads to %s)" % (m, ", ".join(sorted(t.leads(m))))))
    for i, (name, region, targets) in sorted(t.places.items()):
        here = {x[:6] for x in targets if x[6:8] == "::"}
        if not here:
            continue
        # (the regions its room's other places have, or its neighbours': one that none of them shares is a wrong line)
        near = set()
        for m in here:
            for n, (_, other, tg) in t.places.items():
                if n != i and any(x[:3] == m[:3] and x[6:8] == "::" for x in tg):
                    near.add(other)
            for b in t.leads(m):
                near |= t.rooms.get(b, set())
        if near and region not in near:
            bad.append(("rooms", "%s is given in %s, but nothing near there is in %s" % (name, "/".join(sorted(here)), region)))
    # 2. ways: the open world's, and the classic randomizer's
    doors = way_check(t, t.edges, t.rooms, "ways", bad, used)
    way_check(t, t.classic, t.classic_rooms, "classic", bad, used)
    edges = set(t.edges)
    for e in dict.fromkeys(t.edges + t.classic):
        now = asked(t, e)
        if now != sorted(ASKS.get(e, ((), ""))[0]):
            bad.append(("asks", "%s -> %s: not judged as it is now: %s" % (e + (", ".join(now) or "nothing any more",))))
    # 3. doors
    def pair(a, ab, b, bb, what):
        there = any(n == b and nb == bb for _, n, nb in t.bero.get(a, {}).get(ab, ()))
        back = any(n == a and nb == ab for _, n, nb in t.bero.get(b, {}).get(bb, ()))
        if not (there and back):
            bad.append(("doors", "%s: %s.%s and %s.%s don't lead to each other" % (what, a, ab, b, bb)))
    for a, ab, b, bb, region, area in t.room_doors:
        pair(a, ab, b, bb, "room door")
        for m in (a, b):
            if t.rooms.get(m) and region not in t.rooms[m]:
                bad.append(("doors", "room door %s: in %s, not %s" % (m, "/".join(sorted(t.rooms[m])), region)))
    for a, ab, b, bb, x, y, name in t.ways:
        pair(a, ab, b, bb, name)
        if (x, y) not in edges:
            bad.append(("doors", "%s: no edge %s -> %s" % (name, x, y)))
        for m, r in ((a, x), (b, y)):
            if t.rooms.get(m) and r not in t.rooms[m] and (m, r) not in WAY_ROOMS:
                bad.append(("doors", "%s: %s is in %s, not %s" % (name, m, "/".join(sorted(t.rooms[m])), r)))
        others = [d for d in doors.get((x, y), []) if not d.startswith(a + "." + ab + " ") and d[-6:] != a
                  and not (t.rooms[d[:6]] & t.rooms[d[-6:]])]
        if others and (x, y) not in OTHER_DOORS:
            bad.append(("doors", "%s isn't the only door %s -> %s: %s" % (name, x, y, others[0])))
    for x, y in t.rides:
        if (x, y) not in edges:
            bad.append(("doors", "a ride with no edge: %s -> %s" % (x, y)))
    for r, room in zip(t.gates, ("tik_02", "tik_03", "tik_08", "tik_07")):
        if not any(r in t.rooms.get(b, ()) for b in t.leads(room)):
            bad.append(("doors", "the chapter gate %s: no pipe there leads to %s" % (room, r)))
    for m, r in sorted(t.rooms.items()):
        if m not in NO_ROOM:
            for x in sorted(r):
                for y in sorted(r):
                    if x < y and (x, y) in TWO_REGIONS:
                        used.add((x, y))
                    elif x < y and not {(x, y), (y, x)} & edges:
                        bad.append(("ways", "%s is in %s and %s, with no edge between them" % (m, x, y)))
    # shops: every list a shop's script can put on its shelves is one the shuffled shelves are written to
    for path in sorted(glob.glob(os.path.join(ROOT, "rels", "*", "src", "???_??.c"))):
        room = os.path.basename(path)[:-2]
        with open(path, encoding="utf-8") as f:
            text = f.read()
        if room[:3] in NOT_A_ROOM or "CALL(evt_shop_setup" not in text:
            continue
        for name in re.findall(r"^(?:static )?ShopItem (\w+)\[\] = \{", text, re.M):
            if (room + "::" + name) in t.shelves:
                continue
            why = next((w for (r, n), w in SHOP_LISTS.items() if r == room and re.fullmatch(n, name)), None)
            if why is None:
                bad.append(("shops", "%s's %s can be on the shelves, and no shelf's place is written there" % (room, name)))
    # 4. return: by what is there on the first visit
    back = {"gor_01"}
    todo = ["gor_01"]
    into = collections.defaultdict(set)
    for a in t.bero:
        for hit, s in t.bero[a].items():
            for kind, b, _ in s:
                way = t.how[(a, hit, b)]
                if b != a and (a, hit) not in t.later and not (
                        kind == "scene" and (any(q[0] == "story" and q[1] in ("EQUAL", "GREATER", "GREATER_OR_EQUAL") or q[0] == "flag" and q[2] for q in way["when"]) or any(INTERLUDE.search(n) for n in way["by"]))):
                    into[b].add(a)
    while todo:
        for a in into[todo.pop()] - back:
            back.add(a)
            todo.append(a)
    inside = {r for _, rs in t.trips for r in rs}
    lost = collections.defaultdict(list)
    for m in sorted(t.bero):
        if m not in back and m in NO_WAY_BACK:
            used.add(m)
        elif m not in back and m not in NO_ROOM and not (t.rooms.get(m, set()) & inside):
            for r in t.rooms.get(m, {"?"}):
                lost[r].append(m)
    for r, ms in sorted(lost.items()):
        if r in t.world_regions or r == "?":
            bad.append(("return", "%s: no doors back to Rogueport from %s, and no trip lists it" % (r, " ".join(ms))))
    # 5. trips: every way in is asked about
    for _, rs in t.trips:
        within = lambda m: bool(({TRIP_ROOM[m]} if m in TRIP_ROOM else t.rooms.get(m, set())) & set(rs))
        for a in sorted(t.bero):
            if within(a) or a in NO_ROOM:
                continue
            for hit, s in sorted(t.bero[a].items()):
                for _, b, _ in sorted(s):
                    if not within(b) or hit == "scene" and any(INTERLUDE.search(n) for n in t.how[(a, hit, b)]["by"]):
                        continue
                    why = INTO_TRIP.get((a, hit, b))
                    used.add((a, hit, b))
                    if why is None:
                        if (a, hit) not in t.later:
                            bad.append(("trips", "%s.%s -> %s: a one-way trip, and nobody asks there whether it can be finished" % (a, hit, b)))
                    elif why == "asked" and not asks(a):
                        bad.append(("trips", "%s.%s -> %s: %s.c no longer asks whether the trip can be finished" % (a, hit, b, a)))
    for e in WITHOUT_DOOR:
        if e not in edges and e not in CLASSIC_ONLY:
            bad.append(("ways", "the open world's logic no longer goes %s -> %s" % e))
    for table in (WITHOUT_DOOR, NOT_IN_LOGIC, NOT_IN_CLASSIC, TWO_REGIONS, NO_WAY_BACK, INTO_TRIP):
        for k in table:
            if k not in used:
                bad.append(("known", "explained, but no longer there: %s" % (k,)))
    return bad


# a way whose room the places put in another region than the way's own, and why
WAY_ROOMS = {
    ("tik_17", "Rogueport Sewers"): "the way's edge starts one region before (tik_16's doors to tik_17): its rule holds what is "
                                    "needed up to the pipe",
}
# (region, region) with more doors than the way, and why they don't make a second way
OTHER_DOORS = {
    ("Twilight Town", "Twilight Trail"): "the Shadow Sirens' scene in usu_00 (story 201 to 202), once: with the steeple's way moved it "
                                         "leads back to the door he came in by (cured in 0.7.1)",
    ("Twilight Trail", "Creepy Steeple"): "gra_06's well to jin_09 (the cellar): it stays where it is when the door is moved, so Mario "
                                          "can get there by more than the logic counts; the well leads up again",
}


def plant(t):
    """one wrong line in every row of every table, one after the other: [(table, what, found)]"""
    out = []
    clean = set(check(t))

    def judge(table, what):
        out.append((table, what, bool(set(check(t)) - clean)))
    for i, (name, region, targets) in sorted(t.places.items()):
        # (a place filed in a region its room isn't near: the next one in the list that is no neighbour's)
        here = {x[:6] for x in targets if x[6:8] == "::"}
        if not here:
            continue
        near = set().union(*(t.rooms.get(b, set()) for m in here for b in t.leads(m) | {m}))
        area = {r for n, (_, r, tg) in t.places.items() if any(x[:3] in {m[:3] for m in here} for x in tg)}
        wrong = next(r for r in t.world_regions[1:] if r not in near | area)
        t.places[i][1] = wrong
        keep, t.rooms = t.rooms, t.room_regions()
        judge("rooms", "%s in %s" % (name, wrong))
        t.places[i][1], t.rooms = region, keep
    for k, e in enumerate(list(t.edges)):
        del t.edges[k]
        judge("ways", "without %s -> %s" % e)
        far = next(r for r in reversed(t.world_regions) if (e[0], r) not in t.edges and (e[0], r) != e and r != e[0]
                   and (e[0], r) not in WITHOUT_DOOR and (e[0], r) not in NOT_IN_LOGIC)
        t.edges.insert(k, (e[0], far))
        judge("ways", "%s -> %s, not %s" % (e[0], far, e[1]))
        t.edges[k] = e
    for table in ("room_doors", "ways"):
        rows = getattr(t, table)
        for k, r in enumerate(list(rows)):
            other = rows[(k + 1) % len(rows)]
            rows[k] = r[:2] + other[2:4] + r[4:]
            judge("doors", "%s.%s led to %s.%s" % (r[:2] + other[2:4]))
            rows[k] = r[:4] + (other[4] if other[4] != r[4] else "Glitzville",) + r[5:]
            judge("doors", "%s.%s in %s" % (r[:2] + (rows[k][4],)))
            rows[k] = r
    for k, r in enumerate(list(t.rides)):
        t.rides[k] = (r[0], "Fahr Outpost")
        judge("doors", "a ride %s -> Fahr Outpost" % r[0])
        t.rides[k] = r
    for k in range(4):
        keep = list(t.gates)
        t.gates[k], t.gates[(k + 1) % 4] = t.gates[(k + 1) % 4], t.gates[k]
        judge("doors", "chapter gates %d and %d changed about" % (k, (k + 1) % 4))
        t.gates = keep
    for k, r in enumerate(list(t.trips)):
        del t.trips[k]
        judge("return", "without the trip to %s" % r[0])
        t.trips.insert(k, r)
    return out


def main(argv):
    t = Tables()
    if "--plant" in argv:
        out = plant(t)
        for table, what, found in out:
            if not found:
                print("NOT FOUND  %-7s %s" % (table, what))
        n = collections.Counter(x[0] for x in out)
        print("%d wrong lines planted (%s): %d found" % (len(out), ", ".join("%s %d" % x for x in sorted(n.items())),
                                                      sum(x[2] for x in out)))
        return 0 if all(x[2] for x in out) else 1
    if "--asks" in argv:  # (what the scripts ask on each edge now)
        for e in dict.fromkeys(t.edges + t.classic):
            print("%s -> %s: %s" % (e + (", ".join(asked(t, e)) or "nothing",)))
        return 0
    if "--bare" in argv:  # (for a second judgement: the differences without our reasons)
        for d in (WITHOUT_DOOR, NOT_IN_LOGIC, NOT_IN_CLASSIC, TWO_REGIONS, WAY_ROOMS, OTHER_DOORS, INTO_TRIP):
            for k in d:
                print("  ".join(k))
        return 0
    if "--all" in argv:
        for d in (WITHOUT_DOOR, NOT_IN_LOGIC, NOT_IN_CLASSIC, TWO_REGIONS, WAY_ROOMS, OTHER_DOORS, INTO_TRIP):
            for k, why in d.items():
                print("%s: %s" % (" / ".join(k), why[1] if isinstance(why, tuple) else why))
    bad = [("cards", "sys.c's title card %s goes elsewhere" % c) for c in cards()] + check(t)
    for table, line in bad:
        print("%-7s %s" % (table, line))
    print("%d places, %d rooms, %d edges, %d doors of shuffles checked: %d don't agree" % (
        len(t.places), len(t.rooms), len(t.edges), 2 * len(t.room_doors) + 2 * len(t.ways), len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
