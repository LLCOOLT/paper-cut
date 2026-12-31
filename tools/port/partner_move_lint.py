#!/usr/bin/env python3
"""The added partners' moves (port/src/common) against their list of targets: read as text, macros spelled out.

  1. a script that asks GetSelectNextEnemy and, on any way on from there, GetSelectEnemy without a SamplingEnemy between:
     GetSelectNextEnemy ends at -1 and leaves the list's place past its end, so GetSelectEnemy reads outside the list
     (its first foe for ever, or one of an older list that is gone). To go round: portNextStandingTarget; back to the
     first: portFirstTargetAgain (port/include/port/ko_at0.h).
  2. a weapon whose move goes from foe to foe (TARGET_CLASS_MULTIPLE, or no TARGET_CLASS_SINGLE and its script asks
     GetSelectNextEnemy) without TARGET_CLASS_MAIN_PARTS: a boss with a main and an important part (Hooktail, Magnus) stands in its list twice
     and is hit twice.

  3. a move that ends a foe's reaction (evtDeleteID of its damageEventId), or takes a foe out of the fight itself
     (KillUnit), in a file that never asks for the foe's own blow-away event (data 58): that one settles what hangs on the foe at its end (Cortez's list of weapons, a Magikoopa's clones).
  4. a script that goes back with portFirstTargetAgain and asks for that foe's place (GetHitPos, GetPos) without asking
     first whether there is one: -1 when every one is gone.
  5. a move ended from outside (evtDeleteID of a unit's attackEventId) without portPartnerMoveCut before it: an added
     partner's stays tipped, faded or in the air, its own end never played.

  python tools/port/partner_move_lint.py [--self-test]      exit 1 on a finding
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCRIPT = re.compile(r"EVT_BEGIN\(\s*(\w+)\s*\)(.*?)EVT_END", re.S)
WEAPON = re.compile(r"\bBattleWeapon\s+(\w+)\s*(?:PORT_STATE_DATA\s*)?=\s*\{(.*?)\n\};", re.S)
DEFINE = re.compile(r"^#define (\w+)(\([^)\n]*\))?((?:[^\n]*\\\n)*[^\n]*)\n", re.M)
STEP = re.compile(r"btlevtcmd_(GetSelectNextEnemy|GetSelectEnemy|SamplingEnemy)\b|\b(LABEL|GOTO)\((\d+)\)|\b(CALL_CHILD)\((\w+)\)")

FUNCTION = re.compile(r"^(?:static )?[\w *]*?\b(?:USER_FUNC\()?(\w+)\)?(?:\([^;{}]*\))? \{\n(.*?)^\}", re.M | re.S)
# (who may end one: a foe let go that a move held, never one that is leaving; two games of a shared battle put level)
MAY_END = {"releaseHeld", "followStillFrame"}
# (who may end a move with no clean-up: a unit's own next phase, that comes between turns)
MAY_CUT = {"BattlePhaseEventStartDeclare"}
FUNCTION_ANY = re.compile(r"^(?:static )?[\w *]*?\b(?:PORT_HOOKABLE\(|USER_FUNC\()?(\w+)\)?(?:\([^;{}]*\))? \{\n(.*?)^\}", re.M | re.S)
CUT = re.compile(r"evtDeleteID\(\s*\w+->attackEventId|(\w+) = \w+->attackEventId;(?:(?!\1 = ).)*?evtDeleteID\(\1\)", re.S)


def plain(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def macros(text):
    return {m.group(1): (m.group(2), m.group(3).replace("\\\n", " ")) for m in DEFINE.finditer(text)}


def spell(body, table):
    """body with the file's own macros spelled out (their arguments kept beside them: enough to find the calls)"""
    def one(m):
        name = m.group(1)
        return table[name][1] + " " if name in table else m.group(0)
    for _ in range(5):
        new = re.sub(r"\b([A-Z][A-Z0-9_]{2,})\b(?!\s*\()", one, body)
        # with arguments: the macro's text, then what it was given (a call can be an argument)
        new = re.sub(r"\b([A-Z][A-Z0-9_]{2,})\(((?:[^()]|\((?:[^()]|\([^()]*\))*\))*)\)",
                     lambda m: table[m.group(1)][1] + " " + m.group(2) if table.get(m.group(1), (None,))[0] else m.group(0), new)
        if new == body:
            break
        body = new
    return body


def steps(body):
    return [(m.group(1) or m.group(2) or m.group(4), m.group(3) or m.group(5)) for m in STEP.finditer(body)]


