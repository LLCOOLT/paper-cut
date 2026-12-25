# Online play without a router to set up: rooms and the relay

Players share a **room code**. Behind it, the games meet in a room on Paper
Cut's relay (`port/relay`, `port/src/common/online_ws_pc.c`): a WebSocket over
TLS (Mbed TLS) from each game to the room, carrying the connection's byte
stream. Up to four play in a room: the host, the guest and players 3 and 4;
others can watch by the code. **By address** still works too: the host's port
forwarded, or a VPN such as Tailscale.

What the games send each other, and how each keeps its own game, is
[STATE_SYNC.md](STATE_SYNC.md)'s: online play is "sync what matters". This
page is the room code, the sealing and the relay.

## Privacy

What Paper Cut's relay receives, keeps and shows, as its code
(`port/relay/src/index.js`) does it. Settings, Multiplayer, **About online**
has the short version in the game. Nothing here is more than the code does.

**Who runs it.** The relay is a Cloudflare Worker
(above: "Paper Cut's relay"). Cloudflare carries every connection and sees
each player's internet address, under its own privacy policy. The relay's
code writes no logs, has no ads or analytics, and sends what it gets to no
one but the players it is for: nothing is sold or shared.

**Your internet address.** Every request comes with it (Cloudflare's
`CF-Connecting-IP`). The relay tells a room's player their own (`you
<address>`) and never another player's. Where it keeps anything about who
sent something (the limits, one vote each, one board entry each), it keeps a
hash: SHA-256 of the address (of an IPv6 address, its network: the first 64
bits, or 56 for the day's shares and the minute's limits) with the relay's salt (`HASH_SALT`, a Wrangler
secret) and a scope, cut to 8 bytes, never the address. A relay deployed
without `HASH_SALT` uses a fixed word as the salt, and anyone holding its
stored hashes could then find an address by trying them all.

**What it keeps, and for how long:**

| Feature | What the relay keeps | Who else sees it | How long |
|---|---|---|---|
| Rooms (`Room`) | While you are connected: your role, a ticket for reconnecting (random, not from anything about you), your address hash (the day's shares; the host's "block"). In storage: the tickets, their times; who hosted, who is named to host on and who was dropped, by ticket; while the host is away, its listing and blocks (address hashes) | no one | the hash, until you leave; the tickets, about 11 minutes after the room empties (12 hours when the relay restarted under it); a block, 5 minutes |
| The faster route (`Turn`) | for each credential, for about an hour: a random name for Cloudflare's usage count, the room's object id, your ticket and your address hashed, times, bytes, its user name and password sealed (AES-GCM, a key made from a secret that is not in storage). The account's bytes a day; how many credentials each address hash had today | no one | a credential's, 10 minutes after its end; the days' bytes, 62 days; the counts, until the next day's first |
| Fair shares (`Lobby`) | per address hash: how much of the relay's day it used, how many wrong room codes it tried this hour, how many runs it uploaded today; in memory only, what it used in each room in the last ten minutes | no one | until shortly after the next midnight UTC |
| The minute's limits (the Worker) | per address hash: how many rooms and other requests in the last minute; Cloudflare's rate limiter counts them by that hash, or, without it, the Worker's memory | no one | never in storage; in the Worker's memory until it is let go of or 5,000 newer ones push it out |
| The room list (`Lobby`), only with "List my room" on | the whole code, the host's name, the disc's ID, Paper Cut's version, players and places, the host's address hash (not shown) | anyone opening the list (same disc and version) | gone when the room empties; a listing the host stops refreshing leaves the list after 20 minutes and storage 6 hours after the room's last report (cleared when the list is next read, or that night) |
| Players online (`Lobby`) | each room's player count, no code or address | everyone, as a number | as above |
| Health (`/health`) | counts per day (rooms opened, joins, refusals, how connections ended): no code, name, address or ticket | anyone | 14 days |
| How full each day was (`Lobby`) | per day: the relay's requests and rows, requests at the front door, and how much of the free plan Cloudflare says is used: totals, nothing about anyone | anyone, in `/budget` and `/health` | 14 days |
| Paper notes (`Notes`) | the map, place, phrase and word (numbers, never free text), score, time, the author's device code hashed, the address hash, the hashes of who rated it | everyone (no name, no author) | no time limit: until you take it back, it is rated down to -3, or it is pushed out by the area's 30 per map |
| Paper echoes (`Echoes`) | the map, the Play as pick, the walk's samples, the time, the address hash | everyone (no name) | 14 days |
| Leaderboards (`Board`) | the time or score, your name, the date, the replay (your inputs), the address hash, the hashes of games that checked it | everyone | until your own faster run replaces it, the board's 10 best leave it out, or nobody adds a run to that board for 180 days; a roguelike seed's board, 40 days after its first run |
| Daily boards (`Daily`) | the time, your name, the disc's ID, the names each address hash sent (hashed with the day) | everyone | the whole day's board, 40 days after its first time; the address hashes, once it takes no more times (3 days) |
| Raid boards (`Raid`) | turns, frames, players, the party's names, the disc's ID, names per address hash (hashed with the week) | everyone | the whole week's board, 120 days after its first clear; the address hashes, once it takes no more clears (a week after its own) |
| Bingo rooms (`Bingo`) | the seed, the players' names, the claimed squares | anyone with the room's code | 24 hours after the room was made |
| Hub lobbies (`Hub`) | nothing in storage. While you are there, in memory: your name and last pose | the other walkers in that hub | until you leave |
| Letters (`Mail`) | the box is named by a hash of its letters address; each letter is a phrase and word (numbers), the sender's letters address and the time; the box's key hashed; address hashes for the day's limit | the box's owner | until your game collects them (that empties the box) or 7 days after sending; the key's hash stays with the box |
| The weekend goal (`Goal`) | the week's total and how many helped; the hash of a random token of each device that added; a day's count per address hash | everyone sees the total and the number of helpers | 30 days after the week's first add |
| Daily limits (every store) | a day's count per address hash | no one | the next midnight UTC (letters: with the box's next clearing, a week at most) |

**Never stored:** your internet address, a room's messages (sealed end to
end, passed on and forgotten: below; a listed room's sealing doesn't hold against the relay itself), your saves, your memory card, a room's
secret half (except a listed room's, which is its listing), your device's
paper-notes code (only its hash), your letters key (only its hash), and any
free text (notes, echoes and letters are numbers the games turn into words).
Friends stay on your device: `friends_private/` (friends and their keys, left out
of backups) and `friends.txt` (who you played with before).

**Your name.** The name on the Online page goes with a listed room, a board
time, a daily or raid entry, a bingo room and a hub walk, and others see it
there. Streamer mode hides other players' names on your screen; it doesn't
change what your game sends.

**Removing your data.** In the game: take a paper note back (from the note:
the same device's code, from any address), and collecting letters deletes
them. A leaderboard, daily or raid entry, an echo or a bingo name goes only
as the table says; to have one removed sooner, ask in the #support channel
of the Paper Cut Discord (https://discord.gg/qkSQuRPzcQ).

**What the other players see of your address.** In a room, nothing, unless you and
the other player both allow Direct connection (below). The relay and the faster
route show them neither your internet address nor the ones your computer has on
its own networks.

**Direct connection** (Multiplayer > Online, off until you choose it; nobody is asked)
sends a room's messages straight between two games (sealed, UDP) and not through
the relay, which still introduces them and carries everything again if the direct
way drops. Each player chooses for themselves: *Friends' rooms* holds for a room
joined by its code that was never listed nor shown on a network, *All rooms* for any.
Your game names its addresses only to a player whose game has said yes for this
room, and answers only when you allow it too. When either yes goes (a choice changed, the
room turned public or passed to another host, a player removed, the connection lost), your
game names nothing more from the moment it knows, the direct way ends, and both are asked again. If only one of the two does,
neither sees the other's. When both do, the other
player's game is told your internet address and the addresses your computer has
on its own networks (home, VPN), as soon as a direct way is tried, whether or not
it then connects. It is always between the host and one player: guests never
learn each other's. To find its own public address the game asks Cloudflare's
public STUN server (`stun.cloudflare.com`).

**By address** (Other ways: Host by address, Join by address) is no room: it skips the
relay and Cloudflare altogether and is **not sealed**. The host gives out their
address, and the host's computer sees the address of each player who connects,
whatever Direct connection says. Anyone on the way between them can read the game.
**Show my room on this network** tells the devices on the host's own network the
room's code (or, by address, its port) and the host's name; it goes no further than that network.

**The faster route** (0.7.1, when the relay has it on): two games in a room may send
the same sealed messages by UDP through Cloudflare's TURN service instead of the
relay. Cloudflare sees each player's internet address there too, as it does for the
relay, and can't read what is sent. The other player's game sees an address of
Cloudflare's, not yours (it may hint at the part of the world you're in).

## End to end: what the relay can't see or change

A code is `ROOM-SECRET` (`K7P2-QX9M`). For a room that isn't listed, the relay is
only ever told the room's half; the secret half never leaves the games
(`port/src/common/online_seal_pc.c`). **A listed room is different:** its host gives the
relay the whole code, to show it to anyone who opens the list (Privacy, above). Its play
is sealed the same way, but with the secret in hand a relay could take each side's place in the
key exchange below, and read or change it. So a listed room's sealing keeps out everyone but the
relay itself. Paper Cut's relay does no such thing: its code passes the messages on
unread. To rule it out, play in a room that isn't listed.

- In the room, the host and each player agree on a key from the secret with
  **EC J-PAKE** (Mbed TLS; P-256, SHA-256): one with the guest, one each with
  players 3 and 4. Watching it gives a relay nothing to guess the secret with
  offline, and no key even when it has the secret; a relay that meddles gets one guess
  per try (none needed for a listed room, whose secret it has).
- **HKDF** makes the keys from it, one each way. Everything after the two key
  messages is sealed with **ChaCha20-Poly1305**; the nonces are the stream's
  count (it comes in order), so a message replayed or changed doesn't open,
  and the connection is dropped.

So whoever runs a relay sees that players met in a room that isn't listed, when, how much they
sent, and their public addresses (Cloudflare's connection to each); not their
names, their saves or the game. Of a listed room it also has the code and the host's
name. A session by address (no room) is not sealed:
it goes straight to the player you gave your address to.

## The relay

A Cloudflare Worker and a Durable Object per room (`port/relay/src/index.js`):
it passes each player's binary messages to the other and says, in text,
`you <address>`, `peer` and `gone`. It refuses a second host, a second guest,
a third seat (players 3 and 4) and a guest without a host.

### What a day holds, and what it costs

(0.7.1; the rest of this section has the background.) The relay stops itself at a day's limit: 90,000 on the free
plan (100,000 less a part kept back, below), or `RELAY_DAY_REQUESTS` (600,000 suggested on Workers Paid). It counts
Durable Object requests and storage rows written together. Hours of play a day, for all rooms together; the last 15% is
kept for rooms already playing:

| | Free (90,000) | Paid (600,000) |
|---|---|---|
| a 2-player room, 0.7.1 (about 520 messages a player-minute) | 28 hours: 24, then 4 kept | 186: 159, then 27 kept |
| a 2-player room, 0.7.0 (about 770) | 19: 16, then 3 | 125: 107, then 18 |
| a 4-player room (about 50 a second by the timers, not measured) | 9½: 8, then 1½ | 64: 55, then 9 |

Rooms on the faster route or a direct connection use much less (not measured).

Workers Paid is $5 a month with 1 million Durable Object requests, 400,000 GB-s and 10 million Worker requests in
it; past them $0.15 a million, $12.50 a million GB-s and $0.30 a million
([Durable Objects](https://developers.cloudflare.com/durable-objects/platform/pricing/),
[Workers](https://developers.cloudflare.com/workers/platform/pricing/), read 2026-12-23). At Cloudflare's own
example of 10 ms a message, 600,000 requests every day of a month is about $8.50 in all. Without the limit, 100
player-hours a day would be about $5.50 a month, 1,000 about $22 and 10,000 about $220; at 600,000 the relay
closes at about 380. The relay's limit doesn't see requests refused at the front door, which are billed on
Workers Paid too: Cloudflare's own
[spending limits](https://developers.cloudflare.com/durable-objects/platform/spend-management/) cover those. They
act late, can be passed a little, and don't stop messages on connections already open, so they are the second
stop, not the first.

### What the free plan holds

Nothing is charged for Workers and Durable Objects on the free plan. TURN is billed on its own, on either plan ("The
faster route", below). What the plan gives the whole account a day, until 00:00 UTC
([Durable Objects](https://developers.cloudflare.com/durable-objects/platform/pricing/),
[Workers](https://developers.cloudflare.com/workers/platform/limits/), read 2026-12-23):

| | A day | What uses it up |
|---|---|---|
| Durable Object requests | 100,000 | play: 20 messages, a connection, an alarm or an HTTPS request to one is 1. **The first to go in ordinary play** |
| rows written | 100,000 | each stored value, deletion and alarm set. Play: 3 for each 100 requests. **The first to go if hardly anything but the faster route is used**: its watch is 2 a minute, and 1 request |
| rows read | 5 million | about 4 for each 100 requests |
| running time | 13,000 GB-s | 104,000 seconds. At Cloudflare's own 10 ms a message, a full day of play is a sixth of it |
| Worker requests | 100,000 | each connection and HTTPS request, refused ones too; not messages |
| storage | 5 GB in all | the boards' replays: 20 MB a day at most, 180 days |

Past any one of the first four, Cloudflare "may" fail whatever a Durable Object does, so the relay takes each as a wall
that stops everything, its alarms too. It stays away from them like this:

- **The part kept back: 10,000.** The relay closes at 90,000 until midnight UTC. As requests and rows are counted
  together, each really stands lower than that. What the 10,000 is for:

  | | Requests | Rows |
  |---|---|---|
  | the watch on TURN, every minute from 00:00 to 24:00 (less from any later hour) | 1,440 | 2,880 |
  | ending 100 credentials, telling their rooms | 110 | 500 |
  | messages not counted yet when it closes: up to 50 requests a connection, for 100 connections | 5,000 | |
  | games told the day is over, new Worker isolates that don't know it yet (one request each) | 1,000 | |
  | in all | about 7,600 | about 3,400 |

  In the tests a day used up by twelve rooms ends under 95,000 at midnight.
- **TURN rests before that.** At 85% of the limit (76,500), or when the day would be over in 20 minutes at the last
  minutes' pace, the `Lobby` tells the `Turn` object: no new credentials, and all live ones revoked within seconds. 23,500
  are left then. Rooms go on by the WebSocket.
- **What the relay can't see** (other Workers on the account, running time, requests refused before the code):
  every 5 minutes while a credential is live the `Turn` object reads Cloudflare's own count of the account's day, all of
  the table but storage. Any of them 85% used: TURN rests until midnight. Not readable for 15 minutes: no new credentials.
- **The front door's requests,** refused ones too, are counted and told the `Lobby` at each 500. 85,000: TURN rests. At
  100,000 Cloudflare shuts the door (error 1027): nobody can connect until midnight, `/turn` doesn't open either, and rooms
  already playing go on.
- **Once the day is over** a Worker isolate refuses by itself, without asking a Durable Object.
- **A request's body** is read by the Worker before a Durable Object is asked: one that waited for a body sent a byte at a
  time would be running, and a few of those could use up the day's running time.
- **Storage that can't be written:** the `Turn` object ends every credential at the next minute, while it can.

### One address against the free day

What the relay does about somebody who tries to use the day up for everyone (0.7.1):

- **Alone in a room** a connection may send 10 messages a second, 9,000 over at most: a script that opens rooms and
  floods them is closed (1008) in about a minute.
- **At game speed, in many rooms,** a network is watched once it used a tenth of the day (9,000 requests). From there it
  may use 3,750 in ten minutes (125 messages a second: seven rooms of two, or two of four). Over that, its newest
  rooms are closed (1013) until the rest fit.
- **At 60% of the day** (54,000: about 17 hours of a two-player room, 6 of a four-player one) all of its rooms are closed
  until midnight UTC, and the Worker refuses its next tries itself.
- **At 85%** nobody opens a new room; what is left is for the rooms already playing, and for coming back to them.
- Rooms' connections hibernate, so a waiting or playing room costs only its messages, and 20 of those count as one.

In the tests one address at its worst used 35,000 in the first hour and 54,000 in all, and a room elsewhere played on for
nine hours. Before, the day was over in about six minutes.

**What stays possible:**

- **Several addresses.** Each has its own share, so about ten of them (rented servers, a larger IPv6 range) can still use
  up the day in minutes. Then every room closes until midnight UTC.
- **The front door.** The free plan counts 100,000 Worker requests a day, the ones the Worker refuses too: by the time the
  code can say no, the request is counted. The rate limiting binding (`ROOM_LIMIT`, `HTTP_LIMIT`) is asked by the code, so
  it saves the rooms' day, not this one. One script can use it up in minutes, from one address. Then Cloudflare answers
  1027 to everybody: no one can host, join or come back after a drop. Rooms playing should go on, as their messages
  aren't Worker requests (by Cloudflare's pages; not tested).

**Can Cloudflare stop them in front of the Worker?** Only on a domain of one's own. A
[rate limiting rule](https://developers.cloudflare.com/waf/rate-limiting-rules/) belongs to a domain (a zone) on the account. The free
plan has one: it counts an address's requests in 10 seconds and blocks it for 10 seconds. `workers.dev` is Cloudflare's
domain, and its [page](https://developers.cloudflare.com/workers/configuration/routing/workers-dev/) offers no such rule for it; Cloudflare's
forum says plainly that a domain is needed. "Only requests that hit a Worker" are counted
([pricing](https://developers.cloudflare.com/workers/platform/pricing/)), so what a rule blocks shouldn't be (not tested). But every game
up to now has the `workers.dev` address built in. While that address is open, it is a way around the rule; closing it
shuts out 0.7.0. So a domain helps only once a release uses it and the older ones are let go. (All read 2026-12-23.)

**On the day it happens:**

1. See which it is. `/budget` opens and its first number is at 90,000: the relay's own day. Error 1027: the front door's.
   `/health` shows `day cut` and `flood` under guards when addresses were closed for it.
2. Waiting is safe: everything starts again at midnight UTC (7 PM EST; 8 PM in summer). Nothing is lost and nothing costs
   money. Connecting by address works meanwhile.
3. To open sooner: Workers Paid ($5 a month), then `RELAY_DAY_REQUESTS` and a deploy. That lifts both limits (how
   soon Cloudflare lifts its own is not documented). Set the spending limits first: a flood of refused requests is billed there
   ($0.30 a million after 10 million; 1,000 a second is about $26 a day).
4. There is no switch for shutting out one address on `workers.dev` that we know works. The relay keeps only hashes, so
   it can't name the address either.

### When the brake is blind, and when to upgrade

**What can still blind the brake.** Someone (or another Worker on the account) who uses up the last 23,500 requests
faster than the relay can count and revoke, in seconds: it takes thousands of connections at once. Another Worker does it
if it uses more than 15% of the day between two readings. Then no alarm runs until midnight UTC, and a stolen credential is
ended only by its hour: "The bill at worst" has the sum. New ones can't be had meanwhile, and the next day the relay reads
what was used, and owes it.

**When to upgrade.** `GET /budget` (and `/health`) says how near its limit the busiest of the last 14 days came, then each
day, newest first. It is the highest of the relay's own count, the front door's, and Cloudflare's when it was read:

```
budget 1204 90000 2026-12-23
hubs 0 27000
busiest 41% on 2026-12-20 (36900 of 90000)
last 14 days, newest first: 2% 12% 9% 41% 30% 5% 4% 6% 3% 0% 0% 0% 0% 0%
```

Over 70% on a few days is the time. From 75% players are told the relay is busy; at 85% new rooms are turned away.

A room's games go through the relay, unless they use the faster route or both
players chose Direct connection. Without those the relay carries about **1.7 million messages in a day**, for every room
together. What a room sends (relay messages in a second, from every game in
it; from 0.5.1 on, as the games' own timers make it: each game's log counts
its own, "net: relay messages: ... a minute of play"):

| A room | 0.5.0 | 0.5.1 |
|---|---|---|
| two players together (co-op), walking | 40 | 40 (what a player does still goes every 3 frames) |
| two players together, standing, text, menus | 40 | about 14 (the host's world 4, the guest's character 10) |
| two players together, in a battle | 40 | about 12 (the battle's steps and the heartbeats) |
| two players each in their own game, same room, moving | 40 | about 20 (every 6 frames each) |
| two players each in their own game, in different rooms | 40 | about 5 |
| four players together, walking | 120 | about 80 (the host's one message for all three) |
| four players together, standing, menus | 120 | about 34 |
| a watcher, on top | 40 | 1 to 5 |
| any of these with Direct connection on in both games, when their networks allow it (UDP) | | none after the lobby (about 10 in all) |

**Light places (0.6.1).** When every game in a room is 0.6.1 or newer, each one
says so in its place messages, and a still player's place is sent again less
and less often: after half a second, then 1 s, 2 s, and then every 3 s (at once
for a paused game or a watcher). The keep-alive backs off the same way, and the
room's digests wait for a message that is going anyway. A co-op guest's
character and controller, when they don't change, are sent again at most once
a second. With a 0.6.0 game in the room, everyone keeps the 0.6.0 timings (a
co-op still place: up to 0.75 s), so mixed rooms still play together. Worked
out from the games' timers, per room, two players:

| A room | 0.6.0 | 0.6.1, light |
|---|---|---|
| each in their own game, standing or in menus, same room | about 5 | about 1.5 |
| each in their own game, paused | about 5 | about 1.5 |
| each in their own game, walking | about 20 | about 20 (moving places still go every 6 frames) |
| each in their own game, in a battle | about 5 plus the battle's steps | about 1.5 plus the battle's steps |
| together (co-op), standing, text, menus | about 14 | about 3 |
| a watcher, on top | 1 to 5 | under 1 standing, about 3 while the host moves (the host's to it every 20 frames, not 15) |

**Places between places (the next release).** When every game in a room is
this release or newer (each says so in its place messages), a moving player's
place isn't sent while the others' games can carry it on: each draws a ghost
past its newest place along the line from a place before it, at the same
pace (which one: `portNetCarryFrom`, `port/net_smooth.h`, the one rule of the
game that sends and the games that draw; `tests/port/net_carry_check.py` plays
both ends together), so a player walking straight is sent at most every half second instead
of every 3 frames (every frame for a co-op host), and at once when they turn,
stop, jump or change pose (the last place that still fitted first, so the line
ends where they turned). The ghost is drawn as late as before: what it is drawn
from just comes less often. A co-op guest's own character is sent the same
way. Two smaller cuts ride along: a scene's camera goes only when it moves (a
still camera went every 3 frames, each one reliable and acknowledged), and
playing together, an acknowledgement with nothing lost waits for a message
going anyway (up to 1.5 s, which the other side's resend allows for). What a
player does still goes at the next 3 frames: a guest's controller, every
reliable message, a state change, the room's enemies (every 6 frames while
they move). Measured on the story rows (two players together, the games' own
counts, 60 frames a second): about 770 relay messages a player-minute before,
about 520 after. What is left is mostly the host's enemies moving and the
guest's controller.

Over an evening of play together (about 40% walking, 35% standing, text and
menus, 25% battles): two players about 24 messages a second, 4,300 requests
an hour, so about 23 hours of two-player rooms in 100,000 requests (0.5.0: 14), or 46
player-hours; four players about 50 a second, about 11 hours of
four-player rooms (0.5.0: 4.6), or 44 player-hours (what the relay's own limit leaves: the table above). Players each in their
own game (the party modes) cost less: about 44 hours of two-player rooms a
day (0.5.0: 14). These are what the games' timers make, not yet measured on
the real relay: the dashboard's Durable Object requests a day are the truth.

The relay keeps its own count of its day (below, "To deploy (0.5.1)"):
`GET /budget` answers `budget <requests and rows so far> <the day's limit> <date>`, the hubs' line, and how near the last days came (above).
Past 75% a room's host is told so (the game can say "The online service
is busy today"), a new one's or one playing; past 85% new rooms are turned away (as
Cloudflare does when the day is used up) so the rooms playing finish, and
friends may still join those. (Before 0.7.1: 80% and 95%, and 0.5.0 and older
games never turned away.) At the limit itself every room is closed (1013, then
429 "today" to the reconnect: "full for today" in every release); its players
are sent `ends <MINUTES>` twice before, at about 15 minutes and at 5, by the
pace of the last ten. Games up to 0.7.0 leave that word out. The
host's game says it once as a notice ("The free relay is busy today: new
rooms may be turned away. Yours plays on.") and on the Multiplayer page,
with the time the day starts again in the player's own time; connecting by
address still works.

