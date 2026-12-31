// Paper Cut's online relay: one room per code, two players in it, each one's
// bytes passed to the other unchanged (port/src/common/online_net_pc.c's
// stream), up to MAX_SEATS more players (players 3 and 4: "seats") and up to
// MAX_WATCHERS watching. A Cloudflare Worker and a Durable Object per room, on
// the free plan (docs/ONLINE_RELAY.md):
// - the WebSocket hibernation API: a room waiting for its guest costs nothing;
// - only incoming messages count (20 to 1), and the games batch their input;
// - the games try a direct connection first, from the addresses passed here,
//   and leave the relay when it works;
// - a watcher costs the host's one message every 30 frames, however many
//   watch: the relay copies it to each of them (messages out are free).
//
//   GET /room/<CODE>?role=host|guest|seat|watch[&ticket=<T>]  (a WebSocket upgrade)
//       a host's, to list its room: &list=<SECRET>&name=<NAME>&game=<ID>&v=<VERSION>[&max=<2-4>]
//       a 0.5.1 host's: &caps=1 (one message for all its players, SPLIT; told "busy" when the day is mostly used)
//   GET /rooms?game=<ID>&v=<VERSION>  the room list (text, below)
//   GET /budget                       the relay's day so far, as the rooms count it (Lobby.prototype.day)
//   GET /health, /health.json         how online play went, a block a UTC day for 14 days: counts only (HEALTH_GROUPS)
//   GET|POST /notes?area=<AAA>         paper notes (the Notes class, at the end)
//   GET|POST /echoes?area=<AAA>        paper echoes (0.6.0: the Echoes class, after Notes)
//   GET|POST /board, GET /replay, POST /check ?board=&game=&v=
//                                      leaderboards (the Board class, at the end; board=rogue-<CODE>: the
//                                      roguelike's, the deepest floor then the fastest)
//   GET /bingo/<ROOM>?...  a lockout bingo room (the Bingo class, at the end)
//   GET /daily/<YYYYMMDD>[?...]  a day's results board (the Daily class, at the end)
//   GET /raid/<WEEK>[?...]       a week's raid boss and its clears (the Raid class, at the end)
//   GET /hub/<PLACE><SHARD>?hp=<P>&name=<NAME>  a hub lobby (0.6.0, a WebSocket upgrade: the Hub class)
//   POST /mail?to=<ADDRESS>                      letters from friends (0.6.0: the Mail class, at the end)
//   GET /turn                         the faster route's day: is it on, GB used and left (0.7.1: the Turn class, at the end)
//
// The room list (the Start menu's Online tab, "List my room"): a host can ask
// for its room to be listed, open to anyone; it gives the relay its code's
// secret half for that (the listing is how others join it), and how many may
// play (max, 2 when it doesn't say). A listed room is shown while its host is
// there and its places aren't all taken (host, guest and seats); the host says "list"
// (text) every 10 minutes, and a listing not refreshed for LIST_TTL_MS is
// dropped. Every room also tells the Lobby (one Durable Object) how many are
// in it, for the list's "players online": no code or address, for a room
// that isn't listed. The list is fetched when a player opens it or asks
// again, never polled:
//
//   rooms <PLAYERS ONLINE>
//   <CODE> <PLAYING>/<MAX> <NAME, percent-encoded>     (each listed room, newest first: "1/4")
//
// Text messages from the relay, never forwarded: "you <address>" (the
// player's public address, as Cloudflare sees it), "peer" (the other player
// is in the room), "gone" (they left), "ticket <T>" (this connection's place:
// given back after a drop, the relay lets the new connection take it, closing
// the old one it may still think is there), "watch <N>" (to the host: how
// many watch), "seatgone <N>" (to the host: the seat in place N left),
// "peer <N>" / "peergone <N>" (to the host: the peer in place N came, left;
// a peer is told "peer" when the host's there, "gone" when it leaves). Binary
// messages are the games' own: the host's that start with four 0xFF bytes go,
// without them, to the watchers and the seats; its others, to the guest; the
// guest's, to the host; a seat's, to the host wrapped as one of the stream's
// messages (its length, the type 0xF0, the seat's place, the seat's message);
// a watcher's, nowhere.
//
// Guards (0.5.1), so one script can't squat rooms or spend the free day for everyone:
// - the Worker counts each address's room connections (ROOM_OPENS_A_MINUTE) and other requests
//   (REQUESTS_A_MINUTE) before any Durable Object is asked (each would be billed): past it, 403
//   "slow: ..." (not "busy", the day nearly used: below). With a rate limit binding (ROOM_LIMIT, HTTP_LIMIT in wrangler.toml) it's that,
//   else a best-effort count in this isolate's memory; either by the salted hash (shareKey), never the address.
//   Requests without CF-Connecting-IP (tests)
//   aren't counted.
// - a connection that sends more than FLOOD_MESSAGES messages (or FLOOD_BYTES) a second on average, past a burst of
//   FLOOD_BURST_SECONDS seconds of that (a backlog held up on the way, coming in at once), is closed (1008 "Too
//   fast"); the games send far fewer. It is counted with the day's meter (Room.count).
// - the host may take a game out of its place (text, ignored by older relays): "drop guest" or
//   "drop peer <N>" (a player it removed): that connection closed (4001 "Removed") and its ticket
//   refused for the room's life (403 "removed: ..."); with " block" after it (a game that held the
//   place without ever agreeing the key: a squatter), closed 4002 "No key" and its address refused
//   for BLOCK_MS (403 "blocked: ..."), its ticket not. Either way the host is told "gone" /
//   "peergone <N>" as for a leave.
// - fair shares (0.7.1): the Lobby counts what each network (an address; an IPv6 one's first 56 bits) spent of
//   the day, from what the rooms and the Worker tell it anyway (SHARES). Past its share, a network gets no new
//   rooms, no new joins and nothing more over HTTPS until midnight UTC (429 "today"). A player already in a room
//   plays on, and comes back after a drop: many players share one address, and the day's last part (from
//   FULL_AT, when new rooms stop for everyone) is kept for them. A playing connection is closed only for what
//   no game does (the flood cap, PACE, LONE_PACE), for what its network does to everyone else's day (FAST_FROM: its
//   newest rooms; HARD_SHARE: all) and when the day itself is over, with "ends <MINUTES>" said to its room before.
// - wrong room codes are counted by network (GUESSES_AN_HOUR different ones), so rooms can't be searched for.
// - the host's first connection makes the room's Durable Object near it (a location hint from
//   Cloudflare's idea of where the host is); a 0.5.0+ host (&framed=1) is told "where <COLO> <HINT>"
//   (its edge and the hint asked for: for the operator's checks, only logged).

const CODE = /^[0-9A-Z]{4,8}$/;
const TICKET = /^[0-9a-f]{32}$/;
const MAX_MESSAGE = 1 << 20;        // the host's setup (settings and memory card) is the largest
const ROOM_LIFETIME_MS = 6 * 3600e3; // a room's listing and count let go this long after its last report
const MAX_WATCHERS = 4;
const MAX_SEATS = 2;           // players 3 and 4
const FROM_SEAT = 0xf0;        // the stream's message type a seat's message comes to the host in
// "Sync what matters" online (each player their own game: players 3 and 4 as "peers"): a peer's
// messages come to the host wrapped as one of the stream's (its length, FROM_PEER, the peer's
// place, the message); the host's that start with TO_PEER and a place go, without those two
// bytes, to that peer alone. Peers take their place again after a drop (tickets), as the guest.
const MAX_PEERS = 2;
const FROM_PEER = 0xf1;
const TO_PEER = 0xfe;
// A 0.5.0 host asks (&framed=1) for the guest's messages wrapped too, as one of the stream's messages
// of type FROM_GUEST (its length, 0xF2, the message): every message to that host is then framed by the
// relay, so no player's bytes can pass for another player's frames. The host is told "framed". A
// framed message (a peer's, or a framed host's guest's) is at most MAX_FRAMED bytes (the host's
// receive buffer, 1 MB, holds it with the relay's wrapping): a longer one closes its sender (1009).
const FROM_GUEST = 0xf2;
const MAX_FRAMED = (1 << 20) - 64;
// A 0.5.1 host asks (&caps=1) for one message for all its players: it's told "caps split", then may send
// SPLIT four times followed by parts [u8 place: 0xFF the guest, 0..MAX_PEERS-1 a peer][u32 length LE]
// [bytes], each part sent on exactly as that host's own message to that player would be (the guest's as it
// is, a peer's as a TO_PEER one's body). A room's day is charged once for the lot instead of once a player.
// No stream message starts with SPLIT (as a length it's over MAX_MESSAGE). A part out of bounds, or for no
// place, closes the host (1007) and nothing of that message goes.
const SPLIT = 0xfd;
// The relay's day (Workers Free: 100,000 Durable Object requests, an incoming WebSocket message a twentieth
// of one, a connection one; and 100,000 storage rows written, which count here as a request each: ROW_UNITS): each Room counts what comes in (in twentieths: "units") on its connections'
// attachments and adds it to the Lobby's count for the day (UTC) every METER_EVERY messages on a connection
// and as it closes. GET /budget answers "budget <requests> <limit>" (rooms and their connections, and the
// Lobby's own counting; paper notes, boards and bingo are left out: they're few). A new 0.5.1 host
// (&caps=1) is told "busy" past BUSY_AT of the limit (one playing already, as the day gets there), and any new
// host is turned away past FULL_AT (429, as Cloudflare's own limit says it), so rooms playing finish: a host is
// one of those only with a ticket its room gave (Room.knownTicket), whatever its release. At the limit itself every
// room is closed (Room.heed): on a paid plan nothing else would stop the count. Its players are told "ends <N>"
// first, about N minutes before (WARN_MINUTES at most; twice), as the last minutes' pace says.
// A connection's first counts come sooner (FIRST_METER messages, then each time it has half as many again as were
// told): connections opened and left with their messages untold can't hide much.
const METER_EVERY = 2000;
const METER_NEAR = 1000;  // (once the day is BUSY_AT used: less is on its way when it ends)
const FIRST_METER = 100;
const BUSY_AT = 0.75;
const FULL_AT = 0.85;
const WARN_MINUTES = 15;
// What Workers Free gives an account a day (UTC), each a wall of its own: past any of them Cloudflare may refuse whatever
// a Durable Object does, alarms too (developers.cloudflare.com/durable-objects/platform/pricing, read 2026-12-23)
const FREE_DAY = 100000;       // Durable Object requests; as many storage rows written; as many Worker requests
const FREE_READS = 5e6;        // storage rows read
const FREE_SECONDS = 104000;   // a Durable Object's running time (13,000 GB-s at 128 MB)
// The part of the free day the relay never uses for play: it closes at FREE_DAY less this. It's for the watch on TURN's
// bill (the Turn class: 1 request and 2 rows a minute, 1,440 and 2,880 from midnight to midnight, and 500 rows to end a
// hundred credentials) and for what is only counted late or never: messages not told yet, games told the day is over
// (docs/ONLINE_RELAY.md, "What the free plan holds", has the sum)
const BRAKE_PART = 10000;
const DAY_REQUESTS = FREE_DAY; // (env.RELAY_DAY_REQUESTS: another limit; over FREE_DAY it's Workers Paid, all of it used)
// The day's meter counts requests and rows written together, in units (twentieths): each has the same wall, so the sum
// stays under both. Fifty rows read count as one too
const ROW_UNITS = 20;
const READ_UNITS = 20 / 50;
const DAYS_KEPT = 14;          // the days' counts kept, for "busiest" on /budget and /health
// What a room connection costs besides its messages, in units: itself, the report as it comes and as it goes, a
// look at the day, the count as it closes, the alarm after it, and their storage writes
const OPEN_UNITS = 200;
// SHARES: "n<hash>", a network -> [its units today, its joins' advance] ("u:<day>:<key>" in the Lobby, gone the
// next day). It may use NEW_SHARE of what the others left of the day before it's refused new rooms and joins
// ("soft"), and never less than the floors (a small day's: a fifth of it at most). A new join counts JOIN_ADVANCE
// toward that at once, about 20 minutes of play, so a network can't open any number of rooms before one is counted.
const NEW_SHARE = 0.25;
const NEW_FLOOR = 0.04;
const NEW_FLOOR_UNITS = 4000 * 20;
const JOIN_ADVANCE = 400 * 20;
// ("hard") more requests in a day than any home, school or phone network makes by playing: about 110 player-hours
// at 0.7.0's busiest; and never more than HARD_SHARE of the day, so that one network can't close the relay for the
// others (the free plan's: 54,000, about 17 hours of a two-player room). Its rooms are closed then, until midnight UTC
const ABUSE_REQUESTS = 250000;
const HARD_SHARE = 0.6;
// ("fast") a network that used FAST_FROM of the day may go on using it at a pace that takes FAST_TENS times ten minutes
// for all of it (the free plan's: 3,750 requests in ten minutes, 125 messages a second: seven rooms of two, or two of
// four). Over that, its newest rooms are closed until the rest fit (Lobby.hurried). FAST_ROOMS: watched of one network
const FAST_FROM = 0.1;
const FAST_TENS = 24;
const FAST_MS = 10 * 60e3;
const FAST_ROOMS = 300;
const SHARE_KEY = /^n[0-9a-f]{16}$/;
const SHARE_KEYS = 200;           // counted from one message at most
// the Worker's own counts (the requests it passed on), told the Lobby this often: units, or time
const OWED_UNITS = 40 * 20;
const OWED_MS = 10 * 60e3;
const OWED_FRONT = 500;           // or so many requests at the front door, refused ones too (a Worker request each)
// different room codes nobody hosts (or that have a host, asked for as one) a network may try in an hour. Asking
// again for the same one, as a game waiting for its host does, counts once
const GUESSES_AN_HOUR = 60;
const GUESSES_TOLD = 10;          // (told the Lobby each so many)
const ROLES = ["host", "guest", "seat", "watch", "peer"];
const SECRET = /^[0-9A-Z]{4}$/;
const GAME = /^[0-9A-Z]{6}$/;
const VERSION = /^[0-9A-Za-z.+-]{1,24}$/;
const LIST_TTL_MS = 20 * 60e3; // a listing the host hasn't refreshed (it does every 10 minutes)
const MAX_LISTED = 40;         // shown in the list at most
const MAX_NAME = 24;
const MAX_URL = 2048;          // a request's address, query and all
const MAX_POST = 256;          // a text request's body (notes, checks)
// the guards (above)
const ROOM_OPENS_A_MINUTE = 30;   // an address's room connections (a game reconnecting: a few)
const REQUESTS_A_MINUTE = 120;    // an address's other requests (notes, boards, bingo, the list)
const BODY_MS = 60e3;             // a request's body all here by then
const LIMIT_KEYS = 5000;          // addresses counted in an isolate's memory at most
const FLOOD_MESSAGES = 100;       // a second, from one connection (a game: about 20; a host: this for each player)
const FLOOD_WALK = 20;            // a hub walker's (its game sends 4 a second at most)
// for longer: 60 a second, one a frame, which no game sends more than (0.7.0's busiest: 20), over by ten minutes
// of it in all (100 a second: 15 minutes). A host that sends each player's on its own: this for each
const PACE = 60;
const PACE_SECONDS = 600;
// with nobody there to get them (a host alone in its room; a watcher's, which go nowhere): this many a second, over by
// LONE_SPARE at most. A game whose friend dropped sends 20 a second at most, for the ten minutes it waits
const LONE_PACE = 10;
const LONE_SPARE = 9000;
const LIST_GAP_MS = 60e3;         // a listing's refresh ("list") heard this often at most (games: every 10 minutes)
const LISTED_EACH = 4;            // rooms one network has in the list at once
const FLOOD_BYTES = 4 << 20;
const FLOOD_BURST_SECONDS = 20;  // a burst over the cap taken (a held-up backlog coming in at once), in seconds of it
const BLOCK_MS = 5 * 60e3;        // a blocked squatter's address refused this long
const MAX_REFUSED = 32;           // tickets and addresses a host's room refuses, kept at most
// Who hosts (0.7.1; docs/ONLINE_RELAY.md, "Who hosts a room", has every word and rule): for games that add &hosts=1 to
// their address, never said to others. A room such a game opened has its hosts counted (N, from 1: one more for each other
// game that takes the place) and lets in only its host, back with its ticket, or a place that host named.
const HOST_WORDS = /^(succ|pass)((?: (?:guest|peer[01]))*)$/;
const PASS_MS = 60e3;
const HOST_KEEP_MS = 14000;   // the empty place is the host's alone this long
const HOST_SILENT_MS = 45000; // a host silent so long is asked "here?" as a named place comes
const HERE_MS = 10000;        // and has so long to answer
const OLD_HOST_MS = 45000;    // an empty place nobody named has taken: an earlier host's then
const HOSTS_WERE = 8;         // the earlier hosts' tickets kept (they come back as players)
const OUT_KEPT = 64;          // the tickets the hosts dropped
const DROP = /^drop (guest|peer ([0-9]))( block)?$/;
const WHERE = /^[A-Z]{3} [a-z]{2,4}$/;

// --- the relay's health (0.5.1): how online play goes, per UTC day, counts only ---
//
// GET /health (text) and /health.json: for each of the last HEALTH_DAYS days, how many rooms opened (and of
// which kind), joins by role, refusals by reason, reconnects and how they went, how connections ended, how long
// player connections and rooms lasted, the day's peak players and rooms online, guards fired and errors caught.
// Plain counts kept by the Lobby ("h:<YYYY-MM-DD>"): never a room code, name, address, ticket or anything per
// player. Each Room keeps its counts in memory and hands them to the Lobby with the report it sends anyway
// (Room.report: a join, a leave, a listing's refresh); counts with nothing to ride on (a refusal in a room with
// nobody in it, a guard firing mid-game) go on their own at most once a minute a room (POST /count, a request
// counted in the day's meter). The Worker's own (refusals at the front door, its errors) ride on its next
// request to a Room or the Lobby (the X-Papercut-Counts header, set only by the Worker).
const HEALTH_DAYS = 14;
const HEALTH_FLUSH_MS = 60e3;
const COUNTS_HEADER = "X-Papercut-Counts";
const SPANS = ["0_1m", "1_5m", "5_15m", "15_60m", "1_3h", "3h_plus"];
const SPAN_NAMES = ["<1 min", "1-5 min", "5-15 min", "15-60 min", "1-3 h", ">3 h"];
const HEALTH_GROUPS = {
  rooms: ["opened", "listed", "private", "sync", "lockstep", "split"],
  join: ["host", "guest", "seat", "peer", "watch"],
  refused: ["no_host", "host_taken", "full", "watch_full", "today", "removed", "blocked", "slow_room", "bad_code",
            "bad_role", "not_websocket", "old_host", "not_named", "host_wait"],
  resume: ["asked", "ok", "took_over", "expired", "refused"],
  end: ["clean", "away", "dropped", "replaced", "removed", "blocked", "flood", "too_long", "bad_split", "day_cut",
        "other"],
  session: SPANS,
  life: SPANS,
  // (0.7.1) day_cut: a connection closed as the day ended (or for its network: HARD_SHARE, FAST_FROM); share: a request refused for its
  // network's share of the day; guesses: one refused for its network's wrong room codes
  guard: ["slow_http", "flood", "too_long", "bad_split", "drop", "drop_block", "busy_told", "day_cut", "share",
          "guesses"],
  error: ["worker", "room_open", "room_message", "room_close", "lobby"],
  // (0.7.0) what the games say happened in the room, one word of text each ("note <WORD>", PLAY_NOTE): the shared
  // battles started and how they ended, the refusals a hello made between the games (the relay never sees those:
  // the link is sealed) and a guest's leave. Only counts: no code, name or player.
  play: ["battle_start", "battle_end", "battle_fled", "battle_watch", "battle_alone", "refused_version",
         "refused_disc", "refused_mods", "refused_pm64", "guest_left"],
  // (the next release) why a guest's game left the room by itself ("note left_<WHY>", with its "note guest_left"):
  // the files' kinds differ (file), a solo-only mode here (solo_only), the host's mode an experimental one that is
  // off here (lab_off), the host gone (host_gone), the code's second half wrong (bad_key)
  left: ["file", "solo_only", "lab_off", "host_gone", "bad_key"],
  // (0.7.0) why rooms end: how the host's connection ended (the room is over once the host is gone for good)
  room_end: ["host_clean", "host_away", "host_dropped", "host_other"],
  // (the next release) every connection's close code as the relay saw it (any other: "other"): 1000 a leave, 1001
  // going away, 1005 no code, 1006 no close at all (a drop), 1011 an error, 1015 TLS; the relay's own: 4000 replaced
  // by its reconnect, 4001 removed, 4002 no key, 1007 bad split, 1008 too fast, 1009 too long; 4003 a game's own
  // "going away" from the browser build (which can't send 1001): a drop it reconnects after, the app backgrounded
  // (0.7.1) the faster route (the Turn class): what was answered, and what its limits did
  turn: ["asked", "given", "again", "no_off", "no_alone", "no_wait", "no_today", "no_busy", "stopped", "revoked",
         "revoke_failed", "still_moving", "heavy", "tripped", "look_failed", "cloudflare_failed", "rested",
         "account_failed"],
  close: ["c1000", "c1001", "c1005", "c1006", "c1011", "c1015", "c4000", "c4001", "c4002", "c1007", "c1008", "c1009",
          "c4003", "other"],
};
// "note <WORD>" from a game in the room: a play count (above). Counted on the host's connection (it outlives
// the others' reconnects and the room's eviction from memory), for an hour at a time: at most PLAY_NOTES_MAX
// from one place (its ticket, kept across its reconnects) and PLAY_NOTES_ROOM_MAX from the whole room
const PLAY_NOTE = /^note ([a-z_]{1,24})$/;
const PLAY_NOTES_MAX = 120;
const PLAY_NOTES_ROOM_MAX = 400;
const PLAY_NOTES_PLACES = 12;   // the places counted in an hour (each reconnect without its ticket is a new one)
const PLAY_NOTES_WINDOW_MS = 3600e3;
// (the next release) one session, one connection on /health: a player's connection that closes is counted (its
// end, its length, a host's room's end) only once RESUME_KEEP_MS go by without its ticket back; a reconnect with it
// within that time takes the place on, its first connection's start kept ("e:<TICKET>" in the room's storage, an
// alarm counting those not taken back; the room's lifetime so too, "life", once the last one has gone). The games
// wait up to 10 minutes for a player who stepped away (AWAY_SECONDS, statesync_coop_pc.inc)
const RESUME_KEEP_MS = 11 * 60e3; // (env.RELAY_RESUME_KEEP_MS another, as the tests' local relay's: Room.keepMs)
// a game's guest_left and left_<WHY> notes: this many a connection (one leave says both)
const LEFT_NOTES_MAX = 2;
// a peer's place kept for its reconnect this long after it left (in the host's attachment: see peerSlots)
const PEER_SLOT_KEEP_MS = 60000;
const PEER_SLOTS_KEPT = 8;
// the tickets a room gave, kept in its storage (Room.knownTicket): so many, and so long with nobody there
const TICKETS_SEEN = 16;
const SEEN_KEEP_MS = 12 * 3600e3;
const HEALTH_KEYS = new Set(Object.entries(HEALTH_GROUPS).flatMap(([g, names]) => names.map((n) => g + "." + n)));

// a length of time's bucket (SPANS)
function span(ms) {
  const min = ms / 60e3;
  return SPANS[min < 1 ? 0 : min < 5 ? 1 : min < 15 ? 2 : min < 60 ? 3 : min < 180 ? 4 : 5];
}

// counts (from a Room, the Worker) added into into: known keys and sane numbers only
function addCounts(into, counts) {
  if (!counts || typeof counts !== "object") {
    return into;
  }
  for (const [k, v] of Object.entries(counts)) {
    const n = Number(v);
    if (HEALTH_KEYS.has(k) && Number.isInteger(n) && n > 0 && n <= 1e6) {
      into[k] = (into[k] || 0) + n;
    }
  }
  return into;
}

// the counts a request carries from the Worker (COUNTS_HEADER), or null
function carriedCounts(request) {
  const text = request.headers && typeof request.headers.get === "function" ? request.headers.get(COUNTS_HEADER) : null;
  if (!text || text.length > 4096) {
    return null;
  }
  try {
    const c = addCounts({}, JSON.parse(text));
    return Object.keys(c).length > 0 ? c : null;
  } catch {
    return null;
  }
}

// --- shared by every class ---
//
// Every refusal is a status other than 200 and "<WHY>: <words>" on one line
// (the games show their own text from the status or WHY). The room's refusals
// keep their words: the games look for "hosting" and "full" in them.

const TEXT = { "content-type": "text/plain; charset=utf-8", "cache-control": "no-store" };

function say(text, status = 200) {
  return new Response(text.endsWith("\n") ? text : text + "\n", { status, headers: TEXT });
}

// a room's refusal, its reason kept on it for the health counts (refused.<why>)
// A room connection refused (before its WebSocket opens, so no close code: its HTTP status and its reason, the
// REFUSED_HEADER below, one word a reason; the words in the body stay as older games read them). The reasons:
//   no_host 404 (no one is hosting that room)       full 409 (every player's place taken)
//   watch_full 409 (every watcher's place taken)    host_taken 409 (the room has a host already)
//   expired 409 (a reconnect's ticket whose place is gone: another game holds it now)
//   removed 403 (the host removed that ticket)      blocked 403 (the host blocked that address a while)
//   today 429 (the relay's day is used up)          slow_room 403 (too many tries from that address)
//   bad_code 404 (not a room's code)                bad_role 400 (not host, guest, seat, watch or peer)
//   not_websocket 426 (not a WebSocket upgrade)
//   old_host 409 (another game hosted the room since)  not_named 409 (no host there now, but the place isn't this one's)
//   host_wait 409 (no host there now; this one may have the place, but not yet)
// A version the other game doesn't play is refused between the games (their hello, sealed: the relay never sees
// it); the games say so ("note refused_version": play.refused_version in the health counts).
const REFUSED_HEADER = "X-Papercut-Refused";

function refusal(why, text, status) {
  const res = say(text, status);
  res.headers.set(REFUSED_HEADER, why);
  res.why = why;
  return res;
}

// a name as shown: printable, on one line, max characters at most
function cleanName(name, max = MAX_NAME) {
  return [...(name || "")].filter((c) => c >= " " && c !== "\x7f").slice(0, max).join("").trim();
}

// a whole number in lo..hi from text with nothing else in it, or null
function int(text, lo, hi) {
  if (!/^-?[0-9]{1,10}$/.test(text || "")) {
    return null;
  }
  const n = Number(text);
  return n >= lo && n <= hi ? n : null;
}

function hex(bytes) {
  return [...bytes].map((b) => b.toString(16).padStart(2, "0")).join("");
}

function newTicket() {
  const bytes = new Uint8Array(16);
  crypto.getRandomValues(bytes);
  return hex(bytes);
}

// The network an address stands for: an IPv4 address itself; an IPv6 one's first bits (64: one home or phone, which
// has them all to itself and changes the rest at will; 56 for the shares and limits: what one line is often given)
function networkOf(ip, bits = 64) {
  if (!ip.includes(":")) {
    return ip;
  }
  const v4 = ip.match(/^::ffff:(\d+\.\d+\.\d+\.\d+)$/i);
  if (v4) {
    return v4[1];
  }
  const [left, right] = ip.split("%")[0].split("::");
  const l = left ? left.split(":") : [];
  const r = right ? right.split(":") : [];
  const all = right === undefined ? l : [...l, ...Array(Math.max(0, 8 - l.length - r.length)).fill("0"), ...r];
  const four = [0, 1, 2, 3].map((i) => Number.parseInt(all[i] || "0", 16) || 0);
  if (bits === 56) {
    four[3] &= 0xff00;
  }
  return four.map((n) => n.toString(16)).join(":") + "::/" + bits;
}

// Who sent something is kept only as a hash of the address (its network: networkOf) with HASH_SALT (a
// secret, optional: `npx wrangler secret put HASH_SALT`) and a scope (a day's
// or week's board, so the hashes there can't be matched with another's).
async function addressHash(request, env, scope = "") {
  const ip = networkOf(request.headers.get("CF-Connecting-IP") || "?");
  const text = (env.HASH_SALT || "papercut") + ":" + (scope ? scope + ":" : "") + ip;
  return hex(new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text))).slice(0, 8));
}

// is HASH_SALT there? (GET /health says so, never what it is)
function salted(env) {
  return !!env && typeof env.HASH_SALT === "string" && env.HASH_SALT.trim() !== "";
}

// a request's network in the day's shares and the minute's limits ("n" and a hash: SHARES, overLimit), or null without an address (tests)
async function shareKey(request, env) {
  const ip = request.headers && typeof request.headers.get === "function" ? request.headers.get("CF-Connecting-IP") : null;
  if (!ip) {
    return null;
  }
  const text = ((env && env.HASH_SALT) || "papercut") + ":share:" + networkOf(ip, 56);
  return "n" + hex(new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text))).slice(0, 8));
}

// what the Lobby says of the day: { used, limit, over: Map(key -> "soft" | "fast" | "hard"), guess: [keys], ends: minutes the
// day has left at this pace (null: no matter) }, or null (no answer, or one about another day than today)
// (a refusal or an answer with DAY_HEADER: the day is over, for everyone; SPENT_HEADER: the units a class's answer cost
// in storage rows, for the front door's count. None of the three leaves the relay)
const DAY_HEADER = "X-Papercut-Day";
const SPENT_HEADER = "X-Papercut-Spent";
const HARD_HEADER = "X-Papercut-Hard"; // (a room's refusal: this network is past HARD_SHARE, on that day)
const DAY_OVER = "today: the relay's day is used up";

function dayOver() {
  const res = refusal("today", DAY_OVER, 429);
  res.headers.set(DAY_HEADER, today()); // (which day: the answer may be read just after midnight)
  return res;
}

function dayAnswer(text) {
  const m = String(text).match(/^budget (\d+) (\d+)(?: (\d{4}-\d\d-\d\d))?/m);
  if (!m || (m[3] && m[3] !== today())) {
    return null; // (or about a day that ended while the answer was on its way: it says nothing of this one)
  }
  const over = new Map();
  for (const o of String(text).matchAll(/^over (\S+) (soft|fast|hard)$/gm)) {
    over.set(o[1], o[2]);
  }
  const ends = String(text).match(/^ends (\d+)$/m);
  return { used: Number(m[1]), limit: Number(m[2]), over, ends: ends ? Number(ends[1]) : null,
           guess: [...String(text).matchAll(/^guess (\S+)$/gm)].map((g) => g[1]) };
}

// a request of the relay's own to the Lobby, its answer's text (throws when the Lobby can't be reached)
async function askLobby(env, path, body = undefined) {
  const res = await env.LOBBY.get(env.LOBBY.idFromName("lobby")).fetch("https://lobby" + path,
    body === undefined ? undefined : { method: "POST", body: JSON.stringify(body) });
  return String(await res.text());
}

// A device's paper-notes code (0.5.1: random, made once by the game and kept in its user folder) is kept only as
// this hash, with HASH_SALT, as its notes' author: never the code itself. (16 bytes, and its own scope, so it
// never equals an address's hash.)
async function noteCodeHash(code, env) {
  const text = (env.HASH_SALT || "papercut") + ":note-code:" + code;
  return hex(new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text))).slice(0, 16));
}

