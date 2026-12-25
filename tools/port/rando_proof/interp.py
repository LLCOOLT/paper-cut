"""Runs the rooms' scripts (scripts.py) on a model of the game's saved state.

One run of a script is one path through it: every question the state answers is answered, and every other one (where
Mario stands, a random number, a menu's choice, an item the player may or may not have by now) is a choice; outcomes()
gives them all. What a run leaves behind: the state changed, what it set up in the room (doors, pickups, locks, talks:
"bindings"), and where it sent Mario.

What is not modelled is never dropped in silence: `unread` counts, by room, script and line, each thing a run met that it
could not follow."""
import collections
import re

from parts import AWAY

STORY = 0  # GSW(0)
FORK_LIMIT = 4096
LOOP_LIMIT = 3

# C functions of the scripts that write saved state and are followed here
FOLLOWED = {
    "evt_pouch_check_item", "evt_pouch_remove_item", "evt_pouch_add_item", "evt_sub_get_coin", "evt_pouch_party_join",
    "evt_pouch_party_left", "evt_item_entry", "evt_item_delete", "evt_mobj_lock", "evt_mobj_itembox", "evt_bero_mapchange",
    "evt_seq_set_seq", "evt_run_case_evt", "evt_npc_setup", "evt_npc_change_interrupt", "evt_mobj_exec_cancel",
    "evt_mobj_lock_unlock", "evt_bero_overwrite", "evt_shop_setup", "evt_mobj_save_blk", "evt_bero_get_entername",
    "evt_bero_get_info", "evt_sub_get_mapname", "portEvtOpenWorld", "portEvtOpenTripReady", "portEvtOpenChest",
    "portEvtOpenRoomChapter", "evt_win_item_select", "evt_mario_chk_join_party", "evt_mobj_switch_blue",
    "evt_mobj_switch_red", "evt_mobj_lv_blk", "evt_mobj_brick", "evt_mobj_badgeblk", "evt_mobj_powerupblk",
    "evt_mobj_kururing_floor", "evt_mobj_floatswitch_blue", "evt_mobj_floatswitch_red", "evt_mobj_tornadoswitch_blue",
    "evt_mobj_breaking_floor", "evt_mobj_rideswitch_lightblue", "evt_mobj_timerswitch", "evt_mobj_switch_float_blk",
    "evt_mobj_jumpstand_red", "evt_mobj_signboard", "evt_item_get_item", 
}
# ... and those whose writes nothing here reads (play time, the disp of names, the partner's place in the field)
HARMLESS = {
    "evt_sub_save_playtime", "evt_telop_entry", "evt_mario_set_party_pos", "evt_mario_set_party", "evt_mario_hello_party",
    "evt_mario_set_prev_party_pos", "evt_mario_set_prev_party", "evt_mario_hello_exparty_pos", "monosiri_on",
    "evt_pouch_receive_mail", "evt_pouch_open_mail", "unitwin_setmariolevel", "evt_msg_print", "evt_msg_print_party",
    "evt_msg_print_party_add", "starstone_set_alpha", "starstone_get_position", "keijiban_data_alloc", "puni_disp_info_sub",
    "cooking_flag",
}
# a saved flag's argument: set already, the thing isn't there; name -> (flag's place, its scripts' places, its item's)
OBJECTS = {
    "evt_mobj_itembox": (7, (5, 6), 4), "evt_mobj_badgeblk": (6, (5,), 4), "evt_mobj_powerupblk": (5, (), 4),
    "evt_mobj_kururing_floor": (6, (), 5), "evt_mobj_brick": (7, (6,), 4), "evt_mobj_lv_blk": (5, (4,), None),
    "evt_mobj_switch_blue": (6, (5,), None), "evt_mobj_switch_red": (None, (5,), None),
    "evt_mobj_floatswitch_blue": (6, (5,), None), "evt_mobj_floatswitch_red": (None, (5,), None),
    "evt_mobj_tornadoswitch_blue": (6, (5,), None), "evt_mobj_breaking_floor": (6, (5,), None),
    "evt_mobj_rideswitch_lightblue": (6, (4, 5), None), "evt_mobj_timerswitch": (11, (10,), None),
    "evt_mobj_switch_float_blk": (None, (6,), None), "evt_mobj_jumpstand_red": (None, (5,), None),
    "evt_mobj_signboard": (None, (4,), None),
}
NPC_EVENTS = {3: "init", 4: "walks", 5: "talk", 6: "beaten", 7: "sees", 8: "loses", 9: "returns", 10: "hit"}
INTERRUPT = {1: "walks", 2: "sees", 3: "loses", 4: "returns", 5: "hit", 6: "talk", 8: "beaten"}
HOUSES = {"src/event/evt_door.c", "rels/gor/src/gor_door.c"}
# C functions that read or write saved words of their own, here one word: the Glitz Pit's board (how many Mario has
# passed: he starts 20th, a win passes the one above him, a loss lets one by)
READERS = {"evt_tou_get_ranking": ("W", "wins"), "evt_tou_get_next_match": ("W", "wins")}
WRITERS = {"evt_tou_set_ranking_win_lose": ("W", "wins"), "evt_rankingReset": ("W", "wins")}
# shared scripts taken as one step
ACCESS = re.compile(r"evt_(sub_\w+_)?access_entry")
DOORS_ON = {"evt_bero_info_run", "bero_case_entry"}


class Unknown:
    """a value the state doesn't answer; `item`: how many of an item Mario has"""
    __slots__ = ("why", "item")

    def __init__(self, why, item=None):
        self.why, self.item = why, item

    def __repr__(self):
        return f"<{self.why}>"


class Stop(Exception):
    pass


class Return(Exception):
    pass


class Break(Exception):
    pass


class Continue(Exception):
    pass


class Leave(Exception):
    """the map changes: nothing after it runs"""


class Goto(Exception):
    def __init__(self, label):
        self.label = label


class Dropped(Exception):
    """a path the game can't end (a loop never left)"""


