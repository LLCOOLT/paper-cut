#!/usr/bin/env python3
"""Paper Cut's texts in the game's speech bubbles and choice boxes whose tags the code adds: tools/port/msg_pages.py
reads the texts written with their stops ("...<k>"); this one the rest. A shop's "Sell from your bag or from storage?"
got its "<o>" from the code, so no check saw that the Spanish one crossed the bubble's edge, nor that the
shopkeeper's next line went on behind it (a player's report).

  1. each text the code puts a stop after ("%s\\n<o>", setLaidOut(..., "<o>"), ...), in every language, as the game
     gets it (laid out by gameLayout, or one line as it is): three lines a page at most, no line wider than the bubble;
  2. each choice box's rows, in every language: no wider than the widest box on a 4:3 picture;
  3. the scripts' windows: no evt_msg_print_add after evt_msg_continue (the window has closed: the line is never
     shown), every text added by a script goes through portMsgAddText (src/driver/msgdrv.c: the line ended and the page
     turned as the game's own texts do), and a literal text given to a script is marked Paper Cut's own (portTextOwn:
     without it the window's own page guard leaves it alone);
  4. each text a script prints as it is (MSG_PRINT_DIRECT), followed to where it is made, through the function that
     sets the script's word, the functions that one returns it from and their buffers: marked portTextOwn.

Read in port/src, and in the game's own rels/ and src/ what Paper Cut added there (#ifdef TARGET_PC). A text given to a
helper that puts the stop after it, or that takes the stop as an argument (portRecipeCookSay(1, "For %s, ...", ...,
"<k>")), counts as written with it.

The widths are the discs' fonts' (msg_pages.py): without the discs only part 3 runs. The bundled font's languages (ru,
pl, ko, zh-hans) are measured approximately and listed with -v, not failed.

  python tools/port/bubble_lint.py [--iso-dir DIR] [-v]      exit 1 on a finding
  python tools/port/bubble_lint.py --self-test               the parts that read the code, on made-up code
"""
import argparse
import glob
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import msg_pages as mp  # noqa: E402

ROOT = mp.ROOT
# the choice's frame at 4:3, the picture's safe half width 304 (msgdrv.c PORT_SELECT_LEFT, _RIGHT), less the 80 round
# its rows (msgAnalize's selWidth). The remake look's window grows to its rows the same way
# (portRemakeChoiceLayout); its text box is measured in the game: "[choice] remake frame ...: TOO WIDE"
ROW_ROOM = 2 * 304 - 50 - 80
STOP_ADDED = re.compile(r'"[^"\n]*(?:%s(?:\\n)?<(?:o|k|p)>|<p>(?:\\n)?%s)[^"\n]*"|"(?:\\n)?<(?:o|k)>"')
SELECT = re.compile(r'"[^"\n]*<select |setSelect\(|setRows\(')
LAYOUT = re.compile(r"[gG]ameLayout\(|sjSay\(|portOpenSpeech\(")
PG_ROWS = re.compile(r'\{\s*"pc_\w+"\s*,\s*((?:"(?:[^"\\\n]|\\.)*"\s*)+),\s*[2-4]\s*\}')
ARRAY = re.compile(r"\bconst char\s*\*\s*(?:const\s+)?(\w+)\s*(?:\[\w*\]\s*)+=\s*\{(.*?)\};", re.S)
ADD = re.compile(r"msgWindow_Add\((?!PCCALL\(portMsgAddText)")
RAW_TEXT = re.compile(r"evtSetValue\([^;]*\(EvtWord\)\s*(?:\(\w+\)\s*)?(s\w*(?:Text|Line|Ask|Say|Said|Select|Choice|Hint|Rows?)"
                      r"(?:\[[^\]]*\])?)\);")
# files whose texts beside a stop aren't shown in a bubble, or are laid out by their own wrap
NOT_BUBBLES = {"port/src/aurora/tattle_sisters_aurora.c": "the album's Super Paper Mario pages, wrapped there",
               "port/src/common/rando_pool_pc.c": "a found partner's name and help (help_box_lint.py)",
               "port/src/common/qol_pc.c": "the partner's hint, wrapped at 30 columns (wrapInto)",
               "port/src/common/pm64_partner_pc.c": "a picture's header"}
