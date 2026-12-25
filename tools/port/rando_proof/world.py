"""The rules around the scripts in Paper Cut's open world (port/src/common/open_world_pc.c, written again here): which
chapter's story a room reads, what a write to it keeps, the keys that are one key. The tables come from that file itself
(kMaps, kChapterStart, kChestSteps...); the functions are checked against its text by SOURCE, so a change there stops the
checker until this is read again."""
import hashlib
import re

from interp import STORY, Unknown

# the C functions written again below, by the digest of their text (tools/port/rando_proof/check.py --drift prints them)
FUNCTIONS = ["trackOf", "portOpenStoryGet", "portOpenStorySet", "hubCatchUp", "harborIsChapter5", "doorIsChapter8",
             "stationChapter", "inHunt", "chestStepHere", "portOpenItemAlias", "portOpenPartyJoin", "portOpenPartyLeft",
             "stretchOf", "hubAtRest", "catchUpDue", "wayInFlags"]


def digest(game):
    f = next(x for x in game.shared if x.path.endswith("open_world_pc.c"))
    return {n: hashlib.sha256(re.sub(r"\s+", " ", f.funcs[n][1]).encode()).hexdigest()[:12] for n in FUNCTIONS if n in f.funcs}


class OpenWorld:
    def __init__(self, game):
        self.g = game
        f = next(x for x in game.shared if x.path.endswith("open_world_pc.c"))
        T = {n: v[1] for n, v in f.tables.items()}
        self.maps = [(r[0][1], r[1]) for r in T["kMaps"]]
        self.hunt_maps = [r[1] for r in T.get("kHuntMaps", [])]
        self.start = (T["kChapterStart"] + [0] * 10)[:10]
        self.done = (T["kChapterDone"] + [0] * 10)[:10]
        self.egg_first = self.clefts_open = False
        self.interlude = (T["kInterlude"] + [[0, 0]] * 10)[:10]
        self.stretch_start, self.stretch_rest = T["kStretchStart"], T["kStretchRest"]
        self.chest = [(r[0][1], r[1], r[2], r[3]) for r in T["kChestSteps"]]
        self.way_in = [(r[0][1], r[1], r[2]) for r in T["kWayInFlags"]]
        c = game.consts
        self.c = c
        self.hunt = c["STORY_STG7_02_MAYOR_BOB"]
        self.room_chapter = 0
        self.fixed = {}  # an area on its own: the chapter every shared room reads (gor_04, gor_00, tik_00...)
        self.aliases = {}
        for a, n in ((0x0C, 4), (0x16, 2), (0x26, 8), (0x2E, 3)):
            for k in range(n):
                self.aliases[a + k] = a
        self.many = {0x0C: 4, 0x16: 2, 0x26: 8, 0x2E: 3}

    def begin(self):
        return [self.start[1]] + list(self.start[1:9])

    def alias(self, item):
        return self.aliases.get(item, item)

    def copies(self, item):
        return self.many.get(item, 1)

    def kept(self, item):
        return True

    def track(self, room, story, entered=None):
        for c in range(1, 9):
            a, b = self.interlude[c]
            if a < story[c] < b or (story[c] == a and room.startswith("aji_")):
                if self.fixed.get("chapter", c) == c:
                    return c
        if story[8] == self.c["STORY_STG8_15_GRODUS"] and entered in ("sekai_yami1", "sekai_yami2", "minnnanokoe"):
            return 8
        if story[7] == self.hunt and room in self.hunt_maps:
            return 7
        if room in self.fixed:
            return self.fixed[room]
        if room == "gor_04":
            return 6 if entered in ("resha_return", "n_bero") else 3
        if room == "gor_00":
            return 5 if story[5] > self.start[5] else 0
        if room == "tik_07":
            return 7
        if room in ("tik_00", "tik_05"):
            return 8 if story[8] > self.start[8] else 0
        for p, c in self.maps:
            if room.startswith(p):
                return c
        if room.startswith("sys_"):
            return self.fixed.get("chapter", 0)
        return 0

    def story_get(self, m):
        t = self.track(m.room.name, m.st.story, m.room.entered)
        v = m.st.story[t]
        for room, c, step, flag in self.chest:
            if c == t and room == m.room.name and v >= step:
                if not m.flag(("GSWF", flag)):
                    return step - 1
        return v

    def story_set(self, m, v):
        s = m.st.story
        t = self.track(m.room.name, s, m.room.entered)
        if t == 7 and s[7] == self.hunt and m.room.name in self.hunt_maps and not self.start[7] <= v < self.start[8]:
            t = next((c for p, c in self.maps if m.room.name.startswith(p)), 0)
        if t == 0:
            c = self.c
            if c["STORY_STG1_32_PUNI_ENCOUNTER_2"] <= v < c["STORY_STG1_END_TO_STAGE_2"]:
                v = c["STORY_STG1_END_TO_STAGE_2"]
            k = self.stretch(s[0])
            if v > self.stretch_rest[k] and v > s[0]:
                return
            s[0] = v
            return
        c = self.c
        if t == 4 and s[4] < c["STORY_STG4_13_VIVIAN_JOINS"] and v in (
                c["STORY_STG4_13_03_BREAKING_THE_FLOOR"], c["STORY_STG4_13_04_THE_LETTER_P"]):
            return
        for room, ch, step, flag in self.chest:
            if ch == t and room == m.room.name and v == step and s[t] > v:
                return
        s[t] = v

    # (what open_world_pc.c's softlock fixes change: fixed.py)
    def story_if(self, m, op, story, step):
        return story

    def story_case(self, m, kind, story, step):
        return story

    def given(self, m, place):
        pass

    def item_early(self, m, item):
        return False

    def on_enter(self, room, entered, st, t):
        return st

    def late(self, st, room):
        """places that come to Mario by themselves in a room: [(name, place)]"""
        return ()

    def lecture(self, m, partner):
        """a partner's joining scene: its place's item instead (portOpenChildScript)"""
        return False

    def stretch(self, raw):
        k = 0
        while k + 1 < len(self.stretch_start) and raw >= self.stretch_start[k + 1]:
            k += 1
        return k

    def call(self, m, f, n, a, lw, line):
        """the port's own script functions; False: not one of them"""
        if n == "portEvtOpenWorld":
            m.put(f, a[0], 1, lw, line)
        elif n == "portEvtOpenRoomChapter":
            pass
        elif n == "portEvtOpenTripReady":
            t = m.val(f, a[0], lw, line)
            m.notes.append(("asks trip", t))
            m.put(f, a[1], 1, lw, line)
        elif n == "portEvtOpenChest":
            m.put(f, a[1], 0, lw, line)
        elif n in ("portEvtGlitzPass", "portEvtSceneSkip", "portEvtSceneSeen", "portEvtTutorialSkip", "portEvtQuickStart",
                   "portEvtDirectorsCutOn", "portEvtJpBadEnding", "portEvtQolOn", "portEvtBunkOn", "portEvtRemakeOn",
                   "portEvtHostsOwn", "portEvtApOfficeOpen"):  # (the last: an Archipelago file only, number 16)
            for x in a:
                if isinstance(x, list) and x[0] == "LW":
                    m.put(f, x, 0, lw, line)
        else:
            return False
        return True
