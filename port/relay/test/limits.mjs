// The relay's fair shares and hard limits (0.7.1, src/index.js: SHARES, GUESSES_AN_HOUR, PACE, BOARD_VERSIONS; docs/
// ONLINE_RELAY.md, "Guards"), through the worker's front door on a mock of the Durable Object runtime, every class with
// its storage and alarms: one network can't use up the day or open rooms without end, players already in a room play on
// and come back whatever their network used, the day's end is told and then holds, wrong room codes are counted, boards
// are the real releases' alone, and what is kept about who sent something goes when it isn't needed any more.
//
//   node limits.mjs ../src/index.js     (exit 0 and "limits: N checks passed")
import { readdirSync } from "node:fs";
import { pathToFileURL } from "node:url";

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

let now = Date.UTC(2026, 11, 23, 10, 0, 0);
Date.now = () => now;
const RealDate = Date;
globalThis.Date = class extends RealDate {
  constructor(...a) {
    super(...(a.length > 0 ? a : [now]));
  }
};

let failed = 0;
let passed = 0;
function check(what, ok, got) {
  if (ok) {
    passed++;
  } else {
    failed++;
    console.log("FAIL " + what + (got !== undefined ? ": " + JSON.stringify(got) : ""));
  }
}

const source = process.argv[2] || new URL("../src/index.js", import.meta.url).pathname;
const BINDINGS = { ROOMS: "Room", LOBBY: "Lobby", NOTES: "Notes", ECHOES: "Echoes", BOARDS: "Board", BINGO: "Bingo",
                   DAILY: "Daily", RAID: "Raid", GOALS: "Goal", MAIL: "Mail", HUBS: "Hub" };

