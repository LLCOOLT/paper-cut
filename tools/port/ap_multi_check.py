#!/usr/bin/env python3
"""The ap_multi_* rows' count of what went where (a mid_gen step near the row's end): reads the game's log, the REAL
Archipelago server's log (tools/port/ap_real_server.py) and the peer's (tools/port/ap_real_peer.py), and writes one
"ok: ..." or "FAIL: ..." line a check, then "verdict: ok" or "verdict: FAIL" (the row's file_must asks for the ok).

  ap_multi_check.py DEST --log {out}/log.txt --server {user}/ap_server.log --slot Mario [--peer {user}/ap_peer.jsonl]
                    [--peer-slot Checker] [--from Checker] [--pc] [--min-given N] [--sent LOCATION ...]
                    [--after TEXT] [--first N] [--peer-wait SECONDS]

The checks:
  given once     every item the server says another player sent this slot ("(Team #1) Checker sent ITEM to Mario
                 (LOCATION)", a find or a !release/!collect) came to the game as many times as it was sent: the game's
                 "Received ITEM from Checker." lines (--from: only that sender's), never more, never fewer
  index          each of the game's gives took the next item of the slot's list: the "gave item ..., I of N" (and
                 "item ... passed over ..., I of N": a find of this slot's own that its place gave in the game) (a
                 Paper Cut slot's "Paper Cut: gave NAME (I of N)", --pc) numbers never repeat and only go up; at the
                 end I is N (every item the server sent was given)
  peer once      every item the server says this slot sent the peer ("Mario sent ITEM to Checker (LOCATION)") came to
                 the peer once ("got ITEM from Mario (LOCATION)"), and the peer's summary says its index held and no
                 place's item came twice
  sent           each --sent LOCATION is in the server's log as this slot's find, once
  --min-given N  at least N items given by the game (the row's own items did come)
  --after TEXT   a Game Over took the file back to its save: only what the game gave after the log's last line with
                 TEXT counts (what came before that load went with the play it was given in)
  --first N      the loaded save holds the items before N: the gives are N, N + 1 ... to the last, none left out
  --peer-wait S  the peer's summary (its last line, as it leaves) is waited for, at most S seconds: it listens until
                 it has what the row asks for
  --allow-left   the pouch filled ("No room for ...": the rest wait for room, as the game has it): items still to
                 give at the end pass, as long as none came more often than it was sent and the index held"""
