#!/usr/bin/env python3
"""Network conditions for the online tests: one connection's frames held and let go as a real link would
(sync_test_relay.py's --net, relay_bridge.py's --net). TCP-like only: frames never get lost, duplicated or
out of order (the relay's WebSocket never does that either; a message's own drops, duplicates and reorders
are the game's $TTYD_NET_FAULTS, port/src/common/online_faults_pc.c, which knows which messages may go).

A spec is rules separated by commas (times in ms unless said):
  lat:A-B        one-way latency, A to B (lat:80 for a fixed one)
  jitter:J       up to J more per frame, at random (order kept: a frame never passes the one before it)
  loss:P         P percent of frames "lost" once: held for a retransmission (rto, default 3 x latency, at
                 least 200), and everything behind it with it (head-of-line blocking, as TCP)
  burst:E/L/P    every E ms a burst L ms long in which the loss is P percent (a Wi-Fi hiccup)
  rto:R          the retransmission's wait
  stall:S+D      S seconds after the connection's first frame, nothing for D seconds, then all of it at once
                 (several: stall:5+8/20+12)
  stall_every:S+D  every S seconds, nothing for D seconds (the first after S)
  dup:P          P percent come twice (packets only)
  wifi:S+D       S seconds in, another network: nothing for D seconds, the connections there were are dead without a
                 word, packets come from another port (several: wifi:60+2/300+5). Only "lan" below does all of that, and
                 counts from the device's own first packet or connection; on a connection's frames it is a stall
  bw:K           K kilobytes a second at most (serialisation delay)
  seed:N         the random numbers' seed (with the connection's name: a combination reruns alike)
  line:NAME      one of the online table's lines (net_feel.py), whole, one way of it: good (40 ms there and back), far (150 ms, 5%
                 loss, 20 ms jitter), stall (far with 2 s of nothing every 30 s). Rules after it add to it or win

Shaper(spec, seed, name).delay(now, length) -> the frame's release time; the caller sends frames in order at
their release times. Counts: Shaper.stats(). PacketShaper(...).release(now, length) -> the release times of a packet
(UDP): none (lost, or in a stall), one, or two; they may pass each other.

Two real devices on a bad line, through this computer (no administrator rights, nothing installed):

  netshape.py lan --listen ADDRESS [--tcp PORT=HOST:PORT ...] [--udp PORT=HOST:PORT ...]
                  [--net SPEC] [--device ADDRESS=SPEC ...] [--legs 1|2] [--seconds N] [--log FILE] [--keys]

  --listen   this computer's own address on the home network (or 127.0.0.1): never every address
  --tcp      the relay: what comes to PORT here goes on to HOST:PORT; --udp the same for the TURN server. HOST is
             an address of this computer or this network; anything on the internet is refused, so a test can't reach
             the real relay
  --net      every device's line, --device one device's own (a phone's: --device 192.168.1.30=line:far,wifi:60+2)
  --legs     2 (default): both devices come through here, and a packet from one to the other passes twice, so each
             leg gets half the delay and jitter and its share of the loss. 1: only one of them does
  --keys     lines on standard input: "wifi ADDRESS SECONDS", "stall ADDRESS SECONDS", "quit"

  Both games are told this computer's ports instead of the relay's and the TURN server's, and must use the TURN way only:
  two devices in one house find each other directly otherwise, and pass this by.

What it can't do:
  - TCP is shaped as a stream of bytes, not as packets: a loss is a wait for the resend with everything behind it held, as
    a player sees it, but the device's own TCP never sees one (its connection opens at once and it doesn't slow down).
  - A Wi-Fi change is the far side's half: silence, dead connections, another port. The device keeps its own address, so its
    system never tells the game "the network changed". For that, switch the phone's Wi-Fi off by hand.
  - Nothing it wasn't given: other ports, the direct way between the devices, names looked up.
  - Windows asks once whether Python may be reached from the network. Yes to that needs an administrator; without it only
    this computer's own games get through (a phone by cable: "adb reverse" carries the TCP half, never UDP).
  - Times are good to about 2 ms on a quiet computer; "late" in its report says how good they were.
"""
import argparse
import asyncio
import collections
import ipaddress
import random
import sys
import threading
import time
import zlib

