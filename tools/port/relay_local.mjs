// relay_local.mjs: the test runs' own relay (testpass.py local_relay_url): the Worker's file as it is, on this
// computer, its Durable Objects' storage kept in memory. `wrangler dev` keeps it in SQLite files the relay's process
// writes as it goes: with the disk busy (a build's link, 30 ms a write) those writes froze the whole relay, every
// room at once, for seconds, and the games' links went "quiet". wrangler has no switch for it; miniflare, which it
// runs on, has. The live relay keeps no files of its own.
//   node relay_local.mjs MINIFLARE_DIR PORT WORKER_JS WRANGLER_TOML [NAME:VALUE ...]
// The faster route (docs/ONLINE_RELAY.md, "Testing on this computer"): FAKE_TURN:HOST:PORT:USER:PASSWORD gives it a
// made-up Cloudflare (port/relay/test/fake_cloudflare.mjs) whose credentials are for that TURN server, one on this
// computer (`ice_tool turn`); FAKE_TURN_MINT, FAKE_TURN_USAGE and FAKE_TURN_REVOKE:refuse|hang|garble make it fail.
import fs from "node:fs";
import { createRequire } from "node:module";
import path from "node:path";

const [dir, port, script, toml, ...vars] = process.argv.slice(2);
const { Miniflare, Log, LogLevel, convertV4MiniflareOptions } = createRequire(import.meta.url)(dir);
const bindings = Object.fromEntries(vars.map((v) => [v.slice(0, v.indexOf(":")), v.slice(v.indexOf(":") + 1)]));
if (bindings.FAKE_TURN) {
  const { FAKE, FakeCloudflare, fakeServer } = await import(new URL("../../port/relay/test/fake_cloudflare.mjs", import.meta.url));
  const [host, turnPort, user, ...pass] = bindings.FAKE_TURN.split(":");
  const fake = new FakeCloudflare({ fixed: { url: host + ":" + turnPort, user, pass: pass.join(":") } });
  for (const what of ["mint", "usage", "revoke"]) {
    fake[what] = bindings["FAKE_TURN_" + what.toUpperCase()] || "ok";
  }
  Object.assign(bindings, FAKE, { RELAY_TURN_TEST_API: await fakeServer(fake) });
}
const conf = fs.readFileSync(toml, "utf8").replace(/^\s*#.*$/gm, "");
const objects = {};
// (evicted, an object in memory would forget what the live one has in its storage)
for (const m of conf.matchAll(/\[\[durable_objects\.bindings\]\]\s*name = "(\w+)"\s*class_name = "(\w+)"/g)) {
  objects[m[1]] = { className: m[2], useSQLite: true, unsafePreventEviction: true };
}
const mf = new Miniflare(convertV4MiniflareOptions({
  host: "127.0.0.1",
  port: Number(port),
  log: new Log(LogLevel.INFO),
  unsafeLocalExplorer: false,
  workers: [{
    name: "papercut-relay",
    modulesRoot: path.dirname(script),
    modules: [{ type: "ESModule", path: script }],
    compatibilityDate: conf.match(/^compatibility_date = "([\d-]+)"/m)[1],
    durableObjects: objects,
    bindings,
    cacheAPI: false,
    stripCfConnectingIp: false,
    unsafeEphemeralDurableObjects: true,
  }],
}));
await mf.ready;
console.log("relay_local: ready on " + port + ", " + Object.keys(objects).length + " kinds of object, storage in memory");
