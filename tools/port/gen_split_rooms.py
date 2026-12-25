#!/usr/bin/env python3
"""Which rooms a guest may be in alone while the host is in another, and what they may begin there:
port/src/common/split_rooms.inc and port/src/common/split_acts.inc.

A lone guest's game runs the room's own scripts by itself, so a room is only open at a story value S when nothing that
runs there by itself at S belongs to everyone. What only begins when the player begins it (an act: a talk, a door, a
thing pressed, touched or opened, a shop, an inn) is judged on its own: it is shut and the room stays open. Read from
the scripts (split_scan.py), in all three versions at once, never from memory; a room, an act, a script or a C function
this doesn't know is shut. What shuts a room or an act:

  story     a write of the story value that can run at S
  scene     (rooms) coming in, a flag or an NPC's own script can take the keys or put up a message at S
  fight     a script starts a battle (field enemies met by walking into them aren't one)
  ride      the map or the sequence changes by itself: trains, ships, blimps, pits, trapdoors
  clock     a countdown
  follower  someone of the story walks along or leaves
  partner   a partner joins or leaves
  field     it reads or writes something of the save that isn't shared (tests/port/split_fields.txt says which), or
            the room takes a mark back, by itself, that another room goes by
  way       no way out on foot
  together  the player is Peach or Bowser there, the game saves, or the story keeps the players together
            (fast_travel_pc.c's kStory and kShutRooms, the stops of fast_travel_story_pc.c, and HAND below)
  unread    a script, function or port file this can't judge

When a script asks for a saved flag before it does one of these, the row holds only while the flag is so (up to three
flags): a scene that has played once shuts nothing any more. What a script does for a job of the Trouble Center holds
only while that job is on. A script that waits for an entrance no door leads to is left out: a lone guest comes in by
doors only, so whoever puts one in a room must use a door's entrance.

The saved values themselves are judged one by one in tests/port/split_fields.txt; --check fails when one is missing.

usage: gen_split_rooms.py            write the two tables
       gen_split_rooms.py --check    fail when a table is old, or a save field, word, function, port file or room
                                     has no verdict (for the CI's audits)
       gen_split_rooms.py --why MAP  every line that shuts a room or an act, with its story values
       gen_split_rooms.py --count    open rooms by area, and what each reason costs
"""
import argparse
import collections
import fnmatch
import itertools
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import evt_lint_csrc as csrc  # noqa: E402
import save_words  # noqa: E402
import split_scan as scan  # noqa: E402
from split_scan import ALL, ID, ROOT, STORY, STORY_MAX, State, between, flow, ranges, value, var, below  # noqa: E402

FIELDS = "tests/port/split_fields.txt"
OUT = "port/src/common/split_rooms.inc"
ACTS = "port/src/common/split_acts.inc"
BEATS = "tests/port/story_beats.json"

# the reasons, the first that holds at a story value is the one the table gives
REASONS = [
    ("TOGETHER", "The story keeps everyone together here."),
    ("STORY", "The story isn't done here yet."),
    ("SCENE", "A scene plays here."),
    ("FIGHT", "A fight waits here."),
    ("RIDE", "A ride leaves from here."),
    ("CLOCK", "There's a countdown here."),
    ("FOLLOWER", "Someone is coming along with you."),
    ("PARTNER", "A partner joins or leaves here."),
    ("FIELD", "This is for the host to do."),
    ("WAY", "There's no way back from here."),
    ("UNREAD", "Not while you're alone."),
]
ORDER = [r[0] for r in REASONS]

# Always together, from the design and not from a script: (map pattern, from, to, why)
HAND = [
    ("aaa_*", 0, None, "Mario's house: the prologue and the ending"),
    ("end_*", 0, None, "the ending"),
    ("jon_*", 0, None, "the Pit of 100 Trials: one floor counter"),
    ("kpa_*", 0, None, "Bowser's rooms"),
    ("rsh_*", 0, None, "the Excess Express"),
    ("hom_*", 0, None, "Riverside Station's platform: the train"),
    ("yuu_*", 0, None, "the Pianta Parlor's games"),
    ("qiz_*", 0, None, "the quiz stage"),
    ("moo_*", 0, 377, "the Moon: Peach's rooms and the fortress come between"),
    ("aji_*", 0, 405, "the X-Naut Fortress: Peach's rooms"),
    ("*_bt[0-9][0-9]*", 0, None, "a battle stage"),
    ("btl_*", 0, None, "a battle stage"),
    ("sys_*", 0, None, "not a room of the game"),
    ("tst_*", 0, None, "a test room"),
    ("bti_*", 0, None, "a test room"),
    ("stg_*", 0, None, "a test room"),
    ("dmo_*", 0, None, "the title's demo"),
    ("dig_*", 0, None, "a test room"),
]

# engine scripts every room runs (doors, blocks, NPCs, the partner): not the room's own rides or partners
# (the item shops and the inns: read by hand)
ENGINE = re.compile(r"src/event/evt_(bero|door|mobj|sub|npc|party|mario|case|hit|map|cam|msg|fade|snd|shop|kinopio)\.c$")
# C functions whose scripts are the room's business (an inn's)
FOLLOW = {"evt_kinopio_setup", "evt_shop_setup"}
# scripts a far room never runs: whoever loads one sees to it
SKIP = {
    "evt_sub_mail_event": "mail comes when the host is next in such a room: not begun in a far room",
    "portZessOrders": "Zess T.'s orders are off online (side_jobs_aurora.c)",
    "slotevttbl": "the Parlor's slot machines again, by A at A_srot01 and A_srot02, which are shut",
    "portBadgeTryEvt": "trying a badge on is refused online (badge_try_pc.c)",
}
# scripts that run by themselves but wait for the player to do something before they take the keys, read by hand
BY_HAND = {
    "move_g_4_dokimasen": "the guard steps back from the door Mario came in by",
    "usu00_crowAB_talk_event": "A under the crows, or Vivian's shadow there: they talk, once a visit",
    "usu00_crowCDE_talk_event": "as above",
    "usu01_crowFG_talk_event": "as above; Vivian's answer the first time is a mark",
    "usu01_crowHI_talk_event": "as above",
    "usu01_crowJ_talk_event": "as above",
}
# calls that only read a saved word they are given
READS = re.compile(r"evt_sub_load_progresstime|evt_msg_print|evt_sub_get_|evt_item_entry|evt_mobj_")


# When a script runs: level "auto" by itself, "act" when the player does something; act (kind, name) when that is one
# talk, door or thing the running game can ask about before it begins; owner: the NPC "me" is there
At = collections.namedtuple("At", "level act owner")
AUTO = At("auto", None, None)
ENTER = At("enter", None, None)  # an entrance's own script: by itself, but walking in with the keys off is no scene
# the kinds of act, as split_acts.inc has them
KINDS = [
    ("TALK", "a talk with the NPC of that name (NpcEntry.name, its talkEvt)"),
    ("EXIT", "the script of an exit (BeroEntry.hitName, exitEvent)"),
    ("PRESS", "something begun by a button, the hammer or a jump at a hit object (evt_run_case_evt)"),
    ("TOUCH", "something begun by walking into or onto a hit object (evt_run_case_evt)"),
    ("THING", "the script given to a map object of that name (evt_mobj_*)"),
    ("SHOP", "the item shop of the room: its shelves and its keeper (evt_shop_setup)"),
    ("INN", "the inn of the room (evt_kinopio_setup)"),
]
# CASE_COND_*: jumps off with A, on it + A, the stick down or up, in front + A, pushing + A, hammer, bomb, head
PRESSED = {4, 5, 6, 7, 9, 12, 13, 14, 15, 16}


def literal(a):
    """'STRING("me")', '"me"' or '("me")' -> 'me'; anything else None"""
    a = csrc.strip_casts(a.strip())
    while a.startswith("(") and csrc.match_paren(a, 0) == len(a) - 1:
        a = a[1:-1].strip()
    m = re.fullmatch(r'\s*(?:STRING\s*\(\s*|PTR\s*\(\s*)?"((?:[^"\\]|\\.)*)"\s*\)?\s*', a)
    return m.group(1) if m else None
# a call that gives a script to something the player does
ACT = re.compile(r"evt_run_case_evt|evt_mobj_|evt_npc_change_interrupt|evt_shuryolight|evt_hitobj_name_callback|evt_iwamove")
WRITE_OPS = {"SET_VALUE", "SET_RAW_VALUE", "ADD", "SUBTRACT", "MULTIPLY", "DIVIDE", "MODULO", "OR", "AND", "OR_RAW",
             "AND_RAW", "SET_VALUE_FLOAT", "SET_FLOAT", "ADD_FLOAT", "SUBTRACT_FLOAT", "SET_VALUE_UW", "SET_VALUE_UF"}
SAVED_REF = re.compile(r"\b(GSWF|GSW)\s*\(\s*(\w+)\s*\)")
SAVED = ("GSW", "GSWF", "LSW", "LSWF")
NOT_TALK = {"evt_sub_save_playtime"}

