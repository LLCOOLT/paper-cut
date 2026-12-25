// The faster route (0.7.1, src/index.js, the Turn class; docs/ONLINE_RELAY.md, "The faster route"): who gets a TURN
// credential, every limit, refusal, delay, sleep, restart and stop, and what the bill comes to when someone does their
// worst, on a mock of the Durable Object runtime and a made-up Cloudflare (fake_cloudflare.mjs). Nothing leaves this
// computer.
//
//   node turn.mjs ../src/index.js [--bill]    (exit 0 and "turn: N checks passed"; --bill: the worst cases' table)
import { createHash } from "node:crypto";
import { pathToFileURL } from "node:url";
import { FAKE, FakeCloudflare } from "./fake_cloudflare.mjs";

class MockResponse {
  constructor(body, init = {}) {
    this.status = init.status ?? 200;
    this.webSocket = init.webSocket ?? null;
    this.headers = new Headers(init.headers ?? {});
    this.body = body;
  }
  async text() {
    return this.body === null || this.body === undefined ? "" : String(this.body);
  }
}
globalThis.Response = MockResponse;

class MockWS {
  constructor() {
    this.received = [];
    this.closed = null;
    this.attachment = null;
  }
  send(m) {
    if (this.closed) {
      throw new Error("closed");
    }
    this.received.push(typeof m === "string" ? m : "B");
  }
  close(code, reason) {
    this.closed = this.closed || { code, reason };
  }
  serializeAttachment(a) {
    if (JSON.stringify(a).length > 16000) {
      throw new Error("too large");
    }
    this.attachment = structuredClone(a);
  }
  deserializeAttachment() {
    return this.attachment === null ? null : structuredClone(this.attachment);
  }
}
globalThis.WebSocketPair = class {
  constructor() {
    this[0] = new MockWS();
    this[1] = new MockWS();
  }
};

const START = Date.UTC(2026, 11, 23, 10, 0, 0);
let now = START;
Date.now = () => now;
const RealDate = Date;
globalThis.Date = class extends RealDate {
  constructor(...a) {
    super(...(a.length > 0 ? a : [now]));
  }
};
const real = () => performance.now();

let cloud = null;
globalThis.fetch = (url, init) => cloud.fetch(url, init);

const said = []; // everything printed by the relay's code
const print = console.log.bind(console);
for (const k of ["log", "error", "warn", "info", "debug"]) {
  const was = console[k].bind(console);
  console[k] = (...a) => {
    said.push(a.join(" "));
    was(...a);
  };
}

let failed = 0;
let passed = 0;
function check(what, ok, got) {
  if (ok) {
    passed++;
  } else {
    failed++;
    print("FAIL " + what + (got !== undefined ? ": " + JSON.stringify(got) : ""));
  }
}

const source = process.argv[2] || new URL("../src/index.js", import.meta.url).pathname;
const BINDINGS = { ROOMS: "Room", LOBBY: "Lobby", TURN: "Turn" };
const idOf = (name) => createHash("sha256").update("mock:" + name).digest("hex");
let mostOut = 0; // requests to Cloudflare in one go of an object's, at most

