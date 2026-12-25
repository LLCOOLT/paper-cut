#!/usr/bin/env python3
"""tools/port/netshape.py measured: its rules by themselves, and its "lan" way between two made-up devices (127.0.0.2 and
127.0.0.3) and echo servers, all on this computer. About two minutes.

  python tests/port/netshape_check.py"""
import asyncio
import os
import random
import statistics
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "tools", "port"))
import netshape  # noqa: E402

BAD = []


def check(ok, what):
    print("  ok   " if ok else "  WRONG", what)
    if not ok:
        BAD.append(what)


def rules():
    """a simulated hour of packets over the two legs of a line, with no clock"""
    for name, rtt, loss in (("good", 40, 0), ("far", 150, 5), ("stall", 150, 5)):
        r = netshape.legs(netshape.parse("line:" + name), 2)
        ways = [[netshape.PacketShaper(r, 5, f"{w}{k}") for k in range(2)] for w in range(2)]
        for w in ways:
            for s in w:
                s.start = 0.0
        came, sent, order, last, gaps, seen = [[], []], 0, 0, 0, [], 0.0
        for i in range(108000):
            t = i * 1000.0 / 30
            sent += 1
            for w in range(2):
                for a in ways[w][0].release(t):
                    for b in ways[w][1].release(a):
                        came[w].append(b - t)
                        if w == 0:
                            order += b < last
                            last = max(last, b)
                            if b - seen > 1000:
                                gaps.append(b - seen)
                            seen = max(seen, b)
        got = statistics.mean(came[0]) + statistics.mean(came[1])
        gone = 100.0 * (1 - len(came[0]) / sent)
        want = loss if name != "stall" else 100 * (1 - 0.95 * 28 / 30)
        check(abs(got - rtt) < 2 and abs(gone - want) < 0.6, f"line:{name}, an hour: {got:.0f} ms there and back ({rtt}), "
              f"{gone:.1f}% gone ({want:.1f}), {order} passed another, {len(gaps)} silences" +
              (f" of {min(gaps) / 1000:.1f} to {max(gaps) / 1000:.1f} s" if gaps else ""))
        check(len(gaps) == (119 if name == "stall" else 0), f"line:{name}: {len(gaps)} silences over a second")
    for n in (1, 2):
        r = netshape.legs(netshape.parse("burst:1000/1000/10"), n)
        ways, came = [netshape.PacketShaper(r, 5, f"burst{k}") for k in range(n)], 0
        for i in range(50000):
            at = [i * 20.0]
            for s in ways:
                at = [b for a in at for b in s.release(a)]
            came += len(at)
        gone = 100.0 * (1 - came / 50000)
        check(abs(gone - 10) < 0.6, f"bursts of 10% over {n} legs: {gone:.1f}% gone")
    for spec, put, want in (("stall:5+2/7+3", 6, 10), ("stall:7+3/5+2", 6, 10), ("stall:5+2/8+3", 6, 7),
                            ("stall:28+2,stall_every:30+2", 29, 32), ("stall:5+2/7+3", 10, 10)):
        s = netshape.Shaper(spec)
        s.start = 0.0
        check(s.delay(put * 1000.0) == want * 1000.0, f"{spec}: put in at {put} s, let go at {s.last / 1000:g} ({want})")
    for wrong in ("line:near", "stall_every:2+30", "dup", "lat:x", "speed:4"):
        try:
            netshape.parse(wrong)
            check(False, f"{wrong}: taken")
        except ValueError:
            pass
    for wrong in ("9=1.1.1.1:443", "9=relay.example:443", "9=0.0.0.0:1", "70000=127.0.0.1:1", "x",
                  "9=2002:101:101::1:443", "9=64:ff9b:1::101:101:443", "9=255.255.255.255:1", "9=::ffff:1.1.1.1:443"):
        try:
            netshape.way(wrong)
            check(False, f"{wrong}: taken")
        except ValueError:
            pass


    for right in ("9=192.168.1.4:1", "9=[fe80::1]:1", "9=::ffff:10.0.0.1:1", "9=[::1]:1", "9=172.31.0.1:1", "9=[fd00::2]:1"):
        netshape.way(right)