# C that writes something of the save: a setter, a map change, or a field of the pouch and its neighbours
WRITER = re.compile(
    r"\b(_?sw(?:Byte)?(?:Set|Clear)|pouch(?!Get(?!Item|StarStone)|Check|Have|Equip|UnEquip|Revise|HoldsOwn|KeyItem)\w+|seqSetSeq|itemEntry|"
    r"partyJoin|partyLeft|countDownStart|SHOP_PTS|lotteryGetPtr|badgeShop\w*Ptr|yuugijouGetPtr)\s*\(|"
    r"\bevtSetValue\s*\([^,;]+,\s*(?:LSWF?|GSWF?)\s*\(|"
    r"(?:->|\.)(coins|starPieceCount|shineSpriteCount|shopPoints|shopPointRewardFlags|merlee\w+|turnsUntilMerlee\w+|"
    r"yoshiName|email\w+|superBowser\w+|powerBounceRecord|keptTokens|tokens|recordScore|recordOn|bargain\w+|\w+_table|"
    r"restockFlags|ketiRead|perfectRead|luigiRead|jumpLevel|hammerLevel|starPoints|techLevel|attackLevel|HPLevel|"
    r"starPowersObtained|baseMax\w+|maximumBP|maximumSP|gsw|gswf|gsw0|lsw|lswf)\b(?:\s*\[[^\]]*\])*\s*"
    r"(?:=[^=]|[-+|&^*]=|<<=|>>=|\+\+|--)")
STORY_C = re.compile(r"\bswByteSet\s*\(\s*(?:0|GSW_STORY_PROGRESS)\s*,|\bgsw0\s*=[^=]|"
                     r"\bevtSetValue\s*\([^,;]+,\s*GSW\s*\(\s*(?:0|GSW_STORY_PROGRESS)\s*\)")
# reached from nearly everything, and writing only through the engine's own drawing, messages or file reads
PLUMBING = {"swSet", "swClear", "swByteSet", "_swSet", "_swClear", "_swByteSet", "swGet", "swByteGet", "_swGet",
            "_swByteGet", "evtSetValue", "evtGetValue", "evtSetFloat", "evtGetFloat", "seqSetSeq", "seqGetSeq",
            "pouchGetItem", "pouchAddCoin", "pouchCheckItem", "npcEntry", "itemEntry", "mobjEntry", "msgWindow_Entry",
            "evtmgrMain", "main", "OSReport", "printf", "evtEntry", "evtEntryType", "psndSFXOn_", "psndBGMOn",
            "marioChgMot", "fileAsyncf", "fileAllocf", "fileAlloc", "memAllocGroup", "portCoopNotice", "portDiscoverUsed",
            "portPcApBind", "portPcApMarkFile", "portPcApSetReceived", "portApOnceAdd", "portApTroublePack",
            "portAlonePartnerOut", "portAloneSceneNeedsPartner", "pouchGetHammerLv", "pouchGetJumpLv", "noteSticky",
            "portOpenStoryPeek", "ssLog"}


class Hit:
    __slots__ = ("why", "bits", "node", "line", "what", "act", "need")

    def __init__(self, why, bits, node, line, what, act=None, need=None):
        # need: ((flag, 0 or 1), ...), what the script found those saved flags to be before it came here: while one of
        # them is otherwise it can't. Three at most (fewer shut more, never less)
        self.need = tuple(list((need or {}).items())[:3])
        self.why, self.bits, self.node, self.line, self.what = why, bits, node, line, what
        self.act = act  # (kind, name) of the one talk, door or thing it is in; None: the room's own

    def where(self):
        return "%s:%d %s" % (self.node.file, self.line, self.node.name) if self.node else ""


# ------------------------------------------------------------------ tests/port/split_fields.txt

class Fields:
    """The verdicts: rows 'kind | what | verdict | why'; verdict shared, own, none (nothing of the game's) or
    shut:<place>."""

    def __init__(self, path=FIELDS):
        self.rows, self.errors = [], []
        p = os.path.join(ROOT, path)
        text = open(p, encoding="utf-8").read() if os.path.exists(p) else ""
        for n, line in enumerate(text.splitlines(), 1):
            if not line.strip() or line.startswith("#"):
                continue
            c = [x.strip() for x in line.split("|")]
            if len(c) != 4 or not re.fullmatch(r"shared|adds|own|none|asks|shut:[\w-]+", c[2]) or not c[3]:
                self.errors.append("%s:%d: not a row (kind | what | verdict | why)" % (path, n))
                continue
            self.rows.append((c[0], c[1], c[2], c[3], n))
        self.used = set()
        self.words = {}
        for r in self.rows:
            if r[0] == "gsw":
                m = re.match(r"(\d+)(?:\.\.(\d+))?(?:\s+\w+)?$", r[1])
                if not m:
                    self.errors.append("%s:%d: gsw <first>[..<last>] <name>" % (path, r[4]))
                    continue
                for i in range(int(m.group(1)), int(m.group(2) or m.group(1)) + 1):
                    if i in self.words:
                        self.errors.append("%s:%d: GSW %d twice" % (path, r[4], i))
                    self.words[i] = r
        seen = {}
        for r in self.rows:
            if (r[0], r[1]) in seen:
                self.errors.append("%s:%d: %s %s twice" % (path, r[4], r[0], r[1]))
            seen[r[0], r[1]] = r
        self.by = seen

    def get(self, kind, what):
        r = self.by.get((kind, what))
        if r:
            self.used.add(r)
        return r

    def flag_row(self, i):
        """the row on a GSWF by its number: a 'gswf' row on it, else its name's 'flags' row"""
        if not hasattr(self, "_flags"):
            self._flags = {}
            by = {r[1].split()[0]: r for r in self.rows if r[0] == "flags"}
            for k, v in scan.constants().items():
                m = re.match(r"GSWF_[A-Z]+", k)
                if m and m.group(0) in by:
                    self._flags.setdefault(v, by[m.group(0)])
            for r in self.rows:
                if r[0] == "gswf":
                    a, _, b = r[1].split()[0].partition("..")
                    for v in range(int(a), int(b or a) + 1):
                        self._flags[v] = r
        return self._flags.get(i)

    def port_row(self, kind, i):
        for k, name, a, b, _w in save_words.rows():
            if k == kind and a <= i <= b:
                return self.by.get(("port", "%s %s" % (k, name)))
        return None

    def call(self, node):
        """(the row on a C function 'file.c:name', whether it names it outright and not by a * )"""
        base = os.path.basename(node.file)
        full = "%s:%s" % (base, node.name)
        r = self.by.get(("call", full))
        outright = r is not None
        if r is None:
            r = next((x for x in self.rows if x[0] == "call" and "*" in x[1] and fnmatch.fnmatchcase(full, x[1])), None)
        if r:
            self.used.add(r)
        return r, outright


def struct_fields(t, name):
    """[(field, its type)] of a struct in a header's text (as PC compiles it)"""
    m = re.search(r"\}\s*%s\s*;" % name, t)
    if not m:
        return []
    depth, i = 0, m.start()
    while i >= 0:
        depth += {"}": 1, "{": -1}.get(t[i], 0)
        if depth == 0:
            break
        i -= 1
    body = t[i + 1:m.start()]
    inner = re.search(r"struct\s*\{(.*?)\}\s*data\s*;", body, re.S)
    if inner:
        body = inner.group(1)
    out = []
    for d in body.split(";"):
        d = d.strip()
        if not d:
            continue
        if "*" in d or "(" in d:
            m2 = re.search(r"(\w+)\s*(?:\[[^\]]*\]\s*)*$", d)
            out.append((m2.group(1) if m2 else "?" + d[:30], ""))  # (a pointer: what it points to isn't saved)
            continue
        mm = re.match(r"(?:const\s+)?(?:unsigned\s+|struct\s+)?(\w+)\s*\**\s+?\**(.+)$", d, re.S)
        if not mm:
            out.append(("?" + d[:30]))
            continue
        for f in mm.group(2).split(","):
            g = re.match(r"[\s*]*(\w+)", f)
            out.append((g.group(1), mm.group(1)) if g else ("?" + d[:30]))
    return out


def save_fields():
    """every field of the save slot, 'Struct.field', the structs inside it opened up"""
    t = ""
    for h in ("manager/cardmgr.h", "mario/mariost.h", "mario/mario_pouch.h", "driver/npcdrv.h", "evt/evt_badgeshop.h",
              "evt/evt_yuugijou.h", "countdown.h", "evt/evt_johoya.h", "evt/evt_lottery.h"):
        t += csrc.drop_preproc(scan.strip_comments(open(os.path.join(ROOT, "include", h), encoding="utf-8").read())) + "\n"
    out, todo, done = [], ["CardSaveSlot"], set()
    while todo:
        s = todo.pop(0)
        done.add(s)
        for f, ty in struct_fields(t, s):
            if re.search(r"\}\s*%s\s*;" % re.escape(ty or "?"), t) and ty not in ("FadeType", "Vec"):
                if ty not in done and ty not in todo:
                    todo.append(ty)
                continue
            out.append("%s.%s" % (s, f))
    return out