class Slices:
    """What of each script matters: the statements that can change the story, an item, a door, a pickup or a saved word
    something else that matters reads. The rest (cameras, poses, lines) is left out, so a run only branches where it
    matters. `tracked`: the saved words that matter, found by going round until nothing new is read."""

    def __init__(self, game, places, rooms=None, extra=()):
        """places: {(file, line): place} the places that count as an end; rooms: the maps looked at (None: all)"""
        self.g, self.places = game, places
        files = {game.inits[r][0].path: game.inits[r][0] for r in (rooms if rooms is not None else game.inits) if r in game.inits}
        self.memo = {}
        self.refusals = set()
        for f in files.values():
            for b in f.scripts.values():
                self.checks(f, b)
        self.hidden = {}
        self.tracked = set(extra) | {("GSW", STORY)}
        self.first_read = {}
        while True:
            self.memo.clear()
            before = len(self.tracked)
            for f in files.values():
                for n in f.scripts:
                    self.matters(f, n)
            if len(self.tracked) == before:
                break
        self.soft = self.one_way() & self.tracked
        self.known = {}  # id of a statement (or a body) -> whether it matters, now that nothing changes any more
        self.free = {}

    def hides(self, f):
        """the people a file's scripts put out of sight (far below the floor) at times: whether they can be talked to is
        then part of the room"""
        if f.path not in self.hidden:
            got = set()

            def walk(b):
                for s in b:
                    if isinstance(s, list) and s:
                        if s[0] == "CALL" and s[2] == ["P", "evt_npc_set_position"] and len(s) > 5 and isinstance(s[3], list) \
                                and s[3][0] == "S" and (s[3][1] == "me" or isinstance(s[5], int) and s[5] <= -900):
                            got.add(s[3][1])
                        walk(s)
            for b in f.scripts.values():
                walk(b)
            got |= {n for r, n in AWAY if r in f.path}
            self.hidden[f.path] = got
        return self.hidden[f.path]

    def one_way(self):
        """the saved flags nothing ever clears: no script, no C function. Such a flag is taken like an item: a path that
        reads it set needs the action that sets it, one that reads it clear needs nothing"""
        sets, clears = set(), set()

        def deep(b):
            for s in b:
                if isinstance(s, list) and s:
                    if s[0] in ("SET_VALUE", "SET_RAW_VALUE") and isinstance(s[2], list) and s[2][0] == "GSWF":
                        (clears if s[3] == 0 or not isinstance(s[3], int) else sets).add(("GSWF", s[2][1] if isinstance(s[2][1], int) else None))
                    elif s[0] in ("ADD", "SUBTRACT", "AND", "OR") and isinstance(s[2], list) and s[2][0] == "GSWF":
                        clears.add(("GSWF", s[2][1] if isinstance(s[2][1], int) else None))
                    elif s[0] == "CALL":
                        for a in s[3:]:
                            if isinstance(a, list) and a and a[0] == "GSWF" and isinstance(a[1], int):
                                (sets if s[2][1] in OBJECTS or s[2][1] in ("evt_item_entry", "evt_mobj_lock") else clears).add(("GSWF", a[1]))
                    deep(s)
        for f in self.g.shared + [x for a in self.g.areas.values() for x in a]:
            for b in f.scripts.values():
                deep(b)
            for _, body in f.funcs.values():
                for m in re.finditer(r"\b_?swClear\s*\(\s*(GSWF_\w+|\d+)", body):
                    n = m.group(1)
                    clears.add(("GSWF", int(n) if n.isdigit() else self.g.consts.get(n)))
        self.cleared_by_number = ("GSWF", None) in clears
        return {k for k in sets if k not in clears and k[1] is not None}

    def has(self, f, s):
        r = self.known.get(id(s))
        if r is None:
            r = self.known[id(s)] = self.block(f, s) if s and isinstance(s[0], list) else bool(s) and self.stmt(f, s)
        return r

    def checks(self, f, b):
        """the statements by which the check of a lock refuses"""
        for s in b:
            if not isinstance(s, list):
                continue
            if s and s[0] == "CALL" and s[2] == ["P", "evt_mobj_lock"] and isinstance(s[9], list) and s[9][0] == "P":
                r = self.g.find(0, f, s[9][1])

                def deep(x):
                    if isinstance(x, list):
                        if x and x[0] == "CALL" and x[2] == ["P", "evt_mobj_exec_cancel"]:
                            self.refusals.add(id(x))
                        for y in x:
                            deep(y)
                deep(r[1] if r else [])
            self.checks(f, s)

    def matters(self, f, name):
        r = self.g.find(0, f, name)
        if r is None:
            return False
        f, body = r
        k = (f.path, name)
        if k in self.memo:
            return self.memo[k]
        self.memo[k] = False  # (a script that calls itself)
        got = self.block(f, body)
        self.memo[k] = got
        return got

    def reads(self, f, s, line):
        """the saved words a condition reads"""
        if isinstance(s, list):
            if s and s[0] in ("GSWF", "GSW"):
                if isinstance(s[1], int) and (s[0], s[1]) not in self.tracked:
                    self.tracked.add((s[0], s[1]))
                    self.first_read[(s[0], s[1])] = f"{f.path}:{line}"
            for x in s:
                self.reads(f, x, line)

    def block(self, f, b):
        got = False
        for s in b:
            if self.stmt(f, s):
                got = True
        if got:  # what is copied into a script's own variables may be asked about there
            for s in b:
                if s[0] in ("SET_VALUE", "ADD", "AND", "OR") and isinstance(s[2], list) and s[2][0] in ("LW", "LF", "GW"):
                    self.reads(f, s[3:], s[1])
                if s[0] == "CALL" and isinstance(s[2], list) and s[2][1] in READERS:
                    self.tracked.add(READERS[s[2][1]])
        return got

    def target(self, a):
        if not isinstance(a, list) or a[0] not in ("GSWF", "GSW"):
            return False
        return not isinstance(a[1], int) or (a[0], a[1]) in self.tracked

    def scripts_in(self, f, a, depth=0):
        """the scripts an argument names, a table's too"""
        if isinstance(a, list) and a and a[0] == "P" and len(a) == 2 and isinstance(a[1], str):
            if self.g.find(0, f, a[1]):
                yield a[1]
            elif depth < 3:
                t = self.g.find(1, f, a[1])
                if t:
                    for x in self.scripts_in(t[0], t[1][1], depth + 1):
                        yield x
        elif isinstance(a, list):
            for x in a:
                for y in self.scripts_in(f, x, depth):
                    yield y

    def stmt(self, f, s):
        op = s[0]
        if op == "IF":
            a, b = self.block(f, s[5]), self.block(f, s[6])
            if a or b:
                self.reads(f, s[3:5], s[1])
                return True
            return False
        if op == "SWITCH":
            got = [self.block(f, c[2]) for c in s[3]]
            if any(got):
                self.reads(f, s[2], s[1])
                for c in s[3]:
                    self.reads(f, c[1], s[1])
                return True
            return False
        if op == "LOOP":
            return self.block(f, s[3])
        if op == "INLINE":
            return self.block(f, s[2])
        if op in ("CALL_CHILD", "SPAWN_EVENT", "SPAWN_EVENT_GET_ID", "RESTART_EVENT"):
            if isinstance(s[2], list) and s[2][0] == "P":
                if s[2][1] == "all_party_lecture":
                    return True
                if ACCESS.fullmatch(s[2][1]):
                    return True  # (its table's scripts: a tree, a bush, a shelf Mario hits)
                if s[2][1] in DOORS_ON or s[2][1].startswith("bero_case_switch"):
                    return True
                return self.matters(f, s[2][1])
            return True
        if op in ("SET_VALUE", "SET_RAW_VALUE", "ADD", "SUBTRACT", "AND", "OR", "AND_RAW", "OR_RAW", "MODULO"):
            return self.target(s[2])
        if op == "CALL":
            if not (isinstance(s[2], list) and s[2][0] == "P"):
                return False
            n = s[2][1]
            if (f.path, s[1]) in self.places:
                return True
            if n.startswith("portEvtOpen") and n != "portEvtOpenWorld":
                return True
            if n == "evt_npc_set_position":
                return isinstance(s[3], list) and s[3][0] == "S" and s[3][1] in self.hides(f)
            if n in READERS:
                self.tracked.add(READERS[n])
                return True
            if n in WRITERS:
                return WRITERS[n] in self.tracked
            if n == "evt_mobj_exec_cancel":  # a lock's check says no; elsewhere (a floating block's switch) it is only motion
                return id(s) in self.refusals
            if n in ("evt_bero_mapchange", "evt_seq_set_seq", "evt_pouch_party_join", "evt_pouch_party_left",
                     "evt_pouch_remove_item", "evt_pouch_add_item", "evt_mobj_lock", "evt_bero_overwrite",
                     "evt_mobj_lock_unlock", "evt_bero_get_info", "evt_mobj_save_blk",
                     "evt_shop_setup", "evt_sub_get_coin"):
                return True
            if n in OBJECTS:
                flag, scripts, item = OBJECTS[n]
                if any(self.target(a) for a in s[3:]):
                    return True
            got = [x for a in s[3:] for x in self.scripts_in(f, a) if self.matters(f, x)]
            if got:
                # the thing's own flag then says whether the script can still run
                for a in s[3:]:
                    if isinstance(a, list) and a[0] == "GSWF":
                        self.reads(f, a, s[1])
                return True
            return any(self.target(a) for a in s[3:] if isinstance(a, list) and a[0] in ("GSWF", "GSW"))
        return False


Binding = collections.namedtuple("Binding", "kind name path script flag item line extra")


class State:
    """saved state: `words` {("GSW"|"GSWF", n): value} without zeros (the story words apart), `story` by track (0 the
    hub's), `took` what the player must have brought by now {item: count}, `used` keys used up, `taken` places taken"""
    __slots__ = ("story", "words", "took", "used", "taken", "party", "away", "_key")

    def __init__(self, story, words=(), took=(), used=(), taken=frozenset(), party=frozenset(), away=frozenset()):
        self.story, self.words = tuple(story), tuple(words)
        self.took, self.used, self.taken = tuple(took), tuple(used), taken
        self.party, self.away = party, away
        self._key = (self.story, self.words, self.took, self.used, self.taken, self.party, self.away)

    def __hash__(self):
        return hash(self._key)

    def __eq__(self, o):
        return self._key == o._key