// a text body of at most max bytes, or null when it's larger
async function readText(request, max = MAX_POST) {
  if (Number(request.headers.get("content-length") || "0") > max) {
    return null;
  }
  const text = await request.text();
  return text.length > max ? null : text;
}

// ctx with its storage counted: add(units) for each row written (a put, a delete, an alarm set: with the ring to come)
// or read. How many rows a call is: Cloudflare's pricing page, "SQLite storage backend"
function counted(ctx, add) {
  if (!ctx || !ctx.storage) {
    return ctx;
  }
  const real = ctx.storage;
  const rows = (k) => (Array.isArray(k) ? k.length : k && typeof k === "object" ? Object.keys(k).length : 1);
  const cost = (name, k) => name === "put" || name === "delete" ? rows(k) * ROW_UNITS
                          : name === "setAlarm" ? ROW_UNITS + 20
                          : name === "deleteAlarm" || name === "deleteAll" ? ROW_UNITS
                          : name === "get" ? rows(k) * READ_UNITS : READ_UNITS;
  const storage = new Proxy({}, {
    get: (_, name) => {
      const f = real[name];
      if (typeof f !== "function") {
        return f;
      }
      return (...a) => {
        add(cost(name, a[0]));
        const got = f.apply(real, a);
        return name !== "list" ? got : Promise.resolve(got).then((all) => {
          add(all.size * READ_UNITS);
          return all;
        });
      };
    },
  });
  return new Proxy({}, {
    get: (_, name) => (name === "storage" ? storage : typeof ctx[name] === "function" ? ctx[name].bind(ctx) : ctx[name]),
  });
}

// A Durable Object's class: its state and the Worker's environment.
class Stored {
  constructor(ctx, env) {
    this.spent = 0; // (units of storage rows since takeSpent)
    this.ctx = counted(ctx, (units) => {
      this.spent += units;
    });
    this.env = env;
  }

  takeSpent() {
    const units = Math.ceil(this.spent);
    this.spent = 0;
    return units;
  }
}

// one the front door asks over HTTPS (service): its answer says what it cost in rows
class Answering extends Stored {
  async fetch(request) {
    const res = await this.answer(request);
    res.headers.set(SPENT_HEADER, String(this.takeSpent()));
    return res;
  }
}

// The browser build's page is another site than this one: its fetches may read the
// answers (CORS), and its POSTs ask first (a preflight). WebSockets aren't held to CORS.
const CORS = {
  "access-control-allow-origin": "*",
  "access-control-allow-methods": "GET, POST",
  "access-control-allow-headers": "content-type",
  "access-control-max-age": "86400",
};

// An address's requests of a kind ("room" or "http") counted in this isolate's memory (a minute's
// window): best effort (Cloudflare runs many isolates), used when no rate limit binding is set.
const sCounted = new Map();

function countedOver(key, max) {
  const now = Date.now();
  let c = sCounted.get(key);
  if (!c || now - c.at > 60e3) {
    if (!c && sCounted.size >= LIMIT_KEYS) {
      for (const [k, old] of sCounted) {
        if (now - old.at > 60e3) {
          sCounted.delete(k);
        }
      }
      if (sCounted.size >= LIMIT_KEYS) {
        sCounted.delete(sCounted.keys().next().value); // (the oldest)
      }
    }
    c = { at: now, n: 0 };
    sCounted.set(key, c);
  }
  c.n++;
  return c.n > max;
}

// true when this request's network (key: shareKey's, the salted hash; null: tests) has made too many of this kind lately.
// Neither Cloudflare's rate limiter nor this isolate's memory is given the address itself
async function overLimit(key, env, kind) {
  if (!key) {
    return false;
  }
  // (a test relay's own limit, below, instead of the binding's)
  const binding = kind !== "room" ? env.HTTP_LIMIT : Number(env.RELAY_ROOM_OPENS_A_MINUTE) > 0 ? null : env.ROOM_LIMIT;
  if (binding && typeof binding.limit === "function") {
    try {
      const { success } = await binding.limit({ key });
      return !success;
    } catch {
      // (the binding's trouble: the memory's count instead)
    }
  }
  // (RELAY_ROOM_OPENS_A_MINUTE, a [vars] entry: a test relay on one computer, where every game is one address)
  const rooms = Number(env && env.RELAY_ROOM_OPENS_A_MINUTE) > 0 ? Number(env.RELAY_ROOM_OPENS_A_MINUTE) : ROOM_OPENS_A_MINUTE;
  return countedOver(kind + ":" + key, kind === "room" ? rooms : REQUESTS_A_MINUTE);
}

// --- the Worker's part of the day's shares, in this isolate's memory (SHARES) ---
//
// What each request cost is owed (owe) and told the Lobby together (settle); its answer says whose share is used
// up and how much of the day is, kept here (sOver, sDay) so the next ones are refused before anything is billed.
// front: every request the Worker had, those it refused by itself too
const nothingOwed = () => ({ units: 0, front: 0, at: 0, by: new Map(), misses: new Map() });
let sOwed = nothingOwed();
let sDay = { day: "", used: 0, limit: 0 };
const sOver = new Map();   // key -> { day, how }
const sMissed = new Map(); // network -> { hour, codes, stop }

function hourNow() {
  return Math.floor(Date.now() / 3600e3);
}

// a map kept to LIMIT_KEYS: its oldest go
function bounded(map) {
  while (map.size > LIMIT_KEYS) {
    map.delete(map.keys().next().value);
  }
}

// the relay's day over, as last heard: nothing more is asked of any Durable Object until midnight UTC
function closedToday() {
  return sDay.day === today() && sDay.limit > 0 && sDay.used >= sDay.limit;
}

function owe(key, units) {
  sOwed.at = sOwed.at || Date.now();
  sOwed.units += units;
  if (key !== null) {
    sOwed.by.set(key, (sOwed.by.get(key) || 0) + units);
  }
}

// a room code that wasn't there, tried by a network: one more of its hour's, if it's a different one
function missed(key, code) {
  let m = sMissed.get(key);
  if (!m || m.hour !== hourNow()) {
    m = { hour: hourNow(), codes: new Set(), stop: false };
    sMissed.delete(key);
    sMissed.set(key, m);
    bounded(sMissed);
  }
  if (!m.codes.has(code) && m.codes.size < GUESSES_AN_HOUR) {
    m.codes.add(code);
    m.stop = m.stop || m.codes.size >= GUESSES_AN_HOUR;
    sOwed.misses.set(key, (sOwed.misses.get(key) || 0) + 1);
  }
}

function guessedOut(key) {
  const m = key !== null ? sMissed.get(key) : null;
  return !!m && m.stop && m.hour === hourNow();
}

// "soft", "hard" or null: how far over its share a network is, as last heard
function overShare(key) {
  const o = key !== null ? sOver.get(key) : null;
  return o && o.day === today() ? o.how : null;
}

// what is owed told the Lobby, once it's enough
async function settle(env) {
  const due = sOwed.units >= OWED_UNITS || sOwed.front >= OWED_FRONT ||
              (sOwed.at > 0 && Date.now() - sOwed.at > OWED_MS && !closedToday()) ||
              [...sOwed.misses.values()].some((n) => n >= GUESSES_TOLD);
  if (!due || !env.LOBBY) {
    return;
  }
  const owed = sOwed;
  sOwed = nothingOwed();
  const by = Object.fromEntries([...owed.by].sort((a, b) => b[1] - a[1]).slice(0, SHARE_KEYS));
  try {
    const d = dayAnswer(await askLobby(env, "/meter", { day: today(), units: Math.max(owed.units, 1), by, front: owed.front,
                                                        misses: Object.fromEntries([...owed.misses].slice(0, SHARE_KEYS)) }));
    if (!d) {
      return;
    }
    sDay = { day: today(), used: d.used, limit: d.limit };
    for (const key of Object.keys(by)) {
      sOver.delete(key);
    }
    for (const [key, how] of d.over) {
      sOver.set(key, { day: today(), how });
    }
    bounded(sOver);
    for (const key of d.guess) {
      sMissed.set(key, { hour: hourNow(), codes: new Set(), stop: true });
    }
    bounded(sMissed);
  } catch {
    // (the count is a guide: the relay works without it)
  }
}

// The Lobby's pages many ask for and nobody needs to the second (the room list, /health, /budget), kept a moment
// here: however often one is asked for, the Lobby makes it once in that time (an isolate)
const sPages = new Map(); // path and query -> { at, text, headers }
const PAGE_MS = { "/rooms": 4e3, "/budget": 10e3, "/health": 30e3, "/health.json": 30e3 };
const PAGES_KEPT = 100;
const CLOSED_PAGE_MS = 10 * 60e3; // (once the day is over)

// the units an answer's class spent on storage rows (Answering, the Lobby)
function spentOn(res) {
  const n = Number(res.headers && typeof res.headers.get === "function" ? res.headers.get(SPENT_HEADER) : 0);
  return n > 0 ? n : 0;
}

async function lobbyPage(env, path, query, key) {
  const name = path + query;
  const kept = sPages.get(name);
  if (kept && Date.now() - kept.at >= 0 && Date.now() - kept.at < (closedToday() ? CLOSED_PAGE_MS : PAGE_MS[path])) {
    return new Response(kept.text, { status: 200, headers: kept.headers });
  }
  const res = await env.LOBBY.get(env.LOBBY.idFromName("lobby")).fetch(carry(new Request("https://lobby" + name)));
  owe(key, 20 + spentOn(res));
  if (res.status !== 200) {
    return res;
  }
  const text = String(await res.text());
  const headers = { ...TEXT, "content-type": res.headers.get("content-type") || TEXT["content-type"] };
  sPages.delete(name);
  sPages.set(name, { at: Date.now(), text, headers });
  if (sPages.size > PAGES_KEPT) {
    sPages.delete(sPages.keys().next().value);
  }
  return new Response(text, { status: 200, headers });
}

// /health with whether HASH_SALT is set: said here, as the Worker has a new secret at once, the Lobby hours later
async function withSalt(res, env, json) {
  if (res.status !== 200) {
    return res;
  }
  const text = String(await res.text());
  const line = "address hashes: HASH_SALT is " + (salted(env) ? "set" : "NOT set") + "\n";
  return new Response(json ? JSON.stringify({ ...JSON.parse(text), salted: salted(env) }) + "\n"
                           : text.replace(/^now: /m, () => line + "now: "),
                      { status: 200, headers: { ...TEXT, "content-type": res.headers.get("content-type") || TEXT["content-type"] } });
}

// The Worker's own health counts (its refusals and errors), in this isolate's memory until its next request to
// a Room or the Lobby takes them along (best effort: an isolate let go with some loses them)
let sFront = {};

function frontCount(key) {
  sFront[key] = (sFront[key] || 0) + 1;
}

// the request to send on to a Room or the Lobby: the Worker's counts on it, never a client's own header
function carry(request, headers = null) {
  const counts = Object.keys(sFront).length > 0 ? sFront : null;
  const theirs = request.headers && typeof request.headers.get === "function" &&
                 request.headers.get(COUNTS_HEADER) !== null;
  if (!counts && !theirs && !headers) {
    return request;
  }
  const h = headers || new Headers(request.headers);
  h.delete(COUNTS_HEADER);
  if (counts) {
    h.set(COUNTS_HEADER, JSON.stringify(counts));
    sFront = {};
  }
  return new Request(request, { headers: h });
}

// Where a room's Durable Object should be made: near its host (Cloudflare's guess of where the
// request came from). Only a Durable Object's first get() places it; later hints change nothing.
function locationHint(request) {
  const cf = request.cf;
  if (!cf || typeof cf.continent !== "string") {
    return null;
  }
  const lon = Number(cf.longitude);
  const lat = Number(cf.latitude);
  switch (cf.continent) {
    case "EU":
      return lon > 20 ? "eeur" : "weur";
    case "NA":
      return lon < -100 ? "wnam" : "enam";
    case "SA":
      return "sam";
    case "OC":
      return "oc";
    case "AF":
      return "afr";
    case "AS":
      return lon < 63 && lat < 42 ? "me" : "apac";
    default:
      return null;
  }
}

export default {
  async fetch(request, env, ctx) {
    sOwed.at = sOwed.at || Date.now();
    sOwed.front++;
    if (request.method === "OPTIONS") {
      return new Response(null, { status: 204, headers: CORS });
    }
    let answer;
    try {
      answer = await route(request, env);
    } catch (e) {
      frontCount("error.worker"); // (told the Lobby with the next request: the health report)
      throw e;
    }
    // (after the answer, where the runtime can: nobody waits for the count)
    const settled = Promise.all([settle(env), turnSwitch(env)]);
    if (ctx && typeof ctx.waitUntil === "function") {
      ctx.waitUntil(settled);
    } else {
      await settled;
    }
    if (answer.status === 101 || answer.webSocket) {
      return answer;
    }
    const out = new Response(answer.body, answer);
    out.headers.set("access-control-allow-origin", "*");
    out.headers.delete(DAY_HEADER);
    out.headers.delete(SPENT_HEADER);
    out.headers.delete(HARD_HEADER);
    return out;
  },
};

const SHARE_SPENT = "today: this network's share of the relay's day is used up: it starts again at midnight UTC";

async function route(request, env) {
    const url = new URL(request.url);
    if (request.url.length > MAX_URL) {
      return say("long: that request is too long", 414);
    }
    if (url.pathname === "/") {
      return say("Paper Cut relay");
    }
    if (request.method !== "GET" && request.method !== "POST") {
      return say("method: GET or POST", 405);
    }
    const toRoom = url.pathname.startsWith("/room/");
    const key = await shareKey(request, env);
    if (await overLimit(key, env, toRoom ? "room" : "http")) {
      // (before any Durable Object is asked. Not 429, which the games read as the day used up ("today"), nor
      // "busy", the day mostly used (the budget meter): this address alone is slowed)
      frontCount(toRoom ? "refused.slow_room" : "guard.slow_http");
      return toRoom ? refusal("slow_room", "slow: too many tries from your address: wait a minute", 403)
                    : say("slow: too many tries from your address: wait a minute", 403);
    }
    if (closedToday() && !["/budget", "/health", "/health.json", "/turn"].includes(url.pathname)) {
      frontCount(toRoom ? "refused.today" : "guard.share");
      return toRoom ? refusal("today", DAY_OVER, 429) : say("today: the relay rests until midnight UTC", 429);
    }
    const over = overShare(key);
    if (over !== null && (!toRoom || over === "hard" || !TICKET.test(url.searchParams.get("ticket") || ""))) {
      // (this network's share of the day is used up: the games read a 429 as "full for today". A ticket: a game
      // coming back to its room, which knows whether it gave it)
      frontCount(toRoom ? "refused.today" : "guard.share");
      return toRoom ? refusal("today", SHARE_SPENT, 429) : say(SHARE_SPENT, 429);
    }
    if (toRoom) {
      return roomRoute(request, env, url, key);
    }
    if (url.pathname === "/health" || url.pathname === "/health.json") {
      // the relay's health (HEALTH_GROUPS): counts only, nothing personal, so anyone may read it
      if (request.method !== "GET") {
        return say("method: GET", 405);
      }
      return withSalt(await lobbyPage(env, url.pathname, "", key), env, url.pathname === "/health.json");
    }
    if (url.pathname === "/budget") {
      return lobbyPage(env, "/budget", "?days=1", key);
    }
    if (url.pathname === "/turn") {
      return turnPage(env, key);
    }
    if (url.pathname === "/rooms") {
      const g = url.searchParams.get("game") || "";
      const v = url.searchParams.get("v") || "";
      return lobbyPage(env, "/rooms", GAME.test(g) && VERSION.test(v) ? "?game=" + g + "&v=" + encodeURIComponent(v) : "",
                       key);
    }
    if (sDay.day === today() && sDay.used >= sDay.limit * FULL_AT) {
      return say("today: the relay rests until midnight UTC", 429); // (what's left is for the rooms playing)
    }
    const whole = await allHere(request);
    if (whole.status) {
      return whole; // (refused)
    }
    const answer = await service(whole, env, url);
    if (answer.status === 101) {
      return answer; // (a hub's walker is counted by its hub)
    }
    owe(key, 20 + spentOn(answer));
    // (taken whole from its Durable Object, however slowly it is read)
    return typeof answer.arrayBuffer !== "function" ? answer
         : new Response(await answer.arrayBuffer(), { status: answer.status, headers: answer.headers });
}

// The request with its body read, or a refusal. A Durable Object waiting for a body is running, and its time is the free
// day's: a few bodies sent a byte at a time would use it up. The Worker's own waiting costs nothing
async function allHere(request) {
  if (request.method !== "POST" || !request.body) {
    return request;
  }
  const big = () => say("big: that replay is larger than a board keeps", 413);
  if (Number(request.headers.get("content-length") || "0") > MAX_REPLAY) {
    return big();
  }
  const reader = request.body.getReader();
  const parts = [];
  let size = 0;
  const read = await within(BODY_MS, async () => {
    for (;;) {
      const { done, value } = await reader.read();
      if (done || size > MAX_REPLAY) {
        return true;
      }
      parts.push(value);
      size += value.byteLength;
    }
  });
  if (!read || size > MAX_REPLAY) {
    Promise.resolve(reader.cancel()).catch(() => {});
    return read ? big() : say("slow: that took too long to arrive", 408);
  }
  const body = new Uint8Array(size);
  let at = 0;
  for (const p of parts) {
    body.set(p, at);
    at += p.byteLength;
  }
  const headers = new Headers(request.headers);
  headers.set("content-length", String(size));
  return new Request(request.url, { method: "POST", headers, body });
}

// everything but the rooms and the Lobby's pages: notes, echoes, boards, bingo, daily, raid, goal, hubs, letters
async function service(request, env, url) {
    const bingo = url.pathname.match(/^\/bingo\/([^/]+)$/);
    if (bingo && CODE.test(bingo[1])) {
      return env.BINGO.get(env.BINGO.idFromName(bingo[1])).fetch(request);
    }
    if (url.pathname === "/notes") {
      if (!AREA.test(url.searchParams.get("area") || "")) {
        return say("bad: area, a map's first three letters", 400);
      }
      if (!AREAS.has(url.searchParams.get("area"))) {
        return request.method === "GET" ? say("notes 0") : say("bad: not a map of this area", 400);
      }
      return env.NOTES.get(env.NOTES.idFromName("notes:" + url.searchParams.get("area"))).fetch(request);
    }
    if (url.pathname === "/echoes") {
      if (!AREA.test(url.searchParams.get("area") || "")) {
        return say("bad: area, a map's first three letters", 400);
      }
      if (!env.ECHOES) {
        return say("Not here", 404); // (a relay without the binding: the games leave echoes quietly empty)
      }
      if (!AREAS.has(url.searchParams.get("area"))) {
        return request.method === "GET" ? say("echoes 0") : say("bad: not a map of this area", 400);
      }
      return env.ECHOES.get(env.ECHOES.idFromName("echoes:" + url.searchParams.get("area"))).fetch(request);
    }
    if (url.pathname === "/board" || url.pathname === "/replay" || url.pathname === "/check") {
      const board = url.searchParams.get("board") || "";
      const game = url.searchParams.get("game") || "";
      const v = url.searchParams.get("v") || "";
      if (!BOARD.test(board) || !GAME.test(game) || !VERSION.test(v)) {
        return say("bad: board, game and v, please", 400);
      }
      if (!realBoard(env, board, game, v)) {
        // (never a board of its own: a made-up version or disc would be a new, empty one to fill)
        return url.pathname === "/board" && request.method === "GET" ? say("board 0")
             : url.pathname === "/board" ? say("bad: this relay keeps no board for that version", 400)
             : say("gone: that run isn't on the board any more", 404);
      }
      return env.BOARDS.get(env.BOARDS.idFromName("board:" + board + ":" + game + ":" + v)).fetch(request);
    }
    const raid = url.pathname.match(/^\/raid\/(\d{1,6})$/);
    if (raid) {
      const age = raidWeekNow() - Number(raid[1]);
      if (age < -1 || age > RAID_KEEP_MS / (7 * 86400e3) + 3) {
        const week = Number(raid[1]); // (nothing can be on it: said without a board made)
        return url.searchParams.has("turns") ? say("bad: not a clear for this board", 400)
                                             : say("raid " + week + " " + raidBossOf(week) + " 0");
      }
      return env.RAID.get(env.RAID.idFromName("raid:" + Number(raid[1]))).fetch(request);
    }
    const goal = url.pathname.match(/^\/goal\/(\d{1,6})$/);
    if (goal) {
      // the weekend goal (the Goal class): one Durable Object a week
      if (!env.GOALS) {
        return say("Not here", 404); // (a relay without the binding: the games say the goal isn't on it)
      }
      const week = Number(goal[1]);
      if (Math.abs(raidWeekNow() - week) > GOAL_KEEP_MS / (7 * 86400e3) + 2) {
        return request.method === "GET" ? say(goalLine(week, { total: 0, helpers: 0 }))
                                        : say("closed: this goal takes adds over its weekend only", 409);
      }
      return env.GOALS.get(env.GOALS.idFromName("goal:" + Number(goal[1]))).fetch(request);
    }
    const daily = url.pathname.match(/^\/daily\/(\d{8})$/);
    if (daily) {
      if (dayNumber(daily[1]) === null) {
        return say("bad: not a date", 400);
      }
      const logic = dailyLogic(url.searchParams);
      if (logic === null) {
        return say("bad: logic, 3 to 99", 400); // (never a board of its own)
      }
      const age = Math.floor(Date.now() / 86400e3) - dayNumber(daily[1]);
      if (age < -1 || age > DAILY_KEEP_MS / 86400e3 + 4) {
        return url.searchParams.has("ms") ? say("bad: not a time for this board", 400) : say("daily " + daily[1] + " 0" + logicLine(logic));
      }
      return env.DAILY.get(env.DAILY.idFromName(daily[1] + (logic ? "-logic" + logic : ""))).fetch(request);
    }
    const hub = url.pathname.match(/^\/hub\/([^/]+)$/);
    if (hub) {
      // a hub lobby (the Hub class): its own Durable Object for each place, shard and hub protocol
      const hp = url.searchParams.get("hp") || "";
      if (!HUB_ID.test(hub[1]) || !HUB_PROTOCOL.test(hp)) {
        return say("bad: a hub (gor, tou or tik and 1-" + HUB_SHARDS + ") and hp, please", 400);
      }
      if (request.headers.get("Upgrade") !== "websocket") {
        return say("A WebSocket upgrade, please", 426);
      }
      return env.HUBS.get(env.HUBS.idFromName("hub:" + hp + ":" + hub[1])).fetch(request);
    }
    if (url.pathname === "/mail") {
      // letters from friends (the Mail class): a box's Durable Object by its address's hash, never the address
      const to = url.searchParams.get("to") || "";
      if (!MAIL_ADDRESS.test(to) || request.method !== "POST") {
        return say("bad: to (a letters address), by POST", 400);
      }
      if (!env.MAIL) {
        return say("Not here", 404); // (a relay without the binding: the games say letters aren't on it)
      }
      return env.MAIL.get(env.MAIL.idFromName("mail:" + (await mailBoxHash(env, to)))).fetch(request);
    }
    return say("Not a room", 404);
}

// a room's connection (/room/<CODE>)
async function roomRoute(request, env, url, key) {
    const m = url.pathname.match(/^\/room\/([^/]+)$/);
    if (!m || !CODE.test(m[1])) {
      frontCount("refused.bad_code");
      return refusal("bad_code", "Not a room", 404);
    }
    if (!ROLES.includes(url.searchParams.get("role"))) {
      frontCount("refused.bad_role");
      return refusal("bad_role", "role: host, guest, seat, watch or peer", 400);
    }
    if (request.headers.get("Upgrade") !== "websocket") {
      frontCount("refused.not_websocket");
      return refusal("not_websocket", "A WebSocket upgrade, please", 426);
    }
    if (guessedOut(key)) {
      const mine = sMissed.get(key);
      // (as too many tries are: the games wait and ask again by themselves. With a ticket, a game coming back to its
      // own room is let by, but a search with a made-up one isn't: its codes are counted all the same)
      if (!TICKET.test(url.searchParams.get("ticket") || "") || (mine.back = (mine.back || 0) + 1) > GUESSES_AN_HOUR) {
        frontCount("refused.slow_room");
        frontCount("guard.guesses");
        return refusal("slow_room", "slow: too many different room codes from your address: wait a while", 403);
      }
    }
    const hint = url.searchParams.get("role") === "host" ? locationHint(request) : null;
    let res;
    if (hint === null) {
      res = await env.ROOMS.get(env.ROOMS.idFromName(m[1])).fetch(carry(request));
    } else {
      // the host's: the room made near it, and the room told where (its edge and the hint), for its log
      const headers = new Headers(request.headers);
      headers.set("X-Papercut-Where", String(request.cf.colo || "???").slice(0, 3) + " " + hint);
      res = await env.ROOMS.get(env.ROOMS.idFromName(m[1]), { locationHint: hint }).fetch(carry(request, headers));
    }
    if (res.status !== 101) {
      owe(key, 20); // (one let in is counted by its room)
      const why = res.headers && typeof res.headers.get === "function" ? res.headers.get(REFUSED_HEADER) : null;
      if (why === "today" && res.headers.get(DAY_HEADER) === today()) {
        sDay = { day: today(), used: dayLimit(env), limit: dayLimit(env) }; // (closedToday)
      }
      if (key !== null && why === "today" && res.headers.get(HARD_HEADER) === today()) {
        sOver.set(key, { day: today(), how: "hard" }); // (its next tries end here, a ticket or not)
        bounded(sOver);
      }
      if (key !== null && ["no_host", "host_taken", "old_host", "not_named", "host_wait"].includes(why)) {
        missed(key, m[1]);
      }
    }
    return res;
}

function isWatchMessage(message) {
  if (message.byteLength < 4) {
    return false;
  }
  const b = new Uint8Array(message, 0, 4);
  return b[0] === 0xff && b[1] === 0xff && b[2] === 0xff && b[3] === 0xff;
}

// the relay's day, as the Lobby counts it ("YYYY-MM-DD", UTC)
function today() {
  return new Date().toISOString().slice(0, 10);
}

// the next midnight UTC
function nextDay() {
  return (Math.floor(Date.now() / 86400e3) + 1) * 86400e3;
}

// the relay's own limit: on the free plan BRAKE_PART under Cloudflare's
function dayLimit(env) {
  const n = Number(env && env.RELAY_DAY_REQUESTS) > 0 ? Number(env.RELAY_DAY_REQUESTS) : DAY_REQUESTS;
  return n > FREE_DAY ? n : Math.min(n, FREE_DAY - BRAKE_PART);
}

// Workers Free's walls stand? (a limit no higher than the free plan's: Workers Paid has none of them)
function freePlan(env) {
  return dayLimit(env) < FREE_DAY;
}

// The flood cap's rate, kept with the day's count on the same attachment (Room.count): a bucket of messages
// (and one of bytes) that empties at the cap's rate (max messages a second, FLOOD_BYTES a second) and holds
// FLOOD_BURST_SECONDS of it. A copy of r, moved on by one message of that many bytes; .fast when the connection is
// to be closed: the bucket overflowed, a sender over the cap for longer than the burst covers.
// (Until the next release: "over max in each of 3 seconds in a row, or 1000 in one", which closed a game whose own
// messages were held up on the way (a slow network, a stalled machine) and then came in all at once: only their
// arrival here was fast. The bucket takes that burst and still closes anything that keeps over the cap.)
// .slow: over pace messages a second (PACE) for so long that it's no game; or over LONE_PACE with nobody there to get
// them (alone).
function rateStep(r, bytes, max, pace = PACE, alone = false) {
  const now = Date.now();
  const out = r && typeof r.t === "number" ? { ...r } : { t: now, m: 0, k: 0, p: 0 };
  if (out.fast) {
    return out;
  }
  const gone = Math.max(0, now - out.t) / 1000;
  out.t = now;
  out.m = Math.max(0, out.m - gone * max) + 1;
  out.k = Math.max(0, out.k - gone * FLOOD_BYTES) + bytes;
  if (out.m > max * FLOOD_BURST_SECONDS || out.k > FLOOD_BYTES * FLOOD_BURST_SECONDS) {
    out.fast = true;
  }
  out.p = Math.max(0, (out.p || 0) - gone * pace) + 1;
  out.q = Math.max(0, (out.q || 0) - gone * LONE_PACE) + (alone ? 1 : 0);
  if (out.p > pace * PACE_SECONDS || out.q > LONE_SPARE) {
    out.fast = out.slow = true;
  }
  return out;
}

// whose units they are: connection a's network's (SHARES)
function owedBy(a, units) {
  return a && a.pay ? { [a.pay]: units } : {};
}

export class Room extends Stored {
  // one more message in on this connection, of that many bytes: the day's count (its attachment's n, in
  // twentieths of a request) and the flood cap's rate (its attachment's r: one counting for both).
  // [the units to give the Lobby now (every METER_EVERY messages, the first ones sooner; else 0), too fast: to be
  // closed]
  count(ws, bytes) {
    let a;
    try {
      a = ws.deserializeAttachment();
    } catch {
      return [0, false];
    }
    if (!a) {
      return [0, false];
    }
    const n = (a.n || 0) + 1;
    const told = a.told || 0;
    const tell = n >= Math.min(this.near === today() ? METER_NEAR : METER_EVERY, Math.max(FIRST_METER, told / 2));
    // (a host sends one message for each player it has in a batch, without the split: allowed that many more)
    const others = this.others(a.role);
    const r = rateStep(a.r, bytes, a.role === "host" ? FLOOD_MESSAGES * (1 + MAX_PEERS)
                                 : a.role === "walk" ? FLOOD_WALK : FLOOD_MESSAGES,
                       a.role === "host" && !a.caps ? PACE * Math.min(Math.max(others, 1), 1 + MAX_PEERS) : PACE,
                       others === 0);
    try {
      ws.serializeAttachment({ ...a, n: tell ? 0 : n, told: tell ? Math.min(told + n, 2 * METER_EVERY) : told, r });
    } catch {
      return [0, false];
    }
    if (r.slow && a.ticket) {
      this.paced = (this.paced || new Set()).add(a.ticket); // (not let back in to go on with it: open)
    }
    return [tell ? n : 0, !!r.fast];
  }

  // how many here get what a connection of that role sends
  others(role) {
    return role === "watch" ? 0 : role !== "host" ? this.here("host").length
         : ["guest", "peer", "seat", "watch"].reduce((n, r) => n + this.here(r).length, 0);
  }

  // the Lobby told what came in on connection a (units: twentieths of a request)
  async meter(units, a = null) {
    if (!(units > 0)) {
      return;
    }
    try {
      this.heed(await askLobby(this.env, "/meter", { day: today(), units, by: owedBy(a, units), ...this.whose(a) }));
    } catch {
      // the count is a guide: the room works without it
    }
  }

  // which room, and since when it has had anyone in it (a network's newest are closed first: Lobby.hurried)
  whose(a) {
    return { room: this.ctx.id.toString(), since: a && typeof a.room === "number" ? a.room : Date.now() };
  }

