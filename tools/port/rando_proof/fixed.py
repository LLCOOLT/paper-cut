"""The rules open_world_pc.c got with the softlock fixes of 0.7.1: places the story passed that stay,
scenes that wait for their own item, the storage room's own steps, used locks. The tables are read from the C file, so a new
row there is in the model too; the functions are written again here."""
import re

from drive import DriveWorld, State
from scripts import Reader, close

LATE_SCENES = 4  # kLate's column for the scene's own flag


def with_words(st, story, words):
    return State(tuple(story), tuple(sorted(words.items(), key=repr)), st.took, st.used, st.taken, st.party, st.away)


HUNT = ("GSWF_STG7_WHITE_TWILIGHT_HINT", "GSWF_BOM02_GENERAL_WHITE_WOKEN", "GSWF_PIK00_GOLDBOB_CANNON_APPROVAL")


def flags(game):
    """the saved flags these rules read themselves (Slices keeps them though no script asks)"""
    f = next(x for x in game.shared if x.path.endswith("open_world_pc.c"))
    if "kKeyPlaces" not in f.tables:
        return ()
    c = game.consts
    out = {6036, 6079, 6108}
    out |= {r[-1] for n in ("kKeyPlaces", "kLocks") for r in f.tables[n][1] if isinstance(r[-1], int)}
    out |= {c[n] for n in ("GSWF_TOU04_STORAGE_LOCK_OPEN", "GSWF_TOU06_STAIR_SWITCH_HIT", "GSWF_TOU06_BIG_BLOCK_BROKEN",
                           "GSWF_TOU06_LOCK_OPEN", "GSWF_TOU12_BIG_BLOCK_BROKEN", "GSWF_TOU10_BIG_BLOCK_BROKEN",
                           "GSWF_TOU_IRON_CLEFTS_BEATEN", "GSWF_TOU_MATCH_RESULT_PENDING", "GSWF_TOU_PROMOTION_PENDING",
                           "GSWF_TOU_MAIL1_RECEIVED", "GSWF_USU01_BLACK_CHEST_OPENED", *HUNT)}
    return {("GSWF", n) for n in out} | {("GSW", c["GSW_TOU_IRON_CLEFTS_LOSSES"])}