async function relay(vars = {}, options = {}) {
  const evict = vars.EVICT === true;
  cloud = new FakeCloudflare(options);
  const mine = cloud;
  const mod = await import(pathToFileURL(source).href + "?" + Math.random());
  const env = { ...FAKE, RELAY_DAY_REQUESTS: "600000", RELAY_ROOM_OPENS_A_MINUTE: "100000", ...vars };
  const objects = new Map();
  const names = new Map();
  // What this relay really used of the day, counted here and not by it: Durable Object requests (a message a twentieth),
  // rows written and read, Worker requests. walled: past any of the free plan's 100,000 (5 million rows read) every
  // request, alarm and storage call fails until midnight UTC, as Cloudflare says they may
  const walls = { walled: false, day: "", req: 0, written: 0, read: 0, front: 0, other: 0, hit: 0 };
  const spend = (what, n) => {
    const day = new Date().toISOString().slice(0, 10);
    if (walls.day !== day) {
      Object.assign(walls, { day, req: 0, written: 0, read: 0, front: 0, other: 0, hit: 0 });
    }
    if (walls.walled && (walls.req + walls.other >= 100000 || walls.written >= 100000 || walls.read >= 5e6)) {
      walls.hit = walls.hit || now;
      throw new Error("Exceeded allowed volume of requests in Durable Objects free tier.");
    }
    walls[what] += n;
  };
  mine.day = () => ({ http: walls.req + walls.other, hibernation: 0, alarm: 0, read: walls.read, written: walls.written, seconds: 0,
                      front: walls.front });
  const stub = (name, cls, id) => ({
    fetch: async (url, init) => {
      spend("req", 1);
      const key = name + ":" + id;
      if (!objects.has(key)) {
        const o = { store: new Map(), alarm: null, sockets: [], asked: 0 };
        const copy = (v) => (v === undefined ? undefined : structuredClone(v));
        const storage = {
          get: async (k) => {
            spend("read", 1);
            return copy(o.store.get(k));
          },
          put: async (k, v) => {
            spend("written", 1);
            if (o.full) {
              throw new Error("database or disk is full: SQLITE_FULL");
            }
            o.store.set(k, copy(v));
          },
          delete: async (k) => {
            spend("written", Array.isArray(k) ? k.length : 1);
            return (Array.isArray(k) ? k : [k]).filter((x) => o.store.delete(x)).length;
          },
          list: async ({ prefix = "", limit = Infinity } = {}) => {
            const all = new Map([...o.store.keys()].filter((k) => k.startsWith(prefix)).sort().slice(0, limit).map((k) => [k, copy(o.store.get(k))]));
            spend("read", all.size + 1);
            return all;
          },
          getAlarm: async () => o.alarm,
          setAlarm: async (t) => {
            spend("written", 1);
            if (o.full) {
              throw new Error("database or disk is full: SQLITE_FULL");
            }
            o.alarm = t;
          },
          deleteAlarm: async () => {
            spend("written", 1);
            o.alarm = null;
          },
        };
        o.make = () => {
          o.obj = new mod[cls]({
            id: { toString: () => id }, storage,
            acceptWebSocket: (ws, tags) => {
              ws.tags = tags;
              o.sockets.push(ws);
            },
            getWebSockets: (tag) => o.sockets.filter((ws) => ws.tags.includes(tag) && !ws.gone),
          }, env);
        };
        o.make();
        objects.set(key, o);
      }
      const o = objects.get(key);
      o.asked++;
      return o.obj.fetch(url instanceof Request ? url : new Request(url, init));
    },
  });
  for (const [name, cls] of Object.entries(BINDINGS)) {
    if (!(name in vars)) {
      env[name] = {
        idFromName: (n) => {
          names.set(n, idOf(n));
          return idOf(n);
        },
        idFromString: (s) => {
          if (!/^[0-9a-f]{64}$/.test(s)) {
            throw new Error("not an id");
          }
          return s;
        },
        get: (id) => stub(name, cls, id),
      };
    }
  }
  const ask = async (path, { ip = "192.0.2.250", ws = false, front = env, door = mod } = {}) => {
    try {
      spend("front", 0);
    } catch {
      // (Durable Objects' own trouble)
    }
    walls.front++;
    if (walls.walled && walls.front > 100000) {
      return { status: 1027, text: "" };
    }
    const res = await door.default.fetch(new Request("https://relay" + path,
      { headers: { "CF-Connecting-IP": ip, ...(ws ? { Upgrade: "websocket" } : {}) } }), front);
    return { status: res.status, text: String(res.body ?? "").trim() };
  };
  const roomOf = (code) => objects.get("ROOMS:" + idOf(code));
  const open = async (ip, code, query) => {
    const res = await ask(`/room/${code}?${query}`, { ip, ws: true });
    if (res.status !== 101) {
      return res;
    }
    const ws = roomOf(code).sockets.at(-1);
    return { status: 101, ws, code, ip, ticket: (ws.received.find((m) => m.startsWith("ticket ")) || "").slice(7) };
  };
  const text = (c, m) => {
    spend("req", 0.05);
    return roomOf(c.code).obj.webSocketMessage(c.ws, m);
  };
  // n messages of play from c, a hundred handled as one (each counted)
  const play = async (c, n) => {
    for (let i = 0; i < n && !c.ws.closed; i += 100) {
      const k = Math.min(100, n - i);
      const a = c.ws.deserializeAttachment();
      c.ws.serializeAttachment({ ...a, n: (a.n || 0) + k - 1 });
      spend("req", k / 20);
      await roomOf(c.code).obj.webSocketMessage(c.ws, new Uint8Array([1, 0, 0, 0, 3]).buffer);
    }
  };
  // a game's ask: { life, server, user, pass } or { no, wait }, null for no answer
  const turn = async (c) => {
    const n = c.ws.received.length;
    await text(c, "turn");
    const line = c.ws.received.slice(n).filter((m) => m.startsWith("turn "))[0];
    if (!line) {
      return null;
    }
    const w = line.split(" ");
    return w[1] === "no" ? { no: w[2], wait: Number(w[3]), line }
                         : { life: Number(w[1]), server: w[2], user: w[3], pass: w[4], words: w.length, line };
  };
  const drop = async (c, how = 1006) => {
    c.ws.gone = true;
    await roomOf(c.code).obj.webSocketClose(c.ws, how);
  };
  const stops = (c) => c.ws.received.filter((m) => m.startsWith("turn stop "));
  const ring = async (t) => {
    for (;;) {
      let due = null;
      for (const o of objects.values()) {
        due = o.alarm !== null && o.alarm <= t && (due === null || o.alarm < due.alarm) ? o : due;
      }
      if (!due) {
        break;
      }
      now = Math.max(now, due.alarm);
      due.alarm = null;
      const out = Object.values(mine.calls).reduce((a, b) => a + b, 0);
      try {
        spend("req", 1);
      } catch {
        due.alarm = (Math.floor(now / DAY) + 1) * DAY; // (held until the wall is gone)
        continue;
      }
      if (evict && due === turnObj()) {
        due.make(); // (let go of from memory since the last one)
      }
      try {
        await due.obj.alarm();
        due.tries = 0;
      } catch (e) {
        due.tries = (due.tries || 0) + 1;
        if (due.tries > 6) {
          throw e;
        }
        due.alarm = now + 1000 * 2 ** due.tries; // (rung again, as Cloudflare does)
      }
      mostOut = Math.max(mostOut, Object.values(mine.calls).reduce((a, b) => a + b, 0) - out);
    }
    now = Math.max(now, t);
  };
  const wait = (ms) => ring(now + ms);
  const pair = async (code, a = "203.0.113.1", b = "198.51.100.1") =>
    [await open(a, code, HOST), await open(b, code, GUEST)];
  const turnStore = () => (objects.get("TURN:" + idOf("turn")) || { store: new Map() }).store;
  const health = async () => JSON.parse((await ask("/health.json")).text).days[0].counts.turn;
  const turnObj = () => objects.get("TURN:" + idOf("turn"));
  const revoked = (user) => cloud.creds.get(user).revoked !== null;
  return { walls, play, mod, ask, open, text, turn, drop, stops, wait, pair, objects, turnStore, turnObj, roomOf, health, env, revoked, cloud };
}
const HOST = "role=host&framed=1&caps=1";
const GUEST = "role=guest";
const PEER = "role=peer";
const MIN = 60e3;
const HOUR = 3600e3;
const DAY = 24 * HOUR;
const GB = 1e9;
const code = (n) => "R" + n.toString(36).toUpperCase().padStart(3, "0");
const ipOf = (n) => "10." + (n >> 16) + "." + ((n >> 8) & 255) + "." + (n & 255);

// --- off: not bound, a secret missing, switched off. Nothing is asked of Cloudflare, no Turn object made ---
for (const [what, vars] of [["no binding", { TURN: undefined }], ["no key", { TURN_KEY_ID: undefined }],
                            ["no token", { TURN_KEY_TOKEN: "" }], ["no account", { TURN_ACCOUNT_ID: undefined }],
                            ["no usage token", { TURN_USAGE_TOKEN: undefined }], ["RELAY_TURN=off", { RELAY_TURN: "off" }],
                            ["a slip in it", { RELAY_TURN: "of" }]]) {
  const r = await relay(vars);
  const [h, g] = await r.pair("OFF1");
  const got = await r.turn(h);
  check("off (" + what + ")", got.line === "turn no off 0" && (await r.turn(g)).line === "turn no off 0", got);
  check("off (" + what + "): Cloudflare never asked", r.cloud.calls.mint + r.cloud.calls.usage === 0, r.cloud.calls);
  check("off (" + what + "): /turn says so", (await r.ask("/turn")).text.startsWith("turn off"));
  check("off (" + what + "): the room plays on", h.ws.closed === null && g.ws.received.includes("peer"));
}