  // What the Lobby answered. The day over: everyone here is closed; a network past its hard limit, or one using the day
  // too fast with this one of its newest rooms: its connections here.
  // 1013 ("try again later"): every release comes back at once with its ticket, and is told "full for today" (429)
  // then. Nearly over: the players told, "ends <MINUTES>" (games from before 0.7.1 leave the word out)
  heed(text) {
    const d = dayAnswer(text);
    if (!d) {
      return;
    }
    const day = today();
    if (d.used >= d.limit * BUSY_AT) {
      this.near = day;
    }
    const stop = this.stop && this.stop.day === day ? this.stop : { day, all: false, keys: new Map() };
    stop.all = d.used >= d.limit;
    for (const [key, how] of d.over) {
      if (how !== "soft") {
        stop.keys.set(key, how);
      }
    }
    this.stop = stop;
    if (stop.all || stop.keys.size > 0) {
      for (const [ws, a] of this.inside()) {
        if (this.stopped(a.pay)) {
          this.cut(ws, 1013, "Full for today", "day_cut");
        }
      }
    }
    if (!stop.all) {
      this.warn(d);
    }
  }

  // the host told the day is mostly used, as a new one is; everyone, that it ends soon (twice: WARN_MINUTES, then a
  // third of it). Only in a room of games that know the relay's newer words (the host's &caps=1)
  warn(d) {
    const host = this.inside().find(([, a]) => a.role === "host" && a.caps);
    if (!host) {
      return;
    }
    const [ws, a] = host;
    const day = today();
    const was = a.warned && a.warned.day === day ? a.warned : { day, busy: false, ends: WARN_MINUTES + 1 };
    const next = { ...was };
    const say = (to, word) => {
      try {
        to.send(word);
      } catch {
        // closing
      }
    };
    if (!was.busy && d.used >= d.limit * BUSY_AT) {
      next.busy = true;
      say(ws, "busy");
    }
    if (d.ends !== null && d.ends <= WARN_MINUTES && (was.ends > WARN_MINUTES ||
                                                      (d.ends <= WARN_MINUTES / 3 && was.ends > WARN_MINUTES / 3))) {
      next.ends = d.ends;
      for (const [to] of this.inside()) {
        say(to, "ends " + d.ends);
      }
    }
    if (next.busy !== was.busy || next.ends !== was.ends) {
      ws.serializeAttachment({ ...ws.deserializeAttachment(), warned: next });
    }
  }

  // may a connection of this network not stay (or come back) today?
  stopped(pay) {
    const s = this.stop && this.stop.day === today() ? this.stop : null;
    return !!s && (s.all || (!!pay && s.keys.has(pay)));
  }

  // [the connection, its attachment] of everyone here, without those replaced or closed by the relay
  inside() {
    const all = [];
    for (const ws of this.everyone()) {
      try {
        const a = ws.deserializeAttachment();
        if (a && !a.replaced && !a.ended) {
          all.push([ws, a]);
        }
      } catch {
        // closing
      }
    }
    return all;
  }

  // the day's requests so far and the limit, as the Lobby counts them ([0, limit] when it can't say), and
  // whether this network (pay) has used its share of it
  async budget(pay = null) {
    try {
      const d = dayAnswer(await askLobby(this.env, "/budget" + (pay ? "?by=" + pay : "")));
      if (d) {
        return [d.used, d.limit, d.over.size > 0];
      }
    } catch {
      // as below
    }
    return [0, dayLimit(this.env), false];
  }

  // true when this room gave out ticket for that role: kept in storage (seeTicket), so a relay restarted under
  // the room still knows it
  async knownTicket(role, ticket) {
    const st = this.ctx.storage;
    if (!st || typeof st.get !== "function" || this.here(role).some((ws) => ws.deserializeAttachment().ticket === ticket)) {
      return true; // (a runtime with no storage: taken at its word)
    }
    try {
      const seen = (await st.get("seen")) || {};
      return !!(seen[ticket] && seen[ticket].role === role) || (await st.get("e:" + ticket)) !== undefined;
    } catch {
      return true;
    }
  }

  // a new ticket kept (the newest TICKETS_SEEN), until the alarm finds the room over
  async seeTicket(role, ticket) {
    const st = this.ctx.storage;
    if (!st || typeof st.put !== "function" || typeof st.setAlarm !== "function") {
      return;
    }
    try {
      const seen = { ...((await st.get("seen")) || {}), [ticket]: { role, at: Date.now() } };
      const newest = Object.entries(seen).sort((x, y) => y[1].at - x[1].at).slice(0, TICKETS_SEEN);
      await st.put("seen", Object.fromEntries(newest));
      await this.alarmBy(Date.now() + SEEN_KEEP_MS);
    } catch {
      // (its reconnect after a restart is a new player's, then)
    }
  }

  // The peers' places kept for their reconnects (ticket -> { slot, at }). The room's memory goes when it is
  // evicted while its sockets hibernate, so the host's attachment keeps a copy: read back when memory has none.
  peerSlotsNow() {
    if (!this.peerSlots) {
      this.peerSlots = new Map();
      const hosts = this.here("host");
      try {
        const h = hosts.length > 0 ? hosts[0].deserializeAttachment() : null;
        if (h && h.peerSlots && typeof h.peerSlots === "object") {
          for (const [k, v] of Object.entries(h.peerSlots)) {
            if (TICKET.test(k) && v && typeof v.at === "number" && (v.slot === 0 || v.slot === 1)) {
              this.peerSlots.set(k, { slot: v.slot, at: v.at });
            }
          }
        }
      } catch {
        // (none kept)
      }
    }
    const now = Date.now();
    for (const [k, v] of this.peerSlots) {
      if (now - v.at >= PEER_SLOT_KEEP_MS) {
        this.peerSlots.delete(k);
      }
    }
    return this.peerSlots;
  }

  // the kept places for the host's attachment: the newest few (an attachment holds 2 KB)
  peerSlotsSaved() {
    const newest = [...this.peerSlotsNow()].sort((x, y) => y[1].at - x[1].at).slice(0, PEER_SLOTS_KEPT);
    return Object.fromEntries(newest);
  }

  // a "note <WORD>" from connection a counted (true) or over its hour's share: counted on the host's attachment
  // by place (a ticket is kept across reconnects), so a game that reconnects, or the room's eviction from
  // memory, starts no new count. No host in the room: not counted
  playNoteAllowed(a) {
    const hosts = this.here("host");
    if (hosts.length === 0) {
      return false;
    }
    let h;
    try {
      h = hosts[0].deserializeAttachment();
    } catch {
      return false;
    }
    if (!h) {
      return false;
    }
    const now = Date.now();
    const was = h.playNotes;
    const w = was && typeof was.at === "number" && now - was.at < PLAY_NOTES_WINDOW_MS && was.by &&
              typeof was.by === "object" ? { at: was.at, n: was.n || 0, by: { ...was.by } }
                                         : { at: now, n: 0, by: {} };
    const key = a.ticket || a.role + (a.slot === null || a.slot === undefined ? "" : a.slot);
    const mineSoFar = w.by[key] || 0;
    if (w.n >= PLAY_NOTES_ROOM_MAX || mineSoFar >= PLAY_NOTES_MAX ||
        (mineSoFar === 0 && Object.keys(w.by).length >= PLAY_NOTES_PLACES)) {
      return false;
    }
    w.n++;
    w.by[key] = mineSoFar + 1;
    try {
      hosts[0].serializeAttachment({ ...h, playNotes: w });
    } catch {
      return false;
    }
    return true;
  }

  // the room's connections in a role, without those replaced by a reconnect
  here(role) {
    return this.ctx.getWebSockets(role).filter((ws) => {
      try {
        const a = ws.deserializeAttachment();
        return a && !a.replaced;
      } catch {
        return false;
      }
    });
  }

  // the Lobby told how many are here, and the listing while places are free (and the room's health counts)
  // opened: a connection just let in (its attachment): what it costs goes with this (OPEN_UNITS), and a new
  // player's advance (joined)
  async report(opened = null, joined = false) {
    const hosts = this.here("host");
    const playing = hosts.length + this.here("guest").length + this.here("seat").length + this.here("peer").length;
    const players = playing + this.here("watch").length;
    const a = hosts.length > 0 ? hosts[0].deserializeAttachment() : null;
    const max = a && a.list ? a.list.max || 2 : 2;
    const list = a && a.list && playing < max ? { ...a.list, playing } : null;
    const h = this.takeCounts();
    const body = { id: this.ctx.id.toString(), players, list };
    if (h) {
      body.h = h;
    }
    if (this.testRoom()) {
      body.test = true; // (a tools' room: not in the day's peak)
    }
    if (opened) {
      body.pay = { units: OPEN_UNITS, by: owedBy(opened, OPEN_UNITS), join: joined, ...this.whose(opened) };
    }
    if (list && a.pay) {
      body.from = a.pay; // (whose listing it is: LISTED_EACH)
    }
    try {
      this.heed(await askLobby(this.env, "/report", body));
    } catch {
      // the list is a nicety: the room works without it
      this.giveBack(h);
    }
  }

  // --- the room's health counts (HEALTH_GROUPS): in memory until the Lobby takes them ---

  tally(key, n = 1) {
    if (this.testRoom()) {
      return; // (the tools' rooms, &test=: never in /health)
    }
    this.counts = this.counts || {};
    this.counts[key] = (this.counts[key] || 0) + n;
  }

  // the counts so far, handed over (null when there are none)
  takeCounts() {
    const c = this.counts && Object.keys(this.counts).length > 0 ? this.counts : null;
    this.counts = {};
    if (c) {
      this.countsSentAt = Date.now();
    }
    return c;
  }

  giveBack(c) {
    if (c) {
      this.counts = addCounts(this.counts || {}, c);
    }
  }

  // counts with no report to ride on: on their own (one request, in the day's meter), at most once a minute
  async flushCounts() {
    if (!this.counts || Object.keys(this.counts).length === 0 ||
        Date.now() - (this.countsSentAt || 0) < HEALTH_FLUSH_MS) {
      return;
    }
    const h = this.takeCounts();
    try {
      await this.env.LOBBY.get(this.env.LOBBY.idFromName("lobby")).fetch("https://lobby/count", {
        method: "POST",
        body: JSON.stringify({ h }),
      });
    } catch {
      this.giveBack(h);
    }
  }

  // (the next release) a tools' room (netmatrix, relay_bridge: a connection's URL with &test=): nothing it does is
  // counted in /health. Known from a connection's attachment once the room's memory has gone
  testRoom() {
    if (this.test === undefined) {
      this.test = this.everyone().some((ws) => {
        try {
          const a = ws.deserializeAttachment();
          return !!(a && a.test);
        } catch {
          return false;
        }
      });
    }
    return this.test;
  }

  // the wait for a reconnect before an end is counted (env.RELAY_RESUME_KEEP_MS another: the tests' local relay)
  keepMs() {
    const v = Number(this.env && this.env.RELAY_RESUME_KEEP_MS);
    return v >= 1000 && v <= 3600e3 ? v : RESUME_KEEP_MS;
  }

  // a player's connection's end kept (not counted yet) for its reconnect: RESUME_KEEP_MS (null: counted now, as
  // in a runtime with no storage)
  async keepEnd(a, how) {
    const st = this.ctx.storage;
    if (!st || typeof st.put !== "function" || typeof st.setAlarm !== "function" || !a.ticket || this.testRoom()) {
      return null;
    }
    const at = Date.now();
    try {
      await st.put("e:" + a.ticket, { how, role: a.role, since: typeof a.since === "number" ? a.since : at,
                                      room: typeof a.room === "number" ? a.room : at, at,
                                      ...(a.turn && how !== "clean" ? { turn: a.turn } : {}) });
      await this.alarmBy(at + this.keepMs());
    } catch {
      return null;
    }
    return true;
  }

  // a reconnect's kept end taken back (its first connection's start and the room's), or null
  async takeEnd(ticket) {
    const st = this.ctx.storage;
    if (!st || typeof st.get !== "function" || !ticket) {
      return null;
    }
    try {
      const e = await st.get("e:" + ticket);
      if (!e || typeof e.since !== "number") {
        return null;
      }
      await st.delete("e:" + ticket);
      await st.delete("life"); // (the room goes on: its lifetime not over)
      return e;
    } catch {
      return null;
    }
  }

  async alarmBy(due) {
    const st = this.ctx.storage;
    const cur = typeof st.getAlarm === "function" ? await st.getAlarm() : null;
    if (cur === null || cur === undefined || cur > due) {
      await st.setAlarm(due);
    }
  }

  // the kept ends not taken back in RESUME_KEEP_MS: counted now (as they ended then), and the room's lifetime
  async alarm() {
    const st = this.ctx.storage;
    const now = Date.now();
    let next = null;
    const kept = await st.list({ prefix: "e:" });
    const done = [];
    for (const [k, e] of kept) {
      if (!e || typeof e.at !== "number" || now - e.at >= this.keepMs()) {
        done.push(k);
        if (e && typeof e.at === "number") {
          this.countEnd(e.role, e.how, e.since, e.at);
        }
        if (e && e.turn) {
          this.turnOver(e.turn); // (not coming back for its TURN credential)
        }
      } else {
        next = next === null ? e.at + this.keepMs() : Math.min(next, e.at + this.keepMs());
      }
    }
    if (done.length > 0) {
      await st.delete(done.slice(0, 128));
    }
    await this.turnLeft();
    const life = await st.get("life");
    if (life && typeof life.at === "number") {
      if (now - life.at >= this.keepMs() || kept.size === done.length) {
        if (typeof life.room === "number") {
          this.tally("life." + span(life.at - life.room));
        }
        await st.delete("life");
      } else {
        next = next === null ? life.at + this.keepMs() : Math.min(next, life.at + this.keepMs());
      }
    }
    // the tickets it gave (seeTicket): kept while anyone's here or may come back, SEEN_KEEP_MS after the newest when
    // nobody was ever seen to go (the relay restarted under the room)
    const seen = await st.get("seen");
    if (seen) {
      const newest = Math.max(0, ...Object.values(seen).map((t) => t.at || 0));
      if (this.inside().length > 0) {
        next = next === null ? now + SEEN_KEEP_MS : next;
      } else if (now - newest >= SEEN_KEEP_MS || (kept.size > 0 && kept.size === done.length)) {
        await st.delete("seen");
        await this.hosting();
        if (this.rec !== null) {
          this.rec = null; // (the room is over: its code anyone's)
          await this.keepHosts();
        }
      } else {
        next = next === null ? newest + SEEN_KEEP_MS : next;
      }
    }
    if (next !== null) {
      await st.setAlarm(next);
    }
    if (kept.size > 0 || life) {
      await this.report();
    }
  }

  // a connection's end, its length and (a host's) the room's end, counted
  countEnd(role, how, since, at) {
    this.tally("end." + how);
    if (role !== "watch" && typeof since === "number") {
      this.tally("session." + span(at - since));
    }
    if (role === "host") {
      this.tally("room_end.host_" + (how === "replaced" ? "other" : how)); // (0.7.0: why rooms end)
    }
  }

  // a game's guest_left / left_<WHY> note from connection ws (a guest's or a player's past 2): counted on the
  // connection itself, LEFT_NOTES_MAX at most, with or without a host (the host gone is one of the reasons)
  leftNoteAllowed(ws, a) {
    if (a.role !== "guest" && a.role !== "peer") {
      return false;
    }
    const n = a.leftNotes || 0;
    if (n >= LEFT_NOTES_MAX) {
      return false;
    }
    try {
      ws.serializeAttachment({ ...a, leftNotes: n + 1 });
    } catch {
      return false;
    }
    return true;
  }

  // a connection's end counted (once: the relay closing one counts it then, its close may never come back);
  // its attachment, marked
  ended(a, how) {
    if (!a || a.ended) {
      return a;
    }
    this.tally("end." + how);
    if (a.role !== "watch" && typeof a.since === "number") {
      this.tally("session." + span(Date.now() - a.since));
    }
    return { ...a, ended: true };
  }

  // the relay closes a connection for a guard (flood, too_long, bad_split): counted, then closed
  cut(ws, code, reason, how) {
    try {
      const a = ws.deserializeAttachment();
      if (a && !a.ended) {
        this.tally("guard." + how); // (once: messages already on their way find it ended)
        ws.serializeAttachment(this.ended(a, how));
      }
    } catch {
      // already closed
    }
    try {
      ws.close(code, reason);
    } catch {
      // already closed
    }
  }

  // the room's connections in every role, replaced or not
  everyone() {
    return ROLES.flatMap((r) => this.ctx.getWebSockets(r));
  }

  // the host told how many watch
  tellWatchers(host) {
    const n = this.here("watch").length;
    for (const h of host ? [host] : this.here("host")) {
      try {
        h.send("watch " + n);
      } catch {
        // closing
      }
    }
  }

  async fetch(request) {
    if (new URL(request.url).pathname === "/turnstop") {
      return this.turnStop(await request.json()); // (the Turn object's: the front door sends only /room/<CODE> here)
    }
    try {
      const params = new URL(request.url).searchParams;
      if (params.get("test") !== null) {
        this.test = true; // (a tools' room: testRoom)
      }
      this.giveBack(carriedCounts(request)); // (the Worker's, to go with this room's)
      const reconnect = params.get("role") !== "watch" && params.get("role") !== "seat" &&
                        params.get("ticket") !== null && TICKET.test(params.get("ticket"));
      if (reconnect) {
        this.tally("resume.asked");
      }
      const res = await this.open(request, params, reconnect);
      if (res.status !== 101) {
        // a refusal: by its reason (refusal()), and a reconnect's as expired or refused
        const why = res.why || "full";
        this.tally("refused." + why);
        if (reconnect) {
          this.tally(why === "removed" || why === "blocked" ? "resume.refused" : "resume.expired");
          if (why === "full") {
            res.headers.set(REFUSED_HEADER, "expired"); // (its place is another game's now)
          }
        }
        if (res.headers.get(DAY_HEADER) === null) { // (the day over: nothing more is asked of anyone)
          await this.flushCounts();
        }
      }
      return res;
    } catch (e) {
      this.tally("error.room_open");
      await this.flushCounts();
      throw e;
    }
  }

  async open(request, params, reconnect) {
    const role = params.get("role");
    let ticket = params.get("ticket");
    const pay = await shareKey(request, this.env);
    if (this.stopped(pay)) {
      // (closed for it a moment ago: heed)
      if (this.stop.all) {
        return dayOver();
      }
      const res = refusal("today", SHARE_SPENT, 429);
      if (this.stop.keys.get(pay) === "hard") {
        res.headers.set(HARD_HEADER, this.stop.day);
      }
      return res;
    }
    if (reconnect && this.paced && this.paced.has(ticket)) {
      return refusal("slow_room", "slow: that game sent far more than a game does", 403);
    }
    // who hosts: may this one? (asked again below, once nothing more is waited for)
    const words = params.get("hosts") === "1";
    const brought = int(params.get("n"), 1, 999999999);
    await this.hosting();
    const former = reconnect && this.rec !== null && (role === "guest" || role === "peer") && this.rec.was.includes(ticket);
    if (role === "host") {
      await this.lapse();
    }
    let claim = role === "host" ? this.mayHost(words, reconnect ? ticket : null, brought) : null;
    if (claim && claim.why) {
      return this.hostRefusal(claim, words);
    }
    ticket = (claim && claim.as) || ticket;
    // A new host, or a new player for a room that's there (not one coming back: a ticket this room gave): the
    // relay's day asked first. Nearly used, no new room; its network's share of it, neither
    const known = reconnect && (former || !!(claim && claim.taker) || (await this.knownTicket(role, ticket)));
    const caps = role === "host" && params.get("caps") === "1";
    let busy = false;
    if (!known && (role === "host" || (pay !== null && this.here("host").length > 0))) {
      const [used, limit, spent] = await this.budget(pay);
      if (used >= limit) {
        return dayOver();
      }
      if (spent || (role === "host" && used >= limit * FULL_AT)) {
        return refusal("today", spent ? SHARE_SPENT : DAY_OVER, 429);
      }
      busy = caps && used >= limit * BUSY_AT; // (a 0.5.1 host can be told so)
    }
    // a game the host removed: its ticket (or, blocked, its address) refused for the room's life
    let from = null;
    if (role === "guest" || role === "peer") {
      from = request.headers.get("CF-Connecting-IP") ? await addressHash(request, this.env, "room") : null;
      const hosts = this.here("host");
      const h = hosts.length > 0 ? hosts[0].deserializeAttachment() : null;
      if (h && reconnect && (h.refused || []).includes(ticket)) {
        return refusal("removed", "removed: the host removed you from the room", 403);
      }
      if (h && from !== null && (h.blocked || []).some((b) => b.h === from && b.until > Date.now())) {
        return refusal("blocked", "blocked: that room keeps this address out a while", 403);
      }
    }
    let here = this.here(role);
    let oldSlot = null; // (a peer's place, taken back)
    let oldSince = null; // (the place's first connection's start and the room's: one session across reconnects)
    let oldRoom = null;
    let oldTurn = null; // (its TURN credential's place: Room.turnAsk)
    let carried = null; // (a host's refusals, kept across its reconnect)
    // a reconnect: its ticket gives it the place of the connection it had
    if (reconnect && !(claim && claim.taker)) {
      for (const old of here) {
        const a = old.deserializeAttachment();
        if (a.ticket === ticket) {
          oldSlot = a.slot;
          if (a.refused || a.blocked || a.last || a.peerSlots || a.playNotes) {
            carried = { refused: a.refused, blocked: a.blocked, last: a.last, peerSlots: a.peerSlots,
                        playNotes: a.playNotes };
          }
          // (its session goes on in the new connection: not ended, its start kept)
          if (typeof a.since === "number") {
            oldSince = oldSince === null ? a.since : Math.min(oldSince, a.since);
          }
          if (typeof a.room === "number") {
            oldRoom = a.room;
          }
          oldTurn = a.turn || oldTurn;
          old.serializeAttachment({ ...a, ended: true, replaced: true });
          this.tally("resume.took_over"); // (the old connection was still there)
          try {
            old.close(4000, "Replaced");
          } catch {
            // already closed
          }
        }
      }
      here = this.here(role);
    }
    if (reconnect && role === "peer" && oldSlot === null) {
      // (its connection already gone: the place it left, if still free)
      const kept = this.peerSlotsNow().get(ticket);
      if (kept) {
        const taken = here.map((ws) => ws.deserializeAttachment().slot);
        if (!taken.includes(kept.slot)) {
          oldSlot = kept.slot;
        }
      }
    }
    if (role === "host" && here.length > 0 && !claim.taker) {
      return this.hostRefusal({ why: "host_taken" }, words);
    }
    if (role === "guest" || role === "watch" || role === "seat" || role === "peer") {
      if (this.here("host").length === 0) {
        return refusal("no_host", "No one is hosting that room", 404);
      }
      if (role === "peer" && here.length >= MAX_PEERS) {
        return refusal("full", "That room has as many players as it can", 409);
      }
      if (role === "guest" && here.length > 0) {
        return refusal("full", "That room is full", 409);
      }
      if (role === "watch" && here.length >= MAX_WATCHERS) {
        return refusal("watch_full", "As many are watching that room as can", 409);
      }
      if (role === "seat" && here.length >= MAX_SEATS) {
        return refusal("full", "That room has as many players as it can", 409);
      }
    }
    const mine = role === "watch" || role === "seat" ? null : reconnect && !former && !(claim && claim.fresh) ? ticket : newTicket();
    // a seat's place in the room (0 or 1): the host knows its messages by it
    let slot = null;
    if (role === "seat") {
      const taken = here.map((ws) => ws.deserializeAttachment().slot);
      slot = taken.includes(0) ? 1 : 0;
    }
    if (role === "peer") {
      // a reconnect takes back its place (the old connection's, closed above); a new one the first free
      if (oldSlot !== null && oldSlot !== undefined) {
        slot = oldSlot;
      } else {
        const taken = here.map((ws) => ws.deserializeAttachment().slot);
        slot = taken.includes(0) ? 1 : 0;
      }
      this.peerSlotsNow().set(mine, { slot, at: Date.now() });
    }
    const pair = new WebSocketPair();
    // a host's listing: the whole code, its name, the game and version it plays
    let list = null;
    const secret = params.get("list");
    if (role === "host" && secret !== null && SECRET.test(secret) && GAME.test(params.get("game") || "") &&
        VERSION.test(params.get("v") || "")) {
      const half = new URL(request.url).pathname.split("/").pop();
      const max = Math.min(Math.max(Number(params.get("max")) || 2, 2), 2 + MAX_SEATS);
      list = { code: half + secret, name: cleanName(params.get("name")), game: params.get("game"),
               v: params.get("v"), max };
    }
    const framed = role === "host" && params.get("framed") === "1";
    // the health counts: a join (or a reconnect's place taken back), a new room and its kind (a framed host
    // plays "sync what matters", any other lockstep), and since when the room has had anyone in it (room:
    // carried on every connection, for its lifetime when the last one goes)
    // a reconnect whose first connection closed: its end, kept for it (keepEnd), taken back
    const kept = reconnect && !former && oldSince === null ? await this.takeEnd(claim && claim.taker ? claim.at.t : ticket) : null;
    if (kept) {
      oldSince = kept.since;
      oldRoom = typeof kept.room === "number" ? kept.room : null;
      oldTurn = kept.turn || null;
    }
    if (role === "host") {
      claim = this.mayHost(words, reconnect ? ticket : null, brought); // (another may have come in while storage was read)
      if (claim.why || (this.here("host").length > 0 && !claim.taker)) {
        return this.hostRefusal(claim.why ? claim : { why: "host_taken" }, words);
      }
      if (claim.taker) {
        const a = this.makeRoomFor(claim);
        if (a) {
          oldSince = typeof a.since === "number" ? a.since : oldSince; // (its session goes on)
          oldRoom = typeof a.room === "number" ? a.room : oldRoom;
        }
        oldTurn = null; // (a new place's, for a new credential)
      }
    }
    let room = oldRoom !== null ? Math.min(oldRoom, Date.now()) : Date.now();
    for (const ws of this.everyone()) {
      const o = ws.deserializeAttachment();
      if (o && typeof o.room === "number" && o.room < room) {
        room = o.room;
      }
    }
    if (reconnect && !former) {
      this.tally("resume.ok");
    } else {
      this.tally("join." + role);
      if (role === "host") {
        this.tally("rooms.opened");
        this.tally(list ? "rooms.listed" : "rooms.private");
        this.tally(framed ? "rooms.sync" : "rooms.lockstep");
        if (caps) {
          this.tally("rooms.split");
        }
      }
    }
    if (busy) {
      this.tally("guard.busy_told");
    }
    this.ctx.acceptWebSocket(pair[1], [role]);
    // (n: what came in on it, counted for the day from its connection, a request: 20 twentieths)
    const since = oldSince !== null ? oldSince : Date.now();
    const attachment = framed ? { role, since, ticket: mine, list, slot, framed }
                              : { role, since, ticket: mine, list, slot };
    attachment.room = room;
    if (this.test) {
      attachment.test = true;
    }
    if (caps) {
      attachment.caps = true;
    }
    if (from !== null) {
      attachment.from = from; // (a guest's or peer's address, hashed: for the host's "drop ... block")
    }
    if (role === "host" && carried) {
      Object.assign(attachment, carried);
    }
    if (pay !== null) {
      attachment.pay = pay; // (whose share of the day it uses: a hash)
    }
    if (oldTurn !== null) {
      attachment.turn = oldTurn;
    }
    if (words) {
      attachment.hosts = true; // (knows the words of who hosts)
      attachment.opened = Date.now();
    }
    if (busy) {
      attachment.warned = { day: today(), busy: true, ends: WARN_MINUTES + 1 };
    }
    // (its messages; the connection itself goes with the report, OPEN_UNITS. A change of host is a row more)
    const said = role === "host" ? this.hostNow(claim, words, brought, mine, ticket) : null;
    attachment.n = said !== null && said.wrote ? ROW_UNITS : 0;
    if (said !== null && said.left) {
      // (the host's before it, or its own from before it was away)
      const { refused, blocked } = said.left;
      attachment.refused = [...new Set([...(attachment.refused || []), ...refused])].slice(-MAX_REFUSED);
      attachment.blocked = [...(attachment.blocked || []), ...blocked].slice(-MAX_REFUSED);
      if (claim.taker) {
        attachment.list = attachment.list || said.left.list;
      }
    }
    if (claim && claim.taker) {
      attachment.last = Object.fromEntries(this.places().map(([p, a]) => [p, a.ticket]));
      attachment.peerSlots = this.peerSlotsSaved();
    }
    if (former && this.rec !== null) { // (that ticket is used up: this place's from now on)
      this.rec = { ...this.rec, was: this.rec.was.filter((t) => t !== ticket),
                   used: [...this.rec.used, [ticket, mine]].slice(-HOSTS_WERE) };
      attachment.n = ROW_UNITS;
    }
    pair[1].serializeAttachment(attachment);
    if (former) {
      await this.keepHosts();
    }
    if (role === "guest" || role === "peer") {
      // the host keeps each place's last ticket: a "drop" that finds the place empty (its game left first, as a
      // told removed player's does) still refuses that ticket for the room's life
      const hosts = this.here("host");
      if (hosts.length > 0) {
        const h = hosts[0].deserializeAttachment();
        const key = role === "guest" ? "guest" : "peer" + slot;
        const next = { ...h, last: { ...(h.last || {}), [key]: mine } };
        if (role === "peer") {
          next.peerSlots = this.peerSlotsSaved();
        }
        hosts[0].serializeAttachment(next);
      }
    }
    if (role === "watch" || role === "seat") {
      this.tellWatchers(null);
      await this.report(attachment, true);
      return new Response(null, { status: 101, webSocket: pair[0] });
    }
    const address = request.headers.get("CF-Connecting-IP");
    if (address) {
      pair[1].send("you " + address);
    }
    pair[1].send("ticket " + mine);
    if (words && this.rec !== null) {
      pair[1].send(role === "host" ? "hosting " + this.rec.n : this.hostWord("same"));
    }
    if (said !== null && this.rec !== null) {
      for (const [, , ws] of this.places()) {
        this.tell(ws, this.hostWord(said.from));
      }
    }
    if (framed) {
      pair[1].send("framed");
      const where = request.headers.get("X-Papercut-Where") || "";
      if (WHERE.test(where)) {
        pair[1].send("where " + where); // (0.5.0+ hosts only: older games are never sent a new word)
      }
    }
    if (caps) {
      pair[1].send("caps split");
      if (busy) {
        pair[1].send("busy");
      }
    }
    if (role === "host" && this.here("watch").length > 0) {
      this.tellWatchers(pair[1]);
    }
    // peers (players 3 and 4): the host told "peer <place>" for each, each peer "peer" (the host's here)
    if (role === "peer") {
      const hosts = this.here("host");
      if (hosts.length > 0) {
        try {
          pair[1].send("peer");
          hosts[0].send("peer " + slot);
        } catch {
          // closing
        }
      }
      await this.seeTicket(role, mine);
      await this.report(attachment, !known);
      return new Response(null, { status: 101, webSocket: pair[0] });
    }
    if (role === "host") {
      for (const p of this.here("peer")) {
        try {
          p.send("peer");
          pair[1].send("peer " + p.deserializeAttachment().slot);
        } catch {
          // closing
        }
      }
    }
    const other = this.here(role === "host" ? "guest" : "host");
    if (other.length > 0) {
      try {
        pair[1].send("peer");
        other[0].send("peer");
      } catch {
        // closing
      }
    }
    if (said !== null && said.wrote) {
      await this.keepHosts();
    }
    await this.seeTicket(role, mine);
    await this.report(attachment, !known);
    return new Response(null, { status: 101, webSocket: pair[0] });
  }

