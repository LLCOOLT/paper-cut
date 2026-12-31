#!/usr/bin/env python3
"""Another player in a REAL Archipelago room (tools/port/ap_real_server.py), for the ap_real_* rows: connects as a
slot, does what it is told and writes what the server sent to DEST (one JSON object per line). Python's standard
library only (its own small WebSocket client).

  ap_real_peer.py DEST --slot Checker --game ChecksFinder [--port 38281] [--tags DeathLink]
                       [--items 7] [--do ACTION ...] [--wait SECONDS] [--detach]

ACTIONs, in order:
  checks           send every location this slot still has missing (its finds go to whoever's items they hold)
  checks:N         the first N of them (by id)
  check:NAME|NAME  those locations of this slot's game, by name ("check:Tile 1|Tile 2")
  deathlink        a DeathLink bounce, from this slot
  say:TEXT         a chat line / server command ("say:!hint Fire Flower", "say:!release")
  goal             this slot's goal done (StatusUpdate 30: with the server's release_mode auto, its items go out)
  sleep:SECONDS    wait (listening)
  until:REGEX      wait until a line of DEST (a packet, a peer_line) has REGEX, at once if one had it before; not
                   there after --until-max seconds (default 240): the peer says so and leaves with 1. A wait on
                   what the game does: how long a loaded machine takes to get there is no matter
After the actions the peer listens --wait seconds (default 2) and leaves. --items is the Connect's items_handling
(default 0: nothing received; 7 receives this slot's items, its own world's and its starting ones). --direct: past
ap_real_server.py --proxy's relay, to the server itself (the game's link cut, the peer's kept). --detach: the
peer runs in the background (a mid_gen call returns at once: it stays in the room through what the game does next).

Each server packet goes to DEST as a JSON line; besides them, the peer's own lines ("peer_line"): each item received
("got ITEM from PLAYER (LOCATION)"), and at the end a summary: "items N, index ok|BAD, repeats N": the slot's items
as the protocol's index keeps them (a batch from 0 is the whole list again; one from the count adds to it), and how
many places' items came twice in that list (none: each arrived once)."""
import argparse, base64, json, os, re, socket, struct, sys, time, uuid