Paper notes, leaderboards, bingo rooms and the daily and raid boards run on
the same Worker and account (below), so their requests come out of the same
day.

When the relay is full, the game says so ("full for today ... connecting by
address still works") and stops trying until the player's Try again. A host
doesn't move to another relay by itself.

### More relays

`TTYD_ONLINE_RELAY` (CMake; `$TTYD_ONLINE_RELAY` for tests) holds up to 8
relay addresses separated by spaces, chosen by whoever builds the release;
players can't add any. Each is a free Cloudflare account with its own
allowance, someone you trust to keep it running: with the sessions sealed
end to end, a relay can't read or change them, only stop carrying them (a listed room's aside: End to end, above). A room's code says which relay it's on: a
hash (FNV-1a) of its room half, over the list's length. All four characters of the room half are random
(923,521 rooms; before 0.5.1 the first named the relay, and in 0.7.0 the last was a mark of the version,
disc and mods, each leaving 29,791), so new rooms spread evenly over
the relays in the list. The relay takes any of them alike. Both games have the same
list because they must play the same online protocol (`PORT_SYNC_PROTOCOL`,
[STATE_SYNC.md](STATE_SYNC.md)): a release that changes the list bumps it.

`TTYD_ONLINE_SERVICES` (CMake; `$TTYD_ONLINE_SERVICES` for tests) is the address paper notes,
leaderboards, bingo, daily and raid use. Empty (the default), they use the first relay, as before.

