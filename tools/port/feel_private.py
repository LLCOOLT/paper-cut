#!/usr/bin/env python3
"""Nothing of a player in an online recording (port/include/port/net_feel.h): a test row's check ("private" in an online
row's "check": testpass.py), and by hand

  python tools/port/feel_private.py USER_FOLDER [STRING ...]

Three things, each enough to fail it:
  - every line is a letter and whole numbers, the file's name a time and a player's number: there is no place for a text
  - none of the strings the row planted is in it (names, the account, the computer, chat, a save's words), and none of the
    session's own secrets, read from what the game itself keeps beside it (online_resume.txt: the room's code, ticket,
    nonce, key parts, names; the user folder's path)
  - no secret as a number either: a hexadecimal one whole or in halves, an address as one number

A planted string must have been in the session (the game's log, or a file it wrote), or the row proves nothing."""
import glob
import ipaddress
import os
import re
import sys

LINE = re.compile(rb"[A-Z] \d{1,10}(?: (?:-?\d{1,10}(?::\d{1,10})?|\|))*")
NAME = re.compile(r"\d{8}-\d{6}-p\d\.txt")
FOLDER = "online_recordings"


def forms(text):
    """the ways a string could be written there: as it is, any case, in 16 bits, as hexadecimal"""
    low = text.lower()
    return {low.encode("utf-8"), low.encode("utf-16-le"), low.encode("utf-8").hex().encode()}


def as_numbers(text):
    """a hexadecimal secret's or an address's numbers: only long ones, a short one is in any file by chance"""
    out = set()
    if re.fullmatch(r"[0-9a-fA-F]{16,64}", text):
        out.add(int(text, 16))
        out.update(int(text[i:i + 8], 16) for i in range(0, len(text) - 7, 8))
        out.update(int.from_bytes(bytes.fromhex(text[i:i + 8]), "little") for i in range(0, len(text) - 7, 8))
    try:
        ip = ipaddress.ip_address(text)
        out.update((int(ip), int.from_bytes(ip.packed, "little")))
    except ValueError:
        pass
    return {n for n in out if n > 9_999_999}


def secrets(user):
    """what the session itself keeps: {string: what it is}"""
    out = {os.path.abspath(user): "the user folder's path", os.path.abspath(user).replace("\\", "/"): "the user folder's path"}
    try:
        with open(os.path.join(user, "online_resume.txt"), encoding="utf-8", errors="replace") as f:
            for w in f:
                key, _, value = w.strip().partition(" ")
                if key in ("nonce", "where", "ticket", "name", "peers", "key", "secret", "token"):
                    for v in [value] + value.split():
                        if len(v) >= 4 and v.strip("0"):
                            out[v] = "online_resume.txt's " + key
                    if key == "where" and len(value) == 8:
                        out[value[:4] + "-" + value[4:]] = "the room's code"
                        out[value[4:]] = "the code's secret half"
    except OSError:
        pass
    return out


def look(blob, wanted):
    """[what is wrong with one recording]"""
    bad = []
    lines = blob.split(b"\n")
    if lines[0].rstrip(b"\r") != b"PCFEEL 1":
        bad.append("doesn't begin as a recording")
    for i, w in enumerate(lines[1:], 2):
        w = w.rstrip(b"\r")
        if w and not LINE.fullmatch(w):
            bad.append(f"line {i} isn't a letter and numbers")  # (never the line itself: a log is read by others)
            break
    low, numbers = blob.lower(), {int(x) for x in re.findall(rb"\d{8,}", blob)}
    for text, what in wanted.items():
        if any(x in low for x in forms(text)):
            bad.append(f"has {what}")
        if as_numbers(text) & numbers:
            bad.append(f"has {what} as a number")
    return bad


def problems(user, planted, log=""):
    """[why this player's recordings don't pass]; planted: the row's strings, log: this game's"""
    why = []
    files = sorted(glob.glob(os.path.join(user, FOLDER, "*")))
    if not files:
        return ["no recording to look at"]
    own = secrets(user)
    if not any("code" in x for x in own.values()) or not any("ticket" in x for x in own.values()):
        why.append("the session's own code and ticket weren't found (online_resume.txt): nothing to look for")
    beside = [log.lower().encode("utf-8")]
    for d, _, names in os.walk(user):
        for n in names:
            if os.path.basename(d) != FOLDER:
                with open(os.path.join(d, n), "rb") as f:
                    beside += [f.read(1 << 22).lower(), n.lower().encode("utf-8")]
    for text in planted:
        if not any(x in b for x in forms(text) for b in beside):
            why.append(f"the planted {text!r} never was in this session: it proves nothing")
    wanted = {**own, **{t: f"the planted {t!r}" for t in planted}}
    for p in files:
        if not NAME.fullmatch(os.path.basename(p)):
            why.append("a file there whose name isn't a recording's")
        with open(p, "rb") as f:
            blob = f.read()
        if blob.count(b"\n") < 20:
            why.append("a recording of under 20 lines: too little to say anything")
        why += [f"{os.path.basename(p)} {x}" for x in look(blob, wanted)]
    return why


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    found = problems(sys.argv[1], sys.argv[2:])
    print("\n".join(found) if found else "nothing of the player in the recordings")
    sys.exit(1 if found else 0)