  // --- who hosts (HOST_WORDS) ---
  //
  // "hosts" in the room's storage (a room asleep or restarted still knows): { n, ticket: its host's, by: the ticket it took
  // the room with, own: that was its own place's, fresh: it has sent no "succ" yet, succ: [{ t: a named ticket, p: its place, gone: when it closed, clean: by a leave }],
  // pass: { t, p, until } or null, empty: since when the place is (null: it isn't), left: { refused, blocked, list }
  // its last host's while empty, was: the earlier hosts' tickets, used: [such a ticket, the place's it was changed for],
  // out: those a host dropped, clean: the host left by itself, bare: since when nobody at all is seen here }. A game without
  // the words is never named and never hosts here (0.7.0's can't play with these). None for a room such a game opened: there
  // whoever finds the place empty may have it, as before 0.7.1. It goes with the room's tickets ("seen"),
  // once the room has been empty RESUME_KEEP_MS

  async hosting() {
    if (this.rec !== undefined) {
      return;
    }
    const st = this.ctx.storage;
    const got = st && typeof st.get === "function" ? await st.get("hosts") : null;
    if (this.rec === undefined) { // (or read by another meanwhile, and changed since)
      this.rec = got && typeof got === "object" ? got : null;
    }
  }

  async keepHosts() {
    const st = this.ctx.storage;
    if (st && typeof st.put === "function") {
      await (this.rec === null ? st.delete("hosts") : st.put("hosts", this.rec));
    }
  }

  // The room is over, its code anyone's, once nobody is there or is to come back: all of them left by themselves and no
  // pass is under way, or RESUME_KEEP_MS after nobody was first seen here (a relay restart leaves no close behind)
  async lapse() {
    const r = this.rec;
    const now = Date.now();
    if (r === null || this.inside().length > 0 || (r.pass && r.pass.until > now)) {
      return;
    }
    const st = this.ctx.storage;
    const ends = st && typeof st.list === "function" ? [...(await st.list({ prefix: "e:" })).values()] : [];
    if (this.rec !== r || this.inside().length > 0) {
      return; // (someone came in meanwhile)
    }
    const late = (at) => now - at >= this.keepMs();
    const left = r.empty !== null && r.clean && ends.every((e) => e.how === "clean" || late(e.at)) &&
                 r.succ.every((e) => e.gone && (e.clean || late(e.gone)));
    if (left || (r.bare && late(r.bare) && ends.every((e) => late(e.at)))) {
      this.rec = null;
      await this.keepHosts();
      if (st && typeof st.delete === "function") {
        await st.delete("seen");
      }
    } else if (!r.bare) {
      this.rec = { ...r, bare: now };
      this.unsaved = true;
    }
  }

  // May a game with that ticket (null: none) and number be the host now? { from } (the "host" word's; as: the ticket it is
  // to go by; fresh: it gets a new one; taker: whoever hosts goes, at: { t, p } its naming), or { why, wait: ms until it may } not
  mayHost(words, ticket, n) {
    const r = this.rec;
    if (r === null) {
      // (the two kinds of room never mix: 0.7.0's players keep their room between themselves)
      const others = words && [...this.here("host"), ...this.here("guest"), ...this.here("peer")]
        .some((ws) => !ws.deserializeAttachment().hosts);
      return others ? { why: this.here("host").length > 0 ? "host_taken" : "not_named" } : { from: "new" };
    }
    const now = Date.now();
    const there = this.here("host");
    if (there.length === 0 && r.empty === null) {
      this.rec = { ...r, empty: now, clean: false }; // (the relay restarted under it: nobody saw it go)
      this.unsaved = true;
    }
    if (!words) {
      return { why: there.length > 0 ? "host_taken" : "not_named" };
    }
    const empty = there.length === 0 ? now - this.rec.empty : -1;
    const own = ticket !== null && ticket === r.ticket;
    if (own || (ticket !== null && ticket === r.by && (r.own || r.fresh))) {
      return { from: "same", as: r.ticket }; // (by: it took the room, and its welcome was lost)
    }
    // (an earlier host: its ticket not used up, or used up and the host after it gone before it named anyone)
    const used = ticket !== null && r.fresh && !r.out.includes(ticket) ? r.used.find(([t]) => t === ticket) : undefined;
    if (ticket !== null && there.length === 0 && (used || r.was.includes(ticket))) {
      return empty >= OLD_HOST_MS ? { from: "old", fresh: true, taker: true, at: { t: used ? used[1] : ticket } }
                                  : { why: "host_wait", wait: OLD_HOST_MS - empty };
    }
    if (n !== null && n < r.n) {
      return { why: "old_host" };
    }
    if (ticket !== null && r.pass && r.pass.until > now && r.pass.t === ticket) {
      return { from: r.pass.p, fresh: true, taker: true, at: r.pass };
    }
    const at = ticket !== null ? r.succ.find((e) => e.t === ticket && this.stillNamed(e)) : undefined;
    const may = !!at && (there.length > 0 ? there.every((ws) => this.silent(ws)) : empty >= HOST_KEEP_MS);
    if (may) {
      return { from: at.p, fresh: true, taker: true, at };
    }
    return there.length > 0 ? { why: "host_taken" }
         : at ? { why: "host_wait", wait: HOST_KEEP_MS - empty } : { why: "not_named" };
  }

  // (a name lasts while its place may be taken back)
  stillNamed(e) {
    return !e.gone || Date.now() - e.gone < this.keepMs() || this.places().some(([, a]) => a.ticket === e.t);
  }

  // Is this host's connection a dead one? Quiet for HOST_SILENT_MS it's asked ("here?"); no word since, HERE_MS after
  // that: it is. (Cloudflare may keep a connection whose other end is gone for minutes)
  silent(ws) {
    const a = ws.deserializeAttachment();
    const now = Date.now();
    const heard = Math.max(a.opened || 0, (a.r && a.r.t) || 0);
    if (now - heard < HOST_SILENT_MS) {
      return false;
    }
    if (a.asked && a.asked >= heard) {
      return now - a.asked >= HERE_MS;
    }
    ws.serializeAttachment({ ...a, asked: now });
    this.tell(ws, "here?");
    return false;
  }

  // a word to one that knows them
  tell(ws, word) {
    try {
      if ((ws.deserializeAttachment() || {}).hosts) {
        ws.send(word);
      }
    } catch {
      // closing
    }
  }

  hostWord(from) {
    return "host " + this.rec.n + " " + from;
  }

  // the players in their places: ["guest" | "peer0" | "peer1", the attachment, the connection]
  places() {
    return [...this.here("guest"), ...this.here("peer")].map((ws) => {
      const a = ws.deserializeAttachment();
      return [a.role === "guest" ? "guest" : "peer" + a.slot, a, ws];
    });
  }

  // (every game knows "has a host" in the words; those with &hosts=1 get the number on a second line)
  async hostRefusal({ why, wait = 0 }, words) {
    if (this.unsaved) {
      this.unsaved = false;
      await this.keepHosts();
    }
    const there = this.here("host").length > 0;
    return refusal(why, (there ? "That room has a host" : "That room has a host, who is away") +
                        (words && this.rec ? "\nhost " + this.rec.n + (there ? " here" : " empty " + Math.ceil(wait / 1000)) : ""), 409);
  }

  // the one taking the place on is out of its own, the host before it (one that passed it on, or a dead connection) out of
  // the room; the taker's attachment as a player, or null (it had gone from its place already)
  makeRoomFor(claim) {
    const passed = claim.at === this.rec.pass;
    this.peerSlotsNow(); // (from the old host's connection, while it's there)
    for (const ws of this.here("host")) {
      const a = ws.deserializeAttachment();
      this.rec = { ...this.rec, left: this.leaves(a) };
      if (passed) {
        this.tell(ws, "passed " + (this.rec.n + 1));
      }
      ws.serializeAttachment({ ...this.ended(a, passed ? "clean" : "dropped"), replaced: true });
      this.turnOver(a.turn);
      try {
        ws.close(passed ? 4004 : 4000, passed ? "Passed" : "Replaced");
      } catch {
        // already closed
      }
    }
    let was = null;
    for (const [, a, ws] of this.places()) {
      if (a.ticket === claim.at.t) {
        was = a;
        ws.serializeAttachment({ ...a, ended: true, replaced: true });
        this.turnOver(a.turn);
        try {
          ws.close(4000, "Replaced");
        } catch {
          // already closed
        }
      }
    }
    this.peerSlotsNow().delete(claim.at.t);
    return was;
  }

  // what a host's connection leaves to the next
  leaves(a) {
    return { refused: a.refused || [], blocked: (a.blocked || []).filter((b) => b.until > Date.now()), list: a.list || null };
  }

  // the record with this host in it (ticket: its own from now on, by: the one it brought): { from, wrote: to be kept, left:
  // what the one before it left }
  hostNow(claim, words, brought, ticket, by) {
    const r = this.rec;
    this.unsaved = false;
    const first = { ticket, by: null, own: false, fresh: false, succ: [], pass: null, empty: null, left: null, was: [], used: [],
                    out: [], clean: false, bare: null };
    if (r === null) {
      if (words) { // (a room's first, or one back in a room the relay has forgotten: on from its number)
        this.rec = { ...first, n: brought || 1 };
      }
      return { from: "new", wrote: words, left: null };
    }
    if (claim.from === "same") {
      this.rec = { ...r, empty: null, left: null, clean: false, bare: null };
      return { from: "same", wrote: r.empty !== null || r.bare !== null, left: r.left };
    }
    // (until this host sends its own names, the ones before it stand: it may be gone before its players are linked to it)
    this.rec = { ...first, n: r.n + 1, out: r.out, fresh: true, by, own: claim.from !== "old",
                 succ: r.succ.filter((e) => e.t !== claim.at.t && this.stillNamed(e)),
                 was: [r.ticket, ...r.was].filter((t) => t !== by).slice(0, HOSTS_WERE), used: r.used.filter(([t]) => t !== by) };
    return { from: claim.from, wrote: true, left: r.left };
  }

  // a connection gone: the host's place empty from now, or a named one's name good for a while. The rows written, in units
  async hostLeft(a, how) {
    await this.hosting();
    const r = this.rec;
    if (r === null || !a.ticket) {
      return 0;
    }
    if (a.role === "host" && a.ticket === r.ticket && this.here("host").length === 0) {
      this.rec = { ...r, empty: Date.now(), left: this.leaves(a), clean: how === "clean" };
    } else if (a.role !== "host" && r.succ.some((e) => e.t === a.ticket)) {
      this.rec = { ...r, succ: r.succ.map((e) => (e.t === a.ticket ? { ...e, gone: Date.now(), clean: how === "clean" } : e)) };
    } else {
      return 0;
    }
    await this.keepHosts();
    return ROW_UNITS;
  }

  // the host's own words; true when it was one
  async hostSays(ws, message) {
    const m = message.match(HOST_WORDS);
    if (!m && message !== "over" && message !== "here") {
      return false;
    }
    await this.hosting();
    const a = ws.deserializeAttachment();
    const r = this.rec;
    if (message === "here" || r === null || !a || !a.hosts || a.replaced || a.ended || a.ticket !== r.ticket) {
      return true;
    }
    if (message === "over") {
      ws.serializeAttachment({ ...a, n: (a.n || 0) + 2 * ROW_UNITS });
      this.rec = null;
      await this.keepHosts();
      const st = this.ctx.storage;
      if (st && typeof st.delete === "function") {
        await st.delete("seen");
      }
      return true;
    }
    const names = [...new Set(m[2].split(" ").filter((p) => p !== ""))];
    const there = new Map(this.places().map(([p, o]) => [p, o.hosts ? { t: o.ticket, p } : null]));
    const found = names.map((p) => {
      // (a place whose game is away a moment: the last one's in it, as it was named before)
      const t = (a.last || {})[p];
      const was = r.succ.find((e) => e.t === t);
      return there.has(p) ? there.get(p) : t ? { t, p, gone: (was && was.gone) || Date.now(), clean: !!was && !!was.clean } : null;
    }).filter((e) => e !== null && !r.out.includes(e.t));
    const next = m[1] === "succ" ? { ...r, succ: found, fresh: false }
               : { ...r, pass: found.length > 0 ? { ...found[0], until: Date.now() + PASS_MS } : null };
    const changed = JSON.stringify(next) !== JSON.stringify(r);
    this.rec = next;
    if (m[1] === "succ") {
      this.tell(ws, ["succ", ...found.map((e) => e.p)].join(" "));
    }
    if (changed) {
      ws.serializeAttachment({ ...a, n: (a.n || 0) + ROW_UNITS }); // (a row written: in the day's count)
      await this.keepHosts();
    }
    return true;
  }

  // A game the host dropped: never named again, nor let back by the ticket it once hosted with. That ticket, or none
  dropped(ticket) {
    const r = this.rec;
    if (!r || !ticket || r.out.includes(ticket)) {
      return [];
    }
    const once = r.used.filter(([, t]) => t === ticket).map(([t]) => t);
    this.rec = { ...r, succ: r.succ.filter((e) => e.t !== ticket), pass: r.pass && r.pass.t === ticket ? null : r.pass,
                 out: [...r.out, ticket, ...once].slice(-OUT_KEPT) };
    return once;
  }

  // the host's "drop guest" / "drop peer <N>" [block]: that game out of its place, refused after (true: someone went)
  drop(host, a, which, place, block) {
    const now = Date.now();
    this.tally(block ? "guard.drop_block" : "guard.drop");
    const gone = which === "guest" ? this.here("guest")
                                   : this.here("peer").filter((p) => p.deserializeAttachment().slot === place);
    if (gone.length === 0) {
      // (left already, as a told removed player's game does at once: its last ticket refused all the same)
      const last = (a.last || {})[which === "guest" ? "guest" : "peer" + place];
      const once = this.dropped(last);
      if (!block && last && !(a.refused || []).includes(last)) {
        host.serializeAttachment({ ...a, refused: [...(a.refused || []), ...once, last].slice(-MAX_REFUSED) });
      }
      return false;
    }
    const refused = [...(a.refused || [])];
    const blocked = (a.blocked || []).filter((b) => b.until > now);
    for (const ws of gone) {
      const t = ws.deserializeAttachment();
      const once = this.dropped(t.ticket);
      if (!block && t.ticket && !refused.includes(t.ticket)) {
        refused.push(...once, t.ticket);
      }
      if (block && t.from) {
        blocked.push({ h: t.from, until: now + BLOCK_MS });
      }
      // (out of the room now, as a replaced one: its close later tells no one again)
      ws.serializeAttachment({ ...this.ended(t, block ? "blocked" : "removed"), replaced: true });
      this.turnOver(t.turn);
      try {
        ws.close(block ? 4002 : 4001, block ? "No key" : "Removed");
      } catch {
        // already closed
      }
    }
    host.serializeAttachment({ ...a, refused: refused.slice(-MAX_REFUSED), blocked: blocked.slice(-MAX_REFUSED) });
    try {
      host.send(which === "guest" ? "gone" : "peergone " + place);
    } catch {
      // closing
    }
    return true;
  }

  async webSocketMessage(ws, message) {
    try {
      await this.message(ws, message);
    } catch (e) {
      this.tally("error.room_message");
      throw e;
    } finally {
      if (this.counts && Object.keys(this.counts).length > 0) {
        await this.flushCounts(); // (a guard fired, an error: at most once a minute)
      }
    }
  }

  async message(ws, message) {
    // (every message in is part of the day, whatever it is; the same count says when one floods)
    const [units, fast] = this.count(ws, typeof message === "string" ? message.length : message.byteLength);
    if (fast) {
      // (far more than any game sends: every message is billed, so the sender's closed)
      this.cut(ws, 1008, "Too fast", "flood");
    } else {
      await this.pass(ws, message);
    }
    if (units > 0) {
      let a = null;
      try {
        a = ws.deserializeAttachment();
      } catch {
        // closing
      }
      await this.meter(units, a);
    }
  }

  // a host's SPLIT message: each part to its player, as that host's own message to it would go; 0 when
  // the message isn't one (or the host never asked); -1 a bad one (the host closed, nothing sent)
  split(ws, message) {
    const b = new Uint8Array(message);
    if (b.length < 4 || b[0] !== SPLIT || b[1] !== SPLIT || b[2] !== SPLIT || b[3] !== SPLIT) {
      return 0;
    }
    const parts = [];
    let at = 4;
    while (at < b.length) {
      if (b.length - at < 5) {
        return -1;
      }
      const place = b[at];
      const n = (b[at + 1] | (b[at + 2] << 8) | (b[at + 3] << 16) | (b[at + 4] << 24)) >>> 0;
      at += 5;
      if (n === 0 || n > b.length - at || (place !== 0xff && place >= MAX_PEERS)) {
        return -1;
      }
      parts.push([place, message.slice(at, at + n)]);
      at += n;
    }
    if (parts.length === 0) {
      return -1;
    }
    for (const [place, part] of parts) {
      const to = place === 0xff ? this.here("guest")
                                : this.here("peer").filter((p) => p.deserializeAttachment().slot === place);
      for (const p of to) {
        try {
          p.send(part);
        } catch {
          // closing
        }
      }
    }
    return 1;
  }

  async pass(ws, message) {
    if (typeof message === "string") {
      // a listed host's refresh ("list"), a host's "drop ...", a game's "note <WORD>" (0.7.0: a play count)
      const a = ws.deserializeAttachment();
      const note = a && !a.replaced && a.role !== "watch" ? message.match(PLAY_NOTE) : null;
      if (note) {
        // (the next release) a guest's own leave, "guest_left" and "left_<WHY>": counted on its connection, the
        // host there or not (the host gone is one of the reasons); the others on the host's (playNoteAllowed)
        const key = note[1].startsWith("left_") ? "left." + note[1].slice(5) : "play." + note[1];
        const leaving = note[1] === "guest_left" || key.startsWith("left.");
        if (HEALTH_KEYS.has(key) && (leaving ? this.leftNoteAllowed(ws, a) : this.playNoteAllowed(a))) {
          this.tally(key);
          await this.flushCounts();
        }
        return;
      }
      if (message === "list" && a && a.role === "host" && !a.replaced && a.list &&
          Date.now() - (a.listAt || 0) >= LIST_GAP_MS) {
        ws.serializeAttachment({ ...a, listAt: Date.now() }); // (each is a request to the Lobby)
        await this.report();
      }
      if (a && a.role === "host" && a.hosts && (await this.hostSays(ws, message))) {
        return;
      }
      const d = a && a.role === "host" && !a.replaced ? message.match(DROP) : null;
      if (d && (d[1] === "guest" || Number(d[2]) < MAX_PEERS)) {
        await this.hosting();
        const rec = this.rec;
        const went = this.drop(ws, ws.deserializeAttachment(), d[1] === "guest" ? "guest" : "peer", d[2] === undefined ? null : Number(d[2]), !!d[3]);
        if (this.rec !== rec) {
          const h = ws.deserializeAttachment();
          ws.serializeAttachment({ ...h, n: (h.n || 0) + ROW_UNITS });
          await this.keepHosts();
        }
        if (went) {
          await this.report();
          await this.turnLeft();
        }
      }
      if (message === "turn" && a && !a.replaced && !a.ended && a.ticket) {
        await this.turnAsk(ws, a);
      }
      return;
    }
    const { role, replaced, slot } = ws.deserializeAttachment();
    if (replaced || role === "watch") {
      return; // a watcher's go nowhere (it sends none)
    }
    // (no cut after ROOM_LIFETIME_MS any more: a long evening's room went on through a reconnect anyway, and
    // the games now take a 1009 as "come back at once"; the Lobby still lets a listing go after it)
    if (message.byteLength > MAX_MESSAGE) {
      this.cut(ws, 1009, "Too long", "too_long");
      return;
    }
    if (role === "peer" && message.byteLength > MAX_FRAMED) {
      this.cut(ws, 1009, "Too long", "too_long");
      return;
    }
    if (role === "seat" || role === "peer") {
      // to the host, as one of the stream's messages: its length, FROM_SEAT (FROM_PEER), the place,
      // the message
      const hosts = this.here("host");
      if (hosts.length > 0) {
        const wrapped = new Uint8Array(6 + message.byteLength);
        const total = 2 + message.byteLength;
        wrapped[0] = total & 0xff;
        wrapped[1] = (total >>> 8) & 0xff;
        wrapped[2] = (total >>> 16) & 0xff;
        wrapped[3] = (total >>> 24) & 0xff;
        wrapped[4] = role === "peer" ? FROM_PEER : FROM_SEAT;
        wrapped[5] = slot;
        wrapped.set(new Uint8Array(message), 6);
        try {
          hosts[0].send(wrapped.buffer);
        } catch {
          // closing
        }
      }
      return;
    }
    if (role === "host" && ws.deserializeAttachment().caps) {
      const r = this.split(ws, message);
      if (r < 0) {
        this.cut(ws, 1007, "Bad split", "bad_split");
        return;
      }
      if (r > 0) {
        return;
      }
    }
    if (role === "host" && message.byteLength >= 4) {
      // to one peer: TO_PEER three times, its place, then the message (no stream message starts so: as
      // a length it would be over MAX_MESSAGE)
      const head = new Uint8Array(message, 0, 4);
      if (head[0] === TO_PEER && head[1] === TO_PEER && head[2] === TO_PEER && head[3] < MAX_PEERS) {
        for (const p of this.here("peer")) {
          if (p.deserializeAttachment().slot === head[3]) {
            try {
              p.send(message.slice(4));
            } catch {
              // closing
            }
          }
        }
        return;
      }
    }
    if (role === "host" && isWatchMessage(message)) {
      const body = message.slice(4);
      for (const w of [...this.here("watch"), ...this.here("seat")]) {
        try {
          w.send(body);
        } catch {
          // closing
        }
      }
      return;
    }
    const other = this.here(role === "host" ? "guest" : "host");
    if (other.length > 0) {
      const to = role === "guest" ? other[0].deserializeAttachment() : null;
      if (to && to.framed) {
        // a framed host's guest: its message wrapped (its length, FROM_GUEST, the message)
        if (message.byteLength > MAX_FRAMED) {
          this.cut(ws, 1009, "Too long", "too_long");
          return;
        }
        const wrapped = new Uint8Array(5 + message.byteLength);
        const total = 1 + message.byteLength;
        wrapped[0] = total & 0xff;
        wrapped[1] = (total >>> 8) & 0xff;
        wrapped[2] = (total >>> 16) & 0xff;
        wrapped[3] = (total >>> 24) & 0xff;
        wrapped[4] = FROM_GUEST;
        wrapped.set(new Uint8Array(message), 5);
        try {
          other[0].send(wrapped.buffer);
        } catch {
          // closing
        }
        return;
      }
      try {
        other[0].send(message);
      } catch {
        // closing
      }
    }
  }

  async webSocketClose(ws, code) {
    try {
      await this.leave(ws, code);
      await this.turnLeft(); // (after the others are told: Cloudflare may be slow)
    } catch (e) {
      this.tally("error.room_close");
      await this.flushCounts();
      throw e;
    }
  }

  async leave(ws, code) {
    let a = null;
    try {
      a = ws.deserializeAttachment();
    } catch {
      a = null;
    }
    if (!a) {
      return;
    }
    const { role, replaced, slot } = a;
    // how it ended (unless the relay ended it and counted it then: ended): a leave (1000, or 1005 no code), the
    // other end going away (1001: a restart, a page closed), a drop (1006 no close at all, 1011 an error,
    // 1015 TLS), a reconnect taking its place (replaced), anything else
    // (the next release: 4003, the browser build's own going away)
    const how = replaced ? "replaced" : code === 1000 || code === 1005 ? "clean" : code === 1001 || code === 4003 ? "away"
              : code === 1006 || code === 1011 || code === 1015 ? "dropped" : "other";
    this.tally("close." + (HEALTH_KEYS.has("close.c" + code) ? "c" + code : "other"));
    // (the next release) a player's place that may be taken back with its ticket: its end kept a while, counted
    // only if it isn't (keepEnd); one the relay ended (counted then) or replaced (its session goes on) not again
    const keep = !replaced && !a.ended && a.ticket && role !== "watch" && role !== "seat" ? await this.keepEnd(a, how)
                                                                                          : null;
    try {
      ws.serializeAttachment({ ...(keep ? { ...a, ended: true } : this.ended(a, how)), replaced: true, n: 0 });
    } catch {
      // already closed
    }
    const rows = replaced ? 0 : await this.hostLeft(a, how);
    await this.meter((a.n || 0) + rows, a); // (what came in on it since the Lobby was last told)
    try {
      ws.close(code === 1005 ? 1000 : code, "Bye");
    } catch {
      // already closed
    }
    if (replaced) {
      return; // its place is the new connection's: nobody left
    }
    if (!keep || how === "clean") {
      this.turnOver(a.turn);
    }
    if (role === "peer" && a.ticket && slot !== null && slot !== undefined) {
      this.peerSlotsNow().set(a.ticket, { slot, at: Date.now() });
      const hosts = this.here("host");
      if (hosts.length > 0) {
        try {
          const h = hosts[0].deserializeAttachment();
          hosts[0].serializeAttachment({ ...h, peerSlots: this.peerSlotsSaved() });
        } catch {
          // closing
        }
      }
    }
    if (role === "host" && !keep) {
      this.tally("room_end.host_" + (how === "replaced" ? "other" : how)); // (0.7.0: why rooms end)
    }
    if (typeof a.room === "number" && this.everyone().every((o) => (o.deserializeAttachment() || {}).replaced)) {
      // (the room's last one gone: how long it had anyone in it; kept a while too when a place may be taken back)
      const st = this.ctx.storage;
      let later = false;
      if (st && typeof st.list === "function" && !this.testRoom()) {
        try {
          if ((await st.list({ prefix: "e:", limit: 1 })).size > 0) {
            await st.put("life", { room: a.room, at: Date.now() });
            later = true;
          }
        } catch {
          later = false;
        }
      }
      if (!later) {
        this.tally("life." + span(Date.now() - a.room));
      }
    }
    await this.report();
    if (role === "watch") {
      this.tellWatchers(null);
      return;
    }
    if (role === "seat" || role === "peer") {
      for (const h of this.here("host")) {
        try {
          h.send((role === "peer" ? "peergone " : "seatgone ") + slot);
        } catch {
          // closing
        }
      }
      return;
    }
    const others = this.here(role === "host" ? "guest" : "host");
    const told = role === "host" ? [...others, ...this.here("seat"), ...this.here("watch"), ...this.here("peer")]
                                 : others;
    for (const other of told) {
      try {
        other.send("gone");
      } catch {
        // closing
      }
    }
  }

  async webSocketError(ws) {
    await this.webSocketClose(ws, 1011);
  }

  // --- the faster route (0.7.1: the Turn class, at the end). Nothing here is said to a game that never asked ---

  // a game's "turn": answered "turn <SECONDS> <SERVER> <USER> <PASSWORD>" or "turn no <WHY> <SECONDS TO WAIT>"
  async turnAsk(ws, a) {
    const answer = (text) => {
      try {
        ws.send("turn " + text);
      } catch {
        // closing
      }
    };
    const no = (why, wait = 0) => {
      this.tally("turn.no_" + why);
      answer("no " + why + " " + wait);
    };
    this.tally("turn.asked");
    const set = turnSetup(this.env);
    if (!set || !set.on) {
      return no("off");
    }
    if (this.here("host").length === 0 || this.players() < 2) {
      return no("alone");
    }
    const now = Date.now();
    const asks = a.turnAsks && now - a.turnAsks.at < TURN_ASKS_MS ? a.turnAsks : { at: now, n: 0 };
    if (asks.n >= TURN_ASKS) {
      return no("wait", Math.ceil((asks.at + TURN_ASKS_MS - now) / 1000));
    }
    const place = await turnPlace(a.ticket, this.env);
    const mine = () => ws.deserializeAttachment() || {};
    const left = () => mine().replaced || mine().ended;
    if (left()) {
      return;
    }
    ws.serializeAttachment({ ...mine(), turn: place, turnAsks: { at: asks.at, n: asks.n + 1 } });
    const r = await within(TURN_ANSWER_MS, async () => JSON.parse(await (await turnObject(this.env).fetch("https://turn/give", {
      method: "POST", body: JSON.stringify({ room: this.ctx.id.toString(), place, net: a.pay || null }) })).text()));
    if (left()) {
      // (it left meanwhile: its credential ends, unless its place is kept for it or taken back already)
      const st = this.ctx.storage;
      const kept = st && typeof st.get === "function" ? await st.get("e:" + a.ticket) : null;
      if (!(kept && kept.turn) && !this.inside().some(([, o]) => o.ticket === a.ticket)) {
        this.turnOver(place);
        await this.turnLeft();
      }
      return;
    }
    if (r && r.user) {
      this.tally(r.again ? "turn.again" : "turn.given");
      return answer([r.seconds, r.server, r.user, r.pass].join(" "));
    }
    return r && HEALTH_KEYS.has("turn.no_" + r.no) ? no(r.no, r.wait) : no("busy", 60);
  }

  // the games playing here now
  players() {
    return this.inside().filter(([, a]) => a.role === "host" || a.role === "guest" || a.role === "peer").length;
  }

  // a player gone for good, whose credential is to end (turnLeft)
  turnOver(place) {
    if (place) {
      this.turnGone = [...(this.turnGone || []), place];
    }
  }

  // theirs ended; with nobody left to play with, everyone's here
  async turnLeft() {
    const places = this.turnGone || [];
    this.turnGone = [];
    if (places.length === 0) {
      return;
    }
    let away = 0; // (who may still come back to their place)
    const st = this.ctx.storage;
    if (st && typeof st.list === "function") {
      for (const e of (await st.list({ prefix: "e:" })).values()) {
        away += e && e.how !== "clean" && Date.now() - e.at < this.keepMs() ? 1 : 0;
      }
    }
    const alone = this.players() + away < 2;
    if (alone) {
      this.turnTell(null, "alone");
    }
    await within(TURN_ANSWER_MS, () => turnObject(this.env).fetch("https://turn/drop",
      { method: "POST", body: JSON.stringify({ room: this.ctx.id.toString(), places: alone ? null : places }) }));
  }

  // the players whose credentials ended (places; null: all) told, so they go on by this relay at once
  turnTell(places, why) {
    for (const [ws, a] of this.inside()) {
      if (a.turn && (places === null || places.includes(a.turn))) {
        const { turn, ...rest } = a;
        try {
          ws.serializeAttachment(rest);
          ws.send("turn stop " + why);
        } catch {
          // closing
        }
      }
    }
  }

  turnStop(r) {
    this.turnTell(r.places, r.why);
    return say("ok");
  }
}