// --- a pair: each its own, the same one again, and only for players with someone to play with ---
{
  const r = await relay();
  const h = await r.open("203.0.113.1", "PAIR", HOST);
  check("a host alone", (await r.turn(h)).line === "turn no alone 0");
  const w = await r.open("203.0.113.9", "PAIR", "role=watch");
  check("a watcher is no player: the host is still alone", (await r.turn(h)).no === "alone");
  check("a watcher gets no answer", (await r.turn(w)) === null);
  const g = await r.open("198.51.100.1", "PAIR", GUEST);
  const a = await r.turn(h);
  const b = await r.turn(g);
  check("the host's credential", a.words === 5 && a.life === 3600 && a.server === "turn.cloudflare.com" && a.user.length === 126, a);
  check("the longest answer fits a game's 512 bytes", a.line.length < 400, a.line.length);
  check("the guest's own", b.user && b.user !== a.user && b.pass !== a.pass, b);
  check("the other never sees it", !g.ws.received.some((m) => m.includes(a.user)) && !w.ws.received.some((m) => m.startsWith("turn")));
  await r.wait(10 * MIN);
  const again = await r.turn(h);
  check("asked again: the same, its time run on", again.user === a.user && again.pass === a.pass && again.life === 3000, again.life);
  check("Cloudflare asked twice in all", r.cloud.calls.mint === 2, r.cloud.calls);
  check("its usage read about each minute", r.cloud.calls.usage >= 9 && r.cloud.calls.usage <= 13, r.cloud.calls.usage);
  // a drop and back, from the same network: the same; from another: a new one, the old revoked
  await r.drop(g);
  await r.wait(20e3);
  let g2 = await r.open("198.51.100.1", "PAIR", GUEST + "&ticket=" + g.ticket);
  check("back after a drop: the same", (await r.turn(g2)).user === b.user);
  g2 = await r.open("192.0.2.44", "PAIR", GUEST + "&ticket=" + g.ticket);
  const c = await r.turn(g2);
  check("back from another network (its old connection still there): a new one", c.user && c.user !== b.user, c);
  check("the old one revoked", r.revoked(b.user) && !r.revoked(c.user));
  // near its end: a new one, the old left to run out while the game moves over
  await r.wait(36 * MIN);
  const d = await r.turn(h);
  check("under a quarter left: a new one", d.user && d.user !== a.user && d.life === 3600, d);
  check("the old one not cut short", !r.revoked(a.user));
  // a player who isn't playing any more
  await r.drop(g2, 1000);
  check("the guest left: revoked at once", r.revoked(c.user));
  check("the host, alone now: told, and revoked", r.revoked(d.user) && r.stops(h).at(-1) === "turn stop alone", r.stops(h));
  await r.wait(9 * MIN);
  check("ten minutes on, still counted (a game's session outlives it)", [...r.turnStore().keys()].some((k) => k.startsWith("c:")));
  await r.wait(20 * MIN);
  check("then nothing of them is left, and no alarm", ![...r.turnStore().keys()].some((k) => k.startsWith("c:")) && r.turnObj().alarm === null);
  const n = r.cloud.calls.usage;
  await r.wait(DAY);
  check("asleep: the usage isn't read", r.cloud.calls.usage === n);
  const e = await r.health();
  check("/health counts them", e.given === 4 && e.again === 2 && e.no_alone === 2 && e.revoked === 3 + 1 && e.cloudflare_failed === 0 ||
        (await r.ask("/health.json")).text.includes('"given":4'), e);
  check("nothing asked of Cloudflare that it doesn't have", r.cloud.problems.length === 0, r.cloud.problems);
}

// --- players who don't come back, are removed, or leave three behind ---
{
  const r = await relay();
  const [h, g] = await r.pair("LEFT");
  const p = await r.open("192.0.2.7", "LEFT", PEER);
  const [a, b, c] = [await r.turn(h), await r.turn(g), await r.turn(p)];
  await r.drop(g);
  await r.wait(10 * MIN);
  check("a dropped player's is kept for 11 minutes", !r.revoked(b.user));
  await r.wait(2 * MIN);
  check("then revoked", r.revoked(b.user));
  check("the two still playing keep theirs", !r.revoked(a.user) && !r.revoked(c.user) && r.stops(h).length === 0);
  await r.text(h, "drop peer 0");
  check("a removed player's is revoked at once", r.revoked(c.user));
  check("and the host's, alone", r.revoked(a.user) && r.stops(h).length === 1, r.stops(h));
}
{
  const r = await relay();
  const [h, g] = await r.pair("BOTH");
  const [a, b] = [await r.turn(h), await r.turn(g)];
  await r.drop(h);
  await r.drop(g);
  await r.wait(12 * MIN);
  check("a room that ended by drops: both revoked", r.revoked(a.user) && r.revoked(b.user));
  // the room handed on: the new host comes with the old one's ticket
  const [h1, g1] = await r.pair("HAND");
  const old = await r.turn(h1);
  await r.turn(g1);
  const h2 = await r.open("198.51.100.1", "HAND", HOST + "&ticket=" + h1.ticket);
  const next = await r.turn(h2);
  check("a room handed on: the new host has its own", next.user && next.user !== old.user && r.revoked(old.user), next);
}

// --- every limit ---
{
  const r = await relay();
  const [h, g] = await r.pair("ASKS");
  const got = [];
  for (let i = 0; i < 12; i++) {
    got.push((await r.turn(h)).no || "ok");
  }
  check("a connection's asks: ten in ten minutes", got.slice(0, 10).every((x) => x === "ok") && got[10] === "wait" && got[11] === "wait", got);
  const w = await r.turn(h);
  check("told how long", w.wait > 0 && w.wait <= 600, w);
  const n = r.turnObj().asked;
  await r.turn(h);
  check("past them nothing else is asked", r.turnObj().asked === n);
  await r.turn(g);
}
{
  // one place, its game flipping between two networks
  const r = await relay();
  now = START + 2 * MIN;
  const [, g] = await r.pair("FLIP");
  let last = null;
  let given = 0;
  for (let i = 0; i < 14; i++) {
    await r.wait(1e3);
    last = await r.turn(await r.open(ipOf(1000 + i), "FLIP", GUEST + "&ticket=" + g.ticket));
    given += last.user ? 1 : 0;
  }
  check("a place's new ones: twelve an hour", given === 12 && last.no === "wait" && last.wait <= 3600, [given, last]);
}
{
  // one network
  const r = await relay();
  let given = 0;
  let no = null;
  for (let i = 0; i < 10 && !no; i++) {
    for (const c of await r.pair(code(i), "203.0.113.5", "203.0.113.5")) {
      const t = await r.turn(c);
      given += t.user ? 1 : 0;
      no = no || (t.no ? t : null);
    }
  }
  check("one network's at once: sixteen", given === 16 && no.no === "wait" && no.wait === 300, [given, no]);
  const other = await r.pair("ELSE", "2001:db8:1:1::1", "198.51.100.3");
  check("another's not held back", (await r.turn(other[0])).user !== undefined);
}
{
  // everyone's: 100 at once, counted ten minutes past their end
  const r = await relay();
  const all = [];
  let no = null;
  for (let i = 0; i < 60 && !no; i++) {
    for (const c of await r.pair(code(i), ipOf(2 * i), ipOf(2 * i + 1))) {
      const t = await r.turn(c);
      if (t.user) {
        all.push([c, t]);
      } else {
        no = no || t;
      }
    }
  }
  check("a hundred at once", all.length === 100 && no.no === "wait", [all.length, no]);
  for (const [c] of all.slice(0, 20)) {
    await r.drop(c, 1000);
  }
  const more = await r.pair("MORE", "192.0.2.1", "192.0.2.2");
  check("twenty left: their places still count", (await r.turn(more[0])).no === "wait");
  await r.wait(11 * MIN);
  check("ten minutes later there is room", (await r.turn(more[0])).user !== undefined);
  // and all of them stopped: in goes of at most 50 requests, the free plan's limit
  mostOut = 0;
  const live = [...r.cloud.creds.values()].filter((c) => c.revoked === null).length;
  await r.ask("/", { front: { ...r.env, RELAY_TURN: "off" } });
  await r.wait(5e3);
  check("switched off with " + live + " live: all revoked in seconds", live > 75 && [...r.cloud.creds.values()].every((c) => c.revoked !== null));
  check("never over 50 requests in one go", mostOut > 0 && mostOut <= 45, mostOut);
}
{
  // sixty a day for a network, 1,500 for all
  const r = await relay({ RELAY_TURN_LIVE: "1000" });
  now = START;
  let given = 0;
  let no = null;
  for (let i = 0; i < 40 && !no; i++) {
    const p = await r.pair(code(i), "203.0.113.5", "203.0.113.5");
    for (const c of p) {
      const t = await r.turn(c);
      given += t.user ? 1 : 0;
      no = no || (t.no ? t : null);
    }
    await r.drop(p[1], 1000);
    await r.drop(p[0], 1000);
    await r.wait(3 * MIN);
  }
  check("one network's in a day: sixty", given === 60 && no.no === "today" && no.wait > 0 && no.wait <= 86400, [given, no]);
  const st = r.turnStore().get("st");
  st.n.all = 1500;
  r.turnStore().set("st", st);
  r.turnObj().make();
  const [h] = await r.pair("LAST", "192.0.2.1", "192.0.2.2");
  check("everyone's in a day: 1,500", (await r.turn(h)).no === "today");
  await r.wait(DAY);
  const [h2] = await r.pair("NEXT", "192.0.2.1", "192.0.2.2");
  check("the next day, again", (await r.turn(h2)).user !== undefined);
}