class FixedWorld(DriveWorld):
    def __init__(self, game, places):
        DriveWorld.__init__(self, game, places)
        f = next(x for x in game.shared if x.path.endswith("open_world_pc.c"))
        c = self.c
        rows = {n: f.tables[n][1] for n in ("kKeyPlaces", "kOnlyUp", "kLocks")}
        kinds = {"KEY_IF_LESS": 0, "KEY_IF_EQUAL": 1, "KEY_CASE_LESS": 2, "KEY_CASE_EQUAL": 3}
        names = {**c, **kinds, "PAPER_TAKEN": 6036, "YOSHI_PLACE": 6079, "SKULL_GEM_PLACE": 6108, "KOOPS_PLACE": 6077,
                 "FLURRIE_PLACE": 6078, "NULL": 0}
        self.n = names

        def num(x):
            return names[x[1]] if isinstance(x, list) else x
        self.key_places = [(r[0][1], num(r[1]), num(r[2]), num(r[3]), num(r[4]), num(r[5])) for r in rows["kKeyPlaces"]]
        self.only_up = [(r[0][1], num(r[1]), num(r[2]), num(r[3])) for r in rows["kOnlyUp"]]
        self.locks = [(r[0][1], num(r[1]), num(r[2]), num(r[3])) for r in rows["kLocks"]]
        body = f.funcs["latePlacesFrame"][1]
        m = re.search(r"kLate\[\]\s*=\s*", body)
        rd = Reader(names)
        self.late_rows = [(r[0][1], num(r[1]), num(r[2]), num(r[3]), num(r[4]), self.by_name[r[6][1]])
                          for r in rd.table(body[m.end():close(body, m.end())]) if num(r[4])]
        self.egg_first, self.clefts_open = False, True  # (what the seed put at the egg is given though it never hatched)
        self.flag_of = {}
        for i, (kind, n, _) in enumerate(places.flag):
            if kind == "GSWF":
                self.flag_of[i] = n
        self.place_of = {n: i for i, n in self.flag_of.items()}

    # --- a place given sets its flag ---
    def given(self, m, place):
        n = self.flag_of.get(place)
        if n is not None and m.real:
            m.st.words[("GSWF", n)] = 1

    def on(self, m, n):
        return bool(m.st.words.get(("GSWF", n), 0))

    # --- the story read ---
    def key_place(self, m, story, step, kind):
        t = self.here(m)
        for room, ch, k, s, _, flag in self.key_places:
            if s != step or k != kind or room != m.room.name or story < step:
                continue
            if self.on(m, flag) or t != ch or story != m.st.story[ch]:
                return story
            return step if kind in (1, 3) else step - 1
        return story

    def story_if(self, m, op, story, step):
        c = self.c
        if op in ("INT_LESS", "INT_EQUAL"):
            if (op == "INT_LESS" and step == c["STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED"] and story < step and m.room.name == "tou_04"
                    and self.here(m) == 3 and self.on(m, c["GSWF_TOU04_STORAGE_LOCK_OPEN"])):
                return step
            return self.key_place(m, story, step, 0 if op == "INT_LESS" else 1)
        if op == "INT_GREATER_OR_EQUAL":
            if (step == c["STORY_STG6_37_ELEVATOR_KEY"] and story < step and m.room.name == "eki_00" and self.here(m) == 6
                    and m.held(c["ITEM_ELEVATOR_KEY_0x1A"]) > 0):
                return step
            if (step == c["STORY_STG4_04_01_PAPER_MAGE_TUBE_MOD"] and story >= step and m.room.name == "usu_01" and self.here(m) == 4
                    and not self.on(m, c["GSWF_USU01_BLACK_CHEST_OPENED"])):
                return step - 1
        return story

    def story_case(self, m, kind, story, step):
        if kind not in ("LESS", "EQUAL"):
            return story
        if (kind == "LESS" and m.room.name == "pik_00" and m.st.story[7] == self.hunt and self.here(m) == 6
                and step in (self.c["STORY_STG6_54_WELCOME_BACK"], self.c["STORY_STG7_02_MAYOR_BOB"])):
            story = m.st.story[7]
        return self.key_place(m, story, step, 2 if kind == "LESS" else 3)

    # --- the storage room ahead of the ranks ---
    def storage_step(self, m):
        c = self.c
        a = c["STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED"]
        s = max(a, a - 1 + m.st.words.get(("W", "storage"), 0))
        if self.on(m, c["GSWF_TOU06_STAIR_SWITCH_HIT"]):
            s = max(s, c["STORY_STG3_20_10_HIDDEN_STAIRWAY"])
        if self.on(m, c["GSWF_TOU06_BIG_BLOCK_BROKEN"]):
            s = max(s, c["STORY_STG3_20_11_HOLE_IN_THE_FLOOR"])
        return s

    def storage_early(self, m):
        c = self.c
        return (m.st.story[3] < c["STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED"] and self.on(m, c["GSWF_TOU04_STORAGE_LOCK_OPEN"])
                and (m.room.name == "tou_06" or m.room.name == "tou_05" and m.room.entered == "fall"))

    def story_get(self, m):
        if self.here(m) == 3 and self.storage_early(m):
            return self.storage_step(m)
        return DriveWorld.story_get(self, m)

    # --- the story written ---
    def story_set(self, m, v):
        c, s, t = self.c, m.st.story, self.here(m)
        if isinstance(v, int) and t == 3:
            a = c["STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED"]
            if a <= v <= c["STORY_STG3_20_12_JOLENES_SECRET"] and (self.storage_early(m) or m.room.name == "tou_04" and v == a
                                                                    and s[3] < c["STORY_STG3_20_06_RAWK_HAWKS_WARNING"]):
                if v > self.storage_step(m):
                    m.st.words[("W", "storage")] = v - (a - 1)
                return
            if m.room.name == "tou_10":
                if v == c["STORY_STG3_20_04_CONFISCATED"] and s[3] < c["STORY_STG3_20_03_THE_YELLOW_BLOCK"]:
                    m.st.words[("GSWF", 6036)] = 1
                    return
                if v == c["STORY_STG3_20_03_THE_YELLOW_BLOCK"] and self.on(m, 6036):
                    v = c["STORY_STG3_20_04_CONFISCATED"]
        if isinstance(v, int) and t > 0:
            keep = False
            for room, ch, _, _, written, flag in self.key_places:
                if written == v and ch == t and room == m.room.name:
                    m.st.words[("GSWF", flag)] = 1
                    keep = True
            for pre, ch, a, b in self.only_up:
                keep = keep or ch == t and a <= v <= b and m.room.name.startswith(pre)
            if keep and s[t] > v:
                return
        DriveWorld.story_set(self, m, v)

    def on_enter(self, room, entered, st, t):
        """lockRoom: a used lock's step is never above the story"""
        c, s, w = self.c, list(st.story), dict(st.words)

        def on(n):
            return w.get(("GSWF", n), 0)
        if s[0] >= c["STORY_STG0_19_BLOOPER_BATTLE"] and s[7] == self.hunt:  # huntRoom: White is found and awake
            w[("GSWF", c[HUNT[0]])] = w[("GSWF", c[HUNT[1]])] = 1
            if on(c[HUNT[2]]):
                s[7] = c["STORY_STG7_03_WHERES_WHITE"]
        for pre, ch, step, flag in self.locks:
            if t == ch and room.startswith(pre) and on(flag) and s[ch] < step:
                s[ch] = step
        if room.startswith("tou_") and t == 3:
            a = c["STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED"]
            if on(c["GSWF_TOU04_STORAGE_LOCK_OPEN"]):
                if s[3] in (c["STORY_STG3_20_06_RAWK_HAWKS_WARNING"], c["STORY_STG3_20_07_STORAGE_KEY"]):
                    s[3] = max(a, a - 1 + w.get(("W", "storage"), 0))
                    if on(c["GSWF_TOU06_STAIR_SWITCH_HIT"]):
                        s[3] = max(s[3], c["STORY_STG3_20_10_HIDDEN_STAIRWAY"])
                    if on(c["GSWF_TOU06_BIG_BLOCK_BROKEN"]):
                        s[3] = max(s[3], c["STORY_STG3_20_11_HOLE_IN_THE_FLOOR"])
                if s[3] >= a:
                    w[("W", "storage")] = max(w.get(("W", "storage"), 0), min(s[3], c["STORY_STG3_20_12_JOLENES_SECRET"]) - (a - 1))
            if s[3] == c["STORY_STG3_20_03_THE_YELLOW_BLOCK"] and on(6036):
                s[3] = c["STORY_STG3_20_04_CONFISCATED"]
            if s[3] < c["STORY_STG3_20_03_THE_YELLOW_BLOCK"]:
                w.pop(("GSWF", c["GSWF_TOU10_BIG_BLOCK_BROKEN"]), None)
            if on(c["GSWF_TOU06_LOCK_OPEN"]) and s[3] in (c["STORY_STG3_20_13_MAJORS_1ST_PL"], c["STORY_STG3_20_14_LOBBY_POSTER"]):
                s[3] = c["STORY_STG3_20_16_FLATTENED" if on(c["GSWF_TOU12_BIG_BLOCK_BROKEN"]) else "STORY_STG3_20_15_UNLOCKING_THE_DOOR"]
        if s == list(st.story) and w == dict(st.words):
            return st
        return with_words(st, s, w)

    # --- items a scene here must not take yet, places that come to Mario ---
    def item_early(self, m, item):
        c, t, s, r = self.c, self.here(m), m.st.story, m.room.name
        if item == c["ITEM_CHUCKOLA_COLA"]:
            return r == "muj_05" and t == 5 and s[5] < c["STORY_STG5_17_WINE_OBTAINED"]
        if item == c["ITEM_AUTOGRAPH"]:
            return r.startswith("rsh_04") and t == 6 and s[6] < c["STORY_STG6_11_OBTAIN_AUTOGRAPH"]
        if item == c["ITEM_SUPERBOMBOMB"]:
            return r == "usu_00" and t == 4 and s[4] < c["STORY_STG4_12_01_SUPERBOMBBOMB_FOUND"]
        if item == c["ITEM_SKULL_GEM"]:
            p = self.place_of[6108]
            own = self.d.items.get(self.d.at.get(p, 0), ("", 0))[1] == item
            return r == "muj_05" and not own and not self.on(m, 6108)
        return False

    def late(self, st, room):
        w, out, c = dict(st.words), [], self.c
        t = self.track_of(room.name, room.entered, st, room.vars.get("chapter", 0))
        for r, ch, past, flag, scene, p in self.late_rows:
            if room.name.startswith(r) and t == ch and st.story[ch] >= past and not w.get(("GSWF", flag)) and not w.get(("GSWF", scene)):
                out.append((r, p))
        if room.name in ("tou_10", "tou_08", "tou_07") and not w.get(("GSWF", 6079)) and (
                w.get(("GSWF", c["GSWF_TOU_IRON_CLEFTS_BEATEN"])) or w.get(("GSW", c["GSW_TOU_IRON_CLEFTS_LOSSES"]))):
            if not w.get(("GSWF", c["GSWF_TOU_MATCH_RESULT_PENDING"])) and not w.get(("GSWF", c["GSWF_TOU_PROMOTION_PENDING"])):
                out.append(("egg", self.place_of[6079]))
        return out

    # --- the port's script functions ---
    def call(self, m, f, n, a, lw, line):
        c, s, t = self.c, m.st.story, self.here(m)
        if n == "portEvtOpenStorageKeyEarly":
            m.put(f, a[0], int(t == 3 and s[3] < c["STORY_STG3_20_13_MAJORS_1ST_PL"]), lw, line)
        elif n == "portEvtOpenYellowBlockEarly":
            m.put(f, a[0], int(t == 3 and s[3] < c["STORY_STG3_20_02_BACK_TO_THE_MINORS"]), lw, line)
        elif n == "portEvtOpenRanksBook":
            major = m.val(f, a[0], lw, line)
            book = 0
            if t == 3 and s[3] < c["STORY_STG3_30_NEW_CHAMPION"]:
                rank = 20 - m.st.words.get(("W", "wins"), 0)
                book = int(rank in (9, 10) and not self.on(m, c["GSWF_TOU_MAIL1_RECEIVED"]) if major else rank >= 11)
            m.put(f, a[1], book, lw, line)
        elif n == "portEvtOpenMoonAgain":
            m.put(f, a[0], int(s[7] >= c["STORY_STG7_26_THE_HIDEOUT_EXPLODES"]), lw, line)
        elif n == "portEvtOpenNamelessMayLeave":
            m.put(f, a[0], int(c["STORY_STG4_11_SUPERBOMBBOMB_LOST"] <= s[4] < c["STORY_STG4_15_02_BACK_TO_NORMAL"]), lw, line)
        elif n in ("portEvtOpenNamelessReady", "portEvtOpenKeepFollower"):
            m.put(f, a[0], 1, lw, line)
        elif n == "portEvtOpenIronClefts":
            pass
        else:
            return DriveWorld.call(self, m, f, n, a, lw, line)
        return True