// The room list's one Durable Object: each room's count (by the room's id) and
// listing, in its storage (it may be evicted between requests). Rooms that
// stopped telling it are dropped as the list is read: a listing after
// LIST_TTL_MS without a word, a count after ROOM_LIFETIME_MS.
export class Lobby extends Stored {
  // a little past the midnight after a day with players: the shares, wrong codes and uploads counted by network
  // before today's (and rooms that stopped telling it) let go of
  async alarm() {
    this.sweeping = "";
    const st = this.ctx.storage;
    let left = 0;
    let more = false;
    for (const [prefix, now] of [["u:", today()], ["a:", today()], ["g:", String(hourNow())]]) {
      for (let i = 0; i < 50; i++) {
        const some = [...(await st.list({ prefix, limit: 128 })).keys()];
        const old = some.filter((k) => k.slice(2).split(":")[0] < now);
        if (old.length > 0) {
          await st.delete(old);
        }
        left += some.length - old.length;
        if (some.length < 128 || old.length < some.length) {
          break;
        }
        more = more || i === 49;
      }
    }
    await this.online(Date.now());
    if (more || left > 0) {
      await st.setAlarm(more ? Date.now() + 60e3 : nextDay() + 5 * 60e3);
    }
  }

  async fetch(request) {
    try {
      const carried = carriedCounts(request); // (the Worker's: the health counts)
      if (carried) {
        await this.addHealth(carried);
      }
      const res = await this.serve(request);
      if (request.method === "GET" && ["/rooms", "/health", "/health.json"].includes(new URL(request.url).pathname)) {
        res.headers.set(SPENT_HEADER, String(this.takeSpent())); // (the front door's to count)
      }
      return res;
    } catch (e) {
      try {
        await this.addHealth({ "error.lobby": 1 });
      } catch {
        // (as it was)
      }
      throw e;
    }
  }

  async serve(request) {
    const url = new URL(request.url);
    const now = Date.now();
    if (url.pathname === "/meter" || url.pathname === "/budget") {
      return this.day(request, url);
    }
    if (request.method === "POST" && url.pathname === "/allow") {
      return this.allow(request);
    }
    if (request.method === "POST" && url.pathname === "/count") {
      // a room's health counts on their own (Room.flushCounts): a request, so in the day's meter
      let r;
      try {
        r = await request.json();
      } catch {
        return say("bad: not a count", 400);
      }
      await this.addHealth(r && r.h);
      if (r && r.account && r.account.part > 0) {
        await this.outside(0, r.account); // (Cloudflare's count of the account's day, as the Turn object read it)
      }
      const day = today();
      const units = await this.charge(20 + (r && r.units > 0 && r.units <= 1e6 ? Number(r.units) : 0)); // (the Turn object's own)
      await this.restTurn(units, day);
      return say("ok");
    }
    if (request.method === "GET" && (url.pathname === "/health" || url.pathname === "/health.json")) {
      return this.health(url.pathname === "/health.json");
    }
    if (request.method === "POST" && url.pathname === "/report") {
      let r;
      try {
        r = await request.json();
      } catch {
        return say("bad: not a report", 400);
      }
      if (!r || typeof r.id !== "string" || r.id.length > 80) {
        return say("bad: not a report", 400);
      }
      const old = (await this.ctx.storage.get("r:" + r.id)) || null;
      const players = r.players > 0 ? Math.min(Number(r.players) || 0, 2 + MAX_SEATS + MAX_WATCHERS) : 0;
      if (players === 0) {
        await this.ctx.storage.delete("r:" + r.id);
      } else {
        const list = r.list || null;
        const kept = {
          players,
          list,
          listedAt: list ? (old && old.list && old.list.code === list.code ? old.listedAt : now) : 0,
          at: now,
        };
        if (list && typeof r.from === "string" && SHARE_KEY.test(r.from)) {
          kept.from = r.from;
        }
        if (r.test === true) {
          kept.test = true; // (a tools' room, &test=: never in /health's peak)
        }
        await this.ctx.storage.put("r:" + r.id, kept);
      }
      // the health counts it brought, and players and rooms online now (for the day's peak): this room's
      // change (a room gone stale was already let go of by the last count, liveFrom). A tools' room: none
      const test = r.test === true || !!(old && old.test);
      const was = old && now - old.at <= ROOM_LIFETIME_MS ? old.players : 0;
      await this.addHealth(r.h, test ? null : { players: players - was, rooms: (players > 0 ? 1 : 0) - (was > 0 ? 1 : 0) });
      if (r.pay && r.pay.units > 0 && r.pay.units <= 1e6) {
        // (a connection just let in: what it costs, and how the day stands with it)
        const so = Number(await this.ctx.storage.get("d:" + today())) || 0;
        const lines = await this.shares(so + Number(r.pay.units), r.pay.by, true, r.pay.join === true ? JOIN_ADVANCE : 0, r.pay);
        this.takeSpent(); // (its rows are in OPEN_UNITS)
        const day = today();
        const units = await this.charge(Number(r.pay.units));
        await this.restTurn(units, day);
        return say("ok\nbudget " + Math.ceil(units / 20) + " " + dayLimit(this.env) + " " + day + "\n" + lines + this.ends(units));
      }
      this.takeSpent();
      return say("ok");
    }
    if (url.pathname !== "/rooms") {
      return say("Not here", 404);
    }
    const game = url.searchParams.get("game") || "";
    const v = url.searchParams.get("v") || "";
    const { online, listed: all } = await this.online(now);
    const listed = all.filter((r) => now - r.at <= LIST_TTL_MS && r.list.game === game && r.list.v === v);
    listed.sort((a, b) => b.listedAt - a.listedAt);
    const each = new Map(); // (a network's newest LISTED_EACH: one can't push everyone else's off the list)
    const shown = listed.filter((r) => {
      const n = (each.get(r.from) || 0) + 1;
      each.set(r.from, n);
      return !r.from || n <= LISTED_EACH;
    });
    let text = "rooms " + online + "\n";
    for (const r of shown.slice(0, MAX_LISTED)) {
      const playing = r.list.playing || 1;
      text += r.list.code + " " + playing + "/" + (r.list.max || 2) + " " + encodeURIComponent(r.list.name || "") + "\n";
    }
    return say(text);
  }

  // every room's count: players and rooms online, the listed rooms; rooms that stopped telling it let go of,
  // and the health's own running count set right (liveFrom)
  async online(now) {
    const rooms = await this.ctx.storage.list({ prefix: "r:" });
    const stale = [];
    const listed = [];
    let online = 0;
    let n = 0;
    let liveOnline = 0; // (for /health: the tools' rooms aside)
    let liveN = 0;
    for (const [key, r] of rooms) {
      if (now - r.at > ROOM_LIFETIME_MS) {
        stale.push(key);
        continue;
      }
      online += r.players;
      n++;
      if (!r.test) {
        liveOnline += r.players;
        liveN++;
      }
      if (r.list) {
        listed.push(r);
      }
    }
    if (stale.length > 0) {
      await this.ctx.storage.delete(stale.slice(0, 128));
    }
    await this.addHealth(null, null, { players: liveOnline, rooms: liveN });
    return { online, rooms: n, listed, liveOnline, liveN };
  }
}

// --- the relay's health (HEALTH_GROUPS, above): "h:<YYYY-MM-DD>" holds a UTC day's
// { c: counts, peak: { players, rooms }, live: { players, rooms } } (live: players and rooms online as the
// reports say, kept to find the day's peak, set right whenever every room's count is read). Days older than
// HEALTH_DAYS go when a new day's is made. Never a code, name, address or ticket.

// today's record, made (from the newest before it: who's online carries over) when it's the first
Lobby.prototype.healthToday = async function () {
  const day = today();
  const rec = await this.ctx.storage.get("h:" + day);
  if (isHealthRecord(rec)) {
    return [day, rec];
  }
  const all = await this.ctx.storage.list({ prefix: "h:" });
  const keep = new Date(Date.now() - (HEALTH_DAYS - 1) * 86400e3).toISOString().slice(0, 10);
  const old = [];
  let last = null;
  for (const [key, r] of all) {
    if (key.slice(2) < keep) {
      old.push(key);
    } else if (key.slice(2) < day && isHealthRecord(r) && (!last || key > last[0])) {
      last = [key, r];
    }
  }
  if (old.length > 0) {
    await this.ctx.storage.delete(old.slice(0, 128));
  }
  const live = last && last[1].live ? { ...last[1].live } : { players: 0, rooms: 0 };
  return [day, { c: {}, peak: { ...live }, live }];
};

// a day's health record (an old hub count, a number or a string, stored under its key before 0.7.0 is not)
function isHealthRecord(r) {
  return r !== null && typeof r === "object" && !Array.isArray(r);
}

// counts added to today's, who's online moved by a change (delta) or set (set); one write, none if nothing
Lobby.prototype.addHealth = async function (counts, delta = null, set = null) {
  const c = addCounts({}, counts);
  const moves = delta && (delta.players !== 0 || delta.rooms !== 0);
  if (Object.keys(c).length === 0 && !moves && !set) {
    return;
  }
  const [day, rec] = await this.healthToday();
  const before = JSON.stringify(rec);
  rec.c = addCounts(rec.c || {}, c);
  rec.live = rec.live || { players: 0, rooms: 0 };
  rec.peak = rec.peak || { players: 0, rooms: 0 };
  if (set) {
    rec.live = { players: set.players, rooms: set.rooms };
  } else if (moves) {
    rec.live = { players: Math.max(0, rec.live.players + delta.players), rooms: Math.max(0, rec.live.rooms + delta.rooms) };
  }
  rec.peak = { players: Math.max(rec.peak.players, rec.live.players), rooms: Math.max(rec.peak.rooms, rec.live.rooms) };
  if (JSON.stringify(rec) !== before) {
    await this.ctx.storage.put("h:" + day, rec);
  }
};

// units (twentieths of a request) added to the day's meter (Lobby.prototype.day), with the Lobby's own rows: the total
Lobby.prototype.charge = async function (units) {
  const key = "d:" + today();
  const was = await this.ctx.storage.get(key);
  if (!was) {
    await this.dropDays();
  }
  const all = (was || 0) + units + this.takeSpent() + ROW_UNITS; // (this write too)
  await this.ctx.storage.put(key, all);
  this.spent -= ROW_UNITS;
  return all;
};

// the days' counts older than DAYS_KEPT let go of (as a day's first is made)
Lobby.prototype.dropDays = async function () {
  const keep = new Date(Date.now() - (DAYS_KEPT - 1) * 86400e3).toISOString().slice(0, 10);
  for (const prefix of ["d:", "f:"]) {
    const old = [...(await this.ctx.storage.list({ prefix })).keys()].filter((k) => k.slice(2) < keep);
    if (old.length > 0) {
      await this.ctx.storage.delete(old.slice(0, 128));
    }
  }
};

// "f:<YYYY-MM-DD>": what of the account's free day the meter doesn't count: { f: requests at the front door, refused ones
// too, part and of: how much of a wall Cloudflare says is used at most (Turn.lookAccount), and which }. The front's so far
Lobby.prototype.outside = async function (front, account = null) {
  const key = "f:" + today();
  const was = (await this.ctx.storage.get(key)) || { f: 0, part: 0, of: "" };
  const now = { ...was, f: was.f + (front > 0 && front <= 1e9 ? front : 0) };
  if (account && Number(account.part) > was.part) {
    now.part = Number(account.part);
    now.of = String(account.of || "").slice(0, 40);
  }
  if (now.f !== was.f || now.part !== was.part) {
    await this.ctx.storage.put(key, now);
  }
  return now.f;
};

// How near its limit each of the last DAYS_KEPT days came, newest first: [{ day, part (1: all of it), of }]. On the free
// plan the nearest of the relay's own count, the front door's and Cloudflare's
Lobby.prototype.days = async function () {
  const [d, f] = [await this.ctx.storage.list({ prefix: "d:" }), await this.ctx.storage.list({ prefix: "f:" })];
  const limit = dayLimit(this.env);
  const all = [];
  for (let i = 0; i < DAYS_KEPT; i++) {
    const day = new Date(Date.now() - i * 86400e3).toISOString().slice(0, 10);
    const used = Math.ceil((Number(d.get("d:" + day)) || 0) / 20);
    const out = f.get("f:" + day) || { f: 0, part: 0, of: "" };
    let most = { day, part: used / limit, of: used + " of " + limit };
    if (freePlan(this.env)) {
      for (const [part, of] of [[out.f / FREE_DAY, out.f + " of " + FREE_DAY + " Worker requests"],
                                [out.part, "Cloudflare's count: " + out.of]]) {
        most = part > most.part ? { day, part, of } : most;
      }
    }
    all.push(most);
  }
  return all;
};

function daysText(days) {
  const pc = (d) => Math.ceil(d.part * 100) + "%";
  const top = days.reduce((a, b) => (b.part > a.part ? b : a));
  return "busiest " + pc(top) + " on " + top.day + " (" + top.of + ")\nlast " + days.length + " days, newest first: " +
         days.map(pc).join(" ") + "\n";
}

// The faster route's rest: once FULL_AT of the day is used (its own count, or the front door's on the free plan), or it
// would be all used in TURN_SOON minutes at this pace, the Turn object is told to hand out nothing more and end what is
// live, while there is plenty left to do it with. Said again only if this object was let go of from memory meanwhile
// (day: the one units are of. Over by the time it's known: nothing to say of the new one)
Lobby.prototype.restTurn = async function (units, day, front = 0) {
  const set = turnSetup(this.env);
  if (!set || !set.on || day !== today()) {
    return;
  }
  const over = units >= dayLimit(this.env) * 20 * FULL_AT || (freePlan(this.env) && front >= FREE_DAY * FULL_AT);
  const left = over ? null : this.minutes(units);
  if (!over && (left === null || left > TURN_SOON)) {
    return;
  }
  const until = over ? nextDay() : Date.now() + TURN_STOP_MS;
  if ((this.rested || 0) >= until - 10 * 60e3) {
    return;
  }
  const res = await within(5000, () => turnObject(this.env).fetch("https://turn/rest",
    { method: "POST", body: JSON.stringify({ until, why: over ? "today" : "busy" }) }));
  if (res && res.status === 200) {
    this.rested = until;
  }
};

// The day's shares (SHARES): by: { key: units } added (add; join: that much advance too) or only looked at, and a line
// for each that is over: "over <key> <soft|fast|hard>". units: the day's so far, theirs in it. from: { room, since } it was
// used in ("fast" is said of that room only)
Lobby.prototype.shares = async function (units, by, add, join = 0, from = null) {
  const limit = dayLimit(this.env) * 20;
  let text = "";
  for (const [key, n] of Object.entries(by && typeof by === "object" ? by : {}).slice(0, SHARE_KEYS)) {
    if (!SHARE_KEY.test(key)) {
      continue;
    }
    const at = "u:" + today() + ":" + key;
    let [mine, advance] = (await this.ctx.storage.get(at)) || [0, 0];
    if (add && Number(n) > 0 && Number(n) <= 1e9) {
      mine += Number(n);
      advance += join;
      await this.ctx.storage.put(at, [mine, advance]);
    }
    const left = Math.max(0, limit - Math.max(0, units - mine)); // (what the others left)
    // (watched from the start, so that what it did in the last ten minutes is known once it matters)
    const hurried = add && from && typeof from.room === "string" && this.hurried(key, from, Number(n), mine > limit * FAST_FROM);
    if (mine > Math.min(ABUSE_REQUESTS * 20, limit * HARD_SHARE)) {
      text += "over " + key + " hard\n";
    } else if (hurried) {
      text += "over " + key + " fast\n";
    } else if (mine + advance > Math.max(left * NEW_SHARE, limit * NEW_FLOOR, Math.min(NEW_FLOOR_UNITS, limit / 5))) {
      text += "over " + key + " soft\n";
    }
  }
  if (add) {
    await this.sweepBy();
  }
  return text;
};

// A network's rooms in the last FAST_MS (in memory: a Lobby let go of has had a quiet while): from.room used units more.
// True when that room is to be closed (told: when it may be): what it and the network's older rooms used is over the
// pace. One closed counts no more, and stays closed to that network a while whatever still comes in from it
Lobby.prototype.hurried = function (key, from, units, told) {
  const now = Date.now();
  this.nets = this.nets || new Map();
  const rooms = this.nets.get(key) || new Map();
  this.nets.delete(key); // (the latest last: bounded lets go of the longest quiet)
  this.nets.set(key, rooms);
  bounded(this.nets);
  for (const [id, r] of rooms) {
    r.log = r.log.filter((l) => now - l.at < FAST_MS);
    if (r.log.length === 0 && now - r.out >= FAST_MS) {
      rooms.delete(id);
    }
  }
  const id = from.room.slice(0, 80);
  const mine = rooms.get(id) || { since: now, log: [], out: -Infinity };
  mine.since = Math.min(mine.since, Number(from.since) > 0 ? Number(from.since) : now);
  rooms.set(id, mine);
  if (now - mine.out < FAST_MS) {
    return true;
  }
  const last = mine.log[mine.log.length - 1];
  if (last && now - last.at < FAST_MS / 20) {
    last.units += units;
  } else {
    mine.log.push({ at: now, units });
  }
  let sum = 0;
  for (const [other, r] of rooms) {
    if (r.since < mine.since || (r.since === mine.since && other <= id)) {
      sum += r.log.reduce((n, l) => n + l.units, 0);
    }
  }
  if (rooms.size > FAST_ROOMS) {
    rooms.delete(rooms.keys().next().value);
  }
  if (!told || sum <= dayLimit(this.env) * 20 / FAST_TENS) {
    return false;
  }
  mine.log = [];
  mine.out = now;
  return true;
};

// "ends <MINUTES>" once the day runs out in WARN_MINUTES at the last minutes' pace ("" else)
Lobby.prototype.ends = function (units) {
  const minutes = this.minutes(units);
  return minutes !== null && minutes <= WARN_MINUTES ? "ends " + minutes + "\n" : "";
};

// the minutes the day has left at the last minutes' pace, or null (none to say). The pace is kept in memory: a Lobby let
// go of has had none
Lobby.prototype.minutes = function (units) {
  const now = Date.now();
  const limit = dayLimit(this.env) * 20;
  this.pace = (this.pace || []).filter((p) => now - p.at < 10 * 60e3 && p.units <= units);
  if (this.pace.length === 0 || now - this.pace[this.pace.length - 1].at >= 20e3) {
    this.pace.push({ at: now, units });
  }
  const first = this.pace[0];
  if (units >= limit || now - first.at < 60e3 || units <= first.units) {
    return null;
  }
  return Math.ceil((limit - units) / (units - first.units) * (now - first.at) / 60e3);
};

// networks' different wrong room codes this hour ("g:<hour>:<key>"): a line for each past GUESSES_AN_HOUR
Lobby.prototype.guesses = async function (misses) {
  let text = "";
  for (const [key, n] of Object.entries(misses && typeof misses === "object" ? misses : {}).slice(0, SHARE_KEYS)) {
    if (!SHARE_KEY.test(key) || !(Number(n) > 0) || Number(n) > 1e6) {
      continue;
    }
    const at = "g:" + hourNow() + ":" + key;
    const all = (Number(await this.ctx.storage.get(at)) || 0) + Number(n);
    await this.ctx.storage.put(at, all);
    if (all >= GUESSES_AN_HOUR) {
      text += "guess " + key + "\n";
    }
  }
  return text;
};

// What all the boards may take in a day (Board.post asks): POST /allow { key, bytes } -> "ok" or "today". A board
// counts an address's uploads to itself (UPLOADS_A_DAY), and there are as many boards as roguelike seeds.
Lobby.prototype.allow = async function (request) {
  let r;
  try {
    r = await request.json();
  } catch {
    return say("bad: not an ask", 400);
  }
  const bytes = Number(r && r.bytes);
  if (!(bytes > 0) || bytes > MAX_REPLAY) {
    return say("bad: not an ask", 400);
  }
  const all = "a:" + today() + ":all";
  const mine = typeof r.key === "string" && SHARE_KEY.test(r.key) ? "a:" + today() + ":" + r.key : null;
  const a = (await this.ctx.storage.get(all)) || { n: 0, bytes: 0 };
  const m = (mine && (await this.ctx.storage.get(mine))) || { n: 0, bytes: 0 };
  if (a.bytes + bytes > (freePlan(this.env) ? UPLOAD_BYTES_FREE : UPLOAD_BYTES_ALL) || (mine && (m.n >= UPLOADS_EACH || m.bytes + bytes > UPLOAD_BYTES_EACH))) {
    return say("today");
  }
  await this.ctx.storage.put(all, { n: a.n + 1, bytes: a.bytes + bytes });
  if (mine) {
    await this.ctx.storage.put(mine, { n: m.n + 1, bytes: m.bytes + bytes });
  }
  await this.sweepBy();
  return say("ok");
};

// the alarm that lets the day's shares go: a little past midnight UTC
Lobby.prototype.sweepBy = async function () {
  const st = this.ctx.storage;
  if (this.sweeping === today() || typeof st.setAlarm !== "function") {
    return;
  }
  if ((await st.getAlarm()) === null) {
    await st.setAlarm(nextDay() + 5 * 60e3);
  }
  this.sweeping = today();
};

// GET /health (text) or /health.json: the last HEALTH_DAYS days, newest first, and who's online now
Lobby.prototype.health = async function (json) {
  const now = await this.online(Date.now());
  const all = await this.ctx.storage.list({ prefix: "h:" });
  const day0 = Date.parse(today() + "T00:00:00Z");
  const days = [];
  for (let i = 0; i < HEALTH_DAYS; i++) {
    const day = new Date(day0 - i * 86400e3).toISOString().slice(0, 10);
    const got = all.get("h:" + day);
    const rec = isHealthRecord(got) ? got : { c: {}, peak: { players: 0, rooms: 0 } };
    const counts = {};
    for (const [g, names] of Object.entries(HEALTH_GROUPS)) {
      counts[g] = {};
      for (const n of names) {
        counts[g][n] = (rec.c || {})[g + "." + n] || 0;
      }
    }
    days.push({ day, counts, peak: { players: (rec.peak || {}).players || 0, rooms: (rec.peak || {}).rooms || 0 } });
  }
  if (json) {
    const body = JSON.stringify({ relay: "Paper Cut relay", now: { players: now.liveOnline, rooms: now.liveN }, days,
                                  budget: (await this.days()).map((d) => ({ day: d.day, percent: Math.ceil(d.part * 100) })) });
    return new Response(body + "\n", { headers: { ...TEXT, "content-type": "application/json; charset=utf-8" } });
  }
  return say(healthText(now, days, daysText(await this.days())));
};

// the report as text: a block a day (docs/ONLINE_RELAY.md, "The relay's health")
function healthText(now, days, budget) {
  const list = (o, names = Object.keys(o)) => names.map((n) => n.replace(/_/g, " ") + " " + o[n]).join(", ");
  const spans = (o) => SPANS.map((s, i) => SPAN_NAMES[i] + " " + o[s]).join(", ");
  const sum = (o) => Object.values(o).reduce((a, b) => a + b, 0);
  let text = "Paper Cut relay: health, per UTC day (counts only: nothing personal)\n";
  text += "now: " + now.liveOnline + " players in " + now.liveN + " rooms\n";
  text += "the day's limit: " + budget;
  days.forEach((d, i) => {
    const c = d.counts;
    text += "\n" + d.day + (i === 0 ? " (today, so far)" : "") + "\n";
    if (sum(c.join) + sum(c.refused) + sum(c.end) + sum(c.error) + sum(c.guard) + sum(c.play) === 0 &&
        d.peak.players === 0) {
      text += "  nothing\n";
      return;
    }
    const r = c.rooms;
    text += "  rooms: " + r.opened + " opened (" + r.listed + " listed, " + r.private + " private; " + r.sync +
            " sync, " + r.lockstep + " lockstep; " + r.split + " split)\n";
    text += "  room lifetimes: " + spans(c.life) + "\n";
    text += "  peak: " + d.peak.players + " players, " + d.peak.rooms + " rooms\n";
    text += "  joins: " + list(c.join) + "\n";
    const refused = Object.keys(c.refused).filter((k) => c.refused[k] > 0);
    text += "  refused: " + sum(c.refused) + (refused.length > 0 ? " (" + list(c.refused, refused) + ")" : "") + "\n";
    text += "  reconnects: " + c.resume.asked + " asked: " + c.resume.ok + " resumed (" + c.resume.took_over +
            " while the old connection was still there), " + c.resume.expired + " expired, " + c.resume.refused +
            " refused\n";
    text += "  ends: " + list(c.end) + "\n";
    text += "  player connections: " + spans(c.session) + "\n";
    text += "  guards: " + list(c.guard) + ", slow room " + c.refused.slow_room + ", day full " + c.refused.today +
            ", removed back " + c.refused.removed + ", blocked back " + c.refused.blocked + "\n";
    text += "  errors: " + list(c.error) + "\n";
    text += "  play: " + list(c.play) + "\n";
    text += "  guests' own leaves: " + c.play.guest_left + " (" + list(c.left) + ")\n";
    text += "  rooms ended: " + list(c.room_end) + "\n";
    text += "  close codes: " + list(c.close) + "\n";
    if (sum(c.turn) > 0) {
      text += "  faster route: " + list(c.turn) + "\n";
    }
  });
  return text;
}

// The relay's day as the rooms count it (Room.meter): "d:<YYYY-MM-DD>" holds the day's units (twentieths of
// a request) and rows written (ROW_UNITS), this object's own among them; a day's count is dropped DAYS_KEPT days on.
// GET /budget from the front door (?days=1) also says how near the last days came: "busiest 41% on <DATE> (...)".
Lobby.prototype.day = async function (request, url) {
  // (the body first: while one is waited for, other requests run here, and a count read before it would be written back
  // without theirs. From the count's read to its write only storage is awaited, which holds everything else back)
  let r = null;
  let add = 0;
  if (request.method === "POST" && url.pathname === "/meter") {
    try {
      r = await request.json();
    } catch {
      return say("bad: not a count", 400);
    }
    add = Number(r && r.units);
    if (!(add > 0) || add > 1e9) {
      return say("bad: not a count", 400);
    }
  }
  const day = today();
  const key = "d:" + day;
  let units = (await this.ctx.storage.get(key)) || 0;
  const first = !units;
  units += 20; // (this request: counted with a count, said with an answer)
  let front = null;
  let hubAdd = 0;
  let lines = "";
  if (r !== null) {
    units += add;
    if (first) {
      await this.dropDays();
    }
    hubAdd = r.hub === true ? add : 0; // (a hub lobby's: counted in the day above, and in the hubs' share too)
    lines = (await this.shares(units, r.by, true, 0, r)) + (await this.guesses(r.misses)) + this.ends(units);
    front = r.front > 0 ? await this.outside(Number(r.front)) : 0;
  } else {
    // (a room or a hub asks how a newcomer's network stands: Room.budget. The front door sends no query)
    lines = await this.shares(units, { [url.searchParams.get("by") || ""]: 0 }, false);
  }
  // (0.6.0: the hub lobbies' share of the day and their cap, on a second line; older readers take the first)
  const hubUnits = await this.hubDay(day, hubAdd);
  if (front !== null) {
    // (last: with the rows of all the above)
    units += this.takeSpent() + ROW_UNITS;
    await this.ctx.storage.put(key, units);
    this.spent -= ROW_UNITS;
    await this.restTurn(units, day, front);
  } else if (url.searchParams.get("days") === "1") {
    lines += daysText(await this.days());
  }
  return say("budget " + Math.ceil(units / 20) + " " + dayLimit(this.env) + " " + day + "\nhubs " +
             Math.ceil(hubUnits / 20) + " " + hubLimit(this.env) + (lines !== "" ? "\n" + lines : ""));
};

// the hub lobbies' units for the day: add more (a hub's meter), and the total
// (0.7.0: under "hb:<day>". Until then it used "h:<day>", the health record's own key: it read the day's health
// record as its count ("hubs NaN" on /budget, so the hubs' cap never applied), a hub's first meter of a day
// deleted the health of two days before, and a later one wrote a string over the day's health: the days that
// read "nothing" on /health after busy ones. A count that isn't a number reads as none.)
Lobby.prototype.hubDay = async function (day, add) {
  const was = await this.ctx.storage.get("hb:" + day);
  let units = typeof was === "number" && Number.isFinite(was) ? was : 0;
  if (add > 0) {
    if (units === 0) {
      const old = new Date(Date.now() - 2 * 86400e3).toISOString().slice(0, 10);
      await this.ctx.storage.delete("hb:" + old);
    }
    units += add;
    await this.ctx.storage.put("hb:" + day, units);
  }
  return units;
};

// --- hub lobbies (0.6.0) ---
//
// Walk Rogueport, Glitzville or the trophy room with up to HUB_WALKERS others (port/src/common/hub_pc.c,
// docs/ONLINE_RELAY.md): each player's own game, the others drawn as ghosts; no battles, no shared state.
// One Durable Object per place, shard and hub protocol (/hub/gor1?hp=1: Rogueport's first; a full one
// answers 409 "full", and the game tries the next shard). A watcher-light stream: each walker sends its
// place and pose (HUB_POSE) only when it changes, at most HUB_POSES_A_SECOND a second (more are dropped
// here, not passed on), an emote (HUB_EMOTE) or a set phrase (HUB_SAY: a paper note's phrase and word, as
// numbers: never free text) at most one each HUB_SAY_GAP_MS. Each goes to every other walker as
// [u8 length][u8 slot][the message]; a newcomer gets each walker's last pose at once. Text from the hub:
//   "hub <SLOT> <MAX>"   (to a newcomer: its place)
//   "here <SLOT> <NAME, percent-encoded>"   (a walker there, or come)
//   "left <SLOT>"
// Every message in counts toward the relay's day as a room's do (Room.count, the Lobby's meter), and the
// hubs' share on its own: GET /budget's second line, "hubs <REQUESTS> <CAP>". A new walker is turned away
// (429 "today") once the day is BUSY_AT used or the hubs reached their cap (RELAY_HUB_DAY_REQUESTS, else
// HUB_SHARE of the day's limit): rooms, where people play, come first.
const HUB_ID = /^(gor|tou|tik)[1-8]$/;
const HUB_SHARDS = 8;
const HUB_PROTOCOL = /^[0-9]{1,3}$/;
const HUB_WALKERS = 16;
const HUB_POSE = 1;
const HUB_EMOTE = 2;
const HUB_SAY = 3;
const HUB_SIZES = { [HUB_POSE]: 76, [HUB_EMOTE]: 4, [HUB_SAY]: 8 };
const HUB_POSES_A_SECOND = 5;
const HUB_SAY_GAP_MS = 1500;
const HUB_SHARE = 0.3;
const HUB_EACH = 8; // walkers from one network in a hub

function hubLimit(env) {
  const n = Number(env && env.RELAY_HUB_DAY_REQUESTS);
  return n > 0 ? n : Math.floor(dayLimit(env) * HUB_SHARE);
}

export class Hub extends Room {
  walkers() {
    return this.ctx.getWebSockets("walk").filter((ws) => {
      const a = ws.deserializeAttachment();
      return a && !a.replaced;
    });
  }

  everyone() {
    return this.walkers();
  }

  // (nothing of a hub's is in /health)
  tally() {}