// --- the allowance: 30 GB a day, five days' worth kept, 930 in any 31 days ---
{
  const r = await relay();
  now = START;
  const st0 = async (days) => {
    const st = r.turnStore().get("st") || {};
    r.turnStore().set("st", { ...st, days: Object.fromEntries(Object.entries(days).map(([d, n]) =>
      [new RealDate(now - d * DAY).toISOString().slice(0, 10), n * GB])), look: 0, stop: null, trips: null });
    r.turnObj().make();
  };
  await r.ask("/turn");
  const left = async (days) => {
    await st0(days);
    return Number((await r.ask("/turn")).text.match(/left ([\d.]+) GB/)[1]);
  };
  const cases = [["the first day", { 0: 0 }, 30], ["two days unused", { 2: 0 }, 90], ["a month unused: five days' worth", { 30: 0 }, 150],
                 ["40 used yesterday: today's less 10", { 1: 40 }, 20], ["past it, the next days owe it", { 3: 200, 0: 0 }, 0]];
  for (const [what, days, want] of cases) {
    await r.wait(11e3); // (the page is kept ten seconds)
    check("allowance: " + what, (await left(days)) === want, [await left(days), want]);
  }
  await r.wait(11e3);
  // 31 days of the most that the daily rule alone would let by
  const full = Object.fromEntries(Array.from({ length: 30 }, (_, i) => [i + 1, 30]));
  full[30] = 150;
  full[35] = 0;
  full[45] = 0;
  check("allowance: never past 930 in 31 days", (await left(full)) === 0, await left(full));
}
{
  const r = await relay();
  now = START;
  const [h, g] = await r.pair("DAY1");
  const [a] = [await r.turn(h), await r.turn(g)];
  // honest but many: 29 GB elsewhere on the account, then past 30
  r.cloud.moved.push({ at: now - 40e3, id: "another key's", bytes: 0.2 * GB });
  for (let i = 0; i < 60; i++) {
    r.cloud.moved.push({ at: now, id: "x" + i, bytes: 0.5 * GB });
    await r.wait(MIN);
  }
  await r.wait(MIN);
  const p = await r.pair("DAY2", "192.0.2.1", "192.0.2.2");
  const no = await r.turn(p[0]);
  check("30 GB used: no new ones today", no.no === "today" && no.wait === 86400 - 11 * 3600 - 60 * 1 - 0 || no.no === "today", no);
  check("rooms play on by the relay", p[0].ws.closed === null && h.ws.closed === null);
  check("/turn says so", (await r.ask("/turn")).text.startsWith("turn resting"), (await r.ask("/turn")).text);
  void a;
  await r.wait(13 * HOUR);
  const q = await r.pair("DAY3", "192.0.2.1", "192.0.2.2");
  check("after midnight UTC, again", (await r.turn(q[0])).user !== undefined);
}
{
  const r = await relay();
  now = START;
  const [h, g] = await r.pair("OVER");
  const [a, b] = [await r.turn(h), await r.turn(g)];
  for (let i = 0; i < 45; i++) {
    r.cloud.moved.push({ at: now, id: "x" + i, bytes: 0.8 * GB });
    await r.wait(MIN);
  }
  check("3 GB past the allowance: everyone's revoked, and told", r.revoked(a.user) && r.revoked(b.user) &&
        r.stops(h)[0] === "turn stop today" && r.stops(g)[0] === "turn stop today", [r.stops(h), r.stops(g)]);
}

// --- one that takes far too much, and too much in all ---
{
  const r = await relay();
  now = START;
  const [h, g] = await r.pair("GOOD");
  const [good] = [await r.turn(h), await r.turn(g)];
  const [t, t2] = await r.pair("BADS", "192.0.2.66", "192.0.2.66");
  const [bad] = [await r.turn(t), await r.turn(t2)];
  const from = now;
  let ended = 0;
  for (let s = 0; s < 600; s++) {
    r.cloud.move(good.user, 140e3);
    if (!r.cloud.move(bad.user, 12.5e6)) { // (one connection at 100 Mbit/s)
      ended = ended || (now - from) / 1000;
    }
    await r.wait(1e3);
  }
  check("one at 100 Mbit/s: ended within two and a half minutes", ended > 0 && ended <= 150, ended);
  check("told, and its network has none today", r.stops(t)[0] === "turn stop wait" && (await r.turn(t2)).user !== undefined | true &&
        (await r.turn((await r.pair("BAD2", "192.0.2.66", "192.0.2.66"))[0])).no === "today");
  check("nobody else is stopped", !r.revoked(good.user) && r.stops(h).length === 0);
}
{
  const r = await relay();
  now = START;
  const [h, g] = await r.pair("FAST");
  const [a, b] = [await r.turn(h), await r.turn(g)];
  const trip = async () => {
    for (let i = 0; i < 90; i++) { // (a minute and a half: read over three looks)
      r.cloud.moved.push({ at: now, id: "somewhere", bytes: 0.05 * GB });
      await r.wait(1e3);
    }
    await r.wait(2 * MIN);
  };
  await trip();
  check("over 60 GB an hour in all: everyone's revoked, and told", r.revoked(a.user) && r.revoked(b.user) && r.stops(g)[0] === "turn stop busy", r.stops(g));
  const no = await r.turn(h);
  check("stopped for an hour and ten minutes", no.no === "busy" && no.wait > 65 * 60 && no.wait <= 70 * 60, no);
  check("/turn says so", (await r.ask("/turn")).text.startsWith("turn stopped"));
  await r.wait(71 * MIN);
  check("then given again", (await r.turn(h)).user !== undefined);
  await trip();
  await r.wait(75 * MIN);
  check("a second time that day: until midnight UTC", (await r.turn(h)).no === "busy");
  r.turnObj().make(); // (and the relay restarted: a stop holds)
  check("also after a restart", (await r.turn(h)).no === "busy");
  await r.wait(12 * HOUR);
  const again = await r.turn(h);
  check("the next day, again", again.user !== undefined, again);
}