LINES = {"good": "lat:20", "far": "lat:65,jitter:20,loss:5", "stall": "lat:65,jitter:20,loss:5,stall_every:30+2"}


def parse(spec):
    """{rule: value} from a spec string ('' or None: no rules); raises ValueError on an unknown rule"""
    rules = {}
    toks = []
    for tok in (spec or "").split(","):
        name = tok.strip()
        if name.startswith("line:"):
            if name[5:] not in LINES:
                raise ValueError(f"net rule {name!r}: one of {', '.join(LINES)}")
            toks += LINES[name[5:]].split(",")
        else:
            toks.append(tok)
    for tok in toks:
        tok = tok.strip()
        if not tok:
            continue
        if ":" not in tok:
            raise ValueError(f"net rule {tok!r}: rule:value")
        k, v = tok.split(":", 1)
        if k == "lat":
            lo, _, hi = v.partition("-")
            rules[k] = (float(lo), float(hi or lo))
        elif k in ("jitter", "loss", "rto", "bw", "dup"):
            rules[k] = float(v)
        elif k == "burst":
            e, l, p = v.split("/")
            rules[k] = (float(e), float(l), float(p))
        elif k == "stall_every":
            s, d = v.split("+")
            rules[k] = (float(s) * 1000.0, float(d) * 1000.0)
            if not rules[k][0] > rules[k][1] >= 0:
                raise ValueError(f"net rule {tok!r}: longer apart than it lasts")
        elif k in ("stall", "wifi"):
            rules[k] = []
            for one in v.split("/"):
                s, d = one.split("+")
                rules[k].append((float(s) * 1000.0, float(d) * 1000.0))
        elif k == "seed":
            rules[k] = int(v)
        else:
            raise ValueError(f"net rule {k!r}: one of lat, jitter, loss, burst, rto, stall, stall_every, wifi, dup, bw, seed, line")
    return rules


def legs(rules, n):
    """these rules for each of n shaped legs a packet passes one after the other: together they make the line asked for (a
    stall is all legs' at once: they share a start)"""
    r = dict(rules)
    if n > 1:
        if "rto" not in r and r.get("loss"):
            r["rto"] = max(200.0, 3.0 * r.get("lat", (0.0, 0.0))[1])
        if "jitter" in r:
            r["jitter"] /= n
        if "lat" in r:
            r["lat"] = tuple(x / n for x in r["lat"])
        for k in ("loss", "dup"):
            if k in r:
                r[k] = share(r[k], n)
        if "burst" in r:
            r["burst"] = (*r["burst"][:2], share(r["burst"][2], n))
    return r


def share(percent, n):
    """what each of n legs loses so that together they lose that many percent"""
    return 100.0 * (1.0 - (1.0 - min(max(percent, 0.0), 100.0) / 100.0) ** (1.0 / n))


class Shaper:
    def __init__(self, spec, seed=1, name=""):
        self.rules = parse(spec) if isinstance(spec, str) or spec is None else dict(spec)
        s = self.rules.get("seed", seed)
        self.rng = random.Random((int(s) * 1000003) ^ zlib.crc32(name.encode()))
        self.start = None
        self.last = 0.0
        self.frames = self.lost = self.stalled = 0
        self.held_ms = 0.0

    def active(self):
        return bool(self.rules)

    def delay(self, now_ms, length=0):
        """the release time (ms, the same clock as now_ms) of a frame put in now"""
        r = self.rules
        if self.start is None:
            self.start = now_ms
        self.frames += 1
        t = now_ms
        lo, hi = r.get("lat", (0.0, 0.0))
        t += lo if hi <= lo else self.rng.uniform(lo, hi)
        if r.get("jitter"):
            t += self.rng.uniform(0, r["jitter"])
        loss = r.get("loss", 0.0)
        if "burst" in r:
            every, length_ms, p = r["burst"]
            if every > 0 and (now_ms - self.start) % every < length_ms:
                loss = max(loss, p)
        if loss > 0 and self.rng.random() * 100.0 < loss:
            self.lost += 1
            t += r.get("rto", max(200.0, 3.0 * hi))
        if r.get("bw"):
            t += length / r["bw"]  # (K kilobytes a second: length / K ms)
        end = self.stall_end(t)
        self.stalled += end is not None
        while end is not None and end > t:  # (over right where another begins: that one holds it too)
            t = end
            end = self.stall_end(t)
        t = max(t, self.last)  # (in order: TCP never lets a frame pass another)
        self.held_ms += t - now_ms
        self.last = t
        return t

    def stall_end(self, t):
        """when the stall t is in is over; None: it is in none"""
        end = None
        r = self.rules
        for s, d in r.get("stall", []) + r.get("wifi", []):
            if self.start + s <= t < self.start + s + d:
                end = max(end or 0.0, self.start + s + d)
        if "stall_every" in r:
            every, d = r["stall_every"]
            since = (t - self.start) % every
            if t - self.start >= every and since < d:
                end = max(end or 0.0, t - since + d)
        return end

    def stats(self):
        n = max(self.frames, 1)
        return (f"frames {self.frames}, lost-and-resent {self.lost}, stalled {self.stalled}, "
                f"mean hold {self.held_ms / n:.0f} ms")


