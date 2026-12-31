// The relay's lockout Bingo rooms (src/index.js's Bingo class): the first player's card is the room's, a square is its
// first claimer's, and a claim asked with another card's seed (a player who joins with a card of their own in play) is
// for that card: not taken. Against a mock of the Durable Object runtime, run by run_compat.sh before every deploy:
//
//   node bingo.mjs ../src/index.js     (exit 0 and "bingo: N checks passed")
import { pathToFileURL } from "node:url";

class MockResponse {
  constructor(body, init = {}) {
    this.status = init.status ?? 200;
    this.headers = new Headers(init.headers ?? {});
    this.body = body;
  }
}
globalThis.Response = MockResponse;

function storage() {
  const m = new Map();
  return {
    async get(k) {
      return m.get(k);
    },
    async put(k, v) {
      m.set(k, structuredClone(v));
    },
    async deleteAll() {
      m.clear();
    },
    async setAlarm() {},
  };
}

const mod = await import(pathToFileURL(process.argv[2] || new URL("../src/index.js", import.meta.url).pathname).href);
let failed = 0;
let passed = 0;
function check(what, ok, got) {
  if (ok) {
    passed++;
  } else {
    failed++;
    console.log("FAIL " + what + ": " + JSON.stringify(got));
  }
}

const bingo = new mod.Bingo({ id: { toString: () => "bingo-1" }, storage: storage() }, {});
async function ask(name, seed, claim) {
  const res = await bingo.fetch(new Request("https://relay/bingo/7K3QRXYM?name=" + name + "&seed=" + seed +
                                            (claim ? "&claim=" + claim : "")));
  return String(res.body).trim().split("\n");
}
const claims = (lines) => lines.filter((l) => l.startsWith("claim ")).sort().join(",");

let r = await ask("Mario", "PARTY-1");
check("the first player's card is the room's", r[0] === "bingo PARTY-1" && r[1] === "you 0" && claims(r) === "", r);
r = await ask("Mario", "PARTY-1", "4");
check("a square claimed", claims(r) === "claim 4 0", r);
r = await ask("Luigi", "OLDCARD", "3,4,7,12");
check("another card in play: the room's comes", r[0] === "bingo PARTY-1" && r[1] === "you 1", r);
check("another card's squares aren't claimed on the room's", claims(r) === "claim 4 0", r);
r = await ask("Luigi", "party-1", "4,7");
check("then on the room's card: the free one is his, Mario's stays", claims(r) === "claim 4 0,claim 7 1", r);
r = await ask("Mario", "PARTY-1", "7");
check("and stays his", claims(r) === "claim 4 0,claim 7 1", r);

if (failed) {
  console.log("bingo: " + failed + " checks FAILED");
  process.exit(1);
}
console.log("bingo: " + passed + " checks passed");
