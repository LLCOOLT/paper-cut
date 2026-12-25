// A made-up Cloudflare Realtime for the tests: the requests the relay's Turn class makes (a new credential, its end, the
// usage read), as https://developers.cloudflare.com/realtime/turn/ describes them (read 2026-12-23), and the account's
// use of its free day (names as people's own usage monitors read them: not checked against a real account), on this
// computer only. turn.mjs puts it in place of fetch; relay_local.mjs serves it on 127.0.0.1 (fakeServer). Everything a
// real one may do badly can be asked for: refuse, hang, garble, usage late, a revoke that doesn't end what is moving.
import http from "node:http";

export const FAKE = { TURN_KEY_ID: "fakekey0fakekey0fakekey0fakekey0", TURN_KEY_TOKEN: "k1FAKE-key-token-never-real",
                      TURN_ACCOUNT_ID: "0123456789abcdef0123456789abcdef", TURN_USAGE_TOKEN: "FAKE-usage-token-never-real" };

export class FakeCloudflare {
  constructor(options = {}) {
    this.creds = new Map(); // user -> { id, pass, from, until, revoked }
    this.moved = [];        // { at, id, bytes }
    this.calls = { mint: 0, revoke: 0, usage: 0, account: 0 };
    this.mint = this.revoke = this.usage = this.account = "ok"; // or "refuse", "hang", "garble"
    // what the account used of its day: Durable Object requests by type, rows, seconds running, Worker requests
    this.day = () => ({ http: 0, hibernation: 0, alarm: 0, read: 0, written: 0, seconds: 0, front: 0 });
    this.lagMs = 30e3;      // usage shown this late
    this.revokeMs = 0;      // a revoke ends what's moving after this long (Infinity: never)
    this.fixed = null;      // { user, pass, url }: every credential this one (a TURN server of the test's own)
    this.problems = [];
    Object.assign(this, options);
  }

  // bytes a credential's connections were sent, now: counted (and billed) only while Cloudflare lets them
  move(user, bytes) {
    const c = this.creds.get(user);
    const now = Date.now();
    if (c && now < c.until && !(c.revoked !== null && now >= c.revoked + this.revokeMs)) {
      this.moved.push({ at: now, id: c.id, bytes });
      return true;
    }
    return false;
  }

  total(from = 0, to = Infinity) {
    return this.moved.reduce((n, m) => n + (m.at >= from && m.at < to ? m.bytes : 0), 0);
  }