class Words(dict):
    """words that note which of them a run read, with what they were"""
    __slots__ = ("read", "was")

    def __init__(self, items, read, was):
        dict.__init__(self, items)
        self.read, self.was = read, was

    def get(self, k, d=0):
        if k not in self.read:
            self.read[k] = self.was.get(k, 0)
        return dict.get(self, k, d)


class Work:
    """a State being changed by a run"""

    def __init__(self, st, read=({}, {}, {}), was=({}, {}, {})):
        self.story, self.words = list(st.story), Words(was[0], read[0], was[0])
        self.took, self.used = Words(was[1], read[1], was[1]), Words(was[2], read[2], was[2])
        self.taken, self.party, self.away = set(st.taken), set(st.party), set(st.away)


class Room:
    """what a run finds and leaves in the room: its doors, its bindings and its own variables, gone on leaving"""

    def __init__(self, name, entered):
        self.name, self.entered = name, entered
        self.doors, self.table, self.over = set(), None, {}
        self.things = []
        self.vars = {}

    def copy(self):
        r = Room(self.name, self.entered)
        r.doors, r.table, r.over = set(self.doors), self.table, dict(self.over)
        r.things, r.vars = list(self.things), dict(self.vars)
        return r

    def key(self):
        return (self.name, self.entered, self.table, frozenset(self.doors), frozenset(self.over.items()), frozenset(self.things),
                frozenset((k, v) for k, v in self.vars.items() if isinstance(v, (int, str))))


Outcome = collections.namedtuple("Outcome", "state room goto notes")


