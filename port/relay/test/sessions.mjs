// (the next release) one session, one connection on /health: a player's drop and its reconnect with its ticket
// counted as one session (its first connection's start kept, no end for the drop), a game that went away (1001,
// the browser build's 4003: the app backgrounded, a reconnect's drop) and never came back counted "away" once its
// place's wait is over, a reconnect long after that a session of its own; a guest's own leave by its reason
// (note guest_left + note left_<WHY>, with or without the host there, two a connection at most); and the tools'
// rooms (&test=) never counted at all. Against the same mock of the Durable Object runtime as health.mjs.
//
//   node sessions.mjs new.mjs        (run_compat.sh runs it on this folder's worker)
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
    this.tags = [];
  }
  send(m) {
    if (this.closed) {
      throw new Error("closed");
    }
    this.received.push(typeof m === "string" ? "T " + m : "B " + Buffer.from(m).toString("hex"));
  }
  close(code, reason) {
    if (!this.closed) {
      this.closed = { code, reason };
    }
  }
  serializeAttachment(a) {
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

function makeStorage() {
  const store = new Map();
  const copy = (v) => (v === undefined ? undefined : structuredClone(v));
  return {
    store,
    get: async (k) =>
      Array.isArray(k) ? new Map(k.filter((x) => store.has(x)).map((x) => [x, copy(store.get(x))])) : copy(store.get(k)),
    put: async (k, v) => void store.set(k, copy(v)),
    delete: async (k) => (Array.isArray(k) ? k.filter((x) => store.delete(x)).length : store.delete(k)),
    list: async ({ prefix = "", limit = Infinity } = {}) =>
      new Map([...store.keys()].filter((k) => k.startsWith(prefix)).sort().slice(0, limit)
        .map((k) => [k, copy(store.get(k))])),
    // (a Room's alarm: its kept ends, counted once nobody took them back; run by the test, ringAlarms)
    alarmAt: null,
    getAlarm: async function () {
      return this.alarmAt;
    },
    setAlarm: async function (t) {
      this.alarmAt = t;
    },
  };
}

const mod = await import(pathToFileURL(process.argv[2]).href + "?" + Math.random());
const problems = [];
const check = (ok, what) => {
  if (!ok) {
    problems.push(what);
  }
};

// a clock the test moves (the rooms' connection times, the flood's seconds, the once-a-minute sending)
const realNow = Date.now;
let clock = realNow();
Date.now = () => clock;
const minutes = (n) => {
  clock += n * 60e3;
};

const env = { RELAY_DAY_REQUESTS: "1000" };
const lobbyStorage = makeStorage();
const lobby = new mod.Lobby({ id: { toString: () => "lobby" }, storage: lobbyStorage }, env);
const lobbyAsked = { count: 0, report: 0 };
env.LOBBY = {
  idFromName: (n) => n,
  get: () => ({
    fetch: async (url, init) => {
      const req = url instanceof Request ? url : new Request(url, init);
      const path = new URL(req.url).pathname;
      if (path === "/count") {
        lobbyAsked.count++;
      }
      if (path === "/report") {
        lobbyAsked.report++;
      }
      return lobby.fetch(req);
    },
  }),
};
const rooms = new Map(); // code -> { room, sockets }
env.ROOMS = {
  idFromName: (n) => n,
  get: (id) => ({
    fetch: async (req) => {
      if (!rooms.has(id)) {
        const sockets = [];
        const ctx = {
          id: { toString: () => "room-" + id },
          storage: makeStorage(),
          acceptWebSocket(ws, tags) {
            ws.tags = tags;
            sockets.push(ws);
          },
          getWebSockets(tag) {
            return sockets.filter((ws) => ws.tags.includes(tag) && !ws.gone);
          },
        };
        rooms.set(id, { room: new mod.Room(ctx, env), sockets });
      }
      return rooms.get(id).room.fetch(req);
    },
  }),
};

// --- old days: one 20 days back (let go when today's is made), one 5 days back (shown) ---
const dayOf = (ago) => new Date(realNow() - ago * 86400e3).toISOString().slice(0, 10);

let ipN = 0;
const front = async (path, { ws = true, ip = null } = {}) => {
  const headers = { "CF-Connecting-IP": ip || "203.0.113." + (++ipN % 250) };
  if (ws) {
    headers.Upgrade = "websocket";
  }
  return mod.default.fetch(new Request("https://relay" + path, { headers }), env);
};
// a player's connection: its server side, or the refusal ("<status> <words> [<reason>]": X-Papercut-Refused)
const open = async (code, query, ip) => {
  const res = await front(`/room/${code}?${query}`, { ip });
  if (res.status !== 101) {
    return res.status + " " + String(res.body).trim() + " [" + (res.headers.get("X-Papercut-Refused") || "-") + "]";
  }
  const s = rooms.get(code).sockets;
  return s[s.length - 1];
};
const ticketOf = (ws) => (ws.received.find((m) => m.startsWith("T ticket ")) || "").slice(9);
const roomOf = (code) => rooms.get(code).room;
// every room's alarm that is due, rung (as the runtime would)
const ringAlarms = async () => {
  for (const { room } of rooms.values()) {
    const st = room.ctx.storage;
    if (st.alarmAt !== null && st.alarmAt <= clock) {
      st.alarmAt = null;
      await room.alarm();
    }
  }
};
const leave = async (code, ws, closeCode) => {
  ws.gone = true;
  await roomOf(code).webSocketClose(ws, closeCode);
};
const say = async (code, ws, text) => roomOf(code).webSocketMessage(ws, text);
const got = (ws, what) => {
  if (typeof ws === "string") {
    problems.push(what + " was refused: " + ws);
  }
  return ws;
};

// --- 1. a guest drops (1006) and is back with its ticket a minute on; leaves after 40 minutes; the host too ---
const h1 = got(await open("SAAA", "role=host&framed=1&caps=1"), "room 1's host");
const g1 = got(await open("SAAA", "role=guest"), "room 1's guest");
minutes(5);
await leave("SAAA", g1, 1006);
minutes(1);
const g1b = got(await open("SAAA", "role=guest&ticket=" + ticketOf(g1)), "room 1's guest's reconnect");
check(g1b.deserializeAttachment().since === g1.deserializeAttachment().since, "the reconnect's start wasn't the first's");
minutes(34);
await leave("SAAA", g1b, 1000);
await leave("SAAA", h1, 1000);

// --- 2. a guest's app backgrounded (1001) and never back; another's (the browser build: 4003) back after 8 minutes ---
const h2 = got(await open("SBBB", "role=host&framed=1&caps=1"), "room 2's host");
const p2a = got(await open("SBBB", "role=peer"), "room 2's first peer");
const p2b = got(await open("SBBB", "role=peer"), "room 2's second peer");
minutes(3);
await leave("SBBB", p2a, 1001);
await leave("SBBB", p2b, 4003);
minutes(8);
const p2c = got(await open("SBBB", "role=peer&ticket=" + ticketOf(p2b)), "room 2's peer's reconnect");
minutes(10);
await leave("SBBB", p2c, 1000); // (21 minutes in all)
// the host drops alone and is back 2 minutes on (its room goes on): then leaves at 45 minutes
await leave("SBBB", h2, 1006);
minutes(2);
const h2b = got(await open("SBBB", "role=host&framed=1&caps=1&ticket=" + ticketOf(h2)), "room 2's host's reconnect");
minutes(22);
await leave("SBBB", h2b, 1000);

// --- 3. a guest's drop it came back from only after its place's wait (12 minutes): two sessions ---
const h3 = got(await open("SCCC", "role=host&framed=1"), "room 3's host");
const g3 = got(await open("SCCC", "role=guest"), "room 3's guest");
minutes(2);
await leave("SCCC", g3, 1006);
minutes(12);
await ringAlarms();
const g3b = got(await open("SCCC", "role=guest&ticket=" + ticketOf(g3)), "room 3's late reconnect");
minutes(2);
await leave("SCCC", g3b, 1000);
await leave("SCCC", h3, 1000);

// --- 4. guests' own leaves, each reason; a third note from one connection, and a host's, not counted ---
const reasons = ["file", "solo_only", "lab_off", "bad_key"];
for (const [i, why] of reasons.entries()) {
  const code = "SD0" + i;
  const h = got(await open(code, "role=host&framed=1"), "room " + code + "'s host");
  const g = got(await open(code, i === 1 ? "role=peer" : "role=guest"), "room " + code + "'s guest");
  await say(code, g, "note guest_left");
  await say(code, g, "note left_" + why);
  await say(code, g, "note left_file"); // (over its two)
  await say(code, h, "note left_lab_off"); // (a host's: no guest's leave)
  await leave(code, g, 1000);
  await leave(code, h, 1000);
}
// the host gone first: its guest says so after
const h5 = got(await open("SEEE", "role=host&framed=1"), "room 5's host");
const g5 = got(await open("SEEE", "role=guest"), "room 5's guest");
await leave("SEEE", h5, 1000);
await say("SEEE", g5, "note guest_left");
await say("SEEE", g5, "note left_host_gone");
await leave("SEEE", g5, 1000);

// --- 5. the tools' rooms (&test=): a room, a drop and reconnect, a note, a refusal: nothing counted ---
const t1 = got(await open("TEST", "role=host&framed=1&caps=1&test=netmatrix"), "the tools' host");
const t2 = got(await open("TEST", "role=guest&test=netmatrix"), "the tools' guest");
check(typeof (await open("TEST", "role=guest&test=netmatrix")) === "string", "a second tools' guest was let in");
await say("TEST", t2, "note guest_left");
await say("TEST", t2, "note left_file");
await leave("TEST", t2, 1006);
const t3 = got(await open("TEST", "role=guest&test=netmatrix&ticket=" + ticketOf(t2)), "the tools' reconnect");
await leave("TEST", t3, 1001);
await leave("TEST", t1, 1000);

minutes(12);
await ringAlarms();
for (const [code, { room }] of rooms) {
  check((await room.ctx.storage.list({ prefix: "e:" })).size === 0, code + " kept an end past its wait");
}

const res = await front("/health.json", { ws: false });
const text = String((await front("/health", { ws: false })).body);
Date.now = realNow;
const report = JSON.parse(String(res.body));
const day = report.days[0].counts;
const want = {
  // rooms 1, 2, 3, the four reasons' and the host-gone one (the tools' not)
  rooms: { opened: 8 },
  join: { host: 8, guest: 6, peer: 3 },
  refused: { full: 0 },
  resume: { asked: 4, ok: 4, took_over: 0, expired: 0 },
  // 1: guest, host clean. 2: the 1001 peer away; the 4003 peer back, then clean; the host back, then clean.
  // 3: the late reconnect's first connection dropped, then clean; host clean. 4 and 5: 10 clean
  end: { clean: 16, away: 1, dropped: 1, replaced: 0, other: 0 },
  // 1: 40, 40. 2: 3 (away), 21 (the 4003 peer, one session), 45 (the host across its drop).
  // 3: 2 (dropped), 2 (its late reconnect), 16 (the host). 4 and 5: 10 under a minute
  session: { "0_1m": 10, "1_5m": 3, "5_15m": 0, "15_60m": 5, "1_3h": 0, "3h_plus": 0 },
  room_end: { host_clean: 8, host_away: 0, host_dropped: 0, host_other: 0 },
  // each room once, the host's drop alone in room 2 not an end of it: 4 and 5 under a minute, 3 16, 1 40, 2 45
  life: { "0_1m": 5, "1_5m": 0, "5_15m": 0, "15_60m": 3, "1_3h": 0, "3h_plus": 0 },
  play: { guest_left: 5 },
  left: { file: 1, solo_only: 1, lab_off: 1, host_gone: 1, bad_key: 1 },
  close: { c1000: 16, c1001: 1, c1006: 3, c4003: 1 }, // (every connection's close as it came: the tools' aside)
};
for (const [g, names] of Object.entries(want)) {
  for (const [n, v] of Object.entries(names)) {
    check(day[g] && day[g][n] === v, `${g}.${n}: ${day[g] ? day[g][n] : "?"}, not ${v}`);
  }
}
check(report.days[0].peak.players <= 3 && report.days[0].peak.rooms <= 1,
      "the tools' room in the day's peak: " + JSON.stringify(report.days[0].peak));
check(text.includes("  guests' own leaves: 5 (file 1, solo only 1, lab off 1, host gone 1, bad key 1)"),
      "the text report's leaves:\n" + text);
if (process.argv.includes("--print")) {
  console.log(text.split("\n").slice(0, 22).join("\n"));
}
console.log(`sessions: ${Object.values(want).reduce((n, g) => n + Object.keys(g).length, 0)} counts (drops and ` +
            "reconnects one session, away, leaves by reason, the tools' rooms aside), " +
            (problems.length === 0 ? "as they should be" : "PROBLEMS"));
if (problems.length > 0) {
  console.log("SESSIONS: " + problems.join("\nSESSIONS: "));
  console.log(text);
  process.exit(1);
}
