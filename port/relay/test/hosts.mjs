// Who hosts a room (0.7.1, src/index.js, HOST_WORDS; docs/ONLINE_RELAY.md, "Who hosts a room"), on a mock of the Durable
// Object runtime: the number, the names, passing a room on, a host that drops, is silent or gone, an earlier host, 0.7.0's
// games in and out of such rooms, and a modified guest that tries to take a room in every way there is. Each part is
// played twice: with the room awake, and let go of from memory before every single request, message and close.
//
//   node hosts.mjs ../src/index.js     (exit 0 and "hosts: N checks passed")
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
let asleep = false;
function check(what, ok, got) {
  if (ok) {
    passed++;
  } else {
    failed++;
    console.log("FAIL " + (asleep ? "(asleep) " : "") + what + (got !== undefined ? ": " + JSON.stringify(got) : ""));
  }
}

const mod = await import(pathToFileURL(process.argv[2] || new URL("../src/index.js", import.meta.url).pathname).href);

// one room, and a Lobby that has room for all
function room(vars = {}) {
  const store = new Map();
  const r = { store, alarm: null, sockets: [], writes: 0, lobby: 0 };
  const copy = (v) => (v === undefined ? undefined : structuredClone(v));
  const storage = {
    get: async (k) => copy(store.get(k)),
    put: async (k, v) => {
      r.writes++;
      store.set(k, copy(v));
    },
    delete: async (k) => (Array.isArray(k) ? k : [k]).filter((x) => store.delete(x)).length,
    list: async ({ prefix = "", limit = Infinity } = {}) =>
      new Map([...store.keys()].filter((k) => k.startsWith(prefix)).sort().slice(0, limit).map((k) => [k, copy(store.get(k))])),
    getAlarm: async () => r.alarm,
    setAlarm: async (t) => void (r.alarm = t),
  };
  const lobby = { fetch: async () => {
    r.lobby++;
    return new Response("ok\nbudget 5 90000 " + new Date().toISOString().slice(0, 10) + "\n");
  } };
  const env = { LOBBY: { idFromName: (n) => n, get: () => lobby }, ...vars };
  let obj = null;
  r.sleep = () => {
    obj = new mod.Room({
      id: { toString: () => "room" }, storage,
      acceptWebSocket: (ws, tags) => {
        ws.tags = tags;
        r.sockets.push(ws);
      },
      getWebSockets: (tag) => r.sockets.filter((ws) => ws.tags.includes(tag) && !ws.gone),
    }, env);
  };
  r.sleep();
  const doze = () => asleep && r.sleep();
  r.open = async (query, ip = "203.0.113.1") => {
    doze();
    const res = await obj.fetch(new Request("https://relay/room/K7P2?" + query, { headers: { "CF-Connecting-IP": ip, Upgrade: "websocket" } }));
    // (a connection the relay closed says so to it a moment later)
    for (const ws of r.sockets.filter((w) => w.closed && !w.gone)) {
      ws.gone = true;
      await obj.webSocketClose(ws, ws.closed.code);
    }
    const why = res.headers.get("X-Papercut-Refused");
    if (res.status !== 101) {
      return { status: res.status, why, text: String(res.body).trim(), second: String(res.body).trim().split("\n")[1] || "" };
    }
    const ws = r.sockets.at(-1);
    const word = (w) => (ws.received.filter((m) => m.startsWith(w + " ")).at(-1) || "").slice(w.length + 1);
    return { status: 101, ws, ticket: word("ticket"), n: Number(word("hosting")) || null, word, all: ws.received };
  };
  r.say = async (c, text) => {
    doze();
    const at = c.ws.received.length;
    await obj.webSocketMessage(c.ws, text);
    return c.ws.received.slice(at);
  };
  r.play = (c) => r.say(c, new Uint8Array([1, 0, 0, 0, 3]).buffer);
  r.leave = async (c, code = 1006) => {
    doze();
    c.ws.gone = true;
    await obj.webSocketClose(c.ws, code);
  };
  // time goes by, alarms rung
  r.wait = async (ms) => {
    const t = now + ms;
    while (r.alarm !== null && r.alarm <= t) {
      now = Math.max(now, r.alarm);
      r.alarm = null;
      doze();
      await obj.alarm();
    }
    now = t;
  };
  return r;
}
const HOST = "role=host&framed=1&caps=1&hosts=1";
const back = (c, n = c.n) => HOST + "&ticket=" + c.ticket + (n ? "&n=" + n : "");
const GUEST = "role=guest&hosts=1";
const PEER = "role=peer&hosts=1";
const said = (c, w) => c.ws.received.filter((m) => m.startsWith(w));
const got = (c) => (c.status === 101 ? "in" : c.why + (c.second ? " | " + c.second : ""));