def flag_blocks():
    """{'GSWF_TOU': how many flags the game names so}"""
    t = open(os.path.join(ROOT, "include/evt/evt_story.h"), encoding="utf-8").read()
    n = collections.Counter()
    for m in re.finditer(r"^\s+((?:GSWF|LSWF|LSW)_[A-Z0-9]+)\w*\s*=", scan.strip_comments(t), re.M):
        n[re.match(r"GSWF_[A-Z]+", m.group(1)).group(0) if m.group(1).startswith("GSWF") else m.group(1)] += 1
    return n


def record_files():
    """the port's per-file records kept beside the card"""
    out = []
    base = os.path.join(ROOT, "port/src")
    for dp, dn, fn in os.walk(base):
        for f in sorted(fn):
            if f.endswith((".c", ".cpp", ".inc")) and f != "record_file_pc.c":
                t = open(os.path.join(dp, f), encoding="utf-8", errors="replace").read()
                if '"port/record_file.h"' in t or re.search(r'"/?file%d\.txt|/file%d\b', t):
                    out.append(f)
    return sorted(set(out))


def named_words():
    return {k: v for k, v in scan.constants().items() if re.match(r"GSW_[A-Z]", k)}


def check_fields(F):
    err = list(F.errors)
    for f in save_fields():
        if not F.get("field", f):
            err.append("save field %s has no verdict in %s" % (f, FIELDS))
    for name, i in sorted(named_words().items(), key=lambda x: x[1]):
        if i not in F.words:
            err.append("GSW %d (%s) has no verdict in %s" % (i, name, FIELDS))
        elif i == 0 or F.words[i][1].split()[-1] == name:
            F.used.add(F.words[i])
    for b, n in sorted(flag_blocks().items()):
        r = F.get("flags", "%s %d" % (b, n))
        if not r:
            old = next((x[1] for x in F.rows if x[0] == "flags" and x[1].split()[0] == b), None)
            err.append("the flags %s_* (%d of them) have no verdict in %s%s" %
                       (b, n, FIELDS, " (it says '%s': look at the new ones, then the count)" % old if old else ""))
    for kind, name, a, b, _w in save_words.rows():
        if not F.get("port", "%s %s" % (kind, name)):
            err.append("Paper Cut's save words %s %s have no verdict in %s" % (kind, name, FIELDS))
    places = {k: {r[2][5:] for r in F.rows if r[0] in k and r[2].startswith("shut:")}
              for k in (("field",), ("call", "gsw", "portfile"))}
    for p in sorted(places[("field",)] - places[("call", "gsw", "portfile")]):
        err.append("a save field is shut:%s in %s but nothing holds that place shut" % (p, FIELDS))
    for f in record_files():
        if not F.get("record", f):
            err.append("the per-file record of %s has no verdict in %s" % (f, FIELDS))
    return err


# ------------------------------------------------------------------ one room

def battle_file(n):
    return n.file.startswith(("src/battle", "src/unit")) or "/unit/" in n.file or \
        n.file.startswith("rels/") and "/data/" in n.file


def touched(T):
    """{a saved word or flag: the room files that name it}; the area's words by area. For what one room undoes or
    counts and another looks at."""
    out = collections.defaultdict(set)
    for n in T.nodes.values():
        if not n.file.startswith("rels/") or n.kind == "data":
            continue
        for m in re.finditer(r"\b(GSWF|GSW|LSWF|LSW)\s*\(\s*(\w+)\s*\)", n.text):
            i = value(m.group(2))
            if i is not None:
                out[word_key(n.file, (m.group(1), i))].add(n.file)
    return out


def ways_in(T):
    """{map: the entrances of it that a way out of a room of its area leads to}: how a lone guest can come in (in the
    host's area only: with other areas open, this must count their doors too)"""
    out = collections.defaultdict(set)
    for n in T.nodes.values():
        if n.kind == "data" and n.type == "BeroEntry" and n.text.strip().startswith("{"):
            for row in csrc.split_top(n.text.strip()[1:-1]):
                f = [x.strip() for x in csrc.split_top(row.strip()[1:-1])]
                if len(f) > 12 and (literal(f[11]) or "")[:3] == n.file.split("/")[1]:
                    out[literal(f[11])].add(literal(f[12]))
        for o in n.ops or () if n.kind == "evt" and n.file.startswith("rels/") else ():
            if o.name == "CALL" and o.args[0] == "evt_bero_mapchange" and \
                    (literal(o.args[1]) or "")[:3] == n.file.split("/")[1] and literal(o.args[2]):
                out[literal(o.args[1])].add(literal(o.args[2]))  # (a hole in the floor: a way in too)
    return out


def word_key(file, v):
    return v if v[0].startswith("G") else (file.split("/")[1],) + v


class Judge:
    """What a C function outside the rooms' own files writes, and whether anyone has said it is all right."""

    def __init__(self, T, F, missing):
        self.T, self.F, self.memo, self.missing = T, F, {}, missing
        self.touched = touched(T)
        self.ways = ways_in(T)
        self.flows, self.named = {}, {}  # (the same script in many rooms and acts: worked out once)

    def elsewhere(self, file, v):
        """another room's script names this saved word or flag"""
        return bool(self.touched.get(word_key(file, v), set()) - {file})

    def word_row(self, kind, i, file, line):
        """the row on a story word or flag a script names: True when it has one of the area's (lsw, lswf), None when
        nobody judged it"""
        if i is None:
            r = None
        elif kind == "GSW":
            r = self.F.words.get(i) or self.F.port_row(kind, i)
        else:
            r = self.F.flag_row(i) or self.F.port_row(kind, i)
        if r is None:
            self.missing.add("%s %s, used at %s:%d, has no verdict in %s" % (kind, i, file, line, FIELDS))
        else:
            self.F.used.add(r)
        return r

    def writes(self, n, depth=0, stack=()):
        if n.key in self.memo:
            return self.memo[n.key]
        out = bool(WRITER.search(n.text))
        if not out and depth < 6:
            for r in n.refs:
                if r.kind != "func" or r.name in PLUMBING or r.key in stack or battle_file(r):
                    continue
                if self.writes(r, depth + 1, stack + (n.key,)):
                    out = True
                    break
        self.memo[n.key] = out
        return out

    def verdict(self, n):
        """None when it writes nothing; else the row, or 'unread' """
        r, outright = self.F.call(n)
        if r and (outright or r[2].startswith("shut:") or self.writes(n)):
            return r
        if r:
            return None  # (a file's other functions, that write nothing)
        if n.name in PLUMBING or battle_file(n) or not self.writes(n):
            return None
        self.missing.add("the C function %s:%s writes the save and has no verdict in %s" %
                         (os.path.basename(n.file), n.name, FIELDS))
        return "unread"


