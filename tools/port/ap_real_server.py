#!/usr/bin/env python3
"""Starts a REAL Archipelago server (MultiServer.py from Archipelago's source release, in the ap-rig folder beside the
checkout: ap-rig/run_server.py, VERSIONS.md says which release) on a generated seed, for the testpass rows ap_real_*.
Used as a user_gen script: ap_real_server.py DEST --seed NAME [--port 38281] [--seconds 300]
  DEST         the server's log (the user folder's ap_server.log, a row's file_must reads it)
  --seed       a folder under ap-rig/out/ (made by ap-rig/gen.sh), its newest AP_*.zip is hosted
  --seconds    the server stops by itself after this long

The ap-rig folder is $AP_RIG, else ../ap-rig beside this checkout. Nothing of the rig, no seed and no Archipelago file
is ever committed: a row that names them says "needs_ap_rig": [seed, ...] and is skipped when they aren't there.
Server the port already has (an earlier row's, spawned by this script): stopped first, by its pid file.

A connection that drops (the ap_multi_* rows): --proxy puts the server on port + 2000 and a small TCP relay of this
script's own on the port, which the game connects to. The relay keeps the server and its state up while a mid_gen
call cuts the game's link:
  ap_real_server.py DEST --port P --cut close|silent [--down SECONDS]
  close    every link through the relay closed at once (both ends see the close), new ones refused for SECONDS
  silent   every link goes quiet: nothing more passes either way and the game's end is never closed (a network
           gone: Wi-Fi dropped, a cable pulled); the server's end is closed; new links refused for SECONDS
The relay writes "[proxy] ..." lines into <DEST>_proxy.log beside the server's log (ap_server_proxy.log); the cut call
writes its own line into its DEST once the relay has done it."""
import argparse, glob, os, socket, subprocess, sys, threading, time

PROXY_OFFSET = 2000  # (the {aport}s are 38400-39999: the server's ports are clear of every row's)


class Relay:
    """127.0.0.1:port -> 127.0.0.1:to, every link cut on a word from the cut file (cut_path)"""

    def __init__(self, port, to, log_path, cut_path):
        self.to = to
        self.cut_path = cut_path
        self.log = open(log_path, "a", encoding="utf-8")  # (its own file: the server's writes don't append)
        self.lock = threading.Lock()
        self.links = []  # [client, upstream, {"quiet": bool}]
        self.down_until = 0.0
        self.count = 0
        self.ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.ls.bind(("127.0.0.1", port))
        self.ls.listen(16)

    def say(self, text):
        with self.lock:
            self.log.write(f"[proxy] {time.strftime('%H:%M:%S')} {text}\n")
            self.log.flush()

    def pump(self, src, dst, state):
        try:
            while True:
                data = src.recv(65536)
                if not data:
                    break
                if state["quiet"]:
                    continue  # (a network gone: nothing arrives)
                dst.sendall(data)
        except OSError:
            pass
        if not state["quiet"]:
            for s in (src, dst):
                try:
                    s.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
            with self.lock:
                self.links = [x for x in self.links if x[2] is not state]
            if not state.get("said"):
                state["said"] = True
                self.say(f"link {state['n']} closed")

    def accept(self):
        while True:
            c, _ = self.ls.accept()
            if time.time() < self.down_until:
                self.say("a link refused (down)")
                c.close()
                continue
            try:
                u = socket.create_connection(("127.0.0.1", self.to), timeout=5)
                u.settimeout(None)
            except OSError as e:
                self.say(f"the server isn't answering: {e}")
                c.close()
                continue
            self.count += 1
            state = {"quiet": False, "n": self.count}
            with self.lock:
                self.links.append([c, u, state])
            self.say(f"link {self.count} open")
            threading.Thread(target=self.pump, args=(c, u, state), daemon=True).start()
            threading.Thread(target=self.pump, args=(u, c, state), daemon=True).start()

    def cut(self, mode, down):
        with self.lock:
            links, self.links = self.links, []
        self.down_until = time.time() + down
        for c, u, state in links:
            if mode == "silent":
                state["quiet"] = True
                try:
                    u.shutdown(socket.SHUT_RDWR)  # (the server's end: it sees the player go; the game's sees nothing)
                except OSError:
                    pass
            else:
                for s in (c, u):
                    try:
                        s.shutdown(socket.SHUT_RDWR)
                    except OSError:
                        pass
        self.say(f"cut ({mode}): {len(links)} link(s), new ones refused for {down:g} s")

    def watch(self):
        was_down = False
        while True:
            time.sleep(0.1)
            if os.path.exists(self.cut_path):
                try:
                    mode, down = open(self.cut_path).read().split()
                    self.cut(mode, float(down))
                    was_down = True
                except (OSError, ValueError) as e:
                    self.say(f"a cut word it can't read: {e}")
                try:
                    os.remove(self.cut_path)
                except OSError:
                    pass
            if was_down and time.time() >= self.down_until:
                was_down = False
                self.say("up again: new links let through")

    def start(self):
        threading.Thread(target=self.accept, daemon=True).start()
        threading.Thread(target=self.watch, daemon=True).start()

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))