import argparse, json, os, re, sys, time
from collections import Counter


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dest")
    ap.add_argument("--log", required=True)
    ap.add_argument("--server", required=True)
    ap.add_argument("--slot", required=True)
    ap.add_argument("--peer")
    ap.add_argument("--peer-slot")
    ap.add_argument("--from", dest="sender")
    ap.add_argument("--pc", action="store_true")
    ap.add_argument("--min-given", type=int, default=1)
    ap.add_argument("--sent", action="append", default=[])
    ap.add_argument("--allow-left", action="store_true")
    ap.add_argument("--after")
    ap.add_argument("--first", type=int)
    ap.add_argument("--peer-wait", type=float, default=0.0)
    a = ap.parse_args()
    out = []

    def say(ok, text):
        out.append(("ok: " if ok else "FAIL: ") + text)

    end = time.time() + a.peer_wait
    while a.peer and time.time() < end:
        if os.path.exists(a.peer) and re.search(r'"peer_line": "(?:summary|until): ',
                                                open(a.peer, encoding="utf-8", errors="replace").read()):
            break
        time.sleep(0.25)

    game = open(a.log, encoding="utf-8", errors="replace").read()
    server = open(a.server, encoding="utf-8", errors="replace").read()
    slot = re.escape(a.slot)
    if a.after:
        at = game.rfind(a.after)
        say(at >= 0, f"after: the log has {a.after!r}")
        game = game[at:] if at >= 0 else ""

    # given once
    sent_to = Counter()
    for m in re.finditer(r"\(Team #1\) (.+?) sent (.+) to " + slot + r" \((.+)\)$", server, re.M):
        if m.group(1) != a.slot and (a.sender is None or m.group(1) == a.sender):
            sent_to[(m.group(2), m.group(1))] += 1
    got = Counter()
    for m in re.finditer(r"archipelago: Received (.+) from (.+?)\.$", game, re.M):
        if m.group(2) != a.slot and (a.sender is None or m.group(2) == a.sender):
            got[(m.group(1), m.group(2))] += 1
    full = a.allow_left and re.search(r"archipelago: No room for ", game) is not None
    bad = [f"{i} from {w}: sent {sent_to[(i, w)]}, given {got[(i, w)]}" for (i, w) in sorted(set(sent_to) | set(got))
           if got[(i, w)] > sent_to[(i, w)] or (got[(i, w)] < sent_to[(i, w)] and not full)]
    say(not bad and sent_to, f"given once: {sum(sent_to.values())} item(s) sent to {a.slot} by others, each given as "
        f"often as it was sent" if not bad else "given once: " + "; ".join(bad[:12]))

    # index
    rx = (r"archipelago: Paper Cut: gave .+ \((\d+) of (\d+)\)$" if a.pc
          else r"archipelago: (?:gave item -?\d+ \(game item 0x[0-9A-F]+\)|item -?\d+ passed over \(its place gave "
               r"it in the game\)), (\d+) of (\d+)$")
    gives = [(int(m.group(1)), int(m.group(2))) for m in re.finditer(rx, game, re.M)]
    order = [i for i, _ in gives]
    repeats = [i for i, n in Counter(order).items() if n > 1]
    back = [f"{x} after {y}" for y, x in zip(order, order[1:]) if x <= y]
    if repeats or back:
        say(False, f"index: item(s) {sorted(repeats)[:12]} given more than once; out of order: {back[:6]}")
    elif len(gives) < a.min_given:
        say(False, f"index: {len(gives)} item(s) given, under {a.min_given}")
    elif gives[-1][0] != gives[-1][1] and not full:
        say(False, f"index: the last give was {gives[-1][0]} of {gives[-1][1]}: items left ungiven")
    else:
        say(True, f"index: {len(gives)} give(s), each the next item once, the last {gives[-1][0]} of {gives[-1][1]}")
    if a.first is not None:
        want = list(range(a.first, gives[-1][1] + 1)) if gives else []
        say(bool(want) and order == want, f"first: item {a.first} on, each in its turn: {order}")

    # peer once
    if a.peer and a.peer_slot:
        lines = []
        for raw in open(a.peer, encoding="utf-8", errors="replace"):
            try:
                d = json.loads(raw)
            except ValueError:
                continue
            if d.get("peer") == a.peer_slot and "peer_line" in d:
                lines.append(d["peer_line"])
        sent_peer = Counter((m.group(1), m.group(2)) for m in re.finditer(
            r"\(Team #1\) " + slot + r" sent (.+) to " + re.escape(a.peer_slot) + r" \((.+)\)$", server, re.M))
        peer_got = Counter()
        for t in lines:
            m = re.match(r"got (.+) from " + slot + r" \((.+)\), index \d+$", t)
            if m:
                peer_got[(m.group(1), m.group(2))] += 1
        # (a batch from 0 is the whole list again: the summary's repeats count the list, these lines every batch)
        summaries = [t for t in lines if t.startswith("summary: ")]
        missing = [f"{i} ({w})" for (i, w) in sent_peer if peer_got[(i, w)] == 0]
        ok_sum = summaries and all(re.search(r"index ok, repeats 0$", s) for s in summaries)
        if not sent_peer:
            say(False, f"peer once: the server's log has nothing {a.slot} sent {a.peer_slot}")
        elif missing or not ok_sum:
            say(False, f"peer once: not received {missing[:8]}; summaries {summaries}")
        else:
            say(True, f"peer once: {sum(sent_peer.values())} item(s) {a.slot} sent {a.peer_slot}, each received; "
                f"{summaries[-1]}")

    # sent
    for loc in a.sent:
        n = len(re.findall(r"\(Team #1\) " + slot + r" (?:sent .+ to .+|found their .+) \(" + re.escape(loc) + r"\)$",
                           server, re.M))
        say(n == 1, f"sent: {loc}: {n} time(s) in the server's log")

    verdict = "ok" if all(o.startswith("ok: ") for o in out) else "FAIL"
    with open(a.dest, "w", encoding="utf-8") as f:
        f.write("\n".join(out + [f"verdict: {verdict}"]) + "\n")
    print("\n".join(out + [f"verdict: {verdict}"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