def past_end(body):
    """a GetSelectEnemy that can come after a GetSelectNextEnemy with no new list between"""
    st = steps(body)
    label = {a: i for i, (k, a) in enumerate(st) if k == "LABEL"}
    for i, (kind, _) in enumerate(st):
        if kind != "GetSelectNextEnemy":
            continue
        todo, seen = [i + 1], set()
        while todo:
            j = todo.pop()
            if j in seen or j >= len(st):
                continue
            seen.add(j)
            k, a = st[j]
            if k == "GetSelectEnemy":
                return True
            if k == "SamplingEnemy":
                continue
            if k == "GOTO" and a in label:
                todo.append(label[a])  # (and on: the GOTO may stand in an IF)
            todo.append(j + 1)
    return False


def unasked(body):
    """a foe's place asked for after portFirstTargetAgain, with no question for -1 between"""
    for m in re.finditer(r"portFirstTargetAgain,\s*(LW\(\d+\))", body):
        rest = body[m.end():]
        use = re.search(r"btlevtcmd_Get(?:Hit)?Pos,\s*" + re.escape(m.group(1)), rest)
        if use and not re.search(r"IF_INT_(?:NOT_)?EQUAL\(\s*%s\s*,\s*-1\s*\)" % re.escape(m.group(1)), rest[:use.start()]):
            return True
    return False


def check(name, text, beside=""):
    """beside: the files that #include this one (a move's functions may stand there, its scripts here)"""
    found = []
    text = plain(text)
    table = macros(text)
    scripts = {m.group(1): spell(m.group(2), table) for m in SCRIPT.finditer(text)}
    for s, body in scripts.items():
        if past_end(body):
            found.append("%s: %s: GetSelectEnemy after GetSelectNextEnemy reads past the end of the targets" % (name, s))
        if unasked(body):
            found.append("%s: %s: the first target's place without asking whether one is left (-1)" % (name, s))

    def goes_on(s, depth=0):
        body = scripts.get(s, "")
        return "GetSelectNextEnemy" in body or "portNextStandingTarget" in body or (
            depth < 3 and any(goes_on(c, depth + 1) for c in re.findall(r"CALL_CHILD\((\w+)\)", body)))

    for m in WEAPON.finditer(text):
        body = spell(m.group(2), table)
        flags = re.search(r"\.targetClassFlags\s*=([^,]*),", body)
        script = re.search(r"\.attackEvtScript\s*=\s*(?:\(void\*\))?\s*&?(\w+)", body)
        if flags is None or "TARGET_CLASS_MAIN_PARTS" in flags.group(1):
            continue
        if "TARGET_CLASS_ONLY_MARIO" in flags.group(1) or "TARGET_CLASS_NO_OPPOSING_ALLIANCE" in flags.group(1):
            continue  # (his own side: one part each)
        if "TARGET_CLASS_MULTIPLE" in flags.group(1) or ("TARGET_CLASS_SINGLE" not in flags.group(1) and script and
                                                         goes_on(script.group(1))):
            found.append("%s: %s: goes from foe to foe without TARGET_CLASS_MAIN_PARTS (a boss's two parts are hit "
                         "as two foes)" % (name, m.group(1)))
    for m in FUNCTION.finditer(text):
        if re.search(r"evtDeleteID\(\s*\w+->damageEventId", m.group(2)) and m.group(1) not in MAY_END and \
                not re.search(r"BtlUnit_CheckData\(\s*\w+,\s*58\s*\)", m.group(2)):
            found.append("%s: %s: ends a foe's reaction without asking for its own blow-away event (data 58)" %
                         (name, m.group(1)))
    if not re.search(r"BtlUnit_CheckData\([^;]*,\s*58\s*\)", text + plain(beside)):
        for s, body in scripts.items():
            if re.search(r"btlevtcmd_KillUnit,\s*LW\(3\)", body):
                found.append("%s: %s: takes a foe out of the fight without asking for its own blow-away event (data 58)" %
                             (name, s))
    return found


def cuts(name, text):
    """who ends a unit's move with no clean-up of an added partner's"""
    found = []
    for m in FUNCTION_ANY.finditer(plain(text)):
        at = CUT.search(m.group(2))
        if at and m.group(1) not in MAY_CUT and "portPartnerMoveCut(" not in m.group(2)[:at.start()]:
            found.append("%s: %s: ends a unit's move without portPartnerMoveCut before it" % (name, m.group(1)))
    return found