# texts beside a stop that aren't a bubble's, or whose fill-ins msg_pages.py's samples don't fit, by their start
NOT_SPEECH = ("SCAN COMPLETE: %s. HP",  # (the second %s is a number)
              "The Star Spirits' beam: every", "Peach's wish powers it up: it")  # (the battle menu's help)


def sources():
    out = []
    for top in ("port/src", "rels", "src"):
        for ext in ("c", "inc"):
            out += glob.glob(os.path.join(ROOT, top, "**", "*." + ext), recursive=True)
    return sorted(p for p in out if "remake_bridge" not in p)


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return mp.COMMENT.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), f.read().replace("\r\n", "\n"))


def relative(path):
    return os.path.relpath(path, ROOT).replace("\\", "/")


# --- the functions of the sources, and what they do with a text --------------------------------------------------

FUNC = re.compile(r"(?m)^(?!EVT_|static EVT_|typedef|struct|union|enum|#|else)(static\s+)?[A-Za-z_][^;{}\n=]*?"
                  r"\b(\w+)\)?\(((?:[^;{}()]|\([^()]*\))*)\)\s*\{")
USER = re.compile(r"(?m)^(static\s+)?USER_FUNC\((\w+)\)\s*\{")


def args_of(text, at):
    """the arguments of a call, at its "(": (list, the index after its ")")"""
    depth, out, start, i, quote = 0, [], at + 1, at, None
    while i < len(text):
        c = text[i]
        if quote:
            if c == "\\":
                i += 1
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                out.append(text[start:i].strip())
                return out, i + 1
        elif c == "," and depth == 1:
            out.append(text[start:i].strip())
            start = i + 1
        i += 1
    return out, i


class Code:
    """every function of the sources by its name: [(file, static, its parameters' names, its body, its line)]"""

    def __init__(self, files):
        self.files = files  # {rel: the source, comments blanked}
        self.funcs = {}
        for rel, src in files.items():
            for rx in (USER, FUNC):
                for m in rx.finditer(src):
                    end = src.find("\n}", m.end())
                    params = [] if rx is USER else [re.sub(r"\[.*", "", p).split("*")[-1].split()[-1:]
                                                    for p in args_of("(" + m.group(3) + ")", 0)[0]]
                    text = [] if rx is USER else [bool(re.search(r"\bchar\b[^,]*\*", p))
                                                  for p in args_of("(" + m.group(3) + ")", 0)[0]]
                    self.funcs.setdefault(m.group(2), []).append(
                        {"rel": rel, "static": bool(m.group(1)), "params": [p[0] if p else "" for p in params],
                         "text": text, "body": src[m.end():end if end > 0 else len(src)],
                         "start": m.start()})

    def where(self, f, at=None):
        """file:line of a function, or of what stands at `at` in its body"""
        src = self.files[f["rel"]]
        i = f["start"] if at is None else src.index(f["body"], f["start"]) + at
        return "%s:%d" % (f["rel"], src.count("\n", 0, i) + 1)

    def find(self, name, rel):
        """the definitions a call in rel reaches: its own file's static one, else the others'"""
        all_ = self.funcs.get(name, [])
        own = [f for f in all_ if f["rel"] == rel]
        return own or [f for f in all_ if not f["static"]]


CAST = re.compile(r"^\((?:const\s+)?(?:struct\s+)?\w+\s*\**\)\s*(?=[\w(\"&*])")
# what gives a text marked already, or the disc's own: the game's lookup (msgdrv.c marks Paper Cut's there)
MARKED = {"portTextOwn", "msgSearch", "portMsgSelectText"}


def ternary(e):
    """(a, b) of "x ? a : b" at the top, else None"""
    depth, q, quote, i = 0, -1, None, 0
    while i < len(e):
        c = e[i]
        if quote:
            if c == "\\":
                i += 1
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif depth == 0 and c == "?" and q < 0:
            q = i
        elif depth == 0 and c == ":" and q >= 0:
            # (a ? b ? c : d : e isn't written here)
            return e[q + 1:i], e[i + 1:]
        i += 1
    return None


