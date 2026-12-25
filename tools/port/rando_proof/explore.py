"""Every state one chapter's scripts can get into: rooms entered, each door, pickup, lock, talk, chest and fight tried in
every order, with any item from elsewhere brought or not. States differ by what the scripts read, nothing else."""
import collections

from interp import Machine, Room, State, Unknown, fs_of


class Area:
    def __init__(self, game, world, places, slices, chapter, starts, fixed, limit=400000):
        self.g, self.w, self.ch, self.starts, self.limit = game, world, chapter, starts, limit
        world.fixed = dict(fixed, chapter=chapter)
        self.m = Machine(game, world, places, slices)
        self.ids, self.nodes, self.edges = {}, [], []
        self.lost_rooms = collections.Counter()
        self.rooms = set()

    def node(self, st, room):
        """room None: outside the chapter"""
        soft = self.m.sl.soft
        k = (st.story, tuple(w for w in st.words if w[0] not in soft), st.used, st.taken, st.party, st.away,
             room.key() if room else None)
        need = frozenset((x, n) for x, c in st.took for n in range(1, c + 1)) | {(w[0], 1) for w in st.words if w[0] in soft}
        same = self.ids.setdefault(k, [])
        for had, i in same:
            if had <= need:
                return i  # (the same place reached with less brought: whatever can follow here can follow there)
        i = len(self.nodes)
        same.append((need, i))
        self.nodes.append((st, room))
        self.edges.append(None)
        self.todo.append(i)
        return i

    def enter(self, st, name, bero, depth=0):
        """Mario comes into a room: [(node, what happened on the way)]"""
        a, b = self.w.interlude[self.ch]
        if name[:4] in ("aji_", "kpa_") and a <= st.story[self.ch] < b:
            # Peach's and Bowser's scenes after the chapter's boss: no choice in them reaches the outside, and the last one
            # writes the chapter's end before Mario can move (read by hand: the interlude's window)
            story = list(st.story)
            story[self.ch] = b
            st = State(story, st.words, st.took, st.used, st.taken, st.party, st.away)
            return [(self.node(st, None), (("interlude", name, ""),))]
        if self.w.track(name, st.story, bero) != self.ch:
            return [(self.node(st, None), (("out", name, bero or ""),))]
        if name == "sys_01":  # a title card, then the chapter's first room
            return self.card(st, bero, depth)
        f, init = self.g.inits.get(name, (None, None))
        self.rooms.add(name)
        if f is None:
            self.lost_rooms[name] += 1
            return [(self.node(st, None), (("no script", name, bero or ""),))]
        out, room = [], Room(name, bero)
        for r, c, flag in self.w.way_in:
            if r == name and c == self.ch:
                room.vars[("GSWF", flag)] = 1
        for o in self.m.outcomes(f, init, st, room):
            if o.goto and depth < 40:
                for n, notes in self.enter(o.state, *o.goto, depth + 1):
                    out.append((n, o.notes + (("goes", *o.goto),) + notes))
            else:
                out.append((self.node(o.state, o.room), o.notes))
        return out

    # sys.c's evt_start: the room each title card leads to
    CARDS = {"stg_1": ("hei_00", "dokan_2"), "stg_2": ("win_06", "dokan1"), "stg_3": ("tou_20", ""),
             "stg_4": ("usu_00", "dokan_1"), "stg_5": ("muj_20", ""), "stg_6": ("rsh_02_a", ""), "stg_7": ("bom_00", "dokan"),
             "stg_8": ("las_00", "w_bero")}

    def card(self, st, bero, depth):
        to = self.CARDS.get(bero)
        if to is None:
            self.lost_rooms["sys_01 " + str(bero)] += 1
            return [(self.node(st, None), ())]
        return self.enter(st, to[0], to[1], depth + 1)

    def act(self, i):
        st, room = self.nodes[i]
        out = []

        def add(label, outs):
            for o in outs:
                if o.goto:
                    for n, notes in self.enter(o.state, *o.goto):
                        out.append((label, n, o.notes + notes))
                else:
                    n = self.node(o.state, o.room)
                    if n != i or o.notes:
                        out.append((label, n, o.notes))
        if room is None:
            for name, bero in self.starts:
                for n, notes in self.enter(st, name, bero):
                    out.append((("comes in", name), n, notes))
            return out
        es = self._entries(room)
        for d in sorted(room.doors):
            e = es[d]
            if not e or not isinstance(e[4], tuple):
                continue
            to = (e[4][1], e[5][1] if isinstance(e[5], tuple) else "")

            def after(m, to=to):
                v = (m.lw0 or {}).get(("LW", 0), 0)
                if m.test("INT_EQUAL", v, 1):
                    return
                m.goto = to
            name = e[3] if isinstance(e[3], str) and self.m.sl.matters(e[0], e[3]) else None
            add(("door", e[1][1]), self.m.outcomes(e[0], name, st, room, {("LW", 1): d}, after, ("door", d)))
        for b in room.things:
            add((b.kind, b.name, b.line), self.do(b, st, room))
        return out

    def _entries(self, room):
        self.m.room = room
        return self.m.entries() if room.table else []

    def do(self, b, st, room):
        m = self.m
        f = fs_of(self.g, b.path)
        if b.kind == "save":
            def again(m):
                m.goto = (room.name, None)
            return m.outcomes(f, None, st, room, None, again, b)
        if b.kind == "shop":
            return []
        if b.kind == "item":
            def take(m):
                m.room.things.remove(b)
                m.take(b)
            return m.outcomes(f, None, st, room, None, take, b, b)
        if b.kind == "lock":
            def turn(m):
                if b.script[0]:
                    p, n = b.script[0].split("::")
                    m.run(fs_of(self.g, p), n, {})
                if m.cancel:
                    return
                if not b.extra:
                    return
                k = b.extra[m.choose(len(b.extra))]
                m.need(k)
                m.st.used[k] = m.st.used.get(k, 0) + 1
                m.notes.append(("uses", k))
                if b.flag:
                    m.set_flag(b.flag)
                m.room.things.remove(b)
                if b.script[1]:
                    p, n = b.script[1].split("::")
                    m.run(fs_of(self.g, p), n, {})
            return m.outcomes(f, None, st, room, None, turn, b, b)
        if b.kind == "object":
            def hit(m):
                if b.item is not None:
                    m.give(b.item, f, b.line)
                m.room.things.remove(b)
                if b.flag:
                    m.set_flag(b.flag)
                for x in b.script:
                    p, n = x.split("::")
                    m.run(fs_of(self.g, p), n, {})
                if b.flag is None:
                    m.thing(b)
            return m.outcomes(f, None, st, room, None, hit, b, b)
        return m.outcomes(f, b.script, st, room)

    def run(self, stories=None):
        self.todo = collections.deque()
        self.node(State(stories or self.w.begin()), None)
        while self.todo and len(self.nodes) < self.limit:
            i = self.todo.popleft()
            self.edges[i] = self.act(i)
        return not self.todo