class Room:
    def __init__(self, T, J, init, name, doors=True):
        self.T, self.J, self.map, self.doors = T, J, name, doors
        self.hits, self.exits, self.state, self.flows = [], {}, {}, J.flows
        self.leaves = []  # [(flag, value, a Hit without a reason)]: what an exit's own script sets on the way out
        self.trips = []  # [(map, a Hit without a reason)]: what the player begins that leads to a room of the area
        self.acts, self.jobs = {}, set()  # {act: where it can be begun}, {(act or None, job or -1 for any)}
        if init is None:
            self.hits.append(Hit("UNREAD", ALL, None, 0, "no init script found"))
            return
        todo = []

        def push(n, st, at, frm=None):
            if n.name in SKIP:
                return
            if frm is not None and at.act != frm.act:
                st = State(st.s)  # (begun later: the flags may have changed by then)
            k = (n.key, at)
            old = self.state.get(k)
            j = st if old is None else old.join(st)
            if old is None or not old.same(j):
                self.state[k] = j
                todo.append((n, at))
        push(init, State(ALL, wrote=None), AUTO)  # (a room is asked about all the while: a flag's every change counts)
        while todo:
            n, at = todo.pop()
            self.walk(n, at, self.state[n.key, at], push)
        self.keys, self.marks = [], collections.defaultdict(int)
        for (key, at), st in self.state.items():
            if at.act:
                self.acts[at.act] = self.acts.get(at.act, 0) | st.s
            self.judge(T.nodes[key], at, st)
        for h in self.keys:  # (walked into, it takes the keys and leaves a mark: a scene that plays once)
            if h.bits & self.marks[h.act]:
                h.bits &= self.marks[h.act]
                self.hits.append(h)

    def begun(self, o, i, at, words):
        """the At of a script given to argument i of a call, when the player begins it later"""
        f = o.args[0]
        args = [words.get(a, a) for a in o.args]
        if f == "evt_shop_setup":
            return At("act", ("SHOP", "*"), None)
        if f == "evt_kinopio_setup":
            return At("act", ("INN", "*"), None)
        if re.match(r"evt_npc_change_interrupt", f) and value(o.args[2]) == 6:
            name = literal(args[1])
            name = at.owner if name == "me" else name
            return At("act", ("TALK", name), name) if name else self.unnamed(at)
        if f.startswith("evt_run_case_evt"):
            c = value(o.args[1])
            # (a house's door set up from a table: the script has its case in a word. Listed as both)
            kind = "EITHER" if c is None else "PRESS" if c in PRESSED else "TOUCH"
            return At("act", (kind, literal(args[3]) or "*"), None)
        if f.startswith("evt_mobj_"):
            name = next((literal(a) for a in o.args[1:] if literal(a)), None)
            return At("act", ("THING", name or "*"), None)
        return self.unnamed(at)

    @staticmethod
    def unnamed(at):
        return at if at.act else At("act", None, at.owner)

    def flow(self, n, st):
        k = (n.key, st.key(), (self.map, self.doors) if "entername" in n.text else "")
        if k not in self.flows:
            self.flows[k] = flow(n.ops, st, lambda name: self.child_writes(name, n.file), self.J.ways.get(self.map, ()) if self.doors else None)
        return self.flows[k]

    def child_writes(self, name, frm, seen=()):
        """(the saved flags, the LF()s) a script run by CALL_CHILD may write, its own children's too"""
        k = ("writes", name, frm)
        if k in self.J.named:
            return self.J.named[k]
        flags, own = set(), set()
        found = [r for r in self.names(name, frm) if r.kind == "evt"]
        if not found:
            flags.add(None)
            own.update(range(16))
        for r in found:
            if r.key in seen:
                continue
            for o in r.ops:
                v = var(o.args[0]) if o.args and o.name in scan.WRITES else None
                if v and v[0] in ("GSWF", "LSWF"):
                    flags.add(v if v[1] is not None else None)
                own |= {value(z) for a in o.args for z in scan.LF_REF.findall(a)}
                if o.name == "CALL_CHILD":
                    f2, o2 = self.child_writes(o.args[0], r.file, seen + (r.key,))
                    flags |= f2
                    own |= o2
        if None in own:
            own = set(range(16))
        if not seen:
            self.J.named[k] = flags, own
        return flags, own

    def names(self, text, frm):
        k = (text, frm)
        if k not in self.J.named:
            self.J.named[k] = list(self.find_names(text, frm))
        return self.J.named[k]

    def find_names(self, text, frm):
        """what an argument names; a feature's own #define looked through"""
        text = re.sub(r'"(?:[^"\\]|\\.)*"', "", text)
        for w in dict.fromkeys(ID.findall(text)):
            if w in SKIP:
                continue
            r = self.T.find(w, frm) if w in self.T.by_name else None
            if r is not None:
                yield r
            elif w in scan.Macros.table and w not in scan.constants():
                for body in scan.Macros.table[w]:
                    for v in ID.findall(re.sub(r'"[^"]*"', "", body)):
                        q = self.T.find(v, frm) if v in self.T.by_name else None
                        if q is not None:
                            yield q

    def walk(self, n, at, st, push):
        if n.kind == "evt":
            words = {}  # LW()s set to a name just before
            for o, x in zip(n.ops, self.flow(n, st)):
                if o.name == "SET_VALUE" and re.fullmatch(r"LW\(\d+\)", o.args[0]):
                    words[o.args[0]] = o.args[1] if literal(o.args[1]) else o.args[0]
                elif o.name in ("CALL_CHILD", "LABEL", "LOOP", "ELSE"):
                    words = {}
                if not x.s:
                    continue
                child = o.name in ("CALL_CHILD", "SPAWN_EVENT", "SPAWN_EVENT_GET_ID")
                for i, a in enumerate(o.args):
                    for r in self.names(a, n.file):
                        if r is n or battle_file(r):
                            continue
                        to = at
                        if o.name == "CALL" and (i > 0 and ACT.match(o.args[0]) or o.args[0] in FOLLOW):
                            to = self.begun(o, i, at, words)
                        if r.kind == "func":
                            if r.file.startswith("rels/") or r.name in FOLLOW:
                                push(r, State(x.s, need=x.need, wrote=x.wrote), to, at)
                        else:
                            push(r, x if child else State(x.s, need=x.need, wrote=x.wrote), to, at)
        elif n.kind == "data":
            rows = self.rows(n)
            f = [x.strip() for x in csrc.split_top(n.text.strip()[1:-1])] if n.type == "DoorParam" else []
            if len(f) > 5:
                # (a house's door: everything of it begins at the A press outside, or inside when it has no outside)
                name = literal(f[5]) or literal(f[4])
                to = At("act", ("PRESS", name) if name else None, None)
                for r in n.refs:
                    if not battle_file(r) and (r.kind != "func" or r.file.startswith("rels/")):
                        push(r, State(st.s, need=st.need, wrote=st.wrote), at if at.act else to, at)
            elif rows is not None:
                for r, to in rows:
                    push(r, State(st.s, need=st.need, wrote=st.wrote), at if at.act else to, at)
            else:
                to = At("act", None, None) if at.level == "auto" and re.search("kusa|tree|ki_data|tana|sell", n.name) else at
                for r in n.refs:
                    if not battle_file(r) and (r.kind != "func" or r.file.startswith("rels/")):
                        push(r, State(st.s, need=st.need, wrote=st.wrote), to, at)
        else:
            for r in n.refs:
                if not battle_file(r) and (r.kind != "func" or r.file.startswith("rels/") or r.name in FOLLOW):
                    push(r, State(st.s, need=st.need, wrote=st.wrote), at)

    def rows(self, n):
        """a table's rows: [(what it names, when that runs)]; None when it isn't rows"""
        t = n.text.strip()
        if not t.startswith("{"):
            return None
        out = []
        for row in csrc.split_top(t[1:-1]):
            row = row.strip()
            if not row:
                continue
            if not row.startswith("{"):
                return None
            f = [x.strip() for x in csrc.split_top(row[1:-1])]
            bero = n.type == "BeroEntry" and len(f) > 11
            if bero and literal(f[0]):
                self.exits.setdefault(literal(f[0]), set()).add(literal(f[11]))
            npc = literal(f[0]) if n.type == "NpcSetupInfo" else None
            shelf = literal(f[1]) if n.type == "UnitWinSell" and len(f) > 2 else None
            for i, a in enumerate(f):
                for r in self.names(a, n.file):
                    if battle_file(r) or r.kind == "func" and not r.file.startswith("rels/"):
                        continue
                    if shelf:
                        to = At("act", ("PRESS", shelf), None)
                    elif bero and i == 8:
                        to = ENTER
                    elif bero:
                        to = At("act", ("EXIT", literal(f[0])) if i == 10 and literal(f[0]) else None, None)
                    elif i < 5:
                        to = At("auto", None, npc)
                    else:
                        to = At("act", ("TALK", npc) if i == 5 and npc else None, npc)
                    out.append((r, to))
        return out

    def judge(self, n, at, st):
        x = st

        def hit(why, bits, line, what):
            self.hits.append(Hit(why, bits, n, line, what, at.act, x.need))
        if n.bad:
            hit("UNREAD", st.s, n.line, n.bad)
        if n.kind == "func":
            if STORY_C.search(n.text):
                hit("STORY", ALL, n.line, "C writes the story")
            if n.file.startswith("rels/"):
                if WRITER.search(n.text):
                    self.verdict(n, at, st.s, n.line, hit, n)
                for r in n.refs:
                    if r.kind == "func" and not r.file.startswith("rels/") and r.name not in PLUMBING:
                        self.verdict(r, at, st.s, n.line, hit, n)
            return
        if n.kind != "evt":
            return
        engine = ENGINE.match(n.file) is not None
        for o, x in zip(n.ops, self.flow(n, st)):
            if not x.s:
                continue
            for kind, i in SAVED_REF.findall(" ".join(o.args)):
                # (reading one is no harm: every word is the host's, in every game. What a call may write is written)
                v = value(i)
                r = self.J.word_row(kind, v, n.file, o.line)
                if r is None:
                    hit("UNREAD", x.s, o.line, "%s(%s)" % (kind, i))
                elif r is not True and r[2].startswith("shut:") and self.may_write(o, kind, i):
                    hit("FIELD", x.s, o.line, "%s: %s(%s)" % (r[2][5:], kind, i))
                if (kind, v) == scan.JOB:
                    w = value(o.args[1]) if re.fullmatch(r"IF_INT_(NOT_)?EQUAL", o.name) else None
                    self.jobs.add((at.act, w if w else -1))
            if o.name in WRITE_OPS and var(o.args[0]) and var(o.args[0])[0] in SAVED:
                self.marks[at.act] |= x.s
            if o.name in WRITE_OPS or o.name == "CALL":
                for i, a in enumerate(o.args):
                    v = var(a)
                    if not v or v[0] not in SAVED or o.name != "CALL" and i > 0:
                        continue
                    if v == STORY:
                        if o.name != "CALL":
                            hit("STORY", x.s, o.line, "story = " + o.args[1])
                        continue
                    if at.act and at.act[0] == "EXIT" and o.name == "SET_VALUE" and value(o.args[1]) in (0, 1):
                        self.leaves.append((v, value(o.args[1]), Hit("", x.s, n, o.line, "%s = %s" % (a, o.args[1]), at.act, x.need)))
                    if o.name == "CALL":
                        continue  # (read, or a flag given to a block or an item: the bundle's)
                    r = self.J.word_row(v[0], v[1], n.file, o.line) if v[0].startswith("G") else None
                    if v[1] is not None and not engine and at.level in ("auto", "enter") and self.J.elsewhere(n.file, v) and \
                            not (r and r is not True and r[2] == "own"):
                        # (a mark taken back as the room loads: the host's room, which goes by it, is still on. What
                        # the player does is another matter: a bundle holds what each word was, and is refused whole)
                        if v[0] in ("GSWF", "LSWF") and value(o.args[1]) == 0:
                            hit("FIELD", x.s, o.line, "undo: clears %s, which another room goes by" % a)
                        elif o.name not in ("SET_VALUE", "SET_RAW_VALUE"):
                            hit("FIELD", x.s, o.line, "counter: %s, which another room goes by" % a)
            if o.name != "CALL":
                if o.name in ("CALL_CHILD", "SPAWN_EVENT", "SPAWN_EVENT_GET_ID") and o.args and \
                        ID.fullmatch(o.args[0]) and o.args[0] not in SKIP and not self.names(o.args[0], n.file):
                    hit("UNREAD", x.s, o.line, "script %s not found" % o.args[0])
                continue
            f = o.args[0]
            if ID.fullmatch(f):
                found = list(self.names(f, n.file))
                if not found:
                    hit("UNREAD", x.s, o.line, "%s not found" % f)
                for r in found:
                    if r.kind == "func" and not r.file.startswith("rels/"):
                        self.verdict(r, at, x.s, o.line, hit, n)
            if engine:
                continue
            a1 = value(o.args[1]) if len(o.args) > 1 else None
            if f == "evt_mario_key_onoff" and a1 == 0 or f.startswith("evt_msg_print") and \
                    re.search(r"evt_mario_key_onoff|\b[GL]SWF?\(\w+\)\s*,\s*[1-9]", n.text):  # (else a mutter)
                if (at.level == "auto" or at.level == "enter" and f != "evt_mario_key_onoff") and n.name not in BY_HAND:
                    hit("SCENE", x.s, o.line, " ".join(o.args)[:60])
                elif at.act and at.act[0] in ("TOUCH", "EITHER"):
                    self.keys.append(Hit("SCENE", x.s, n, o.line, " ".join(o.args)[:60], at.act, x.need))
            elif f == "evt_npc_battle_start":
                hit("FIGHT", x.s, o.line, f)
            elif "countdown" in f and "start" in f:
                hit("CLOCK", x.s, o.line, f)
            elif f == "evt_bero_mapchange" and at.act and (literal(o.args[1]) or "")[:3] == self.map[:3] and \
                    literal(o.args[2]):
                # (a door or a hole of the area that changes the map itself: as shut as the room it leads to)
                self.trips.append((literal(o.args[1]), Hit("", x.s, n, o.line, " ".join(o.args)[:60], at.act, x.need)))
            elif f in ("evt_seq_set_seq", "evt_bero_mapchange"):
                hit("RIDE", x.s, o.line, " ".join(o.args)[:60])
            elif re.fullmatch(r"evt_mario_(set|hello|goodbye|kill|clear)_(ex)?party(_pos)?", f) and a1 != 0:
                hit("FOLLOWER", x.s, o.line, " ".join(o.args)[:60])
            elif f == "evt_mario_set_mode" and a1 != 0 or f == "memcard_write":
                hit("TOGETHER", x.s, o.line, " ".join(o.args)[:60])  # (the player is Peach or Bowser; the game saves)
            elif f in ("evt_pouch_party_join", "evt_pouch_party_left"):
                hit("PARTNER", x.s, o.line, f)

    @staticmethod
    def may_write(o, kind, i):
        """whether this line can write the word it names, as far as its shape says"""
        if o.name in WRITE_OPS:
            return re.match(r"%s\s*\(\s*%s\s*\)$" % (kind, i), o.args[0].strip()) is not None
        return o.name == "CALL" and not READS.match(o.args[0])

    def verdict(self, r, at, bits, line, hit, frm):
        v = self.J.verdict(r)
        if v is None:
            return
        if v == "unread":
            hit("UNREAD", bits, line, r.name)
        elif v[2].startswith("shut:"):
            hit("FIELD", bits, line, "%s: %s" % (v[2][5:], r.name))