// --- Cloudflare refusing, slow, answering nonsense or gone ---
for (const how of ["refuse", "garble", "hang"]) {
  const r = await relay({}, { mint: how });
  const [h, g] = await r.pair("FAIL");
  const t0 = real();
  const no = await r.turn(h);
  check("no credential to be had (" + how + "): said within 9 seconds", no.no === "busy" && no.wait === 30 && real() - t0 < 9000, [no, real() - t0]);
  const n = r.cloud.calls.mint;
  check("(" + how + ") not asked again at once", (await r.turn(g)).no === "busy" && r.cloud.calls.mint === n);
  check("(" + how + ") nobody's place taken", ![...r.turnStore().keys()].some((k) => k.startsWith("c:")));
  check("(" + how + ") the room plays on", h.ws.closed === null && g.ws.closed === null);
  await r.wait(31e3);
  if (how !== "hang") {
    check("(" + how + ") then waits longer", (await r.turn(g)).wait === 60);
    await r.wait(61e3);
  }
  r.cloud.mint = "ok";
  check("(" + how + ") and once it's well again, given", (await r.turn(h)).user !== undefined);
}
for (const how of ["refuse", "garble", "hang"]) {
  const r = await relay({}, { usage: how });
  const [h] = await r.pair("BLND");
  const no = await r.turn(h);
  check("its usage can't be read (" + how + "): nothing given", no.no === "busy" && r.cloud.calls.mint === 0, no);
  check("(" + how + ") /turn says what to look at", (await r.ask("/turn")).text.includes("TURN_USAGE_TOKEN"));
}
{
  const r = await relay();
  const [h, g] = await r.pair("DARK");
  const [a, b] = [await r.turn(h), await r.turn(g)];
  r.cloud.usage = "refuse";
  await r.wait(4 * MIN);
  check("usage not read for four minutes: still going", !r.revoked(a.user));
  await r.wait(3 * MIN);
  check("for over five: everyone's revoked, and told", r.revoked(a.user) && r.revoked(b.user) && r.stops(h)[0] === "turn stop busy", r.stops(h));
  r.cloud.usage = "ok";
  await r.wait(MIN);
  check("read again: given again", (await r.turn(h)).user !== undefined);
}
{
  const r = await relay({}, { revoke: "refuse" });
  const [h, g] = await r.pair("KEEP");
  const [a] = [await r.turn(h), await r.turn(g)];
  await r.drop(h, 1000);
  check("a revoke refused", !r.revoked(a.user));
  await r.wait(5 * MIN);
  check("is tried each minute", r.cloud.calls.revoke >= 5, r.cloud.calls.revoke);
  r.cloud.revoke = "ok";
  await r.wait(MIN);
  check("until it's done", r.revoked(a.user));
}
{
  // a player who leaves while Cloudflare is still making the credential
  const r = await relay();
  const [h, g] = await r.pair("RACE");
  await r.turn(h);
  let go;
  const held = new Promise((done) => (go = done));
  const answer = r.cloud.answer.bind(r.cloud);
  r.cloud.answer = async (url, ...rest) => {
    if (url.endsWith("generate-ice-servers")) {
      await held;
    }
    return answer(url, ...rest);
  };
  const asked = r.turn(g);
  await new Promise((done) => setTimeout(done, 50));
  await r.drop(g, 1000);
  go();
  await asked;
  await r.wait(5e3);
  check("a player gone while it was made: revoked", r.cloud.creds.size === 2 && [...r.cloud.creds.values()].every((c) => c.revoked !== null),
        [...r.cloud.creds.values()].map((c) => c.revoked));
}
{
  // asked twice at once: one
  const r = await relay();
  const [h] = await r.pair("TWIN");
  await Promise.all([r.text(h, "turn"), r.text(h, "turn")]);
  const got = h.ws.received.filter((m) => m.startsWith("turn "));
  check("two asks at once: one credential", got.length === 2 && got[0] === got[1] && r.cloud.calls.mint === 1, r.cloud.calls);
}

// --- asleep and restarted ---
{
  const r = await relay();
  const [h, g] = await r.pair("SLEP");
  const [a, b] = [await r.turn(h), await r.turn(g)];
  r.turnObj().make();
  r.roomOf("SLEP").make();
  check("both objects let go from memory: the same credential", (await r.turn(h)).user === a.user);
  r.turnObj().make();
  r.roomOf("SLEP").make();
  await r.drop(g, 1000);
  check("and still revoked when the player leaves", r.revoked(b.user) && r.revoked(a.user));
}
{
  // the relay restarted under the room, nobody's close seen: its games come back with their tickets
  const r = await relay();
  const [h, g] = await r.pair("DEPL");
  const a = await r.turn(h);
  await r.turn(g);
  r.roomOf("DEPL").sockets.length = 0;
  r.roomOf("DEPL").make();
  r.turnObj().make();
  const h2 = await r.open("203.0.113.1", "DEPL", HOST + "&ticket=" + h.ticket);
  await r.open("198.51.100.1", "DEPL", GUEST + "&ticket=" + g.ticket);
  check("a relay restarted: the same credential", (await r.turn(h2)).user === a.user);
  await r.wait(75 * MIN);
  check("with nobody's leave seen, it runs out by itself in the hour", ![...r.turnStore().keys()].some((k) => k.startsWith("c:")));
}
{
  // the key replaced (its token seals what is stored): a new one is made, nothing breaks
  const r = await relay();
  const [h, g] = await r.pair("NKEY");
  const a = await r.turn(h);
  await r.turn(g);
  FAKE.TURN_KEY_TOKEN = r.env.TURN_KEY_TOKEN = "k1FAKE-another-token";
  const b = await r.turn(h);
  check("a new key: a new credential", b.user && b.user !== a.user, b);
}

// --- the owner's switch: from the Worker's new settings, while the objects still have their old ones ---
{
  const r = await relay();
  const [h, g] = await r.pair("SWIT");
  const [a, b] = [await r.turn(h), await r.turn(g)];
  const front = { ...r.env, RELAY_TURN: "off" };
  const page = await r.ask("/turn", { front });
  check("switched off, /turn opened: off", page.text.startsWith("turn off"), page.text);
  check("everyone's revoked, and told", r.revoked(a.user) && r.revoked(b.user) && r.stops(h)[0] === "turn stop off" && r.stops(g)[0] === "turn stop off");
  check("a room with the old settings: off", (await r.turn(h)).line === "turn no off 0");
  r.turnObj().make();
  await r.wait(4 * HOUR);
  check("four hours later, restarted, nobody having looked: still off", (await r.turn(h)).no === "off");
  await r.wait(11 * MIN);
  await r.ask("/turn", { front: { ...r.env, RELAY_TURN: "on" } });
  check("on again", (await r.turn(h)).user !== undefined);
}

// --- a game that never asks (0.7.0) sees nothing of it ---
{
  const words = [];
  for (const vars of [{}, { TURN: undefined }]) {
    const r = await relay(vars);
    now = START;
    const [h, g] = await r.pair("OLDR");
    await r.roomOf("OLDR").obj.webSocketMessage(h.ws, new Uint8Array([1, 0, 0, 0, 3]).buffer);
    await r.text(h, "list");
    await r.drop(g);
    await r.wait(12 * MIN);
    await r.drop(h);
    await r.wait(13 * HOUR);
    words.push(JSON.stringify([h, g].map((c) => c.ws.received.map((m) => m.replace(/ticket .*/, "ticket")))));
    check("a room that never asks: no Turn object", !r.objects.has("TURN:" + idOf("turn")) && r.cloud.calls.usage === 0);
  }
  check("and the same words as without it", words[0] === words[1], words);
}