class PacketShaper(Shaper):
    """the same rules for packets (UDP): lost ones don't come, late ones pass each other, a stall lets nothing through"""

    def release(self, now_ms, length=0):
        r = self.rules
        if self.start is None:
            self.start = now_ms
        self.frames += 1
        loss = r.get("loss", 0.0)
        if "burst" in r:
            every, length_ms, p = r["burst"]
            if every > 0 and (now_ms - self.start) % every < length_ms:
                loss = max(loss, p)
        if self.rng.random() * 100.0 < loss:
            self.lost += 1
            return []
        out = []
        base = now_ms
        if r.get("bw"):
            self.last = max(self.last, now_ms) + length / r["bw"]
            base = self.last
        for _ in range(2 if self.rng.random() * 100.0 < r.get("dup", 0.0) else 1):
            lo, hi = r.get("lat", (0.0, 0.0))
            t = base + self.rng.uniform(lo, hi) + self.rng.uniform(0, r.get("jitter", 0.0))
            if self.stall_end(t) is not None:
                self.stalled += 1
                continue
            self.held_ms += t - now_ms
            out.append(t)
        return out


# ---- lan: a relay for two real devices ----

QUEUE = 256 << 10  # bytes under way in one direction of a connection; past it the sender waits, as TCP's window has it
MOST = 256  # connections, and packet senders, at once
IDLE_MS = 180000.0


def now_ms():
    return time.monotonic() * 1000.0


# (Python's is_private holds more than homes: ways out by 6to4 and NAT64, the broadcast address)
HOME = [ipaddress.ip_network(x) for x in ("127.0.0.0/8", "10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "169.254.0.0/16",
                                          "::1/128", "fc00::/7", "fe80::/10")]


def home(host):
    """an address of this computer or this network, as itself; ValueError on any other"""
    a = ipaddress.ip_address(host)  # (a name is an error too: nothing is looked up)
    if not any(b in net for b in (getattr(a, "ipv4_mapped", None) or a,) for net in HOME if net.version == b.version):
        raise ValueError(f"{host}: only this computer's and this network's own addresses")
    return str(a)


def way(text):
    """"PORT=HOST:PORT" -> (port, host, port)"""
    port, _, to = text.partition("=")
    host, _, there = to.rpartition(":")
    port, there = int(port), int(there)
    if not (0 <= port < 65536 and 0 < there < 65536):
        raise ValueError(f"{text}: PORT=HOST:PORT")
    return port, home(host.strip("[]")), there