class Machine:
    def __init__(self, game, world, places, slices):
        """world: the rules around the scripts (world.py: which story a room reads, the port's own words);
        places: {(file, line): location}"""
        self.g, self.w, self.places, self.sl = game, world, places, slices
        self.top = None  # the thing whose script a drive runs
        self.me = None  # whose script runs (an NPC's: "me")
        self.unread = collections.Counter()
        self.paths = collections.Counter()
        self.asked = collections.Counter()  # what a branch hung on that the state doesn't answer
        self.done = {}
        self.waits, self._way = collections.Counter(), {}
        self.over = collections.Counter()  # scripts with more paths than FORK_LIMIT

    # --- all the paths of one run ---
    def outcomes(self, f, script, st, room, lw=None, after=None, tag=None, own=None):
        """tag: names what is run where it isn't a script alone; the same run on a state that reads the same is not made
        again"""
        was = (dict(st.words), dict(st.took), dict(st.used))
        key = (f.path, script, tag, st.story, st.taken, st.away, st.party, room.key())
        known = self.done.setdefault(key, [])
        for read, outs in known:
            if all(w.get(k, 0) == v for r, w in zip(read, was) for k, v in r.items()):
                return [Outcome(self.change(st, was, o[0]), o[1], o[2], o[3]) for o in outs]
        read = ({}, {}, {})
        outs, seen, prefix, n = [], set(), [], 0
        self.met = set()
        while True:
            self.choices, self.at = prefix, 0
            self.st, self.room, self.notes, self.softs = Work(st, read, was), room.copy(), [], set()
            self.goto, self.cancel, self.lw0, self.stack = None, False, None, []
            self.visits = collections.Counter()
            ok = True
            try:
                if script is not None:
                    self.lw0 = self.run(f, script, dict(lw or {}))
                if after is not None:
                    after(self)
            except Leave:
                pass
            except Dropped:
                ok = False
            n += 1
            if ok:
                s = self.st
                self.settle(st, was, room, own)
                d = (tuple(s.story), frozenset(s.taken), frozenset(s.party), frozenset(s.away)) + tuple(
                    tuple(sorted(((k, v) for k, v in x.items() if w.get(k, 0) != v), key=repr))
                    for x, w in zip((s.words, s.took, s.used), was))
                k = (d, self.room.key(), self.goto, frozenset(self.notes))
                if k not in seen:
                    seen.add(k)
                    outs.append((d, self.room, self.goto, tuple(self.notes)))
            prefix = self.choices[:self.at]
            while prefix and prefix[-1][0] + 1 >= prefix[-1][1]:
                prefix.pop()
            if not prefix:
                break
            if n >= FORK_LIMIT:
                self.over[f"{f.path}:{script or tag}"] += 1
                break
            prefix[-1] = (prefix[-1][0] + 1, prefix[-1][1])
        w = (f.path, script, tag)
        self.paths[w] = max(n, self.paths[w])
        if not outs:
            self.miss(f, 0, f"no path through {script or tag} ends")
        known.append((read, outs))
        return [Outcome(self.change(st, was, o[0]), o[1], o[2], o[3]) for o in outs]

    def settle(self, st, was, room, own):
        """one-way flags set by this run: kept with the state only when the run also moved something that isn't one-way
        (else a state would split for every order of things that don't touch each other). In the room they were set in they
        stay known until Mario leaves, if they changed anything there; what only took itself away is put back"""
        s = self.st
        if not self.softs:
            return
        moved = (tuple(s.story) != st.story or s.taken != set(st.taken) or s.away != set(st.away) or
                 any(w.get(k, 0) != v for x, w in ((s.words, was[0]), (s.used, was[2])) for k, v in x.items()))
        if moved:
            for k in self.softs:
                s.words[k] = 1
                self.room.vars.pop(k, None)
        elif self.goto is None:
            r = self.room.copy()
            for k in self.softs:
                r.vars.pop(k, None)
            if own is not None and own not in r.things:
                r.things.append(own)
            if r.key() == room.key():
                self.room = r

    @staticmethod
    def change(st, was, d):
        x = []
        for w, c in zip(was, d[4:]):
            if c:
                w = dict(w)
                w.update(c)
                x.append(tuple(sorted(((k, v) for k, v in w.items() if v), key=repr)))
            else:
                x.append(None)
        return State(d[0], x[0] if x[0] is not None else st.words, x[1] if x[1] is not None else st.took,
                     x[2] if x[2] is not None else st.used, d[1], d[2], d[3])

    def choose(self, n):
        if self.at < len(self.choices):
            c = self.choices[self.at][0]
        else:
            k = self.here()
            if k in self.met:
                raise Dropped()  # (another path stood at this very choice with everything the same: what follows is known)
            self.met.add(k)
            self.choices.append((0, n))
            c = 0
        self.at += 1
        if self.stack:
            self.stack[-1][3].append(c)
        return c

    def here(self):
        """where a run stands and all it could still look at"""
        def flat(v):
            return ("?", v.why, v.item) if isinstance(v, Unknown) else repr(v) if isinstance(v, list) else v
        at, last = [], None
        for b, i, lw, _ in self.stack:
            at.append((b, i, None if lw is last else frozenset((k, flat(v)) for k, v in lw.items())))
            last = lw
        s = self.st
        return (tuple(at), tuple(self.stack[-1][3]) if self.stack else self.at, tuple(s.story), frozenset(s.words.items()),
                frozenset(s.took.items()), frozenset(s.used.items()), frozenset(s.taken), frozenset(s.party),
                frozenset(s.away), self.room.key(), frozenset((k, flat(v)) for k, v in self.room.vars.items()),
                frozenset(self.notes), self.goto, self.cancel)

    def miss(self, f, line, what):
        self.unread[(self.room.name, f.path, line, what)] += 1

    # --- values ---
    def val(self, f, a, lw, line):
        if isinstance(a, int):
            return a
        if not isinstance(a, list) or not a:
            return Unknown("?")
        k = a[0]
        if k == "S":
            return ("S", a[1])
        if k == "P":
            return ("P", f.path, a[1])
        if k == "F":
            return a[1]
        if k == "?":
            return Unknown(a[1])
        n = self.val(f, a[1], lw, line)
        if not isinstance(n, int):
            return Unknown(f"{k} by number")
        if k in ("LW", "LF"):
            return lw.get((k, n), 0)
        if k in ("GSW", "GSWF"):
            if k == "GSW" and n == STORY:
                return self.w.story_get(self)
            if (k, n) in self.sl.soft:
                return 1 if self.set_here((k, n)) else Unknown("flag", (k, n))
            if (k, n) in self.sl.tracked:
                return self.st.words.get((k, n), 0)
            return Unknown(f"{k}({n})")
        if k in ("LSW", "LSWF", "GW", "GF"):
            return self.room.vars.get((k, n), 0 if k in ("LSW", "LSWF") else Unknown(f"{k}({n})"))
        return Unknown(k)

    def put(self, f, a, v, lw, line):
        if not isinstance(a, list):
            return
        k = a[0]
        n = self.val(f, a[1], lw, line) if len(a) > 1 else None
        if not isinstance(n, int):
            if k in ("GSW", "GSWF"):
                self.miss(f, line, f"writes a {k} by a number not known")
            return
        if k in ("LW", "LF"):
            lw[(k, n)] = v
        elif k in ("GSW", "GSWF"):
            if k == "GSW" and n == STORY:
                if isinstance(v, int):
                    self.w.story_set(self, v)
                else:
                    self.miss(f, line, "writes the story from a value not known")
            elif (k, n) in self.sl.soft:
                self.set_flag((k, n))
            elif (k, n) in self.sl.tracked:
                if isinstance(v, int):
                    self.st.words[(k, n)] = v if k == "GSW" else int(v != 0)
                else:
                    self.miss(f, line, f"writes {k}({n}) from a value not known")
                    self.st.words[(k, n)] = self.choose(2)
        elif k in ("LSW", "LSWF", "GW", "GF"):
            self.room.vars[(k, n)] = v

    def set_here(self, k):
        """a flag known to be set: with a story step that keeps it, in this visit, or needed on the way here"""
        return self.st.words.get(k, 0) or self.room.vars.get(k, 0) or self.st.took.get(k, 0)

    def flag(self, k):
        """whether a flag is set, a choice when it's one-way and nothing says"""
        if k in self.sl.soft:
            return bool(self.set_here(k)) or self.test("INT_EQUAL", Unknown("flag", k), 1)
        return bool(self.st.words.get(k, 0))

    def set_flag(self, k):
        if k in self.sl.soft:
            self.notes.append(("place", k))
            self.softs.add(k)
            self.room.vars[k] = 1
        elif k in self.sl.tracked:
            self.st.words[k] = 1

    def held(self, item):
        return self.st.took.get(item, 0) - self.st.used.get(item, 0)

    def need(self, item, count=1):
        """a path on which Mario has it: brought from elsewhere if this state doesn't have it yet"""
        if self.real:
            if self.held(item) < count:
                raise Dropped()
            return
        while self.held(item) < count:
            if self.st.took.get(item, 0) >= self.w.copies(item):
                raise Dropped()
            self.st.took[item] = self.st.took.get(item, 0) + 1

    def test(self, op, a, b):
        """a comparison, a choice when a side isn't known"""
        if isinstance(a, Unknown) and a.item is not None and isinstance(b, int):
            have = self.held(a.item)
            now = self.compare(op, have, b)
            if self.real:
                return now
            for more in range(have + 1, self.w.copies(a.item) - self.st.used.get(a.item, 0) + 1):
                if self.compare(op, more, b) != now:
                    if self.choose(2):
                        self.need(a.item, more)
                        return not now
                    break
            return now
        if isinstance(a, Unknown) or isinstance(b, Unknown):
            self.asked[(self.room.name, (a if isinstance(a, Unknown) else b).why)] += 1
            return bool(self.choose(2))
        if isinstance(a, tuple) != isinstance(b, tuple):
            # a pointer or text against a number: only "is there one" makes sense
            x = b if isinstance(a, tuple) else a
            if x in (0, -1):
                return op.endswith("NOT_EQUAL") or "GREATER" in op
            return bool(self.choose(2))
        if isinstance(a, tuple):
            eq = a == b
            return eq if op.endswith("EQUAL") and "NOT" not in op else not eq
        return self.compare(op, a, b)

    @staticmethod
    def compare(op, a, b):
        op = op.split("_", 1)[1] if op.split("_")[0] in ("INT", "FLOAT", "STR") else op
        if op == "BITS_SET":
            return (int(a) & int(b)) != 0
        if op == "BITS_CLEAR":
            return (int(a) & int(b)) == 0
        return {"EQUAL": a == b, "NOT_EQUAL": a != b, "LESS": a < b, "GREATER": a > b, "LESS_OR_EQUAL": a <= b,
                "GREATER_OR_EQUAL": a >= b}[op]

    # --- running ---
    def run(self, f, name, lw):
        r = self.g.find(0, f, name)
        if r is None:
            self.miss(f, 0, f"script {name} not found")
            return lw
        f, body = r
        self.visits[("run", f.path, name)] += 1
        if self.visits[("run", f.path, name)] > 40:
            raise Dropped()
        try:
            self.block(f, body, lw)
        except Return:
            pass
        except Goto as x:
            self.miss(f, 0, f"label {x.label} not found")
        except (Break, Continue):
            pass
        return lw

    def block(self, f, b, lw):
        frame = [id(b), 0, lw, []]
        self.stack.append(frame)
        try:
            self.lines(f, b, lw, frame)
        finally:
            self.stack.pop()

    def lines(self, f, b, lw, frame):
        i = 0
        while i < len(b):
            frame[1], frame[3] = i, []
            try:
                self.stmt(f, b[i], lw)
                i += 1
            except Goto as x:
                for j, s in enumerate(b):
                    if s[0] == "LABEL" and s[2] == x.label:
                        self.visits[(f.path, s[1])] += 1
                        if self.visits[(f.path, s[1])] > LOOP_LIMIT:
                            raise Dropped()
                        i = j + 1
                        break
                else:
                    raise

    def stmt(self, f, s, lw):
        op, line = s[0], s[1]
        if op == "IF":
            if not self.sl.has(f, s) and not self.flows(s):
                self.left_out(f, s, lw)
                return
            a, b = self.val(f, s[3], lw, line), self.val(f, s[4], lw, line)
            if s[3] == ["GSW", STORY] and isinstance(a, int) and isinstance(b, int):
                a = self.w.story_if(self, s[2], a, b)
            self.block(f, s[5] if self.test(s[2], a, b) else s[6], lw)
        elif op == "SWITCH":
            if not self.sl.has(f, s) and not self.flows(s):
                self.forget(s, lw)
                return
            self.switch(f, s, lw)
        elif op == "LOOP":
            self.loop(f, s, lw)
        elif op == "INLINE":
            if self.sl.has(f, s):
                b = s[2]
                if any(y[0] == "LOOP" and y[2] == 0 and any(x[0] == "CALL" and x[2][1] == "evt_mario_get_pos" for x in y[3]) for y in b[:3]):
                    # it waits for Mario to come to a spot: that's his to do, not something the room does by itself
                    f.scripts.setdefault(f"inline {line}", b)
                    self.thing(Binding("walks to", f"inline {line}", f.path, f"inline {line}", None, None, line, ()))
                else:
                    self.side(f, s[2], dict(lw))
        elif op == "RETURN":
            raise Return()
        elif op == "GOTO":
            raise Goto(s[2])
        elif op == "BREAK_LOOP":
            raise Break()
        elif op == "CONTINUE_LOOP":
            raise Continue()
        elif op in ("SET_VALUE", "SET_RAW_VALUE", "SET_FLOAT_VALUE"):
            self.put(f, s[2], self.val(f, s[3], lw, line), lw, line)
        elif op in ("ADD", "SUBTRACT", "MULTIPLY", "DIVIDE", "MODULO", "AND", "OR", "AND_RAW", "OR_RAW"):
            if not (isinstance(s[2], list) and s[2][0] in ("GSW", "GSWF") and not self.sl.target(s[2])):
                self.arith(f, op, s, lw, line)
        elif op in ("CALL_CHILD", "SPAWN_EVENT", "SPAWN_EVENT_GET_ID", "RESTART_EVENT"):
            self.child(f, s, lw)
        elif op == "CALL":
            self.call(f, s, lw)
        elif op in ("SET_INT_READ_ADDR", "SET_FLOAT_READ_ADDR"):
            lw["read"] = [self.val(f, s[2], lw, line), 0]
        elif op.startswith("READ_INT") or op.startswith("READ_FLOAT"):
            self.read(f, op, s, lw, line)
        elif op.startswith("PEEK") or op.startswith("GET_") or op == "IS_EVENT_RUNNING" or op.startswith("CONVERT"):
            for a in s[2:]:
                if isinstance(a, list) and a[0] in ("LW", "LF"):
                    self.put(f, a, 0 if op == "IS_EVENT_RUNNING" and a is s[-1] else Unknown(op), lw, line)

    def flows(self, s):
        """whether a branch left out for having nothing that matters can still end the script or a loop"""
        got = self.sl.free.get(id(s))
        if got is not None:
            return got

        def deep(b):
            for x in b:
                if x[0] in ("RETURN", "GOTO", "BREAK_LOOP", "CONTINUE_LOOP"):
                    return True
                if x[0] == "IF" and (deep(x[5]) or deep(x[6])):
                    return True
                if x[0] == "SWITCH" and any(deep(c[2]) for c in x[3]):
                    return True
                if x[0] == "LOOP" and any(y[0] in ("RETURN", "GOTO") for y in x[3]):
                    return True
            return False
        got = self.sl.free[id(s)] = deep([s])
        return got

    def left_out(self, f, s, lw):
        """an IF with nothing in it that matters: what it sets in the script's own variables is still followed when the
        question can be answered (which room this is: LF(0) of the Glitz Pit's terminals)"""
        if any(isinstance(x, list) and x and x[0] in ("GSW", "GSWF") and not self.sl.target(x) for x in s[3:5]):
            return self.forget(s, lw)
        a, b = self.val(f, s[3], lw, s[1]), self.val(f, s[4], lw, s[1])
        if isinstance(a, Unknown) or isinstance(b, Unknown) or isinstance(a, tuple) != isinstance(b, tuple):
            return self.forget(s, lw)
        for x in s[5] if self.test(s[2], a, b) else s[6]:
            if x[0] == "IF":
                self.left_out(f, x, lw)
            elif x[0] == "SET_VALUE" and isinstance(x[2], list) and x[2][0] in ("LW", "LF") and isinstance(x[2][1], int):
                self.put(f, x[2], self.val(f, x[3], lw, x[1]), lw, x[1])
            else:
                self.forget(x, lw)

    def forget(self, s, lw):
        """a branch not run: what it would have set in the script's own variables isn't known any more"""
        def deep(b):
            for x in b:
                if x[0] == "IF":
                    deep(x[5])
                    deep(x[6])
                elif x[0] == "SWITCH":
                    for c in x[3]:
                        deep(c[2])
                elif x[0] == "LOOP":
                    deep(x[3])
                elif x[0] != "INLINE":
                    first = x[3:] if x[0] == "CALL" else x[2:3]
                    for a in first:
                        if isinstance(a, list) and a and a[0] in ("LW", "LF") and isinstance(a[1], int):
                            if x[0] != "CALL" or self.gives(x[2][1]):
                                lw[(a[0], a[1])] = Unknown("a branch left out")
        deep([s])

    def switch(self, f, s, lw):
        v = self.val(f, s[2], lw, s[1])
        unknown = isinstance(v, Unknown) and v.item is None
        cases, i = s[3], 0
        while i < len(cases):
            kind, args, body = cases[i]
            if kind in ("OR_EQUAL", "AND_EQUAL"):
                # a run of them ends with the body the last one has, or falls through to the next kind's own body
                hits, j = False, i
                while j < len(cases) and cases[j][0] == kind:
                    if not unknown and self.test("INT_EQUAL", v, self.val(f, cases[j][1][0], lw, s[1])):
                        hits = True
                    if cases[j][2]:
                        break
                    j += 1
                j = min(j, len(cases) - 1)
                if hits or (unknown and self.choose(2)):
                    self.block(f, cases[j][2], lw)
                    return
                i = j + 1
                continue
            if kind == "DEFAULT":
                yes = True
            elif unknown:
                yes = bool(self.choose(2)) if self.sl.has(f, body) or any(self.flows(x) for x in body) else False
            elif kind == "BETWEEN":
                a, b = (self.val(f, x, lw, s[1]) for x in args)
                yes = self.test("INT_GREATER_OR_EQUAL", v, a) and self.test("INT_LESS_OR_EQUAL", v, b)
            elif kind == "FLAG":
                yes = self.test("INT_BITS_SET", v, self.val(f, args[0], lw, s[1]))
            else:
                b = self.val(f, args[0], lw, s[1])
                at = self.w.story_case(self, kind, v, b) if s[2] == ["GSW", STORY] and isinstance(v, int) and isinstance(b, int) else v
                yes = self.test("INT_" + kind, at, b)
            if yes:
                try:
                    self.block(f, body, lw)
                except Break:
                    raise
                return
            i += 1

    def loop(self, f, s, lw):
        if not self.sl.has(f, s):
            self.forget(s, lw)
            return
        if s[2] == 0:
            way = self.only_way(f, s)
            if way is not None:
                self.forget(s, lw)
                self.waits[f"{f.path}:{s[1]}"] += 1
                raise Goto(way)
        n = self.val(f, s[2], lw, s[1])
        times = n if isinstance(n, int) and n > 0 else 0
        asked = self.at
        for k in range(min(times, 64) if times else LOOP_LIMIT):
            try:
                if times:
                    self.stack[-1][3].append(("round", k))
                self.block(f, s[3], lw)
            except Break:
                return
            except Continue:
                pass
        if not times and self.at != asked:
            raise Dropped()  # (the way out is another choice's path)
        # (nothing was asked: it waits for what another event of the room does, which here has run or runs after it)

    def saves(self, f, a):
        """whether a script (or one it starts) does more than place people"""
        r = self.g.find(0, f, a[1]) if isinstance(a, list) and a[0] == "P" else None
        if not r:
            return True

        def deep(b):
            for x in b:
                if x[0] == "CALL" and x[2][1] in ("evt_npc_set_position", "evt_npc_flag_onoff"):
                    continue
                if x[0] == "IF":
                    if deep(x[5]) or deep(x[6]):
                        return True
                elif x[0] == "SWITCH":
                    if any(deep(c[2]) for c in x[3]):
                        return True
                elif x[0] == "RETURN":
                    continue
                elif self.sl.has(r[0], x):
                    return True
            return False
        return deep(r[1])

    def only_way(self, f, s):
        """an endless loop that touches nothing that matters and is left by one label alone: that label. (It waits for
        people or things to have moved; that they do is taken as given, and the loops are listed in `waits`.)"""
        if id(s) not in self._way:
            labels, other = set(), []

            def deep(b):
                for x in b:
                    if x[0] == "GOTO":
                        labels.add(x[2])
                    elif x[0] in ("RETURN", "LABEL", "BREAK_LOOP", "CONTINUE_LOOP"):
                        other.append(x)
                    elif x[0] == "IF":
                        if any(isinstance(y, list) and y and y[0] in ("GSW", "GSWF") for y in x[3:5]):
                            other.append(x)
                        deep(x[5])
                        deep(x[6])
                    elif x[0] == "LOOP":
                        deep(x[3])
                    elif x[0] == "SPAWN_EVENT" and not self.saves(f, x[2]):
                        pass
                    elif x[0] == "SWITCH" or self.sl.has(f, x):
                        other.append(x)
            deep(s[3])
            self._way[id(s)] = labels.pop() if len(labels) == 1 and not other else None
        return self._way[id(s)]

    def side(self, f, body, lw):
        """an event of its own beside the script: here it runs at once, to its end"""
        try:
            self.block(f, body, lw)
        except (Return, Break, Continue):
            pass
        except Goto as x:
            self.miss(f, 0, f"label {x.label} not found")

    def arith(self, f, op, s, lw, line):
        a, b = self.val(f, s[2], lw, line), self.val(f, s[3], lw, line)
        if isinstance(a, (int, float)) and isinstance(b, (int, float)) and not (op in ("DIVIDE", "MODULO") and b == 0):
            try:
                v = {"ADD": lambda: a + b, "SUBTRACT": lambda: a - b, "MULTIPLY": lambda: a * b,
                     "DIVIDE": lambda: int(a / b), "MODULO": lambda: a % b, "AND": lambda: int(a) & int(b),
                     "AND_RAW": lambda: int(a) & int(b), "OR": lambda: int(a) | int(b), "OR_RAW": lambda: int(a) | int(b)}[op]()
            except (TypeError, ValueError):
                v = Unknown(op)
        else:
            v = Unknown(op)
        self.put(f, s[2], v, lw, line)

    def read(self, f, op, s, lw, line):
        src = lw.get("read")
        flat = None
        if src and isinstance(src[0], tuple) and src[0][0] == "P":
            t = self.table(src[0])
            if t:
                flat = t
        if op.endswith("INDEXED"):
            n = self.val(f, s[3], lw, line)
            v = self.val(flat[0], flat[1][n], lw, line) if flat and isinstance(n, int) and 0 <= n < len(flat[1]) else Unknown(op)
            self.put(f, s[2], v, lw, line)
            return
        for a in s[2:]:
            if flat and src[1] < len(flat[1]):
                self.put(f, a, self.val(flat[0], flat[1][src[1]], lw, line), lw, line)
            else:
                self.put(f, a, Unknown(op), lw, line)
            if src:
                src[1] += 1

    def table(self, p):
        """a table's words, flat: (its file, words)"""
        fs = next((x for x in self.g.shared + [y for a in self.g.areas.values() for y in a] if x.path == p[1]), None)
        t = self.g.find(1, fs, p[2]) if fs else None
        if not t:
            return None
        out = []

        def deep(x):
            if isinstance(x, list) and not (x and isinstance(x[0], str)):
                for y in x:
                    deep(y)
            else:
                out.append(x)
        deep(t[1][1])
        return t[0], out

    def child(self, f, s, lw):
        a = s[2]
        if isinstance(a, list) and a[0] != "P":
            v = self.val(f, a, lw, s[1])
            if isinstance(v, tuple) and v[0] == "P":
                a = ["P", v[2]]
            elif v == 0:
                return
            else:
                self.miss(f, s[1], "runs a script not known")
                return
        name = a[1]
        if name in DOORS_ON:
            self.doors_on(f, name)
            return
        if name == "all_party_lecture" and self.w.lecture(self, lw.get(("LW", 9))):
            return
        if ACCESS.fullmatch(name):
            v = lw.get(("LW", 0))
            if isinstance(v, tuple) and v[0] == "P":
                self.bind_all(fs_of(self.g, v[1]), ["P", v[2]], "hits", s[1])
            else:
                self.miss(f, s[1], "a table of things to hit not known")
            return
        if name in ("bero_case_switch_on", "bero_case_switch_off"):
            self.door_switch(f, lw.get(("LW", 0), 0), name.endswith("_on"), s[1])
            return
        if name.startswith("evt_memcard_save"):
            return  # (the save's own questions: a refused or failed save is asked again, and the scene goes on as it was)
        if name.startswith("bero_play_") or name.startswith("bero_open_door") or name.startswith("bero_close_door"):
            return  # (a door's own animation)
        r = self.g.find(0, f, name)
        if r and r[0].path in HOUSES:
            # a house's door: the scripts its table or the caller's variables name may run
            for v in list(lw.values()):
                if isinstance(v, tuple) and v[0] == "P":
                    self.bind_all(fs_of(self.g, v[1]), ["P", v[2]], "house door", s[1])
            return
        if not self.sl.matters(f, name):
            if s[0] == "CALL_CHILD":
                for k in list(lw):
                    if isinstance(k, tuple) and self.sets(f, name, k):
                        lw[k] = Unknown(f"set by {name}")
            return
        if s[0] == "CALL_CHILD":
            self.run(f, name, lw)
        else:
            self.watch(f, name, dict(lw), s[1])

    def watch(self, f, name, lw, line):
        """an event started beside the script: a watcher (a loop that waits for something not known) becomes a thing that
        may happen while Mario is in the room; any other runs at once"""
        r = self.g.find(0, f, name)
        if any(s[0] == "LOOP" and s[2] == 0 and self.sl.has(r[0], s) for s in r[1]):
            self.thing(Binding("happens", name, r[0].path, name, None, None, line, ()))
            return
        self.run(f, name, lw)

    def sets(self, f, name, k, depth=0):
        r = self.g.find(0, f, name)
        if r is None or depth > 4:
            return True

        def deep(b):
            for x in b:
                if isinstance(x, list):
                    if x and x[0] == "CALL" and self.gives(x[2][1]) and any(a == [k[0], k[1]] for a in x[3:]):
                        return True
                    if x and isinstance(x[0], str) and x[0] not in ("CALL", "IF", "SWITCH", "LOOP", "LW") and len(x) > 2 and x[2] == [k[0], k[1]]:
                        return True
                    if x and x[0] == "CALL_CHILD" and isinstance(x[2], list) and self.sets(r[0], x[2][1], k, depth + 1):
                        return True
                    if deep(x):
                        return True
            return False
        return deep(r[1])

    _gives = {}

    def gives(self, fn):
        """whether a C function writes to its arguments"""
        if fn not in self._gives:
            r = self.g.names[2].get(fn) or next((a[2][fn] for a in self.g.area_names.values() if fn in a[2]), None)
            self._gives[fn] = r is None or bool(re.search(r"evtSet(Value|Float|Number)|lwData\s*\[", r[1][1]))
        return self._gives[fn]

    # --- the room ---
    def thing(self, b):
        if b not in self.room.things:
            self.room.things.append(b)

    def bind(self, f, kind, name, a, line, flag=None, item=None, extra=()):
        if isinstance(a, list) and a and a[0] == "P" and self.g.find(0, f, a[1]) and self.sl.matters(f, a[1]):
            r = self.g.find(0, f, a[1])
            self.thing(Binding(kind, name, r[0].path, a[1], flag, item, line, extra))
            return True
        return False

    def bind_all(self, f, a, kind, line):
        t = self.g.find(1, f, a[1])
        for n in dict.fromkeys(self.sl.scripts_in(f, a)):
            self.bind(t[0] if t else f, kind, a[1], ["P", n], line)

    def doors_on(self, f, how):
        t = self.room.table
        if t is None:
            self.miss(f, 0, "doors without a table")
            return
        if how == "evt_bero_info_run" and self.room.entered is not None:
            for i, e in enumerate(self.entries()):
                if e and e[1] == ("S", self.room.entered) and isinstance(e[2], str) and self.sl.matters(e[0], e[2]):
                    self.run(e[0], e[2], {("LW", 1): i})
        for i, e in enumerate(self.entries()):
            if e:
                self.room.doors.add(i)

    def entries(self):
        """the room's doors: (file, hit name, enter script, exit script, next map, next door)"""
        t = self.room.table
        out = []
        if t is None:
            return out
        fs, name = t
        r = self.g.find(1, fs_of(self.g, fs), name)
        if r is None:
            return out
        for i, e in enumerate(r[1][1]):
            hit = tuple(e[0]) if isinstance(e, list) and e and isinstance(e[0], list) else None
            p = self.room.over.get(i) or self.room.over.get(hit)
            if p:
                q = self.g.find(1, fs_of(self.g, p[1]), p[2])
                e = q[1][1] if q else []
                if e and isinstance(e[0], list) and e[0] and isinstance(e[0][0], list):
                    e = e[0]
            if not isinstance(e, list) or len(e) < 13:
                out.append(None)
                continue
            s = [("S", x[1]) if isinstance(x, list) and x[0] == "S" else x[1] if isinstance(x, list) and x[0] == "P" else x
                 for x in e]
            out.append((r[0], s[0], s[8], s[10], s[11], s[12]) if s[0] else None)
        return out

    def door_switch(self, f, who, on, line):
        es = self.entries() if self.room.table else []
        if isinstance(who, tuple):
            i = next((k for k, e in enumerate(es) if e and e[1] == who), None)
        elif isinstance(who, int) and who < len(es):
            i = who
        else:
            i = None
        if i is None:
            self.miss(f, line, "switches a door not known")
            return
        (self.room.doors.add if on else self.room.doors.discard)(i)

    # --- the C functions ---
    def call(self, f, s, lw):
        line = s[1]
        if not (isinstance(s[2], list) and s[2][0] == "P"):
            self.miss(f, line, "calls a function not known")
            return
        n, args = s[2][1], s[3:]
        place = self.places.get((f.path, line))
        h = getattr(self, "do_" + n, None)
        if h:
            h(f, args, lw, line, place)
            return
        if n in OBJECTS:
            self.object(f, n, args, lw, line, place)
            return
        if self.w.call(self, f, n, args, lw, line):
            return
        if place is not None:
            self.give(place, f, line)
        got = False
        for a in args:
            if isinstance(a, list) and a and a[0] == "P":
                if self.g.find(0, f, a[1]):
                    got |= self.bind(f, n, n, a, line)
                elif self.g.find(1, f, a[1]):
                    self.bind_all(f, a, n, line)
        if self.gives(n):
            for a in args:
                if isinstance(a, list) and a and a[0] in ("LW", "LF"):
                    self.put(f, a, Unknown(f"{n}"), lw, line)
                elif isinstance(a, list) and a and a[0] in ("GSW", "GSWF") and self.sl.target(a):
                    self.miss(f, line, f"{n} may write {a[0]}({a[1]})")
            for k in (0, 1, 2, 3):
                if n.startswith("evt_msg_select") and k == 0:
                    lw[("LW", 0)] = Unknown(n)

    def give(self, place, f, line):
        self.notes.append(("place", place))
        self.w.given(self, place)

    def object(self, f, n, args, lw, line, place):
        flag, scripts, item = OBJECTS[n]
        fl = None
        if flag is not None and flag < len(args) and isinstance(args[flag], list) and args[flag][0] == "GSWF":
            fl = tuple(args[flag])
            if fl in self.sl.tracked and self.set_here(fl):
                return
        name = next((x for x in (self.val(f, x, lw, line) for x in args[:2]) if isinstance(x, tuple)), None)
        model = next((x[1] for x in reversed(args) if isinstance(x, list) and x[0] == "S" and x[1].startswith("MOBJ_")), "")
        ran = [args[i] for i in scripts if i < len(args) and isinstance(args[i], list) and args[i][0] == "P"
               and self.g.find(0, f, args[i][1]) and self.sl.matters(f, args[i][1])]
        if place is None and not ran and (fl is None or fl not in self.sl.tracked):
            return
        r = [self.g.find(0, f, a[1])[0].path + "::" + a[1] for a in ran]
        self.thing(Binding("object", name[1] if isinstance(name, tuple) else n, f.path, tuple(r), fl, place, line, (n, model)))

    def do_evt_item_entry(self, f, a, lw, line, place):
        fl = None
        if isinstance(a[6], list) and a[6][0] == "GSWF":
            n = self.val(f, a[6][1], lw, line)
            fl = ("GSWF", n) if isinstance(n, int) else None
            if fl in self.sl.tracked and self.set_here(fl):
                return
        sc = a[7] if len(a) > 7 and isinstance(a[7], list) and a[7][0] == "P" and self.sl.matters(f, a[7][1]) else None
        if place is None and sc is None and (fl is None or fl not in self.sl.tracked):
            return
        if place is not None and place in self.st.taken:
            return
        name = self.val(f, a[0], lw, line)
        item = self.val(f, a[1], lw, line)
        p = self.g.find(0, f, sc[1])[0].path + "::" + sc[1] if sc else None
        self.thing(Binding("item", name[1] if isinstance(name, tuple) else "?", f.path, (p,) if p else (), fl, place, line,
                           (item if isinstance(item, int) else None,)))

    def do_evt_item_delete(self, f, a, lw, line, place):
        name = self.val(f, a[0], lw, line)
        if isinstance(name, tuple):
            self.room.things = [b for b in self.room.things if not (b.kind == "item" and b.name == name[1])]

    def do_evt_item_get_item(self, f, a, lw, line, place):
        """a scene hands over an item it made"""
        name = self.val(f, a[0], lw, line)
        if isinstance(name, tuple):
            for b in [b for b in self.room.things if b.kind == "item" and b.name == name[1]]:
                self.room.things.remove(b)
                self.take(b)

    def take(self, b):
        """a pickup taken: its place, its flag, its script"""
        if b.item is not None:
            self.give(b.item, None, b.line)
            if (b.script or b.flag is None) and not self.real:
                self.st.taken.add(b.item)
        if b.flag:
            self.set_flag(b.flag)
        for p in b.script:
            path, name = p.split("::")
            self.run(fs_of(self.g, path), name, {})

    def do_evt_mobj_lock(self, f, a, lw, line, place):
        fl = tuple(a[8]) if len(a) > 8 and isinstance(a[8], list) and a[8][0] == "GSWF" else None
        if fl in self.sl.tracked and self.set_here(fl):
            return
        key = self.val(f, a[1], lw, line)
        if isinstance(key, tuple):
            t = self.table(key)
            keys = tuple(x for x in t[1] if isinstance(x, int) and x > 0) if t else ()
        else:
            keys = (key,) if isinstance(key, int) else ()
        if not keys:
            self.miss(f, line, "a lock whose key isn't known")
        name = self.val(f, a[0], lw, line)
        sc = tuple(self.g.find(0, f, x[1])[0].path + "::" + x[1] if isinstance(x, list) and x[0] == "P" and self.g.find(0, f, x[1])
                   else None for x in a[6:8])
        self.thing(Binding("lock", name[1] if isinstance(name, tuple) else "?", f.path, sc, fl, None, line,
                           tuple(sorted({self.w.alias(k) for k in keys}))))

    def do_evt_tou_get_ranking(self, f, a, lw, line, place):
        self.put(f, a[0], 20 - self.st.words.get(("W", "wins"), 0), lw, line)

    def yoshi(self):
        """Yoshi in the party, as tou.c's chk asks. With `w.egg_first` (a dead end stepped over so that a drive gets to its
        end; it is counted by itself) not before the egg's place is taken: with Yoshi there already the egg never hatches"""
        return self.held(("partner", 4)) > 0 and not (self.w.egg_first and not self.w.egg_done())

    def do_chk(self, f, a, lw, line, place):  # (tou.c's: Yoshi in the party)
        if self.real:
            self.put(f, a[0], int(self.yoshi()), lw, line)
        else:
            self.put(f, a[0], Unknown("item", ("partner", 4)), lw, line)

    def do_evt_tou_get_next_match(self, f, a, lw, line, place):
        # the fighter one rank above, whose number is that rank for the ones the scripts ask about (19, 10, 0: tou.c's
        # rankingControll pins them there)
        self.put(f, a[0], max(0, 19 - self.st.words.get(("W", "wins"), 0)), lw, line)

    def do_evt_tou_set_ranking_win_lose(self, f, a, lw, line, place):
        k = ("W", "wins")
        n = self.st.words.get(k, 0)
        lost = self.test("INT_NOT_EQUAL", self.val(f, a[0], lw, line), 0)
        if self.real:
            # the Iron Clefts (10) are beaten only with Yoshi, and the loss to them is what hatches the egg; any other
            # match lost only has to be fought again
            clefts = self.val(f, a[1], lw, line) == 10 and not self.yoshi()
            if lost != clefts and not (clefts and self.w.clefts_open):
                raise Dropped
        self.st.words[k] = max(0, n - 1) if lost else min(20, n + 1)

    def do_evt_rankingReset(self, f, a, lw, line, place):
        self.st.words[("W", "wins")] = 0

    def do_evt_sub_get_system_flag(self, f, a, lw, line, place):
        self.put(f, a[0], 0, lw, line)  # (the kiosk demo's and the debug menu's: off)

    def do_evt_mobj_exec_cancel(self, f, a, lw, line, place):
        self.cancel = True

    def do_evt_run_case_evt(self, f, a, lw, line, place):
        hit = self.val(f, a[2], lw, line)
        self.bind(f, "touches" if a[0] != 0 else "case", hit[1] if isinstance(hit, tuple) else "?", a[4], line,
                  extra=("case", a[0]))
        if len(a) > 5:
            self.put(f, a[5], Unknown("case id"), lw, line)

    def do_evt_exit_case_evt(self, f, a, lw, line, place):  # (the script that ran is done for as long as the room stands)
        if self.top in self.room.things:
            self.room.things.remove(self.top)

    def do_evt_npc_setup(self, f, a, lw, line, place):
        v = self.val(f, a[0], lw, line)
        t = self.g.find(1, fs_of(self.g, v[1]), v[2]) if isinstance(v, tuple) else None
        if not t:
            self.miss(f, line, "people set up from a table not known")
            return
        for row in t[1][1]:
            if not isinstance(row, list) or len(row) < 4 or not isinstance(row[0], list):
                continue
            who = row[0][1]
            if any(n == who and r in f.path for r, n in AWAY):
                self.room.vars[("away", who)] = 1
            for i, ev in NPC_EVENTS.items():
                if i < len(row) and isinstance(row[i], list) and row[i][0] == "P" and self.g.find(0, t[0], row[i][1]):
                    if ev == "init":
                        if self.sl.matters(t[0], row[i][1]):
                            was, self.me = self.me, who
                            self.stood = None
                            self.run(t[0], row[i][1], {})
                            self.me = was
                            if self.stood is None and self.places_me(t[0], row[i][1]):
                                # its init places it at other times and not now: it stays where the room's data has it,
                                # which is on the disc; taken as out of sight (a gap: GAPS, "people")
                                self.room.vars[("away", who)] = 1
                    else:
                        self.bind(t[0], ev, who, row[i], line)

    def places_me(self, f, name):
        """whether an init places its own person at some times, and never out of sight"""
        at = []

        def walk(b):
            for s in b:
                if isinstance(s, list) and s:
                    if s[0] == "CALL" and s[2] == ["P", "evt_npc_set_position"]:
                        at.append(s[5])
                    walk(s)
        walk(self.g.find(0, f, name)[1])
        return bool(at) and not any(isinstance(y, int) and y <= -900 for y in at)

    def do_evt_npc_set_position(self, f, a, lw, line, place):
        who, y = self.val(f, a[0], lw, line), self.val(f, a[2], lw, line)
        if not isinstance(who, tuple) or who[1] not in self.sl.hides(f):
            return
        k = ("away", self.me if who[1] == "me" else who[1])
        self.stood = k
        if isinstance(y, int) and y <= -900:
            self.room.vars[k] = 1
        else:
            self.room.vars.pop(k, None)

    def do_evt_npc_change_interrupt(self, f, a, lw, line, place):
        who = self.val(f, a[0], lw, line)
        ev = INTERRUPT.get(a[1] if isinstance(a[1], int) else None, "?")
        who = who[1] if isinstance(who, tuple) else "?"
        if who not in ("?", "me"):
            self.room.things = [b for b in self.room.things if not (b.kind == ev and b.name == who)]
        self.bind(f, ev, who, a[2], line)

    def do_evt_pouch_check_item(self, f, a, lw, line, place):
        item = self.val(f, a[0], lw, line)
        if isinstance(item, int) and self.w.item_early(self, item):
            self.put(f, a[1], 0, lw, line)
            return
        self.put(f, a[1], Unknown("item", self.w.alias(item)) if isinstance(item, int) else Unknown("some item"), lw, line)

    def do_evt_pouch_remove_item(self, f, a, lw, line, place):
        item = self.val(f, a[0], lw, line)
        if isinstance(item, int):
            item = self.w.alias(item)
            if self.w.kept(item) and (not self.real or self.held(item)):  # (taking what isn't there does nothing)
                self.need(item)
                self.st.used[item] = self.st.used.get(item, 0) + 1
        else:
            self.miss(f, line, "takes an item not known")
        if len(a) > 1:
            self.put(f, a[1], 0, lw, line)

    do_evt_mario_dump_item = do_evt_pouch_remove_item

    def do_evt_mario_check_key_item(self, f, a, lw, line, place):
        self.do_evt_pouch_check_item(f, a, lw, line, place)

    def do_evt_mario_chk_join_party(self, f, a, lw, line, place):
        p = self.val(f, a[1], lw, line)
        if self.real and isinstance(p, int):
            self.put(f, a[0], int(self.held(("partner", p)) > 0 and p not in self.st.away), lw, line)
            return
        self.put(f, a[0], Unknown("item", ("partner", p)) if isinstance(p, int) else Unknown("some partner"), lw, line)

    def do_evt_pouch_add_item(self, f, a, lw, line, place):
        if place is not None:
            self.give(place, f, line)
        if len(a) > 1:
            self.put(f, a[1], 0, lw, line)

    def do_evt_sub_get_coin(self, f, a, lw, line, place):
        if place is not None:
            self.give(place, f, line)

    def do_evt_win_item_select(self, f, a, lw, line, place):
        """the menu of keys: what is picked, or -1; the lock then takes its key itself"""
        self.put(f, a[2] if len(a) > 2 else a[-1], Unknown("item picked"), lw, line)

    def do_evt_pouch_party_join(self, f, a, lw, line, place):
        p = self.val(f, a[0], lw, line)
        if not isinstance(p, int):
            self.miss(f, line, "a partner not known joins")
        elif p in self.st.away:
            self.st.away.discard(p)

    def do_evt_pouch_party_left(self, f, a, lw, line, place):
        p = self.val(f, a[0], lw, line)
        if isinstance(p, int):
            if not self.real or self.held(("partner", p)):
                self.st.away.add(p)
        else:
            self.miss(f, line, "a partner not known leaves")

    def do_evt_bero_get_info(self, f, a, lw, line, place):
        v = lw.get(("LW", 0))
        if isinstance(v, tuple) and v[0] == "P":
            self.room.table = (v[1], v[2])
        else:
            self.miss(f, line, "a room's doors not known")

    def do_evt_bero_overwrite(self, f, a, lw, line, place):
        who, t = self.val(f, a[0], lw, line), self.val(f, a[1], lw, line)
        if not isinstance(who, (int, tuple)) or not isinstance(t, tuple):
            self.miss(f, line, "a door changed for one not known")
        else:
            self.room.over[who] = t  # (by number or by name; it may come before the table is read)

    def do_evt_bero_get_entername(self, f, a, lw, line, place):
        e = self.room.entered
        self.put(f, a[0], ("S", e) if isinstance(e, str) else Unknown("the way in"), lw, line)

    def do_evt_sub_get_mapname(self, f, a, lw, line, place):
        if len(a) == 1 or isinstance(a[0], int) and a[0] == 0:
            self.put(f, a[-1], ("S", self.room.name), lw, line)
        else:
            self.put(f, a[-1], Unknown("a map's name"), lw, line)

    def leave(self, f, m, b, line):
        if not (isinstance(m, tuple) and m[0] == "S"):
            self.miss(f, line, "goes to a map not known")
            raise Dropped()
        self.goto = (m[1], b[1] if isinstance(b, tuple) and b[0] == "S" else "")
        raise Leave()

    def do_evt_bero_mapchange(self, f, a, lw, line, place):
        self.leave(f, self.val(f, a[0], lw, line), self.val(f, a[1], lw, line), line)

    def do_evt_seq_set_seq(self, f, a, lw, line, place):
        m = self.val(f, a[1], lw, line)
        if isinstance(m, tuple):
            self.leave(f, m, self.val(f, a[2], lw, line), line)

    def do_evt_mobj_save_blk(self, f, a, lw, line, place):
        self.thing(Binding("save", "", f.path, (), None, None, 0, ()))
        for x in a:
            if isinstance(x, list) and x[0] == "P":
                self.bind(f, "save block", "save block", x, line)

    def do_evt_shop_setup(self, f, a, lw, line, place):
        self.thing(Binding("shop", "", f.path, (), None, None, line, ()))
        for x in a:
            if isinstance(x, list) and x[0] == "P":
                self.bind_all(f, x, "shop", line)


_files = {}


def fs_of(g, path):
    if not _files:
        for x in g.shared + [y for a in g.areas.values() for y in a]:
            _files[x.path] = x
    return _files[path]