def rig_dir():
    return os.environ.get("AP_RIG") or os.path.join(os.path.dirname(REPO), "ap-rig")


def listening(port):
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=0.5):
            return True
    except OSError:
        return False


def newest_seed(rig, seed):
    zips = sorted(glob.glob(os.path.join(rig, "out", seed, "AP_*.zip")), key=os.path.getmtime)
    return zips[-1] if zips else None


def stop_old(pidfile, port):
    try:
        pid = int(open(pidfile).read().strip())
    except (OSError, ValueError):
        return
    if os.name == "nt":
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(pid)], capture_output=True)
    else:
        try:
            os.kill(pid, 9)
        except OSError:
            pass
    for _ in range(50):
        if not listening(port):
            break
        time.sleep(0.1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--seed")
    ap.add_argument("--port", type=int, default=38281)
    ap.add_argument("--seconds", type=float, default=300)
    ap.add_argument("--run", action="store_true", help="(inside: the detached wrapper)")
    ap.add_argument("--extra", default="", help="more MultiServer.py arguments")
    ap.add_argument("--proxy", action="store_true", help="the server behind a relay that can cut the game's link")
    ap.add_argument("--cut", choices=["close", "silent"], help="(a running --proxy relay's) cut every link now")
    ap.add_argument("--down", type=float, default=0, help="with --cut: new links refused for this long")
    a = ap.parse_args()
    rig = rig_dir()
    cut_path = os.path.join(rig, f"proxy_{a.port}.cut")
    if a.cut:
        open(cut_path + ".tmp", "w").write(f"{a.cut} {a.down}")
        os.replace(cut_path + ".tmp", cut_path)
        for _ in range(100):
            if not os.path.exists(cut_path):
                break
            time.sleep(0.05)
        done = not os.path.exists(cut_path)
        with open(a.log, "a", encoding="utf-8") as f:
            f.write(f"[cut] {time.strftime('%H:%M:%S')} {a.cut} {a.down:g} s: {'done' if done else 'NO RELAY'}\n")
        return 0 if done else 1
    if not a.seed:
        ap.error("--seed is needed")
    data = newest_seed(rig, a.seed)
    if not data:
        print(f"no seed {a.seed} under {rig}/out (ap-rig/gen.sh {a.seed})", file=sys.stderr)
        return 1
    py = os.path.join(rig, "venv", "Scripts" if os.name == "nt" else "bin", "python" + (".exe" if os.name == "nt" else ""))
    server_port = a.port + PROXY_OFFSET if a.proxy else a.port
    cmd = [py, "-u", os.path.join(rig, "run_server.py"), data, "--port", str(server_port)] + (["--"] + a.extra.split() if a.extra else [])
    pidfile = os.path.join(rig, f"server_{a.port}.pid")
    if a.run:
        with open(a.log, "ab") as log:
            p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
            open(pidfile, "w").write(str(p.pid))
            if a.proxy:  # (the relay listens once the server does: the starting call waits for the port)
                for _ in range(1200):
                    if listening(server_port) or p.poll() is not None:
                        break
                    time.sleep(0.1)
                try:
                    os.remove(cut_path)
                except OSError:
                    pass
                Relay(a.port, server_port, os.path.splitext(a.log)[0] + "_proxy.log", cut_path).start()
            try:
                p.wait(timeout=a.seconds)
            except subprocess.TimeoutExpired:
                pass
            if os.name == "nt":
                subprocess.run(["taskkill", "/F", "/T", "/PID", str(p.pid)], capture_output=True)
            else:
                p.kill()
        return 0
    if a.proxy and listening(server_port):
        stop_old(pidfile, server_port)
    if listening(a.port):
        stop_old(pidfile, a.port)
        if listening(a.port):
            print(f"port {a.port} is taken by something that isn't the rig's server", file=sys.stderr)
            return 1
    open(a.log, "wb").close()
    args = [sys.executable, os.path.abspath(__file__), a.log, "--seed", a.seed, "--port", str(a.port), "--seconds",
            str(a.seconds), "--run"] + (["--extra", a.extra] if a.extra else []) + (["--proxy"] if a.proxy else [])
    flags = {}
    if os.name == "nt":
        flags["creationflags"] = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
    else:
        flags["start_new_session"] = True
    subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **flags)
    for _ in range(900):  # (90 s: the server loads every world first, slow beside builds and other games)
        if listening(a.port):
            return 0
        time.sleep(0.1)
    print(f"the server didn't start on port {a.port}: see {a.log}", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