  // [status, body (null: none)]
  async answer(url, method, headers, body) {
    const mint = url.match(/\/v1\/turn\/keys\/([^/]+)\/credentials\/generate-ice-servers$/);
    const revoke = url.match(/\/v1\/turn\/keys\/([^/]+)\/credentials\/([^/]+)\/revoke$/);
    const what = mint ? "mint" : revoke ? "revoke" : /\/graphql$/.test(url) ? "usage" : null;
    if (!what || method !== "POST") {
      this.problems.push("a request nobody should make: " + method + " " + url.replace(/credentials\/.*/, "..."));
      return [404, "{}"];
    }
    const account = what === "usage" && /durableObjects/.test(body);
    this.calls[account ? "account" : what]++;
    const how = this[account ? "account" : what];
    if (how === "hang") {
      return new Promise(() => {});
    }
    if (how === "refuse") {
      return [what === "usage" ? 403 : 500, "{\"errors\":[{\"message\":\"no\"}]}"];
    }
    if (how === "garble") {
      return [what === "revoke" ? 500 : what === "mint" ? 201 : 200, "<html>\"iceServers\""];
    }
    const token = what === "usage" ? FAKE.TURN_USAGE_TOKEN : FAKE.TURN_KEY_TOKEN;
    if (headers.authorization !== "Bearer " + token || (what !== "usage" && (mint || revoke)[1] !== FAKE.TURN_KEY_ID)) {
      this.problems.push(what + ": the wrong key");
      return [401, "{}"];
    }
    const now = Date.now();
    if (what === "revoke") {
      const c = this.creds.get(decodeURIComponent(revoke[2]));
      if (!c) {
        this.problems.push("revoke: a name never given");
        return [404, "{}"];
      }
      c.revoked = c.revoked === null ? now : c.revoked;
      return [204, null];
    }
    if (what === "mint") {
      const { ttl, customIdentifier } = JSON.parse(body);
      if (!Number.isInteger(ttl) || ttl < 60 || ttl > 172800 || typeof customIdentifier !== "string" || customIdentifier.length > 64) {
        this.problems.push("mint: a bad ask");
        return [400, "{}"];
      }
      const n = this.creds.size;
      // (its longest: 126 characters, with ones that must be escaped in an address)
      const user = this.fixed ? this.fixed.user : ("fakeuser/" + n + "+" + customIdentifier.split("").reverse().join("") + ":").padEnd(126, "u=");
      const pass = this.fixed ? this.fixed.pass : ("fakepass" + n + "-").padEnd(64, "p");
      this.creds.set(user, { id: customIdentifier, pass, from: now, until: now + ttl * 1000, revoked: null });
      const host = this.fixed ? this.fixed.url : "turn.cloudflare.com:3478";
      return [201, JSON.stringify({ iceServers: [
        { urls: ["stun:stun.cloudflare.com:3478", "stun:stun.cloudflare.com:443"] },
        { urls: [`turn:${host}?transport=udp`, "turn:turn.cloudflare.com:3478?transport=tcp", "turns:turn.cloudflare.com:5349?transport=tcp",
                 "turn:turn.cloudflare.com:443?transport=udp"], username: user, credential: pass }] })];
    }
    const { query } = JSON.parse(body);
    if (account) {
      const day = new Date(now).toISOString().slice(0, 10);
      if (!query.includes(`accountTag:"${FAKE.TURN_ACCOUNT_ID}"`) || !query.includes(`date_geq:"${day}"`) ||
          !query.includes(`datetime_geq:"${day}T00:00:00Z"`) || query.split("{").length !== query.split("}").length) {
        return [200, JSON.stringify({ data: null, errors: [{ message: "not a query" }] })];
      }
      const d = this.day();
      return [200, JSON.stringify({ errors: null, data: { viewer: { accounts: [{
        asked: ["http", "hibernation", "alarm"].map((type) => ({ dimensions: { type }, sum: { requests: d[type] } })),
        work: [{ sum: { rowsRead: d.read, rowsWritten: d.written, activeTime: d.seconds * 1e6 } }],
        front: [{ sum: { requests: d.front } }] }] } } })];
    }
    const from = query.match(/date_geq:"(\d{4}-\d\d-\d\d)"/);
    const to = query.match(/date_leq:"(\d{4}-\d\d-\d\d)"/);
    if (!query.includes(`accountTag:"${FAKE.TURN_ACCOUNT_ID}"`) || !from || !to) {
      return [200, JSON.stringify({ data: null, errors: [{ message: "not a query" }] })];
    }
    const seen = this.moved.filter((m) => m.at <= now - this.lagMs && m.at >= Date.parse(from[1]) && m.at < Date.parse(to[1]) + 86400e3);
    const by = (key) => {
      const all = new Map();
      for (const m of seen) {
        all.set(key(m), (all.get(key(m)) || 0) + m.bytes);
      }
      return [...all];
    };
    const hours = by((m) => new Date(Math.floor(m.at / 3600e3) * 3600e3).toISOString().replace(".000", ""));
    const top = by((m) => m.id).sort((a, b) => b[1] - a[1]).slice(0, 200);
    return [200, JSON.stringify({ errors: null, data: { viewer: { accounts: [{
      hours: hours.map(([h, n]) => ({ dimensions: { datetimeHour: h }, sum: { egressBytes: n } })),
      top: top.map(([id, n]) => ({ dimensions: { customIdentifier: id }, sum: { egressBytes: n } })) }] } } })];
  }

  // in place of fetch: Cloudflare's two addresses alone
  async fetch(url, init = {}) {
    if (!/^https:\/\/(rtc\.live|api)\.cloudflare\.com\//.test(url)) {
      this.problems.push("a request to somewhere else");
    }
    const [status, body] = await this.answer(String(url), init.method || "GET", init.headers || {}, init.body);
    return { status, ok: status >= 200 && status < 300, json: async () => JSON.parse(body) };
  }
}

// the same over HTTP on 127.0.0.1: its address
export async function fakeServer(fake) {
  const server = http.createServer((req, res) => {
    let body = "";
    req.on("data", (d) => (body += d));
    req.on("end", async () => {
      const [status, text] = await fake.answer(req.url, req.method, req.headers, body);
      res.writeHead(status, { "content-type": "application/json" });
      res.end(text ?? undefined);
    });
  });
  await new Promise((up) => server.listen(0, "127.0.0.1", up));
  return "http://127.0.0.1:" + server.address().port;
}