class Packets(asyncio.DatagramProtocol):
    def __init__(self, got):
        self.got = got

    def connection_made(self, tr):
        self.tr = tr

    def datagram_received(self, data, addr):
        self.got(self.tr, data, addr)

    def error_received(self, exc):
        pass


async def pings(addr, port, seconds, hz=60):
    """{number: (sent, [came back])}, in ms"""
    loop = asyncio.get_running_loop()
    out = {}

    def got(_, data, __):
        out[struct.unpack("<I", data[:4])[0]][1].append(netshape.now_ms())

    tr, _ = await loop.create_datagram_endpoint(lambda: Packets(got), local_addr=(addr, 0), remote_addr=("127.0.0.1", port))
    t0 = netshape.now_ms()
    for i in range(int(seconds * hz)):
        out[i] = (netshape.now_ms(), [])
        tr.sendto(struct.pack("<I", i) + b"x" * 200)
        await asyncio.sleep(max(0.0, (t0 + (i + 1) * 1000.0 / hz - netshape.now_ms()) / 1000.0))
    await asyncio.sleep(1)
    tr.close()
    return out


def summed(p):
    rtt = [b[0] - a for a, b in p.values() if b]
    return statistics.mean(rtt), 100.0 * sum(1 for _, b in p.values() if not b) / len(p)


async def shaped(net, devices, legs, run):
    froms = []

    def echo(tr, data, addr):
        if addr not in froms:
            froms.append(addr)
        tr.sendto(data, addr)

    loop = asyncio.get_running_loop()
    tr, _ = await loop.create_datagram_endpoint(lambda: Packets(echo), local_addr=("127.0.0.1", 0))

    async def back(r, w):
        try:
            while data := await r.read(65536):
                w.write(data)
                await w.drain()
        except OSError:
            pass
        w.close()

    srv = await asyncio.start_server(back, "127.0.0.1", 0)
    udp = f"0=127.0.0.1:{tr.get_extra_info('sockname')[1]}"
    tcp = f"0=127.0.0.1:{srv.sockets[0].getsockname()[1]}"
    argv = ["--listen", "127.0.0.1", "--udp", udp, "--tcp", tcp, "--net", net, "--legs", str(legs), "--seconds", "120"]
    for d in devices:
        argv += ["--device", d]
    up = loop.create_future()
    task = loop.create_task(netshape.lan(netshape.options(argv), lambda *x: up.set_result(x)))
    lan, ports, stop = await up
    try:
        await run(lan, ports[udp], ports[tcp], froms)
    finally:
        stop.set()
        await task
        tr.close()
        srv.close()


async def lines(lan, udp, tcp, froms):
    # one device's leg alone, there and back: half of Far's delay, and 1 - .95^.5 lost each way
    a, b = await asyncio.gather(pings("127.0.0.2", udp, 25), pings("127.0.0.3", udp, 25))
    rtt, gone = summed(a)
    check(abs(rtt - 75) < 5 and abs(gone - 5) < 2.5, f"packets, one leg of Far: {rtt:.1f} ms there and back (75), "
          f"{gone:.1f}% gone (5)")
    rtt, gone = summed(b)
    check(abs(rtt - 20) < 4 and gone < 0.5, f"packets, the other device on Good: {rtt:.1f} ms (20), {gone:.1f}% gone (0)")


async def stream(lan, udp, tcp, froms):
    r, w = await asyncio.open_connection("127.0.0.1", tcp, local_addr=("127.0.0.2", 0))
    times, silent, last = [], [], None
    for i in range(400):
        t = netshape.now_ms()
        w.write(struct.pack("<I", i) * 25)
        data = await r.readexactly(100)
        if data != struct.pack("<I", i) * 25:
            check(False, "a stream's bytes changed")
        now = netshape.now_ms()
        times.append(now - t)
        if last is not None and now - last > 1000:
            silent.append(now - last)
        last = now
    normal = statistics.median(times)
    check(145 < normal < 165, f"a stream on all of Stall: {normal:.0f} ms there and back (150)")
    check(3 <= len(silent) <= 8 and all(1900 < x < 3100 for x in silent),
          f"... {len(silent)} silences of {', '.join(f'{x / 1000:.1f}' for x in silent)} s (2 s every 10)")
    # a megabyte whole and in order, more than may be under way at once
    big = random.Random(4).randbytes(1 << 20)
    task = asyncio.ensure_future(r.readexactly(len(big)))
    w.write(big)
    check(await task == big, "a megabyte came back whole and in order")
    w.write_eof()
    check(await r.read() == b"", "... and its end came through")
    w.close()