  // the relay's day and the hubs' part ([used, limit, hubs used, hubs cap, the walker's network over its share];
  // nothing known: room for all)
  async hubBudget(pay) {
    try {
      const text = await askLobby(this.env, "/budget" + (pay ? "?by=" + pay : ""));
      const m = text.match(/^budget (\d+) (\d+)[^\n]*\nhubs (\d+) (\d+)/);
      const d = dayAnswer(text);
      if (m && d) {
        return [Number(m[1]), Number(m[2]), Number(m[3]), Number(m[4]), d.over.size > 0];
      }
    } catch {
      // as below
    }
    return [0, dayLimit(this.env), 0, hubLimit(this.env), false];
  }

  async meter(units, a = null) {
    if (!(units > 0)) {
      return;
    }
    try {
      this.heed(await askLobby(this.env, "/meter", { day: today(), units, hub: true, by: owedBy(a, units), ...this.whose(null) }));
    } catch {
      // the count is a guide
    }
  }

  async fetch(request) {
    const params = new URL(request.url).searchParams;
    if (this.walkers().length >= HUB_WALKERS) {
      return say("full: this hub has as many walkers as it can", 409);
    }
    const pay = await shareKey(request, this.env);
    const [used, limit, hubs, cap, spent] = await this.hubBudget(pay);
    if (used >= limit * BUSY_AT || hubs >= cap || spent) {
      return say("today: the hub lobbies are closed until midnight UTC", 429);
    }
    // re-snapshot after external await so concurrent joins cannot collide on slots or exceed HUB_WALKERS
    const here = this.walkers();
    if (here.length >= HUB_WALKERS) {
      return say("full: this hub has as many walkers as it can", 409);
    }
    if (pay !== null && here.filter((ws) => ws.deserializeAttachment().pay === pay).length >= HUB_EACH) {
      return say("full: as many walkers from this network as one hub takes", 409);
    }
    const taken = here.map((ws) => ws.deserializeAttachment().slot);
    let slot = 0;
    while (taken.includes(slot)) {
      slot++;
    }
    const name = cleanName(params.get("name")) || "?";
    const pair = new WebSocketPair();
    this.ctx.acceptWebSocket(pair[1], ["walk"]);
    // (n: the connection, its look at the day and its close's count, before any message)
    pair[1].serializeAttachment({ role: "walk", slot, name, n: 60, pose: null, said: 0, ps: 0, pn: 0,
                                  ...(pay !== null ? { pay } : {}) });
    pair[1].send("hub " + slot + " " + HUB_WALKERS);
    for (const w of here) {
      const a = w.deserializeAttachment();
      try {
        pair[1].send("here " + a.slot + " " + encodeURIComponent(a.name));
        if (a.pose) {
          pair[1].send(hubFrame(a.slot, new Uint8Array(a.pose)));
        }
        w.send("here " + slot + " " + encodeURIComponent(name));
      } catch {
        // closing
      }
    }
    return new Response(null, { status: 101, webSocket: pair[0] });
  }

  async webSocketMessage(ws, message) {
    const [units, fast] = this.count(ws, typeof message === "string" ? message.length : message.byteLength);
    if (fast) {
      try {
        ws.close(1008, "Too fast");
      } catch {
        // already closed
      }
    } else if (typeof message !== "string") {
      this.walk(ws, new Uint8Array(message));
    }
    if (units > 0) {
      await this.meter(units, ws.deserializeAttachment());
    }
  }

  // a walker's message: checked, held to its rate, passed on to every other walker
  walk(ws, b) {
    const a = ws.deserializeAttachment();
    if (!a || a.replaced || b.length < 1 || HUB_SIZES[b[0]] !== b.length) {
      return; // (not one of the hub's: dropped, never passed on)
    }
    const now = Date.now();
    if (b[0] === HUB_POSE) {
      const second = Math.floor(now / 1000);
      const pn = a.ps === second ? a.pn + 1 : 1;
      a.ps = second;
      a.pn = pn;
      if (pn > HUB_POSES_A_SECOND) {
        ws.serializeAttachment(a);
        return;
      }
      a.pose = Array.from(b);
    } else {
      if (now - a.said < HUB_SAY_GAP_MS) {
        return;
      }
      a.said = now;
    }
    ws.serializeAttachment(a);
    const out = hubFrame(a.slot, b);
    for (const w of this.walkers()) {
      if (w !== ws) {
        try {
          w.send(out);
        } catch {
          // closing
        }
      }
    }
  }

  async webSocketClose(ws, code) {
    const a = ws.deserializeAttachment() || {};
    try {
      ws.serializeAttachment({ ...a, replaced: true, n: 0 });
    } catch {
      // already closed
    }
    await this.meter(a.n || 0, a);
    try {
      ws.close(code === 1005 ? 1000 : code, "Bye");
    } catch {
      // already closed
    }
    if (a.replaced || a.slot === undefined) {
      return;
    }
    for (const w of this.walkers()) {
      try {
        w.send("left " + a.slot);
      } catch {
        // closing
      }
    }
  }

  async webSocketError(ws) {
    await this.webSocketClose(ws, 1011);
  }
}

// a walker's message as the others get it: [u8 length][u8 slot][the message]
function hubFrame(slot, b) {
  const out = new Uint8Array(2 + b.length);
  out[0] = b.length;
  out[1] = slot;
  out.set(b, 2);
  return out.buffer;
}

// --- paper notes and leaderboards (0.4.0) ---
//
// Both are small stores in Durable Objects' storage, sized for the free plan:
// a Durable Object per area's notes and per leaderboard, each read when a
// player opens the page or enters the area (never polled). Who sent what is
// kept only as an address's hash (addressHash), for the daily limits and one
// vote each.

const AREA = /^[a-z]{3}$/;
const NOTE_MAP = /^[a-z]{3}_[0-9a-z_]{1,13}$/;
const NOTE_ID = /^[0-9a-f]{12}$/;
// the areas the game has (its maps' first three letters, every release's): a made-up one would be a new, empty
// store with its own daily limits
const AREAS = new Set(("aaa aji bom dig dmo dou eki end gon gor gra hei hom jin jon kpa las moo mri muj nok pik qiz " +
                       "rsh sys tik tou tst usu win yuu").split(" "));
const MAPS_AN_AREA = 120; // maps with notes (or echoes) in an area at most: more than any area has
const NOTES_PER_MAP = 30;   // kept for a map: past it, the lowest-rated older one goes
const NOTES_SHOWN = 8;      // a map's best, sent to the games
const NOTES_MINE_A_MAP = 3; // one author's on a map (a device's code; a note from before codes: its address)
const NOTES_ADDRESS_A_MAP = 6; // one address's on a map, whatever its codes (a code can be made anew)
const NOTE_CODE = /^[0-9a-f]{32,64}$/; // a device's code (0.5.1): 128 bits or more, hex
const NOTE_ADDS_A_DAY = 10; // an address's, in an area
const NOTE_RATES_A_DAY = 60;
const NOTE_DROP_AT = -3;    // rated down to this: gone
const NOTE_COORD = 20000;

// -50: the EU release at 50 Hz. pit1000: the Pit of 1000's deepest floor (its frames a score: (1001 - floor) << 21 |
// frames, port/include/port/boards.h). rogue-<CODE>: the roguelike's run of that seed code (the daily run's: a board a
// day, port/include/port/boards.h), its "frames" a score (ROGUE_SHIFT below), dropped ROGUE_KEEP_MS after its first run
// bossrush2-<tier>: Boss Rush 2.0 (port/include/port/boss_rush2.h) at a tier. chapter-<N>: chapter select's chapter
// N on the Stage kit (port/include/port/boards.h), its frames a time as the boss rushes'
const BOARD = /^(bossrush-mid|bossrush-late|bossrush2-(?:normal|hard|expert)|pit100|pit1000|chapter-[1-8]|rogue-[0-9A-Z]{6})(-50)?$/;
// A rogue board's score ranks the deepest floor first, then the fastest: (31 - floor) << ROGUE_SHIFT | frames,
// so its order and its checks (the same score) are every board's; the floor is 1..30
const ROGUE_SHIFT = 26;
const ROGUE_KEEP_MS = 40 * 24 * 3600e3;
function rogueFloor(score) {
  return 31 - Math.floor(score / 2 ** ROGUE_SHIFT);
}
const BOARD_ENTRIES = 10;
const MAX_REPLAY = 1 << 20; // a compressed replay (zlib)
const CHUNK = 96 * 1024;    // a storage value's piece (the key-value API keeps values under 128 KiB)
const UPLOADS_A_DAY = 5;
const UPLOADS_EACH = 20;                // a network's a day, every board together (Lobby.prototype.allow)
const UPLOAD_BYTES_EACH = 10 << 20;
const UPLOAD_BYTES_ALL = 60 << 20;      // everyone's a day
const UPLOAD_BYTES_FREE = 20 << 20;     // on the free plan: 180 days of it (BOARD_KEEP_MS) fit its 5 GB of storage
const BOARD_KEEP_MS = 180 * 24 * 3600e3; // a board nobody added a run to for this long is dropped
const CHECKS_A_DAY = 50;
// The releases with leaderboards, as their games name themselves (PORT_VERSION): a board is one release's, and no
// other version gets one. ADD THE NEW RELEASE HERE and deploy before it's out (limits.mjs fails without it), or
// name it in RELAY_BOARD_VERSIONS (a [vars] entry, separated by spaces: a playtest's build).
const BOARD_VERSIONS = ["0.4.0", "0.4.1", "0.5.0", "0.5.1", "0.6.0", "0.6.1", "0.7.0", "0.7.1", "0.7.2"];
const BOARD_GAMES = ["G8ME01", "G8MP01", "G8MJ01"]; // the discs: US, EU, JP

function realBoard(env, board, game, v) {
  const more = String((env && env.RELAY_BOARD_VERSIONS) || "").split(" ");
  return BOARD_GAMES.includes(game) && (BOARD_VERSIONS.includes(v) || more.includes(v)) &&
         (!board.endsWith("-50") || game === "G8MP01"); // (50 Hz: the EU disc's alone)
}
const QUOTA_KEYS = 4000;    // addresses counted in a day, so the quota stays one small value

// one more of an address's daily allowance of kind; false when it's spent (resets at 00:00 UTC)
async function spend(storage, kind, hash, max) {
  const day = new Date(Date.now()).toISOString().slice(0, 10);
  let q = (await storage.get("quota")) || { day, n: {} };
  if (q.day !== day) {
    q = { day, n: {} };
  }
  const key = kind + ":" + hash;
  if ((q.n[key] || 0) >= max || (!(key in q.n) && Object.keys(q.n).length >= QUOTA_KEYS)) {
    return false;
  }
  q.n[key] = (q.n[key] || 0) + 1;
  await storage.put("quota", q);
  return true;
}

// the daily allowance's hashes let go of once its day is over (for an alarm); true while today's is there
async function dropQuota(storage) {
  const q = await storage.get("quota");
  if (q && q.day === today()) {
    return true;
  }
  if (q) {
    await storage.delete("quota");
  }
  return false;
}

// an alarm at due, unless one rings sooner
async function ringBy(storage, due) {
  if (typeof storage.setAlarm !== "function") {
    return; // (a runtime without them: tests)
  }
  const cur = await storage.getAlarm();
  if (cur === null || cur > due) {
    await storage.setAlarm(due);
  }
}

// one more map in an area's store? (its own key made when it has none)
async function mapFits(storage, map) {
  return (await storage.get("m:" + map)) !== undefined || (await storage.list({ prefix: "m:" })).size < MAPS_AN_AREA;
}

// Paper notes: an area's (a map's first three letters) in one Durable Object.
// A note is a set phrase and a word, both numbers (the games have the text, in
// every language), and a place on a map; never free text.
//
//   GET /notes?area=<AAA>   "notes <N>", then a line a note, each map's best first:
//                           <ID> <MAP> <X> <Y> <Z> <PHRASE> <WORD> <SCORE>
//   POST /notes?area=<AAA>  "add <MAP> <X> <Y> <Z> <PHRASE> <WORD>" -> "ok <ID>"
//                           "rate <MAP> <ID> <1|-1>"                 -> "ok <SCORE>"
//                           "take <MAP> <ID>"                        -> "ok taken" (0.5.1)
// A refusal is a status other than 200 and "<WHY>: <words>" (mine, today, own,
// rated, gone). Take: only by who left it, and it frees that note's place in
// the three a map; an older relay answers it "bad: add or rate" (400), which
// the game says it can't do yet.
//
// A 0.5.1 game adds its device's code (32-64 hex) as a last word to add and
// take: "add <MAP> <X> <Y> <Z> <PHRASE> <WORD> <CODE>", "take <MAP> <ID> <CODE>".
// Such a note's author is the code's hash (noteCodeHash; `by`), its address's
// hash kept beside it (`a`) for the limits: three a map by code, six a map by
// address, ten adds a day and one rating each by address, and no rating of a
// note left from your own address. It is taken back by the same code from any
// address. A note from before (no `a`: its author is its address's hash) is
// taken back from that address, as before. An older relay answers a coded add
// or take "bad: add or rate" (400): the game then leaves the note without its
// code, as before. Old games' requests are answered exactly as they were.
export class Notes extends Answering {
  // the day after a note or rating: who did how many that day let go of
  async alarm() {
    if (await dropQuota(this.ctx.storage)) {
      await this.ctx.storage.setAlarm(nextDay());
    }
  }

  async answer(request) {
    const url = new URL(request.url);
    const area = url.searchParams.get("area");
    const storage = this.ctx.storage;
    if (request.method === "GET") {
      const maps = await storage.list({ prefix: "m:" });
      const lines = [];
      for (const [key, notes] of maps) {
        const best = [...notes].sort((a, b) => b.s - a.s || b.at - a.at).slice(0, NOTES_SHOWN);
        for (const n of best) {
          lines.push([n.id, key.slice(2), n.x, n.y, n.z, n.t, n.w, n.s].join(" "));
        }
      }
      return say("notes " + lines.length + (lines.length > 0 ? "\n" + lines.join("\n") : ""));
    }
    const text = await readText(request);
    if (text === null) {
      return say("bad: not a note", 400);
    }
    const body = text.trim().split(/\s+/);
    const hash = await addressHash(request, this.env);
    const map = body[1] || "";
    if (!NOTE_MAP.test(map) || !map.startsWith(area + "_")) {
      return say("bad: not a map of this area", 400);
    }
    // (the code's hash before the notes are read: from there to their write only storage is awaited)
    const code = body[0] === "add" ? body[7] : body[0] === "take" ? body[3] : undefined;
    const coded = NOTE_CODE.test(code || "") ? await noteCodeHash(code, this.env) : null;
    const notes = (await storage.get("m:" + map)) || [];
    if (body[0] === "add" && (body.length === 7 || body.length === 8)) {
      const [x, y, z] = [body[2], body[3], body[4]].map((t) => int(t, -NOTE_COORD, NOTE_COORD));
      const t = int(body[5], 0, 255);
      const w = int(body[6], 0, 1023);
      if (x === null || y === null || z === null || t === null || w === null ||
          (body.length === 8 && !NOTE_CODE.test(body[7]))) {
        return say("bad: not a note", 400);
      }
      // the author: the device's code's hash (0.5.1), else (an older game) the address's
      const by = body.length === 8 ? coded : hash;
      if (notes.filter((n) => n.by === by).length >= NOTES_MINE_A_MAP ||
          notes.filter((n) => (n.a || n.by) === hash).length >= NOTES_ADDRESS_A_MAP) {
        return say("mine: you have as many notes here as can be", 409);
      }
      if (!(await mapFits(storage, map))) {
        return say("bad: not a map of this area", 400);
      }
      if (!(await spend(storage, "add", hash, NOTE_ADDS_A_DAY))) {
        return say("today: no more notes in this area today", 429);
      }
      await ringBy(storage, nextDay());
      const id = newTicket().slice(0, 12);
      notes.push(by === hash ? { id, x, y, z, t, w, s: 0, at: Date.now(), by }
                             : { id, x, y, z, t, w, s: 0, at: Date.now(), by, a: hash });
      while (notes.length > NOTES_PER_MAP) {
        // the lowest-rated (the oldest of those), never the one just left
        let worst = 0;
        for (let i = 1; i < notes.length - 1; i++) {
          if (notes[i].s < notes[worst].s || (notes[i].s === notes[worst].s && notes[i].at < notes[worst].at)) {
            worst = i;
          }
        }
        await storage.delete("v:" + notes[worst].id);
        notes.splice(worst, 1);
      }
      await storage.put("m:" + map, notes);
      return say("ok " + id);
    }
    if (body[0] === "rate" && body.length === 4) {
      const d = body[3] === "1" || body[3] === "+1" ? 1 : body[3] === "-1" ? -1 : 0;
      if (!NOTE_ID.test(body[2]) || d === 0) {
        return say("bad: not a rating", 400);
      }
      const i = notes.findIndex((n) => n.id === body[2]);
      if (i < 0) {
        return say("gone: that note isn't here any more", 404);
      }
      if (notes[i].by === hash || notes[i].a === hash) {
        return say("own: you can't rate your own note", 409);
      }
      const voters = (await storage.get("v:" + notes[i].id)) || [];
      if (voters.includes(hash)) {
        return say("rated: you rated it already", 409);
      }
      if (!(await spend(storage, "rate", hash, NOTE_RATES_A_DAY))) {
        return say("today: no more ratings today", 429);
      }
      await ringBy(storage, nextDay());
      notes[i].s += d;
      const score = notes[i].s;
      if (score <= NOTE_DROP_AT) {
        await storage.delete("v:" + notes[i].id);
        notes.splice(i, 1);
      } else {
        voters.push(hash);
        await storage.put("v:" + notes[i].id, voters.slice(-500));
      }
      if (notes.length > 0) {
        await storage.put("m:" + map, notes);
      } else {
        await storage.delete("m:" + map);
      }
      return say("ok " + score);
    }
    if (body[0] === "take" && (body.length === 3 || body.length === 4)) {
      if (!NOTE_ID.test(body[2]) || (body.length === 4 && !NOTE_CODE.test(body[3]))) {
        return say("bad: not a note to take", 400);
      }
      const i = notes.findIndex((n) => n.id === body[2]);
      if (i < 0) {
        return say("gone: that note isn't here any more", 404);
      }
      // a coded note: by the same code, from anywhere; one from before codes: from its address
      const author = notes[i].a === undefined ? hash
                   : body.length === 4 ? coded : null;
      if (notes[i].by !== author) {
        return say(notes[i].a === undefined ? "own: only who left a note can take it back"
                                            : "own: only the device that left a note can take it back", 403);
      }
      await storage.delete("v:" + notes[i].id);
      notes.splice(i, 1);
      if (notes.length > 0) {
        await storage.put("m:" + map, notes);
      } else {
        await storage.delete("m:" + map);
      }
      return say("ok taken");
    }
    // (the words 0.4.x's relay said: a "take" to it gets these, and the game knows them)
    return say("bad: add or rate", 400);
  }
}

// Paper echoes (0.6.0, docs/PAPER_ECHOES.md): a few seconds of someone's walk through a room, drawn in
// other players' games as a faint silhouette. An area's in one Durable Object, as notes. An echo is a map,
// the Play as pick (a number), the time between samples and the samples: places, a facing and a pose's
// number; no name, id or address (who sent one is kept only as the address's hash, for the limits).
//
//   GET /echoes?area=<AAA>   "echoes <N>", then a line an echo, each map's newest first:
//                            <MAP> <HERO> <EVERY_MS> <X,Y,Z,DIR,POSE> ...
//   POST /echoes?area=<AAA>  "echo <MAP> <HERO> <EVERY_MS> <X,Y,Z,DIR,POSE> ..." -> "ok"
// A refusal is a status other than 200 and "<WHY>: <words>" (bad, today).
const ECHOES_PER_MAP = 12;     // kept for a map: the newest
const ECHOES_SHOWN = 3;        // a map's newest, sent to the games
const ECHOES_MINE_A_MAP = 2;   // one address's on a map: a newer one replaces its oldest there
const ECHO_ADDS_A_DAY = 60;    // an address's, in an area
const ECHO_SAMPLES_MIN = 4;
const ECHO_SAMPLES_MAX = 40;
const ECHO_HEROES = 16;        // the Play as picks' numbers (0 Mario)
const ECHO_EVERY_MIN = 100;    // ms between samples
const ECHO_EVERY_MAX = 1000;
const ECHO_DIRS = 36;          // the facing in tens of degrees
const ECHO_POSES = 16;         // the pose's number (the games' table; one they don't know is a stand)
const ECHO_MAX_POST = 1024;
const ECHO_KEEP_MS = 14 * 24 * 3600e3; // older ones dropped
const ECHO_SAMPLE = /^(-?[0-9]{1,5}),(-?[0-9]{1,5}),(-?[0-9]{1,5}),([0-9]{1,2}),([0-9]{1,2})$/;

// an echo's samples checked: the text kept as the relay sends it, or null
function echoSamples(tokens) {
  if (tokens.length < ECHO_SAMPLES_MIN || tokens.length > ECHO_SAMPLES_MAX) {
    return null;
  }
  for (const t of tokens) {
    const m = t.match(ECHO_SAMPLE);
    if (!m) {
      return null;
    }
    const [x, y, z] = [m[1], m[2], m[3]].map((v) => int(v, -NOTE_COORD, NOTE_COORD));
    if (x === null || y === null || z === null || Number(m[4]) >= ECHO_DIRS || Number(m[5]) >= ECHO_POSES) {
      return null;
    }
  }
  return tokens.join(" ");
}

export class Echoes extends Answering {
  // the day after an echo: who left how many let go of; and each echo past ECHO_KEEP_MS
  async alarm() {
    const storage = this.ctx.storage;
    const now = Date.now();
    let next = (await dropQuota(storage)) ? nextDay() : null;
    for (const [key, echoes] of await storage.list({ prefix: "m:" })) {
      const kept = echoes.filter((e) => now - e.at < ECHO_KEEP_MS);
      if (kept.length === 0) {
        await storage.delete(key);
        continue;
      }
      if (kept.length < echoes.length) {
        await storage.put(key, kept);
      }
      const due = Math.min(...kept.map((e) => e.at)) + ECHO_KEEP_MS;
      next = next === null ? due : Math.min(next, due);
    }
    if (next !== null) {
      await storage.setAlarm(Math.max(next, now + 3600e3)); // (a busy area's: once an hour at most)
    }
  }

  async answer(request) {
    const url = new URL(request.url);
    const area = url.searchParams.get("area");
    const storage = this.ctx.storage;
    const now = Date.now();
    if (request.method === "GET") {
      const maps = await storage.list({ prefix: "m:" });
      const lines = [];
      for (const [key, echoes] of maps) {
        const newest = echoes.filter((e) => now - e.at < ECHO_KEEP_MS).sort((a, b) => b.at - a.at).slice(0, ECHOES_SHOWN);
        for (const e of newest) {
          lines.push([key.slice(2), e.h, e.e, e.s].join(" "));
        }
      }
      return say("echoes " + lines.length + (lines.length > 0 ? "\n" + lines.join("\n") : ""));
    }
    const text = await readText(request, ECHO_MAX_POST);
    if (text === null) {
      return say("bad: not an echo", 400);
    }
    const body = text.trim().split(/\s+/);
    const map = body[1] || "";
    if (body[0] !== "echo" || body.length < 4) {
      return say("bad: echo", 400);
    }
    if (!NOTE_MAP.test(map) || !map.startsWith(area + "_")) {
      return say("bad: not a map of this area", 400);
    }
    const hero = int(body[2], 0, ECHO_HEROES - 1);
    const every = int(body[3], ECHO_EVERY_MIN, ECHO_EVERY_MAX);
    const samples = echoSamples(body.slice(4));
    if (hero === null || every === null || samples === null) {
      return say("bad: not an echo", 400);
    }
    const hash = await addressHash(request, this.env, "echoes");
    if (!(await mapFits(storage, map))) {
      return say("bad: not a map of this area", 400);
    }
    if (!(await spend(storage, "echo", hash, ECHO_ADDS_A_DAY))) {
      return say("today: no more echoes in this area today", 429);
    }
    let echoes = ((await storage.get("m:" + map)) || []).filter((e) => now - e.at < ECHO_KEEP_MS);
    const mine = echoes.filter((e) => e.by === hash).sort((a, b) => a.at - b.at);
    if (mine.length >= ECHOES_MINE_A_MAP) {
      const oldest = mine[0];
      echoes = echoes.filter((e) => e !== oldest);
    }
    echoes.push({ h: hero, e: every, s: samples, at: now, by: hash });
    echoes.sort((a, b) => a.at - b.at);
    while (echoes.length > ECHOES_PER_MAP) {
      echoes.shift(); // (the oldest)
    }
    await storage.put("m:" + map, echoes);
    await ringBy(storage, nextDay());
    return say("ok");
  }
}

// Leaderboards: one Durable Object per board, game (the disc's ID) and Paper
// Cut version, since a replay plays out the same only on the version that
// made it. Each entry is a run's time in frames and its replay (zlib), the
// best BOARD_ENTRIES kept, one per address. The relay can't play a replay:
// the uploading game checked its run by playing it back before sending, and
// each game that plays an entry back says whether it finished in the same
// frames (/check), counted once per address.
//
//   GET /board?board=&game=&v=   "board <N>", then a line an entry, fastest first:
//                                <ID> <FRAMES> <CHECKS> <FAILS> <DATE> <NAME, percent-encoded>
//   POST /board?...&frames=<N>&name=<NAME>   (body: the replay) -> "ok <ID> <RANK>"
//   GET /replay?...&id=<ID>      the replay
//   POST /check?...&id=<ID>      "<FRAMES>": the frames its playback here took -> "ok <CHECKS> <FAILS>"
// A refusal is a status other than 200 and "<WHY>: <words>" (slower, today,
// big, gone).
export class Board extends Answering {
  async dropReplay(entry) {
    const keys = [];
    for (let i = 0; i < entry.chunks; i++) {
      keys.push("r:" + entry.id + ":" + i);
    }
    if (keys.length > 0) {
      await this.ctx.storage.delete(keys);
    }
  }

  // the board's end ("due") and the alarm for it: a seed's ROGUE_KEEP_MS after its first run, any other's
  // BOARD_KEEP_MS after its last. spent: the day's allowance is to be let go of too, so it rings the next day
  async keepUntil(storage, url, spent = false) {
    if (typeof storage.setAlarm !== "function") {
      return;
    }
    const rogue = (url.searchParams.get("board") || "").startsWith("rogue-");
    const was = await storage.get("due");
    const due = !rogue ? Date.now() + BOARD_KEEP_MS
              : was !== undefined ? was : (await storage.getAlarm()) || Date.now() + ROGUE_KEEP_MS;
    if (due !== was) {
      await storage.put("due", due);
    }
    await storage.setAlarm(spent ? Math.min(due, nextDay()) : due);
  }

  async answer(request) {
    const url = new URL(request.url);
    const storage = this.ctx.storage;
    if (request.method === "POST") {
      return this.post(request, url, storage);
    }
    const entries = (await storage.get("e")) || [];
    if (entries.length > 0 && (await storage.get("due")) === undefined) {
      await this.keepUntil(storage, url); // (a board from before boards had an end)
    }
    if (url.pathname === "/board" && request.method === "GET") {
      // (a rogue board's lines end with the score's floor and frames: older games read the first six)
      const rogue = (url.searchParams.get("board") || "").startsWith("rogue-");
      const lines = entries.map((e) =>
        [e.id, e.frames, e.checks.length, e.fails.length, e.date, encodeURIComponent(e.name)]
          .concat(rogue ? [rogueFloor(e.frames), e.frames % 2 ** ROGUE_SHIFT] : []).join(" "));
      return say("board " + entries.length + (lines.length > 0 ? "\n" + lines.join("\n") : ""));
    }
    if (url.pathname === "/replay" && request.method === "GET") {
      const e = entries.find((x) => x.id === url.searchParams.get("id"));
      if (!e) {
        return say("gone: that run isn't on the board any more", 404);
      }
      const keys = [];
      for (let i = 0; i < e.chunks; i++) {
        keys.push("r:" + e.id + ":" + i);
      }
      const got = await storage.get(keys);
      const parts = keys.map((k) => got.get(k));
      if (parts.some((p) => !p)) {
        return say("broken: that run's replay is incomplete", 500);
      }
      const size = parts.reduce((n, p) => n + p.byteLength, 0);
      const out = new Uint8Array(size);
      let at = 0;
      for (const p of parts) {
        out.set(new Uint8Array(p), at);
        at += p.byteLength;
      }
      return new Response(out, { headers: { ...TEXT, "content-type": "application/octet-stream" } });
    }
    return say("Not here", 404);
  }

  // An upload or a check. Everything that isn't storage (the body, the address's hash) is awaited
  // before the entries are read: a Durable Object lets another request in only while it awaits
  // something else, so between this read of "e" and its write nothing else runs (an upload that
  // awaited its body after reading "e" wrote back a copy without a run another had put there meanwhile).
  async post(request, url, storage) {
    if (url.pathname !== "/check" && url.pathname !== "/board") {
      return say("Not here", 404);
    }
    const hash = await addressHash(request, this.env);
    if (url.pathname === "/check") {
      const text = await readText(request);
      const entries = (await storage.get("e")) || [];
      const e = entries.find((x) => x.id === url.searchParams.get("id"));
      if (!e) {
        return say("gone: that run isn't on the board any more", 404);
      }
      const frames = int((text || "").trim(), 1, 0x7fffffff);
      if (frames === null) {
        return say("bad: not a check", 400);
      }
      if (e.by !== hash && !e.checks.includes(hash) && !e.fails.includes(hash)) {
        if (!(await spend(storage, "check", hash, CHECKS_A_DAY))) {
          return say("today: no more checks today", 429);
        }
        (frames === e.frames ? e.checks : e.fails).push(hash);
        e.checks = e.checks.slice(-100);
        e.fails = e.fails.slice(-100);
        await storage.put("e", entries);
        if ((await storage.get("due")) === undefined) {
          await this.keepUntil(storage, url, true);
        } else {
          await ringBy(storage, nextDay()); // (the day's allowance; the board's end stays)
        }
      }
      return say("ok " + e.checks.length + " " + e.fails.length);
    }
    const frames = int(url.searchParams.get("frames"), 1, 0x7fffffff);
    const name = cleanName(url.searchParams.get("name")) || "?";
    if (frames === null) {
      return say("bad: frames, please", 400);
    }
    const rogue = (url.searchParams.get("board") || "").startsWith("rogue-");
    if (rogue && (rogueFloor(frames) < 1 || rogueFloor(frames) > 30)) {
      return say("bad: not a roguelike score", 400);
    }
    if (Number(request.headers.get("content-length") || "0") > MAX_REPLAY) {
      return say("big: that replay is larger than a board keeps", 413);
    }
    const replay = new Uint8Array(await request.arrayBuffer());
    if (replay.byteLength > MAX_REPLAY) {
      return say("big: that replay is larger than a board keeps", 413);
    }
    if (replay.byteLength < 16 || replay[0] !== 0x78) {
      return say("bad: not a replay", 400);
    }
    // where a run would go among the entries: [its own older one, the others, its rank], or why it doesn't
    const place = (entries) => {
      const mine = entries.find((e) => e.by === hash);
      if (mine && mine.frames <= frames) {
        return say("slower: your run on this board is as fast or faster", 409);
      }
      const others = entries.filter((e) => e !== mine);
      const rank = others.filter((e) => e.frames <= frames).length;
      return rank >= BOARD_ENTRIES ? say("slower: the board's runs are all faster", 409) : [mine, others, rank];
    };
    const first = place((await storage.get("e")) || []);
    if (!Array.isArray(first)) {
      return first;
    }
    // (every board together: the Lobby knows what this network and everyone sent today)
    try {
      const said = await askLobby(this.env, "/allow", { key: await shareKey(request, this.env), bytes: replay.byteLength });
      if (said.startsWith("today")) {
        return say("today: no more runs on the boards today", 429);
      }
    } catch {
      // (the Lobby not there: the board's own limits hold)
    }
    const now = place((await storage.get("e")) || []); // (again: from here on, only storage is awaited)
    if (!Array.isArray(now)) {
      return now;
    }
    const [mine, others, rank] = now;
    if (!(await spend(storage, "upload", hash, UPLOADS_A_DAY))) {
      return say("today: no more runs on this board today", 429);
    }
    const entry = {
      id: newTicket().slice(0, 12), frames, name, date: new Date().toISOString().slice(0, 10), by: hash,
      chunks: Math.ceil(replay.byteLength / CHUNK), checks: [], fails: [],
    };
    for (let i = 0; i < entry.chunks; i++) {
      await storage.put("r:" + entry.id + ":" + i, replay.slice(i * CHUNK, (i + 1) * CHUNK).buffer);
    }
    if (mine) {
      await this.dropReplay(mine);
    }
    others.splice(rank, 0, entry);
    for (const dropped of others.splice(BOARD_ENTRIES)) {
      await this.dropReplay(dropped);
    }
    await storage.put("e", others);
    await this.keepUntil(storage, url, true);
    return say("ok " + entry.id + " " + (rank + 1));
  }