class Device:
    """one device's line, both ways of it, over all its connections"""

    def __init__(self, lan, addr, rules):
        changes = rules.get("wifi", [])
        self.lan, self.addr, self.rules = lan, addr, rules
        self.dark = 0.0  # nothing passes until then (stalls and changes asked for by hand)
        self.epoch = 0  # the network it is on: a connection of an earlier one is dead
        self.n = 0
        self.late = collections.deque(maxlen=20000)
        # (a change of network is this device's own, below, and counted from now: in the rules it would be a second one)
        self.rules = rules = {k: v for k, v in rules.items() if k != "wifi"}
        self.up, self.down = (PacketShaper(rules, lan.seed, f"{addr}/udp/{k}") for k in ("up", "down"))
        self.up.start = self.down.start = lan.start
        self.streams = []
        for s, d in changes:
            lan.loop.call_later(s / 1000.0, self.change, d)

    def stream(self, k):
        self.n += 1
        sh = Shaper(self.rules, self.lan.seed, f"{self.addr}/tcp/{self.n}/{k}")
        sh.start = self.lan.start
        self.streams.append(sh)
        return sh

    def change(self, ms):
        self.epoch += 1
        self.dark = max(self.dark, now_ms() + ms)
        self.lan.log(f"{self.addr}: another network, nothing for {ms / 1000:g} s")

    def report(self):
        late = sorted(self.late)
        p = f", let go late: half {late[len(late) // 2]:.1f} ms, 95 in 100 {late[len(late) * 95 // 100]:.1f} ms" if late else ""
        n = sum(x.frames for x in self.streams)
        self.lan.log(f"{self.addr}: packets up: {self.up.stats()}; down: {self.down.stats()}; {len(self.streams) // 2} "
                     f"connections, {n} pieces, {sum(x.lost for x in self.streams)} resent{p}")


class Ear(asyncio.DatagramProtocol):
    """a socket's packets handed on"""

    def __init__(self, got):
        self.got = got

    def datagram_received(self, data, addr):
        self.got(data, addr)

    def error_received(self, exc):
        pass  # (nobody there yet: the packet is lost, as on any line)


class Sender:
    """one device's port as the server sees it: a port of its own here, another after a change of network"""

    def __init__(self, dev):
        self.dev, self.epoch, self.at, self.tr, self.waiting = dev, dev.epoch, now_ms(), None, []


