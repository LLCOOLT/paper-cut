#!/usr/bin/env python3
"""A hostile player against libjuice's relay-only mode (port/third_party/libjuice/README.md), on this computer only.

    python tools/port/ice_hostile.py --build build-pc-us-headless [--tries 100] [--long]

Needs the headless build's ice_tool, ice_tool_rules and ice_tool_stock (ninja -C <build> <those three>). Each try
starts a player (ice_tool) behind libjuice's own TURN server and plays the other side by hand: it names sockets of its
own as relay, host and server-reflexive candidates, one by one and inside the offer or the answer, answers the checks
that reach it, sends signed checks straight to the player's real socket, and has the player send game data once
connected. Any packet that comes from anywhere but the TURN server's relay ports is the player's real address shown.

Passes when the relay-only player shows it in no try, though in every try its checks and its data do reach the hostile
player through the relay (or silence would prove nothing), and when the same tries catch a player with libjuice's own
agent.c every time. Also: two relay-only players do connect and talk; the released games' address rule; and no gathering
without a TURN server."""
import argparse
import hashlib
import hmac
import os
import queue
import random
import re
import select
import socket
import struct
import subprocess
import sys
import threading
import time
import zlib

HERE = "127.0.0.1"
PLAYER = "127.0.0.2"  # the player's real address when it is bound to one (Windows and Linux have all of 127/8)
USER, PASSWORD = "test-user", "test-password"  # (this computer's TURN server's only)
MAGIC = 0x2112A442
REQUEST, SUCCESS = 0x0001, 0x0101