// a relay of its own (its Worker's memory too): every binding, each object's requests counted
async function relay(vars = {}) {
  const mod = await import(pathToFileURL(source).href + "?" + Math.random());
  const env = { ...vars };
  const objects = new Map(); // "ROOMS:K7P2" -> { obj, store, alarm, sockets }
  const asked = {};
  for (const [name, cls] of Object.entries(BINDINGS)) {
    env[name] = {
      idFromName: (n) => n,
      get: (id) => ({
        fetch: async (url, init) => {
          asked[name] = (asked[name] || 0) + 1;
          const key = name + ":" + id;
          if (!objects.has(key)) {
            const o = { store: new Map(), alarm: null, sockets: [] };
            const copy = (v) => (v === undefined ? undefined : structuredClone(v));
            const storage = {
              get: async (k) => Array.isArray(k) ? new Map(k.filter((x) => o.store.has(x)).map((x) => [x, copy(o.store.get(x))]))
                                                 : copy(o.store.get(k)),
              put: async (k, v) => void o.store.set(k, copy(v)),
              delete: async (k) => {
                if (Array.isArray(k) && k.length > 128) {
                  throw new Error("over 128 keys");
                }
                return (Array.isArray(k) ? k : [k]).filter((x) => o.store.delete(x)).length;
              },
              list: async ({ prefix = "", limit = Infinity } = {}) =>
                new Map([...o.store.keys()].filter((k) => k.startsWith(prefix)).sort().slice(0, limit)
                  .map((k) => [k, copy(o.store.get(k))])),
              getAlarm: async () => o.alarm,
              setAlarm: async (t) => void (o.alarm = t),
              deleteAll: async () => {
                o.store.clear();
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
          return objects.get(key).obj.fetch(url instanceof Request ? url : new Request(url, init));
        },
      }),
    };
  }
  const ask = async (ip, path, init = {}) => {
    const headers = { "CF-Connecting-IP": ip, ...(init.ws ? { Upgrade: "websocket" } : {}) };
    const res = await mod.default.fetch(new Request("https://relay" + path, { method: init.method, body: init.body, headers, ...(init.duplex ? { duplex: init.duplex } : {}) }), env);
    return { status: res.status, text: String(res.body ?? "").trim(), why: res.headers.get("X-Papercut-Refused") };
  };
  // a room's connection: { ws, ticket } or the refusal
  const open = async (ip, code, query) => {
    const res = await ask(ip, `/room/${code}?${query}`, { ws: true });
    if (res.status !== 101) {
      return res;
    }
    const ws = objects.get("ROOMS:" + code).sockets.at(-1);
    return { status: 101, ws, ticket: (ws.received.find((m) => m.startsWith("ticket ")) || "").slice(7) };
  };
  const send = async (code, c, n, gapMs) => {
    const room = objects.get("ROOMS:" + code).obj;
    for (let i = 0; i < n && !c.ws.closed; i++) {
      now += gapMs;
      await room.webSocketMessage(c.ws, new Uint8Array([1, 0, 0, 0, 3]).buffer);
    }
  };
  // n messages at once, counted as if they came one by one (for a pace no guard minds)
  const jump = async (code, c, n) => {
    for (let i = 0; i < n && !c.ws.closed; i += 100) {
      const a = c.ws.deserializeAttachment();
      c.ws.serializeAttachment({ ...a, n: (a.n || 0) + Math.min(100, n - i) - 1 });
      await objects.get("ROOMS:" + code).obj.webSocketMessage(c.ws, new Uint8Array([1, 0, 0, 0, 3]).buffer);
    }
  };
  const drop = async (code, c, how = 1006) => {
    c.ws.gone = true;
    await objects.get("ROOMS:" + code).obj.webSocketClose(c.ws, how);
  };
  // every alarm due by then rung, as time gets there
  const until = async (t) => {
    for (;;) {
      const due = [...objects.values()].filter((o) => o.alarm !== null && o.alarm <= t).sort((a, b) => a.alarm - b.alarm)[0];
      if (!due) {
        break;
      }
      now = Math.max(now, due.alarm);
      due.alarm = null;
      await due.obj.alarm();
    }
    now = Math.max(now, t);
  };
  const lobby = () => (objects.get("LOBBY:lobby") || { store: new Map() }).store;
  const day = () => new Date().toISOString().slice(0, 10);
  const used = () => (lobby().get("d:" + day()) || 0) / 20;
  const setUsed = async (n) => {
    await ask("192.0.2.250", "/budget");
    lobby().set("d:" + day(), n * 20);
  };
  return { ask, open, send, jump, drop, until, objects, asked, lobby, used, setUsed, day, env };
}
const at = (c) => c.status + " " + (c.why || "");
const code = (n) => "R" + n.toString(36).toUpperCase().padStart(3, "0");
const GUEST = "role=guest";
const HOST = "role=host&framed=1&caps=1";
const HOUR = 3600e3;
const DAY = 24 * HOUR;

// --- one address: rooms opened one after another, all day ---
{
  const r = await relay({ RELAY_DAY_REQUESTS: "100000" });
  let opened = 0;
  let refused = null;
  for (let i = 0; i < 400 && !refused; i++) {
    now += 3000;
    const h = await r.open("203.0.113.7", code(i), HOST);
    if (h.status === 101) {
      opened++;
    } else {
      refused = h;
    }
  }
  check("one address's rooms end", refused && refused.why === "today" && refused.status === 429, refused);
  check("a home's many joins fit first, an endless run doesn't", opened >= 40 && opened <= 70, opened);
  const other = await r.open("203.0.113.8", "K7P2", HOST);
  check("another address isn't held back", other.status === 101, at(other));
  const v6 = [];
  for (let i = 0; i < 70; i++) {
    now += 3000;
    v6.push((await r.open(`2001:db8:5:${(0x1200 + i).toString(16)}::${i}`, code(500 + i), HOST)).status);
  }
  check("one IPv6 line, its addresses changed each time, is one network", v6.includes(429), v6.length);
  check("another IPv6 line isn't", (await r.open("2001:db8:6:1200::1", "K7P3", HOST)).status === 101);
}

// --- one address: everything but rooms, all day ---
{
  const r = await relay({ RELAY_DAY_REQUESTS: "100000" });
  let asks = 0;
  let last = null;
  const paths = ["/notes?area=gor", "/bingo/ABCD?name=A&seed=S", "/raid/2972", "/daily/20261223", "/echoes?area=tik"];
  for (let i = 0; i < 60000; i++) {
    now += 600;
    last = await r.ask("203.0.113.7", paths[i % paths.length]);
    if (last.status === 429) {
      break;
    }
    asks++;
  }
  check("an address's requests end at its share", last.status === 429 && asks > 20000 && asks < 26000, [last, asks]);
  check("and it's most of a day before that wouldn't leave rooms", r.used() < 30000, r.used());
  check("others go on", (await r.ask("203.0.113.8", "/notes?area=gor")).status === 200);
  const before = r.asked.LOBBY;
  for (let i = 0; i < 100; i++) {
    await r.ask("198.51.100." + i, "/rooms?game=G8ME01&v=sync-p7");
  }
  check("the room list, asked by a hundred at once: the Lobby asked for it once", r.asked.LOBBY - before <= 4, r.asked.LOBBY - before);
}

// --- players behind one address: past its share they play on and come back; only new rooms and joins wait ---
{
  const r = await relay({ RELAY_DAY_REQUESTS: "100000" });
  const home = "203.0.113.7";
  const h = await r.open(home, "HOME", HOST);
  let g = await r.open(home, "HOME", GUEST);
  check("a host and a guest from one address", h.status === 101 && g.status === 101);
  await r.setUsed(45000);
  r.lobby().set([...r.lobby().keys()].find((k) => k.startsWith("u:")), [45000 * 20, 0]);
  await r.send("HOME", h, 4000, 50);
  await r.send("HOME", g, 4000, 50);
  check("over its share: neither is closed", !h.ws.closed && !g.ws.closed, [h.ws.closed, g.ws.closed]);
  check("a new room from there waits", at(await r.open(home, "NEWR", HOST)) === "429 today");
  check("a new player from there too", at(await r.open(home, "HOME", "role=peer")) === "429 today");
  check("a friend from elsewhere joins them", (await r.open("198.51.100.3", "HOME", "role=peer")).status === 101);
  await r.drop("HOME", g);
  now += 20e3;
  const back = await r.open(home, "HOME", GUEST + "&ticket=" + g.ticket);
  check("the guest's reconnect is let in", back.status === 101, at(back));
  await r.drop("HOME", h);
  now += 5e3;
  const hback = await r.open(home, "HOME", HOST + "&ticket=" + h.ticket);
  check("the host's too", hback.status === 101, at(hback));
  // the relay restarted under the room: nothing in memory, no connection, no close seen
  const room = r.objects.get("ROOMS:HOME");
  room.sockets.length = 0;
  room.make();
  check("after a restart of the relay: the host's reconnect", (await r.open(home, "HOME", HOST + "&ticket=" + h.ticket)).status === 101);
  g = await r.open(home, "HOME", GUEST + "&ticket=" + g.ticket);
  check("and the guest's", g.status === 101, at(g));
  const fake = await r.open(home, "FAKE", HOST + "&ticket=" + "ab".repeat(16));
  check("a ticket the room never gave is a new host's", at(fake) === "429 today", at(fake));
}

// --- the day's last part is for the rooms playing; its end is told, then holds ---
{
  const r = await relay({ RELAY_DAY_REQUESTS: "100000" });
  const h = await r.open("203.0.113.1", "PLAY", HOST);
  const g = await r.open("203.0.113.2", "PLAY", GUEST);
  await r.setUsed(86000);
  check("a full relay says so to a new host", at(await r.open("203.0.113.3", "NEWR", HOST)) === "429 today");
  check("to an older game's too", at(await r.open("203.0.113.4", "OLDR", "role=host")) === "429 today");
  check("a friend still joins a room that's playing", (await r.open("203.0.113.5", "PLAY", "role=peer")).status === 101);
  await r.send("PLAY", h, 300, 50);
  check("a host playing is told the day is mostly used, once", h.ws.received.filter((m) => m === "busy").length === 1, h.ws.received);
  await r.drop("PLAY", g);
  const g2 = await r.open("203.0.113.2", "PLAY", GUEST + "&ticket=" + g.ticket);
  check("a reconnect in the reserve", g2.status === 101, at(g2));
  // everyone else plays on: 300 requests a minute (after a while, so the day set above isn't taken for a pace)
  now += 11 * 60e3;
  const m = [];
  for (let i = 0; i < 60 && !h.ws.closed; i++) {
    r.lobby().set("d:" + r.day(), r.lobby().get("d:" + r.day()) + 300 * 20);
    await r.send("PLAY", h, 1200, 50);
    m.push(r.used());
  }
  const ends = h.ws.received.filter((x) => x.startsWith("ends "));
  check("the end told twice, minutes before", ends.length === 2 && Number(ends[0].slice(5)) >= 8 && Number(ends[0].slice(5)) <= 15 &&
        Number(ends[1].slice(5)) <= 5 && Number(ends[1].slice(5)) >= 2, ends);
  check("to the guest too", g2.ws.received.filter((x) => x.startsWith("ends ")).length === 2, g2.ws.received);
  check("at the limit the room is closed (1013)", h.ws.closed && h.ws.closed.code === 1013 && g2.ws.closed && g2.ws.closed.code === 1013,
        [h.ws.closed, g2.ws.closed]);
  check("not before, nor much past it (the free plan's 100,000 less the part kept back)", r.used() >= 90000 && r.used() < 90900, r.used());
  check("a reconnect is then told why", at(await r.open("203.0.113.1", "PLAY", HOST + "&ticket=" + h.ticket)) === "429 today");
  await r.until(Date.UTC(2026, 11, 24, 0, 10, 0));
  check("a new day: rooms again", (await r.open("203.0.113.3", "NEWR", HOST)).status === 101);
  check("yesterday's shares are gone", ![...r.lobby().keys()].some((k) => k.startsWith("u:2026-12-23")), [...r.lobby().keys()]);
}

// --- two counts at once: neither lost, however slowly one's body comes ---
{
  const r = await relay();
  await r.ask("203.0.113.1", "/budget");
  const lobby = r.objects.get("LOBBY:lobby").obj;
  const before = r.used();
  let here;
  const slow = new Request("https://lobby/meter", { method: "POST", body: "{}" });
  slow.json = () => new Promise((ok) => (here = () => ok({ units: 1000 * 20 })));
  const first = lobby.fetch(slow);
  await new Promise((ok) => setTimeout(ok, 5));
  await lobby.fetch(new Request("https://lobby/meter", { method: "POST", body: JSON.stringify({ units: 2000 * 20 }) }));
  here();
  await first;
  const got = r.used() - before;
  check("two reports at once are both counted", got >= 3000 && got < 3050, got);
}

// --- the day used up, and an answer about it read just after midnight UTC: the new day is open ---
for (const how of ["a Worker's count", "a new room", "a room playing"]) {
  const r = await relay();
  now = Date.UTC(2026, 11, 23, 23, 50, 0);
  const h = await r.open("203.0.113.1", "PLAY", HOST);
  const g = await r.open("203.0.113.2", "PLAY", GUEST);
  await r.setUsed(90000);
  const real = r.env.LOBBY.get;
  let late = 0;
  r.env.LOBBY.get = (id) => ({ fetch: async (...a) => {
    const res = await real(id).fetch(...a);
    late++;
    now = Math.max(now, Date.UTC(2026, 11, 24, 0, 0, 0) + 50);
    return res;
  } });
  now = Date.UTC(2026, 11, 23, 23, 59, 59, 900);
  if (how === "a Worker's count") {
    for (let i = 0; i < 600 && !late; i++) {
      await r.ask("203.0.113.3", "/");
    }
  } else if (how === "a new room") {
    await r.open("203.0.113.3", "LATE", HOST);
  } else {
    await r.send("PLAY", h, 150, 0);
  }
  check(how + " at midnight: asked before, answered after", late > 0, late);
  check(how + " at midnight: nobody is closed for the day before", !h.ws.closed && !g.ws.closed, h.ws.closed);
  const next = await r.open("203.0.113.4", "NEWR", HOST);
  check(how + " at midnight: the new day is open", next.status === 101, at(next));
  now = Date.UTC(2026, 11, 23, 10, 0, 0);
}

// --- one address, on the free day, doing its worst: the others play on ---
const mineOf = (r, c) => ((r.lobby().get("u:" + r.day() + ":" + c.ws.deserializeAttachment().pay) || [0])[0]) / 20;
{
  // thirty hosts alone in their rooms, 170 messages a second each (under the flood cap): six minutes for the day once
  const r = await relay();
  const h = await r.open("198.51.100.1", "PLAY", HOST);
  const g = await r.open("198.51.100.2", "PLAY", GUEST);
  const bad = [];
  for (let i = 0; i < 30; i++) {
    now += 10;
    bad.push([code(i), await r.open("203.0.113.7", code(i), "role=host&framed=1")]);
  }
  check("thirty hosts from one address are let in", bad.every(([, c]) => c.status === 101));
  const t = now;
  while (bad.some(([, c]) => !c.ws.closed) && now - t < 10 * 60e3) {
    const second = now + 1000;
    for (const [k, c] of bad) {
      await r.send(k, c, 170, 0);
    }
    now = second;
  }
  check("hosts alone at 170 a second: all closed in about a minute", now - t < 70e3, (now - t) / 1000);
  check("a sixth of the day at most", r.used() < 16000, r.used());
  await r.send("PLAY", h, 300, 50);
  await r.send("PLAY", g, 300, 50);
  check("the room elsewhere plays on", !h.ws.closed && !g.ws.closed);
  check("new ones open", (await r.open("198.51.100.3", "NEWR", HOST)).status === 101);
}
{
  // the same with a guest in each room, each connection just under what a game may send, back with its ticket whenever
  // it's closed, as often as the front door lets it; and one real room, from two other addresses
  const r = await relay();
  const h = await r.open("198.51.100.1", "PLAY", HOST);
  const g = await r.open("198.51.100.2", "PLAY", GUEST);
  const bad = [];
  for (let i = 0; i < 40; i++) {
    now += 2100;
    const query = i % 2 ? GUEST : HOST;
    const c = await r.open("203.0.113.7", code(i >> 1), query);
    if (c.status === 101) {
      bad.push({ k: code(i >> 1), c, query });
    }
  }
  const t = now;
  const who = bad[0].c;
  let first = null;
  let hour = null;
  let knocks = null;
  while (!h.ws.closed && now < Date.UTC(2026, 11, 24, 0, 0, 0) - 60e3) {
    const next = now + 60e3;
    for (const b of bad) {
      if (b.c.ws.closed) {
        const was = b.c;
        if (!was.ws.gone) {
          await r.drop(b.k, was, was.ws.closed.code);
        }
        const again = await r.open("203.0.113.7", b.k, b.query + "&ticket=" + was.ticket);
        b.c = again.status === 101 ? again : was;
      }
      await r.jump(b.k, b.c, 59 * 60);
    }
    await r.jump("PLAY", h, 520);
    await r.jump("PLAY", g, 520);
    await r.until(next);
    first = first || (bad.some((b) => b.c.ws.closed) ? now - t : null);
    if (!hour && now - t > HOUR) {
      hour = { used: mineOf(r, who), open: (await r.open("198.51.100.77", "HOUR", HOST)).status };
    }
    if (mineOf(r, who) > 54000 && bad.every((b) => b.c.ws.closed)) {
      knocks = knocks || { at: now, rooms: r.asked.ROOMS };
    }
  }
  check("twenty rooms at full pace from one address: closing begins within minutes", first !== null && first <= 5 * 60e3, first);
  check("an hour on, it has had less than half the day, and others open rooms", hour && hour.used < 45000 && hour.open === 101, hour);
  check("in all day, not much over its hard limit", mineOf(r, who) < 56000, mineOf(r, who));
  check("past it, its tries end at the front door", knocks && r.asked.ROOMS - knocks.rooms < 100, [knocks, r.asked.ROOMS]);
  check("the real room had eight hours and more", now - t > 8 * HOUR, (now - t) / HOUR);
  console.log("limits: one address at its worst on the free day: " + Math.round(hour.used) + " in an hour, " +
              Math.round(mineOf(r, who)) + " in all; the room elsewhere played " + ((now - t) / HOUR).toFixed(1) + " hours");
}
{
  // a school: six rooms of two from one address, for four hours. Then too many: the newest are closed, the oldest play on
  const r = await relay();
  const rooms = [];
  const enter = async (i) => {
    now += 5000;
    const pair = [await r.open("203.0.113.7", code(i), HOST), await r.open("203.0.113.7", code(i), GUEST)];
    rooms.push([code(i), ...pair]);
  };
  const play = async (minutes) => {
    for (let m = 0; m < minutes; m++) {
      const next = now + 60e3;
      for (const [k, h, g] of rooms) {
        await r.jump(k, h, 520);
        await r.jump(k, g, 520);
      }
      await r.until(next);
    }
  };
  for (let i = 0; i < 12; i++) {
    await enter(i);
  }
  const six = rooms.splice(6);
  await play(120);
  check("six rooms at once from one address: nobody closed in two hours", rooms.every(([, h, g]) => !h.ws.closed && !g.ws.closed));
  rooms.push(...six);
  await play(30);
  check("twelve: the newest closed", rooms.slice(-3).every(([, h, g]) => h.ws.closed && g.ws.closed), rooms.map(([, h]) => !h.ws.closed));
  check("the oldest play on", rooms.slice(0, 5).every(([, h, g]) => !h.ws.closed && !g.ws.closed), rooms.map(([, h]) => !h.ws.closed));
}
{
  // a host whose friend dropped, at the busiest a game is, for the ten minutes it waits
  const r = await relay();
  const h = await r.open("203.0.113.1", "WAIT", HOST);
  const g = await r.open("203.0.113.2", "WAIT", GUEST);
  await r.send("WAIT", h, 1000, 50);
  await r.drop("WAIT", g);
  await r.send("WAIT", h, 12000, 50);
  check("a host waiting ten minutes for its friend isn't closed", !h.ws.closed, h.ws.closed);
  check("and the friend comes back", (await r.open("203.0.113.2", "WAIT", GUEST + "&ticket=" + g.ticket)).status === 101);
}

// --- a connection: real play for hours, and what no game sends ---
{
  const r = await relay({ RELAY_DAY_REQUESTS: "600000" });
  const h = await r.open("203.0.113.1", "LONG", HOST);
  const g = await r.open("203.0.113.2", "LONG", GUEST);
  await r.send("LONG", g, 60 * 60 * 60, 1000 / 60); // (an hour, a message every frame)
  check("a message every frame for an hour is let be", !g.ws.closed, g.ws.closed);
  const t = now;
  await r.send("LONG", h, 200000, 11); // (91 a second: under the flood cap)
  check("91 a second for good is not", h.ws.closed && h.ws.closed.code === 1008, h.ws.closed);
  check("after a quarter of an hour or so", now - t > 10 * 60e3 && now - t < 25 * 60e3, (now - t) / 60e3);
  check("nor let back in to go on", at(await r.open("203.0.113.1", "LONG", HOST + "&ticket=" + h.ticket)) === "403 slow_room");
}
{
  // one network, on a paid day, past what any home, school or phone network plays
  const r = await relay({ RELAY_DAY_REQUESTS: "600000" });
  const h = await r.open("203.0.113.1", "MANY", HOST);
  const g = await r.open("203.0.113.2", "MANY", GUEST);
  const key = h.ws.deserializeAttachment().pay;
  await r.setUsed(260000);
  r.lobby().set("u:" + r.day() + ":" + key, [249990 * 20, 0]);
  await r.send("MANY", h, 1000, 50);
  check("a network's 250,000 requests in a day end there", h.ws.closed && h.ws.closed.code === 1013, h.ws.closed);
  check("the other player's connection isn't closed for it", !g.ws.closed, g.ws.closed);
}

// --- what a message may cost: "list" and an empty "drop" ask the Lobby no more than their share ---
{
  const r = await relay();
  const h = await r.open("203.0.113.1", "LIST", HOST + "&list=QX9M&name=Bob&game=G8ME01&v=sync-p7&max=4");
  const before = r.asked.LOBBY;
  for (let i = 0; i < 90; i++) {
    await r.objects.get("ROOMS:LIST").obj.webSocketMessage(h.ws, i % 2 ? "list" : "drop guest");
  }
  check("90 of them: one refresh", r.asked.LOBBY - before === 1, r.asked.LOBBY - before);
  // the list: one network's newest four, everyone else's too
  for (let i = 0; i < 12; i++) {
    now += 3000;
    await r.open("203.0.113.9", code(i), HOST + "&list=QX9M&name=Spam&game=G8ME01&v=sync-p7&max=4");
  }
  now += 5000;
  const list = (await r.ask("203.0.113.3", "/rooms?game=G8ME01&v=sync-p7")).text.split("\n");
  check("the room list: four of one network's, and Bob's", list.length === 6 && list.some((l) => l.endsWith(" Bob")), list);
}

// --- wrong room codes ---
{
  const r = await relay();
  const waits = [];
  for (let i = 0; i < 60; i++) {
    now += 2500;
    waits.push((await r.open("203.0.113.1", "WAIT", GUEST)).why);
  }
  check("a game waiting for its host asks for the same code: never held back", waits.every((w) => w === "no_host"), waits.at(-1));
  let tries = 0;
  let last = null;
  for (let i = 0; i < 200; i++) {
    now += 2500;
    last = await r.open("203.0.113.66", code(i), GUEST);
    if (last.why !== "no_host") {
      break;
    }
    tries++;
  }
  check("different codes: sixty an hour", tries === 60 && at(last) === "403 slow_room", [tries, at(last)]);
  check("as a host as well", at(await r.open("203.0.113.66", "ANYA", "role=host")) === "403 slow_room");
  const real = await r.open("203.0.113.5", "REAL", HOST);
  const guest = await r.open("203.0.113.6", "REAL", GUEST);
  check("someone else's room opens and fills meanwhile", real.status === 101 && guest.status === 101);
  now += HOUR;
  check("an hour on, a code again", at(await r.open("203.0.113.66", "REAM", GUEST)) === "404 no_host");
}

// --- a player whose place was taken while away: the answer 0.7.0 knows ---
{
  const r = await relay();
  await r.open("203.0.113.1", "SEAT", HOST);
  const g = await r.open("203.0.113.2", "SEAT", GUEST);
  await r.drop("SEAT", g);
  await r.open("203.0.113.3", "SEAT", GUEST);
  const back = await r.open("203.0.113.2", "SEAT", GUEST + "&ticket=" + g.ticket);
  check("its reconnect: 409, \"expired\", \"That room is full\"", at(back) === "409 expired" && back.text === "That room is full", back);
  check("then a place as player 3", (await r.open("203.0.113.2", "SEAT", "role=peer")).status === 101);
}

// --- boards: the real releases', limited, and not for ever ---
{
  const r = await relay({ RELAY_BOARD_VERSIONS: "0.7.1-playtest9" });
  const replay = (n) => new Uint8Array([0x78, 0x9c, ...new Array(n).fill(7)]);
  const post = (ip, q, frames = 5000, n = 40) => r.ask(ip, `/board?${q}&frames=${frames}&name=A`, { method: "POST", body: replay(n) });
  const made = [];
  for (let i = 0; i < 20; i++) {
    made.push((await post("203.0.113.1", "board=pit100&game=G8ME01&v=9.9." + i)).status);
  }
  check("made-up versions get no board", made.every((s) => s === 400) && !r.asked.BOARDS, made);
  check("nor made-up discs", (await post("203.0.113.1", "board=pit100&game=ABCDEF&v=0.7.0")).status === 400);
  check("nor a 50 Hz board of another disc", (await post("203.0.113.1", "board=pit100-50&game=G8ME01&v=0.7.0")).status === 400);
  const empty = await r.ask("203.0.113.1", "/board?board=pit100&game=G8ME01&v=9.9.9");
  check("read, they're empty", empty.status === 200 && empty.text === "board 0", empty);
  const notes = new URL("../../../docs/release_notes/", import.meta.url);
  for (const f of readdirSync(notes)) {
    const v = f.replace(/\.md$/, "");
    if (v.split(".").map(Number).reduce((n, x) => n * 100 + x, 0) >= 400) {
      check("release " + v + " has its boards (BOARD_VERSIONS)", (await post("203.0.113.2", `board=pit100&game=G8MP01&v=${v}`)).status === 200);
    }
  }
  check("a playtest named in the relay's settings too", (await post("203.0.113.3", "board=pit100&game=G8ME01&v=0.7.1-playtest9")).status === 200);
  let taken = 0;
  for (let i = 0; i < 40; i++) {
    taken += (await post("203.0.113.4", `board=rogue-${(100000 + i)}&game=G8ME01&v=0.7.0`, 20 * 2 ** 26 + 5)).status === 200 ? 1 : 0;
  }
  check("one address's runs in a day, all boards together", taken === 20, taken);
  let bytes = 0;
  for (let i = 0; i < 100; i++) {
    bytes += (await post("198.51.100." + i, `board=rogue-${(200000 + i)}&game=G8ME01&v=0.7.0`, 20 * 2 ** 26 + 5, 1e6)).status === 200 ? 1 : 0;
  }
  check("everyone's, on the free plan: about 20 MB (180 days of it fit its 5 GB)", bytes >= 18 && bytes <= 21, bytes);
  const o = r.objects.get("BOARDS:board:pit100:G8MP01:0.7.0");
  await r.until(now + 2 * DAY);
  check("the day's allowance goes, the board stays", !o.store.has("quota") && o.store.has("e"), [...o.store.keys()]);
  await r.until(now + 181 * DAY);
  check("a board nobody adds to is dropped after half a year", o.store.size === 0, [...o.store.keys()]);
}

{
  // Workers Paid: 60 MB; and the replay kept as it was sent, through the front door's own reading of it
  const r = await relay({ RELAY_DAY_REQUESTS: "600000" });
  let bytes = 0;
  const body = new Uint8Array([0x78, 0x9c, ...Array.from({ length: 1e6 }, (_, i) => i & 255)]);
  for (let i = 0; i < 100; i++) {
    bytes += (await r.ask("198.51.100." + i, `/board?board=rogue-${200000 + i}&game=G8ME01&v=0.7.0&frames=${20 * 2 ** 26 + 5}&name=A`,
                          { method: "POST", body })).status === 200 ? 1 : 0;
  }
  check("everyone's, on Workers Paid: about 60 MB", bytes >= 58 && bytes <= 63, bytes);
  const o = r.objects.get("BOARDS:board:rogue-200000:G8ME01:0.7.0").store;
  const parts = [...o.keys()].filter((k) => k.startsWith("r:")).sort((a, b) => a.split(":")[2] - b.split(":")[2]);
  check("a replay kept byte for byte", Buffer.concat(parts.map((k) => Buffer.from(o.get(k)))).equals(Buffer.from(body)), parts.length);
  const big = await r.ask("198.51.100.200", "/board?board=pit100&game=G8ME01&v=0.7.0&frames=5&name=A",
                          { method: "POST", body: new Uint8Array((1 << 20) + 1).fill(0x78) });
  check("one too large: 413, no board asked", big.status === 413 && big.text.startsWith("big:"), big);
}
{
  // a body that never ends coming: no Durable Object is kept running for it
  const r = await relay();
  const asked = JSON.stringify(r.asked);
  const slow = setTimeout;
  globalThis.setTimeout = (f, ms) => slow(f, ms >= 60e3 ? 50 : ms);
  const res = await r.ask("203.0.113.1", "/mail?to=ABCD2345", { method: "POST", body: new ReadableStream({ start(c) {
    c.enqueue(new Uint8Array([115]));
  } }), duplex: "half" });
  globalThis.setTimeout = slow;
  check("a body sent for ever: given up by the front door alone", res.status === 408 && JSON.stringify(r.asked) === asked, [res, r.asked]);
}

// --- notes and echoes: the game's areas alone; who left them how often goes the next day ---
{
  const r = await relay();
  const a = await r.ask("203.0.113.1", "/notes?area=zzz", { method: "POST", body: "add zzz_01 1 1 1 1 1" });
  const b = await r.ask("203.0.113.1", "/echoes?area=zzz");
  check("a made-up area: nothing made", a.status === 400 && b.text === "echoes 0" && !r.asked.NOTES && !r.asked.ECHOES, [a, b]);
  await r.ask("203.0.113.1", "/notes?area=gor", { method: "POST", body: "add gor_01 1 1 1 1 1" });
  const walk = Array.from({ length: 8 }, (_, i) => i + ",0,0,1,1").join(" ");
  await r.ask("203.0.113.1", "/echoes?area=gor", { method: "POST", body: "echo gor_01 0 250 " + walk });
  await r.ask("203.0.113.1", "/bingo/ABCD?name=Ann&seed=S1");
  const [n, e, g] = ["NOTES:notes:gor", "ECHOES:echoes:gor", "BINGO:ABCD"].map((k) => r.objects.get(k).store);
  const written = r.objects.get("BINGO:ABCD").alarm;
  now += 5000;
  await r.ask("203.0.113.1", "/bingo/ABCD?name=Ann&seed=S1");
  check("bingo asked again with nothing new writes nothing", r.objects.get("BINGO:ABCD").alarm === written);
  await r.until(now + 2 * DAY);
  check("the day's counts by sender gone, the note and the echo kept", !n.has("quota") && !e.has("quota") && n.has("m:gor_01") && e.has("m:gor_01"));
  check("a bingo room's names gone after its day", g.size === 0, [...g.keys()]);
  await r.until(now + 14 * DAY);
  check("an echo gone after two weeks", e.size === 0, [...e.keys()]);
  // a daily board: who sent which name let go of once it takes no more, the times kept their 40 days
  const d = r.day().replace(/-/g, "");
  await r.ask("203.0.113.1", `/daily/${d}?name=Ann&ms=900000&game=G8ME01&v=0.7.1`);
  const board = r.objects.get("DAILY:" + d).store;
  check("a daily time kept with its sender's hash while it's open", Object.keys(board.get("board").addresses).length === 1);
  await r.until(now + 4 * DAY);
  check("then without", Object.keys(board.get("board").addresses).length === 0 && "Ann" in board.get("board").best);
  await r.until(now + 40 * DAY);
  check("and gone after its 40 days", board.size === 0);
  const old = await r.ask("203.0.113.1", "/daily/20200101");
  check("a day long past: empty, nothing made", old.text === "daily 20200101 0" && !r.objects.has("DAILY:20200101"), old);
}

// --- today's seed by the randomizer's logic: boards of their own ---
{
  const r = await relay();
  const d = r.day().replace(/-/g, "");
  const get = (q = "", ip = "203.0.113.1", date = d) => r.ask(ip, "/daily/" + date + q);
  const time = (name, ms) => `?name=${name}&ms=${ms}&game=G8ME01&v=0.7.1`;
  const keys = () => [...r.objects.keys()].filter((k) => k.startsWith("DAILY:")).sort().join();
  check("0.7.0's board: as it was", (await get(time("Ann", 900000))).text === `daily ${d} 1 1\n1 900000 Ann G8ME01`);
  check("logic 3's is another, and says so", (await get("?logic=3")).text === `daily ${d} 0\nlogic 3`, await get("?logic=3"));
  check("a time on it", (await get(time("Bob", 800000) + "&logic=3")).text === `daily ${d} 1 1\nlogic 3\n1 800000 Bob G8ME01`);
  check("not on 0.7.0's", (await get()).text === `daily ${d} 1\n1 900000 Ann G8ME01`, await get());
  check("nor on logic 4's", (await get("?logic=4")).text === `daily ${d} 0\nlogic 4`);
  const objects = keys();
  check("their objects", objects === `DAILY:${d},DAILY:${d}-logic3,DAILY:${d}-logic4`, objects);
  const bad = ["", "2", "1", "0", "-3", "+3", "03", "100", "3.0", "3e0", "0x3", "%203", "3%20", "3%0A", "three", "3-logic4", "3/4", "\u0663", "3&logic=3", "3&logic=4"];
  const got = [];
  for (const b of bad) {
    got.push((await get("?logic=" + b)).status, (await get(time("Eve", 700000) + "&logic=" + b)).status);
  }
  check("anything else in the word: refused, nothing made", got.every((s) => s === 400) && keys() === objects, got);
  check("99 is the last", (await get("?logic=99")).text.endsWith("logic 99"));
  const names = [];
  for (const n of ["B1", "B2", "B3"]) {
    names.push((await get(time(n, 900000) + "&logic=3")).status);
  }
  check("three names from one address on it too", names.join() === "200,200,429", names);
  check("a day long past: empty, said with its logic", (await get("?logic=3", "203.0.113.1", "20200101")).text === "daily 20200101 0\nlogic 3");
  check("a time for one: refused", (await get(time("Old", 900000) + "&logic=3", "203.0.113.1", "20200101")).status === 400);
  const before = r.used();
  for (let i = 0; i < 100; i++) {
    now += 1000;
    await get("?logic=3", "198.51.100." + i);
  }
  now += 11000;
  const page = Number((await r.ask("192.0.2.9", "/budget")).text.split(" ")[1]);
  check("in the day's count, on /budget", r.used() - before >= 80 && page >= before + 80, [before, r.used(), page]);
  const board = r.objects.get("DAILY:" + d + "-logic3").store;
  await r.until(now + 4 * DAY);
  check("its senders let go of after three days", Object.keys(board.get("board").addresses).length === 0 && "Bob" in board.get("board").best);
  await r.until(now + 37 * DAY);
  check("gone after its 40 days", board.size === 0);
}

// --- a hub: one network's walkers ---
{
  const r = await relay();
  const s = [];
  for (let i = 0; i < 9; i++) {
    s.push((await r.ask("203.0.113.1", "/hub/gor1?hp=1&name=W", { ws: true })).status);
  }
  check("eight walkers from one network in a hub", s.filter((x) => x === 101).length === 8 && s[8] === 409, s);
  check("a ninth from another", (await r.ask("203.0.113.2", "/hub/gor1?hp=1&name=W", { ws: true })).status === 101);
}

// --- nothing kept that names anyone: no address in any store ---
{
  const r = await relay();
  await r.open("203.0.113.77", "PRIV", HOST);
  await r.open("2001:db8:77::1", "PRIV", GUEST);
  await r.ask("203.0.113.77", "/notes?area=gor", { method: "POST", body: "add gor_01 1 1 1 1 1" });
  const all = JSON.stringify([...r.objects.values()].map((o) => [...o.store]));
  check("no address kept", !all.includes("203.0.113") && !all.includes("2001:db8"), all);
  check("the room keeps its tickets, and drops them once it's over", r.objects.get("ROOMS:PRIV").store.has("seen"));
  const room = r.objects.get("ROOMS:PRIV");
  for (const ws of room.sockets) {
    ws.gone = true;
    await room.obj.webSocketClose(ws, 1000);
  }
  await r.until(now + 13 * HOUR);
  check("nothing left of a room that ended", room.store.size === 0, [...room.store.keys()]);
}

// --- the minute's limits: by the salted hash alone, in Cloudflare's rate limiter and in the Worker's memory ---
{
  const keys = [];
  const held = new Set(); // every text a Map of the relay was given as a key
  const set = Map.prototype.set;
  Map.prototype.set = function (k, v) {
    if (typeof k === "string") {
      held.add(k);
    }
    return set.call(this, k, v);
  };
  const limiter = { limit: async ({ key }) => {
    keys.push(key);
    return { success: true };
  } };
  const plain = (all) => all.filter((k) => /203\.0\.113|2001:db8|:/.test(k.replace(/^(room|http):/, "")));
  const b = await relay({ HASH_SALT: "one", ROOM_LIMIT: limiter, HTTP_LIMIT: limiter });
  await b.open("203.0.113.5", "K7P2", HOST);
  await b.ask("203.0.113.5", "/health");
  await b.ask("203.0.113.6", "/health");
  await b.ask("2001:db8:5:1201::1", "/health");
  await b.ask("2001:db8:5:12ff::2", "/health");
  await b.ask("2001:db8:5:1301::1", "/health");
  check("the limiter is given a hash", keys.length === 6 && keys.every((k) => /^n[0-9a-f]{16}$/.test(k)), keys);
  check("one network, one key; another's is its own", keys[0] === keys[1] && keys[1] !== keys[2] && keys[3] === keys[4]
        && keys[4] !== keys[5], keys);
  const s = await relay({ HASH_SALT: "two", HTTP_LIMIT: limiter });
  await s.ask("203.0.113.5", "/health");
  check("another salt, another key", keys[6] !== keys[0], [keys[0], keys[6]]);
  held.clear();
  // (no limiter, and one that fails: the memory's count, 30 rooms and 120 others a minute, each network its own)
  for (const vars of [{}, { ROOM_LIMIT: { limit: async () => { throw new Error("down"); } }, HTTP_LIMIT: { limit: async () => { throw new Error("down"); } } }]) {
    const r = await relay({ HASH_SALT: "one", ...vars });
    const asks = [];
    for (let i = 0; i < 121; i++) {
      asks.push((await r.ask("203.0.113.5", "/health")).status);
    }
    const rooms = [];
    for (let i = 0; i < 31; i++) {
      rooms.push(await r.open("2001:db8:5:12" + (10 + i) + "::" + i, "K7P2", GUEST));
    }
    check("the memory's count holds at 120", asks.slice(0, 120).every((x) => x !== 403) && asks[120] === 403, asks.slice(-3));
    check("... and at 30 rooms, over one IPv6 line", rooms.slice(0, 30).every((x) => x.why !== "slow_room") && rooms[30].why === "slow_room",
          rooms.slice(-2).map(at));
    check("another network isn't held back", (await r.ask("203.0.113.6", "/health")).status === 200);
  }
  Map.prototype.set = set;
  const counted = [...held].filter((k) => /^(room|http):/.test(k));
  check("the memory holds hashes", counted.length === 3 && counted.every((k) => /^(room|http):n[0-9a-f]{16}$/.test(k)), counted);
  check("no address in any of the Worker's lists", plain(counted).length === 0 && ![...held].some((k) => /203\.0\.113|2001:db8/.test(k)),
        [...held].filter((k) => /203\.0\.113|2001:db8/.test(k)));
}

console.log("limits: " + passed + " checks passed" + (failed ? ", " + failed + " FAILED" : ""));
process.exit(failed ? 1 : 0);