class Lan:
    def __init__(self, a, log):
        self.log, self.seed = log, a.seed
        self.loop = asyncio.get_running_loop()
        self.start = now_ms()
        self.rules = legs(parse(a.net), a.legs)
        self.own = {}
        for x in a.device:
            addr, _, spec = x.partition("=")
            self.own[home(addr)] = legs(parse(spec), a.legs)
        self.devices, self.senders, self.tasks, self.servers, self.conns = {}, {}, set(), [], 0

    def device(self, addr):
        try:
            addr = home(addr)
        except ValueError:
            return None
        if addr not in self.devices:
            if len(self.devices) >= MOST:
                return None
            self.devices[addr] = Device(self, addr, self.own.get(addr, self.rules))
            self.log(f"{addr}: here, {self.own.get(addr, self.rules) or 'nothing held'}")
        return self.devices[addr]

    def go(self, coro):
        t = self.loop.create_task(coro)
        self.tasks.add(t)
        t.add_done_callback(self.tasks.discard)

    def later(self, dev, due, epoch, do):
        def run():
            if epoch == dev.epoch and now_ms() >= dev.dark:
                dev.late.append(max(0.0, now_ms() - due))
                do()

        self.loop.call_at(self.loop.time() + max(0.0, due - now_ms()) / 1000.0, run)

    # packets

    async def udp(self, listen, port, host, there):
        front = None

        def up(data, addr):
            dev = self.device(addr[0])
            if dev is None or now_ms() < dev.dark:
                return
            key = (port, addr)
            s = self.senders.get(key)
            if s is None or s.epoch != dev.epoch:
                if len(self.senders) >= MOST:
                    return
                if s is not None:
                    self.senders[(port, addr, s.epoch)] = s  # (its old port stays, and nobody reads it)
                s = self.senders[key] = Sender(dev)
                self.go(opened(s, addr))
            s.at = now_ms()
            for due in dev.up.release(now_ms(), len(data)):
                self.later(dev, due, s.epoch, lambda s=s: s.tr.sendto(data) if s.tr else s.waiting.append(data)
                           if len(s.waiting) < 64 else None)

        async def opened(s, addr):
            def down(data, _):
                if s.epoch != s.dev.epoch or now_ms() < s.dev.dark:
                    return
                s.at = now_ms()
                for due in s.dev.down.release(now_ms(), len(data)):
                    self.later(s.dev, due, s.epoch, lambda: front.sendto(data, addr))

            s.tr, _ = await self.loop.create_datagram_endpoint(lambda: Ear(down), remote_addr=(host, there))
            for data in s.waiting:
                s.tr.sendto(data)
            s.waiting.clear()

        front, _ = await self.loop.create_datagram_endpoint(lambda: Ear(up), local_addr=(listen, port))
        self.servers.append(front)
        return front.get_extra_info("sockname")[1]

    async def tidy(self):
        while True:
            await asyncio.sleep(10)
            for k, s in list(self.senders.items()):
                if now_ms() - s.at > IDLE_MS:
                    del self.senders[k]
                    if s.tr:
                        s.tr.close()

    # streams

    async def tcp(self, listen, port, host, there):
        async def came(r, w):
            dev = self.device(w.get_extra_info("peername")[0])
            if dev is None or self.conns >= MOST:
                w.close()
                return
            self.conns += 1
            both, tasks = [w], []
            try:
                while now_ms() < dev.dark:
                    await asyncio.sleep((dev.dark - now_ms()) / 1000.0)
                epoch = dev.epoch
                r2, w2 = await asyncio.open_connection(host, there)
                both.append(w2)
                tasks = [self.loop.create_task(self.pipe(dev, epoch, r, w2, dev.stream("up"))),
                         self.loop.create_task(self.pipe(dev, epoch, r2, w, dev.stream("down")))]
                await asyncio.gather(*tasks)
            except (OSError, asyncio.IncompleteReadError):
                pass
            finally:
                self.conns -= 1
                for t in tasks:
                    t.cancel()
                for x in both:
                    x.close()

        srv = await asyncio.start_server(came, listen, port)
        self.servers.append(srv)
        return srv.sockets[0].getsockname()[1]

    async def pipe(self, dev, epoch, r, w, sh):
        q, room, more = collections.deque(), asyncio.Event(), asyncio.Event()
        size = 0
        room.set()

        async def out():
            nonlocal size
            while True:
                while not q:
                    more.clear()
                    await more.wait()
                due, data = q[0]
                due = max(due, dev.dark if data else 0.0)
                if due > now_ms():
                    await asyncio.sleep((due - now_ms()) / 1000.0)
                    continue
                q.popleft()
                if epoch != dev.epoch:
                    # its network is gone: both ends hear nothing more, and find that out by themselves
                    await asyncio.sleep(IDLE_MS / 1000.0)
                    return
                if not data:
                    if w.can_write_eof():
                        w.write_eof()
                    return
                dev.late.append(max(0.0, now_ms() - due))
                size -= len(data)
                if size < QUEUE:
                    room.set()
                w.write(data)
                await w.drain()

        async def into():
            nonlocal size
            while True:
                await room.wait()
                data = await r.read(16384)
                if epoch != dev.epoch:
                    q.append((0.0, data))
                    more.set()
                    return
                q.append((sh.delay(now_ms(), len(data)), data))
                more.set()
                if not data:
                    return
                size += len(data)
                if size >= QUEUE:
                    room.clear()

        tasks = [self.loop.create_task(out()), self.loop.create_task(into())]
        try:
            await asyncio.gather(*tasks)
        finally:
            for t in tasks:
                t.cancel()

    def key(self, text):
        w = text.split()
        try:
            if w[:1] == ["quit"]:
                return False
            dev = self.devices.get(home(w[1]))
            ms = float(w[2]) * 1000.0
            if dev is None or not 0 <= ms <= 600000 or w[0] not in ("wifi", "stall"):
                raise ValueError("no such device, or not wifi or stall")
            if w[0] == "wifi":
                dev.change(ms)
            else:
                dev.dark = max(dev.dark, now_ms() + ms)
                self.log(f"{dev.addr}: nothing for {ms / 1000:g} s")
        except (IndexError, ValueError) as e:
            self.log(f"wifi ADDRESS SECONDS, stall ADDRESS SECONDS, or quit ({e})")
        return True

    async def close(self):
        for d in self.devices.values():
            d.report()
        for s in self.servers:
            s.close()
        for s in self.senders.values():
            if s.tr:
                s.tr.close()
        for t in list(self.tasks):
            t.cancel()