  // the board's end (no "due": a seed's board from before 0.7.1, whose alarm was its end), or a day's allowance's
  async alarm() {
    const storage = this.ctx.storage;
    const due = await storage.get("due");
    if (due === undefined || Date.now() >= due) {
      await storage.deleteAll();
      return;
    }
    await storage.setAlarm((await dropQuota(storage)) ? Math.min(due, nextDay()) : due);
  }
}

// Bingo rooms (port/settings/features/bingo.cpp, docs/MODES.md): lockout
// bingo, each player on their own game. One Durable Object per room code; it
// keeps the room's card (the seed the first player brought), its players (by
// name, in the order they came) and who claimed each square first. Plain
// HTTPS GETs, asked every few seconds while a player has the room open:
//
//   GET /bingo/<ROOM>?name=<NAME>&seed=<SEED>[&claim=<CELL>,<CELL>...]
//
//   bingo <SEED>
//   you <I>
//   player <I> <NAME, percent-encoded>      (each player)
//   claim <CELL> <I>                        (each square claimed)
//
// A claim on a square already claimed changes nothing: the first stays. One asked
// with another card's seed is for that card (a player who joins with one in play):
// not taken. A room forgets everything BINGO_LIFETIME_MS after it was made.
const BINGO_SEED = /^[0-9A-Z_-]{1,24}$/;
const BINGO_PLAYERS = 8;
const BINGO_CELLS = 25;
const BINGO_LIFETIME_MS = 24 * 3600e3;

export class Bingo extends Answering {
  async alarm() {
    await this.ctx.storage.deleteAll();
  }

  async answer(request) {
    const params = new URL(request.url).searchParams;
    const name = cleanName(params.get("name"));
    const seed = (params.get("seed") || "").toUpperCase();
    if (name === "") {
      return say("bad: name, please", 400);
    }
    const now = Date.now();
    let room = (await this.ctx.storage.get("room")) || null;
    if (room && now - room.made > BINGO_LIFETIME_MS) {
      room = null;
    }
    const before = JSON.stringify(room);
    if (!room) {
      if (!BINGO_SEED.test(seed)) {
        return say("bad: seed, please", 400);
      }
      room = { made: now, seed, players: [], claims: {} };
    }
    let you = room.players.indexOf(name);
    if (you < 0) {
      if (room.players.length >= BINGO_PLAYERS) {
        return say("That room is full", 409);
      }
      room.players.push(name);
      you = room.players.length - 1;
    }
    const claims = seed === room.seed ? params.get("claim") || "" : "";
    for (const c of claims.split(",").slice(0, BINGO_CELLS)) {
      const cell = Number.parseInt(c, 10);
      if (cell >= 0 && cell < BINGO_CELLS && !(cell in room.claims)) {
        room.claims[cell] = you;
      }
    }
    if (JSON.stringify(room) !== before) { // (asked every few seconds: written only when something changed)
      await this.ctx.storage.put("room", room);
      if (typeof this.ctx.storage.setAlarm === "function") {
        await this.ctx.storage.setAlarm(room.made + BINGO_LIFETIME_MS + 60e3);
      }
    }
    let text = "bingo " + room.seed + "\nyou " + you + "\n";
    room.players.forEach((p, i) => {
      text += "player " + i + " " + encodeURIComponent(p) + "\n";
    });
    for (const [cell, who] of Object.entries(room.claims)) {
      text += "claim " + cell + " " + who + "\n";
    }
    return say(text);
  }
}

// The daily seed's results boards (port/settings/features/daily.cpp,
// docs/MODES.md): one Durable Object per day (UTC), the best time per name.
//
//   GET /daily/<YYYYMMDD>                                   the board
//   GET /daily/<YYYYMMDD>?name=<NAME>&ms=<MS>&game=<ID>&v=<VERSION>   a time sent
//
//   daily <YYYYMMDD> <FINISHED> [<THIS NAME'S RANK>]
//   logic <N>                                               (only when asked with &logic=<N>)
//   <RANK> <MS> <NAME, percent-encoded> <GAME>             (the best DAILY_SHOWN)
//
// A time is taken only for today or the two days before (a run started late in
// the day), between DAILY_MIN_MS and DAILY_MAX_MS; a name keeps its best. One
// address may send under DAILY_NAMES_PER_ADDRESS names a day (kept as a hash
// salted with the day, never the address). A day's board is dropped
// DAILY_KEEP_MS after its first time.
//
// &logic=<N> (0.7.1: 3 to 99, the randomizer's logic): the same date's seed puts things elsewhere by another logic, so
// each has a board of its own ("<YYYYMMDD>-logic<N>"). Without it: 0.7.0's, logic 2. The answer's "logic" line tells a
// game that this relay knows the word: an older one would take its time for 0.7.0's board.
const DAILY_SHOWN = 50;
const DAILY_MIN_MS = 5 * 60e3;
const DAILY_MAX_MS = 7 * 24 * 3600e3;
const DAILY_NAMES_PER_ADDRESS = 3;
const DAILY_KEEP_MS = 40 * 24 * 3600e3;

// the logic a daily board is asked for: 0 without the word, null when it isn't one
function dailyLogic(params) {
  const all = params.getAll("logic");
  return all.length === 0 ? 0 : all.length === 1 && /^([3-9]|[1-9][0-9])$/.test(all[0]) ? Number(all[0]) : null;
}

function logicLine(logic) {
  return logic ? "\nlogic " + logic : "";
}

// the day's number since 1970-01-01 (UTC), or null when it isn't a date
function dayNumber(yyyymmdd) {
  const y = Number(yyyymmdd.slice(0, 4)), m = Number(yyyymmdd.slice(4, 6)), d = Number(yyyymmdd.slice(6, 8));
  const at = new Date(Date.UTC(y, m - 1, d));
  if (at.getUTCFullYear() !== y || at.getUTCMonth() !== m - 1 || at.getUTCDate() !== d) {
    return null;
  }
  return Math.floor(at.getTime() / 86400e3);
}

// The daily and raid boards: one stored value, each name's best entry and the
// names each address (as a hash) sent under, the whole of it dropped a while
// after its first entry. Sized to stay one small value: past NAMED_BOARD_NAMES
// names, a new one goes on only if it beats the last, which leaves.
const NAMED_BOARD_NAMES = 600;
const NAMED_BOARD_ADDRESSES = 1000;

class NamedBoard extends Answering {
  async board() {
    return (await this.ctx.storage.get("board")) || { best: {}, addresses: {} };
  }

  // the names, best first (compare: below 0 when its first entry is better)
  ranked(board, compare) {
    return Object.entries(board.best).sort((a, b) => compare(a[1], b[1]));
  }

  // name's entry sent: kept when it's the name's first or better than its
  // last. A refusal (a Response), or null when it's on the board. who: the
  // sender's addressHash with opts.scope, worked out before the board was read
  // (only storage is awaited between that read and the write here, so no
  // other request runs in between and writes back an older copy).
  async enter(who, board, opts, name, entry) {
    const { perAddress, keepMs, compare, closes } = opts;
    const old = board.best[name];
    let dropped = null;
    if (!old && Object.keys(board.best).length >= NAMED_BOARD_NAMES) {
      const last = this.ranked(board, compare).pop();
      if (compare(entry, last[1]) >= 0) {
        return say("slower: the board is full of better ones", 409);
      }
      dropped = last[0];
    }
    const names = board.addresses[who] || [];
    if (!names.includes(name)) {
      if (names.length >= perAddress) {
        return say("names: enough names from here for this board", 429);
      }
      if (names.length === 0 && Object.keys(board.addresses).length >= NAMED_BOARD_ADDRESSES) {
        return say("full: this board takes no more senders", 429);
      }
      names.push(name);
      board.addresses[who] = names;
    }
    if (!old || compare(entry, old) < 0) {
      board.best[name] = entry;
      if (dropped !== null) {
        delete board.best[dropped];
      }
    }
    if ((await this.ctx.storage.getAlarm()) === null) {
      board.drop = Date.now() + keepMs;
      await this.ctx.storage.setAlarm(Math.min(closes, board.drop));
    }
    await this.ctx.storage.put("board", board);
    return null;
  }

  // the board closed to new entries (closes): who sent which names let go of; then its end (drop; a board from
  // before 0.7.1 has only that)
  async alarm() {
    const board = await this.board();
    if (!board.drop || Date.now() >= board.drop) {
      await this.ctx.storage.deleteAll();
      return;
    }
    board.addresses = {};
    await this.ctx.storage.put("board", board);
    await this.ctx.storage.setAlarm(board.drop);
  }
}

const DAILY = {
  perAddress: DAILY_NAMES_PER_ADDRESS,
  keepMs: DAILY_KEEP_MS,
  compare: (a, b) => a.ms - b.ms || a.at - b.at,
};

export class Daily extends NamedBoard {
  async answer(request) {
    const url = new URL(request.url);
    const day = url.pathname.split("/").pop();
    const params = url.searchParams;
    const logic = dailyLogic(params);
    const who = params.has("ms") ? await addressHash(request, this.env, "daily:" + day + (logic ? ":logic" + logic : "")) : null;
    const board = await this.board();
    let rankOf = null;
    if (params.has("ms")) {
      const name = cleanName(params.get("name"));
      const ms = int(params.get("ms"), DAILY_MIN_MS, DAILY_MAX_MS);
      const game = GAME.test(params.get("game") || "") ? params.get("game") : "?";
      const age = Math.floor(Date.now() / 86400e3) - dayNumber(day);
      if (name === "" || ms === null || age < 0 || age > 2) {
        return say("bad: not a time for this board", 400);
      }
      const refused = await this.enter(who, board, { ...DAILY, closes: (dayNumber(day) + 3) * 86400e3 }, name,
                                       { ms, game, at: Date.now() });
      if (refused) {
        return refused;
      }
      rankOf = name;
    }
    const sorted = this.ranked(board, DAILY.compare);
    let text = "daily " + day + " " + sorted.length;
    if (rankOf !== null) {
      text += " " + (sorted.findIndex(([n]) => n === rankOf) + 1);
    }
    text += logicLine(logic) + "\n";
    sorted.slice(0, DAILY_SHOWN).forEach(([n, t], i) => {
      text += i + 1 + " " + t.ms + " " + encodeURIComponent(n) + " " + t.game + "\n";
    });
    return say(text);
  }
}

// The raid boss's weekly boards (port/settings/features/raid.cpp, docs/RAID.md): one Durable Object
// per week (weeks since Monday 1969-12-29, UTC), the best clear per party name.
//
//   GET /raid/<WEEK>                                                    the week's boss and board
//   GET /raid/<WEEK>?name=<NAME>&boss=<B>&turns=<T>&frames=<F>&players=<P>&game=<ID>&v=<VERSION>
//                                                                       a clear sent
//
//   raid <WEEK> <BOSS> <CLEARS> [<THIS NAME'S RANK>]
//   <RANK> <TURNS> <FRAMES> <PLAYERS> <NAME, percent-encoded> <GAME>   (the best RAID_SHOWN)
//
// The week's boss is the rotation's (raidBossOf: the game's portRaidOfWeek, port/src/aurora/raid_aurora.c,
// which needs no network: the same list in the same order), so the game can tell a computer whose date
// is off. A clear is taken only for this week or the last (a fight that ended after Monday came), for
// that week's boss, with 2 to 4 players, at least RAID_MIN_TURNS turns and RAID_MIN_FRAMES frames; a
// name keeps its best (fewest turns, then frames). One address may send under RAID_NAMES_PER_ADDRESS
// names a week (kept as a hash salted with the week, never the address). A week's board is dropped
// RAID_KEEP_MS after its first clear.
const RAID_BOSSES = 6; // kBosses in raid_aurora.c: Bonetail, Hooktail, Magnus 2.0, Gloomtail, Macho Grubba, Smorg
const RAID_SHOWN = 50;
const RAID_MIN_TURNS = 4;
const RAID_MAX_TURNS = 999;
const RAID_MIN_FRAMES = 60 * 60;
const RAID_MAX_FRAMES = 60 * 60 * 60 * 6;
const RAID_NAMES_PER_ADDRESS = 4;
const RAID_KEEP_MS = 120 * 24 * 3600e3;
const RAID_MAX_NAME = 80; // a party's names, "A & B & C & D"

function raidWeekNow() {
  return Math.floor((Math.floor(Date.now() / 86400e3) + 3) / 7);
}

function raidBossOf(week) {
  return week % RAID_BOSSES;
}

const RAID = {
  perAddress: RAID_NAMES_PER_ADDRESS,
  keepMs: RAID_KEEP_MS,
  compare: (a, b) => a.turns - b.turns || a.frames - b.frames || a.at - b.at,
};

export class Raid extends NamedBoard {
  async answer(request) {
    const url = new URL(request.url);
    const week = Number.parseInt(url.pathname.split("/").pop(), 10);
    const params = url.searchParams;
    const boss = raidBossOf(week);
    const who = params.has("turns") ? await addressHash(request, this.env, "raid:" + week) : null;
    const board = await this.board();
    let rankOf = null;
    if (params.has("turns")) {
      const name = cleanName(params.get("name"), RAID_MAX_NAME);
      const turns = int(params.get("turns"), RAID_MIN_TURNS, RAID_MAX_TURNS);
      const frames = int(params.get("frames"), RAID_MIN_FRAMES, RAID_MAX_FRAMES);
      const players = int(params.get("players"), 1, 4); // (Raid 2.0's solo clears too: 1 player)
      const age = raidWeekNow() - week;
      const game = GAME.test(params.get("game") || "") ? params.get("game") : "?";
      if (name === "" || int(params.get("boss"), 0, RAID_BOSSES - 1) !== boss || turns === null ||
          frames === null || players === null || age < 0 || age > 1) {
        return say("bad: not a clear for this board", 400);
      }
      const closes = ((week + 2) * 7 - 3) * 86400e3; // (the Monday after the week after it)
      const refused = await this.enter(who, board, { ...RAID, closes }, name,
                                       { turns, frames, players, game, at: Date.now() });
      if (refused) {
        return refused;
      }
      rankOf = name;
    }
    const sorted = this.ranked(board, RAID.compare);
    let text = "raid " + week + " " + boss + " " + sorted.length;
    if (rankOf !== null) {
      text += " " + (sorted.findIndex(([n]) => n === rankOf) + 1);
    }
    text += "\n";
    sorted.slice(0, RAID_SHOWN).forEach(([n, c], i) => {
      text += i + 1 + " " + c.turns + " " + c.frames + " " + c.players + " " + encodeURIComponent(n) + " " + c.game + "\n";
    });
    return say(text);
  }
}

// --- letters from friends (0.6.0) ---
//
// Set-phrase mail between friends (port/src/common/letters_pc.c, docs/ONLINE_RELAY.md): a letter is a paper
// note's phrase and word (numbers: the games have the text, in every language) and the sender's letters
// address, never free text, so nothing needs moderating. Each player's game makes its own letters address
// (8 characters, as a room code's) and key (32 hex digits) once; friends learn the address when they play in a
// room together. A box is one Durable Object per address, named by the address's hash (mailBoxHash): the
// address itself is never kept. The first "take" claims the box with its key's hash; only that key takes after.
//
//   POST /mail?to=<ADDRESS>  "send <FROM> <PHRASE> <WORD>"  -> "ok <ID>"
//                            "take <KEY>"                   -> "letters <N>", then a line a letter, oldest first:
//                                                              <ID> <FROM> <PHRASE> <WORD> <SENT, unix seconds>
//                                                              (the box emptied: the game keeps them)
// A refusal is a status other than 200 and "<WHY>: <words>": bad, self, full (the box holds MAIL_BOX), today
// (this address's letters to the box today, or the relay's day mostly used), key (another key's box).
// A letter is dropped MAIL_KEEP_MS after it was sent, taken or not (an alarm empties a forgotten box). Each
// request is counted in the relay's day (the Lobby's meter); sends stop once the day is BUSY_AT used.
const MAIL_ADDRESS = /^[0-9A-Z]{8}$/;
const MAIL_KEY = /^[0-9a-f]{32}$/;
const MAIL_BOX = 20;              // letters a box holds
const MAIL_A_DAY = 5;             // one address's letters to one box a day
const MAIL_KEEP_MS = 7 * 24 * 3600e3;
const MAIL_PHRASES = 256;         // (the paper notes' numbers: a game shows "?" for one it doesn't know)
const MAIL_WORDS = 1024;

async function sha256hex(text) {
  return hex(new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text))));
}

// a box's name: its address hashed with HASH_SALT (the relay never keeps the address)
async function mailBoxHash(env, address) {
  return (await sha256hex((env.HASH_SALT || "papercut") + ":mail:" + address)).slice(0, 32);
}

export class Mail extends Answering {
  // the request counted in the relay's day; [used, limit] as the Lobby says it ([0, limit] when it can't)
  async meter() {
    try {
      const res = await this.env.LOBBY.get(this.env.LOBBY.idFromName("lobby")).fetch("https://lobby/meter", {
        method: "POST",
        body: JSON.stringify({ day: today(), units: 20 }),
      });
      const m = String(await res.text()).match(/^budget (\d+) (\d+)/);
      if (m) {
        return [Number(m[1]), Number(m[2])];
      }
    } catch {
      // the count is a guide: letters work without it
    }
    return [0, dayLimit(this.env)];
  }

  // the box's letters still in their week (the older ones dropped)
  async letters() {
    const now = Date.now();
    const all = (await this.ctx.storage.get("l")) || [];
    const kept = all.filter((l) => now - l.at < MAIL_KEEP_MS);
    if (kept.length !== all.length) {
      await this.ctx.storage.put("l", kept);
    }
    return kept;
  }

  async answer(request) {
    const text = await readText(request);
    const hash = await addressHash(request, this.env, "mail");
    const [used, limit] = await this.meter();
    if (text === null) {
      return say("bad: not a letter", 400);
    }
    const body = text.trim().split(/\s+/);
    const to = new URL(request.url).searchParams.get("to");
    if (body[0] === "send" && body.length === 4) {
      const phrase = int(body[2], 0, MAIL_PHRASES - 1);
      const word = int(body[3], 0, MAIL_WORDS - 1);
      if (!MAIL_ADDRESS.test(body[1]) || phrase === null || word === null) {
        return say("bad: not a letter", 400);
      }
      if (body[1] === to) {
        return say("self: that's your own letters address", 400);
      }
      if (used >= limit * BUSY_AT) {
        return say("today: letters rest until midnight UTC", 429);
      }
      const letters = await this.letters();
      if (letters.length >= MAIL_BOX) {
        return say("full: that friend's letters box is full", 409);
      }
      if (!(await spend(this.ctx.storage, "send", hash, MAIL_A_DAY))) {
        return say("today: no more letters to that friend today", 429);
      }
      const id = newTicket().slice(0, 12);
      letters.push({ id, from: body[1], phrase, word, at: Date.now() });
      await this.ctx.storage.put("l", letters);
      if ((await this.ctx.storage.getAlarm()) === null) {
        await this.ctx.storage.setAlarm(Date.now() + MAIL_KEEP_MS);
      }
      return say("ok " + id);
    }
    if (body[0] === "take" && body.length === 2) {
      if (!MAIL_KEY.test(body[1])) {
        return say("bad: not a key", 400);
      }
      const key = await sha256hex("key:" + body[1]);
      const owner = await this.ctx.storage.get("k");
      if (owner && owner !== key) {
        return say("key: that letters box is another key's", 403);
      }
      if (!owner) {
        await this.ctx.storage.put("k", key); // (the first take claims the box)
      }
      const letters = await this.letters();
      if (letters.length > 0) {
        await this.ctx.storage.put("l", []);
      }
      return say("letters " + letters.length + (letters.length > 0 ? "\n" : "") +
                 letters.map((l) => [l.id, l.from, l.phrase, l.word, Math.floor(l.at / 1000)].join(" ")).join("\n"));
    }
    return say("bad: send or take", 400);
  }

  // a week after the first letter came: what's past its week goes; an empty box keeps only its key's hash (a
  // few bytes: the box stays its owner's)
  async alarm() {
    const letters = await this.letters();
    if (letters.length === 0) {
      await this.ctx.storage.delete(["l", "quota"]);
      return;
    }
    await dropQuota(this.ctx.storage);
    const oldest = Math.min(...letters.map((l) => l.at));
    await this.ctx.storage.setAlarm(oldest + MAIL_KEEP_MS);
  }
}

// --- the weekend goal (port/settings/features/community_goal.cpp, docs/ONLINE_RELAY.md) ---
//
// One shared target each weekend for everyone who turned it on (Settings, Online: Weekend goal, off by default):
// "2,000 Superguards", counted here from what each game adds once a session. One Durable Object per week (weeks
// since Monday 1969-12-29, UTC, as the raid's); the week's goal is the rotation's (goalKindOf, the game's own copy
// in community_goal.cpp: the same list in the same order), so the game knows it with no request.
//
//   GET  /goal/<WEEK>                          -> "goal <WEEK> <KIND> <TARGET> <TOTAL> <HELPERS> <OPEN>"
//   POST /goal/<WEEK>  "add <KIND> <N> <TOKEN>" -> the same line, the count added
//
// OPEN is 1 while adds are taken: from Friday 00:00 UTC of the week to Monday 06:00 UTC after it. An add must be
// for the week's goal, 1 to that goal's most for one session (GOALS[kind].most), with the device's token (16 hex
// digits, made once by the game): its hash counts the helpers (each device once), never the token itself, and the
// address's hash allows GOAL_ADDS_A_DAY adds a day. The total stops at 4 times the target. Each add is counted in
// the relay's day (the Lobby's meter) and adds stop once the day is BUSY_AT used; reads aren't metered (one a few
// minutes a game at most, and the board the game shows is its own copy). A week is dropped GOAL_KEEP_MS after its
// first add. A refusal is a status other than 200 and "<WHY>: <words>": bad, closed, today.
const GOALS = [
  { name: "superguards", target: 2000, most: 1500 },
  { name: "enemies", target: 20000, most: 6000 },
  { name: "coins", target: 250000, most: 50000 },
  { name: "stylish", target: 5000, most: 3000 },
  { name: "battles", target: 5000, most: 1500 },
  { name: "hammers", target: 50000, most: 20000 },
  { name: "jumps", target: 200000, most: 60000 },
  { name: "star_points", target: 100000, most: 30000 },
];
const GOAL_TOKEN = /^[0-9a-f]{16}$/;
const GOAL_ADDS_A_DAY = 4;
const GOAL_HELPERS_KEPT = 5000; // device hashes kept to count each once (past it, every add counts a helper)
const GOAL_KEEP_MS = 30 * 24 * 3600e3;

function goalKindOf(week) {
  return (week * 5 + 3) % GOALS.length;
}

// adds for week are taken from its Friday 00:00 UTC to the Monday 06:00 UTC after it
function goalOpen(week, at = Date.now()) {
  const friday = (week * 7 + 1) * 86400e3;
  const monday = (week * 7 + 4) * 86400e3 + 6 * 3600e3;
  return at >= friday && at < monday;
}

function goalLine(week, g) {
  const kind = goalKindOf(week);
  return "goal " + week + " " + kind + " " + GOALS[kind].target + " " + g.total + " " + g.helpers + " " +
         (goalOpen(week) ? 1 : 0);
}

export class Goal extends Answering {

  async answer(request) {
    const url = new URL(request.url);
    const week = Number.parseInt(url.pathname.split("/").pop(), 10);
    const storage = this.ctx.storage;
    if (request.method === "GET") {
      const g = (await storage.get("g")) || { total: 0, helpers: 0, seen: [] };
      return say(goalLine(week, g));
    }
    const text = await readText(request);
    if (text === null) {
      return say("bad: not an add", 400);
    }
    const body = text.trim().split(/\s+/);
    const kind = goalKindOf(week);
    const n = body[0] === "add" && body.length === 4 && int(body[1], 0, GOALS.length - 1) === kind
      ? int(body[2], 1, GOALS[kind].most) : null;
    if (n === null || !GOAL_TOKEN.test(body[3] || "")) {
      return say("bad: not an add for this week's goal", 400);
    }
    if (!goalOpen(week)) {
      return say("closed: this goal takes adds over its weekend only", 409);
    }
    try {
      const res = await this.env.LOBBY.get(this.env.LOBBY.idFromName("lobby")).fetch("https://lobby/meter", {
        method: "POST",
        body: JSON.stringify({ day: today(), units: 20 }),
      });
      const m = String(await res.text()).match(/^budget (\d+) (\d+)/);
      if (m && Number(m[1]) >= Number(m[2]) * BUSY_AT) {
        return say("today: the relay rests until midnight UTC", 429);
      }
    } catch {
      // (the count is a guide: adds work without it)
    }
    const hash = await addressHash(request, this.env, "goal:" + week);
    if (!(await spend(storage, "add", hash, GOAL_ADDS_A_DAY))) {
      return say("today: enough adds from here today", 429);
    }
    const device = (await sha256hex((this.env.HASH_SALT || "papercut") + ":goal:" + week + ":" + body[3])).slice(0, 16);
    // read-modify-write only after all non-storage awaits so DO input gates protect the update
    const g = (await storage.get("g")) || { total: 0, helpers: 0, seen: [] };
    if (!g.seen.includes(device)) {
      g.helpers++;
      if (g.seen.length < GOAL_HELPERS_KEPT) {
        g.seen.push(device);
      }
    }
    g.total = Math.min(g.total + n, GOALS[kind].target * 4);
    await storage.put("g", g);
    if ((await storage.getAlarm()) === null) {
      await storage.setAlarm(Date.now() + GOAL_KEEP_MS);
    }
    return say(goalLine(week, g));
  }

  async alarm() {
    await this.ctx.storage.deleteAll();
  }
}

// --- the faster route (0.7.1): TURN ---
//
// Two games in a room may send their sealed packets by UDP through Cloudflare Realtime TURN instead of this relay, and
// neither sees the other's address. This hands out the short-lived credentials for it, and is what keeps its bill down:
// Cloudflare has no spending limit for TURN (docs/ONLINE_RELAY.md, "The faster route", has the words and the sums).
//
// A game asks with the text "turn" on its room connection (Room.turnAsk); the Room asks the one Turn object:
//   POST /give {room, place, net}   -> {seconds, server, user, pass, again} or {no: <WHY>, wait: <SECONDS>}
//   POST /drop {room, places}       a player left for good (places null: the whole room): theirs are revoked
//   POST /switch {on}               the owner's RELAY_TURN, told by the Worker (turnSwitch)
//   POST /rest {until, why}         the relay's day nearly used, told by the Lobby (restTurn): nothing more until then
//   GET /turn                       a few numbers for the owner
//
// Kept in storage: "c:<ID>" a credential (ID: random, Cloudflare's customIdentifier for its usage; the room's object id,
// the place's ticket hashed, the network's hash, times, bytes; its user name and password only sealed, with a key made
// from the TURN key's token, which is never in storage), "st" the days' bytes and the counts. Never a code or address.
//
// Off without its binding or its four secrets, or with RELAY_TURN anything but "on": every ask is answered "turn no off".
const TURN_API = "https://rtc.live.cloudflare.com/v1/turn/keys";
const TURN_USAGE = "https://api.cloudflare.com/client/v4/graphql";
const TURN_SERVER = "turn.cloudflare.com";
const TURN_DAY_GB = 30;                 // (env.RELAY_TURN_DAY_GB) a day's allowance, bytes from Cloudflare to players
const TURN_KEEP_DAYS = 5;               // unused days carried over: this many days' worth at most
const TURN_WINDOW = 31;                 // and never more in so many days than as many allowances (930 of 1,000 free GB)
const TURN_OVER = 3e9;                  // past the allowance no new ones; this much past it, all are revoked
const TURN_FAST = 60e9;                 // bytes an hour in all: everything revoked and stopped
const TURN_ONE_BASE = 0.5e9;            // one credential's bytes: this, and
const TURN_ONE_HOUR = 2e9;              // this for each hour it has lived (a busy four-player room's: 0.5 an hour)
const TURN_LIFE = 3600;                 // (env.RELAY_TURN_LIFE) seconds: whatever else breaks, nothing outlives this
const TURN_RENEW_MS = 15 * 60e3;        // asked for with less than this left (a quarter of its life at most): a new one
const TURN_LIVE = 100;                  // (env.RELAY_TURN_LIVE) at once, for everyone
const TURN_NET_LIVE = 16;               // of one network's
const TURN_NET_DAY = 60;
const TURN_ALL_DAY = 1500;              // a day, should Cloudflare's usage ever read as nothing
const TURN_PLACE_HOUR = 12;             // for one place in a room
const TURN_ASKS = 10;                   // one connection's asks passed on in TURN_ASKS_MS
const TURN_ASKS_MS = 10 * 60e3;
// a game's TURN session isn't closed when its connection ends (libjuice): it lives on up to 10 minutes. So a credential
// counts as live this long after it was revoked or ran out
const TURN_LINGER_MS = 10 * 60e3;
const TURN_LOOK_MS = 60e3;              // Cloudflare's usage read this often while any is live
const TURN_FRESH_MS = 90e3;             // a new one only with a reading this new
const TURN_DARK_MS = 5 * 60e3;          // no reading for this long: all revoked
const TURN_STOP_MS = 70 * 60e3;         // a stop's length (the second in a day: until midnight UTC too)
const TURN_OFF_MS = 255 * 60e3;         // how long the owner's "off" holds unrepeated (wrangler.toml's max_delay and a bit)
// The free plan's walls (FREE_DAY...): Cloudflare's own count of the account's day, whatever used it, read this often. A
// wall FULL_AT used: no more that day. Not read for TURN_ACCOUNT_OLD_MS: nothing new. (On Workers Paid neither)
const TURN_ACCOUNT_MS = 5 * 60e3;
const TURN_ACCOUNT_OLD_MS = 15 * 60e3;
const TURN_SOON = 20;                   // the relay's day over in so many minutes at this pace: all revoked (Lobby.restTurn)
const TURN_UNWRITTEN_MS = 10 * 60e3;    // storage that couldn't be written: nothing new this long
const TURN_REVOKES = 40;                // revoked at one go (Workers Free: 50 requests out for each one in)
const TURN_MINT_WAIT_MS = 4000;
const TURN_LOOK_WAIT_MS = 3000;
const TURN_ANSWER_MS = 9000;            // a game has its answer by then (it waits 10 s)