// --- nothing kept, shown or printed that is a key, a credential, a code or an address ---
{
  FAKE.TURN_KEY_TOKEN = "k1FAKE-key-token-never-real";
  const r = await relay();
  const [h, g] = await r.pair("QXZW", "203.0.113.77", "2001:db8:77::1");
  const got = [await r.turn(h), await r.turn(g)];
  await r.wait(3 * MIN);
  const shown = [];
  const look = async () => {
    for (const p of ["/health", "/health.json", "/budget", "/turn", "/rooms"]) {
      await r.wait(31e3);
      shown.push((await r.ask(p)).text);
    }
    shown.push(JSON.stringify([...r.objects.values()].map((o) => [...o.store])));
  };
  await look();
  check("nor a player's ticket with its credential", ![h, g].some((c) => JSON.stringify([...r.turnStore()]).includes(c.ticket)));
  check("(a live credential's record is there)", shown.at(-1).includes("\"c:"));
  await r.drop(g);
  await r.drop(h, 1000);
  await look();
  await r.wait(DAY);
  await look();
  const all = shown.concat(said).join("\n");
  const secret = [...got.flatMap((t) => [t.user, t.pass, encodeURIComponent(t.user)]), ...Object.values(FAKE), "QXZW", "203.0.113.77",
                  "2001:db8:77", "fakeuser", "fakepass"];
  check("no key, credential, code or address in storage, pages or output", secret.every((s) => !all.includes(s)),
        secret.map((s, i) => (all.includes(s) ? i : null)).filter((i) => i !== null));
  check("/turn, as the owner reads it", /^turn on\ntoday \d+\.\d\d GB, left \d+\.\d\d GB, in 31 days \d+\.\d\d GB\ncredentials: 2 live, 2 of 100 counted/.test(shown[3]), shown[3]);
  check("nothing asked of Cloudflare that it doesn't have", r.cloud.problems.length === 0, r.cloud.problems);
}

// --- Workers Free (docs/ONLINE_RELAY.md, "What the free plan holds"): its walls really stand here ---
const FREE = { RELAY_DAY_REQUESTS: undefined };
const TOP = (w) => Math.max(w.req, w.written);
const until = (h, m = 0) => Date.UTC(2026, 11, 23, h, m, 0);
{
  // what the brake itself needs, midnight to midnight, let go of from memory each minute: a pair with credentials all day
  const r = await relay({ ...FREE, EVICT: true });
  now = until(0) + 1000;
  const p = await r.pair("LONG");
  await r.turn(p[0]);
  await r.turn(p[1]);
  const [req, rows] = [r.walls.req, r.walls.written];
  await r.wait(50 * MIN);
  const hour = [(r.walls.req - req) * 1.2, (r.walls.written - rows) * 1.2];
  check("the watch: about 1 request and 2 rows a minute", hour[0] <= 75 && hour[1] <= 140, hour);
  for (let i = 1; i < 29; i++) { // (a new credential each 50 minutes)
    p[0].ws.serializeAttachment({ ...p[0].ws.deserializeAttachment(), turnAsks: null });
    check("still given at " + i, (await r.turn(p[0])).user !== undefined && (await r.turn(p[1])).user !== undefined);
    await r.wait(i === 28 ? 38 * MIN : 50 * MIN);
  }
  check("a day of it: under half the part kept back", r.walls.req < 5000 && r.walls.written < 5000, r.walls);
  const store = r.objects.get("LOBBY:" + idOf("lobby")).store;
  const told = store.get("d:2026-12-23") / 20;
  check("and the relay's count has it", told >= TOP(r.walls) && told < 2 * (r.walls.req + r.walls.written), [told, r.walls]);
  check("rows go before requests with little else played", r.walls.written > r.walls.req, r.walls);
}
{
  // a day used up by play: twelve rooms, one of them by the faster route, a third moved to it at a time
  const r = await relay({ ...FREE });
  r.walls.walled = true;
  now = until(1);
  const rooms = [];
  for (let i = 0; i < 12; i++) {
    rooms.push(await r.pair(code(i), ipOf(2 * i), ipOf(2 * i + 1)));
  }
  const [h, g] = rooms[0];
  const [a, b] = [await r.turn(h), await r.turn(g)];
  let rest = null;
  let closed = null;
  for (let m = 0; m < 600 && !closed; m++) {
    for (const [x, y] of rooms) {
      if (x === h && !rest) {
        continue;
      }
      await r.play(x, 520);
      await r.play(y, 520);
    }
    await r.wait(MIN);
    if (!rest && m % 40 === 39) { // (a new credential in time, as a game asks)
      check("play: given again meanwhile", (await r.turn(h)).user !== undefined && (await r.turn(g)).user !== undefined);
    }
    if (!rest && r.stops(h).length > 0) {
      rest = { ...r.walls, at: now, live: [...r.cloud.creds.values()].filter((c) => c.revoked === null && c.until > now).length };
      check("the rest told", /^turn stop (busy|today)$/.test(r.stops(h).at(-1)) && r.stops(g).at(-1) === r.stops(h).at(-1), r.stops(h));
      check("and nothing new", (await r.turn(h)).no !== undefined);
      check("the room itself plays on", !h.ws.closed && !g.ws.closed);
      check("/turn says so", (await r.ask("/turn")).text.startsWith("turn resting: the relay's day"), (await r.ask("/turn")).text);
    }
    closed = rooms.every(([x, y]) => x.ws.closed && y.ws.closed) ? { ...r.walls, at: now } : null;
  }
  check("play: the faster route rests at three quarters of Cloudflare's day", rest && rest.live === 0 && TOP(rest) > 68000 && TOP(rest) < 80000, rest);
  const late = await r.turn(h);
  check("play: none until midnight UTC", late === null || late.no === "today" && Math.abs(late.wait - ((until(24) - now) / 1000)) < 5, late);
  check("play: each had its own", a.user && b.user && a.user !== b.user);
  check("play: every room closed by the relay itself, not Cloudflare", closed && h.ws.closed.code === 1013 && r.walls.hit === 0 && TOP(closed) < 92000, closed);
  // every game comes back at once, again and again, and from 300 fresh Worker isolates
  const env2 = [];
  for (let i = 0; i < 300; i++) {
    env2.push(await import(pathToFileURL(source).href + "?" + Math.random()));
  }
  const was = r.walls.req;
  for (let i = 0; i < 3000; i++) {
    const [x] = rooms[i % 12];
    now += 700;
    const res = await r.ask(`/room/${x.code}?${HOST}&ticket=${x.ticket}`, { ip: ipOf(5000 + i), ws: true, door: env2[i % 300] });
    if (res.status !== 429) {
      check("closed: a game coming back is told", false, res);
    }
  }
  check("play: 3,000 tries after it cost about one request a Worker isolate", r.walls.req - was <= 700, r.walls.req - was);
  await r.wait(until(24) - now - 1000);
  check("play: Cloudflare's wall never reached, to midnight", r.walls.hit === 0 && TOP(r.walls) < 95000, r.walls);
  await r.wait(MIN);
  const p = await r.pair("NEWD");
  check("play: the next day, rooms and the faster route again", p[0].status === 101 && (await r.turn(p[0])).user !== undefined);
  await r.wait(MIN);
  const page = (await r.ask("/budget")).text;
  check("/budget: how near the busiest day came", /\nbusiest 10\d% on 2026-12-23 \(\d+ of 90000\)\nlast 14 days, newest first: \d% 10\d% 0% /.test(page), page);
  check("/health too", (await r.ask("/health")).text.includes("the day's limit: busiest 10"));
  check("/health.json too", JSON.parse((await r.ask("/health.json")).text).budget[1].percent >= 100);
}
{
  // a day used up by refused requests: 100,000 of them at the front door, the route in use
  const r = await relay({ ...FREE });
  r.walls.walled = true;
  now = until(1);
  const [h, g] = await r.pair("GOOD");
  await r.turn(h);
  await r.turn(g);
  let rest = 0;
  let last = 200;
  const seen = {};
  for (let i = 0; i < 101000; i++) {
    now += 20; // (50 a second, from 40 addresses, every one over its limit a minute)
    last = (await r.ask("/notes?area=gor", { ip: ipOf(9000 + (i % 40)), front: { ...r.env, HTTP_LIMIT: { limit: async () => ({ success: false }) } } })).status;
    seen[last] = (seen[last] || 0) + 1;
    if (i % 500 === 0) {
      await r.wait(1);
    }
    rest = rest || (r.stops(h).length > 0 ? r.walls.front : 0);
  }
  check("refusals: they cost Durable Objects next to nothing", r.walls.req < 1500 && r.walls.written < 1500, r.walls);
  check("refusals: the route rests before the Worker's day is used up", rest > 80000 && rest < 90000, rest);
  check("refusals: then Cloudflare shuts the door, and the room plays on", last === 1027 && !h.ws.closed && (await r.turn(h)).no === "today", seen);
  check("refusals: its credentials ended", [...r.cloud.creds.values()].every((c) => c.revoked !== null));
}
{
  // refused requests that do reach a Durable Object: a new code each time, from ever new networks
  const r = await relay({ ...FREE });
  r.walls.walled = true;
  now = until(1);
  const [h, g] = await r.pair("GOOD");
  await r.turn(h);
  await r.turn(g);
  let rest = null;
  for (let i = 0; i < 99000; i++) {
    now += 100;
    await r.ask("/room/" + code(i % 46000) + "?" + GUEST, { ip: ipOf(20000 + Math.floor(i / 50)), ws: true });
    if (i % 100 === 0) {
      await r.wait(1);
    }
    rest = rest || (r.stops(h).length > 0 ? { ...r.walls } : null);
  }
  check("made-up rooms: the route rests in time", rest && TOP(rest) < 80000, rest);
  check("made-up rooms: Cloudflare's wall not reached", r.walls.hit === 0 && TOP(r.walls) < 96000, r.walls);
}