def registered(T):
    """{map: its init script} from the RELs' _prolog"""
    out = {}
    for rel, t in T.files.items():
        if rel.startswith("rels/"):
            for m in re.finditer(r'relSetEvtAddr\s*\(\s*"(\w+)"\s*,\s*&?(\w+)', t):
                out.setdefault(m.group(1), []).append(T.find(m.group(2), rel))
    return out


def all_maps(trees):
    maps = set()
    for T in trees:
        maps |= set(registered(T))
        maps |= set(re.findall(r'\bMapData\s+\w+\s*=\s*\{\s*"(\w+)"', T.files["src/data/mapdata.c"]))
    return sorted(maps)


# ------------------------------------------------------------------ the story's own rules, read from fast travel's

def table_rows(path, name):
    t = csrc.drop_preproc(scan.strip_comments(open(os.path.join(ROOT, path), encoding="utf-8").read()))
    m = re.search(r"\b%s\[\]\s*=\s*\{" % name, t)
    if not m:
        raise SystemExit("gen_split_rooms: %s has no %s any more" % (path, name))
    e = csrc.match_brace(t, m.end() - 1)
    return [[c.strip() for c in csrc.split_top(r.strip()[1:-1])] for r in csrc.split_top(t[m.end():e]) if r.strip()]


def together():
    """[(area or map prefix, bits, why)]"""
    def num(e):
        if e == "NEVER":
            return STORY_MAX
        v = value(e)
        if v is None:
            raise SystemExit("gen_split_rooms: %s in fast travel's tables?" % e)
        return v
    out = []
    F = "port/src/common/fast_travel_pc.c"
    for r in table_rows(F, "kStory"):
        where = (r[1] if r[1] != "NULL" else r[0]).strip('"')
        a, b, c, d = (num(x) for x in r[2:6])
        out.append((where, between(a, b - 1) if b > a else 0, "the story keeps Mario in"))
        out.append((where, ALL & ~(between(c, d - 1) if d > c else 0), "no trip comes here then"))
    for r in table_rows(F, "kShutRooms"):
        out.append((r[0].strip('"'), between(num(r[1]), num(r[2]) - 1), "the ending"))
    S = "port/src/common/fast_travel_story_pc.c"
    for r in table_rows(S, "kStops") + table_rows(S, "kMid"):
        v = num(r[0])
        out.append((r[1].strip('"'), between(v, v), "a story step waits here"))
    a, b, c = (num(x) for x in ("STORY_STG1_00_PETAL_MEADOWS", "STORY_STG8_END_AFTER_THE_BATTLE",
                                "STORY_STG9_02_RETURN_TO_ROGUEPORT"))
    out.append(("", below(a), "the prologue"))
    out.append(("", between(b, c - 1), "the ending"))
    return out


# ------------------------------------------------------------------ what the port adds to rooms

PORT_TOUCH = re.compile(r"\b(_?sw(?:Byte)?(?:Set|Clear)|pouch(?:GetItem|AddCoin|SetCoin|AddStarPiece|AddKeepItem|RemoveItem|"
                        r"RemoveKeepItem|SetSuperCoin|ReceiveMail|AddItem)|itemEntry|npcEntry|mobjEntry|evtEntry|evtEntryType|"
                        r"seqSetSeq)\s*\(")
ONLINE_OFF = re.compile(r"\bportStateSyncOn\s*\(|\bportStateSyncCoopGuest\s*\(|\bportStateSyncCoopOn\s*\(")


def port_files(T):
    """{file: the maps it names} of port code that spawns, gives or writes something in the field"""
    maps = set(registered(T))
    out = {}
    for rel, t in T.files.items():
        if rel.startswith("port/src/") and "/headless/" not in rel and not rel.startswith("port/src/web") and \
                rel.endswith((".c", ".cpp", ".inc")) and PORT_TOUCH.search(t):
            out[os.path.basename(rel)] = sorted(maps & set(re.findall(r'"(\w+)"', t)))
    return out


# ------------------------------------------------------------------ everything together