def unmarked(code, func, expr, seen=()):
    """why the text expr of func isn't marked Paper Cut's own (portTextOwn), or None"""
    e = expr.strip()
    while True:
        n = CAST.sub("", e, count=1).strip()
        if n.startswith("(") and args_of(n, 0)[1] == len(n):
            n = n[1:-1].strip()
        if n == e:
            break
        e = n
    both = ternary(e)
    if both:
        return unmarked(code, func, both[0], seen) or unmarked(code, func, both[1], seen)
    if re.match(r"^(?:NULL|-?\w*\d+\w*|\"\")$", e) and not re.match(r"^[a-z]\w*[a-zA-Z_]\w*$", e):
        return None
    m = re.match(r"^(\w+)\(", e)
    if m and args_of(e, m.end() - 1)[1] == len(e):
        name = m.group(1)
        if name in MARKED:
            return None
        defs = code.find(name, func["rel"])
        if not defs:
            return "%s(): not found" % name
        for d in defs:
            if (d["rel"], name) in seen:
                continue
            for r in re.finditer(r"\breturn\b([^;]*);", d["body"]):
                why = unmarked(code, d, r.group(1), seen + ((d["rel"], name),))
                if why:
                    return "%s (as %s returns it, %s)" % (why, name, code.where(d))
        return None
    m = re.match(r"^&?(\w+)(?:\[[^\]]*\])*$", e)
    if m:
        v, body = m.group(1), func["body"]
        if re.search(r"\bportText(?:Own|Copied)\(\s*%s\b" % v, body):
            return None
        if v in func["params"]:
            return None  # (its caller's)
        given = [g for g in re.findall(r"(?<![\w.>\]])%s\s*=(?!=)\s*([^;]*);" % v, body) if g.strip() != v]
        given = [re.split(r",\s*\*", g)[0] for g in given]
        if given and not re.search(r"\b(?:snprintf|sprintf|strcpy|memcpy)\(\s*%s\b" % v, body):
            for g in given:
                why = unmarked(code, func, g, seen)
                if why:
                    return why
            return None
        return v
    return e if len(e) < 60 else e[:57] + "..."


SCRIPT = re.compile(r"EVT_BEGIN\((\w+)\)(.*?)\bEVT_END\b", re.S)
SHOWN = re.compile(r"CALL\(\s*evt_msg_(?:(?:print|print_add)(?:_insert)?|select)\s*,\s*(?:0x)?(?:1|3|MSG_PRINT_DIRECT[^,]*)\s*,"
                   r"\s*(LW\(\d+\)|(?:STRING\()?\"(?:[^\"\\\n]|\\.)*\")")


def direct_texts(code, ours):
    """each text a script prints as it is, not marked Paper Cut's own where it is made. ours: {rel: the port's part}"""
    bad = {}
    for rel, src in ours.items():
        for script in SCRIPT.finditer(code.files[rel]) if SHOWN.search(src) else ():
            text = script.group(0)
            calls = [(m.start(), args_of(text, m.end() - 1)[0]) for m in re.finditer(r"\bCALL\(", text)]
            for shown in SHOWN.finditer(src[script.start():script.end()]):
                word = shown.group(1)
                if not word.startswith("LW"):  # (written there: only tags need no mark)
                    if re.sub(r"<[^<>]*>|\\n|\W", "", word.replace("STRING(", "")):
                        bad["%s:%d: %s given to a script without portTextOwn"
                            % (rel, src.count("\n", 0, script.start() + shown.start()) + 1, word)] = 1
                    continue
                # (the call that gave the word last: the ones before it may have used it for something else)
                gave = [c for at, c in calls if at < shown.start() and word in c[1:] and
                        not c[0].startswith(("evt_msg_print", "evt_msg_select", "evt_msg_cont", "evt_win_"))]
                if not gave or gave[-1][0].startswith("evt_msg_fmt"):  # (filled in: evt_msg.c MSG_FILLED marks it)
                    continue
                k = len(gave[-1]) - 2 - gave[-1][:0:-1].index(word)
                for f in code.find(gave[-1][0], rel):
                    for at in re.finditer(r"\bevtSetValue\(", f["body"]):
                        given = args_of(f["body"], at.end() - 1)[0]
                        if len(given) != 3 or not re.search(r"\bargs\[%d\]$" % k, given[1]) or \
                                not re.search(r"\(EvtWord\)|\(intptr_t\)|\bportTextOwn\(", given[2]):
                            continue  # (a number)
                        why = unmarked(code, f, given[2])
                        if why:
                            bad["%s: %s given to a script without portTextOwn"
                                % (code.where(f, at.start()), " ".join(why.split()))] = 1
    return list(bad)