class Tool:
    """an ice_tool, its lines read on a thread"""

    def __init__(self, exe, *args):
        self.p = subprocess.Popen([exe, *map(str, args)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
        self.q, self.seen, self.err = queue.Queue(), [], []
        threading.Thread(target=self._out, daemon=True).start()
        threading.Thread(target=self._err, daemon=True).start()

    def _out(self):
        for t in self.p.stdout:
            self.q.put(t.rstrip("\n"))

    def _err(self):
        for t in self.p.stderr:
            self.err.append(t.rstrip("\n"))

    def say(self, text):
        try:
            self.p.stdin.write(text + "\n")
            self.p.stdin.flush()
        except OSError:
            pass  # (gone: what waits for its answer fails)

    def poll(self):
        """the lines since the last poll"""
        new = []
        while not self.q.empty():
            new.append(self.q.get())
        self.seen += new
        return new

    def wait(self, start, timeout=10):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for t in self.seen:
                if t.startswith(start):
                    return t
            try:
                self.seen.append(self.q.get(timeout=0.05))
            except queue.Empty:
                pass
        raise RuntimeError(f"no '{start}' from ice_tool; it said {self.seen[-8:]} {self.err[-8:]}")

    def close(self):
        self.say("quit")
        try:
            self.p.stdin.close()
            self.p.wait(10)
        except (OSError, subprocess.TimeoutExpired):
            self.p.kill()


def attribute(kind, value):
    return struct.pack(">HH", kind, len(value)) + value + bytes(-len(value) % 4)


def mapped(addr):
    return attribute(0x0020, struct.pack(">BBHI", 0, 1, addr[1] ^ (MAGIC >> 16),
                                         struct.unpack(">I", socket.inet_aton(addr[0]))[0] ^ MAGIC))


def stun(kind, transaction, attributes, password):
    """a signed STUN message, as ICE has them (MESSAGE-INTEGRITY, FINGERPRINT)"""
    def head(extra):
        return struct.pack(">HHI", kind, len(attributes) + extra, MAGIC) + transaction
    mac = hmac.new(password.encode(), head(24) + attributes, hashlib.sha1).digest()
    attributes += attribute(0x0008, mac)
    crc = zlib.crc32(head(8) + attributes) ^ 0x5354554E
    return head(8) + attributes + attribute(0x8028, struct.pack(">I", crc))


def candidate(kind, addr, priority, transport="UDP", more=""):
    return f"a=candidate:{priority % 97 + 1} 1 {transport} {priority} {addr[0]} {addr[1]} typ {kind}{more}"


def udp(addr=HERE, family=socket.AF_INET):
    s = socket.socket(family, socket.SOCK_DGRAM)
    s.bind((addr, 0))
    s.setblocking(False)
    return s


def free_port(addr):
    s = udp(addr)
    port = s.getsockname()[1]
    s.close()
    return port


class Hostile:
    """the other player: its sockets, by the lie each is named in"""

    def __init__(self, rng, relay_ports):
        self.rng, self.relay_ports = rng, relay_ports
        self.ufrag, self.pwd = "evil%04d" % rng.randrange(10000), "hostilehostilehostile%04d" % rng.randrange(10000)
        self.udp = {n: udp() for n in ("relay", "host", "srflx", "sdp relay", "sdp host", "sdp srflx", "probe")}
        self.udp["elsewhere relay"] = udp("127.0.0.3")
        try:
            self.udp["host on IPv6"] = udp("::1", socket.AF_INET6)
        except OSError:
            pass
        self.tcp = {n: socket.create_server((HERE, 0)) for n in ("relay by TCP", "host by TCP")}
        for s in self.tcp.values():
            s.setblocking(False)
        self.shown, self.relayed, self.data, self.player = [], 0, 0, None

    def lie(self, name):
        s = self.udp.get(name) or self.tcp[name]
        kind = re.search("relay|host|srflx", name).group(0)
        by_tcp = name in self.tcp
        return candidate(kind, s.getsockname()[:2], self.rng.randrange(1, 2 ** 31), "TCP" if by_tcp else "UDP",
                         " tcptype passive" if by_tcp else " raddr 0.0.0.0 rport 0" if kind != "host" else "")

    def description(self):
        inside = [n for n in self.udp if n.startswith("sdp ")]
        self.rng.shuffle(inside)
        return "|".join([f"a=ice-ufrag:{self.ufrag}", f"a=ice-pwd:{self.pwd}", *map(self.lie, inside),
                         "a=ice-options:ice2 trickle", ""])

    def lines(self):
        names = [n for n in [*self.udp, *self.tcp] if n != "probe" and not n.startswith("sdp ")]
        self.rng.shuffle(names)
        return [self.lie(n) for n in names]

    def probe(self, real):
        """checks straight to the player's real socket, as if its address had been guessed"""
        ufrag, pwd = self.player
        for name in ("probe", "relay"):
            body = (attribute(0x0006, f"{ufrag}:{self.ufrag}".encode()) +
                    attribute(0x0024, struct.pack(">I", 2 ** 30)) + attribute(0x802A, bytes([255] * 8)) +
                    attribute(0x0025, b""))
            self.udp[name].sendto(stun(REQUEST, self.rng.randbytes(12), body, pwd), real)
            self.udp[name].sendto(b"game data?", real)

    def pump(self, seconds):
        socks = {s: n for n, s in [*self.udp.items(), *self.tcp.items()]}
        end = time.monotonic() + seconds
        while (left := end - time.monotonic()) > 0:
            for s in select.select(list(socks), [], [], left)[0]:
                name = socks[s]
                if name in self.tcp:
                    conn, src = s.accept()
                    conn.close()
                    self.shown.append((name, src))
                    continue
                try:
                    packet, src = s.recvfrom(4096)
                except OSError:
                    continue  # (Windows says so when a packet we sent found nobody)
                if src[0] != HERE or src[1] not in self.relay_ports:
                    self.shown.append((name, src))
                else:
                    self.relayed += 1
                self.answer(s, packet, src)

    def answer(self, s, packet, src):
        if len(packet) < 20 or packet[0] & 0xC0 or struct.unpack(">I", packet[4:8])[0] != MAGIC:
            self.data += packet.startswith(b"game ")
            return
        if struct.unpack(">H", packet[:2])[0] != REQUEST or s.family != socket.AF_INET:
            return
        s.sendto(stun(SUCCESS, packet[8:20], mapped(src), self.pwd), src)
        if self.player:  # ours back, naming this pair the one to use
            ufrag, pwd = self.player
            body = (attribute(0x0006, f"{ufrag}:{self.ufrag}".encode()) +
                    attribute(0x0024, struct.pack(">I", 2 ** 30)) + attribute(0x802A, bytes([255] * 8)) +
                    attribute(0x0025, b""))
            s.sendto(stun(REQUEST, self.rng.randbytes(12), body, pwd), src)

    def close(self):
        for s in [*self.udp.values(), *self.tcp.values()]:
            s.close()


def one_try(exe, turn_port, relay_ports, seed, flags, watch):
    """one game of the hostile player: (packets that showed the real address, relayed ones, data ones, bad reports)"""
    rng = random.Random(seed)
    bind = PLAYER if seed % 2 else "-"
    port = free_port(PLAYER)
    player = Tool(exe, "player", HERE, turn_port, USER, PASSWORD, bind, port, flags)
    evil = Hostile(rng, relay_ports)
    try:
        offers = seed % 4 < 2  # who makes the offer: the lies in the hostile player's answer, or in its offer
        if offers:
            player.say("start")
            player.wait("ret start")
        player.say("remote " + evil.description())
        player.wait("ret remote")
        if not offers:
            player.say("start")
            player.wait("ret start")
        mine = player.wait("sdp ")
        evil.player = (re.search(r"ice-ufrag:([^|]+)", mine).group(1), re.search(r"ice-pwd:([^|]+)", mine).group(1))
        if rng.random() < 0.5:  # before our relayed address is known, or after
            player.wait("gathered")
        for text in evil.lines():
            player.say("cand " + text)
        real = (PLAYER if bind == PLAYER else HERE, port)
        end = time.monotonic() + watch
        while time.monotonic() < end:
            evil.probe(real)
            player.say("send game data")
            evil.pump(0.1)
        player.wait("gathered")
        player.say("sdp")
        evil.pump(0.1)
        player.poll()
        reported = [t for t in player.seen if t.startswith("cand ")]
        reported += [c for t in player.seen if t.startswith("sdp ") for c in t.split("|") if "candidate:" in c]
        bad = [t for t in reported if " typ relay" not in t or PLAYER in t or f" {port} " in t]
        return evil.shown, evil.relayed, evil.data, bad
    finally:
        player.close()
        evil.close()


class Turn:
    """libjuice's TURN server on this computer, a new one for each kind of player: a player that is gone keeps its relay
    port for ten minutes, and there are 200"""

    def __init__(self, exe):
        self.port, first = free_port(HERE), random.randrange(20000, 30000, 200)
        self.ports = range(first, first + 200)
        self.tool = Tool(exe, "turn", HERE, self.port, self.ports[0], self.ports[-1], USER, PASSWORD)

    def __enter__(self):
        self.tool.wait("turn ")
        return self

    def __exit__(self, *_):
        self.tool.close()


def pair(exe, turn_port, flags):
    """two honest players through the TURN server: what each got of the other's data"""
    a, b = (Tool(exe, "player", HERE, turn_port, USER, PASSWORD, PLAYER, free_port(PLAYER), flags) for _ in "ab")
    try:
        a.say("start")
        b.say("remote " + a.wait("sdp ")[4:])
        b.wait("ret remote")
        b.say("start")
        a.say("remote " + b.wait("sdp ")[4:])
        for x, y in ((a, b), (b, a)):
            x.wait("gathered")
            y.say(x.wait("cand "))
        for x, name in ((a, "a"), (b, "b")):
            x.wait("state completed", 20)
            x.say(f"send hello from {name}")
        return a.wait("recv ")[5:] == "hello from b" and b.wait("recv ")[5:] == "hello from a"
    finally:
        a.close()
        b.close()


# (address, taken by the released games' rule); nothing is sent to any of them: the player never gathers
RULE = [("8.8.8.8", 1), ("104.30.1.2", 1), ("172.32.0.1", 1), ("100.128.0.1", 1), ("223.255.255.1", 1),
        ("0.1.2.3", 0), ("10.1.2.3", 0), ("100.64.0.1", 0), ("100.127.255.1", 0), ("127.0.0.1", 0),
        ("169.254.1.1", 0), ("172.16.0.1", 0), ("172.31.255.1", 0), ("192.0.0.8", 0), ("192.0.2.1", 0),
        ("192.88.99.1", 0), ("192.168.1.10", 0), ("198.19.0.1", 0), ("198.51.100.1", 0), ("203.0.113.1", 0),
        ("224.0.0.251", 0), ("240.0.0.1", 0), ("255.255.255.255", 0), ("2606:4700::1", 0), ("::1", 0),
        ("::ffff:8.8.8.8", 0), ("player.example", 0)]


def rules(exe):
    """what the released games' build takes wrongly, or wrongly refuses"""
    wrong = []

    def ask(lines):
        p = Tool(exe, "player", HERE, 9, USER, PASSWORD, "-", 0, "relay")
        try:
            p.say(f"remote a=ice-ufrag:abcd|a=ice-pwd:{'p' * 24}|")
            p.wait("ret remote 0")
            for i, text in enumerate(lines):
                p.say("cand " + text)
            p.say("done")
            p.wait("ret done")
            return [int(t.split()[2]) for t in p.seen if t.startswith("ret cand")]
        finally:
            p.close()

    for addr, taken in RULE:
        if (ask([candidate("relay", (addr, 5000), 9)]) == [0]) != bool(taken):
            wrong.append(addr)
    for name, text in (("host", candidate("host", ("8.8.8.8", 5000), 9)),
                       ("srflx", candidate("srflx", ("8.8.8.8", 5000), 9)),
                       ("port 0", candidate("relay", ("8.8.8.8", 0), 9)),
                       ("TCP", candidate("relay", ("8.8.8.8", 5000), 9, "TCP", " tcptype passive"))):
        if ask([text]) == [0]:
            wrong.append(name)
    many = ask([candidate("relay", (f"8.8.8.{n}", 5000), n) for n in range(1, 12)])
    if many.count(0) != 4:
        wrong.append(f"{many.count(0)} of 11 candidates")
    return wrong


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--build", required=True, help="the headless build's folder")
    a.add_argument("--tries", type=int, default=100, help="at most 190")
    a.add_argument("--watch", type=float, default=1.5, help="seconds of each try")
    a.add_argument("--long", action="store_true", help="also one try of 60 s each way (keep-alives, checks given up)")
    a = a.parse_args()
    suffix = ".exe" if os.name == "nt" else ""
    ours, release, stock = (os.path.join(os.path.abspath(a.build), n + suffix)
                            for n in ("ice_tool", "ice_tool_rules", "ice_tool_stock"))
    for exe, says in ((ours, "test-addresses"), (release, "public-ipv4"), (stock, "stock")):
        if not os.path.isfile(exe):
            sys.exit(f"ice_hostile: no {exe}: ninja -C {a.build} ice_tool ice_tool_rules ice_tool_stock")
        if not subprocess.run([exe, "rules"], capture_output=True, text=True).stdout.strip().endswith(says):
            sys.exit(f"ice_hostile: {exe} isn't the build it should be")

    failed = []

    def check(good, text):
        print(("ok    " if good else "FAIL  ") + text, flush=True)
        if not good:
            failed.append(text)

    with Turn(ours) as turn:
        check(pair(ours, turn.port, "relay"), "two relay-only players connect and talk")
    plans = [("", a.tries, a.watch)] + ([(" (60 s)", 1, 60.0)] if a.long else [])
    for note, tries, watch in plans:
        for exe, flags, name in ((ours, "relay stun", "relay-only"), (stock, "stun", "libjuice's own agent.c")):
            shown = quiet = packets = badly = 0
            example = None
            with Turn(ours) as turn:
                for seed in range(tries):
                    seen, relayed, data, bad = one_try(exe, turn.port, turn.ports, seed, flags, watch)
                    shown += bool(seen)
                    packets += len(seen)
                    badly += bool(bad)
                    quiet += not relayed or not data
                    example = example or (seen[0] if seen else bad[0] if bad else None)
            counts = f"{name}{note}: real address shown in {shown} of {tries} tries, {packets} packets"
            reports = f"{name}{note}: an own address reported in {badly} of {tries} tries"
            if exe == ours:
                check(shown == 0 and packets == 0, counts + (f", first {example}" if example else ""))
                check(badly == 0, reports)
                check(quiet == 0, f"{name}{note}: checks and data came through the relay in {tries - quiet} of {tries} tries")
            else:
                check(shown == tries, counts + " (must be all)")
                check(badly == tries, reports + " (must be all)")

    wrong = rules(release)
    check(not wrong, f"the released games' address rule{': wrong about ' + ', '.join(wrong) if wrong else ''}")
    p = Tool(ours, "player", HERE, 9, USER, PASSWORD, PLAYER, free_port(PLAYER), "relay noturn")
    p.say("start")
    check(p.wait("ret start") != "ret start 0", "no gathering without a TURN server")
    p.close()
    print(f"ice_hostile: {'FAILED' if failed else 'passed'}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