async def moved(lan, udp, tcp, froms):
    async def talk(addr):
        r, w = await asyncio.open_connection("127.0.0.1", tcp, local_addr=(addr, 0))
        w.write(b"hello")
        await r.readexactly(5)
        return r, w

    (r2, w2), (r3, w3) = await talk("127.0.0.2"), await talk("127.0.0.3")
    a, b, _ = await asyncio.gather(pings("127.0.0.2", udp, 9), pings("127.0.0.3", udp, 9), asyncio.sleep(0))
    dark = [t for t, back in a.values() if not back]
    span = max(dark) - min(dark)
    check(1900 < span < 2150, f"another network: packets gone for {span / 1000:.2f} s (2)")
    check(not [1 for _, back in b.values() if not back], "... the other device lost none")
    check(len(froms) == 3, f"... the server sees {len(froms)} ports: the device's old, its new, the other's (3)")
    w3.write(b"still")
    check(await asyncio.wait_for(r3.readexactly(5), 3) == b"still", "... the other's connection lives")
    w2.write(b"still")
    try:
        got = await asyncio.wait_for(r2.read(5), 3)
        check(False, f"... its old connection says {got!r}")
    except TimeoutError:
        check(True, "... its old connection is dead without a word")
    r, w = await asyncio.wait_for(talk("127.0.0.2"), 3)
    check(True, "... a new one works")
    check(lan.key("stall 127.0.0.2 1.5") and lan.key("stall 10.9.9.9 1") and lan.key("nonsense") and not lan.key("quit"),
          "by hand: a stall taken, others refused")
    t = netshape.now_ms()
    w.write(b"after")
    await r.readexactly(5)
    check(1400 < netshape.now_ms() - t < 1800, f"... {netshape.now_ms() - t:.0f} ms (1500 and the way)")
    for x in (w, w2, w3):
        x.close()


async def joins_late(lan, udp, tcp, froms):
    await asyncio.sleep(3)  # (its change of network, at 2 s, would be past by the shaper's own clock)
    r, w = await asyncio.open_connection("127.0.0.1", tcp, local_addr=("127.0.0.2", 0))
    t = netshape.now_ms()
    w.write(b"hello")
    try:
        await asyncio.wait_for(r.readexactly(5), 1.5)
        check(True, f"a device that joins late: its first connection works ({netshape.now_ms() - t:.0f} ms)")
    except TimeoutError:
        check(False, "a device that joins late: its first connection is dead")
    a = await pings("127.0.0.2", udp, 4)
    dark = [t for t, back in a.values() if not back]
    span = max(dark) - min(dark) if dark else 0
    check(850 < span < 1150, f"... and its network changes 2 s after it came: nothing for {span / 1000:.2f} s (1), once")
    w.close()


async def main():
    print("the rules:")
    rules()
    print("through this computer:")
    await shaped("line:good", ["127.0.0.2=line:far"], 2, lines)
    await shaped("line:good", ["127.0.0.2=lat:65,jitter:20,stall_every:10+2"], 1, stream)
    await shaped("lat:5", ["127.0.0.2=lat:5,wifi:4+2"], 1, moved)
    await shaped("lat:5", ["127.0.0.2=lat:5,wifi:2+1"], 1, joins_late)
    print("netshape_check:", f"{len(BAD)} WRONG" if BAD else "ok")
    return 1 if BAD else 0


if __name__ == "__main__":
    with netshape.FineTimer():
        sys.exit(asyncio.run(main(), loop_factory=asyncio.SelectorEventLoop))