STOP_ARG = re.compile(r'"(?:\\n)?<(?:o|k)>"')


def helped(code, ours):
    """{text: (where, laid out)}: the literals given to a function that shows them (portTrGame of its parameter) with
    a stop it adds itself, or one it takes as an argument"""
    out = {}
    for name, defs in code.funcs.items():
        for f in defs:
            if not f["rel"].startswith("port/src") or f["rel"] in NOT_BUBBLES or not any(f["text"]):
                continue
            asked = {p for p, t in zip(f["params"], f["text"])
                     if t and re.search(r"\bportTrGame\w*\(\s*%s\b" % re.escape(p), f["body"])}
            if not asked:
                continue
            adds = STOP_ADDED.search(f["body"])
            laid = "helper" if LAYOUT.search(f["body"]) else False
            for rel, src in ours.items():
                if f["static"] and rel != f["rel"] or name not in src:
                    continue
                for m in re.finditer(r"(?<![\w.>])%s\(" % name, src):
                    given = args_of(src, m.end() - 1)[0]
                    if not adds and not any(STOP_ARG.fullmatch(a) for a in given):
                        continue
                    for p, a in zip(f["params"], given):
                        if p in asked:
                            for t in literals(a):
                                out.setdefault(t, (rel, laid))
    return out


def literals(text):
    return ["".join(mp.c_unescape(x) for x in mp.LITERAL.findall(m.group(0))) for m in mp.JOINED.finditer(text)]


def functions(src):
    """the file's top-level bodies (a function, a table), each to its closing brace at a line's start"""
    return re.split(r"(?m)^\}.*$", src)


def collect():
    """({text: (where, laid out)}, {row: where}): what may be shown, by the literals next to the tags"""
    code, ours = the_code()
    rows = {}
    texts = helped(code, ours)
    for rel, src in ours.items():
        if rel in NOT_BUBBLES:
            continue
        for m in PG_ROWS.finditer(src):
            for t in "".join(literals(m.group(1))).split("|"):
                rows.setdefault(t, rel)
        if not STOP_ADDED.search(src) and not SELECT.search(src):
            continue
        laid = bool(LAYOUT.search(src))
        arrays = {m.group(1): literals(m.group(2)) for m in ARRAY.finditer(src)}
        for body in functions(src):
            is_select = SELECT.search(body)
            said = STOP_ADDED.search(body)
            if is_select and not (said and not laid):
                for t in literals(body):
                    # (a row is a few words: a sentence in the same function is the question over the list)
                    if len(t.split()) <= 6 and not t.endswith((".", "?")) and "%" not in t:
                        rows.setdefault(t, rel)
                for name, items in arrays.items():
                    if re.search(r"\b%s\b" % re.escape(name), body) and all(len(t) < 40 for t in items):
                        for t in items:
                            rows.setdefault(t, rel)
            if said and not laid:
                for t in literals(body):
                    if t.endswith((".", "?", "!")):
                        texts.setdefault(t, (rel, False))
                    elif is_select:
                        rows.setdefault(t, rel)
        if laid and STOP_ADDED.search(src):  # (a line's words often stand in a table, away from the tag)
            for t in literals(src):
                if " " in t and not mp.STOPS.search(t) and "[" not in t[:1]:
                    texts.setdefault(t, (rel, True))
    return texts, rows


def fits(shown, letter_w):
    pages = mp.measure(shown, letter_w)
    return all(n <= mp.PAGE_LINES and w <= mp.ROOM for n, w in pages), pages