TEST = """
#define ASK CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
#define ALL .targetClassFlags = TARGET_CLASS_NO_SELF | TARGET_CLASS_MULTIPLE,
static EVT_BEGIN(bad_after)
    ASK
    LABEL(10)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        ASK
    END_IF
EVT_END()
static EVT_BEGIN(bad_round)
    LABEL(10)
    ASK
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    GOTO(10)
EVT_END()
static EVT_BEGIN(good_list)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    CALL(btlevtcmd_SamplingEnemy, LW(3), LW(4))
    ASK
EVT_END()
static EVT_BEGIN(good_loop)
    ASK
    LABEL(10)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    GOTO(10)
EVT_END()
static BattleWeapon sBadAll = {
    ALL .attackEvtScript = bad_after,
};
static BattleWeapon sBadLoop = {
    .targetClassFlags = TARGET_CLASS_NO_SELF, .attackEvtScript = good_loop,
};
static BattleWeapon sGood = {
    .targetClassFlags = TARGET_CLASS_NO_SELF | TARGET_CLASS_MAIN_PARTS, .attackEvtScript = good_loop,
};
static USER_FUNC(badEnds) {
    evtDeleteID(unit->damageEventId);
}
static void goodEnds(BattleUnit* unit) {
    if (!BtlUnit_CheckData(unit, 58)) {
        evtDeleteID(unit->damageEventId);
    }
}
"""


KILL = """
static EVT_BEGIN(bad_kill)
    CALL(btlevtcmd_KillUnit, LW(3), 0)
EVT_END()
"""
AGAIN = """
#define RATING CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
static EVT_BEGIN(bad_again)
    CALL(portFirstTargetAgain, LW(3), LW(4))
    RATING
EVT_END()
static EVT_BEGIN(good_again)
    CALL(portFirstTargetAgain, LW(3), LW(4))
    IF_INT_NOT_EQUAL(LW(3), -1)
        RATING
    END_IF
EVT_END()
"""


ENDS = """
static void badCut(void) {
    evtDeleteID(u->attackEventId);
    portPartnerMoveCut(u);
}
s32 PORT_HOOKABLE(badCutById)(BattleUnit* unit) {
    id = unit->attackEventId;
    if (id) {
        evtDeleteID(id);
    }
}
static void goodCut(void) {
    if (evtCheckID(u->attackEventId)) {
        portPartnerMoveCut(u);
        evtDeleteID(u->attackEventId);
    }
    id = u->attackEventId;
    evtDeleteID(id);
}
static void goodOther(void) {
    id = u->attackEventId;
    id = u->waitEventId;
    evtDeleteID(id);
}
"""


def self_test():
    """what the lint makes of the made-up moves above, if it isn't what it should"""
    got = [f.split(":")[1].strip() for f in check("t", TEST) + check("t", KILL) + check("t", AGAIN) + cuts("t", ENDS)]
    want = ["bad_after", "bad_round", "sBadAll", "sBadLoop", "badEnds", "bad_kill", "bad_again", "badCut", "badCutById"]
    return [] if got == want else ["the self-test finds %r" % got]


def problems():
    """the findings, a line each (testpass.py lint runs it too)"""
    files = sorted(glob.glob(os.path.join(ROOT, "port", "src", "common", "*.c")) +
                   glob.glob(os.path.join(ROOT, "port", "src", "common", "pm64_moves", "*.inc")))
    found, scripts = self_test(), 0
    whole = {}
    for f in files:
        with open(f, encoding="utf-8", errors="replace") as h:
            whole[f] = h.read()
    for f in files:
        with open(f, encoding="utf-8", errors="replace") as h:
            text = h.read()
        if not re.search("btlevtcmd_GetSelect|btlevtcmd_KillUnit|BattleWeapon|damageEventId", text):
            continue
        scripts += len(SCRIPT.findall(text))
        beside = "".join(t for g, t in whole.items() if g.endswith(".inc") and '#include "%s"' % os.path.basename(f) in t)
        found += check(os.path.relpath(f, ROOT).replace("\\", "/"), text, beside)
    ends = 0
    for f in sorted(glob.glob(os.path.join(ROOT, "port", "src", "common", "*.c")) +
                    glob.glob(os.path.join(ROOT, "port", "src", "common", "*.inc")) +
                    glob.glob(os.path.join(ROOT, "src", "battle", "*.c"))):
        with open(f, encoding="utf-8", errors="replace") as h:
            text = h.read()
        if "attackEventId" in text and "evtDeleteID" in text:
            ends += len(CUT.findall(plain(text)))
            found += cuts(os.path.relpath(f, ROOT).replace("\\", "/"), text)
    if ends < 3:
        found.append("only %d places that end a unit's move read" % ends)
    if scripts < 200:
        found.append("only %d scripts read" % scripts)
    return found


def main():
    found = self_test() if "--self-test" in sys.argv else problems()
    for f in found:
        print(f)
    print("partner_move_lint: %s" % ("%d findings" % len(found) if found else "ok"))
    return bool(found)


if __name__ == "__main__":
    sys.exit(main())