def build(versions=("US", "JP", "EU")):
    F = Fields()
    missing = set()
    trees = [scan.Tree(v) for v in versions]
    rooms, judges = {}, []
    for m in all_maps(trees):
        rooms[m] = {"hits": [], "exits": {}, "read": False, "acts": {}, "jobs": set(), "trips": [], "leaves": []}
    for T in trees:
        J = Judge(T, F, missing)
        judges.append((T, J))
        for m, inits in registered(T).items():
            for init in inits:
                R = Room(T, J, init, m)
                rooms[m]["hits"] += R.hits
                rooms[m]["jobs"] |= R.jobs
                rooms[m]["trips"] += R.trips
                rooms[m]["leaves"] += R.leaves
                for k, v in R.acts.items():
                    rooms[m]["acts"][k] = rooms[m]["acts"].get(k, 0) | v
                rooms[m]["read"] = True
                for k, v in R.exits.items():
                    rooms[m]["exits"].setdefault(k, set()).update(v)
    for r in rooms.values():
        for act in [a for a in r["acts"] if a[0] == "EITHER"]:
            both = [(k, act[1]) for k in ("PRESS", "TOUCH")]
            for a in both:
                r["acts"][a] = r["acts"].get(a, 0) | r["acts"][act]
                r["hits"] += [Hit(h.why, h.bits, h.node, h.line, h.what, a, dict(h.need)) for h in r["hits"] if h.act == act]
                r["trips"] += [(to, Hit("", h.bits, h.node, h.line, h.what, a, dict(h.need))) for to, h in r["trips"] if h.act == act]
                r["jobs"] |= {(a, j) for x, j in r["jobs"] if x == act}
            del r["acts"][act]
            r["hits"] = [h for h in r["hits"] if h.act != act]
            r["trips"] = [x for x in r["trips"] if x[1].act != act]
            r["jobs"] = {x for x in r["jobs"] if x[0] != act}
    # (a script of the whole area, or of a train car with several sets: any room of that name)
    # the story writes counted by story_beats.py, each one found here too (it doesn't read win's rooms, whose files
    # are a folder deeper; split_count.py counts them all)
    beats = json.load(open(os.path.join(ROOT, BEATS), encoding="utf-8"))["sets"]
    unseen = []
    anyway = {}  # map -> the story writes found when its scenes for another entrance than a door's are read too

    def by_entrance(b):
        if b["map"] not in rooms:
            return False
        if b["map"] not in anyway:
            anyway[b["map"]] = {(h.node.file, h.what) for T, J in judges for init in registered(T).get(b["map"], ())
                                for h in Room(T, J, init, b["map"], False).hits if h.why == "STORY" and h.node}
        return any(f == b["file"] and w.endswith(b["name"]) for f, w in anyway[b["map"]])
    for b in beats:
        of = [rooms[b["map"]]] if b["map"] in rooms else [r for m, r in rooms.items() if m.startswith(b["map"] + "_")]
        if any(h.why == "STORY" and h.node and h.node.file == b["file"] and h.what.endswith(b["name"])
               for r in of for h in r["hits"]) or by_entrance(b):
            continue
        unseen.append(b)
        for r in of:
            r["hits"].append(Hit("STORY", below(b["value"]), None, b["line"], "story = %s (%s)" % (b["name"], b["file"])))
    # the port's own additions
    for f, maps in sorted(port_files(trees[0]).items()):
        rows = [r for r in F.rows if r[0] == "portfile" and r[1].split()[0] == f]
        F.used.update(rows)
        if not rows:
            missing.add("%s spawns, gives or saves something in the field and has no verdict (portfile) in %s" % (f, FIELDS))
            for m in maps:
                rooms[m]["hits"].append(Hit("UNREAD", ALL, None, 0, "%s not judged" % f))
        for r in rows:
            if r[2].startswith("shut:"):
                for m in r[1].split()[1:] or maps:
                    rooms[m]["hits"].append(Hit("FIELD", ALL, None, 0, "%s: %s" % (r[2][5:], f)))
    # ways in and out
    for r in rooms.values():
        if not r["read"]:
            r["hits"].append(Hit("UNREAD", ALL, None, 0, "no script of this map in any version"))
    tog = together()
    for m, r in rooms.items():
        for pat, a, b, why in HAND:
            if fnmatch.fnmatchcase(m, pat):
                r["hits"].append(Hit("TOGETHER", between(a, (STORY_MAX if b is None else b) - 1), None, 0, why))
        for where, bits, why in tog:
            if bits and m.startswith(where):
                r["hits"].append(Hit("TOGETHER", bits, None, 0, why))
    for m, r in rooms.items():  # (an exit that sets the very flag its next room is shut by: a trip that plays by itself)
        for f, v, h in r["leaves"]:
            for to in sorted(x for x in r["exits"].get(h.act[1], ()) if x in rooms and x[:3] == m[:3]):
                bits = 0
                for q in rooms[to]["hits"]:
                    bits |= q.bits if q.act is None and (f, v) in q.need else 0
                if bits & h.bits:
                    r["hits"].append(Hit("RIDE", bits & h.bits, h.node, h.line, h.what + ", which shuts " + to, h.act, dict(h.need)))
    before = None
    while before != sum(len(r["hits"]) for r in rooms.values()):  # (a room shut for want of a way out shuts its doors)
        before = sum(len(r["hits"]) for r in rooms.values())
        for r in rooms.values():
            for to, h in r["trips"]:
                bits = h.bits & ~(open_bits(rooms[to]) if to in rooms else 0) & ~shut_bits(r, h.act).get("RIDE", 0)
                done = r.setdefault("rides", collections.defaultdict(int))
                bits &= ~done[h.act, h.need]
                if bits:
                    done[h.act, h.need] |= bits
                    r["hits"].append(Hit("RIDE", bits, h.node, h.line, h.what, h.act, dict(h.need)))
        for r in rooms.values():
            bits = ALL
            for name, maps in r["exits"].items():
                if any(maps):
                    bits &= ~open_bits(r, ("EXIT", name))
            bits &= ~shut_bits(r).get("WAY", 0)
            if bits and r["read"]:
                r["hits"].append(Hit("WAY", bits, None, 0, "no way out on foot"))
    return F, rooms, missing, unseen, beats, story_writes(trees)


def shut_bits(r, act=None):
    by = collections.defaultdict(int)
    for h in r["hits"]:
        if h.act == act and not h.need:
            by[h.why] |= h.bits
    return by


def sometimes(r, act=None):
    """[(from, to, reason, ((flag, value), ...))]: shut there only while those flags are so"""
    rest = ALL
    for b in shut_bits(r, act).values():
        rest &= ~b
    by = collections.defaultdict(int)
    for h in r["hits"]:
        if h.act == act and h.need:
            by[h.why, tuple(sorted(h.need))] |= h.bits & rest
    out = []
    done = collections.defaultdict(int)  # conditions -> bits, whatever the reason
    for (why, need), bits in sorted(by.items(), key=lambda x: (len(x[0][1]), ORDER.index(x[0][0]), x[0][1])):
        for n in range(1, len(need) + 1):
            for c in itertools.combinations(need, n):
                bits &= ~done.get(c, 0)
        done[need] |= bits
        out += [(a, b, why, need) for a, b in ranges(bits)]
    return out


def stretches(r, act=None):
    """[(from, to, reason or None)] over the whole story, of the room or of one act in it"""
    by = shut_bits(r, act)
    out = []
    for s in range(STORY_MAX):
        why = next((k for k in ORDER if by.get(k, 0) >> s & 1), None)
        if out and out[-1][2] == why:
            out[-1][1] = s + 1
        else:
            out.append([s, s + 1, why])
    return out


def cite(r, why, a, b, act=None, need=()):
    """the line that says it"""
    hs = [h for h in r["hits"] if h.act == act and h.why == why and h.bits & between(a, b - 1) and
          tuple(sorted(h.need)) == need]
    if why == "STORY":
        hs.sort(key=lambda h: -(value(h.what.split()[2]) or 0) if h.what.startswith("story = ") else 0)
    else:
        hs.sort(key=lambda h: (-bin(h.bits & between(a, b - 1)).count("1"), h.where(), h.what))
    h = hs[0]
    where = "%s:%d, " % (os.path.basename(h.node.file), h.line) if h.node else ""
    return (where + re.sub(r"\s+", " ", h.what)).replace("*/", "* /").replace("/*", "/ *")[:110]


def story_writes(trees):
    """{(file, line)} of every script line that sets the story, in any version"""
    return {(n.file, o.line) for T in trees for n in T.nodes.values() if n.kind == "evt" for o in n.ops
            if o.name in WRITE_OPS and o.args and var(o.args[0]) == STORY}


def open_bits(r, act=None):
    bits = ALL
    for b in shut_bits(r, act).values():
        bits &= ~b
    return bits


def act_rows(r, act):
    """the act's stretches, told only where the room itself is open (between those the neighbours' answer runs on)"""
    room = open_bits(r)
    out = []
    for a, b, why in stretches(r, act):
        if not room & between(a, b - 1):
            continue
        if out and out[-1][2] == why:
            out[-1][1] = b
        else:
            out.append([out[-1][1] if out else 0, b, why])
    if out:
        out[-1][1] = STORY_MAX
    return out


def flag_code(f, v):
    """a condition as the table has it: n + 1 while flag n is set, -(n + 1) while it is clear; the area's from 10000"""
    n = f[1] + (10000 if f[0] == "LSWF" else 0) + 1
    return n if v else -n


def when(need):
    return "{%s}" % ", ".join([str(flag_code(f, v)) for f, v in need] or ["0"])