def measured(fonts):
    """(findings, the approximate languages' findings, texts, rows)"""
    eu = fonts.get("eu", fonts["us"])
    widths = {"latin": [mp.latin_width(fonts["us"]), mp.latin_width(eu)], "jp": [mp.jp_width(fonts["jp"])]}
    texts, rows = collect()
    bad, near = [], []
    for code in mp.EXACT + mp.APPROX:
        out = near if code in mp.APPROX else bad
        table = None if code == "en" else mp.gen_lang.read(code)
        letters = widths["jp" if code in ("ja", "ja_game") else "latin"]
        for en, (rel, laid) in texts.items():
            if en.startswith(NOT_SPEECH):
                continue
            t = en if table is None else table.get(en)
            if t is None or not mp.fits_tags(t):
                continue
            t = mp.fill_formats(mp.game_form(code, t))
            # (the JP release's text with line breaks of its own is shown as it is written; without any, the window
            # breaks it: msgdrv.c portMsgPageGuard)
            # (a helper leaves the JP release's as it is: one line, the window's guard breaks it)
            shown = mp.game_layout(t) if laid and not (code == "ja_game" and ("\n" in t or laid == "helper")) else t
            for w in letters:
                ok, pages = fits(shown, w)
                if not ok and laid and not (code == "ja_game" and "\n" in t):
                    again = mp.rewrap(shown, w)  # (the window moves the breaks of a text laid out by columns)
                    ok = again is not None and fits(again, w)[0]
                if not ok:
                    out.append("%s: %s: %r: %s" % (code, rel, t, ", ".join("%d lines %.0f px" % p for p in pages)))
                    break
        for en, rel in rows.items():
            t = en if table is None else table.get(en)
            if t is None or "<" in t:
                continue
            t = mp.game_form(code, t)
            wide = max(sum(w(c) for c in t) for w in letters)
            if wide > ROW_ROOM:
                out.append("%s: %s: a choice's row %.0f px wide (%d at most): %r" % (code, rel, wide, ROW_ROOM, t))
    return bad, near, len(texts), len(rows)


STEP = re.compile(r"CALL\((evt_msg_\w+)|\b(IF_\w+|SWITCH|ELSE|END_IF|END_SWITCH|CASE_\w+|LABEL|GOTO|RETURN|CALL_CHILD|"
                  r"EVT_END)\b")


def closed_adds(src, rel):
    """evt_msg_print_add in a window evt_msg_continue closed, followed through each script's branches"""
    bad = []
    closed, over, stack = False, False, []  # (over: this branch ended with a RETURN or GOTO)
    for m in STEP.finditer(src):
        call, word = m.group(1), m.group(2) or ""
        if call == "evt_msg_continue":
            closed = True
        elif call and call.startswith("evt_msg_print"):
            # (the game's own scripts loop on in ways not followed here: only Paper Cut's lines in them)
            if "_add" in call and closed and not over and \
                    (rel.startswith("port/") or re.match(r'[^\n]*"pc_', src[m.end():])):
                bad.append("%s:%d: %s after evt_msg_continue: the window has closed, the line is never shown"
                           % (rel, src.count("\n", 0, m.start()) + 1, call))
            closed = False
        elif word.startswith("IF_") or word == "SWITCH":
            stack.append([closed, []])
        elif word == "ELSE" or word.startswith("CASE_"):
            if stack:
                stack[-1][1].append(closed or over)
                closed, over = stack[-1][0], False
        elif word in ("END_IF", "END_SWITCH"):
            if stack:
                before, ends = stack.pop()
                # (closed after it only when it is on every way through)
                closed = (closed or over) and all(ends) and (before or bool(ends))
                over = False
        elif word in ("GOTO", "RETURN"):
            over = True
        elif word in ("LABEL", "CALL_CHILD", "EVT_END"):
            closed = False
            if word != "CALL_CHILD":
                over = False
            if word == "EVT_END":
                stack = []
    return bad


_CODE = None


def the_code():
    """(Code of every source, {rel: Paper Cut's part of it})"""
    global _CODE
    if _CODE is None:
        files = {relative(p): read(p) for p in sources()}
        _CODE = Code(files), {rel: src if rel.startswith("port/") else mp.added(src) for rel, src in files.items()}
    return _CODE


def script_problems():
    code, ours = the_code()
    bad = direct_texts(code, ours)
    for rel, src in code.files.items():
        if rel == "src/event/evt_msg.c":
            for m in ADD.finditer(src):
                bad.append("%s:%d: a text added past portMsgAddText" % (rel, src.count("\n", 0, m.start()) + 1))
        mine = ours[rel]
        if STOP_ADDED.search(mine) or "<select " in mine:
            for m in RAW_TEXT.finditer(mine):
                line = "%s:%d: %s given to a script without portTextOwn" \
                    % (rel, mine.count("\n", 0, m.start()) + 1, m.group(1))
                if line not in bad:
                    bad.append(line)
        if not rel.startswith("src/"):
            bad += closed_adds(src, rel)
    return bad