// the settings: { on, id, token, account, usage, life (ms), live, day (bytes), api, usageUrl }, or null when not set up
function turnSetup(env) {
  const text = (v) => (typeof v === "string" ? v.trim() : "");
  const [id, token, account, usage] = [env.TURN_KEY_ID, env.TURN_KEY_TOKEN, env.TURN_ACCOUNT_ID, env.TURN_USAGE_TOKEN].map(text);
  if (!env.TURN || !/^[0-9A-Za-z_-]{8,64}$/.test(id) || !/^[0-9a-f]{32}$/i.test(account) ||
      !/^[\x21-\x7e]+$/.test(token) || !/^[\x21-\x7e]+$/.test(usage)) {
    return null;
  }
  const num = (v, lo, hi, normal) => (text(v) !== "" && Number(v) >= lo && Number(v) <= hi ? Number(v) : normal);
  // (the tests' made-up Cloudflare: on this computer only, so the key can never be sent elsewhere by a setting)
  const local = text(env.RELAY_TURN_TEST_API);
  const test = /^http:\/\/127\.0\.0\.1:\d{1,5}$/.test(local) ? local : null;
  return { on: turnWanted(env), id, token, account, usage,
           life: Math.floor(num(env.RELAY_TURN_LIFE, 60, 7200, TURN_LIFE)) * 1000,
           live: num(env.RELAY_TURN_LIVE, 0, 1000, TURN_LIVE), day: num(env.RELAY_TURN_DAY_GB, 0, 1000, TURN_DAY_GB) * 1e9,
           api: test ? test + "/v1/turn/keys" : TURN_API, usageUrl: test ? test + "/graphql" : TURN_USAGE };
}

// RELAY_TURN: not set or "on"; anything else (a slip too) is off
function turnWanted(env) {
  const v = typeof env.RELAY_TURN === "string" ? env.RELAY_TURN.trim().toLowerCase() : "";
  return v === "" || v === "on";
}

function turnObject(env) {
  return env.TURN.get(env.TURN.idFromName("turn"));
}

// The owner's switch passed to the Turn object, once an hour from here (and whenever it changes, or /turn is opened): a deploy changes the Worker at once,
// but an object in use keeps its old settings for up to wrangler.toml's max_delay. An unset RELAY_TURN says nothing
let sTurnTold = { at: 0, v: "" };

async function turnSwitch(env, now = false) {
  const v = typeof env.RELAY_TURN === "string" ? env.RELAY_TURN.trim() : "";
  if (!env.TURN || v === "" || (!now && (closedToday() || (v === sTurnTold.v && Date.now() - sTurnTold.at < 3600e3 &&
                                                            Date.now() >= sTurnTold.at)))) {
    return;
  }
  sTurnTold = { at: Date.now(), v };
  owe(null, 20);
  try {
    await turnObject(env).fetch("https://turn/switch", { method: "POST", body: JSON.stringify({ on: turnWanted(env) }) });
  } catch {
    sTurnTold = { at: 0, v: "" }; // (again with the next request)
  }
}

// GET /turn: the Turn object's numbers, kept a moment
let sTurnPage = { at: 0, text: "" };

async function turnPage(env, key) {
  if (!env.TURN) {
    return say("turn off");
  }
  if (sTurnPage.text === "" || Date.now() - sTurnPage.at > (closedToday() ? CLOSED_PAGE_MS : 10e3) || Date.now() < sTurnPage.at) {
    await turnSwitch(env, true);
    owe(key, 20);
    const res = await turnObject(env).fetch("https://turn/turn");
    sTurnPage = { at: Date.now(), text: String(await res.text()) };
  }
  return say(sTurnPage.text);
}

// a room place's name to the Turn object: its ticket's hash
async function turnPlace(ticket, env) {
  const text = (env.HASH_SALT || "papercut") + ":turn:" + ticket;
  return hex(new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text))).slice(0, 12));
}

// a promise's answer, or null after ms (or when it throws)
async function within(ms, start) {
  const stop = new AbortController();
  let timer;
  const late = new Promise((done) => {
    timer = setTimeout(() => {
      done(null);
      stop.abort();
    }, ms);
  });
  try {
    return await Promise.race([Promise.resolve(stop.signal).then(start).catch(() => null), late]);
  } finally {
    clearTimeout(timer);
  }
}

export class Turn extends Stored {
  constructor(ctx, env) {
    super(ctx, env);
    this.asking = new Map();  // place -> its answer on the way
    this.revoking = new Set();
    this.unwritten = 0;       // when storage last couldn't be written
    this.went = 0;            // revokes asked for in this go (a request's or an alarm's: TURN_REVOKES)
  }

  // storage read once: { days, look, stop, trips, off, back, n, places, rest, account, seen, counts, owed, toldAt } and the
  // credentials. (It is let go of from memory between two alarms: whatever is to last is in it. Written once an alarm)
  async load() {
    this.loading = this.loading || (async () => {
      const st = this.ctx.storage;
      this.st = { days: {}, look: 0, stop: null, trips: null, off: 0, back: null, n: null, places: null, rest: null,
                  account: null, seen: {}, counts: {}, owed: 0, toldAt: Date.now(), ...((await st.get("st")) || {}) };
      this.creds = new Map([...(await st.list({ prefix: "c:" }))].map(([k, c]) => [k.slice(2), c]));
    })();
    try {
      await this.loading;
    } catch (e) {
      this.loading = null;
      throw e;
    }
  }

  save() {
    this.st.owed += this.takeSpent() + ROW_UNITS; // (this object's own requests and rows, for the relay's day)
    const written = this.write("st", this.st);
    this.spent -= ROW_UNITS;
    return written;
  }

  // (a wall of the free plan reached, the storage full: what is known goes on in memory, and nothing new is given)
  async write(key, value) {
    try {
      await this.ctx.storage.put(key, value);
      this.unwritten = 0;
    } catch {
      this.unwritten = Date.now();
    }
  }

  tally(key, n = 1) {
    this.st.counts["turn." + key] = (this.st.counts["turn." + key] || 0) + n;
  }

  async fetch(request) {
    await this.load();
    this.went = 0;
    this.st.owed += 20;
    const path = new URL(request.url).pathname;
    if (path === "/turn") {
      return this.page();
    }
    let r;
    try {
      r = await request.json();
    } catch {
      return say("bad: not an ask", 400);
    }
    if (path === "/give") {
      return say(JSON.stringify(await this.give(r)));
    }
    if (path === "/drop") {
      const gone = [...this.creds.values()].filter((c) => c.room === r.room && !c.gone && (r.places === null || r.places.includes(c.place)));
      await this.drop(gone);
      return say("ok");
    }
    if (path === "/switch") {
      await this.switched(r.on === true);
      return say("ok");
    }
    if (path === "/rest") {
      await this.resting(Number(r.until) || nextDay(), r.why === "busy" ? "busy" : "today");
      if (this.creds.size > 0) {
        await this.alarmSoon(0); // (the ending is the alarm's: the Lobby isn't kept waiting)
      }
      return say("ok");
    }
    return say("Not here", 404);
  }

  async switched(on) {
    if (on) {
      if (this.st.off > 0) {
        this.st.off = 0;
        await this.save();
      }
      return;
    }
    const until = Date.now() + TURN_OFF_MS;
    if (until - this.st.off > 10 * 60e3) {
      this.st.off = until;
      await this.save();
    }
    await this.dropAll("off");
  }

  // nothing more until then (the relay's day nearly used, or a wall of the account's)
  async resting(until, why) {
    if (!this.st.rest || this.st.rest.until < until) {
      this.st.rest = { until, why };
      this.tally("rested");
      await this.save();
    }
  }

  // --- the money ---

  // bytes left today: each day adds its allowance, unused ones kept (TURN_KEEP_DAYS), what was used past one owed by the
  // next; and no more in any TURN_WINDOW days than that many allowances
  left(day) {
    const now = Math.floor(Date.now() / 86400e3);
    const used = (d) => this.st.days[new Date(d * 86400e3).toISOString().slice(0, 10)] || 0;
    const known = Object.keys(this.st.days).sort()[0];
    let have = 0;
    for (let d = known ? Math.min(now, Date.parse(known) / 86400e3) : now; d <= now; d++) {
      have = Math.min(have + day, day * TURN_KEEP_DAYS) - used(d);
    }
    let window = day * TURN_WINDOW;
    for (let d = now - TURN_WINDOW + 1; d <= now; d++) {
      window -= used(d);
    }
    return Math.min(have, window);
  }

  // Cloudflare's usage read: one at a time, a failed one not again for 20 seconds
  async look(set) {
    if (this.looking) {
      return this.looking;
    }
    if (Date.now() - (this.failed || 0) < 20e3) {
      return;
    }
    this.looking = this.lookNow(set);
    try {
      await this.looking;
    } finally {
      this.looking = null;
    }
  }

  async lookNow(set) {
    const st = this.st;
    const to = today();
    // (from the day before the last reading: what came in late belongs to it)
    const last = Math.max(st.look || Date.now(), Date.now() - 30 * 86400e3);
    const from = new Date(last - 86400e3).toISOString().slice(0, 10);
    const range = `filter:{date_geq:"${from}",date_leq:"${to}"}`;
    const query = `query{viewer{accounts(filter:{accountTag:"${set.account}"}){` +
      `hours:callsTurnUsageAdaptiveGroups(limit:1000,${range},orderBy:[datetimeHour_ASC]){dimensions{datetimeHour} sum{egressBytes}} ` +
      `top:callsTurnUsageAdaptiveGroups(limit:200,${range},orderBy:[sum_egressBytes_DESC]){dimensions{customIdentifier} sum{egressBytes}}}}}`;
    const got = await this.ask(set, query);
    const days = {};
    let top;
    try {
      const a = this.answered(got);
      top = a.top.map((r) => [String(r.dimensions.customIdentifier), Number(r.sum.egressBytes)]);
      for (const r of a.hours) {
        const day = r.dimensions.datetimeHour.slice(0, 10);
        days[day] = (days[day] || 0) + Number(r.sum.egressBytes);
      }
      if (![...Object.values(days), ...top.map((t) => t[1])].every((n) => Number.isFinite(n) && n >= 0) ||
          !Object.keys(days).every((d) => /^\d{4}-\d\d-\d\d$/.test(d))) {
        throw new Error();
      }
    } catch {
      this.failed = Date.now();
      this.tally("look_failed");
      return;
    }
    this.failed = 0;
    const now = Date.now();
    let added = 0;
    for (const [d, n] of Object.entries(days)) {
      added += Math.max(0, n - (st.days[d] || 0));
      st.days[d] = Math.max(n, st.days[d] || 0);
    }
    st.days[to] = st.days[to] || 0;
    for (const d of Object.keys(st.days).sort().slice(0, -62)) {
      delete st.days[d];
    }
    const since = st.look ? now - st.look : Infinity;
    st.look = now;
    // one credential far past what a game uses: its own end, and its network's for the day
    const heavy = [];
    for (const [id, n] of top) {
      const c = this.creds.get(id);
      if (!c) {
        continue;
      }
      const more = n - (st.seen[id] || 0);
      st.seen[id] = Math.max(n, st.seen[id] || 0);
      if (c.gone && now - c.gone > 3 * 60e3 && more > 10e6) {
        this.tally("still_moving"); // (revoked, and still billed: what only a real key can show)
      }
      if (!c.gone && n > TURN_ONE_BASE + TURN_ONE_HOUR * (now - c.at) / 3600e3) {
        heavy.push(c);
        this.dayCounts().nets[c.net] = TURN_NET_DAY;
      }
    }
    if (heavy.length > 0) {
      this.tally("heavy", heavy.length);
      await this.save();
      await this.drop(heavy, "wait");
    }
    // (stopped already: the same burst's last bytes, read late, are no second one)
    if (!(st.stop && now < st.stop) && since < 10 * 60e3 && added * 3600e3 / Math.max(since, 60e3) > TURN_FAST) {
      const day = today();
      st.trips = { day, n: (st.trips && st.trips.day === day ? st.trips.n : 0) + 1 };
      st.stop = Math.max(now + TURN_STOP_MS, st.trips.n > 1 ? nextDay() : 0);
      this.tally("tripped");
      await this.save();
      await this.dropAll("busy");
    } else if (this.left(set.day) <= -TURN_OVER) {
      await this.dropAll("today");
    }
  }

  // Cloudflare's own count of the account's day against the free plan's walls: { at, day, part, of } (part 1: a wall
  // reached; of: which). It sees what this relay can't: other Workers, refused requests, running time. Its messages by
  // WebSocket ("hibernation") are counted there one by one, and billed 20 to 1
  // One at a time, a failed one not again for 20 seconds
  async lookAccount(set) {
    if (!this.accounting && Date.now() - (this.accountFailed || 0) < 20e3) {
      return;
    }
    this.accounting = this.accounting || this.lookAccountNow(set).finally(() => (this.accounting = null));
    await this.accounting;
  }

  async lookAccountNow(set) {
    const day = today();
    const range = `filter:{date_geq:"${day}",date_leq:"${day}"}`;
    const query = `query{viewer{accounts(filter:{accountTag:"${set.account}"}){` +
      `asked:durableObjectsInvocationsAdaptiveGroups(limit:100,${range}){dimensions{type} sum{requests}} ` +
      `work:durableObjectsPeriodicGroups(limit:1,${range}){sum{rowsRead rowsWritten activeTime}} ` +
      `front:workersInvocationsAdaptive(limit:1,filter:{datetime_geq:"${day}T00:00:00Z",datetime_leq:"${day}T23:59:59Z"}){sum{requests}}}}}`;
    const got = await this.ask(set, query);
    let walls;
    try {
      const a = this.answered(got);
      const work = (a.work[0] || { sum: { rowsRead: 0, rowsWritten: 0, activeTime: 0 } }).sum;
      walls = [
        ["Durable Object requests", a.asked.reduce((n, r) => n + Number(r.sum.requests) / (r.dimensions.type === "hibernation" ? 20 : 1), 0) / FREE_DAY],
        ["rows written", Number(work.rowsWritten) / FREE_DAY],
        ["rows read", Number(work.rowsRead) / FREE_READS],
        ["running time", Number(work.activeTime) / 1e6 / FREE_SECONDS],
        ["Worker requests", a.front.reduce((n, r) => n + Number(r.sum.requests), 0) / FREE_DAY],
      ];
      if (!walls.every(([, n]) => Number.isFinite(n) && n >= 0)) {
        throw new Error();
      }
    } catch {
      this.accountFailed = Date.now();
      this.tally("account_failed");
      return;
    }
    if (day !== today()) {
      return; // (midnight passed meanwhile: that was the day before's)
    }
    const [of, part] = walls.reduce((a, b) => (b[1] > a[1] ? b : a));
    this.st.account = { at: Date.now(), day, part, of };
    if (part >= FULL_AT) {
      await this.resting(nextDay(), "today");
      await this.dropAll("today");
    }
  }

  // is it read, and not too long ago? (Workers Paid: no matter)
  accountKnown(ms) {
    const a = this.st.account;
    return !freePlan(this.env) || (!!a && a.day === today() && Date.now() - a.at < ms);
  }

  // a question to Cloudflare's analytics: its answer, or null
  ask(set, query) {
    return within(TURN_LOOK_WAIT_MS, async (signal) => {
      const res = await fetch(set.usageUrl, { method: "POST", signal, redirect: "manual", body: JSON.stringify({ query }),
                                              headers: { authorization: "Bearer " + set.usage, "content-type": "application/json" } });
      return res.status === 200 ? res.json() : null;
    });
  }

  // the account's part of that answer (throws when there is none)
  answered(got) {
    if (Array.isArray(got.errors) ? got.errors.length > 0 : got.errors) {
      throw new Error();
    }
    return got.data.viewer.accounts[0];
  }

  // --- the credentials ---

  keep(id, c) {
    return this.write("c:" + id, c);
  }

  dayCounts() {
    if (!this.st.n || this.st.n.day !== today()) {
      this.st.n = { day: today(), all: 0, nets: {} };
    }
    return this.st.n;
  }

  // refused before anything is asked of Cloudflare? { no, wait } or null
  refused(set, place, net) {
    const st = this.st;
    const now = Date.now();
    const no = (why, until = 0) => ({ no: why, wait: Math.max(0, Math.ceil((until - now) / 1000)) });
    if (!set || !set.on || now < st.off) {
      return no("off");
    }
    if (st.stop && now < st.stop) {
      return no("busy", st.stop);
    }
    if (st.rest && now < st.rest.until) {
      return no(st.rest.why, st.rest.until);
    }
    if (now - this.unwritten < TURN_UNWRITTEN_MS) {
      return no("busy", this.unwritten + TURN_UNWRITTEN_MS);
    }
    if (st.look > 0 && this.left(set.day) <= 0) {
      return no("today", nextDay());
    }
    const n = this.dayCounts();
    if (n.all >= TURN_ALL_DAY || (n.nets[net] || 0) >= TURN_NET_DAY) {
      return no("today", nextDay());
    }
    if (st.places && st.places.hour === hourNow() && (st.places.by[place] || 0) >= TURN_PLACE_HOUR) {
      return no("wait", (hourNow() + 1) * 3600e3);
    }
    const all = [...this.creds.values()];
    if (all.length >= set.live || all.filter((c) => c.net === net).length >= TURN_NET_LIVE) {
      return no("wait", now + 5 * 60e3);
    }
    if (st.back && now < st.back.until) {
      return no("busy", st.back.until);
    }
    return null;
  }

  give(r) {
    if (!r || typeof r.room !== "string" || r.room.length > 80 || !/^[0-9a-f]{24}$/.test(r.place)) {
      return { no: "off", wait: 0 };
    }
    const net = SHARE_KEY.test(r.net || "") ? r.net : "n0";
    const key = r.room + ":" + r.place;
    if (!this.asking.has(key)) {
      this.asking.set(key, this.giveNow(r.room, r.place, net).finally(() => this.asking.delete(key)));
    }
    return this.asking.get(key);
  }

  async giveNow(room, place, net) {
    const set = turnSetup(this.env);
    const st = this.st;
    if (!set || !set.on || Date.now() < st.off || (st.stop && Date.now() < st.stop) || (st.rest && Date.now() < st.rest.until)) {
      return this.refused(set, place, net);
    }
    // the one it has, while enough of it is left. One from another network was another connection's: replaced
    const mine = [...this.creds].filter(([, c]) => c.room === room && c.place === place && !c.gone && c.s);
    for (const [, c] of mine) {
      if (c.net === net && c.until - Date.now() > Math.min(TURN_RENEW_MS, set.life / 4)) {
        const text = await this.unseal(set, c.s);
        if (text && !c.gone) {
          return { ...text, seconds: Math.floor((c.until - Date.now()) / 1000), again: true };
        }
      }
    }
    if (Date.now() - st.look > TURN_FRESH_MS) {
      await this.look(set);
    }
    if (!this.accountKnown(TURN_ACCOUNT_OLD_MS)) {
      await this.lookAccount(set);
    }
    const no = this.refused(set, place, net);
    if (no) {
      return no;
    }
    if (Date.now() - st.look > TURN_FRESH_MS || !this.accountKnown(TURN_ACCOUNT_OLD_MS)) {
      return { no: "busy", wait: 60 }; // (nothing is given while its use can't be read)
    }
    // counted before Cloudflare is asked: others ask meanwhile
    const id = hex(crypto.getRandomValues(new Uint8Array(8)));
    const c = { room, place, net, at: Date.now(), until: Date.now() + set.life };
    this.creds.set(id, c);
    const n = this.dayCounts();
    n.all++;
    n.nets[net] = (n.nets[net] || 0) + 1;
    if (!st.places || st.places.hour !== hourNow()) {
      st.places = { hour: hourNow(), by: {} };
    }
    st.places.by[place] = (st.places.by[place] || 0) + 1;
    await this.keep(id, c);
    await this.save();
    if (!(await this.alarmSoon(TURN_LOOK_MS)) || this.unwritten > 0) {
      this.creds.delete(id); // (nobody would watch it)
      return { no: "busy", wait: TURN_UNWRITTEN_MS / 1000 };
    }
    const got = await this.mint(set, id);
    if (!got) {
      this.tally("cloudflare_failed");
      this.creds.delete(id);
      await this.forget([id]);
      const wait = st.back ? Math.min(600e3, st.back.wait * 2) : 30e3;
      st.back = { until: Date.now() + wait, wait };
      await this.save();
      return { no: "busy", wait: Math.ceil(wait / 1000) };
    }
    if (st.back) {
      st.back = null;
      await this.save();
    }
    c.s = await this.seal(set, got);
    await this.keep(id, c);
    if (this.unwritten > 0) {
      c.gone = Date.now();
    }
    if (c.gone) { // (the player left, or all was stopped, meanwhile)
      await this.revoke([[id, c]]);
      return { no: "busy", wait: 60 };
    }
    await this.drop(mine.map(([, old]) => old).filter((old) => old.net !== net));
    return { ...got, seconds: Math.floor((c.until - Date.now()) / 1000), again: false };
  }

  // a new credential from Cloudflare: { server, user, pass }, or null
  async mint(set, id) {
    const got = await within(TURN_MINT_WAIT_MS, async (signal) => {
      const res = await fetch(`${set.api}/${set.id}/credentials/generate-ice-servers`, {
        method: "POST", signal, redirect: "manual", body: JSON.stringify({ ttl: set.life / 1000, customIdentifier: id }),
        headers: { authorization: "Bearer " + set.token, "content-type": "application/json" },
      });
      return res.status === 201 || res.status === 200 ? res.json() : null;
    });
    try {
      const s = [got.iceServers].flat().find((x) => x.username);
      const urls = [s.urls].flat().map((u) => String(u).match(/^turn:([0-9A-Za-z.-]{1,100})(?::(\d{1,5}))?\?transport=udp$/)).filter(Boolean);
      const url = urls.find((u) => !u[2] || u[2] === "3478") || urls[0];
      const server = !url ? TURN_SERVER : url[1] + (url[2] && url[2] !== "3478" ? ":" + url[2] : "");
      if (!/^[\x21-\x7e]{1,126}$/.test(s.username) || !/^[\x21-\x7e]{1,128}$/.test(s.credential)) {
        return null;
      }
      return { server, user: s.username, pass: s.credential };
    } catch {
      return null;
    }
  }

  async sealKey(set) {
    const raw = await crypto.subtle.digest("SHA-256", new TextEncoder().encode("papercut turn seal:" + set.token));
    return crypto.subtle.importKey("raw", raw, "AES-GCM", false, ["encrypt", "decrypt"]);
  }

  async seal(set, got) {
    const iv = crypto.getRandomValues(new Uint8Array(12));
    const text = new TextEncoder().encode(JSON.stringify(got));
    return hex(iv) + hex(new Uint8Array(await crypto.subtle.encrypt({ name: "AES-GCM", iv }, await this.sealKey(set), text)));
  }

  // (null: sealed under a key since replaced)
  async unseal(set, s) {
    try {
      const b = new Uint8Array(s.match(/../g).map((x) => Number.parseInt(x, 16)));
      const text = await crypto.subtle.decrypt({ name: "AES-GCM", iv: b.slice(0, 12) }, await this.sealKey(set), b.slice(12));
      return JSON.parse(new TextDecoder().decode(text));
    } catch {
      return null;
    }
  }

  dropAll(why) {
    return this.drop([...this.creds.values()].filter((c) => !c.gone), why);
  }

  // these credentials ended: their players told (why: "turn stop <WHY>"), then Cloudflare
  async drop(creds, why = null) {
    if (creds.length === 0) {
      return;
    }
    const some = [...this.creds].filter(([, c]) => creds.includes(c));
    for (const [id, c] of some) {
      c.gone = Date.now();
      await this.keep(id, c);
    }
    await this.alarmSoon(1000); // (whatever is left to revoke, should this be cut short)
    if (why !== null) {
      const rooms = new Map();
      for (const [, c] of some) {
        rooms.set(c.room, [...(rooms.get(c.room) || []), c.place]);
      }
      this.tally("stopped", some.length);
      this.st.owed += 20 * rooms.size;
      await Promise.all([...rooms].map(([room, places]) => within(5000, async () =>
        this.env.ROOMS.get(this.env.ROOMS.idFromString(room)).fetch("https://room/turnstop",
          { method: "POST", body: JSON.stringify({ places, why }) }))));
    }
    await this.revoke(some);
  }

  // Cloudflare told, five at a time; what fails is tried again by the alarm until it runs out by itself. How many were
  // left for the next go
  async revoke(some) {
    const set = turnSetup(this.env);
    const all = some.filter(([id, c]) => c.gone && c.s && c.until > Date.now() && !this.revoking.has(id));
    if (!set) {
      return 0;
    }
    const due = all.slice(0, Math.max(0, TURN_REVOKES - this.went));
    this.went += due.length;
    due.forEach(([id]) => this.revoking.add(id));
    const one = async ([id, c]) => {
      const got = await this.unseal(set, c.s);
      const ok = got && await within(TURN_MINT_WAIT_MS, async (signal) =>
        (await fetch(`${set.api}/${set.id}/credentials/${encodeURIComponent(got.user)}/revoke`,
          { method: "POST", signal, redirect: "manual", headers: { authorization: "Bearer " + set.token } })).ok);
      this.revoking.delete(id);
      this.tally(ok ? "revoked" : "revoke_failed");
      if (ok) {
        delete c.s;
        await this.keep(id, c);
      }
    };
    for (let i = 0; i < due.length; i += 5) {
      await Promise.all(due.slice(i, i + 5).map(one));
    }
    return all.length - due.length;
  }

  // --- each minute while any is live ---

  // an alarm in ms at the latest: false when it can't be set
  async alarmSoon(ms) {
    try {
      const at = await this.ctx.storage.getAlarm();
      if (at === null || at === undefined || at > Date.now() + ms) {
        await this.ctx.storage.setAlarm(Date.now() + ms);
      }
      return true;
    } catch {
      this.unwritten = Date.now();
      return false;
    }
  }

  async forget(ids) {
    for (const id of ids) {
      delete this.st.seen[id];
    }
    try {
      await this.ctx.storage.delete(ids.map((id) => "c:" + id));
    } catch {
      this.unwritten = Date.now();
    }
  }

  async alarm() {
    // (the next one first: an alarm that throws is tried a few times only, and this one must not stop)
    const again = await this.alarmSoon(TURN_LOOK_MS);
    await this.load();
    this.went = 0;
    const set = turnSetup(this.env);
    const now = Date.now();
    const done = [...this.creds].filter(([, c]) =>
      now >= (c.gone && !c.s ? Math.min(c.gone, c.until) : c.until) + TURN_LINGER_MS).map(([id]) => id);
    if (done.length > 0) {
      done.forEach((id) => this.creds.delete(id));
      await this.forget(done.slice(0, 128));
    }
    if (!again) {
      await this.dropAll("busy"); // (nothing would ring again: all ended now, while Cloudflare can still be asked)
    }
    if (!set || !set.on || now < this.st.off) {
      await this.dropAll("off");
    }
    if (this.st.rest && now < this.st.rest.until) {
      await this.dropAll(this.st.rest.why);
    }
    if (set && now - this.st.look >= 30e3) {
      await this.look(set);
    }
    if (set && !this.accountKnown(TURN_ACCOUNT_MS) && [...this.creds.values()].some((c) => !c.gone)) {
      await this.lookAccount(set);
    }
    if (Date.now() - this.st.look > TURN_DARK_MS) {
      await this.dropAll("busy");
    }
    if ((await this.revoke([...this.creds])) > 0) {
      await this.alarmSoon(1000);
    }
    const over = this.creds.size === 0;
    if (over || Date.now() - this.st.toldAt > 10 * 60e3) {
      await this.tell();
    }
    await this.save();
    if (over && this.creds.size === 0) {
      try {
        await this.ctx.storage.deleteAlarm();
      } catch {
        // (it rings once more, then)
      }
    } else if (!again && [...this.creds.values()].some((c) => c.s && c.until > Date.now())) {
      throw new Error("not all revoked, and no alarm to be had"); // (Cloudflare rings a failed alarm again, six times)
    }
  }

  // what happened and what it cost, for /health and the relay's day
  async tell() {
    const st = this.st;
    const [h, units] = [st.counts, Math.min(st.owed, 1e6)];
    st.counts = {};
    st.owed -= units;
    st.toldAt = Date.now();
    try {
      const { day, part, of } = st.account || {};
      await askLobby(this.env, "/count", { h, units, ...(day === today() ? { account: { part, of } } : {}) });
    } catch {
      st.counts = addCounts(st.counts, h);
      st.owed += units;
    }
  }

  async page() {
    const set = turnSetup(this.env);
    const st = this.st;
    if (!set || !set.on || Date.now() < st.off) {
      return say(set ? "turn off (RELAY_TURN)" : "turn off (not set up)");
    }
    if (Date.now() - st.look > TURN_LOOK_MS) {
      await this.look(set);
    }
    if (!this.accountKnown(TURN_ACCOUNT_MS)) {
      await this.lookAccount(set);
    }
    const a = this.accountKnown(TURN_ACCOUNT_OLD_MS) ? st.account : null;
    const gb = (n) => (n / 1e9).toFixed(2) + " GB";
    const live = [...this.creds.values()].filter((c) => !c.gone && c.until > Date.now()).length;
    const read = Date.now() - st.look <= TURN_FRESH_MS;
    let sum = 0;
    for (const d of Object.keys(st.days).sort().slice(-TURN_WINDOW)) {
      sum += st.days[d];
    }
    const state = st.stop && Date.now() < st.stop ? "stopped for " + Math.ceil((st.stop - Date.now()) / 60e3) + " minutes: far too much at once"
                : st.rest && Date.now() < st.rest.until ? "resting: the relay's day is nearly used up"
                : !read ? "waiting: Cloudflare's usage can't be read (TURN_USAGE_TOKEN, TURN_ACCOUNT_ID)"
                : freePlan(this.env) && !a ? "waiting: Cloudflare's count of the account's free day can't be read"
                : this.left(set.day) <= 0 ? "resting: the allowance is used up" : "on";
    return say("turn " + state + "\ntoday " + gb(st.days[today()] || 0) + ", left " + gb(Math.max(0, this.left(set.day))) +
               ", in 31 days " + gb(sum) + "\ncredentials: " + live + " live, " + this.creds.size + " of " + set.live +
               " counted (10 minutes after each), " + this.dayCounts().all + " today" +
               (freePlan(this.env) && a ? "\nthe account's free day, by Cloudflare's count: " + Math.ceil(a.part * 100) + "% (" + a.of + ")" : ""));
  }
}