// a room of a host and up to three guests, the first ones named
async function party(names = "guest peer0", guests = 3) {
  const r = room();
  const h = await r.open(HOST);
  const [g, p, q] = [guests > 0 && (await r.open(GUEST, "203.0.113.2")), guests > 1 && (await r.open(PEER, "203.0.113.3")),
                     guests > 2 && (await r.open(PEER, "203.0.113.4"))];
  if (names !== null) {
    await r.say(h, ("succ " + names).trim());
  }
  return { r, h, g, p, q };
}

async function all() {
  { // the words, and who hears them
    const { r, h, g, p, q } = await party(null);
    check("a new room: number 1", h.n === 1 && h.all.indexOf("hosting 1") === h.all.findIndex((m) => m.startsWith("ticket ")) + 1, h.all);
    check("each guest is told who hosts, before its peer", [g, p, q].every((c) => c.word("host") === "1 same" &&
          c.all.indexOf("host 1 same") < c.all.indexOf("peer")), g.all);
    check("the names taken in", (await r.say(h, "succ peer0 guest")).join() === "succ peer0 guest");
    check("nobody there isn't named", (await r.say(h, "succ peer1")).join() === "succ peer1");
    const w = r.writes;
    await r.say(h, "succ peer1");
    await r.say(h, "here");
    check("the same names again write nothing", r.writes === w, r.writes - w);
    check("a bad list is no list", (await r.say(h, "succ seat0")).length === 0 && (await r.say(h, "succ guest;drop")).length === 0);
    check("none", (await r.say(h, "succ")).join() === "succ");
    await r.leave(h);
    const h2 = await r.open(back(h));
    check("the host back: the same number and ticket", h2.n === 1 && h2.ticket === h.ticket, h2.all);
    check("everyone told", [g, p, q].every((c) => said(c, "host ").at(-1) === "host 1 same"), g.all);
    const h3 = await r.open(back(h));
    check("back over its own dead connection", h3.n === 1 && h2.ws.closed.code === 4000, h3);
  }
  { // the host gone: a named one, after 14 seconds
    const { r, h, g, p, q } = await party();
    await r.say(h, "drop peer 1");
    await r.leave(h);
    check("at once: still the host's", got(await r.open(back(g, 1))) === "host_wait | host 1 empty 14", got(await r.open(back(g, 1))));
    await r.wait(13e3);
    check("13 seconds: too", got(await r.open(back(g, 1))) === "host_wait | host 1 empty 1");
    await r.wait(1000);
    const n = await r.open(back(g, 1), "203.0.113.2");
    check("14: it hosts, number 2, a new ticket", n.n === 2 && n.ticket !== g.ticket && n.ticket !== h.ticket, got(n));
    check("its old place closed and free", g.ws.closed.code === 4000 && (await r.open(GUEST, "203.0.113.9")).status === 101);
    check("the others told, before peer", said(p, "host ").at(-1) === "host 2 guest" && p.all.lastIndexOf("host 2 guest") < p.all.lastIndexOf("peer"), p.all);
    check("nobody is told gone twice", said(p, "gone").length === 1, p.all);
    check("the second to try: too late", got(await r.open(back(p, 1))) === "old_host | host 2 here");
    check("nor with the new number: not named any more", got(await r.open(back(p, 2))) === "host_taken | host 2 here");
    check("the one dropped by the old host stays out", (await r.open(PEER + "&ticket=" + q.ticket)).why === "removed");
    check("the old host: refused", got(await r.open(back(h))) === "old_host | host 2 here");
    check("with a made-up number: too", got(await r.open(back(h, 7))) === "host_taken | host 2 here");
    check("without one: too", got(await r.open(back(h, 0))) === "host_taken | host 2 here");
    const lost = await r.open(back(g, 1));
    check("the new host whose welcome was lost asks again as it did: the same place", lost.n === 2 && lost.ticket === n.ticket, got(lost));
    const as = await r.open(PEER + "&ticket=" + h.ticket);
    check("the old host as a player: a new ticket", as.status === 101 && as.ticket !== h.ticket && as.word("host") === "2 same", got(as));
    await r.say(lost, "drop peer 1");
    check("dropped: with neither ticket", (await r.open(PEER + "&ticket=" + as.ticket)).why === "removed" &&
          (await r.open(PEER + "&ticket=" + h.ticket)).why === "removed");
    await r.leave(lost);
    await r.wait(60e3);
    check("nor the empty place", got(await r.open(back(h))) === "old_host | host 2 empty 0" &&
          got(await r.open(back(as, 2))) === "not_named | host 2 empty 0", got(await r.open(back(h))));
  }
  { // it leaves its own place first, then opens as the host
    const { r, h, g } = await party();
    await r.leave(h);
    await r.leave(g, 1000);
    await r.wait(15e3);
    check("a named one that left its place first", (await r.open(back(g, 1))).n === 2);
  }
  { // a name lasts eleven minutes after its place closed
    const { r, h, g, p } = await party();
    await r.leave(g, 1000);
    await r.wait(10 * 60e3);
    await r.leave(h);
    await r.wait(70e3);
    check("eleven minutes after it left: not named", got(await r.open(back(g, 1))) === "not_named | host 1 empty 0", got(await r.open(back(g, 1))));
    check("one still there: named", (await r.open(back(p, 1))).n === 2);
  }
  { // passed on
    const { r, h, g, p } = await party("");
    await r.say(h, "pass guest");
    check("a pass is for that one only", got(await r.open(back(p, 1))) === "host_taken | host 1 here");
    const n = await r.open(back(g, 1));
    check("passed: at once", n.n === 2, got(n));
    check("the old host hears it and is closed", said(h, "passed").join() === "passed 2" && h.ws.closed.code === 4004 && h.ws.closed.reason === "Passed", h.all);
    check("nobody is told gone", said(p, "gone").length === 0 && said(p, "host ").at(-1) === "host 2 guest", p.all);
    const as = await r.open("role=guest&hosts=1&ticket=" + h.ticket);
    check("it comes in as a player", as.status === 101 && as.ticket !== h.ticket, got(as));
    await r.say(n, "pass guest");
    await r.say(n, "pass");
    check("called off", got(await r.open(back(as, 2))) === "host_taken | host 2 here");
    await r.say(n, "pass guest");
    await r.wait(61e3);
    await r.play(n);
    check("over after a minute", got(await r.open(back(as, 2))) === "host_taken | host 2 here");
    await r.say(n, "pass guest");
    await r.leave(n);
    check("passed, then gone: no wait", (await r.open(back(as, 2))).n === 3);
  }
  { // a silent host
    const { r, h, g } = await party();
    await r.play(h);
    await r.wait(44e3);
    check("44 seconds of silence: a host", got(await r.open(back(g, 1))) === "host_taken | host 1 here" && said(h, "here?").length === 0);
    await r.wait(1000);
    check("45: asked", got(await r.open(back(g, 1))) === "host_taken | host 1 here" && said(h, "here?").length === 1, h.all);
    await r.wait(5000);
    await r.say(h, "here");
    await r.wait(6000);
    check("answered: it stays the host", got(await r.open(back(g, 1))) === "host_taken | host 1 here" && !h.ws.closed);
    await r.wait(40e3);
    await r.open(back(g, 1));
    await r.wait(9000);
    check("not answered for 9 seconds: still", got(await r.open(back(g, 1))) === "host_taken | host 1 here");
    await r.wait(1000);
    const n = await r.open(back(g, 1));
    check("for 10: the room goes on with the named one", n.n === 2 && h.ws.closed.code === 4000, got(n));
  }
  { // an earlier host, when nobody else took the room
    const { r, h, g, p } = await party("guest");
    await r.leave(h);
    await r.wait(15e3);
    const n = await r.open(back(g, 1));
    await r.leave(n);
    await r.wait(15e3);
    check("an earlier host waits 45 seconds", got(await r.open(back(h))) === "host_wait | host 2 empty 30", got(await r.open(back(h))));
    await r.wait(30e3);
    const o = await r.open(back(h));
    check("then it has the room again: number 3", o.n === 3 && o.ticket !== h.ticket && said(p, "host ").at(-1) === "host 3 old", got(o));
    check("asked again as it did: its welcome was lost", (await r.open(back(h, 0))).ticket === o.ticket);
    await r.say(r.sockets.at(-1) && { ws: r.sockets.at(-1) }, "succ");
    check("that ticket used up once it named its own", got(await r.open(back(h, 3))) === "host_taken | host 3 here", got(await r.open(back(h, 3))));
    check("the one between: refused while it's hosted", got(await r.open(back(n))) === "old_host | host 3 here");
  }
  { // what goes over to the next host
    const { r, h, g, p, q } = await party();
    await r.say(h, "drop peer 0 block");
    check("a blocked one isn't named any more", (await r.say(h, "succ guest peer0")).join() === "succ guest");
    await r.leave(h);
    await r.wait(15e3);
    const n = await r.open(back(g, 1));
    check("a block goes over", (await r.open(PEER, "203.0.113.3")).why === "blocked", n.n);
    check("the names don't", got(await r.open(back(q, 2))) === "host_taken | host 2 here");
    await r.leave(n);
    await r.wait(15e3);
    check("a host that named nobody, gone: nobody's but an earlier host's", got(await r.open(back(q, 2))) === "not_named | host 2 empty 0");
    const p0 = r.store.get("hosts");
    check("nothing that names anyone is kept", !JSON.stringify([...r.store]).includes("203.0.113") && p0.n === 2, p0);
    check("the attempts of the dropped", got(await r.open(back(p, 2))) === "not_named | host 2 empty 0");
  }
  { // the listing
    const r = room();
    const h = await r.open(HOST + "&list=QX9M&name=Bob&game=G8ME01&v=sync-p7&max=4");
    const g = await r.open(GUEST);
    await r.say(h, "succ guest");
    await r.leave(h);
    await r.wait(15e3);
    const n = await r.open(back(g, 1));
    check("the listing goes over", n.ws.deserializeAttachment().list?.code === "K7P2QX9M", n.ws.deserializeAttachment().list);
    await r.leave(n);
    const n2 = await r.open(back(n));
    check("a host back without one has none", n2.ws.deserializeAttachment().list === null);
  }
  { // over, and a room nobody came back to
    const { r, h, g } = await party();
    await r.say(h, "over");
    check("over: nothing kept of it", !r.store.has("hosts") && !r.store.has("seen"), [...r.store.keys()]);
    await r.leave(h, 1000);
    await r.leave(g, 1000);
    check("over: the code is anyone's", (await r.open(HOST)).n === 1);
    const t = await party();
    for (const c of [t.h, t.g, t.p, t.q]) {
      await t.r.leave(c);
    }
    await t.r.wait(10 * 60e3);
    check("ten minutes empty: not a new host's", got(await t.r.open(HOST)) === "not_named | host 1 empty 0", got(await t.r.open(HOST)));
    check("nor a 0.7.0 one's: it draws another code", (await t.r.open("role=host&framed=1&caps=1")).text === "That room has a host, who is away");
    await t.r.wait(2 * 60e3);
    check("twelve: nothing left, anyone's", t.r.store.size === 0 && (await t.r.open(HOST)).n === 1, [...t.r.store.keys()]);
  }
  { // the relay restarted under the room: no close seen, no connection left
    const { r, h, g } = await party();
    r.sockets.length = 0;
    r.sleep();
    check("a restart: the empty place is the host's first", got(await r.open(back(g, 1))) === "host_wait | host 1 empty 14");
    const h2 = await r.open(back(h));
    check("its number kept", h2.n === 1, got(h2));
    r.sockets.length = 0;
    r.sleep();
    await r.open(back(g, 1));
    await r.wait(14e3);
    check("the names too", (await r.open(back(g, 1))).n === 2);
    const f = room();
    check("a room the relay forgot: on from the host's number", (await f.open(back(h, 5))).n === 5);
  }
  { // a modified guest: every way in, at every moment, by one never named and one dropped
    const { r, h, g, p, q } = await party("guest");
    const mad = [q, p];
    const tries = async (when) => {
      for (const c of mad) {
        const queries = [];
        for (const t of [c.ticket, "ab".repeat(16), null]) {
          for (const n of [null, 1, 2, 3, 999999999, 1e12, -1, "1e3", "x"]) {
            for (const words of ["&hosts=1", "", "&hosts=0", "&hosts=1&hosts=0"]) {
              queries.push("role=host" + words + (t ? "&ticket=" + t : "") + (n !== null ? "&n=" + n : ""));
            }
          }
        }
        for (const query of queries) {
          const res = await r.open(query, "203.0.113.4");
          if (res.status === 101) {
            check(when + ": a stranger hosts by " + query, false);
            return;
          }
        }
      }
      check(when + ": no way in", true);
    };
    for (const word of ["succ peer1", "succ peer0", "pass peer1", "pass peer0", "over", "here", "drop guest", "hosting 9", "host 9 peer1", "passed 9"]) {
      for (const c of mad) {
        await r.say(c, word);
      }
    }
    check("a guest's own words change nothing", r.store.get("hosts").succ.length === 1 && r.store.get("hosts").pass === null && !g.ws.closed);
    await tries("the host there");
    await r.wait(50e3);
    await tries("the host silent");
    await r.wait(15e3);
    await tries("and not answering");
    check("nor was it closed for them", !h.ws.closed && said(h, "here?").length === 0, h.all);
    await r.say(h, "succ guest peer0");
    await r.say(h, "drop peer 0");
    await tries("one named, then dropped");
    await r.leave(h);
    await tries("the host just gone");
    await r.wait(20e3);
    await tries("20 seconds on");
    await r.wait(60e3);
    await tries("80 seconds on");
    r.sleep();
    await tries("the relay restarted");
    const n = await r.open(back(g, 1));
    check("the named one hosts all the same", n.n === 2, got(n));
    await tries("the next host there");
    check("the host's place never theirs", r.store.get("hosts").n === 2);
  }
  { // two named ones at the same moment
    const { r, h, g, p } = await party();
    await r.leave(h);
    await r.wait(20e3);
    const was = asleep;
    asleep = false;
    const both = await Promise.all([r.open(back(g, 1)), r.open(back(p, 1))]);
    asleep = was;
    const hosts = r.sockets.filter((ws) => ws.tags.includes("host") && !ws.gone && !ws.closed);
    check("two at once: one hosts", hosts.length === 1 && r.store.get("hosts").n === 2 && both.filter((c) => c.status === 409).length === 1, both.map(got));
  }
  { // 0.7.0: a room of its own is as it was, never a new word
    const r = room();
    const old = "role=host&framed=1&caps=1";
    const h = await r.open(old);
    const g = await r.open("role=guest");
    const p = await r.open(PEER);
    await r.leave(h);
    const g2 = await r.open(old + "&ticket=" + h.ticket);
    check("0.7.0's guest takes 0.7.0's room with the host's ticket, at once", g2.status === 101 && g2.ticket === h.ticket, got(g2));
    const g3 = await r.open(old + "&ticket=" + h.ticket);
    check("and passes it on so", g3.status === 101 && g2.ws.closed.code === 4000);
    check("no new word to anyone there", ![h, g, p, g2, g3].some((c) => c.all.some((m) => /^(host|hosting|succ|passed|here)/.test(m))), p.all);
    check("nothing more stored", !r.store.has("hosts"));
  }
  { // 0.7.0's room and a 0.7.1 game: the two never mix
    const r = room();
    const old = "role=host&framed=1&caps=1";
    const h = await r.open(old);
    const g = await r.open("role=guest");
    for (const query of [HOST, HOST + "&ticket=" + h.ticket, HOST + "&ticket=" + g.ticket + "&n=1"]) {
      check("a 0.7.1 game doesn't host 0.7.0's room", (await r.open(query)).why === "host_taken" && !h.ws.closed, query);
    }
    await r.leave(h);
    check("nor while its host is away", (await r.open(HOST + "&ticket=" + h.ticket)).why === "not_named" && !r.store.has("hosts"));
    const h2 = await r.open(old + "&ticket=" + h.ticket);
    check("0.7.0's host back as ever", h2.status === 101 && h2.ticket === h.ticket && g.all.at(-1) === "peer", g.all);
    await r.leave(h2);
    await r.leave(g);
    check("0.7.0's empty room: anyone's, as ever", (await r.open(old)).status === 101);
  }
  { // a game without the words in a 0.7.1 room: never named, never its host, whatever ticket it has
    const { r, h, g, p, q } = await party("guest peer0 peer1", 2);
    const x = await r.open("role=peer", "203.0.113.9");
    check("not taken into the names", (await r.say(h, "succ guest peer0 peer1")).join() === "succ guest peer0", q);
    check("nor passed to", (await r.say(h, "pass peer1")).length === 0 && r.store.get("hosts").pass === null, r.store.get("hosts"));
    const tickets = [h.ticket, g.ticket, p.ticket, x.ticket, "ab".repeat(16), null];
    const none = async (when) => {
      for (const t of tickets) {
        for (const n of ["", "&n=1", "&n=2", "&n=999999999"]) {
          for (const words of ["", "&hosts=0", "&hosts", "&hosts=true"]) {
            const res = await r.open("role=host&framed=1&caps=1" + words + (t ? "&ticket=" + t : "") + n);
            if (res.status !== 409) {
              return check(when + ": a game without the words hosts", false, [t, n, words, got(res)]);
            }
          }
        }
      }
      check(when + ": no game without the words hosts", true);
    };
    await none("the host there");
    check("and asks the host nothing", said(h, "here?").length === 0 && !h.ws.closed);
    await r.say(h, "pass guest");
    await none("a pass under way");
    await r.say(h, "pass");
    await r.wait(60e3);
    await none("the host silent");
    await r.leave(h);
    await none("the host gone");
    await r.wait(60e3);
    await none("a minute on");
    // the host's own ticket, had by somebody else, with the words: that is the one proof there is
    for (const t of [x.ticket, "ab".repeat(16), null]) {
      check("with the words, but no ticket of its own", (await r.open(HOST + (t ? "&ticket=" + t : "") + "&n=1")).why === "not_named");
    }
    check("the host itself is back at once", (await r.open(back(h))).n === 1);
  }
  { // a free code
    const { r, h, g, p, q } = await party();
    await r.say(h, "pass guest");
    await r.leave(h, 1000);
    for (const c of [g, p, q]) {
      await r.leave(c, 1000);
    }
    check("all left, a pass under way: not free", got(await r.open(HOST)) === "not_named | host 1 empty 0");
    await r.wait(61e3);
    check("the pass over: free", (await r.open(HOST)).n === 1);
    for (const [what, codes, free] of [["all left", [1000, 1000, 1000, 1000], true], ["the host dropped", [1006, 1000, 1000, 1000], false],
                                       ["the host's app went away", [1001, 1000, 1000, 1000], false],
                                       ["a named guest dropped", [1000, 1006, 1000, 1000], false],
                                       ["one never named dropped", [1000, 1000, 1000, 1006], false]]) {
      const t = await party();
      for (const [i, c] of [t.h, t.g, t.p, t.q].entries()) {
        await t.r.leave(c, codes[i]);
      }
      const res = await t.r.open(HOST);
      check("a code, " + what + ": " + (free ? "free at once" : "kept"), (res.status === 101) === free, got(res));
      if (!free) {
        await t.r.wait(12 * 60e3);
        check("a code, " + what + ": free twelve minutes on", (await t.r.open(HOST)).n === 1);
      }
    }
    const t = await party();
    await t.r.leave(t.h, 1000);
    check("the host left, players there: not free", got(await t.r.open(HOST)) === "not_named | host 1 empty 0");
    await t.r.leave(t.g, 1000);
    await t.r.leave(t.p, 1000);
    await t.r.leave(t.q, 1000);
    check("the host back in a room that was over: on from its number", (await t.r.open(back(t.h, 4))).n === 4);
    // a relay restart that left no close behind
    const u = await party();
    u.r.sockets.length = 0;
    u.r.sleep();
    check("after a restart: kept", got(await u.r.open(HOST)) === "not_named | host 1 empty 0");
    await u.r.wait(10 * 60e3);
    check("ten minutes after that: still", got(await u.r.open(HOST)) === "not_named | host 1 empty 0");
    await u.r.wait(61e3);
    check("eleven: free, not in twelve hours", (await u.r.open(HOST)).n === 1);
  }
  for (const how of ["the host and its friend dropped", "passed on as it left, its friend dropped", "its friend there two minutes more"]) {
    // the old host without its ticket, at the game's own pace (statesync_net_pc.c ROOM_BACK_*: 5 s, 30 s after 75 s, 13
    // minutes at most) and in the time its page says: 12 minutes after everyone has left (a try later at most)
    const { r, h, g } = await party("guest", 1);
    if (how.startsWith("passed")) {
      await r.say(h, "pass guest");
      await r.leave(h, 1000);
    } else {
      await r.leave(h, 1006);
    }
    const late = how.startsWith("its friend");
    if (!late) {
      await r.leave(g, 1006);
    }
    let t = 0, empty = 0, c = await r.open(HOST), asked = 1;
    while (c.status !== 101 && t < 780e3) {
      const step = t < 75e3 ? 5e3 : 30e3;
      await r.wait(step);
      t += step;
      if (late && empty === 0 && t >= 120e3) {
        await r.leave(g, 1006);
        empty = t;
      }
      c = await r.open(HOST);
      asked++;
    }
    check("the old code asked for again, " + how + ": had in time", c.status === 101 && t - empty <= 750e3 && asked < 50, [t, asked, got(c)]);
  }
  { // the new host gone before its players were linked
    const { r, h, g, p, q } = await party("guest peer0 peer1");
    await r.say(h, "pass guest");
    const n = await r.open(back(g, 1));
    const as = await r.open(GUEST + "&ticket=" + h.ticket);
    await r.say(n, "drop peer 1");
    await r.leave(n);
    check("its own old ticket, asked again: its place", (await r.open(back(g, 1))).n === 2);
    await r.leave({ ws: r.sockets.at(-1) });
    await r.wait(15e3);
    check("the earlier host, its ticket used up: 45 seconds, whatever its number", got(await r.open(back(h))) === "host_wait | host 2 empty 30");
    check("one the new host dropped: not", got(await r.open(back(q, 2))) === "not_named | host 2 empty 0");
    const third = await r.open(back(p, 2));
    check("one the old host had named: it hosts", third.n === 3, got(third));
    check("and the one before it has no name of its own left", !r.store.get("hosts").succ.some((e) => e.t === g.ticket || e.t === p.ticket));
    await r.leave(third);
    await r.wait(46e3);
    const o = await r.open(back(h));
    check("that one gone too: the earlier host after 45 seconds", o.n === 4 && as.ws.closed.code === 4000, got(o));
    await r.say(o, "succ");
    await r.leave(o);
    await r.wait(60e3);
    check("a host that named nobody: the old names are over", got(await r.open(back(q, 4))) === "not_named | host 4 empty 0");
  }
  { // the same, but the earlier host was dropped as a player
    const { r, h, g } = await party();
    await r.say(h, "pass guest");
    const n = await r.open(back(g, 1));
    await r.open(GUEST + "&ticket=" + h.ticket);
    await r.say(n, "drop guest");
    await r.leave(n);
    await r.wait(60e3);
    check("an earlier host the new one dropped: never", got(await r.open(back(h))) === "old_host | host 2 empty 0", got(await r.open(back(h))));
  }
  { // what it costs: a room's evening
    const r = room();
    const h = await r.open(HOST);
    const [w0, l0] = [r.writes, r.lobby];
    const g = await r.open(GUEST);
    await r.say(h, "succ guest");
    const [w1, l1] = [r.writes, r.lobby];
    check("a guest and its name: one row and no request more than before (two)", w1 - w0 <= 2 && l1 - l0 === 2, [w1 - w0, l1 - l0]);
    await r.leave(h);
    await r.open(back(h));
    check("a host's drop and return: two rows more, no request", r.writes - w1 <= 5 && r.lobby - l1 === 3, [r.writes - w1, r.lobby - l1]);
    check("still in the room", !g.ws.closed);
  }
}

await all();
asleep = true;
await all();
console.log("hosts: " + passed + " checks passed" + (failed ? ", " + failed + " FAILED" : ""));
process.exit(failed ? 1 : 0);