SELF_TEST = {
    "port/src/say.c": """
const char* say(int which, const char* fmt, const char* a, const char* stop) {
    static char sOut[2][64];
    snprintf(sOut[which], 64, "%s%s", portGameLayout(portTrGame(fmt), 30, 3), stop);
    return %OUT%;
}
int portEvtAsk(struct EventEntry* event, int isFirstCall) {
    evtSetValue(event, event->args[1], (EvtWord)%ASK%);
    return 2;
}
""",
    "rels/xxx/src/xxx_00.c": """
static USER_FUNC(the_games) {
    evtSetValue(event, event->args[0], (EvtWord)gp->currentMapName);
}
#ifdef TARGET_PC
static const char* missing(s32 dish) {
    return dish == 0 ? say(1, "I can't: no %s?", nameOf(dish), "<k>") : say(0, "Which one?", NULL, "<o>");
}
static USER_FUNC(ours) {
    evtSetValue(event, event->args[0], 1);
    evtSetValue(event, event->args[1], (EvtWord)missing(3));
}
#else
static const char* sGame = "Not ours!";
#endif
static EVT_BEGIN(talk)
    CALL(the_games, LW(6))
#ifdef TARGET_PC
    CALL(ours, LW(5), LW(6))
    CALL(evt_msg_print, MSG_PRINT_DIRECT, LW(6), 0, 0)
    CALL(portEvtAsk, 1, LW(6))
    CALL(evt_msg_print_add, 1, LW(6))
#endif
    RETURN
EVT_END()
"""}


def self_test():
    """each way a text went unseen, found; the same code cured, clean"""
    def run(out, ask):
        files = {k: v.replace("%OUT%", out).replace("%ASK%", ask) for k, v in SELF_TEST.items()}
        ours = {k: v if k.startswith("port/") else mp.added(v) for k, v in files.items()}
        code = Code(files)
        return direct_texts(code, ours), helped(code, ours), ours
    bad, said, ours = run("sOut[which]", '(AddrWord)"Well?<k>"')
    clean = run("portTextOwn(sOut[which])", '(AddrWord)portTextOwn("Well?<k>")')[0]
    checks = {
        "a returned text": any(b.startswith("rels/xxx/src/xxx_00.c:11: sOut") for b in bad),
        "a text cast twice": any(b.startswith("port/src/say.c:8: \"Well?<k>\"") for b in bad),
        "nothing else": len(bad) == 2,
        "cured": clean == [],
        "the stop as an argument": said == {"I can't: no %s?": ("rels/xxx/src/xxx_00.c", "helper"),
                                            "Which one?": ("rels/xxx/src/xxx_00.c", "helper")},
        "the game's own left out": "Not ours!" not in ours["rels/xxx/src/xxx_00.c"],
    }
    for what, ok in checks.items():
        if not ok:
            print("bubble_lint: self-test: %s: failed (%s, %s, %s)" % (what, bad, clean, said))
    print("bubble_lint: self-test: %d of %d passed" % (sum(checks.values()), len(checks)))
    return 0 if all(checks.values()) else 1


def problems(iso_dir=None):
    """testpass.py lint"""
    fonts = mp.find_fonts(iso_dir)
    own = ["the lint's own test fails (--self-test)"] if self_test() else []
    return own + script_problems() + (measured(fonts)[0] if fonts is not None else [])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--iso-dir")
    ap.add_argument("-v", "--verbose", action="store_true")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    bad = script_problems()
    fonts = mp.find_fonts(a.iso_dir)
    if fonts is None:
        print("bubble_lint: no disc fonts (--iso-dir): widths not measured")
    else:
        wide, near, texts, rows = measured(fonts)
        bad += wide
        print("bubble_lint: %d texts and %d rows measured in %d languages; %d over in the approximate ones"
              % (texts, rows, len(mp.EXACT + mp.APPROX), len(near)))
        if a.verbose:
            for b in near:
                print("  (approximate) " + b)
    for b in bad:
        print("  " + b)
    print("bubble_lint: %d finding(s)" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