class WS:
    def __init__(self, host, port):
        self.s = socket.create_connection((host, port), timeout=10)
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall((f"GET / HTTP/1.1\r\nHost: {host}:{port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                        f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        head = b""
        while b"\r\n\r\n" not in head:
            c = self.s.recv(1)
            if not c:
                raise OSError("no handshake")
            head += c
        if b" 101 " not in head.split(b"\r\n")[0]:
            raise OSError("handshake refused: " + head.split(b"\r\n")[0].decode())
        self.buf = b""

    def send(self, text):
        data = text.encode()
        n = len(data)
        hdr = bytes([0x81])
        hdr += bytes([0x80 | n]) if n < 126 else (bytes([0x80 | 126]) + struct.pack(">H", n) if n < 65536
                                                    else bytes([0x80 | 127]) + struct.pack(">Q", n))
        mask = os.urandom(4)
        self.s.sendall(hdr + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))

    def _read(self, n):
        while len(self.buf) < n:
            c = self.s.recv(65536)
            if not c:
                raise EOFError
            self.buf += c
        out, self.buf = self.buf[:n], self.buf[n:]
        return out

    def recv(self, timeout):
        """one text message, or None after timeout"""
        self.s.settimeout(timeout)
        text = b""
        try:
            while True:
                b0, b1 = self._read(2)
                n = b1 & 0x7F
                if n == 126:
                    n = struct.unpack(">H", self._read(2))[0]
                elif n == 127:
                    n = struct.unpack(">Q", self._read(8))[0]
                data = self._read(n)
                op = b0 & 0x0F
                if op == 9:  # ping
                    self.s.sendall(bytes([0x8A, 0x80 | len(data)]) + b"\0\0\0\0" + data)
                    continue
                if op == 8:
                    raise EOFError
                text += data
                if b0 & 0x80:
                    return text.decode()
        except socket.timeout:
            return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dest")
    ap.add_argument("--slot", required=True)
    ap.add_argument("--game", required=True)
    ap.add_argument("--port", type=int, default=38281)
    ap.add_argument("--tags", default="")
    ap.add_argument("--items", type=int, default=0)
    ap.add_argument("--do", action="append", default=[])
    ap.add_argument("--wait", type=float, default=2.0)
    ap.add_argument("--until-max", type=float, default=240.0)
    ap.add_argument("--detach", action="store_true")
    ap.add_argument("--direct", action="store_true",
                    help="the server itself, not the relay in front of it (ap_real_server.py --proxy: port + 2000)")
    a = ap.parse_args()
    if a.detach:
        import subprocess
        args = [sys.executable, os.path.abspath(__file__)] + [x for x in sys.argv[1:] if x != "--detach"]
        flags = {}
        if os.name == "nt":
            flags["creationflags"] = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
        else:
            flags["start_new_session"] = True
        subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **flags)
        return 0
    log = open(a.dest, "a", encoding="utf-8")
    said = []  # (every line of ours, for until:)
    ws = WS("127.0.0.1", a.port + (2000 if a.direct else 0))
    state = {"missing": [], "connected": False, "items": [], "bad_index": 0, "slot": 0, "players": {}, "games": {},
             "item_names": {}, "loc_names": {}, "loc_ids": {}}

    def line(text):
        said.append(json.dumps({"peer": a.slot, "peer_line": text}))
        log.write(said[-1] + "\n")
        log.flush()

    def pump(timeout):
        end = time.time() + timeout
        while True:
            left = end - time.time()
            m = ws.recv(max(0.05, left))
            if m is None:
                return
            for p in json.loads(m):
                said.append(json.dumps({"peer": a.slot, **p}))
                log.write(said[-1] + "\n")
                log.flush()
                if p["cmd"] == "RoomInfo":
                    state["room_games"] = p.get("games", [])
                if p["cmd"] == "Connected":
                    state["connected"] = True
                    state["missing"] = sorted(p["missing_locations"])
                    state["slot"] = p["slot"]
                    state["players"] = {pl["slot"]: pl["name"] for pl in p.get("players", [])}
                    state["games"] = {int(k): v["game"] for k, v in p.get("slot_info", {}).items()}
                if p["cmd"] == "DataPackage":
                    for game, pkg in p["data"]["games"].items():
                        state["item_names"][game] = {v: k for k, v in pkg.get("item_name_to_id", {}).items()}
                        state["loc_names"][game] = {v: k for k, v in pkg.get("location_name_to_id", {}).items()}
                        if game == a.game:
                            state["loc_ids"] = pkg.get("location_name_to_id", {})
                if p["cmd"] == "RoomUpdate" and "checked_locations" in p:
                    state["missing"] = [x for x in state["missing"] if x not in set(p["checked_locations"])]
                if p["cmd"] == "ReceivedItems":
                    index, got = p["index"], p["items"]
                    if index == 0:
                        state["items"] = list(got)
                    elif index == len(state["items"]):
                        state["items"] += got
                    else:
                        state["bad_index"] += 1
                        line(f"items from {index}, but {len(state['items'])} held")
                    for i in got:
                        who = state["players"].get(i["player"], f"player {i['player']}")
                        item = state["item_names"].get(a.game, {}).get(i["item"], f"item {i['item']}")
                        game = state["games"].get(i["player"], "")
                        where = state["loc_names"].get(game, {}).get(i["location"], f"location {i['location']}")
                        line(f"got {item} from {who} ({where}), index {index}")
                if p["cmd"] == "ConnectionRefused":
                    raise SystemExit("refused: " + json.dumps(p))
            if time.time() >= end:
                return

    pump(1.0)  # RoomInfo
    ws.send(json.dumps([{"cmd": "GetDataPackage", "games": state.get("room_games", [a.game])}]))
    pump(1.0)
    tags = ["AP"] + [t for t in a.tags.split(",") if t]
    ws.send(json.dumps([{"cmd": "Connect", "password": "", "game": a.game, "name": a.slot, "uuid": str(uuid.uuid4()),
                         "version": {"major": 0, "minor": 6, "build": 8, "class": "Version"}, "items_handling": a.items,
                         "tags": tags, "slot_data": False}]))
    pump(1.5)
    if not state["connected"]:
        raise SystemExit("not connected")
    for act in a.do:
        if act == "checks":
            ws.send(json.dumps([{"cmd": "LocationChecks", "locations": state["missing"]}]))
        elif act.startswith("checks:"):
            ws.send(json.dumps([{"cmd": "LocationChecks", "locations": state["missing"][:int(act[7:])]}]))
        elif act.startswith("check:"):
            ids = []
            for name in act[6:].split("|"):
                if name not in state["loc_ids"]:
                    raise SystemExit(f"no location {name!r} in {a.game}")
                ids.append(state["loc_ids"][name])
            ws.send(json.dumps([{"cmd": "LocationChecks", "locations": ids}]))
        elif act == "deathlink":
            ws.send(json.dumps([{"cmd": "Bounce", "tags": ["DeathLink"], "data": {
                "time": time.time(), "source": a.slot, "cause": f"{a.slot} fell (the ap_real peer)"}}]))
        elif act == "goal":
            ws.send(json.dumps([{"cmd": "StatusUpdate", "status": 30}]))
        elif act.startswith("say:"):
            ws.send(json.dumps([{"cmd": "Say", "text": act[4:]}]))
        elif act.startswith("sleep:"):
            pump(float(act[6:]))
            continue
        elif act.startswith("until:"):
            end = time.time() + a.until_max
            while not any(re.search(act[6:], t) for t in said):
                if time.time() >= end:
                    line(f"until: {act[6:]!r} not seen in {a.until_max:g} s")
                    return 1
                pump(0.25)
            continue
        else:
            raise SystemExit("unknown action " + act)
        pump(0.5)
    pump(a.wait)
    keys = [(i["item"], i["location"], i["player"]) for i in state["items"] if i["location"] > 0]
    repeats = len(keys) - len(set(keys))
    line(f"summary: items {len(state['items'])}, index {'ok' if not state['bad_index'] else 'BAD'}, repeats {repeats}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