async def lan(a, ready=None):
    out = open(a.log, "a", encoding="utf-8") if a.log else sys.stdout

    def log(text):
        print(f"[netshape] {time.strftime('%H:%M:%S')} {text}", file=out, flush=True)

    here = [home(x) for x in a.listen]
    lan = Lan(a, log)
    ports = {}
    stop = asyncio.Event()
    try:
        for kind, ways, start in (("tcp", a.tcp, lan.tcp), ("udp", a.udp, lan.udp)):
            for text in ways:
                port, host, there = way(text)
                for x in here:
                    ports[text] = await start(x, port, host, there)
                    log(f"{kind} {x}:{ports[text]} goes on to {host}:{there}")
        lan.go(lan.tidy())
        if a.keys:
            def keys():
                for text in sys.stdin:
                    if text.strip():
                        lan.loop.call_soon_threadsafe(lambda t=text: None if lan.key(t) else stop.set())

            threading.Thread(target=keys, daemon=True).start()
        if ready is not None:
            ready(lan, ports, stop)
        try:
            await asyncio.wait_for(stop.wait(), a.seconds)
        except TimeoutError:
            pass
    finally:
        await lan.close()
        if a.log:
            out.close()


class FineTimer:
    """Windows wakes a waiting program only every 15.6 ms unless asked, lets a program without a window go back to that, and
    a busy computer keeps it waiting: all three asked for here (no rights needed; it ends with the program)"""

    def __enter__(self):
        self.dll = None
        if sys.platform == "win32":
            import ctypes
            k = ctypes.WinDLL("kernel32")
            k.GetCurrentProcess.restype = ctypes.c_void_p
            me = ctypes.c_void_p(k.GetCurrentProcess())
            state = (ctypes.c_uint32 * 3)(1, 4, 0)  # (version, IGNORE_TIMER_RESOLUTION: ours to say, off)
            k.SetProcessInformation(me, 4, ctypes.byref(state), ctypes.sizeof(state))  # ProcessPowerThrottling
            k.SetPriorityClass(me, 0x80)  # HIGH_PRIORITY_CLASS
            self.dll = ctypes.WinDLL("winmm")
            self.dll.timeBeginPeriod(1)
        return self

    def __exit__(self, *_):
        if self.dll:
            self.dll.timeEndPeriod(1)


def options(argv):
    ap = argparse.ArgumentParser(prog="netshape.py lan", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--listen", action="append", required=True)
    ap.add_argument("--tcp", action="append", default=[])
    ap.add_argument("--udp", action="append", default=[])
    ap.add_argument("--net", default="line:far")
    ap.add_argument("--device", action="append", default=[])
    ap.add_argument("--legs", type=int, choices=(1, 2), default=2)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--seconds", type=float)
    ap.add_argument("--log")
    ap.add_argument("--keys", action="store_true")
    a = ap.parse_args(argv)
    if not a.tcp and not a.udp:
        ap.error("nothing to pass on: --tcp or --udp")
    try:
        for x in a.listen:
            home(x)
        for x in a.tcp + a.udp:
            way(x)
        parse(a.net)
        for x in a.device:
            home(x.partition("=")[0])
            parse(x.partition("=")[2])
    except ValueError as e:
        ap.error(str(e))
    return a


def lan_main(argv):
    """the "lan" line of the above (tools/port/net_shape_lan.py too)"""
    try:
        with FineTimer():
            asyncio.run(lan(options(argv)), loop_factory=asyncio.SelectorEventLoop)  # (the finer timer)
    except KeyboardInterrupt:
        pass
    except OSError as e:
        sys.exit(f"netshape: {e}")
    return 0


if __name__ == "__main__":
    if sys.argv[1:2] == ["lan"]:
        sys.exit(lan_main(sys.argv[2:]))
    sh = Shaper(sys.argv[1] if len(sys.argv) > 1 else "lat:50-150,jitter:20,loss:5,stall:1+2", 7, "demo")
    out = [round(sh.delay(i * 16.7, 200) - i * 16.7) for i in range(300)]
    print("holds (ms):", out[:40], "...")
    print(sh.stats())