### Guards

So that one script can't squat rooms or use up the free day for everyone (`port/relay/src/index.js`):

- **An address's connections.** The Worker counts each address's room connections (30 a minute) and
  other requests (120 a minute) before any Durable Object is asked, and answers 403 "slow" past them (not "busy", which means the day is nearly used: the budget meter).
  With the rate limiting binding (`ROOM_LIMIT`, `HTTP_LIMIT` in `wrangler.toml`) the
  counts are Cloudflare's, per location; without it, a best-effort count in each Worker's memory. Either is
  given the salted hash (the one the day's shares go by), never the address. An IPv6
  address counts by its first 56 bits, what one line is often given.
- **Fair shares of the day (0.7.1).** The `Lobby` counts what each network (an address, as above) used, from the
  counts it is sent anyway: a room's connections and messages, and every other request. A network may use a quarter
  of what the others left of the day, and never less than 4% of it (4,000 requests on a small day); a new join
  counts 400 toward that at once, about 20 minutes of play. Past it, until midnight UTC, it gets no new rooms, no
  new joins and nothing over HTTPS (429 `today`). **A player already in a room isn't closed for it, and comes
  back after a drop**, unless its network uses the day too fast or used most of it (below): many share one address at
  home, at school or on a mobile network. The room knows its players
  by the tickets it gave (kept in its storage, so a relay restart doesn't forget them); a made-up ticket is a new
  player's.
- **What closes a playing connection.** What no game does (1008): more than 60 messages a second (one a frame; the
  busiest game sends about 20) for long enough to be ten minutes' worth over (at 100 a second, after 15 minutes), or
  more than 10 a second with nobody there to get them, 9,000 over. What takes the day from the others (1013): a
  network that used a tenth of the day and goes on faster than a 24th of it in ten minutes loses its newest rooms; one
  past 60% of the day, or 250,000 requests, all of them ("One address against the free day", above). And the day's own
  limit.
- **Room codes.** A network may try 60 different codes an hour that nobody hosts (403 `slow` until the next
  hour); asking again for the same one, as a game waiting for its host does, counts once. Trying every room half
  takes one address about 640 days (0.7.0's codes, for one kind of game: 20).
- **Boards (0.7.1)** exist only for the three discs and the releases named in `BOARD_VERSIONS`: a new release is
  added there, and the relay deployed, before it's out (`limits.mjs` fails for a `docs/release_notes` file whose
  version isn't there); `RELAY_BOARD_VERSIONS` (a variable) names more, such as a playtest's. A network sends at
  most 20 runs and 10 MB a day over all boards, everyone together 60 MB (the free plan: 20 MB, so that half a year of
  it fits its 5 GB). Notes and echoes are only for the
  game's own areas.
- **The rest (0.7.1).** A listing's refresh is heard once a minute, a network shows at most 4 rooms in the list and
  8 walkers in a hub, and the list, `/health` and `/budget` are kept a few seconds in the Worker.
- **A connection's messages.** One that sends more than 100 messages a second (a host: 300) or 4 MB a
  second on average is closed (1008 "Too fast") once it has used up a burst of 20 seconds of that (2,000
  messages; a host 6,000), counted with the same per-connection count as the budget meter. A game sends
  about 20. The burst is for a game whose messages were held up on the way (a stalled network or computer)
  and then all came in at once: before the next release, 3 seconds over the line or 1,000 in one second
  closed it. A room's connections a minute from one address can be raised with the
  `RELAY_ROOM_OPENS_A_MINUTE` var, for a test relay on one computer only.
- **The host's say over its places.** The host can have the relay take a game out of its place:
  `drop guest` or `drop peer <N>` (text). A player the host removed is closed (4001 "Removed") and
  its ticket refused for the room's life; from a room in the list, with `block` too. A game that held a place for 20 seconds without agreeing
  the key (no code, a squatter) goes with `... block`: closed (4002) and its address kept out of the
  room for 5 minutes. Older relays ignore the words; older games never send them.
- **Placement.** A room's Durable Object is made near its host (a location hint from where
  Cloudflare sees the host's connection); a 0.5.0 or later host is told `where <EDGE> <HINT>`, which
  it only logs.

### Paper Cut's relay

`wss://papercut-relay.llcoolt.workers.dev`, the build's default
(`TTYD_ONLINE_RELAY`), on a Cloudflare account on the Workers Free plan.
Deployed 2026-11-04; the 0.4.0 relay (seats, the room list, notes, boards, bingo, daily and raid) deployed 2026-11-05.

**To deploy (0.7.1): fair shares and the day's hard limit.** One migration,
`turn-v1` (the faster route's object): `wrangler deploy` makes it by itself. Run `run_compat.sh` first.
- *Free plan:* deploy as below; nothing to set.
- *Workers Paid, once `/budget` says it's time:* upgrade the account (Workers & Pages > Plans), then in `wrangler.toml`
  take the `#` off `[vars]` and `RELAY_DAY_REQUESTS`, set the two spending limits (Billing > Spend Management: Durable
  Objects $4, Workers $1), and deploy. Nothing else changes: with a limit over 100,000 the free plan's walls aren't watched
  and nothing is kept back.
- Wrangler 4.36 or newer (`npx wrangler@latest`). If it refuses the rate limits, put a `#` before the `[[ratelimits]]`
  lines and deploy again: the Worker counts by itself.
- **Rooms being played** go on: `code_update_strategy` in `wrangler.toml` lets each keep the code it started with
  until it's quiet for a moment or over, 4 hours at most; Cloudflare does its best at that, without a promise
  ([code updates](https://developers.cloudflare.com/durable-objects/deployments/durable-objects-code-updates/)). A
  room restarted by it loses its connections, and its games come back by themselves with their tickets in a second or
  two. The new shares and limits hold for a room, and for the Lobby's counts, once each has the new code.
- After: `/health` and `/budget` answer, the limit in `/budget` is 90000 (or the one you set), and two games play in a new room.
- **Don't go back with `wrangler rollback`:** to the older code a board's alarm means the board's end, and this one
  sets it for the next midnight too, so leaderboards, daily and raid boards would be deleted. Put a fault right with
  a new deploy (`--durable-objects-code-update-mode immediate` when it can't wait).

**To deploy (0.5.1): one message for all the host's players, and the day's
count.** `port/relay/src/index.js` adds, for hosts that ask (`&caps=1`, which
only 0.5.1 games send; older games' rooms are as before):
- the host is told `caps split`; it may then send one message for all its
  players: four 0xFD bytes, then for each player `[u8 place: 0xFF the guest,
  0 or 1 a peer][u32 length][bytes]`; the relay sends each part on exactly as
  that host's own message to that player would go (the guest's as it is, a
  peer's as a `TO_PEER` one's body). No stream message starts so (as a length
  it's over the relay's largest message). A part out of bounds or for no
  place closes the host (1007) and nothing of that message goes;
- every room counts what comes in on each connection (in its attachment, so
  hibernation keeps it) and adds it to the `Lobby`'s count for the day every
  2,000 messages on a connection and as it closes (one request each);
  `GET /budget` answers `budget <requests> <limit> <date>` (rooms, their
  connections and the Lobby's counting; notes, boards and bingo are left out);
  `RELAY_DAY_REQUESTS` (a variable) sets another limit (0.7.1: rows written count too, and at most 90,000 of the free plan's);
- a new `&caps=1` host is told `busy` past 80% of the day, and turned away
  past 95% (429, as the day used up: the game's "full for today" note); a
  host's reconnect (its ticket) is never turned away, nor any older game
  (0.7.1 changed these: "Guards").

That needed no migration of its own (the Lobby keeps the count in its storage, `d:<date>`, two days); a deploy
of today's code does: `turn-v1`, above.

### Who hosts a room (0.7.1)

The relay decides who hosts, and numbers it. No guest of a 0.7.1 game holds the
host's ticket. This page is what both sides are written against.

**The number.** A room's first host is number 1; each time another game takes the
host's place it goes up by one. A host back in its own place keeps its number.
The number, the names (`succ`), a pass under way and when the place became empty
are kept in the room's storage, so a relay restart forgets none of them.

**Opting in.** Every 0.7.1 connection adds `&hosts=1`. Only those connections are
sent the words below. An older relay never says `hosting` or `host`: a game that
got `ticket <T>` and then `peer`, `gone` or a message without one of them is on
an older relay: its host is known by its ticket alone, and nobody hosts on after it.

**A host opens** `role=host&hosts=1[&ticket=<T>&n=<N>]`, `n` being the number it
last heard. None of the two in a new room.

| The relay tells | when |
|---|---|
| the host: `hosting <N>` | right after `ticket <T>`, before any `peer` |
| each guest and peer: `host <N> <FROM>` | on joining and whenever a host comes (back), before its `peer` |
| the old host: `passed <N>` | its place went to the one it passed to; then it is closed, 4004 `Passed` |
| the host: `succ <places>` | the names taken in, after each `succ` |
| the host: `here?` | a named place tried to take the room, and the host has been silent |

`FROM`: `same` (this host was here before, or is simply there), `guest`,
`peer0`, `peer1` (the place that took it), `old` (an earlier host), `new`.
Numbers are plain decimal, 1 to 999999999.

**The host says**

| Word | Meaning |
|---|---|
| `succ [guest] [peer0] [peer1]` | who may host on after it, in place of the list before; alone: nobody |
| `pass guest`, `pass peer0`, `pass peer1` | that one may take the room now, for 60 seconds, named by `succ` or not; `pass` alone: called off |
| `over` | the room has ended: numbers, names and tickets forgotten, the code free |
| `here` | the answer to `here?` (any message of the host's counts) |

A name belongs to the ticket in that place when the word came, not to the place.
It stays when that connection closes, a clean leave (1000) too: a game taking the
room leaves its own place first. It goes with the next `succ`, `drop` (the ticket
is refused then as well), `over`, or 11 minutes after the place's connection closed.

A host is back in its own place only with the ticket of the room's present host.
The number alone proves nothing: an old ticket with a high `n` is an old ticket
(`old_host`), and a guest's is a guest's.

**Taking the room.** The named game opens
`role=host&hosts=1&ticket=<its own place's ticket>&n=<N>`, `n` the number of the
host it follows. It gets a new ticket and `hosting <N+1>`; its old place, if still
open, is closed (4000) and free. The host's refusals, blocks and listing go over to
it, and the names other than its own until its first `succ`. A pass does not. It may take the room when one of these is true:

1. the host passed it to this one (`pass`), the host still there or not;
2. the host's place has been empty for 14 seconds. Until then it is the host's
   alone, whose ticket and number take it back at once. Without that wait a
   modified game would take a room at its host's first short drop;
3. the host's connection is there, nothing at all came from it for 45 seconds, and
   `here?`, sent at the first try, has gone unanswered for 10.

Two that try: the first in has it, the second brings an old number. The relay
keeps no order among the names: the games wait their turn (15, 25, 35 seconds).

**An earlier host.** Its ticket and old number never give it the room while another
hosts. With `role=guest` or `role=peer` that ticket lets it in as a player (a new
ticket, the day's share not asked), and is used up by it: from the new host's
first `succ` on it is a guest like any other, and `drop` is final. Used up or not, it is refused once the
place it was changed for is dropped. If nobody hosts, and nobody named took the
room, that ticket may take it 45 seconds after the place became empty: number N+1,
`FROM` `old`, whatever `n` it brings. Used up, it still may as long as the new
host never sent a `succ` (it died before its players were linked). An older world is better than no room.

**Refusals** (409, the reason in `X-Papercut-Refused`; the body's second line is
`host <N> here`, or `host <N> empty <S>` with the seconds until this one may try,
0 when never):

| Reason | |
|---|---|
| `host_taken` | someone hosts, and this one may not take it |
| `host_wait` | the place is empty, but not this one's yet (a named game's in its first 14 seconds, an earlier host's in its first 45): try again after S seconds |
| `old_host` | `n` is older than the room's number |
| `not_named` | the place is empty, and this ticket may not have it (or there is none) |

Nobody new can host the code until the room has been empty for 11 minutes, or
after `over`, or once it is empty and nobody is to come back: every connection of
its last players and host ended with a clean leave (1000), and no pass is under
way. A game that hosts a code again brings the ticket and number it last had
there, if it still has them. A host back in a room the relay has forgotten goes on from the
number it brings.

A taker whose welcome was lost asks again the same way and gets the same place,
number and ticket. `succ` may name a place whose game is away for a moment: the
last ticket in it counts, unless dropped. The new host sends its own `&list` and
`&name`; without them the old host's listing goes on.

**0.7.0 games** (without `&hosts`) don't play with 0.7.1, and the relay keeps their
rooms apart. One never hosts a 0.7.1 room, whatever ticket it brings (`host_taken`,
`not_named`), and `succ` and `pass` leave its place out. A 0.7.1 game can't take a
room while a 0.7.0 game is in it. A 0.7.0 guest may still open a place in a 0.7.1
room: the games' own hello then tells it to update. Rooms of 0.7.0 games alone are
as they were, with no new word in them.

**What the game does.** The host's ticket goes to nobody, on any relay. The host
sends `succ` again whenever its players change, in the order of their turns. On a
relay from before 0.7.1 nobody can host on: such a relay takes any game with the
host's ticket for the host. Its session id still goes to its guests, so the others'
sessions go on with the new host: it opens nothing at the relay.

**Passing the room on, in 0.6.0 and 0.7.0,** needed nothing new from the relay. A host
hand-off ([STATE_SYNC.md](STATE_SYNC.md), "Passing the room on") moves the
host place with the host's own ticket: the new host opens `role=host` with
it, the relay closes the old host's connection with 4000 "Replaced" (as for
any reconnect by ticket) and tells nobody "gone", and the room's refusals and
listing carry over. The games read 4000 as "Replaced" (the old host's sign
that the new host is in); the test stand-in sends the same close.
A 0.5.1 host on the relay as deployed before: never told `caps split`, it
sends each player's batch on its own as before (`online_relay_diet4_oldrelay`).
`run_compat.sh` checks it ("split host: as it should be").

The same 0.5.1 deploy adds the relay's health report (`GET /health`, next
section). It needed no binding or migration of its own: the Lobby keeps it. `/health` used to
answer only `Paper Cut relay`; `/` still does, for a quick "is it up".

### The faster route

(0.7.1; the `Turn` class, one Durable Object.) UDP through
[Cloudflare Realtime TURN](https://developers.cloudflare.com/realtime/turn/): a lost packet holds nothing up, and
neither player sees the other's address when **both** use only their relayed address. A game needs a short-lived
credential for it, which the relay hands out and takes back. The relay's WebSocket starts every room and carries it
whenever there is no credential: nothing about a room depends on this.

**Asking (for the game).** Everything is text on the room's WebSocket, in ASCII, words with one space between.

A game with a player's place (host, guest or peer) sends the text `turn`. Ask when the room has another player in it
and both games can use TURN, each time a new route is about to be made: a credential still good is given again. The
relay sends one answer per ask, within 9 seconds:

| Answer | Meaning |
|---|---|
| `turn <SECONDS> <SERVER> <USER> <PASSWORD>` | a credential, good for that many seconds more |
| `turn no <WHY> <SECONDS>` | none; don't ask again before that many seconds (0: no time to say; see WHY) |

- `SERVER` is a host name, to be tried on UDP port 3478, then 443; or `host:port` (tests), then that port alone. At
  most 106 characters. Look it up: never keep its number.
- `USER` is 1 to 126 characters, `PASSWORD` 1 to 128, each `!` to `~`, with no meaning in them. The whole line is under
  400; hold 512. Never log or show it, whole or in part, nor an unknown word that starts with `turn`.
- A line that doesn't fit this exactly is no credential.

| WHY | When | What to do |
|---|---|---|
| `off` | the relay has no TURN, or it is switched off | don't ask again on this connection |
| `alone` | nobody else is playing here | ask after the next `peer` or `peer <N>` |
| `wait` | too many asks or credentials, here or at once | wait SECONDS |
| `today` | the day's allowance, or the relay's own day, is used up | wait SECONDS (to midnight UTC) |
| `busy` | Cloudflare is slow or down, or the relay stopped it | wait SECONDS |

A WHY not in the table is as `busy`; at least 30 seconds between asks after any `no`. **No answer in 10 seconds** (a
relay from before 0.7.1 ignores the word) is as `off`; a credential that comes later still is good.

Unasked, to a game that was given one: **`turn stop <WHY>`** (the same words). The credential is ended or about to be:
forget it, close the UDP route at once and go on by the WebSocket. Ask again as after `turn no <WHY> 0`, 60 seconds
later for `busy`, `wait` and `today`. Don't wait for this word: a route that goes quiet falls back by itself, as ever.

**How long.** A credential lives an hour (`RELAY_TURN_LIFE`), then Cloudflare ends the route. One place in a room (its
ticket) has one credential, the same after a reconnect. Asked with less than a quarter of its life left (15 minutes), the relay gives a new one and leaves the
old to run out, so make the new route at a calm moment: ask once a fifth of the SECONDS last told is left. From
another network (Wi-Fi to mobile) the place gets a new one and the old is revoked. A credential Cloudflare refuses
(401) while it should be good: ask once more, then stay on the WebSocket for 60 seconds.

**When it ends early.** At a clean leave (close 1000), or when the host removes the player; 11 minutes after a drop
nobody came back from; for everyone when fewer than two are left (the one left is told `turn stop alone`).
libjuice doesn't close its session at the server when an agent ends: it stays there up to 10 minutes, silent and free.
The relay counts a credential as live for 10 minutes after its end for that reason.

**What keeps the bill down.** TURN costs [$0.05 a GB sent to players, the first 1,000 GB a month
free](https://developers.cloudflare.com/realtime/sfu/pricing/) (shared with Cloudflare's SFU, which we don't use), and
Cloudflare's [spending limits](https://developers.cloudflare.com/billing/manage/spend-management/) don't cover it. So the
relay reads the account's usage
([it shows within 30 seconds](https://developers.cloudflare.com/realtime/turn/faq/)) every minute while a credential is
live:

| Limit | Value |
|---|---|
| a day's allowance (`RELAY_TURN_DAY_GB`) | 30 GB; unused days kept, five days' worth at most; what a day used too much, the next ones owe |
| any 31 days | 31 allowances, 930 GB: whichever day Cloudflare's month starts on |
| past the allowance | no new credentials; 3 GB past it, all revoked |
| all together over 60 GB an hour (1 GB in a minute) | all revoked, none for 70 minutes; the second time in a day, none until midnight UTC |
| one credential over 0.5 GB and 2 GB for each hour it lived | revoked, none for its network that day (a busy four-player room's: about 0.5 an hour, est.) |
| the usage can't be read | nothing new; after 5 minutes, all revoked |
| free plan: 85% of the relay's day used, or of any of Cloudflare's free limits; or the day over in 20 minutes at this pace | all revoked, none until midnight UTC (for the pace: 70 minutes) |
| free plan: Cloudflare's count of the account's day can't be read | after 15 minutes, nothing new |
| the relay's storage can't be written | all revoked, nothing new for 10 minutes |
| at once (`RELAY_TURN_LIVE`) | 100, with those that ended up to 10 minutes ago; 16 for one network (an IPv6 one: its first 56 bits) |
| new ones | 12 an hour for a place, 60 a day for a network, 1,500 a day in all; 10 asks in 10 minutes on a connection |
| Cloudflare refuses or doesn't answer (4 seconds) | not asked again for 30 seconds, then 1 minute, up to 10 |

**The bill at worst.** Ordinary use stays inside the free part: 933 GB in any 31 days at most. What can pass it is one
theft: a modified game may open many connections with one credential, each about
[50 to 100 Mbit/s](https://developers.cloudflare.com/realtime/turn/), and Cloudflare names no limit on how many. The
relay needs up to a minute and a half to see it. What a theft takes is then owed by the next days, so in 31 days only the
last one counts. From `node port/relay/test/turn.mjs port/relay/src/index.js --bill`, a thief trying all month, and in
brackets the same with the free part already used by players:

| The thief's speed | a revoke ends live traffic at once | in 2 minutes | never (it runs out in the hour) |
|---|---|---|---|
| 1 Gbit/s | $0 ($0) | $0 ($0) | $17.50 ($19.15) |
| 10 Gbit/s | $0 ($0.40) | $6.25 ($7.90) | $175 ($221.65) |

Ten times the speed, ten times the overrun: there is no ceiling but the hour. Cloudflare's pages say a revoked
credential stops working and that billing stops when one *expires*, not what a revoke does to a route in use: that has to
be measured with a real key. `still moving` in `/health` counts
revoked credentials whose bytes still grew after 3 minutes. If a revoke works within 2 minutes, `RELAY_TURN_LIFE` may be 7200.
**On the free plan** the brake needs Durable Objects, and Cloudflare may block those once a free limit is used up. The relay
rests TURN well before ("What the free plan holds"), so the table holds there too: a thief who also uses up the day with 200
connections of their own is stopped after 1 minute, as in the first column. If the brake is blinded at once, only the hour
ends the theft, whatever a revoke does: the last column, **$19 at 1 Gbit/s, $222 at 10 Gbit/s**, once in the 31 days, as
the next days owe it. On Workers Paid only a spending limit reached blocks them, so the relay's own day limit stays below
what trips it.

**Watching it.** `GET /turn` (anyone; numbers only):

```
turn on
today 1.20 GB, left 28.80 GB, in 31 days 9.75 GB
credentials: 4 live, 6 of 100 counted (10 minutes after each), 11 today
the account's free day, by Cloudflare's count: 12% (Durable Object requests)
```

(the last line on the free plan only) or `turn off (not set up)`, `turn off (RELAY_TURN)`, `turn waiting: Cloudflare's usage
can't be read`, `turn waiting: Cloudflare's count of the account's free day can't be read`, `turn resting: the relay's day is nearly used up`, `turn resting: the
allowance is used up`, `turn stopped for N minutes`. `/health` has a line `faster route:` on days it was asked for.

**Setting it up (the owner).** Without these four secrets the relay answers `turn no off` and asks Cloudflare nothing,
so it can be deployed before there is a key. After the deploy (migration `turn-v1`):

1. Dashboard, **Realtime > TURN Server**: create a key, `papercut-release`. It shows the key's ID and, once, its secret.
2. Dashboard, **Manage account > Settings > Access management > Account API tokens**, Create Token, Custom token: permission **Account | Account Analytics |
   Read** and nothing else. If it asks for account resources, only this account. (An account token rather than a user one, so
   it has no other account in reach.)
3. In `port/relay`, signed in as for a deploy, each asks for the value (paste it there; never on the command line):

```bash
npx wrangler@latest secret put TURN_KEY_ID
npx wrangler@latest secret put TURN_KEY_TOKEN
npx wrangler@latest secret put TURN_ACCOUNT_ID
npx wrangler@latest secret put TURN_USAGE_TOKEN
```

   (`TURN_ACCOUNT_ID`: the 32 characters after `dash.cloudflare.com/` in the dashboard's address.) Each is a new version of
   the Worker, so do them together at a quiet hour, after `HASH_SALT`.
4. Open `/turn`: `turn on`. `waiting` means the usage token or account ID is wrong; nothing is given until it's right. A wrong
   key shows only once two games ask: `cloudflare failed` in `/health`.

**Off in a hurry.** `npx wrangler@latest secret put RELAY_TURN`, value `off`, **then open `/turn`**: it must say
`turn off`. That visit is what tells the object holding the credentials, which may keep its old settings for up to
`max_delay` (4 hours); everyone's are revoked and the games go on by the WebSocket. If that doesn't work, or the bill still
climbs, or `/turn` doesn't open (error 1027: the free plan's Worker requests are used up): delete the TURN key in the dashboard (Realtime > TURN Server), which ends every credential made with it, if
[not at once](https://developers.cloudflare.com/realtime/turn/generate-credentials/). To turn it on again: the same command
with `on` (not by deleting the secret: the last `off` holds for 4 hours and a quarter), and open `/turn`. Anything but `on` is off.

### The relay's health

So the operator can see whether online play goes well for people, the relay
counts how it goes, per UTC day, for the last 14 days:
`https://papercut-relay.llcoolt.workers.dev/health` (text, newest day first)
or `/health.json` (the same as JSON). It's open to anyone, since it holds
nothing personal, and limited per address like the room list (120 a minute).

**What is counted:** plain numbers only.
- **rooms:** rooms opened (a new host; a host's reconnect isn't a new room),
  listed or private, sync (a 0.5.0 or later host, `&framed=1`) or lockstep
  (0.4.x), split (a 0.5.1 host, `&caps=1`); and room lifetimes: from the first
  player in to the last one out, in buckets (<1 min, 1-5, 5-15, 15-60 min,
  1-3 h, >3 h; a room everyone left and came back to counts twice).
- **peak:** the most players (watchers included, as "players online") and
  rooms online at once that day, from the Lobby's own count.
- **joins** by role: host, guest, seat, peer, watch (reconnects aside).
- **refused,** by reason: no host (a wrong or old code), host taken, full,
  watchers full, today (the day nearly used up), removed or blocked (the
  host's say), slow room (an address's 30 a minute), bad code, bad role, not a
  WebSocket. The relay refuses no game version: an older game is served as
  before, so there's no "old version" refusal.
- **reconnects** (a ticket given back): asked, resumed (and how many of those
  while the old connection was still there), expired (the room or the place
  gone) and refused (removed or blocked).
- **ends,** how each player's session ended: clean (1000, 1005), away (1001,
  or 4003 from the browser build: a restart, a closed page, a game that let go
  of a dead link or went to the background), dropped (1006: no close at all,
  1011, 1015), removed (4001), blocked (4002), flood (1008), too long (1009),
  bad split (1007), other. One session is one end: a player's connection that
  closes is counted only once 11 minutes go by without its ticket coming back
  (the games wait up to 10 for a player who stepped away); a reconnect with it
  in that time carries the session on, so a drop the game recovered from is no
  end at all. (`replaced` stays for older days: until this release a
  reconnect that took over a connection still there ended that one.) The
  relay has no idle timeout of its own; a connection Cloudflare drops shows as
  dropped.
- **close codes:** every connection's close code as the relay saw it (1000,
  1001, 1005, 1006, 1011, 1015, 4000, 4001, 4002, 1007, 1008, 1009, 4003,
  other), beside `ends`' meaning of them. These are per connection: a drop
  and its reconnect show two.
- **player connections:** how long each session lasted (watchers aside), in
  the room-lifetime buckets, from its first connection to its last: a
  reconnect with its ticket within the 11 minutes is the same session. A
  room's lifetime likewise goes on through its last player's drop and return.
- **play** (0.7.0): what the games say happened (`note <WORD>`): shared
  battles and how they ended, the hellos' refusals by reason, and a guest's
  own leave (`guest_left`). **guests' own leaves** (this release): why a guest
  left by itself (`note left_<WHY>` beside its `guest_left`): file (the files'
  kinds differ), solo only (a solo-only mode here), lab off (the host's mode is
  an experimental one turned off here), host gone, bad key (the code's second
  half was wrong). Counted on the guest's own connection, two notes at most
  each, the host there or not.
- **The tools' rooms** (`&test=` on a connection's URL: `netmatrix.py`,
  `relay_bridge.py`) are never counted, in any group or the peak.
- **guards:** how often each fired: slow (other requests), flood, too long,
  bad split, drop, drop and block, a 0.5.1 host told busy; the line repeats
  the guard-made refusals (slow room, day full, removed and blocked coming back).
- **errors:** exceptions caught in the Worker, a room's connect, message and
  close handlers, and the Lobby. Each is still thrown, as before.

**What is never kept:** room codes, names, addresses (not even hashed),
tickets, user agents, or anything else per player or per room. A room sends
only how many of each thing happened. Nothing comes from the games' own data.

**How to read it.** Each day's block: `rooms`, `room lifetimes` and `peak`
say how much was played; `refused` and `reconnects` how often people couldn't
get in or back; `ends` how sessions finished. A good day has mostly `clean`
ends, few `dropped`, `expired` reconnects rare, `today` at 0 and `errors` at 0.
Many `no host` refusals with few rooms mean codes are mistyped or stale; many
`dropped` ends with many `resumed` reconnects mean connections are flaky but
the games recover; `flood` or `slow` counts mean someone is scripting the
relay. The `now` line is players and rooms online as the request came.

**What it costs.** Counting rides on what the relay sends anyway: each room
keeps its counts in memory and hands them to the Lobby with its report (a
join, a leave, a listing's refresh). Counts with nothing to ride on (a refusal
in a room nobody hosts, a guard firing mid-game) go on their own, at most once
a minute a room, a request counted in the day's meter. The Worker's own
(refusals at the front door, its errors) go with its next request to a room or
the Lobby. The Lobby keeps a record a day (`h:<date>`, one storage value),
written with each report; days past 14 are dropped. Counts are best effort: a
room let go of by Cloudflare with counts not yet handed over loses them.

`python tools/port/relay_stats.py [--days N] [--relay URL]` prints the last
N days from `/health.json`: rooms and the peak, failed joins by reason (a
version mismatch from the games' own notes), reconnects and how many worked,
clean leaves against drops, and the close codes.

`sh port/relay/test/run_compat.sh` checks the counts too (`health.mjs`: rooms,
joins, refusals, drops, reconnects, guards and errors played, the report read
back, nothing personal in it; `sessions.mjs`: a drop and its reconnect one
session, away ends, guests' leaves by reason, the tools' rooms not counted). The stand-in relay (`tools/port/sync_test_relay.py`)
answers `/health` and `/health.json` in the same shape, counting nothing.

**To deploy (0.3.0): watching and reconnecting.** `port/relay/src/index.js`
changed after that deploy: rooms take `role=watch` connections (up to 4), the
host's messages that start with four 0xFF bytes go to the watchers, and each
player's connection gets a ticket (`ticket <T>`) that lets it take its place
again after a drop. It has been tried with `wrangler dev` only; deploy it the
usual way (below). Until then, against the relay as deployed: watching through
a room fails ("role: host or guest"), watching by address works, and a
reconnect works only once the relay has noticed the old connection is gone
(it refuses a second host or guest until then). A new build is fine with the
old relay otherwise: the host only sends watchers anything once the relay
says some are there (`watch <N>`), which the old one never does.

**To deploy (0.5.0): players 3 and 4 when each plays their own game.** The
"your own games" online mode ([STATE_SYNC.md](STATE_SYNC.md)) reaches players
3 and 4 as `role=peer` connections (up to 2), which the relay addresses one
by one, unlike seats:
- a peer's messages come to the host wrapped as one of the stream's messages
  of type 0xF1 with the peer's place (as a seat's are, with 0xF0);
- the host's messages that start with three 0xFE bytes and a place go,
  without those four bytes, to that peer alone (no stream message starts so:
  as a length it would be over the relay's largest message);
- the host is told `peer <N>` when the peer in place N comes and `peergone
  <N>` when it leaves; a peer is told `peer` when the host is there and
  `gone` when it leaves;
- a peer takes its place back after a drop with its ticket, as the guest;
- the host asks for its guest's messages framed too (`&framed=1`, which only
  0.5.0 hosts send): it is told `framed`, and each of the guest's messages
  comes to it wrapped as one of the stream's messages of type 0xF2 (its
  length, 0xF2, the message). Every message to such a host is then framed
  by the relay, so a player can't make its bytes pass for another player's
  frames (a guest forging player 3's), nor run a frame on into the next
  player's message: the host reads each player's frames inside that
  player's message alone;
- a peer's message, and a framed host's guest's, is at most 1 MB less 64
  bytes (what the host's receive buffer holds with the wrapping): a longer
  one closes its sender (1009), as an over-long message always has. The
  games send theirs in pieces of at most 256 KB (a resume's backlog of
  snapshots and save images in several messages).

A 0.5.0 host on a relay without the framing (no `framed`) takes the guest's
stream as before, but leaves out any frame of the relay's own kinds (0xF0 and
up) in it: such a relay has no players 3 and 4 to pass for. `run_compat.sh`
also checks the framing (the new worker only: "framed host: as it should
be").

**0.4.x rooms are unaffected, and must stay so.** Players on 0.4.0 and 0.4.1
keep using this relay after 0.5.0 ships, so the relay keeps serving their
lockstep rooms (host, guest, seats, watching, the room list, tickets) exactly
as the 0.4.1 relay does. 0.5.0 retires lockstep online in the game only,
never in the relay. Every change to the worker is an addition old clients
never see.

Run `sh port/relay/test/run_compat.sh` before every deploy (it needs Node and
the 0.4.1 release tag). It loads the 0.4.1 worker and this one in Node with a
stand-in for Cloudflare's runtime, plays the same sessions through both, and
compares everything each connection received and every response:

- a listed room, a guest and its ticket reconnect;
- two seats and a third refused;
- five watchers (the fifth refused);
- the host's messages starting with 0xFE (still the guest's), and every
  leaving;
- the room list, with a 0.4.1 room, a 0.5.0 room and an unlisted one
  reporting in.

Each version's list must show only its own rooms (a 0.4.x client never sees
a 0.5.0 room, nor the other way), in the format 0.4.x reads. It ends with
"the same with both workers" and exits 0; anything else means don't deploy.

This part needs no migration of its own. The game asks for a peer place when the relay says
the guest's is taken ("That room is full"), and a watcher in that mode asks
for one first, so it never takes the guest's place from a player. Until it's
deployed, a room in that mode takes two players: a third is told "That room
has its second player, and this relay can't take a third yet (it needs an
update)" and stops trying, while the two in the room play on, and a watcher
takes the guest's place as before. By address any number up to four work.

**To deploy (0.5.1): the guards.** `port/relay/src/index.js` adds the [guards](#guards): the
address counts in the Worker, the message cap, `drop guest` / `drop peer <N>` [`block`], the location
hint and `where`. This part needs no migration of its own, and every addition is one older games never meet: they
send no `drop`, are never told `where` (0.4.x hosts never ask for `framed`; 0.5.0 hosts ignore words
they don't know), and send far fewer messages than the cap. `run_compat.sh` checks them too (the new
worker only: "guards: as they should be"). The rate limiting binding is optional: try it with
`wrangler deploy` once the lines in `wrangler.toml` are uncommented; if the plan refuses it, leave
them commented (the memory counts work without it).

**To deploy (0.4.0).** `port/relay/src/index.js` and `wrangler.toml` add, in
one deploy:

- **Three or four players**: `role=seat` connections (up to 2: players 3 and
  4). The host's watchers' messages go to them too, each seat's messages go
  to the host (wrapped as a stream message of type 0xF0 with the seat's
  place), and the host is told `seatgone <N>`. A listed room says how many
  play of how many may (`&max=` from the host).
- **The room list**: the `Lobby` Durable Object and `GET /rooms` (below).
- **Paper notes and leaderboards**: the `Notes` and `Board` Durable Objects,
  `GET|POST /notes`, `GET|POST /board`, `GET /replay` and `POST /check`
  ([PAPER_NOTES.md](PAPER_NOTES.md), [LEADERBOARDS.md](LEADERBOARDS.md)).
- **Bingo rooms, daily boards and raid boards**: the `Bingo`, `Daily` and
  `Raid` Durable Objects and `GET /bingo/<ROOM>`, `GET /daily/<YYYYMMDD>`,
  `GET /raid/<WEEK>` (below).

Deploy it the usual way (below); Wrangler applies the migrations it hasn't
yet, in order: `v1` (`Room`), `v2` (`Lobby`), `v3` (`Notes`, `Board`),
`bingo-v1`, `daily-v1`, `raid-v1`; since then `hub-v1`, `mail-v1`, `echoes-v1`, `goal-v1`
and `turn-v1`. Optionally give it a secret for the
address hashes it keeps (`openssl rand -hex 32 | npx wrangler secret put HASH_SALT`:
nobody sees it); without one a fixed text is used. `/health`'s second line says
whether it is set ("address hashes: HASH_SALT is set"; `salted` in the JSON),
never what it is. Set it once and leave it: another salt gives every letters box a new name
(letters not collected yet are lost) and nobody can take back an older note.

Until then, against the relay as deployed: joining a room as player 3 or 4
fails ("role: host, guest or watch"; joining by address works); the Room list
says "The room list isn't on this relay yet."; the Paper notes page says
"Paper notes aren't on this relay yet." and the Leaderboards section
"Leaderboards aren't on this relay yet." (the old relay answers 404 to all of
these); bingo rooms, the daily board and the raid board can't be reached.
Everything else works as before: a host with "List my room" on only adds
query parameters the old relay passes by.

### Limits and refusals

Every refusal is a status other than 200 and one line, `<why>: <words>`
(`slower`, `today`, `mine`, `own`, `rated`, `gone`, `big`, `bad`, ...); the
games show their own text for it. A room's refusals keep their words ("No one
is hosting that room", "That room is full", ...): the games read them.
A room's refusal (before its WebSocket opens, so it has no close code) also
says its reason in one word in the `X-Papercut-Refused` header: `no_host`
(404), `full` (409), `watch_full` (409), `host_taken` (409), `expired` (409: a
reconnect whose place another game holds now), `removed` (403), `blocked`
(403), `today` (429), `slow_room` (403), `bad_code` (404), `bad_role` (400),
`not_websocket` (426). A version the other game doesn't play is refused
between the games, in their sealed hello: the relay never sees it.

- A request's address (query and all) is at most 2,048 characters, a text
  body (a note, a check) at most 256 bytes, a replay at most 1 MB. Only GET
  and POST are taken.
- Who sent something is kept only as a hash of the address with `HASH_SALT`,
  for the daily limits and one vote each; the daily and raid boards add the
  day or the week to it, so their hashes can't be matched with another
  board's.
- A daily or raid board keeps at most 600 names and 1,000 senders: past 600,
  a new name goes on only if it beats the last, which leaves.
- `/daily/` takes only real dates.

What they cost on the free plan: an area's notes are one request when a
player enters it (kept 10 minutes), leaving or rating a note one; a board is
one request when it's opened, an upload or a check one, a replay's download
one. Storage: an area's notes are a few KB; a board keeps its 10 best runs'
replays (compressed, up to 1 MB each), in 96 KB pieces (the key-value API's
values stay under 128 KiB).

### The room list

The Start menu's Multiplayer tab can list a host's room ("List my room", off by
default): open to anyone, so the host gives the relay the code's secret half
with its name, its disc's ID and Paper Cut's version (`&list=`, `&name=`,
`&game=`, `&v=` on its connection). Every room tells the `Lobby` how many are
in it (one request each time someone comes or goes), a listed room while its
host is there and its places aren't all taken; the host refreshes its listing
with a text `list` every 10 minutes, and one not refreshed for 20 is dropped.
`GET /rooms?game=&v=` (only when a player opens the list or presses Refresh,
never polled) answers `rooms <players online>` and a line per listed room of
that release and version, newest first, at most 40:
`<CODE> <PLAYING>/<MAX> <name, percent-encoded>` (`1/4`). A
joining player then joins by that code as by any other. "Your own games"
rooms ([STATE_SYNC.md](STATE_SYNC.md)) are listed the same way, with `v=`
`sync-p` and the online protocol (`sync-p3` for protocol 3: any build of that
protocol can join them) and `max=4`; the list
is asked for with that version, so these rooms and lockstep's (and older
releases') never show in each other's lists, and the relay needs no change
for them. Costs: a listing
fetch is 2 requests (the Worker and the Lobby); each connection and its close
1 more Durable Object request.

### Bingo rooms

Lockout bingo ([MODES.md](MODES.md#bingo-modes-tab)) has rooms of its own on
the same relay: one `Bingo` Durable Object per room code, keeping the room's
card (the seed its first player brought), up to 8 players by name and who
claimed each square first. A player's game asks it with a plain HTTPS
`GET /bingo/<ROOM>?name=&seed=[&claim=<cell>,...]` every 5 seconds while the
room is open, and at once when a square is done; the answer is
`bingo <seed>`, `you <i>`, a `player <i> <name>` line each and a
`claim <cell> <i>` line per square claimed. A claim on a square someone has
changes nothing. A room is forgotten a day after it was made. Costs: 2
requests per ask (the Worker and the room), so two players for an hour are
about 2,900 of the free plan's 100,000 a day.

### Daily results boards

The daily seed ([MODES.md](MODES.md#daily-seed-modes-tab)) keeps a board per
day (UTC): one `Daily` Durable Object for each date. `GET /daily/<YYYYMMDD>`
answers `daily <date> <finished>` and the 50 best as
`<rank> <ms> <name> <game>` lines; with `?name=&ms=&game=&v=` it first takes a
time (the best per name stays, and the header adds that name's rank). A time
is taken only for today or the two days before, between 5 minutes and 7 days;
one address may send under 3 names a day (it's kept as a hash salted with the
date, never the address). A board is dropped 40 days after its first time
(an alarm). Nothing is polled: the board is fetched when a player asks.

By another logic of the randomizer the same date's seed puts things elsewhere, so
each logic from 3 on has a board of its own (0.7.1): with `&logic=<n>` (3 to 99)
the answer has a line `logic <n>` after its first, and the limits are the same.
Without the word it is 0.7.0's board (logic 2), answered as before. Anything else
in it is refused (400). A relay from before 0.7.1 leaves the word out and would
put the time on 0.7.0's board: a game sends one only once it has seen the line.

### Raid boards

The raid boss ([RAID.md](RAID.md)) keeps a board per week (weeks since Monday
1969-12-29, UTC): one `Raid` Durable Object for each. `GET /raid/<WEEK>`
answers `raid <week> <boss> <clears>` (the week's boss by the same rotation as
the game's) and the 50 best as `<rank> <turns> <frames> <players> <name> <game>`
lines, the fewest turns first; with `?name=&boss=&turns=&frames=&players=&game=&v=`
it first takes a clear (the week's boss, 2 to 4 players, this week or the
last; the best per party name stays). One address may send under 4 names a
week (a hash salted with the week). A board is dropped 120 days after its
first clear.

### Hub lobbies (0.6.0)

Up to 16 players walk Rogueport, Glitzville or the trophy room together
(Multiplayer, **Party and more...**, **Hub lobbies...**). Each plays their own game; the others are
ghosts on the map they're on, with their name over them and the emotes and
set phrases they send in a balloon (a set phrase is a paper note's phrase and
word, as numbers: every game shows it in its own language; never free text).
No battles are shared and nothing of anyone's game changes. A hub is a room
type of its own, apart from the rooms above: one `Hub` Durable Object per
place, shard and hub protocol, `GET /hub/<gor|tou|tik><1-8>?hp=<P>&name=<NAME>`
(a WebSocket). A full hub (16) answers 409 and the game tries the next shard.

The stream is watcher-light: a walker sends its map, place and pose only when
they change, four a second at most (the relay passes five a second and drops
the rest), and an emote or a set phrase at most once each 1.5 seconds. Each
goes to the other walkers as `[u8 length][u8 slot][message]`; a newcomer gets
everyone's last pose at once. Text from the hub: `hub <slot> <max>`,
`here <slot> <name>`, `left <slot>`. Nothing is sealed: a hub carries no
room code and no save, only places, poses and numbers.

Hubs cost Durable Object time and requests like rooms, so they have their own
meter: `GET /budget` has a second line, `hubs <requests so far> <cap>`. New
walkers are turned away (429, "closed for today") once the day is 75% used
or the hubs reached their cap (`RELAY_HUB_DAY_REQUESTS` in `[vars]`, else 30%
of the day's limit): rooms, where people play, come first. With Workers Paid,
raise `RELAY_DAY_REQUESTS` (and the hubs' cap with it) to what the plan holds.
`port/relay/test/hub.mjs` (run by `run_compat.sh`) plays the hub's rules
against a mock of the runtime; the stand-in relay
(`tools/port/sync_test_relay.py`) has hubs too (`--hub-max`, `--hub-closed`).

### Letters from friends (0.6.0)

Friends can send each other short letters, read at the **Mailbox SP** (Start
menu, Important Items). A letter is a paper note's set phrase and word, sent
as numbers (every game has their text in every language), never free text,
so there is nothing to moderate. The relay keeps the sender's letters address
with it, not a name: the reader's game shows the name its own friends list
has for that address.

Each game makes a letters address (8 characters, like a room code) and a key
(32 hex digits) once, in `letters_box.txt` in the user folder. Games in a room
tell each other their addresses, and each friend remembered keeps theirs, so
only someone you have played with can write to you. In a room that strangers
can find (listed, or shown on the network) no address is told.

`POST /mail?to=<ADDRESS>` with the body `send <FROM> <PHRASE> <WORD>` (answer
`ok <ID>`) or `take <KEY>` (answer `letters <N>`, then
`<ID> <FROM> <PHRASE> <WORD> <SENT>` a line, and the box is emptied: the game
keeps them). One `Mail` Durable Object per box, named by a salted hash of its
address (the address itself is never stored); the first `take` claims the box
with its key's hash, and only that key can take from it after (403 `key:`).
A box holds 20 letters (409 `full:`), one sender's address may write to one
box 5 times a day (429 `today:`), and a letter is dropped a week after it was
sent, taken or not (an alarm clears a forgotten box). Each request counts in
the relay's day; once the day is 75% used, letters wait until midnight UTC.
A relay without the `MAIL` binding answers 404, and the games say letters
aren't on it.

The game looks at its box a minute into play, every 15 minutes after, and
when the Mailbox SP is opened (at most once a minute). Letters taken are kept
in `letters.txt` until their week is over, or until the player throws one
away. `port/relay/test/mail.mjs` (run by `run_compat.sh`) plays the rules
against a mock of the runtime; the stand-in relay answers `/mail` too.

### The weekend goal

One shared target each weekend for everyone who turns it on (Settings,
Online: **Weekend goal**, off by default): "2,000 Superguards", "250,000
coins". Each week's goal comes from a rotation both the game and the relay
know (the same list in the same order), so the game needs no request to
show it. What the player does that weekend (counted from Paper Cut's own
lifetime stats on the device) is added once a session, never more often.

`GET /goal/<WEEK>` answers `goal <WEEK> <KIND> <TARGET> <TOTAL> <HELPERS>
<OPEN>`; `POST /goal/<WEEK>` with `add <KIND> <N> <TOKEN>` adds and answers
the same line. The token is 16 hex digits the game makes once; the relay
keeps only its salted hash, to count each device once as a helper, and the
address's hash for the limit of 4 adds a day. Adds are taken from Friday
00:00 UTC to the Monday 06:00 UTC after it, for that week's goal and up to
that goal's most for one session. Each add counts in the relay's day; once
the day is 75% used, adds wait until midnight UTC. A week is dropped 30 days
after its first add. A relay without the `GOALS` binding answers 404, and
the game says the goal isn't on it. Helping on a weekend whose goal is met,
or on three weekends, gives a Wardrobe colour set. `port/relay/test/goal.mjs`
(run by `run_compat.sh`) plays the rules against a mock of the runtime.

### Deploying one

On a Cloudflare account on the Workers Free plan (Workers & Pages > Plans):
sign Wrangler in with only what a deploy needs, deploy, sign it out again.

```bash
cd port/relay
npx wrangler login --scopes account:read user:read workers_scripts:write
npx wrangler deploy
npx wrangler logout
```

It prints `https://papercut-relay.<subdomain>.workers.dev` (the subdomain is
the account's, Workers & Pages > Subdomain). The build's address is that with
`wss://`:

```bash
cmake ... -DTTYD_ONLINE_RELAY="wss://papercut-relay.<subdomain>.workers.dev"
```

The free plan's daily requests are the account's, shared by all its Workers:
an account whose other Workers are busy leaves the relay less. Give it a smaller `RELAY_DAY_REQUESTS` then (50000 when the
others need half).

### Testing on this computer

```bash
cd port/relay && npx wrangler dev --port 8787
```

Then games with `TTYD_ONLINE_RELAY=ws://127.0.0.1:8787`, one with
`TTYD_SYNC_HOST_ROOM=<code|new>` and the others `TTYD_SYNC_JOIN_ROOM=<code>`
([STATE_SYNC.md](STATE_SYNC.md) has the rest). `tools/port/sync_test_relay.py`
is a stand-in relay for the tests, and `sh port/relay/test/run_compat.sh`
checks the relay against the one deployed before (0.4.1's), so a deploy
never changes what older Paper Cut releases get.

**The faster route on this computer.** `sync_test_relay.py --turn 127.0.0.1:<PORT>:<USER>:<PASSWORD>[:<SECONDS>]` answers
`turn` with that credential, for a TURN server such as `ice_tool turn`; `--turn-answer no:<WHY>|garbled|slow:<SECONDS>` and
`--turn-stop <SECONDS>[:<WHY>]` make it fail. The Worker itself: `relay_local.mjs ... FAKE_TURN:127.0.0.1:<PORT>:<USER>:<PASSWORD>`
(and `FAKE_TURN_MINT:refuse`, `hang` or `garble`). `port/relay/test/turn.mjs` (in `run_compat.sh`) has every limit,
with a made-up Cloudflare.

## What the player sees of the connection

`port/src/common/online_status_pc.c` (`port/include/port/online_status.h`).
None of it changes what the games send each other.

**Joining, step by step.** A joining game goes through five steps, shown
under the picture while they run ("Joining (2/5): making a secure
connection...") and in the Multiplayer page's status:

1. reaching the online service (the relay's room; by address, the host's
   game at its address);
2. making a secure connection (the room's key; by address there is none);
3. checking you have the same version (the hellos: disc, protocol, mods);
4. getting the host's adventure (its whole progress, in co-op);
5. going into the host's world (this game in the host's room).

A party game, or a room where each player plays their own game, needs only
the first three. While the host is still on the title or its files, the
guest waits in the room ("waiting for the host to choose Play or Party...")
and no step's time runs. Each step has a time of its own (15 seconds for
the first three, 30 for the last two); past it, a window says which step
and what to do, with **Keep waiting** (the step's time again), **Copy
diagnostics** and **Leave the room**. A join that fails says at which step,
with the reason, **Try again**, **Copy diagnostics** and **Back**. The
online service not reached at all keeps its own window ("Can't reach the
online service"). The windows never come up over the Start menu or the
title's pages, which show the same in their status.

Every step goes to the log with its time (`join: step 2 key done in 120 ms
(total 460 ms)`), and the whole timeline once the join is through or ends
(`join: done after 2310 ms (ms per step: relay 340, key 120, ...)`).

**Refusals.** When the other game plays another online protocol, the newer
side's words say who must update, with both builds under them. When it's
this game that's older, the Multiplayer page and the window offer **Check
for updates**: the same check as at start (`port/settings/features/
update_check.cpp`), asked now whatever the setting says; once a newer
release is found, the page opens Settings, General, where **New version**
downloads it. A room's connection also names the protocol (`&p=3`), so a
relay could turn another protocol away before the key; the relay passes it
by today.

**The connection's quality.** Each game measures its round trips to the
players it talks to (a guest: the host; the host: each player), and how
long nothing has come from them. The slowest tenth of the last 10 seconds'
round trips decides: good under 100 ms, fair under 250, poor above, and poor
after 2.5 seconds with nothing; a change holds 2 seconds before it shows.
Online, a small icon (three bars) sits in the picture's top right corner in
the field and in battle: Multiplayer settings, **Connection icon**: Always,
When it's bad (the default: fair, poor or down) or Never. While a guest's
link to its host is down, or a room host's link to the relay, it reads
**Reconnecting...**. A player poor for 10 seconds gets one notice ("<name>'s
connection is unstable.", or "The connection to the host is unstable." for
a guest), and another only after 30 good seconds. The Players page shows
each player's round trip beside good, fair or poor, and whether the room
goes through the relay or by address.

**Copy diagnostics.** Under Multiplayer, Options..., beside a failed or slow join,
in the window, and on the settings page (Multiplayer, Online diagnostics):
a short text for a bug report, put on the clipboard and sent nowhere. It
holds the build, the protocol, the disc, the platform, the room's path and
state, the way each player's messages go (relay, direct), its jitter and how
late they are drawn, a direct connection's round trip, tries and drops (never an
address), each player's round trips, the join's steps and the last 40 online
log lines, with the players' names (P1 to P4) and the room code's secret
half (`****`) left out.

**Online recording.** A small file on the player's own device with how each online
game felt, in numbers only (STATE_SYNC.md). The relay never gets it.

Tests: `$TTYD_JOIN_TIMEOUT_MS` gives every step that time,
`$TTYD_JOIN_PICK=wait|copy|leave|retry|update` chooses in the window a
second after it's up (with `copy`, the text goes to the log as `diag:`
lines), and `$TTYD_SYNC_NO_SNAPSHOT` makes a host that never sends its
progress, so a guest's join stops at step 4.

## Older releases

Paper Cut 0.4.x played online another way (both players in the same game,
in lockstep, with watchers and seats of its own). The relay still serves
them unchanged: their rooms, roles and room list stay as they were, and a
0.4.x room never shows in this release's room list (each lists under its own
version). This release can't join a 0.4.x room, nor the other way round.

## Invite links and the clipboard

`papercut://join/<CODE>` (`papercut://join/K7P2-QX9M`): **Copy invite link**
under Multiplayer, Online..., beside the room code. The game is the link's handler:
on Windows it writes `HKCU\Software\Classes\papercut` when it starts,
pointing at its own exe (the user's keys only; not from test runs with
`TTYD_FAST`); macOS and iOS declare it in `CFBundleURLTypes`, Linux in the
`.desktop` file (`x-scheme-handler/papercut`, `Exec=papercut %u`), Android
in an intent filter (`TtydActivity` hands the whole link on). The link comes
as an argument (Windows, Linux) or SDL's drop event (macOS, iOS, Android)
(`port/settings/features/invite.cpp`); the launcher starts the game on its Multiplayer page, or the
Start menu's in a running game, offers its room. It never joins by itself.

A room code on the clipboard is pasted from the Multiplayer page's keyboard
(**Paste**); the clipboard is read only then, and never sent anywhere.

## Friends (0.7.1)

Two players in a room become friends when both say yes: **Players...**, the
other one, **Add as friend**; the other is asked on a small card, or answers on
the same page. Friends are made between a room's host and a guest, over the
room's sealed link. Each game then keeps a secret only the two of them have
(`friends_private/` in the user folder). There is no account, and the relay
learns nothing of it.

**Play with <friend>** is the Multiplayer page's first row. The secret gives the
two of them a room code of their own, the same every time, that nobody types or
sees. It looks for the friend there; if nobody is there it offers **Open the
room** and **Wait for them**. Before a guest follows a host in that room, both
games prove they hold the secret, so someone else who knows the code gets
nowhere. That room is never listed.

A friend's page has **Mute** and **Remove friend**. A player's page has **Add as
friend**, **Mute** (emotes, arrows, calls and letters), and for the host
**Remove** and **Remove and close**: the room then lets in only those who have
been in it (**New players: Kept out**, on the Players page). None of these tells
the other player. In a room that strangers can find no ask ever puts a card up.

**Come to me**, **Go to them** (a player's page) and **Call everyone** (Players)
bring a player's character beside another one in the same room, at the next calm
moment. The one called is asked first; Mario never moves by a call. One call a
player every 10 seconds, and in a room that strangers can find only **Go to
Mario** works.

## People played with, streamer mode and versions (0.6.0)

**Friends...**, **Played before...** (Multiplayer; in a room under Online...) lists the people this device has
played with in a private room: their name and the room's code, kept in `friends.txt` in the user
folder and nowhere else (no account, nothing sent). For each: **Open your
room again** (a room you hosted, under the same code) or **Join their room**,
**Copy invite link** for that room, **Write a letter...** (a set phrase they
read at the Mailbox SP: "Letters from friends" above), and **Forget**.

**Streamer mode** (Multiplayer, Online..., Online options...) keeps room codes,
addresses and other players' names off the screen: codes and addresses as
dots, names as "Player 2", none over hub walkers. **Copy invite link** stays
under Online..., so inviting never shows the code.

Two games play together when they speak the same online protocol, whatever
their builds: 0.6.0 and 0.6.1 play together while the wire hasn't changed.
When the protocols differ, the refusal says whose update it is and names the
lowest version that plays with the newer game ("Paper Cut 0.5.1 or newer"):
the newer game knows it from its table (`online_social_pc.c`), and since
0.6.0 a game's hello carries it, so an older game can name it too. Every
online refusal and relay note is translated (`tools/port/online_notes.py`
checks them all).

## Not done

- **UPnP**: asking the host's router to open a port, for playing by address.
- Tried between games on one computer, through the local relay and the
  stand-in; not yet between two networks, nor with phones.