def flag_names():
    out = {}
    for k, v in scan.constants().items():
        if k.startswith("GSWF_"):
            out.setdefault(v, k[5:])
    return out


def said(need, names):
    return " and ".join("%s %s" % (names.get(f[1], "GSWF %d" % f[1]) if f[0] == "GSWF" else "LSWF %d" % f[1],
                                   "set" if v else "clear") for f, v in need)


def to(b):
    return "SPLIT_NEVER" if b == STORY_MAX else str(b)


def c_name(s):
    return '"%s"' % s


def word_ranges(F):
    """[(kind, first, last, verdict)] of the saved words and flags, for what a bundle may hold"""
    out = []
    for kind, size in (("GSW", 0x800), ("GSWF", 0x2000)):
        for i in range(size):
            r = (F.words.get(i) if kind == "GSW" else F.flag_row(i)) or F.port_row(kind, i)
            v = "SHUT" if r is None or r[2].startswith("shut:") else {"shared": "SHARED", "adds": "ADDS"}.get(r[2], "OWN")
            if kind == "GSW" and i == 0:
                v = "SHUT"  # (the story: never by a far room)
            if out and out[-1][0] == kind and out[-1][3] == v:
                out[-1][2] = i
            else:
                out.append([kind, i, i, v])
    return [r for r in out if r[3] != "SHUT"]


def emit(rooms, writes, F):
    names = flag_names()
    o = ["/* Generated by tools/port/gen_split_rooms.py from the rooms' scripts: don't edit. Which rooms a guest may be in",
         " * alone, at which story values (GSW_STORY_PROGRESS: from, up to but not to), and why not. Every map of the game",
         " * has rows for the whole story; a map that isn't here is shut. After each row, the script line behind it.",
         " *",
         " * A room open here is shut all the same while a row of kSplitSometimes holds: a scene waits there until its flag",
         " * says it has played. So ask again whenever the story, a flag or the Trouble Center's job changes, not only at",
         " * the door. What may be done inside an open room is split_acts.inc's.",
         " *", " * Include it in one C file; nothing here reads or writes the game. */", "",
         "#include <string.h>", "",
         "#define SPLIT_NEVER 9999", "", "/* X(name, what a player is told, English) */", "#define SPLIT_WHY(X) \\",
         '    X(OPEN, "") \\']
    o += ['    X(%s, "%s")%s' % (k, t, " \\" if i + 1 < len(REASONS) else "") for i, (k, t) in enumerate(REASONS)]
    o += ["", "#define SPLIT_WHY_ENUM_(name, text) SPLIT_##name,",
          "typedef enum SplitWhy { SPLIT_WHY(SPLIT_WHY_ENUM_) SPLIT_WHY_COUNT } SplitWhy;",
          "#undef SPLIT_WHY_ENUM_", "",
          "/* a saved flag's value now: a GSWF's number, or SPLIT_LOCAL and up the area's LSWF */",
          "#define SPLIT_LOCAL 10000", "typedef int (*SplitFlag)(int flag);", "",
          "typedef struct SplitRoom {", "    const char* map;", "    short from, to; /* story values */",
          "    short why;      /* SplitWhy: SPLIT_OPEN, else why it is shut */", "} SplitRoom;", "",
          "/* sorted by map, then by story */", "static const SplitRoom kSplitRooms[] = {"]
    for m in sorted(rooms):
        for a, b, why in stretches(rooms[m]):
            row = '    {"%s", %d, %s, SPLIT_%s},' % (m, a, to(b), why or "OPEN")
            o.append(row + (" /* %s */" % cite(rooms[m], why, a, b) if why else ""))
    o += ["};", "", "/* also shut while every flag of a row is so: n + 1 when flag n is set, -(n + 1) when it is clear, 0 none */",
          "typedef struct SplitSometimes {", "    const char* map;", "    short from, to, why;", "    short flags[3];",
          "} SplitSometimes;", "", "static const SplitSometimes kSplitSometimes[] = {"]
    for m in sorted(rooms):
        for a, b, why, need in sometimes(rooms[m]):
            o.append('    {"%s", %d, %s, SPLIT_%s, %s}, /* %s: %s */' %
                     (m, a, to(b), why, when(need), said(need, names), cite(rooms[m], why, a, b, None, need)))
    o += ["};", "", "/* rooms with a part in a job of the Trouble Center: shut while that job is on (-1: while any is) */",
          "typedef struct SplitJob {", "    const char* map;", "    short job; /* GSW_TROUBLE_ACTIVE */", "} SplitJob;", "",
          "static const SplitJob kSplitJobs[] = {"]
    for m in sorted(rooms):
        js = {j for act, j in rooms[m]["jobs"] if act is None}
        for j in [-1] if -1 in js else sorted(js):
            if open_bits(rooms[m]):
                o.append('    {"%s", %d},' % (m, j))
    o += ["};", "",
          "/* what a far room may do with the saved words and flags (tests/port/split_fields.txt). One that isn't here is",
          " * never changed by a far room: a bundle with it is refused */",
          "typedef enum SplitWord {",
          "    SPLIT_WORD_SHUT,",
          "    SPLIT_WORD_SHARED, /* goes in a bundle: what it was and what it is */",
          "    SPLIT_WORD_ADDS,   /* goes in a bundle as what was added */",
          "    SPLIT_WORD_OWN     /* stays in this game, whatever the host's says; never in a bundle */",
          "} SplitWord;", "", "typedef struct SplitWords {", "    short flags; /* 1: GSWF, 0: GSW */",
          "    short first, last, how;", "} SplitWords;", "", "static const SplitWords kSplitWords[] = {"]
    o += ["    {%d, %d, %d, SPLIT_WORD_%s}," % (k == "GSWF", a, b, v) for k, a, b, v in word_ranges(F)]
    n = collections.Counter(w[0] for w in writes)
    o += ["};", "", "/* The story writes read, by file (split_count.py counts them another way):"]
    line = " *"
    for f in sorted(n):
        if len(line) + len(f) > 112:
            o.append(line)
            line = " *"
        line += " %s=%d" % (f, n[f])
    o += [line + " */", "",
          "#define SPLIT_COUNT_(t) (sizeof(t) / sizeof((t)[0]))", "",
          "/* 1 when every flag of a row is as it says */",
          "static inline int splitFlagsSo(const short* flags, int count, SplitFlag flag) {",
          "    int i;",
          "    for (i = 0; i < count && flags[i] != 0; i++) {",
          "        const int set = flags[i] > 0;",
          "        if (flag != NULL && (flag((set ? flags[i] : -flags[i]) - 1) != 0) != set) {",
          "            return 0;", "        }", "    }", "    return 1; /* (nobody to ask: as if so, which shuts) */", "}", "",
          "/* why a guest may not be alone in the map now: SPLIT_OPEN when they may. job: GSW_TROUBLE_ACTIVE */",
          "static inline SplitWhy splitRoomWhy(const char* map, int story, int job, SplitFlag flag) {",
          "    size_t i;", "    SplitWhy why = SPLIT_UNREAD; /* (not listed: shut) */",
          "    if (map == NULL) {", "        return why;", "    }",
          "    for (i = 0; i < SPLIT_COUNT_(kSplitRooms); i++) {",
          "        if (story >= kSplitRooms[i].from && story < kSplitRooms[i].to && strcmp(kSplitRooms[i].map, map) == 0) {",
          "            why = (SplitWhy)kSplitRooms[i].why;", "            break;",
          "        }", "    }",
          "    for (i = 0; why == SPLIT_OPEN && i < SPLIT_COUNT_(kSplitSometimes); i++) {",
          "        const SplitSometimes* s = &kSplitSometimes[i];",
          "        if (story >= s->from && story < s->to && strcmp(s->map, map) == 0 && splitFlagsSo(s->flags, 3, flag)) {",
          "            why = (SplitWhy)s->why;", "        }", "    }",
          "    for (i = 0; why == SPLIT_OPEN && job != 0 && i < SPLIT_COUNT_(kSplitJobs); i++) {",
          "        if ((kSplitJobs[i].job == job || kSplitJobs[i].job < 0) && strcmp(kSplitJobs[i].map, map) == 0) {",
          "            why = SPLIT_FIELD;", "        }", "    }",
          "    return why;", "}", "",
          "/* what a far room may do with GSWF (flags 1) or GSW number n */",
          "static inline SplitWord splitWordHow(int flags, int n) {",
          "    size_t i;", "    for (i = 0; i < SPLIT_COUNT_(kSplitWords); i++) {",
          "        if (kSplitWords[i].flags == flags && n >= kSplitWords[i].first && n <= kSplitWords[i].last) {",
          "            return (SplitWord)kSplitWords[i].how;", "        }", "    }",
          "    return SPLIT_WORD_SHUT;", "}", "",
          "/* its words (English), \"\" when open */",
          "static inline const char* splitWhyText(SplitWhy why) {",
          "#define SPLIT_WHY_TEXT_(name, text) text,",
          "    static const char* const kText[] = {SPLIT_WHY(SPLIT_WHY_TEXT_)};",
          "#undef SPLIT_WHY_TEXT_",
          "    return (unsigned)why < SPLIT_WHY_COUNT ? kText[why] : kText[SPLIT_UNREAD];", "}", ""]
    return "\n".join(o)