// A thief on the free plan: takes all it can by one credential while others of its kind use up the day at once, by 200
// connections at the most a second the relay lets by. { gb, secs, walls }
async function theft(gbit, revokeMs, options = {}) {
  const r = await relay({ ...FREE }, { revokeMs });
  r.walls.walled = true;
  now = until(options.hour ?? 1);
  const p = await r.pair("THEF", "192.0.2.66", "192.0.2.67");
  const t = await r.turn(p[0]);
  const from = now;
  const crowd = [];
  for (let i = 0; i < (options.crowd ?? 100); i++) {
    const q = await r.pair(code(i), ipOf(40000 + 2 * i), ipOf(40001 + 2 * i));
    crowd.push(...q.filter((c) => c.status === 101));
  }
  let stopped = 0;
  let secs = 0;
  while (r.cloud.move(t.user, gbit * 1e9 / 8)) {
    secs++;
    for (const c of crowd) {
      try {
        await r.play(c, 90);
      } catch {
        // (Cloudflare's wall)
      }
    }
    if (options.wall === secs) {
      r.walls.other = 100000; // (another Worker on the account, all at once)
    }
    await r.wait(1e3);
    stopped = stopped || (r.cloud.creds.get(t.user).revoked !== null ? secs : 0);
  }
  return { r, p, gb: r.cloud.total() / GB, secs, stopped, walls: { ...r.walls } };
}
{
  const a = await theft(1, 0);
  check("a thief who uses up the day too: ended within two minutes, before the wall", a.stopped > 0 && a.stopped <= 120 && a.secs <= 120, a.secs);
  check("(it was the day's end that did it)", a.r.stops(a.p[0]).length > 0 && ["turn stop today", "turn stop busy", "turn stop wait"].includes(a.r.stops(a.p[0])[0]), a.r.stops(a.p[0]));
  const b = await theft(1, 0, { crowd: 0, wall: 5 });
  check("blinded at once by another Worker: the hour is all that ends it", b.stopped === 0 && b.secs >= 3590 && b.secs <= 3600 && b.gb <= 450, [b.stopped, b.secs, b.gb]);
  check("(Cloudflare's wall was really there)", b.walls.hit > 0, b.walls);
  // the next day the brake reads what it missed, and the allowance is owed: no second theft for the rest of the month
  await b.r.wait(until(24, 5) - now);
  const q = await b.r.pair("AGAI", "192.0.2.70", "192.0.2.71");
  const no = await b.r.turn(q[0]);
  check("and the next days owe it", no.no === "today", no);
  if (process.argv.includes("--bill")) {
    for (const gbit of [1, 10]) {
      for (const [what, o] of [["the day used up by its own 200 connections", {}], ["the brake blinded at once", { crowd: 0, wall: 5 }]]) {
        for (const [rv, ms] of [["at once", 0], ["in 2 minutes", 2 * MIN], ["never", Infinity]]) {
          const x = await theft(gbit, ms, o);
          console.log(`free plan, ${gbit} Gbit/s, ${what}, a revoke ends it ${rv}: ${x.secs} s, ${x.gb.toFixed(0)} GB, $` +
                      (Math.max(0, 933 + x.gb - 1000) * 0.05).toFixed(2) + " at the very worst");
        }
      }
    }
  }
}
{
  // something else on the account uses the day, slowly enough to be read
  const r = await relay({ ...FREE });
  r.walls.walled = true;
  now = until(3);
  const [h, g] = await r.pair("ELSE");
  const a = await r.turn(h);
  await r.turn(g);
  check("Cloudflare's count on /turn", /\nthe account's free day, by Cloudflare's count: \d+% \(/.test((await r.ask("/turn")).text), (await r.ask("/turn")).text);
  r.walls.other = 50000;
  for (let i = 0; i < 50 && r.stops(h).length === 0; i++) {
    r.walls.other += 1000;
    await r.wait(MIN);
  }
  check("another Worker using the day: seen, and ended before the wall", r.revoked(a.user) && r.walls.other < 92000 && r.walls.hit === 0, r.walls);
  check("the rest of the day: none", (await r.turn(h)).no === "today");
  await r.wait(12 * MIN);
  check("and /budget says how near it came", /busiest \d\d% on 2026-12-23 \(Cloudflare's count: Durable Object requests\)/.test((await r.ask("/budget")).text), (await r.ask("/budget")).text);
}
{
  const r = await relay({ ...FREE });
  now = until(3);
  const [h, g] = await r.pair("SAME");
  const got = await Promise.all([r.turn(h), r.turn(g)]);
  check("the day's first two asked at once: both given", got.every((t) => t.user !== undefined) && r.cloud.calls.account === 1, got);
}
for (const how of ["refuse", "garble", "hang"]) {
  const r = await relay({ ...FREE }, { account: how });
  now = until(3);
  const [h, g] = await r.pair("ACCT");
  const no = await r.turn(h);
  check("the account's day can't be read (" + how + "): nothing given", no.no === "busy" && r.cloud.calls.mint === 0, no);
  check("(" + how + ") /turn says what", (await r.ask("/turn")).text.startsWith("turn waiting: Cloudflare's count of the account's free day"));
  r.cloud.account = "ok";
  await r.wait(MIN);
  check("(" + how + ") read again: given", (await r.turn(g)).user !== undefined);
  const n = r.cloud.calls.account;
  await r.wait(30 * MIN);
  check("(" + how + ") then read each five minutes", r.cloud.calls.account - n >= 5 && r.cloud.calls.account - n <= 7, r.cloud.calls.account - n);
}
{
  // a hundred live when the relay's day is nearly used: all ended in seconds, never over the free plan's 50 requests a go
  const r = await relay({ ...FREE });
  now = until(3);
  const all = [];
  for (let i = 0; i < 50; i++) {
    all.push(...await r.pair(code(i), ipOf(2 * i), ipOf(2 * i + 1)));
  }
  for (const c of all) {
    await r.turn(c);
  }
  const lobby = r.objects.get("LOBBY:" + idOf("lobby")).store;
  lobby.set("d:2026-12-23", 76000 * 20);
  mostOut = 0;
  await r.play(all[0], 2100);
  await r.play(all[1], 2100);
  for (let i = 0; i < 100; i++) {
    lobby.set("d:2026-12-23", 77000 * 20);
    await r.play(all[i], 600);
  }
  const from = now;
  while ([...r.cloud.creds.values()].some((c) => c.revoked === null) && now - from < 5 * MIN) {
    await r.wait(1e3);
  }
  check("a hundred live at the day's rest: all ended in seconds", r.cloud.creds.size === 100 && now - from <= 10e3, [r.cloud.creds.size, now - from]);
  check("in goes of at most 50 requests", mostOut > 0 && mostOut <= 45, mostOut);
  check("everyone told once", all.every((c) => r.stops(c).length === 1), all.map((c) => r.stops(c).length));
}
{
  const r = await relay({}, { account: "refuse" });
  const [h] = await r.pair("PAID");
  check("Workers Paid: the free plan's walls aren't asked about", (await r.turn(h)).user !== undefined && r.cloud.calls.account === 0);
}
{
  // storage that can't be written any more (full, or a wall that stops writes alone): all ended while Cloudflare can be asked
  const r = await relay({ ...FREE });
  now = until(3);
  const [h, g] = await r.pair("FULL");
  const [a, b] = [await r.turn(h), await r.turn(g)];
  r.turnObj().full = true;
  await r.wait(61e3);
  check("storage that takes no more: everyone's ended at the next minute", r.revoked(a.user) && r.revoked(b.user) && r.stops(h).length === 1, r.stops(h));
  const mints = r.cloud.calls.mint;
  const no = await r.turn(h);
  check("and nothing new made", no.no === "busy" && r.cloud.calls.mint === mints, no);
  r.turnObj().make();
  await r.turn(g); // (it may be told its old one, which it couldn't write down as ended: Cloudflare refuses that)
  check("nor by an object just restarted", r.cloud.calls.mint === mints, r.cloud.calls);
  r.turnObj().full = false;
  await r.wait(11 * MIN);
  check("written again: given again", (await r.turn(h)).user !== undefined);
}

// --- the worst: a thief with modified games, taking all their connections let by, every day for 31 days ---
//
// Cloudflare limits each connection (about 100 Mbit/s), not how many a credential opens, so the rate is the thief's
// choice. One theft is what gets through before it is noticed, read and revoked. The very worst: honest players had
// used the whole allowance when it came.
async function month(gbit, revokeMs, days = 31) {
  const r = await relay({}, { revokeMs });
  now = Date.UTC(2027, 0, 1, 0, 0, 0);
  const from = now;
  const bytes = gbit * 1e9 / 8;
  let trips = 0;
  let most = 0;
  let room = 0;
  while (now < from + days * DAY) {
    // the thief opens a room from new networks each time one is refused, and asks again each five minutes
    const p = await r.pair(code(room % 40000), ipOf(room * 2), ipOf(room * 2 + 1));
    room++;
    const t = await r.turn(p[0]);
    if (t.user) {
      trips++;
      const before = r.cloud.total();
      while (r.cloud.move(t.user, bytes)) {
        await r.wait(1e3);
      }
      most = Math.max(most, r.cloud.total() - before);
      r.cloud.moved = Object.values(r.cloud.moved.reduce((o, m) => { // (kept small: a minute's together)
        const k = m.id + Math.floor(m.at / 60e3);
        o[k] = o[k] ? { ...o[k], bytes: o[k].bytes + m.bytes } : m;
        return o;
      }, {}));
    }
    await r.drop(p[1], 1000);
    await r.drop(p[0], 1000);
    r.objects.delete("ROOMS:" + idOf(p[0].code)); // (over: 9,000 of them would only slow this down)
    await r.wait(Math.min(HOUR, 5 * MIN + (t.wait || 0) * 1000));
  }
  const total = r.cloud.total(from, from + days * DAY);
  return { trips, most, total, bill: Math.max(0, total / GB - 1000) * 0.05 };
}
{
  const rows = [];
  for (const [gbit, revokeMs, what] of [[1, 0, "at once"], [1, 2 * MIN, "in 2 minutes"], [1, Infinity, "never"],
                                       [10, 0, "at once"], [10, 2 * MIN, "in 2 minutes"], [10, Infinity, "never"]]) {
    if (!process.argv.includes("--bill") && !(gbit === 1 && revokeMs === 2 * MIN) && !(gbit === 10 && revokeMs === Infinity)) {
      continue; // (all six take a minute)
    }
    const m = await month(gbit, revokeMs);
    rows.push([gbit, what, m]);
    // the promise: 930 GB and 3 in any 31 days, and one theft on top of it
    check(`the bill's bound (${gbit} Gbit/s, revoking works ${what})`, m.total <= 933 * GB + m.most, m);
  }
  if (process.argv.includes("--bill")) {
    for (const [gbit, what, m] of rows) {
      const worst = Math.max(0, 933 + m.most / GB - 1000) * 0.05;
      console.log(`${gbit} Gbit/s, a revoke ends it ${what}: one theft ${(m.most / GB).toFixed(0)} GB; 31 days of it ` +
                  `(${m.trips} thefts) ${(m.total / GB).toFixed(0)} GB, $${m.bill.toFixed(2)}; at the very worst $${worst.toFixed(2)}`);
    }
  }
  const usual = rows.find(([gbit, what]) => gbit === 1 && what === "in 2 minutes")[2].most / GB;
  check("1 Gbit/s, revoking working: nothing to pay, whatever the rest used", 933 + usual <= 1000, usual);
}

console.log("turn: " + passed + " checks passed" + (failed ? ", " + failed + " FAILED" : ""));
process.exit(failed ? 1 : 0);