def emit_acts(rooms):
    names = flag_names()
    o = ["/* Generated by tools/port/gen_split_rooms.py from the rooms' scripts: don't edit. What a guest who is alone in an",
         " * open room (split_rooms.inc, included first) may begin there: the talks, doors and things that run a script of",
         " * the room. Ask before the script begins. One that isn't listed is shut, so an NPC or a thing Paper Cut adds to a",
         " * room is shut until it has a row. Story values and flags as in split_rooms.inc; the line behind each no is after",
         " * it. A thing that runs no script (a block, an item, a plain way out) isn't asked about.",
         " *"]
    o += [" *   SPLIT_%-6s %s" % (k, w) for k, w in KINDS]
    o += [" *", " * The name \"*\": the shop or the inn there; for a PRESS, a TOUCH or a THING, those whose name the script works out",
          " * (the houses' plain doors), when their own name has no row. */", "",
          "typedef enum SplitKind { %s } SplitKind;" % ", ".join("SPLIT_" + k for k, _w in KINDS), "",
          "typedef struct SplitAct {", "    const char* map;", "    short kind; /* SplitKind */", "    const char* name;",
          "    short from, to, why; /* SPLIT_OPEN, or why it is shut */",
          "    short flags[3];      /* a no that holds only while these flags are so; 0 always */",
          "    short job;           /* a no that holds only while this job of the Trouble Center is on (-1: any); 0 always */",
          "} SplitAct;", "",
          "/* by map, kind and name. The rows without flags or a job cover the whole story; the others say more */",
          "/* font_chars: off (the rooms' own names, compared with the game's, never drawn) */",
          "static const SplitAct kSplitActs[] = {"]
    for m in sorted(rooms):
        r = rooms[m]
        if not open_bits(r):
            continue
        for act in sorted(r["acts"]):
            head = '    {"%s", SPLIT_%s, %s, ' % (m, act[0], c_name(act[1]))
            for a, b, why in act_rows(r, act):
                o.append("%s%d, %s, SPLIT_%s, {0}, 0},%s" %
                         (head, a, to(b), why or "OPEN", " /* %s */" % cite(r, why, a, b, act) if why else ""))
            for a, b, why, need in sometimes(r, act):
                if open_bits(r) & between(a, b - 1):
                    o.append("%s%d, %s, SPLIT_%s, %s, 0}, /* %s: %s */" % (head, a, to(b), why, when(need), said(need, names),
                                                                        cite(r, why, a, b, act, need)))
            js = {j for x, j in r["jobs"] if x == act}
            for j in [-1] if -1 in js else sorted(js):
                o.append("%s0, SPLIT_NEVER, SPLIT_FIELD, {0}, %d}," % (head, j))
    o += ["};", "/* font_chars: on */", "",
          "/* why a lone guest may not begin this now: SPLIT_OPEN when they may (ask splitRoomWhy about the room itself) */",
          "static inline SplitWhy splitActWhy(const char* map, SplitKind kind, const char* name, int story, int job,",
          "                                   SplitFlag flag) {",
          "    size_t i;", "    int any;", "    if (map == NULL || name == NULL) {", "        return SPLIT_UNREAD;", "    }",
          "    for (any = 0; any < 2; any++) { /* (its own rows, else those of \"*\") */",
          "        const char* want = any ? \"*\" : name;", "        int found = 0;", "        SplitWhy why = SPLIT_OPEN;",
          "        for (i = 0; i < SPLIT_COUNT_(kSplitActs); i++) {",
          "            const SplitAct* a = &kSplitActs[i];",
          "            if (a->kind != (short)kind || story < a->from || story >= a->to || strcmp(a->map, map) != 0 ||",
          "                strcmp(a->name, want) != 0) {",
          "                continue;", "            }",
          "            if (a->flags[0] == 0 && a->job == 0) {", "                found = 1;",
          "            } else if (!splitFlagsSo(a->flags, 3, flag) || (a->job != 0 && (job == 0 || (a->job > 0 && a->job != job)))) {",
          "                continue;", "            }",
          "            if (why == SPLIT_OPEN) {", "                why = (SplitWhy)a->why;", "            }", "        }",
          "        if (found) {", "            return why;", "        }", "    }",
          "    return SPLIT_UNREAD; /* (not listed: shut) */", "}", ""]
    return "\n".join(o)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--why")
    ap.add_argument("--count", action="store_true")
    ap.add_argument("--versions", default="US,JP,EU", help="for a quick look only")
    a = ap.parse_args()
    F, rooms, missing, unseen, beats, writes = build(a.versions.split(","))
    if a.why:
        for m in sorted(x for x in rooms if fnmatch.fnmatchcase(x, a.why)):
            print("==", m, [(x, y, w or "OPEN") for x, y, w in stretches(rooms[m])])
            seen = set()
            for h in rooms[m]["hits"]:
                k = (h.why, h.where(), h.what, h.bits, h.act)
                if k not in seen:
                    seen.add(k)
                    print("  %-9s %-20s %s %s | %s" % (h.why, "%s %s" % h.act if h.act else "room", ranges(h.bits)[:5], h.where(), h.what))
            print("  acts", ", ".join("%s %s" % k for k in sorted(rooms[m]["acts"])), "| jobs", sorted(rooms[m]["jobs"], key=str))
            print("  exits", {k: sorted(map(str, v)) for k, v in rooms[m]["exits"].items()})
        return 0
    if a.count:
        count(rooms)
        return 0
    err = check_fields(F) + sorted(missing)
    for r in F.rows:
        if r not in F.used and r[0] != "gsw":
            err.append("%s:%d: %s %s: nothing by that name any more" % (FIELDS, r[4], r[0], r[1]))
    if unseen:
        print("%d of the %d story writes aren't reached from their room's init (shut below each): %s" %
              (len(unseen), len(beats), ", ".join("%s %s" % (b["map"], b["value"]) for b in unseen[:12])))
    for out, text in ((OUT, emit(rooms, writes, F)), (ACTS, emit_acts(rooms))):
        path = os.path.join(ROOT, out)
        if a.check:
            old = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
            if old != text:
                err.append("%s is old: run tools/port/gen_split_rooms.py" % out)
        else:
            open(path, "w", encoding="utf-8", newline="\n").write(text)
    for e in err:
        print("split_rooms:", e)
    n = sum(1 for r in rooms.values() if any(w is None for _a, _b, w in stretches(r)))
    print("split_rooms: %d maps, %d open at some point, %d problems" % (len(rooms), n, len(err)))
    return 1 if err else 0


def count(rooms):
    names = {v: k for k, v in scan.constants().items() if k.startswith("STORY_")}
    marks = [("ch%d" % c, value("STORY_STG%d_00_%s" % (c, "")) or min(v for v, k in names.items() if k.startswith("STORY_STG%d" % c)))
             for c in range(1, 9)] + [("after", value("STORY_STG9_02_RETURN_TO_ROGUEPORT"))]
    area = collections.defaultdict(list)
    for m, r in rooms.items():
        bits = open_bits(r)
        maybe = 0
        for a, b, _why, _need in sometimes(r):
            maybe |= between(a, b - 1)
        area[m.split("_")[0]].append((m, bits, bits & ~maybe))
    print("rooms open to a lone guest at the start of each chapter, and ever (with no job of the Trouble Center on; a "
          "room a flag\ncan shut counts as open, and the last line leaves it out)\narea  maps " + " ".join("%5s" % n for n, _v in marks) + "  ever")
    tot = collections.Counter()
    for k in sorted(area):
        row = [sum(1 for _m, b, _s in area[k] if b >> v & 1) for _n, v in marks]
        ever = [m for m, b, _s in area[k] if b]
        for i, x in enumerate(row):
            tot[i] += x
        if ever:
            print("%-5s %4d " % (k, len(area[k])) + " ".join("%5d" % x for x in row) + "  %4d  %s" % (len(ever), " ".join(ever)))
    print("all   %4d " % len(rooms) + " ".join("%5d" % tot[i] for i in range(len(marks))) + "  %4d" %
          sum(1 for k in area for _m, b, _s in area[k] if b))
    print("sure       " + " ".join("%5d" % sum(1 for k in area for _m, _b, s in area[k] if s >> v & 1) for _n, v in marks) +
          "  %4d" % sum(1 for k in area for _m, _b, s in area[k] if s))
    print("\nrooms that would open if one reason were dropped:")
    for why in ORDER:
        n = 0
        for r in rooms.values():
            by = shut_bits(r)
            rest = 0
            for k, b in by.items():
                rest |= b if k != why else 0
            n += rest != ALL and rest | by.get(why, 0) == ALL
        print("  %-9s %d" % (why, n))


if __name__ == "__main__":
    sys.exit(main())
