/* "Sync what matters" online play, the game's side (port/include/port/statesync.h;
 * the design and every merge rule: docs/STATE_SYNC.md).
 *
 * Layer 1, a shared world with each player free:
 * - every 3 frames each game sends where its player is (map, position, facing,
 *   pose and model, the partner's too, whether they're in a battle or an
 *   event); in the same room the other player is drawn as a ghost
 *   (statesync_ghost_pc.c), interpolated 100 ms behind their game's clock;
 * - the shared progress (story flags and words, the area's flags, the pouch's
 *   items and badges, coins, Star Pieces, Shine Sprites, Mario's level and
 *   the partners) is compared with a copy each frame (the "shadow"); what
 *   changed goes to the other game as a reliable message and is applied
 *   there (and to its shadow, so it isn't sent back);
 * - a new session (a join, mid-game: nothing starts again) first merges the
 *   whole progress both ways (union of flags, the higher of each word, the
 *   more of each item, ...), so the two end up with the same.
 * Layers 2-4 are in statesync_room_pc.c and statesync_battle_pc.c. */
#include "port/bg_write.h"
#include "port/file_in_play.h"
#include "port/mem_guard.h" /* (portMemGuardQuit: the Aurora backend's) */
#include "port/qol.h"
#include "port/labs.h"
#include "port/seen_touch.h"
#include "port/save_words.h" /* (a file's own words: fileWord) */
#include "port/luigi_challenge.h"
#include "port/open_world.h" /* (a file's kind: fileKind) */
#include "port/battlex.h" /* (the port's own item ids: a peer's items checked) */
#include "port/badge_builder.h" /* (the combined badges: each game's own) */
#include "data/item_data.h"
#include "data/mapdata.h"
#include "driver/animdrv.h"
#include "driver/camdrv.h" /* (the follow lines: the camera, statesync_follow_pc.inc) */
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "eff/eff_recovery.h"
#include "evt/evt_badgeshop.h"  /* (the old host's shops and parlor, as a guest takes its room) */
#include "evt/evt_story.h"
#include "evt/evt_yuugijou.h"
#include "manager/cardmgr.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party/party_yoshi.h"
#include "statuswindow.h"
#include "system.h"
#include "mario/mario_sbr.h"
#include "party.h"
#include "port/brothers.h"
#include "port/cosmetics.h"
#include "port/costume.h"
#include "port/notes.h" /* portMarioAThing */
#include "port/player_menu.h"
#include "port/remake_maps.h" /* (portRemakeSideFloor) */
#include "port/gameplus.h"
#include "port/luigi.h"
#include "port/online.h"
#include "port/cardsave_pc.h"
#include "port/ping.h"
#include "port/players.h"
#include "port/platform.h"
#include "port/pm64.h"
#include "port/spm.h" /* the host's Pixls worn, to its co-op guests (statesync_coop_pc.inc) */
#include "port/members.h"
#include "port/look_hp.h" /* a co-op guest's item on a partner: its own HP (statesync_coop_pc.inc) */
#include "port/settings.h"
#include "port/statesync.h"
#include "port/online_line.h"
#include "port/online_wire.h"
#include "port/online_switch.h"
#include "port/gameplay.h"
#include "port/toggles.h"
#include "port/mario_lead.h"
#include "mario/mario_hit.h"
#include "mario/mario_motion.h"
#include "mario/mario_cam.h"
#include "mot/mot_roll.h"
#include "mot/mot_slit.h"
#include "port/mario_lead_core.h"
#include "port/friends.h"
#include "port/calls.h"
#include "port/field_ask.h"
#include "port/net_feel.h"
#include "port/online_switch.h"
#include "port/online_turn.h"
#include "port/net_smooth.h" /* (how far behind the others are drawn) */
#include "port/online_direct.h"
#include "port/lan_find.h" /* (0.6.0: find games on your network) */
#include "port/together.h" /* (the picks: the dungeon master's is played together) */
#include "port/progress_share.h" /* (whose progress crosses: progressCrosses) */
#include "port/online_end.h"
#include "port/online_social.h"
#include "port/screen_live.h"
#include "port/spectate.h"
#include "port/online_fail.h"
#include "port/online_status.h"
#include "port/online_labs.h"
#include "port/mode_lending.h"
#include "port/playmodes.h"
#include "port/tr.h"
#include "win/win_main.h"
#include <dolphin/pad.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(PORT_MODS) || defined(PORT_MODE_HOLDS_TEST)
#include "port/lua_mods.h"
#endif
#ifdef TTYD_BACKEND_AURORA
#include "port/online_menu.h"
#endif
#if defined(TTYD_BACKEND_AURORA) || defined(PORT_MODE_HOLDS_TEST) /* (a test plays the modes itself) */
#include "port/raid.h"
#include "port/versus.h"
/* a raid boss under way: its lent loadout isn't anyone's progress (statesync_modes_pc.inc) */
#define raidHold() portRaidActive()
#define raidWeekTaken(week) portRaidWeekTaken(week)
/* a versus fight, from its start to the field again: its lent loadouts and the ring's own words aren't
   anyone's progress (versus_aurora.c puts the file's back) */
#define versusHold() portVersusBusy()
/* any other mode's lent pouch (a boss rush's or refight's loadout, a puzzle's, the dojo's: the one check,
   port/include/port/mode_lending.h; their ends put the file's pouch back): not anyone's progress either (its
   level, boots and hammer, partners and items went out as gains a peer kept) */
#define lentHold() ((portModeLending() & PORT_LEND_POUCH) != 0 && !raidHold() && !versusHold())
/* 0.6.0: a Lua party mode that keeps each player's own (party.mode's apart: a coin rush's coins are each
   player's score, never anyone's progress; port/mods/lua_host.cpp) */
#define luaHold() portLuaPartyHolds()
/* any: the progress held */
#define modeHold() (raidHold() || versusHold() || lentHold() || luaHold())
/* a roguelike versus run or race (rogue_net_aurora.c): each player their own run, nobody following */
#include "port/rogue.h"
#define rogueApartHold() portRogueNetApart()
/* the party modes alone: playing together stops for these (a boss rush stays together, and so does a
   roguelike run together: its guests follow the host's floors) */
#define partyModeHold() (raidHold() || versusHold() || rogueApartHold() || luaHold())
#else
#define raidHold() 0
#define raidWeekTaken(week) ((void)(week))
#define versusHold() 0
#define lentHold() 0
#define luaHold() 0
#define modeHold() 0
#define partyModeHold() 0
#endif

#define SEND_EVERY 3
#define INTERP_MAX_MS 400 /* the most a ghost is drawn behind its game past the way there (port/net_smooth.h) */
static int sHeldAgainst; /* a new word is being held against where they're drawn (easeBodies, gotOwn) */
#define STOOD_SAY_MS 250u /* a step of a frame this long is said in the log */
#define PLACES_APART_MS 120 /* two places this close: the character was on its way between them (gotPlayer) */
/* A room on the relay (statesync_net_pc.c "a room's batches"): a place unchanged since the last isn't sent
   again for PLAYER_SAME_MS (the others take a player not heard from for 2 s as away), and to a game in no
   other player's room one goes every PLAYER_AWAY_EVERY frames; a changed state at once (the next 3 frames) */
#define PLAYER_SAME_MS 500
#define PLAYER_SAME_COOP_MS 250 /* playing together (the host's every frame otherwise) */
/* Light places (0.7.0): a still place again waits twice as long each time it goes unchanged, up to a cap: with a
   0.6.0 game in the room, PLAYER_SAME_MS as before (its away is AWAY_MS) and, playing together (every batch at the
   next 3 frames), PLAYER_SAME_COOP_MAX_MS; when every game in the room is light (each says PLAYER_CAP_LIGHT, the
   host says the whole room is: PlayerMsg.roomLight), LIGHT_SAME_MS, and each says its cap (PlayerMsg.sameMs): the
   others take it as away only past that and AWAY_LIGHT_MARGIN_MS more. A paused game's or a watcher's still place
   waits the cap from the first */
#define PLAYER_SAME_COOP_MAX_MS 750
#define LIGHT_SAME_MS 3000
#define AWAY_LIGHT_MARGIN_MS 3000
#define PLAYER_CAP_LIGHT 1 /* PlayerMsg.caps: this game takes light places and a light link (ssNetLight) */
/* Places between places (the next release): a moving player's place isn't sent while the others' games, carrying
   it on from the last places sent (drFrom, placeSpan: on in a straight line at the same pace, the same look), draw it
   within DR_EPS of where it is; it goes once they wouldn't (a turn, a stop, a jump: the last place that still fitted
   first, so the line ends where the player turned), at DR_BASE_MS after one sent close behind another (so the next
   line is carried on from places far enough apart to measure the pace well) and at DR_MAX_MS at the latest. Walking
   straight, a place every half second instead of every 3 frames (every frame playing together); the ghost is drawn
   as late as before (what it is drawn from just comes less often). Only when every game in the room
   carries places on (PLAYER_CAP_DR; the host says the room does: PlayerMsg.roomLight's ROOM_DR); any game carries
   on a place it has no newer one of, DR_CARRY_MS at most */
#define PLAYER_CAP_DR 2
#define PLAYER_CAP_RANKS 8 /* PlayerMsg.caps: its stats have each partner's own rank (ownRanks; 0.7.1) */
#define PLAYER_CAP_ARENAS 4 /* PlayerMsg.caps: this game has the card duels' stages (port/cards_arena.h) */
#define PLAYER_CAP_ROUNDS 16 /* PlayerMsg.caps: it knows a Bingo round's own room, and takes a card told late (1.0) */
#define ROOM_DR 2
#define DR_EPS 4.0f
#define DR_DIR_EPS 3.0f
#define DR_BASE_MS 90
#define DR_MAX_MS 500
#define DR_CARRY_MS 750
/* A place says by itself who stands: how long each body has been where it is and looked that way (PlayerMsg.stands,
   standsHelper, OwnMsg.stands; standsFor makes them, standT reads them). Whoever takes it carries no one on who stands,
   whatever it had of them before: a silence that covered a stop left an old walking place and one still place, and the
   others drew the player running on. A game that doesn't say it (0) is carried on as before, one that doesn't know it
   takes the byte for nothing (it was 0) */
#define STANDS_MOST 15        /* frames, each of the two; a byte: the place's + 16 * the direction's */
#define STANDS_EPS 0.1f       /* no further from the spot than this (units) ... */
#define STANDS_DIR_EPS 0.5f   /* ... nor turned by more */
#define STANDS_BREAK_MS 500u  /* seen again only after longer than this: nothing is known of what was in between */
#define DIRECT_EVERY 2u /* every link direct (UDP, no relay to spare): a moving one every 2 frames, carried on or
                           not, so one lost on the way costs next to nothing */
/* A changed look or state (a pose, a model, a partner out, a map...) goes at once and again every
   LOOK_REPEAT_GAP_MS for LOOK_REPEAT_MS, whatever the still and carried-on waits above would hold: those messages
   are unreliable (the latest wins, and on a direct link or a link that dropped one is lost), and one lost left the
   others drawing the old pose until the next change or the still wait's end, seconds on a light room (the host saw
   a guest's character slide in one pose) */
#define LOOK_REPEAT_MS 450
#define LOOK_REPEAT_GAP_MS 140
/* Where a movement ends the sender goes quiet: with its last place lost the others carry the player on until the next still
   one, a quarter of a second or more. So on a line that can lose it (UDP, ssNetOnlyDirect) it goes again END_AGAIN times,
   END_AGAIN_MS(0, 1...) after the one before: a place that says who stands (STANDS_MOST) alone, one carried on from (one word
   for all, or a guest's passed on by the host) with the one its line begins at. These only make the wait short: whenever the
   line is back, the first word of a still player is enough. The relay's stream loses nothing and gets none of these. A line
   that changed its way may have lost whatever went before: counted as nothing there (wayTo) */
#define END_AGAIN 3
#define END_AGAIN_MS(n) (40u * ((n) < 2 ? 1u : (unsigned)(n)))
#define PASS_QUIET_MS 45u /* the host: a guest not heard from this long has said its last for now (passFrame) */
#define PASS_SAME_MS 480u /* ... and one standing where it stood goes on to the relay's players no more often */
#define PLAYER_AWAY_EVERY 15
/* a room's pace to each player (ssNetPace): the frames its places and lists may wait for the next batch */
#define PACE_HERE 6       /* a player in the same room as another: 100 ms (ghosts drawn interpolated) */
#define PACE_AWAY 30      /* in no other player's room, or in a battle: 500 ms (only the state matters) */
#define PACE_TO_WATCHER 15 /* the host's to a watcher (it sends nothing that matters back) */
#define PACE_WATCHING 45  /* a watcher's own (its place is never drawn) */
/* the same on a light link (ssNetLightLink): the host's to a watcher every 333 ms (its ghosts still drawn within
   INTERP_MAX_MS), a watcher's own once a second */
#define PACE_TO_WATCHER_LIGHT 20
#define PACE_WATCHING_LIGHT 60
#define SAMPLES 32
#define OTHER_EASES 5 /* a player's bodies drawn: the player, the partner, Luigi, the follower, the companion */
#define IDS 1024
#define LISTS 4

enum { L_KEY, L_HELD, L_STORED, L_BADGE };

typedef struct PlayerMsg {
    uint32_t ms;
    char map[16];
    int32_t seq;
    uint8_t inBattle, keysOff, owns, hasPartner;
    uint32_t roomFrames;
    float x, y, z, dir;
    char model[24];
    char anim[32];
    int32_t partner;
    float px, py, pz, pdir;
    char pmodel[24];
    char panim[32];
    int32_t playAs; /* their Play as pick (portPlayAs): their ghost is drawn as it */
    int32_t player; /* their player number (1 the host, 2..4 the guests) */
    int32_t watch;  /* they watch (a watcher: no ghost, no room, no progress of theirs) */
    uint32_t battleId; /* the shared battle they're player 1 of (a game in the room may join it), 0 */
    char name[SS_NAME]; /* their player's name (untrusted: cleaned as it comes, cleanName) */
    char lua[24];       /* their Lua mods' hash (port/include/port/lua_mods.h), "" none */
    int32_t costume;    /* their costume (portCostumeCurrent: 0 none), worn by their ghost */
    uint8_t hasLuigi;   /* Brothers mode's Luigi is in their field: drawn beside their ghost */
    uint8_t stands[3];  /* (0.7.1, 0 before) how long they, their partner and Luigi have stood (STANDS_MOST), 0 not said */
    float lx, ly, lz, ldir;
    char lmodel[24];
    char lanim[32];
    int32_t modeFloor; /* the Pit's or the Paper Tower's floor they stand on (myModeFloor), 0 none */
    int32_t pm64;      /* the Paper Mario 64 partner in their partner's place (port/pm64.h), 0 none */
    int32_t travel;    /* their own fast travel setting (port/include/port/fast_travel.h): everyone's on lets
                          anyone travel */
    uint8_t coop;      /* a co-op guest (follows the host's world: no ghost of its own, statesync_coop_pc.inc) */
    uint8_t hasHelper[2];
    uint8_t paused; /* the host's Start menu is up (its world stands still): a guest's "Paused by" card */
    float hx[2], hy[2], hz[2], hdir[2]; /* the follower and the companion (players 3 and 4's) */
    char hmodel[2][24];
    char hanim[2][32];
    uint8_t card[PORT_PLAYER_MENU_CARD]; /* their player's card (port/player_menu.h), drawn at their place */
    /* the host's, seats 2-4: each guest's own character (statesync_coop_pc.inc "the guest's own character"):
       the epoch its guest's word must carry, the host holding it now, the character taken by its player */
    uint32_t seatEpoch[3];
    uint8_t seatHeld[3], seatFree[3];
    uint8_t standsHelper[2]; /* (0.7.1, 0 before) as stands, the follower's and the companion's */
    /* the host's: each player number's session (by number - 1), counted up at each new session the host has
       with that number's game: a guest forgets what it had of another guest when it changes (a new player in
       that number, whose clock is another device's) */
    uint32_t sessEpoch[SS_PLAYERS];
    /* (0.6.0, at the end: an older game's message is shorter, PLAYER_MIN; an older game takes this one, as it
       checks only that a message is at least its own size) the Playbill's title worn by its player: the title's
       id ("title.critic", "rank.rogue"), never its text: each game names it in its own language; "" none */
    char title[SS_NAME];
    /* (0.7.0, at the end as the title: light places, PLAYER_CAP_LIGHT above) what this game takes (caps), the
       host's: every game linked to it takes them (its guests' still places may wait LIGHT_SAME_MS too), and the
       longest this game's still place waits now (0: an older game's, PLAYER_SAME_MS) */
    uint8_t caps, roomLight;
    uint16_t sameMs;
    /* (0.7.0, at the end as well) the house door this game's room shows from inside (portStateSyncDoorInside), 0
       none: the host's, shown so in its co-op guests' games (coopDoorFrame); an older game's: none */
    uint32_t door;
    /* (0.7.0, at the end) where that door is in the room's own data, and that data's size (portStateSyncDoorWhere):
       a guest's game whose own scripts never reached the door finds it there (0: nowhere; an older game's: none) */
    uint32_t doorAt, doorRel;
    /* (0.7.1, at the end, the host's: sent only to a game that takes some ability, playerSend; any other gets PLAYER_070
       bytes) what every game in the room takes (SS_ABIL_*): a guest sees only the host's hello */
    uint32_t roomAbil;
    /* the host's word on the Mario its guest leads (SS_ABIL_MARIO, statesync_mario_pc.inc) */
    uint32_t marioEpoch;  /* counts up at each hold */
    uint32_t marioPad;    /* the guest's controller frame the host's Mario has played (every frame another: playerSame) */
    uint8_t marioHeld;    /* 0 free, else why held (AR_*) */
    uint8_t marioMotion;  /* the host's Mario's move */
    uint8_t marioActSeq;  /* the newest act dealt with */
    uint8_t marioActWhy;  /* 0 done, else the refusal (AR_*) */
    uint16_t marioRun;    /* the host's run speed in percent, 0 not said */
    uint16_t marioGroups; /* the groups the host has on (MARIO_G_*) */
    uint32_t marioGround; /* a hash of what the host's Mario stands on */
    uint32_t spareM;      /* 0 */
} PlayerMsg;
/* PlayerMsg.hasPartner: their partner is out (1), and walks unseen in their game (2: Brothers mode's Luigi in its
   place, brothers.h portBrothersPartnerUnseen); an older game reads any of it as out */
#define PARTNER_HERE 1
#define PARTNER_UNSEEN 2
/* the shortest PLAYER message taken: an older game's, without the fields added at the end since */
#define PLAYER_MIN offsetof(PlayerMsg, title)
/* 0.7.0's whole one */
#define PLAYER_070 offsetof(PlayerMsg, roomAbil)

typedef struct Stats {
    int16_t level, baseMaxHP, baseMaxFP, maximumBP, starPoints, maximumSP, rank;
    uint16_t starPowers;
    int8_t jump, hammer;
    uint16_t partyFlags[8];
    int16_t partyHPLevel[8], partyAttack[8], partyTech[8], partyBaseMaxHP[8];
} Stats;

typedef struct Progress {
    uint32_t gswf[0x100];
    uint8_t gsw[0x800];
    int32_t gsw0;
    char area[4];
    uint32_t lswf[0x10];
    uint8_t lsw[0x400];
    uint8_t count[LISTS][IDS];
    int16_t coins, starPieces, shines;
    Stats stats;
} Progress;

/* another player, as their PLAYER messages say (straight from them, or the host's forwarded) */
typedef struct Other {
    PlayerMsg s[SAMPLES];
    unsigned long long at[SAMPLES]; /* when each came, our clock */
    int count, head;
    unsigned long long lastAt; /* the newest's arrival (a player not heard from for a while is away) */
    unsigned sameMs; /* their PlayerMsg.sameMs: the longest their still place waits (awayMs) */
    int roomLight;   /* the host's PlayerMsg.roomLight */
    uint32_t roomAbil; /* the host's PlayerMsg.roomAbil */
    int caps;        /* their PlayerMsg.caps */
    SsPeer info;
    int ghostShown;
    char name[SS_NAME]; /* cleaned */
    char lua[24];
    char title[SS_NAME]; /* their PlayerMsg.title, cleaned (titleClean) */
    int travel; /* their PlayerMsg.travel */
    PortNetSmooth smooth;     /* how far behind their clock their ghost is drawn (port/net_smooth.h) */
    PortNetEase ease[OTHER_EASES]; /* a late word's corrections of where they are drawn: the player, the partner,
                                      Luigi, the follower, the companion */
    int rosterIn; /* the host's roster has them in the room (their name known before their first word) */
    int renewed;  /* a new session in their number: the next word taken is logged */
    /* the partners' flags as their last stats or whole progress had them (partyKnown: any yet; peerParty): what
       changed since is their change */
    uint16_t partyFlags[8];
    int partyKnown;
    unsigned friends; /* the places a friend has in their game, as their last whole progress said (ownRanks): a game
                         without PLAYER_CAP_RANKS sends the friend's rank as the partner's */
    int challengeBp; /* the BP of theirs that is Luigi's challenge's, when their game sends it whole (challengeIn) */
    int titleFile;   /* what they play is the title's no-save file (titleProgress: an older game's, 1.0 sends none), */
    int titleAnew;   /* ... until their next whole progress, if that is another (they were on their title since) */
    uint64_t titleRun; /* ... in that run of their game (ssNetSessionOf) */
    int older;    /* their last whole progress said nothing of whose file it is: a 0.7.1 game's */
    int replay;   /* ... which plays a chapter again (REPLAY_*, replayLook) */
    unsigned long long replayEnd; /* ... and when that was over */
    /* their room loaded again under the same name (a fall's way back in, Bowser's next try): counted, the host's
       followed by its guests (coopFollowFrame) */
    char loadingFrom[16];
    unsigned reloads;
} Other;
enum { REPLAY_NONE, REPLAY_ON, REPLAY_OVER }; /* (over: what is put back at its end is still on its way) */

#define AWAY_MS 2000
/* a player not heard from this long is away: AWAY_MS, longer when they said their still place waits longer */
/* a PlayerMsg.sameMs as it came off the network, held to what a game ever says (LIGHT_SAME_MS): a larger one
   (65535 from a damaged or foreign message) kept a gone player's ghost standing for over a minute */
static unsigned sameMsCapped(unsigned sameMs) {
    return sameMs > LIGHT_SAME_MS ? LIGHT_SAME_MS : sameMs;
}

static unsigned long long awayFor(unsigned sameMs) {
    sameMs = sameMsCapped(sameMs);
    return sameMs > PLAYER_SAME_COOP_MAX_MS ? (unsigned long long)sameMs + AWAY_LIGHT_MARGIN_MS : AWAY_MS;
}
static int sLastPause; /* a test's: this game's pauses from now on are its last (portStateSyncMarkLastPause) */
static int sTestPause; /* a test's: this game reads as paused (portStateSyncTestPause: Peach's interludes have no
                          Start menu, a test's last pause there) */
/* a follow-warp after the host (a watcher's, a co-op guest's) tried again this often while this game, settled in
   the field, is still in another room */
#define FOLLOW_RETRY_FRAMES 300

static struct {
    int on, checked;
    unsigned frame;
    int seq, lastSeq;
    int baseline; /* the shadow holds this game's progress */
    unsigned snapOwed; /* whole progresses asked for while a mode held it (bit p: player p; bit 0: everyone):
                          sent once it's over (a lent loadout isn't progress: pm64x_online_versus) */
    Progress shadow;
    Progress scratch;
    Other pl[SS_PLAYERS + 1]; /* by player number (1..4; this game's own unused) */
    int battlePeer;           /* the player a shared battle or scene is with (statesync_battle_pc.c) */
    int except;               /* sendDiffs: a player not to send to (0 none) */
    char map[16];
    unsigned roomFrames;
    int owns;
    unsigned logEvery;
    unsigned merges, applied, sentOps;
    int watch;           /* this game watches: it follows the host, its own Mario hidden */
    int pitFloor;        /* GSW_JON_FLOOR as this room was entered (the Pit's rooms repeat their maps) */
    int pitHost;         /* the host's floor this game last went to (pitFloorTake), 0 none, ... */
    unsigned pitReloads; /* ... and how often their room had loaded again by then */
    int pitSeq;          /* the sequence last frame, for pitFloor */
    char watchWarp[16];  /* the room it last went to after the host */
    unsigned watchWarpAt; /* the frame it went (a follow that didn't take is tried again) */
    unsigned watchNotice; /* the notice last said (frame) */
    uint32_t sessEpoch[SS_PLAYERS + 1]; /* the host: each number's session count; a guest: the host's, as last heard */
    int frameEnded;       /* portStateSyncFrameEnd ran for this frame */
    unsigned long long rosterHash; /* the host: the roster as last sent to everyone */
    unsigned progressDrifts; /* the host's progress and this guest's apart at two digests in a row (healed) */
    int16_t paidPieces;      /* Star Pieces a mode paid into this file while the progress was held (portStateSyncPaid) */
    int16_t paidCoins;       /* ... and coins, where the others' games didn't pay the same */
    /* the week's Star Piece of a raid (weekPiece...): */
    int16_t pieceWeek;       /* the week (+ 1) whose piece this file has since the last raid began, its own or another's */
    int16_t pieceOwed;       /* a guest of an older host: the piece paid here, till the host's counts show if it has it too */
    int16_t pieceAsked;      /* ... those counts without it so far */
} G;

static const SsPeer kNobody;
static int sCountsAbs; /* the host: its counts to the guests at the frame's end */
static unsigned sHostGen; /* a guest: its sessions with the host, counted (a fresh one each) */
static unsigned sRelGen;  /* the session the reliable message being taken now came in (a queued one: its own) */
static int sRelFloor;     /* the floor its sender stood on as it came (a queued one: its own; ssFloorOf) */
/* a guest: the host's last absolute counts taken (SS_R_COUNTS_ABS): their session and sequence */
static unsigned sAbsGen;
static uint32_t sAbsSeq;
static int sAbsAny;
static uint32_t sAbsOut; /* the host: its absolute counts' sequence */
static unsigned sStoryQuietUntil; /* a co-op guest: its story changes not sent until this frame (ssProgressQuiet) */
/* a co-op guest whose script went past a fight left to the host (ssProgressQuiet): 1 the host's fight not seen yet,
   2 seen under way; its story after it is its script's guess (a win), the host's whole progress taken once the
   host's fight is over (coopDigest) */
static int sFightSkipped;
static unsigned sFightSkippedAt;
/* another area's own words (LSWF/LSW) that came while this game was elsewhere: one area's, the latest, held to
   be taken when this game comes into that area, after its reset (swReInit), if within AREA_HELD_FRAMES. A player
   ahead into an area changes its words there before the others arrive; dropped, the host came in without them
   (s51-026: a guest's LSW(1) 1 in nok_01, the host's 0, an area DRIFT) */
/* each player's link mark (ssNetRelMark) after this game's last progress change sent (diffOut) */
static unsigned sProgressMark[SS_PLAYERS + 1];
/* the players whose session resumed (the link back after a drop or the relay's restart) with this game's progress
   still to merge again both ways (bit p: player p; resumeMergeFrame) */
static unsigned sResumeMerge;
/* a guest just in the room: the frame its own whole progress goes to the host at the latest (joinProgressFrame), 0 none */
static unsigned sJoinProgress;
#define JOIN_PICK_FRAMES 60
#define AREA_HELD_FRAMES 3600
static struct {
    char area[4];
    unsigned at;
    int any;
    uint8_t lsw[0x400], lswHas[0x400 / 8];
    uint32_t set[0x10], clr[0x10];
} sAreaHeld;

void ssProgressQuiet(unsigned frames) {
    if (portStateSyncCoopGuest()) {
        sStoryQuietUntil = G.frame + frames;
        sFightSkipped = 1;
        sFightSkippedAt = G.frame;
    }
}

/* the last place this game sent in a room, and the one made since but held back as the same (playerOut): to
   everyone alike ([0]), or with each player at the pace of their own line (PORT_ONL_PACE) one for each ([player]) */
typedef struct PlaceOut {
    PlayerMsg sent, held;
    PlayerMsg full[2]; /* the last sent whole, and the one before it (placeSend) */
    PlayerMsg went[PORT_NET_CARRY_BACK]; /* the last ones sent, sent the newest: the others carry it on from one of them
                                            (drFrom, as theirs does) */
    int wentAt, wentN;
    int way; /* the way they went (wayTo) */
    int again; /* the end of a movement repeated this many times (END_AGAIN), the last at againMs */
    unsigned long long againMs;
    int haveSent, heldSame;
    unsigned sentFrame;
    unsigned long long sentMs;
    int sameSteps; /* the still place sent unchanged this many times in a row (its wait doubling: sameWaitMs) */
    unsigned long long lookMs; /* when its look or state last changed (0 not lately): LOOK_REPEAT_MS */
    unsigned said[2]; /* (the log's) sent whole, as its places alone */
} PlaceOut;
static PlaceOut sPO[SS_PLAYERS + 1];
/* the host: a guest's places as passed on to another player ([whose - 2][to - 2]) */
typedef struct PassOut {
    PlayerMsg went[PORT_NET_CARRY_BACK]; /* a ring by their clocks, as that player's game has them (ringPut) */
    int head, count;
    int way, again; /* as PlaceOut's */
    unsigned long long at; /* when the last went, or went again */
    int still;     /* the last was kept back: they stood where they had stood (PASS_SAME_MS); goes first when they set off */
    PlayerMsg stood;
} PassOut;
static PassOut sPass[SS_PLAYERS - 1][SS_PLAYERS - 1];

/* Playing together (statesync_coop_pc.inc, included below) */
static void coopSession(int player, int fresh);
static void coopRel(int from, const uint8_t* p, size_t n);
static void coopSaveRel(int from, const uint8_t* p, size_t n);
static void gotPad(int from, const uint8_t* p, size_t n);
static void takeSnapshot(const Progress* r);
static void coopFillHelpers(PlayerMsg* m);
static void coopApplyPad(PADStatus* pads);
static void coopLeave(void);
static void coopDigest(int parts, const char* what);
/* the host's world (statesync_world_pc.inc, included below) */
static int worldHost(void);
static int worldGuest(void);
static int worldMirrorHeld(void);
static void worldOut(void);
static void worldSnapshot(int to);
static void worldHello(void);
static void worldPinFrame(void);
static void worldRel(const uint8_t* p, size_t n);
static void worldSnapRel(const uint8_t* p, size_t n);
static void worldHaveRel(int from, const uint8_t* p, size_t n);
static int worldRefuse(int from, int type);
/* whose progress crosses: the one rule (port/progress_share.h; statesync_world_pc.inc) */
static int progressCrosses(int p);
static int progressAny(void);
static void progressOut(int to, int type, const void* p, size_t n);
static int progressTaken(int from, int type, const uint8_t* p, size_t n);
static int relCrosses(int from, int type, const uint8_t* p, size_t n);
static void worldHoldsClear(int player);
static void watcherTakes(void);
int portTitleTempFile(void); /* title_menu_aurora.c (headless.c: 0): the title's file for the modes, never saved */
int portChapterActive(void); /* chapters_aurora.c (headless.c: 0): a chapter is played again on this file */
static void worldStatus(char* out, size_t cap);
static void worldReset(void);
static int sFlushing; /* (below: a message taken from those kept for after a battle) */
/* 0.7.1's messages and parts (statesync_wire_pc.inc, statesync_mario_pc.inc, included below) */
static void wireRel(int from, int type, const uint8_t* p, size_t n);
static int wireOneLink(int type);
static void wireSession(int player, int fresh);
/* (statesync_feel_pc.inc: what the recorder of how it feels is told) */
static void feelPlayerIn(int from, const PlayerMsg* m);
static void feelPlayerFit(int from, int body, float dx, float dy, float dz);
static void feelOwnIn(int from, int s);
static void feelCorrect(int id, float units);
static void feelSessionLost(void);
static void feelReset(void);
static void feelFrame(void);
static void feelFrameEnd(void);
static uint32_t roomAbilNow(void);
static void playerSend(int to, const PlayerMsg* m, int now);
static int placeSend(PlaceOut* O, int to, const PlayerMsg* m);
static void placeWhole(PlaceOut* O, const PlayerMsg* m);
static unsigned sPlaces[3]; /* (the log's) SS_MSG_PLACE sent, come, let go */
static int placeFrom(PlayerMsg* m, const PlayerMsg* full, const uint8_t* p, size_t n);
static void gotMario(int from, const uint8_t* p, size_t n);
static void coopMarioWordCheck(int from, PlayerMsg* m);
static void gotOwnPlace(int from, const PlaceHead* h, const uint8_t* p, size_t n);
static void coopMarioFill(PlayerMsg* m);
/* no throw-backs, calm short drops (statesync_hold_pc.inc, included below) */
static int holdOn(void);
static int seatGrace(int p);
static int seatJustBack(int p);
static int guestGrace(void);
static int coopLinkKept(void);
static void holdHostFrame(void);
static void holdSession(int player, int fresh);
static void holdLeft(int player);
static void holdGuestFrame(void);
static void holdOutBegin(int s, const PartyEntry* party);
static int holdOutNow(int s, const PartyEntry* party);
static int holdOutEnded(int s);
static void holdReset(void);
static void holdStand(void);
/* a guest's own Mario leading (statesync_mario_pc.inc) */
static int marioLeadsNow(void);
static int marioLeadWaits(void);
static int marioDrawnHere(void);
static void marioLeadDrawn(float out[3]);
static void marioLeadPlace(const PortMarioPlace* to);
static void marioHostFrame(void);
struct PadRec;
static void marioHostGotPad(int from, uint32_t frame, const struct PadRec* rec, int n);
static int32_t sOwnCostume; /* the costume this game last said it wears (sendPlayer) */
static int marioHostPad(PADStatus* pad, int q);
static void marioHostStrip(PADStatus* pad);
static void marioDrawnBegin(void);
static void marioDrawnEnd(void);
static void marioOwnLook(SsGhostPose* me);
static unsigned long long holdWaitMs(void);
static int coopTogether(void);
static int coopGuestRole(void); /* (a guest playing together, linked this moment or not) */
static int coopPickHeard(void);
static void ndHostSent(void);          /* the delay log (statesync_coop_pc.inc) */
static void gotOwn(int from, const uint8_t* p, size_t n);
static void coopOwnFill(PlayerMsg* m);
static void coopOwnSend(void);
static void coopOwnFrame(void);
static void coopActRel(int from, const uint8_t* p, size_t n); /* the guests' field actions */
static void coopPingRel(int from, const uint8_t* p, size_t n); /* the players' pings (ping_pc.c) */
static void coopActFrame(void);
/* the guest's auto resync (statesync_resync_pc.inc, included below); C_RESYNC's v[0] for one */
#define RESYNC_FULL 1
#define RESYNC_BLEND_FRAMES 10 /* the guest: its character's way to the host's place after one (no pop) */
static void resyncAuto(const char* why);
static void resyncWorldMismatch(void);
static void resyncWorldTaken(void);
static int resyncSnapDropped(void);
static void resyncProgressAsked(const char* what);
static void resyncSession(int player, int fresh);
static int resyncHostTake(int from);
static void resyncHostRest(int from);
static int resyncBlendNow(void);
static void resyncFrame(void);
static int coopSendsEveryFrame(void);
static void ndGuestFrame(int afterDraw);
static void resumeWrite(int now); /* the session's file (below, "a session resumed") */
static void coopAwayForget(int player);
static void lifecycleTest(void);

/* player p plays with this game now: linked (directly, or through the host), heard from lately */
static int present(int p) {
    if (p < 1 || p > SS_PLAYERS || p == ssNetMe() || !G.pl[p].info.valid ||
        ssNetMs() - G.pl[p].lastAt > awayFor(G.pl[p].sameMs)) {
        return 0;
    }
    return ssNetIsHost() || p == 1 ? ssNetLinked(p) : ssNetLinked(1);
}

/* player p in this game's room, in the field */
static int myModeFloor(void);
static int floorSame(int a, int b); /* statesync_modes_pc.inc */

static int hereIn(int p) {
    return present(p) && G.pl[p].info.seq == SEQ_GAME && G.seq == SEQ_GAME &&
           !strcmp(G.pl[p].info.map, gp->currentMapName) && floorSame(G.pl[p].info.modeFloor, myModeFloor());
}

/* The floor a player stands on where one map is the room of many (the Pit, the tower, a run: myModeFloor), 0 anywhere
   else. Who watches is where the host is: the floor in their own file is nobody's */
int ssFloorOf(int p) {
    if (p == ssNetMe() ? G.watch : p >= 1 && p <= SS_PLAYERS && G.pl[p].info.watch) {
        p = 1;
    }
    return p == ssNetMe() ? myModeFloor() : p >= 1 && p <= SS_PLAYERS ? G.pl[p].info.modeFloor : 0;
}

int ssRelFloor(void) {
    return sRelFloor;
}

/* that floor isn't this player's: what happens there isn't in this game's room, though the map has the same name (floors
   1 to 9 of the Pit are all jon_00, their one enemy always of one name). Playing together there is one world, the host's:
   a guest's own file has another floor in it */
int ssFloorApart(int floor) {
    const int mine = ssFloorOf(ssNetMe());
    return mine != 0 && !floorSame(floor, mine) && !coopTogether();
}

/* the ghost slots' order: the other players by number */
static int otherIndex(int p) {
    const int me = ssNetMe();
    const int i = me != 0 && p > me ? p - 2 : p - 1;
    return i >= 0 && i < SS_PLAYERS - 1 ? i : -1;
}

static void area(const char* map, char out[4]) {
    memset(out, 0, 4);
    memcpy(out, map, 3);
}

/* ---- the pouch's lists, as counts per id ---- */

static int16_t* listOf(PouchData* pd, int l, int* cap) {
    switch (l) {
        case L_KEY:
            *cap = MAX_KEY_ITEMS;
            return pd->keyItems;
        case L_HELD:
            *cap = MAX_HELD_ITEMS;
            return pd->heldItems;
        case L_STORED:
            *cap = MAX_STORED_ITEMS;
            return pd->storedItems;
        default:
            *cap = MAX_BADGES;
            return pd->badges;
    }
}

/* a friend worn on a partner's place (Paper Mario 64's, a Pixl, one of Luigi's) has the place's pouch record, its own
   rank in it (port/look_hp.h). Each in their own game the record is the partner's to the others, so what counts there
   is the partner's own rank, kept in the file's flags: gsw and gswf, the file s is from. The places a friend has, a
   bit each */
static int friendHas(const unsigned char* gsw, int place) {
    const int has = gsw[PORT_GSW_LOOK_HP_POUCH_FIRST + place - 1];
    return has != 0 && has != place;
}

static unsigned ownRanks(Stats* s, const unsigned char* gsw, const uint32_t* gswf) {
    unsigned friends = 0;
    int i;
    for (i = 1; i < 8; i++) {
        const int super = PORT_GSWF_MEMBER_RANK_FIRST + 2 * (i - 1), ultra = super + 1;
        int rank;
        if (!friendHas(gsw, i)) {
            continue;
        }
        rank = (gswf[ultra / 32] >> (ultra % 32) & 1) ? 2 : (int)(gswf[super / 32] >> (super % 32) & 1);
        s->partyHPLevel[i] = s->partyAttack[i] = s->partyTech[i] = (int16_t)rank;
        s->partyBaseMaxHP[i] = (int16_t)portMemberMaxHp(i, rank);
        friends |= 1u << i;
    }
    return friends;
}

static void readStats(const PouchData* pd, Stats* s) {
    int i;
    memset(s, 0, sizeof(*s));
    s->level = pd->level;
    s->baseMaxHP = pd->baseMaxHP;
    s->baseMaxFP = pd->baseMaxFP;
    s->maximumBP = pd->maximumBP;
    s->starPoints = pd->starPoints;
    s->maximumSP = pd->maximumSP;
    s->rank = pd->rank;
    s->starPowers = pd->starPowersObtained;
    s->jump = pd->jumpLevel;
    s->hammer = pd->hammerLevel;
    /* (slot 0 is PARTNER_NONE: no partner, never read by the game; a file carries whatever was left there (a
       host's baseMaxHP 1, a guest's 0), so it isn't progress: left out, never compared, never written) */
    for (i = 1; i < 8; i++) {
        s->partyFlags[i] = pd->partyData[i].flags;
        s->partyHPLevel[i] = pd->partyData[i].HPLevel;
        s->partyAttack[i] = pd->partyData[i].attackLevel;
        s->partyTech[i] = pd->partyData[i].techLevel;
        s->partyBaseMaxHP[i] = pd->partyData[i].baseMaxHP;
    }
    if (!coopTogether()) {
        ownRanks(s, gp->gsw, gp->gswf);
    }
}

/* a word each player keeps their own, never crossing: the Paper Mario 64 partners worn (port/pm64.h),
   the Pit's floor (each player's room is their own floor: the Pit together follows by the floors
   the players stand on, statesync_modes_pc.inc), the combined badges' pairs (port/badge_builder.h), and
   each their own game, the file's own words (fileWord) */
/* a file's own identity, never another file's (each their own game: the progress merge and its deltas): the
   open world's stamp and tracks (a randomizer file's seed, pools, goal), Luigi's challenge's BP, the hardcore mark, the Archipelago
   slot's counters. Merged, a vanilla host's file took a randomizer guest's stamp (+15 words) and
   would have taken a hardcore mark the same way. Playing together they're the host's world's, as the rest */
static int fileWord(int i) {
    return (i >= PORT_GSW_OPEN_FIRST && i <= PORT_GSW_OPEN_LAST) ||
           (i >= PORT_GSW_HARDCORE_FIRST && i <= PORT_GSW_HARDCORE_LAST) ||
           (i >= PORT_GSW_LUIGI_CHALLENGE_FIRST && i <= PORT_GSW_LUIGI_CHALLENGE_LAST) ||
           (i >= PORT_GSW_AP_DIRTY_FIRST && i <= PORT_GSW_AP_DIRTY_LAST) ||
           (i >= PORT_GSW_AP_LOCATIONS_FIRST && i <= PORT_GSW_AP_LOCATIONS_LAST) ||
           (i >= PORT_GSW_AP_RECEIVED_FIRST && i <= PORT_GSW_AP_RECEIVED_LAST) ||
           (i >= PORT_GSW_AP_COUNTERS_FIRST && i <= PORT_GSW_AP_COUNTERS_LAST);
}

/* (the same for the flags: the Archipelago slot's location checks and items ever received, the chapter a save is in
   the middle of again, whose kept story is that computer's, and the shared storage's box and revision) */
static uint32_t fileFlagBits(int w) {
    uint32_t m = 0;
    int b;
    for (b = 0; b < 32; b++) {
        const int f = w * 32 + b;
        if ((f >= PORT_GSWF_AP_LOCATIONS_FIRST && f <= PORT_GSWF_AP_LOCATIONS_LAST) ||
            (f >= PORT_GSWF_RANDO_DAZZLE_FIRST && f <= PORT_GSWF_RANDO_DAZZLE_LAST) || /* (with its count, GSW 1726) */
            (f >= PORT_GSWF_AP_EVER_FIRST && f <= PORT_GSWF_AP_EVER_LAST) ||
            (f >= PORT_GSWF_CHAPTER_REPLAY_FIRST && f <= PORT_GSWF_CHAPTER_REPLAY_LAST) ||
            (f >= PORT_GSWF_SHARED_BOX_FIRST && f <= PORT_GSWF_SHARED_BOX_LAST) ||
            (f >= PORT_GSWF_RANDO_FINDS_FIRST && f < PORT_GSWF_RANDO_FINDS_FIRST + 18)) { /* (its seed's finds) */
            m |= 1u << b;
        }
    }
    return m;
}

/* what makes a file the kind it is (fileKind below): the open world's stamp (its magic, stage, pools, goal and seed;
   not the chapter last played, the tracks and the rest, which play changes), the hardcore mark, the Archipelago
   slot's items received and counters. Only the file's own game sets them: the host never takes them from a guest,
   not even playing together (fuzz round 31: a garbled guest message made the host's file "hardcore" and
   "Archipelago", and its guest, back after a blip, left the room as for a file of another kind) */
static int fileKindWord(int i) {
    return (i >= PORT_OPEN_MAGIC && i < PORT_OPEN_SEED + PORT_OPEN_SEED_MAX && i != PORT_OPEN_STICKY) ||
           (i >= PORT_GSW_HARDCORE_FIRST && i <= PORT_GSW_HARDCORE_LAST) ||
           (i >= PORT_GSW_AP_RECEIVED_FIRST && i <= PORT_GSW_AP_COUNTERS_LAST);
}

/* each partner's own HP (port/look_hp.h): a put-away look's HP and max, and which look's HP each place's pouch record
   holds. They follow the looks worn, which are each player's own (portPm64GswOwn), and the partners' HP is never
   merged; taken across, two players wearing different looks pushed them back and forth every few frames and the
   progress digests never met (lpm_online_token: Jerry worn on Bobbery's place in one game only). Each their own
   game's alone; playing together the guests take the host's file, these with it */
static int lookHpWord(int i) {
    return (i >= PORT_GSW_LOOK_HP_FIRST && i <= PORT_GSW_LOOK_HP_LAST) ||
           (i >= PORT_GSW_LOOK_HP_POUCH_FIRST && i <= PORT_GSW_LOOK_HP_POUCH_LAST) ||
           (i >= PORT_GSW_LOOK_HP_MAX_FIRST && i <= PORT_GSW_LOOK_HP_MAX_LAST);
}

/* (the same for the flags: Luigi's partners' put-away HP) */
static uint32_t lookHpFlagBits(int w) {
    uint32_t m = 0;
    int b;
    if (w * 32 + 31 < PORT_GSWF_LOOK_HP_LUIGI_FIRST || w * 32 > PORT_GSWF_LOOK_HP_LUIGI_LAST) {
        return 0;
    }
    for (b = 0; b < 32; b++) {
        const int f = w * 32 + b;
        if (f >= PORT_GSWF_LOOK_HP_LUIGI_FIRST && f <= PORT_GSWF_LOOK_HP_LUIGI_LAST) {
            m |= 1u << b;
        }
    }
    return m;
}

static int shareOwnWord(int i); /* statesync_own_pc.inc: by the table (port/online_share.h) */
static uint32_t shareOwnFlagBits(int w);
static int oldOwnWord(int i) { /* (0.7.0's) */
    return portPm64GswOwn(i) || i == GSW_JON_FLOOR || portBadgeComboGswOwn(i) ||
           ((fileWord(i) || lookHpWord(i)) && !coopTogether());
}
static int ownWord(int i) {
    return oldOwnWord(i) || (!coopTogether() && shareOwnWord(i));
}

/* a word a co-op guest's game sets for itself but the host's game decides: the Great Tree's Puni counter as last
   shown (with Mario, and in all), from the Punies following the host's Mario: a guest's own showed 0 and its
   value went over the host's 11 (netmatrix s51-005, a DRIFT in the bubble room). A guest's change to one is put
   back (sendDiffs), never sent */
static int hostWord(int i) {
    return i == GSW_MRI_PUNI_COUNTER_HERE || i == GSW_MRI_PUNI_COUNTER_TOTAL;
}

/* a word another game's message may not change here: each player's own, and on the host the file's kind */
static int notTakenWord(int i) {
    return ownWord(i) || (ssNetIsHost() && fileKindWord(i));
}

/* Each their own game with files of another kind: an open-world randomizer seed, an Archipelago slot or a hardcore
   file against one that isn't, or two seeds that differ. Their rooms aren't the same rooms (a randomized room's items
   are its seed's), so nothing can be shared or healed between them: the session refuses it, said plainly: a randomized guest's items "healed" away to the vanilla host's). The host turns that player away, a
   guest leaves (from the host's file alone: another guest's is the host's to judge). Playing together the guests
   take the host's file and this never comes up. */
static int sRelFrom;                   /* (the message being taken: whose) */
static int sFileRefuseFrom;            /* (a refusal to carry out at the frame: that player, 0 none) */
static const char* sFileRefuseWhy;     /* (English, translated by the notice) */
void portCoopNotice(const char* english); /* second_player_pc.c: a notice over the picture (keeps the pointer) */
void portCoopNoticeDrop(void);           /* second_player_pc.c: a notice still waiting dropped (the room left) */

/* a file's kind: its open-world stamp (magic, stage, pools, goal, seed: never the play since), its hardcore mark,
   whether it is an Archipelago slot's. Two files of the same kind compare equal; a plain file's is all zero */
static void fileKind(const uint8_t* gsw, uint8_t out[64]) {
    int i, ap = 0;
    memset(out, 0, 64);
    if (memcmp(gsw + PORT_OPEN_MAGIC, "PCOW", 4) == 0) {
        memcpy(out, gsw + PORT_OPEN_MAGIC, 8); /* (magic, stage, pools, the chapter last played zeroed below) */
        out[6] = 0;
        memcpy(out + 8, gsw + PORT_OPEN_SEED, PORT_OPEN_SEED_MAX);
    }
    memcpy(out + 56, gsw + PORT_GSW_HARDCORE_FIRST, PORT_GSW_HARDCORE_LAST - PORT_GSW_HARDCORE_FIRST + 1);
    for (i = PORT_GSW_AP_RECEIVED_FIRST; i <= PORT_GSW_AP_COUNTERS_LAST; i++) {
        ap |= gsw[i] != 0;
    }
    out[63] = (uint8_t)ap;
}

static int fileKindPlain(const uint8_t kind[64]) {
    int i;
    for (i = 0; i < 64; i++) {
        if (kind[i] != 0) {
            return 0;
        }
    }
    return 1;
}

/* a whole progress from another game of this session (each their own game): 1 when its file is another kind than
   this game's (nothing of it is taken, and the session refuses it at the next frame) */
static const char* ownRefused(const Progress* mine, const Progress* theirs); /* statesync_own_pc.inc */
static void readProgress(Progress* p);
static int fileKindRefused(const Progress* theirs) {
    uint8_t mine[64], other[64];
    const char* why;
    const char* own;
    if (G.watch || (sRelFrom >= 1 && sRelFrom <= SS_PLAYERS && G.pl[sRelFrom].info.watch)) {
        /* (a watcher plays no file of its own in the session: never turned away for its kind. A watcher of a co-op
           room on a randomizer host was told its file was another kind and left) */
        return 0;
    }
    fileKind(gp->gsw, mine);
    fileKind(theirs->gsw, other);
    readProgress(&G.scratch);
    own = ownRefused(&G.scratch, theirs);
    if (own == NULL && !memcmp(mine, other, sizeof(mine))) {
        int f; /* (the same seed with other finds is another seed: its stamp's flags, save_words.h) */
        for (f = PORT_GSWF_RANDO_FINDS_FIRST; f < PORT_GSWF_RANDO_FINDS_FIRST + 18; f++) {
            if (((gp->gswf[f / 32] ^ theirs->gswf[f / 32]) >> (f % 32)) & 1u) {
                break;
            }
        }
        if (fileKindPlain(mine) || f == PORT_GSWF_RANDO_FINDS_FIRST + 18) {
            return 0;
        }
    }
    why = own != NULL           ? own
          : fileKindPlain(other) ? "Your file is a randomizer, Archipelago or hardcore file and the other player's "
                                 "isn't: play your own files with matching seeds, or play together in co-op."
          : fileKindPlain(mine) ? "The other player's file is a randomizer, Archipelago or hardcore file and yours "
                                  "isn't: play your own files with matching seeds, or play together in co-op."
                                : "Your files are different randomizer, Archipelago or hardcore files: play your own "
                                  "files with matching seeds, or play together in co-op.";
    ssLog("merge: player %d's file is another kind (open world %s/%s, hardcore %s/%s, Archipelago %s/%s): not taken",
          sRelFrom, mine[0] ? "yes" : "no", other[0] ? "yes" : "no", mine[56] ? "yes" : "no", other[56] ? "yes" : "no",
          mine[63] ? "yes" : "no", other[63] ? "yes" : "no");
    if (ssNetIsHost() || sRelFrom == 1) {
        sFileRefuseFrom = sRelFrom > 0 ? sRelFrom : 1;
        sFileRefuseWhy = why;
    }
    return 1;
}

/* a relay room's host: the refused player removed this many frames on, if still there (its game leaves by itself,
   saying why, on the relay's health page too: removed at once, its own leave and its words were lost on the way) */
#define FILE_REMOVE_WAIT_FRAMES 120
static int sFileRemoveWho;
static unsigned sFileRemoveAt;

/* each frame: a refusal of the file's kind carried out (the host: that player turned away; a guest: it leaves) */
static void fileRefusalFrame(void) {
    const int from = sFileRefuseFrom;
    if (sFileRemoveWho != 0 && G.frame - sFileRemoveAt < 0x80000000u) {
        const int who = sFileRemoveWho;
        sFileRemoveWho = 0;
        if (ssNetIsHost() && ssNetPlaceHeld(who)) {
            ssLog("net: player %d is still here after the file refusal: removed", who);
            ssNetRemove(who);
        }
    }
    if (from == 0) {
        return;
    }
    sFileRefuseFrom = 0;
    ssLog("net: refused: %s", sFileRefuseWhy);
    if (ssNetIsHost() && ssNetRoom()) {
        portCoopNotice(sFileRefuseWhy);
        sFileRemoveWho = from;
        sFileRemoveAt = G.frame + FILE_REMOVE_WAIT_FRAMES;
    } else if (ssNetIsHost()) {
        portCoopNotice(sFileRefuseWhy);
        ssNetRemove(from);
    } else {
        ssNetGuestLeftNote("file");
        portStateSyncLeave();
        portCoopNotice(sFileRefuseWhy); /* (after the leave: a notice up as it leaves is dropped as the room's) */
    }
}

/* a flag word's bits that cross between games (those not a file's or a player's own, as ownWord) */
static uint32_t oldSharedFlagBits(int w) { /* (0.7.0's) */
    return coopTogether() ? 0xFFFFFFFFu : ~(fileFlagBits(w) | lookHpFlagBits(w));
}
static uint32_t sharedFlagBits(int w) {
    return coopTogether() ? 0xFFFFFFFFu : oldSharedFlagBits(w) & ~shareOwnFlagBits(w);
}

static void readProgress(Progress* p) {
    PouchData* pd = pouchGetPtr();
    int l, i;
    memset(p, 0, sizeof(*p));
    memcpy(p->gswf, gp->gswf, sizeof(p->gswf));
    memcpy(p->gsw, gp->gsw, sizeof(p->gsw));
    p->gsw0 = gp->gsw0;
    area(gp->currentMapName, p->area);
    memcpy(p->lswf, gp->lswf, sizeof(p->lswf));
    memcpy(p->lsw, gp->lsw, sizeof(p->lsw));
    for (l = 0; l < LISTS; l++) {
        int cap;
        const int16_t* list = listOf(pd, l, &cap);
        for (i = 0; i < cap; i++) {
            /* (a combined badge never counted: its pair is this game's own, port/badge_builder.h) */
            if (list[i] > 0 && list[i] < IDS && p->count[l][list[i]] < 255 && portBadgeComboIs(list[i]) < 0) {
                p->count[l][list[i]]++;
            }
        }
    }
    p->coins = pd->coins;
    p->starPieces = pd->starPieceCount;
    p->shines = pd->shineSpriteCount;
    readStats(pd, &p->stats);
}

static unsigned long long fnv(const void* data, size_t n, unsigned long long h) {
    const uint8_t* b = (const uint8_t*)data;
    size_t i;
    for (i = 0; i < n; i++) {
        h = (h ^ b[i]) * 0x100000001B3ull;
    }
    return h;
}

/* the shared progress's hashes, for the logs: flags+words, the pouch */
static uint8_t ownOldWord(int p, int i, uint8_t mine); /* statesync_own_pc.inc */
static int ownOldPlayer(int p);
static void marksPut(int p, uint8_t* gsw, uint32_t* gswf);
/* peer: as the digest with that player is made (statesync_own_pc.inc: a game from before 0.7.1, a 0.7.1 player's marks);
   0: this game's way */
static void digest(const Progress* p, unsigned long long* story, unsigned long long* pouch, int peer) {
    const int old = ownOldPlayer(peer) ? peer : 0;
    uint8_t gsw[sizeof(p->gsw)];
    uint32_t gswf[0x100];
    int i;
    memcpy(gsw, p->gsw, sizeof(gsw));
    for (i = 0; i < (int)sizeof(gsw); i++) {
        if (old ? oldOwnWord(i) : ownWord(i)) {
            gsw[i] = 0; /* (each player's own: not compared) */
        } else if (old) {
            gsw[i] = ownOldWord(old, i, gsw[i]);
        }
    }
    for (i = 0; i < 0x100; i++) {
        gswf[i] = p->gswf[i] & sharedFlagBits(i);
    }
    marksPut(peer, gsw, gswf);
    *story = fnv(gsw, sizeof(gsw), fnv(gswf, sizeof(gswf), fnv(&p->gsw0, 4, 0xCBF29CE484222325ull)));
    *pouch = fnv(p->count, sizeof(p->count), fnv(&p->coins, 6, 0xCBF29CE484222325ull));
}

/* the digest every 300 frames (SS_R_DIGEST): the hashes above, and those the logs' progress line hasn't: the
   area's own flags and words (their area: compared within one area alone), Mario's level and the partners
   (only what their merge brings together: the levels, upgrades, Star Power, partners joined; never the HP,
   FP and BP each level-up's choice gave) */
#define DIGEST_SETTLED 1u /* the sender's progress is the field's (no battle, scene or mode holds it) */
typedef struct DigestMsg {
    uint64_t story, pouch, area, stats;
    char areaName[4];
    uint32_t flags;
} DigestMsg;

/* peer: as digest() */
static void digestAll(const Progress* p, DigestMsg* d, int peer) {
    unsigned long long story, pouch;
    int16_t st[8 + 4 * 8];
    int i, k = 0;
    memset(d, 0, sizeof(*d));
    digest(p, &story, &pouch, peer);
    d->story = story;
    d->pouch = pouch;
    d->area = fnv(p->lsw, sizeof(p->lsw), fnv(p->lswf, sizeof(p->lswf), 0xCBF29CE484222325ull));
    memcpy(d->areaName, p->area, 4);
    memset(st, 0, sizeof(st));
    st[k++] = p->stats.level;
    st[k++] = p->stats.starPoints;
    st[k++] = p->stats.maximumSP;
    st[k++] = p->stats.rank;
    st[k++] = (int16_t)p->stats.starPowers;
    st[k++] = p->stats.jump;
    st[k++] = p->stats.hammer;
    k++;
    for (i = 0; i < 8; i++) {
        const int in = (p->stats.partyFlags[i] & POUCH_PARTY_FLAG_JOINED) != 0;
        /* (a partner not in the party: its levels aren't shared (applyStats), so not compared either; 0 as a
           file's own unmet partners are, so the digest is an older game's still) */
        st[k++] = (int16_t)in;
        st[k++] = in ? p->stats.partyHPLevel[i] : 0;
        st[k++] = in ? p->stats.partyAttack[i] : 0;
        st[k++] = in ? p->stats.partyTech[i] : 0;
    }
    d->stats = fnv(st, sizeof(st), 0xCBF29CE484222325ull);
}

/* this game's progress is the field's now: comparable with another's */
static int progressSettled(void) {
    return gp != NULL && G.seq == SEQ_GAME && !gp->inBattle && !ssBattleBusy() && !ssScenePulled() && !modeHold();
}

/* tests ($TTYD_SYNC_CORRUPT item_add:<id>, area_flag:<n>): this game's progress put wrong on purpose, its
   shadow too, so no change goes out (as a change lost on the way); right after this frame's changes went */
static void corruptProgress(void) {
    char arg[32];
    if (!progressSettled()) {
        return;
    }
    if (ssCorruptDue("item_add", G.frame, arg, sizeof(arg))) {
        const int id = atoi(arg);
        if (id > 0 && id < IDS && pouchGetItem((ItemType)id)) {
            readProgress(&G.scratch);
            memcpy(G.shadow.count, G.scratch.count, sizeof(G.shadow.count));
            ssLog("test: corrupt: item %d added to this game's pouch, unsaid", id);
        } else {
            ssLog("test: corrupt: item %d not added (no room, or not an item)", id);
        }
    }
    if (ssCorruptDue("area_flag", G.frame, arg, sizeof(arg))) {
        const int bit = atoi(arg) & 0x1FF;
        gp->lswf[bit / 32] ^= 1u << (bit % 32);
        G.shadow.lswf[bit / 32] = gp->lswf[bit / 32];
        ssLog("test: corrupt: area flag %d flipped here (%s), unsaid", bit,
              (gp->lswf[bit / 32] & (1u << (bit % 32))) ? "on" : "off");
    }
}

/* ---- applying the other game's ---- */

/* (0: no room: more of it won't fit either) */
static int addItem(int l, int id) {
    BOOL ok = 0;
    if (l == L_STORED) {
        ok = pouchAddKeepItem((s16)id);
    } else {
        ok = pouchGetItem((ItemType)id);
        if (!ok && l == L_HELD) {
            ok = pouchAddKeepItem((s16)id); /* the bag full: to storage */
        }
    }
    if (!ok) {
        ssLog("merge: no room for item %d (list %d): not added", id, l);
    }
    return ok != 0;
}

/* (0: none of it here: no more to take either) */
static int removeItem(int l, int id) {
    PouchData* pd = pouchGetPtr();
    if (l == L_STORED) {
        int i;
        for (i = 0; i < MAX_STORED_ITEMS; i++) {
            if (pd->storedItems[i] == id) {
                memmove(&pd->storedItems[i], &pd->storedItems[i + 1],
                        (MAX_STORED_ITEMS - 1 - i) * sizeof(pd->storedItems[0]));
                pd->storedItems[MAX_STORED_ITEMS - 1] = 0;
                return 1;
            }
        }
        return 0;
    }
    if (!pouchRemoveItem((ItemType)id)) {
        ssLog("merge: item %d (list %d) not here to remove", id, l);
        return 0;
    }
    return 1;
}

/* a message's changes logged: the first few, then how many more (a message of thousands, a broken or hostile
   peer's, never floods the log nor stalls the game writing it) */
#define LOG_EACH 16
static int logEach(unsigned* shown) {
    return (*shown)++ < LOG_EACH;
}
static void logMore(unsigned shown, const char* what) {
    if (shown > LOG_EACH) {
        ssLog("merge: ... and %u more %s in that message", shown - LOG_EACH, what);
    }
}

/* ---- what another game sends, kept to the game's ranges (its tables are read by them: a peer is
   another program, trusted for nothing) ---- */

/* an item fit for its list: the game's ids of that kind, or the port's own (port/battlex.h); never a combined
   badge (port/badge_builder.h: its pair is the other game's slot's, not this one's) */
static int itemOk(int l, int id) {
    if (portBadgeComboIs(id) >= 0) {
        return 0;
    }
    if (l == L_KEY) {
        return id >= KEY_ITEM_MIN && id < KEY_ITEM_MAX;
    }
    if (l == L_BADGE) {
        return (id >= BADGE_MIN && id < BADGE_MAX) || (id >= PORT_ITEM_MIN && id < PORT_ITEM_END);
    }
    return (id >= ITEM_MIN && id < ITEM_MAX) || (id >= PORT_ITEM_MIN && id < PORT_ITEM_END);
}

static int16_t clampTo(int v, int lo, int hi) {
    return (int16_t)(v < lo ? lo : v > hi ? hi : v);
}

/* the levels (the partners' 0..2 index _party_max_hp_table), the rank, boots and hammer (0..3), Mario's
   level, the Star Powers' eight bits and the maxima */
static void statsClamp(Stats* s) {
    int i;
    s->level = clampTo(s->level, 1, 99);
    s->baseMaxHP = clampTo(s->baseMaxHP, 1, 999); /* (0: Mario's HP to 0 in the field, a game over) */
    s->baseMaxFP = clampTo(s->baseMaxFP, 0, 999);
    s->maximumBP = clampTo(s->maximumBP, 0, 999);
    s->starPoints = clampTo(s->starPoints, 0, 99);
    s->maximumSP = clampTo(s->maximumSP, 0, 800);
    s->rank = clampTo(s->rank, 0, 3);
    s->starPowers &= 0xFF;
    s->jump = (int8_t)clampTo(s->jump, 0, 3);
    s->hammer = (int8_t)clampTo(s->hammer, 0, 3);
    for (i = 0; i < 8; i++) {
        s->partyHPLevel[i] = clampTo(s->partyHPLevel[i], 0, 2);
        s->partyAttack[i] = clampTo(s->partyAttack[i], 0, 2);
        s->partyTech[i] = clampTo(s->partyTech[i], 0, 2);
        /* (0: a partner not joined yet, as the game keeps it: a clamp to 1 made the host's world differ from itself
           in every guest's mirror, and its pin wrote it each frame) */
        s->partyBaseMaxHP[i] = clampTo(s->partyBaseMaxHP[i], 0, 999);
    }
}

/* a whole progress as it came (what: for the log): items of their list's kind, no more of one than the
   list holds, the counts and the stats in range */
static void progressCheck(Progress* r, const char* what) {
    int l, id, dropped = 0;
    for (l = 0; l < LISTS; l++) {
        const int cap = l == L_KEY ? MAX_KEY_ITEMS : l == L_HELD ? MAX_HELD_ITEMS : l == L_STORED ? MAX_STORED_ITEMS
                                                                                                  : MAX_BADGES;
        for (id = 0; id < IDS; id++) {
            if (r->count[l][id] != 0 && !itemOk(l, id)) {
                r->count[l][id] = 0;
                dropped++;
            } else if (r->count[l][id] > cap) {
                r->count[l][id] = (uint8_t)cap;
            }
        }
    }
    r->gsw0 = r->gsw0 < 0 ? 0 : r->gsw0 > STORY_STG9_END_ROGUEPORT ? STORY_STG9_END_ROGUEPORT : r->gsw0; /* (a story step) */
    r->coins = clampTo(r->coins, 0, 9999);
    r->starPieces = clampTo(r->starPieces, 0, 999);
    r->shines = clampTo(r->shines, 0, 999);
    statsClamp(&r->stats);
    if (dropped) {
        ssLog("merge: %s had %d item ids not of their list: left out", what, dropped);
    }
}

/* the partners' flags of the message's player (sRelFrom) as r has them: kept; changes: theirs (a stats message),
   so what changed there since their last changes here too, as the game did it there: a partner left their party
   (partyLeft: Doopliss takes four in jin_04, tou's ending), is away or back (Vivian in jin_04 and gra), has another
   colour (Yoshi's, as his egg hatched) - which the stats' merge (only ever up, and only the joined bit) can't carry.
   Never from a whole progress (a new session, another file: its own party, merged up as the rest). In co-op the
   host's world is the world: Doopliss took the host's partners in jin_04 and a guest kept them, its stats apart at
   every digest after (s51-007's DRIFT); a guest's Yoshi was green where the host's had hatched another colour
   (s51-001). Returns the partners the message may bring into this party: of a change, only those new in theirs
   (one they had all along that this game hasn't: left here, their message went before the leave reached them) */
#define PARTY_SYNCED_FLAGS (POUCH_PARTY_FLAG_JOINED | POUCH_PARTY_FLAG_AWAY | 0xE000u) /* (and the colour bits) */
static unsigned peerParty(const Stats* r, int changes) {
    Other* o;
    unsigned joins = 0;
    int i;
    if (sRelFrom < 1 || sRelFrom > SS_PLAYERS) {
        return 0xFEu;
    }
    o = &G.pl[sRelFrom];
    changes = changes && o->partyKnown;
    for (i = 1; i < 8; i++) {
        const unsigned now = r->partyFlags[i] & PARTY_SYNCED_FLAGS;
        PouchPartyData* d = &pouchGetPtr()->partyData[i];
        unsigned diff = changes ? (o->partyFlags[i] ^ now) : 0u;
        if (ssNetIsHost() && coopTogether()) {
            diff &= 0x1FFFu; /* (a colour's a random pick, the host's world's: a co-op guest's own is never taken) */
        } else if (changes && sRelFrom == 1 && portStateSyncCoopGuest() && (d->flags & now & POUCH_PARTY_FLAG_JOINED)) {
            diff |= (d->flags ^ now) & 0xE000u; /* (and a co-op guest has the host's, whatever it picked) */
        }
        if (!changes || (diff & now & POUCH_PARTY_FLAG_JOINED)) {
            joins |= 1u << i;
        }
        if ((diff & now & POUCH_PARTY_FLAG_JOINED) && !(d->flags & POUCH_PARTY_FLAG_JOINED)) {
            /* (joins in applyStats, its HP with it; its away bit and colour as theirs, but the host's own colour) */
            const unsigned take = (ssNetIsHost() && coopTogether() ? 0x1FFFu : 0xFFFFu) & PARTY_SYNCED_FLAGS &
                                  ~(unsigned)POUCH_PARTY_FLAG_JOINED;
            d->flags = (u16)((d->flags & ~take) | (now & take));
        } else if ((diff & ~POUCH_PARTY_FLAG_JOINED) && (d->flags & POUCH_PARTY_FLAG_JOINED)) {
            const unsigned was = d->flags;
            d->flags = (u16)((d->flags & ~(diff & ~POUCH_PARTY_FLAG_JOINED)) | (now & diff & ~POUCH_PARTY_FLAG_JOINED));
            if (d->flags != was) {
                ssLog("merge: partner %d's flags %x -> %x (the other game's, player %d)", i, was, d->flags, sRelFrom);
            }
        }
        if ((diff & ~now & POUCH_PARTY_FLAG_JOINED) && (d->flags & POUCH_PARTY_FLAG_JOINED)) {
            partyLeft((PartyId)i);
            ssLog("merge: partner %d left the party (the other game's, player %d)", i, sRelFrom);
        }
        o->partyFlags[i] = (uint16_t)now;
    }
    o->partyKnown = 1;
    return joins;
}

/* Luigi's challenge (port/luigi_challenge.h) raises a file's BP and keeps what it added in the file's own words
   (fileWord). Each in their own game, the BP crosses with a higher level and the record doesn't, so what is sent is
   the file's own BP alone, and no record: a 0.7.0 game knows neither, and took both for good. (Whatever this game
   thinks the pick is: a guest's first whole progress goes before it has heard it. The host's world goes its own way,
   its record with it: statesync_world_pc.inc.) A game that sends its BP whole (0.7.0 with a file from 0.7.1) has its
   record in its whole progress: its BP is read by it */
static void challengeOut(Progress* p) {
    p->stats.maximumBP = (int16_t)portLuigiChallengeRealBp(p->stats.maximumBP, p->gsw);
    memset(p->gsw + PORT_GSW_LUIGI_CHALLENGE_FIRST, 0,
           PORT_GSW_LUIGI_CHALLENGE_LAST - PORT_GSW_LUIGI_CHALLENGE_FIRST + 1);
}

static void challengeIn(Progress* p) {
    const unsigned friends = ownRanks(&p->stats, p->gsw, p->gswf);
    if (sRelFrom >= 1 && sRelFrom <= SS_PLAYERS) {
        G.pl[sRelFrom].friends = friends;
        G.pl[sRelFrom].challengeBp = portLuigiChallengeAdded(p->gsw);
    }
    p->stats.maximumBP = (int16_t)portLuigiChallengeRealBp(p->stats.maximumBP, p->gsw);
}

/* the partners who would only come back to this file, away for a scene (bit i: partner i; portOpenPartyBack) */
static unsigned partyBack(void) {
    unsigned back = 0;
    int i;
    for (i = 1; i < 8; i++) {
        back |= portOpenPartyBack(i) ? 1u << i : 0u;
    }
    return back;
}

/* joins: the partners r may bring into this party (bit i: partner i, peerParty); back: those of them who aren't new to
   it (partyBack, by the story as it was here before r's) */
static void applyStats(const Stats* r, int log, unsigned joins, unsigned back) {
    PouchData* pd = pouchGetPtr();
    Stats mine;
    int i, changed = 0;
    readStats(pd, &mine);
    if (r->level > mine.level) {
        pd->level = r->level;
        pd->baseMaxHP = r->baseMaxHP;
        pd->baseMaxFP = r->baseMaxFP;
        portLuigiChallengeTakeBp(r->maximumBP); /* (theirs without the challenge's: challengeOut, challengeIn) */
        pd->starPoints = r->starPoints;
        changed = 1;
    } else if (r->level == mine.level && r->starPoints > mine.starPoints) {
        pd->starPoints = r->starPoints;
        changed = 1;
    }
    if (r->maximumSP > mine.maximumSP) {
        pd->maximumSP = r->maximumSP, changed = 1;
    }
    if (r->rank > mine.rank) {
        pd->rank = r->rank, changed = 1;
    }
    if ((r->starPowers | mine.starPowers) != mine.starPowers) {
        pd->starPowersObtained |= r->starPowers, changed = 1;
    }
    if (r->jump > mine.jump) {
        pd->jumpLevel = r->jump, changed = 1;
    }
    if (r->hammer > mine.hammer) {
        pd->hammerLevel = r->hammer, changed = 1;
    }
    for (i = 1; i < 8; i++) { /* (slot 0: no partner, readStats) */
        PouchPartyData* d = &pd->partyData[i];
        if ((r->partyFlags[i] & POUCH_PARTY_FLAG_JOINED) && !(d->flags & POUCH_PARTY_FLAG_JOINED) &&
            (joins & (1u << i))) {
            if (!(back & (1u << i))) {
                portSpmPixlPlaceGiven(i); /* (new to this Mario: a Pixl found before leaves the place, as at any join) */
            }
            d->flags |= POUCH_PARTY_FLAG_JOINED;
            if (d->baseMaxHP < r->partyBaseMaxHP[i]) {
                d->baseMaxHP = r->partyBaseMaxHP[i];
                d->currentHP = d->baseMaxHP;
            }
            changed = 1;
            if (log) {
                ssLog("merge: partner %d joined the party (the other game's)", i);
            }
        }
        if (!(r->partyFlags[i] & POUCH_PARTY_FLAG_JOINED)) {
            /* (a partner not in their party: its levels there are nobody's yet, never merged. A scenario file's
               partners wait at HP level 1 with attack and tech 0, made the partner's rank from its tech level as it
               joins; taken as the higher, the other game's own Goombella got Super HP from a Goombella the host
               hadn't met, and the host's joined at Normal: "stats differs" at every digest until a DRIFT merged
               the stray level into both, online_scene with each player's own game) */
            continue;
        }
        if (friendHas(gp->gsw, i)) {
            /* (a friend has the record here: the partner's own rank is in its flags, the friend's stays) */
            if (r->partyTech[i] > portMemberRank(i)) {
                portMemberRaiseRankFlags(i, r->partyTech[i]);
                changed = 1;
            }
            continue;
        }
        if (r->partyHPLevel[i] > d->HPLevel) {
            d->HPLevel = r->partyHPLevel[i];
            d->baseMaxHP = r->partyBaseMaxHP[i];
            changed = 1;
        }
        if (r->partyAttack[i] > d->attackLevel) {
            d->attackLevel = r->partyAttack[i], changed = 1;
        }
        if (r->partyTech[i] > d->techLevel) {
            d->techLevel = r->partyTech[i], changed = 1;
        }
    }
    if (changed) {
        pouchReviseMarioParam();
        pouchRevisePartyParam();
        if (log) {
            ssLog("merge: stats now level %d, SP max %d, jump %d hammer %d", pd->level, pd->maximumSP, pd->jumpLevel,
                  pd->hammerLevel);
        }
    }
}

static int rd16(const uint8_t* p) {
    int16_t v;
    memcpy(&v, p, 2);
    return v;
}

static uint32_t rd32(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static void ownDiffsOut(void);

#include "statesync_own_pc.inc" /* (each their own game: the join, and what a live change needs more) */

/* another area's LSWF/LSW change (p: its area, 4 bytes, then the words): held for when this game comes there
   (sAreaHeld; a newer area's replaces it) */
static void holdAreaWords(int type, const uint8_t* p, size_t n) {
    size_t at;
    if (!sAreaHeld.any || memcmp(sAreaHeld.area, p, 3) != 0 || G.frame - sAreaHeld.at >= AREA_HELD_FRAMES) {
        memset(&sAreaHeld, 0, sizeof(sAreaHeld));
        memcpy(sAreaHeld.area, p, 3);
    }
    sAreaHeld.any = 1;
    sAreaHeld.at = G.frame;
    if (type == SS_R_LSWF) {
        for (at = 4; at + 10 <= n; at += 10) {
            const int w = rd16(p + at) & 0xF;
            const uint32_t set = rd32(p + at + 2), clr = rd32(p + at + 6);
            sAreaHeld.set[w] = (sAreaHeld.set[w] | set) & ~clr;
            sAreaHeld.clr[w] = (sAreaHeld.clr[w] | clr) & ~set;
        }
    } else {
        for (at = 4; at + 3 <= n; at += 3) {
            const int i = (int)((uint16_t)rd16(p + at)) & 0x3FF;
            sAreaHeld.lsw[i] = p[at + 2];
            sAreaHeld.lswHas[i >> 3] |= (uint8_t)(1u << (i & 7));
        }
    }
}

/* this game just came into area a (its words reset): another player's changes there, held, taken now */
static void takeHeldAreaWords(const char a[4]) {
    unsigned shown = 0;
    int i;
    if (!sAreaHeld.any || a[0] == 0) {
        return;
    }
    if (G.frame - sAreaHeld.at >= AREA_HELD_FRAMES) {
        sAreaHeld.any = 0;
        return;
    }
    if (memcmp(sAreaHeld.area, a, 3) != 0) {
        return; /* (another area still: kept for its time, this may be on the way) */
    }
    sAreaHeld.any = 0;
    for (i = 0; i < 0x10; i++) {
        if (sAreaHeld.set[i] | sAreaHeld.clr[i]) {
            gp->lswf[i] = (gp->lswf[i] | sAreaHeld.set[i]) & ~sAreaHeld.clr[i];
            G.shadow.lswf[i] = gp->lswf[i];
            G.applied++;
            if (logEach(&shown)) {
                ssLog("merge: LSWF word %d set %08x clear %08x (area %.3s, held until this game came here)", i,
                      sAreaHeld.set[i], sAreaHeld.clr[i], a);
            }
        }
    }
    for (i = 0; i < 0x400; i++) {
        if (sAreaHeld.lswHas[i >> 3] & (1u << (i & 7))) {
            gp->lsw[i] = G.shadow.lsw[i] = sAreaHeld.lsw[i];
            G.applied++;
            if (logEach(&shown)) {
                ssLog("merge: LSW(%d) = %d (area %.3s, held until this game came here)", i, sAreaHeld.lsw[i], a);
            }
        }
    }
    logMore(shown, "held area words");
}

static void applyRel(int type, const uint8_t* p, size_t n) {
    PouchData* pd = gp != NULL ? pouchGetPtr() : NULL;
    size_t at;
    unsigned shown = 0;
    char myArea[4];
    if (gp == NULL || !G.baseline) {
        return; /* (no file yet: a new session's merge comes with the file) */
    }
    area(gp->currentMapName, myArea);
    switch (type) {
        case SS_R_SNAPSHOT:
            if (n >= sizeof(Progress)) {
                static Progress sIn; /* (the payload sits at any offset: copied out, then checked) */
                memcpy(&sIn, p, sizeof(sIn));
                if (ssNetIsHost() && coopTogether() && !portStateSyncCoopGuest()) {
                    /* (nothing taken, so the shadow stays: rebased here, this frame's own changes not yet sent (an
                       item given as the guest's progress came) were never sent, and the guest drifted until the
                       next whole progress: online_host_gone_back under load) */
                    ssLog("merge: a guest's whole progress: not taken (playing together: the host's world counts)");
                    return;
                }
                /* (this game's own changes not yet sent go out first: the rebase below would swallow them, and
                   the other game's merge was of this game's progress as it was before them) */
                ownDiffsOut();
                if (coopGuestRole()) {
                    takeSnapshot(&sIn); /* (playing together: the host's world, whole; linked or not this moment) */
                } else if (fileKindRefused(&sIn)) {
                    return; /* (another kind of file: nothing of it taken; the session refused it, fileRefusalFrame) */
                } else {
                    progressCheck(&sIn, "the other game's progress");
                    if (G.watch) {
                        watcherTakes(); /* (a copy from here on: their own file never gets what they only watch) */
                    }
                    challengeIn(&sIn);
                    ownJoin(&sIn, ownTailOf(p, n));
                }
                readProgress(&G.shadow);
            }
            return;
        case SS_R_GSWF:
            for (at = 0, shown = 0; at + 10 <= n; at += 10) {
                const int w = rd16(p + at) & 0xFF;
                const uint32_t set = rd32(p + at + 2) & sharedFlagBits(w), clr = rd32(p + at + 6) & sharedFlagBits(w);
                ownTwiceFlags(w, set & gp->gswf[w]);
                gp->gswf[w] = (gp->gswf[w] | set) & ~clr;
                G.shadow.gswf[w] = (G.shadow.gswf[w] | set) & ~clr;
                G.applied++;
                if (logEach(&shown)) {
                    ssLog("merge: GSWF word %d set %08x clear %08x -> %08x", w, set, clr, gp->gswf[w]);
                }
            }
            logMore(shown, "GSWF words");
            return;
        case SS_R_GSW:
            ownOldIn(p, n);
            ownTracksIn(p, n);
            ownClocksIn(p, n);
            for (at = 0, shown = 0; at + 3 <= n; at += 3) {
                const int i = (int)((uint16_t)rd16(p + at)) & 0x7FF;
                if (notTakenWord(i)) {
                    continue; /* (each player's own; on the host, the file's kind) */
                }
                gp->gsw[i] = G.shadow.gsw[i] = p[at + 2];
                G.applied++;
                if (logEach(&shown)) {
                    ssLog("merge: GSW(%d) = %d", i, p[at + 2]);
                }
            }
            logMore(shown, "GSW words");
            return;
        case SS_R_GSW0:
            if (n >= 4) {
                const int32_t v = (int32_t)rd32(p) > STORY_STG9_END_ROGUEPORT ? STORY_STG9_END_ROGUEPORT : (int32_t)rd32(p);
                if (v > gp->gsw0) {
                    ssLog("merge: story GSW(0) %d -> %d", gp->gsw0, v);
                    gp->gsw0 = v;
                }
                G.shadow.gsw0 = gp->gsw0;
                G.applied++;
            }
            return;
        case SS_R_LSWF:
        case SS_R_LSW:
            if (n < 5) {
                return;
            }
            if (memcmp(p, myArea, 3) != 0) {
                holdAreaWords(type, p, n); /* (another area's: for when this game comes there) */
                return;
            }
            if (type == SS_R_LSWF) {
                for (at = 4, shown = 0; at + 10 <= n; at += 10) {
                    const int w = rd16(p + at) & 0xF;
                    const uint32_t set = rd32(p + at + 2), clr = rd32(p + at + 6);
                    gp->lswf[w] = (gp->lswf[w] | set) & ~clr;
                    G.shadow.lswf[w] = (G.shadow.lswf[w] | set) & ~clr;
                    G.applied++;
                    if (logEach(&shown)) {
                        ssLog("merge: LSWF word %d set %08x clear %08x (area %.3s)", w, set, clr, myArea);
                    }
                }
                logMore(shown, "LSWF words");
            } else {
                for (at = 4, shown = 0; at + 3 <= n; at += 3) {
                    const int i = (int)((uint16_t)rd16(p + at)) & 0x3FF;
                    gp->lsw[i] = G.shadow.lsw[i] = p[at + 2];
                    G.applied++;
                    if (logEach(&shown)) {
                        ssLog("merge: LSW(%d) = %d (area %.3s)", i, p[at + 2], myArea);
                    }
                }
                logMore(shown, "LSW words");
            }
            return;
        case SS_R_ITEMS:
            for (at = 0, shown = 0; at + 4 <= n; at += 4) {
                const int l = p[at] & 3, id = rd16(p + at + 1), d = (int8_t)p[at + 3];
                int k;
                if (!itemOk(l, id)) {
                    if (logEach(&shown)) {
                        ssLog("merge: item %d isn't one of list %d's: not taken", id, l);
                    }
                    continue;
                }
                for (k = 0; k < d && addItem(l, id); k++) {
                }
                ownTwiceGain(id, k);
                for (k = 0; k < -d && removeItem(l, id); k++) {
                }
                G.applied++;
                if (logEach(&shown)) {
                    ssLog("merge: item %d %+d (list %d)", id, d, l);
                }
            }
            logMore(shown, "items");
            readProgress(&G.scratch);
            memcpy(G.shadow.count, G.scratch.count, sizeof(G.shadow.count)); /* (what was added or taken) */
            return;
        case SS_R_COUNTS:
            if (n >= 6) {
                const int week = n >= 8; /* (a raid's piece of the week in it) */
                const int same = week && weekPieceSame(rd16(p + 6));
                int c = pd->coins + rd16(p), s = pd->starPieceCount + rd16(p + 2) - same,
                    h = pd->shineSpriteCount + rd16(p + 4);
                pd->coins = (s16)(c < 0 ? 0 : c > portCoinCap() ? portCoinCap() : c); /* (Coins up to 9,999: the host's setting) */
                pd->starPieceCount = (s16)clampTo(s, 0, 999); /* (as COUNTS_ABS: never past an s16) */
                pd->shineSpriteCount = (s16)clampTo(h, 0, 999);
                G.shadow.coins = pd->coins;
                G.shadow.starPieces = pd->starPieceCount;
                G.shadow.shines = pd->shineSpriteCount;
                ownTwiceGain(ITEM_STAR_PIECE, rd16(p + 2) < 16 ? rd16(p + 2) - week : 0);
                ownTwiceGain(ITEM_SHINE_SPRITE, rd16(p + 4) < 16 ? rd16(p + 4) : 0);
                G.applied++;
                ssLog("merge: coins %+d -> %d, star pieces %+d%s, shines %+d", rd16(p), pd->coins, rd16(p + 2),
                      same ? " (the week's from the raid: here already)" : "", rd16(p + 4));
                if (ssNetIsHost()) {
                    sCountsAbs = 1; /* (the guests get the host's counts as they now are) */
                }
            }
            return;
        case SS_R_COUNTS_ABS:
            if (n >= 10 && !ssNetIsHost()) {
                const int c = clampTo(rd16(p), 0, 9999), s = clampTo(rd16(p + 2), 0, 999), h = clampTo(rd16(p + 4), 0, 999);
                const uint32_t seq = rd32(p + 6);
                int owed, told;
                if (sAbsAny && (sRelGen < sAbsGen || (sRelGen == sAbsGen && (int32_t)(seq - sAbsSeq) <= 0))) {
                    ssLog("merge: the host's counts %u (session %u): older than the last taken (%u, session %u): not taken",
                          seq, sRelGen, sAbsSeq, sAbsGen);
                    return;
                }
                sAbsAny = 1;
                sAbsGen = sRelGen;
                sAbsSeq = seq;
                owed = weekPieceOwed(s, &told);
                if (c != pd->coins || s + owed != pd->starPieceCount || h != pd->shineSpriteCount) {
                    ssLog("merge: the host's counts: coins %d -> %d, star pieces %d -> %d, shines %d -> %d", pd->coins,
                          c, pd->starPieceCount, s + owed, pd->shineSpriteCount, h);
                }
                pd->coins = (s16)c;
                pd->starPieceCount = (s16)(s + owed);
                pd->shineSpriteCount = (s16)h;
                G.shadow.coins = pd->coins;
                G.shadow.starPieces = (int16_t)(told ? s : pd->starPieceCount); /* (told: the next change) */
                G.shadow.shines = pd->shineSpriteCount;
            }
            return;
        case SS_R_STATS:
            if (n >= sizeof(Stats)) {
                Stats st; /* (copied out of the payload's odd offset, then kept to the game's ranges) */
                memcpy(&st, p, sizeof(st));
                statsClamp(&st);
                if (sRelFrom >= 1 && sRelFrom <= SS_PLAYERS) {
                    st.maximumBP = clampTo(st.maximumBP - G.pl[sRelFrom].challengeBp, 0, 999); /* (challengeIn) */
                    if (!(G.pl[sRelFrom].caps & PLAYER_CAP_RANKS)) {
                        int i;
                        for (i = 1; i < 8; i++) {
                            if (G.pl[sRelFrom].friends >> i & 1) {
                                st.partyHPLevel[i] = st.partyAttack[i] = st.partyTech[i] = 0; /* (the friend's) */
                            }
                        }
                    }
                }
                applyStats(&st, 1, peerParty(&st, 1), partyBack());
                if (!coopTogether() && pd->starPowersObtained != G.shadow.stats.starPowers) {
                    portOpenStarStone(); /* (a randomizer file: the Star Power is by how many stars, in any order) */
                }
                readStats(pd, &G.shadow.stats);
                G.applied++;
            }
            return;
        case SS_R_DIGEST:
            if (n >= sizeof(DigestMsg)) {
                DigestMsg mine, theirs;
                char what[64];
                int areaSame = 1, comparable;
                memcpy(&theirs, p, sizeof(theirs));
                readProgress(&G.scratch);
                digestAll(&G.scratch, &mine, sRelFrom);
                if (ownOldApart(sRelFrom, mine.story == theirs.story)) {
                    theirs.story = mine.story; /* (never the same, and a merge again didn't help: no drift) */
                }
                if (sRelFrom >= 1 && sRelFrom <= SS_PLAYERS && G.pl[sRelFrom].friends != 0 &&
                    !(G.pl[sRelFrom].caps & PLAYER_CAP_RANKS)) {
                    theirs.stats = mine.stats; /* (a friend's rank in theirs: never the same, and no drift) */
                }
                /* (the area's own: a co-op guest's alone, in the host's area: the host's world. Each player free
                   enters an area with its flags new, as the game does, never merged) */
                if (portStateSyncCoopGuest() && !memcmp(mine.areaName, theirs.areaName, 4)) {
                    areaSame = mine.area == theirs.area;
                }
                ssLog("digest: story %s (%016llx/%016llx), pouch %s, stats %s, area %s", mine.story == theirs.story ?
                      "same" : "differs", (unsigned long long)mine.story, (unsigned long long)theirs.story,
                      mine.pouch == theirs.pouch ? "same" : "differs", mine.stats == theirs.stats ? "same" : "differs",
                      areaSame ? "same" : "differs");
                snprintf(what, sizeof(what), "%s%s%s%s", mine.story != theirs.story ? " story" : "",
                         mine.pouch != theirs.pouch ? " pouch" : "", mine.stats != theirs.stats ? " stats" : "",
                         areaSame ? "" : " area");
                /* (one that waited here for a battle's end is from before the battle's changes crossed: older than
                   this game's progress now, never compared) */
                comparable = (theirs.flags & DIGEST_SETTLED) && progressSettled() && !sFlushing;
                if (comparable && sRelFrom >= 1 && sRelFrom <= SS_PLAYERS &&
                    !ssNetRelAcked(sRelFrom, sProgressMark[sRelFrom])) {
                    /* (this game's own change still on its way to them: their digest may be from before it, so it
                       differs for that alone. Over a slow link two in a row called it a drift, the whole progress
                       taken back over this game's own change: online_coop_word_crossing at 1.5 s each way) */
                    comparable = 0;
                }
                /* (a guest: the host's again, or merged both ways, if the same part differs twice in a row) */
                coopDigest(!comparable ? -1
                                       : (mine.story != theirs.story ? 1 : 0) | (mine.pouch != theirs.pouch ? 2 : 0) |
                                             (mine.stats != theirs.stats ? 4 : 0) | (areaSame ? 0 : 8),
                           what[0] ? what + 1 : "nothing");
            }
            return;
        default:
            break;
    }
}

/* ---- this game's changes out ---- */

/* the messages that are a file's progress or say what it is: each goes by progressOut and comes by progressTaken */
static int progressType(int type) {
    return type >= SS_R_SNAPSHOT && type <= SS_R_COUNTS_ABS;
}

/* a change to every other player (but G.except: a new session's, whose merge has it) */
static void diffOut(int type, const void* p, size_t n) {
    int q;
    if (G.except == 0) {
        progressOut(SS_ALL, type, p, n);
    } else {
        for (q = 1; q <= SS_PLAYERS; q++) {
            if (q != G.except && q != ssNetMe()) {
                progressOut(q, type, p, n);
            }
        }
    }
    for (q = 1; q <= SS_PLAYERS; q++) {
        sProgressMark[q] = ssNetRelMark(q); /* (a digest made before they took it isn't compared: SS_R_DIGEST) */
    }
}

static void sendDiffs(void) {
    Progress* now = &G.scratch;
    uint8_t buf[4096];
    size_t n;
    int i, l, id;
    char myArea[4];
    const int weekPiece = G.paidPieces != 0;
    G.paidPieces = G.paidCoins = 0; /* (in the shadow's difference by now: ssProgressRebase) */
    if (worldHost()) {
        worldOut(); /* (playing together: the host's world, absolute, with its revision: statesync_world_pc.inc) */
        return;
    }
    if (worldGuest()) {
        readProgress(&G.shadow); /* (playing together a guest sends no progress: its game shows the host's) */
        return;
    }
    if (!progressAny()) {
        readProgress(&G.shadow); /* (each file its player's own here: nobody's to have. Should the files be shared from
                                    some moment on, a whole progress goes first: sResumeMerge, a file's begin) */
        return;
    }
    readProgress(now);
    area(gp->currentMapName, myArea);
    if (sStoryQuietUntil != 0 && G.frame < sStoryQuietUntil) {
        /* (a co-op guest's script past a fight it left to the host, ssProgressQuiet: its story here isn't sent, the
           host's comes; the pouch's changes still go) */
        memcpy(G.shadow.gswf, now->gswf, sizeof(now->gswf));
        for (i = 0; i < 0x800; i++) {
            if (!(hostWord(i) && coopGuestRole())) {
                G.shadow.gsw[i] = now->gsw[i]; /* (a host's word still put back below, as last taken) */
            }
        }
        G.shadow.gsw0 = now->gsw0;
        memcpy(G.shadow.lswf, now->lswf, sizeof(now->lswf));
        memcpy(G.shadow.lsw, now->lsw, sizeof(now->lsw));
    } else {
        sStoryQuietUntil = 0;
    }
    /* GSWF */
    n = 0;
    for (i = 0; i < 0x100; i++) {
        if (((now->gswf[i] ^ G.shadow.gswf[i]) & sharedFlagBits(i)) != 0 && n + 10 <= sizeof(buf)) {
            const uint16_t w = (uint16_t)i;
            const uint32_t set = now->gswf[i] & ~G.shadow.gswf[i] & sharedFlagBits(i),
                           clr = G.shadow.gswf[i] & ~now->gswf[i] & sharedFlagBits(i);
            memcpy(buf + n, &w, 2);
            memcpy(buf + n + 2, &set, 4);
            memcpy(buf + n + 6, &clr, 4);
            n += 10;
        }
    }
    if (n) {
        diffOut(SS_R_GSWF, buf, n);
        G.sentOps++;
    }
    /* GSW */
    n = 0;
    for (i = 1; i < 0x800; i++) {
        if (now->gsw[i] != G.shadow.gsw[i] && hostWord(i) && coopGuestRole()) {
            gp->gsw[i] = now->gsw[i] = G.shadow.gsw[i]; /* (the host's, hostWord) */
            continue;
        }
        if (now->gsw[i] != G.shadow.gsw[i] && !ownWord(i) && n + 3 <= sizeof(buf)) {
            const uint16_t w = (uint16_t)i;
            memcpy(buf + n, &w, 2);
            buf[n + 2] = now->gsw[i];
            n += 3;
        }
    }
    n += ownTracksOut(now, buf + n, sizeof(buf) - n);
    n += ownClocksOut(now, buf + n, sizeof(buf) - n);
    if (n) {
        diffOut(SS_R_GSW, buf, n);
        G.sentOps++;
    }
    if (now->gsw0 != G.shadow.gsw0) {
        diffOut(SS_R_GSW0, &now->gsw0, 4);
        G.sentOps++;
        ssLog("story GSW(0) %d -> %d here: sent", G.shadow.gsw0, now->gsw0);
    }
    /* the area's own: only within one area (a new area clears them, swReInit: not sent) */
    if (!memcmp(myArea, G.shadow.area, 4)) {
        n = 4;
        memcpy(buf, myArea, 4);
        for (i = 0; i < 0x10; i++) {
            if (now->lswf[i] != G.shadow.lswf[i]) {
                const uint16_t w = (uint16_t)i;
                const uint32_t set = now->lswf[i] & ~G.shadow.lswf[i], clr = G.shadow.lswf[i] & ~now->lswf[i];
                memcpy(buf + n, &w, 2);
                memcpy(buf + n + 2, &set, 4);
                memcpy(buf + n + 6, &clr, 4);
                n += 10;
            }
        }
        if (n > 4) {
            diffOut(SS_R_LSWF, buf, n);
            G.sentOps++;
        }
        n = 4;
        for (i = 0; i < 0x400; i++) {
            if (now->lsw[i] != G.shadow.lsw[i] && n + 3 <= sizeof(buf)) {
                const uint16_t w = (uint16_t)i;
                memcpy(buf + n, &w, 2);
                buf[n + 2] = now->lsw[i];
                n += 3;
            }
        }
        if (n > 4) {
            diffOut(SS_R_LSW, buf, n);
            G.sentOps++;
        }
    }
    /* the pouch's lists */
    n = 0;
    for (l = 0; l < LISTS; l++) {
        for (id = 1; id < IDS; id++) {
            const int d = (int)now->count[l][id] - (int)G.shadow.count[l][id];
            if (d != 0 && n + 4 <= sizeof(buf)) {
                const int16_t v = (int16_t)id;
                buf[n] = (uint8_t)l;
                memcpy(buf + n + 1, &v, 2);
                buf[n + 3] = (uint8_t)(int8_t)d;
                n += 4;
                ssLog("item %d %+d here (list %d): sent", id, d, l);
            }
        }
    }
    if (n) {
        diffOut(SS_R_ITEMS, buf, n);
        G.sentOps++;
    }
    if (now->coins != G.shadow.coins || now->starPieces != G.shadow.starPieces || now->shines != G.shadow.shines) {
        int16_t d[4];
        d[0] = (int16_t)(now->coins - G.shadow.coins);
        d[1] = (int16_t)(now->starPieces - G.shadow.starPieces);
        d[2] = (int16_t)(now->shines - G.shadow.shines);
        d[3] = (int16_t)(G.pieceWeek - 1);
        diffOut(SS_R_COUNTS, d, weekPiece ? 8 : 6); /* (0.7.1 reads the first three) */
        G.sentOps++;
        ssLog("coins %+d, star pieces %+d, shines %+d here: sent", d[0], d[1], d[2]);
    }
    if (memcmp(&now->stats, &G.shadow.stats, sizeof(Stats)) != 0) {
        Stats st = now->stats;
        st.maximumBP = (int16_t)portLuigiChallengeRealBp(st.maximumBP, now->gsw); /* (challengeOut) */
        ownRanks(&st, now->gsw, now->gswf);
        diffOut(SS_R_STATS, &st, sizeof(Stats));
        G.sentOps++;
    }
    G.shadow = *now;
}

/* this game's own changes may go out as deltas now (a file's game, in the field or a battle of its own, no
   shared one, no mode's lent loadout) */
static int ownDiffsOk(void) {
    return gp != NULL && G.baseline && (G.seq == SEQ_GAME || G.seq == SEQ_BATTLE || G.seq == SEQ_MAP_CHANGE) &&
           !ssBattleBusy() && !modeHold();
}

/* a new area: its own flags start again (swReInit); not a change to send */
static void ownDiffsArea(void) {
    char myArea[4];
    if (worldHost()) {
        return; /* (playing together the new area goes out as one of the world's ops, W_AREA, its flags whole) */
    }
    area(gp->currentMapName, myArea);
    if (memcmp(myArea, G.shadow.area, 4) != 0) {
        memcpy(G.shadow.lswf, gp->lswf, sizeof(G.shadow.lswf));
        memcpy(G.shadow.lsw, gp->lsw, sizeof(G.shadow.lsw));
        memcpy(G.shadow.area, myArea, 4);
        takeHeldAreaWords(myArea); /* (another player's changes here, made before this game came) */
    }
}

/* before the shadow is rebased on a whole progress taken: this game's changes not yet sent, out first (the
   frame's own sendDiffs would have sent them at its end; the rebase swallowed them, and the other games never
   had them until a drift check's whole merge) */
static void ownDiffsOut(void) {
    if (ownDiffsOk() && ssNetConnected() && !G.watch) {
        ownDiffsArea();
        sendDiffs();
    }
}

/* the whole progress to a player (SS_ALL: every one) */
static void sendSnapshot(int to) {
    if (modeHold()) {
        /* (a versus fight's, a raid's or a mode's lent loadout isn't anyone's progress: a guest's ask for the
           host's again, a session's merge, wait for the file's own back) */
        G.snapOwed |= 1u << (to >= 1 && to <= SS_PLAYERS ? to : 0);
        if (to == SS_ALL) {
            ssLog("the whole progress for every player held: a mode's under way (sent when it's over)");
        } else {
            ssLog("the whole progress for player %d held: a mode's under way (sent when it's over)", to);
        }
        return;
    }
    if (ssNetIsHost() && getenv("TTYD_SYNC_NO_SNAPSHOT") != NULL) {
        /* (tests: a host whose progress never comes, so a guest's join stops at that step and says so) */
        if (to == SS_ALL) {
            ssLog("test: the whole progress for every player not sent");
        } else {
            ssLog("test: the whole progress for player %d not sent", to);
        }
        return;
    }
    if (worldHost()) {
        worldSnapshot(to); /* (playing together: the host's whole world at its revision) */
        return;
    }
    if (worldGuest()) {
        worldHello(); /* (a guest playing together has no progress of its own to give: what its mirror holds) */
        return;
    }
    if (to == SS_ALL ? !progressAny() : !progressCrosses(to)) {
        ssLog("the whole progress isn't sent: each file is its player's own here");
        return;
    }
    if (!coopTogether()) {
        portMemberMendNow(); /* (by this file's own counts, before another's are in them) */
    }
    readProgress(&G.scratch);
    challengeOut(&G.scratch);
    ownRanks(&G.scratch.stats, G.scratch.gsw, G.scratch.gswf); /* (before the pick is heard too, as challengeOut) */
    ownSnapshotSend(to, &G.scratch);
    if (to == SS_ALL) {
        ssLog("sent the whole progress for the merge (story %d)", G.scratch.gsw0);
    } else {
        ssLog("sent the whole progress to player %d for the merge (story %d)", to, G.scratch.gsw0);
    }
}

/* a map's name from another game, fit to warp to or to load: a name of this game's world (letters, digits and
   '_' within cap; one mapDataPtr finds: a name it doesn't know would load nothing) */
int ssMapNameOk(const char* s, size_t cap) {
    char name[32];
    size_t i;
    for (i = 0; i < cap && s[i] != 0; i++) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
            return 0;
        }
    }
    if (i == 0 || i >= cap || i >= sizeof(name)) {
        return 0;
    }
    memcpy(name, s, i);
    name[i] = 0;
    return mapDataPtr(name) != NULL;
}

static void lookForget(int player); /* statesync_modes_pc.inc: their Wardrobe colours */
static void lookSession(int player, int fresh);
static void raidSession(int player);
static void lookForgetAll(void);
static void forgetPlayer(int p) {
    if (p >= 1 && p <= SS_PLAYERS) {
        G.pl[p].count = 0;
        portNetSmoothReset(&G.pl[p].smooth);
        memset(G.pl[p].ease, 0, sizeof(G.pl[p].ease));
    }
}

static void joinMenuBegin(int player);
/* a guest: the host's session count for player number q (its PLAYER word, its roster): a new one (another device
   in that number now, its clock its own) forgets what this game had of that number's, else its words could all
   seem older */
unsigned ssPlayerEpoch(int player) {
    return player >= 1 && player <= SS_PLAYERS ? G.sessEpoch[player] : 0;
}

static void epochHeard(int q, uint32_t epoch) {
    if (q < 2 || q > SS_PLAYERS || q == ssNetMe() || epoch == G.sessEpoch[q]) {
        return;
    }
    if (G.sessEpoch[q] != 0) {
        ssLog("peer: player %d's session is new (the host's count %u -> %u): their words start again", q,
              G.sessEpoch[q], epoch);
    }
    G.pl[q].renewed = G.sessEpoch[q] != 0;
    G.sessEpoch[q] = epoch;
    forgetPlayer(q);
    G.pl[q].titleAnew = 1; /* (what the one before in that number played) */
    lookForget(q); /* (another game in that number: its Wardrobe colours are its own to say) */
}

/* the roster (SS_R_ROSTER): who's in the room, by number, with their session count and name: the host's, to a
   new player at once and to everyone on any change, so a name is known before that player's first word comes
   through the host (it took seconds, and a player there a moment never had one) */
typedef struct RosterEntry {
    uint8_t player, in;
    uint16_t day; /* the host's entry: its day (portLockstepDay), the guests' daily content's day too */
    uint32_t epoch;
    char name[SS_NAME];
} RosterEntry;
static void rosterSend(int to);
static void rosterRel(int from, const uint8_t* p, size_t n);

static void worldSessionNew(void);
static int worldShadowOwned(void);

void ssOnSession(int player, int fresh) {
    /* (a session, new or again: this game's place to it at once, never held as the same) */
    sPO[0].haveSent = sPO[0].wentN = 0;
    if (player >= 1 && player <= SS_PLAYERS) {
        sPO[player].haveSent = sPO[player].wentN = 0;
    }
    if (player >= 2 && player <= SS_PLAYERS) {
        int p;
        for (p = 0; p < SS_PLAYERS - 1; p++) {
            sPass[player - 2][p].count = sPass[p][player - 2].count = 0;
            sPass[player - 2][p].still = sPass[p][player - 2].still = 0;
        }
    }
    if (fresh && !ssNetIsHost() && player == 1) {
        worldSessionNew(); /* (the host's deltas from before it are gone: its whole world comes again) */
    }
    ssBattleSession(player, fresh);
    coopSession(player, fresh);
    resyncSession(player, fresh);
    lookSession(player, fresh);
    raidSession(player);
    wireSession(player, fresh);
    joinMenuBegin(player);
    if (fresh) {
        coopAwayForget(player); /* (a game started again never says it's back: it is) */
        forgetPlayer(player);
        worldHoldsClear(player);
        if (ssNetIsHost() && player >= 1 && player <= SS_PLAYERS) {
            G.sessEpoch[player]++; /* (the guests hear it in the roster and this game's words: they forget that number's) */
            rosterSend(player);    /* (the new one: every name now; the others get it at the frame's look, rosterFrame) */
        } else if (!ssNetIsHost()) {
            sHostGen++; /* (a new session with the host: its counts' sequence starts again) */
        }
        ssRoomHeldSend(); /* (the defeat records this game keeps: the new one's, and the others', told again) */
        if (G.baseline) {
            /* this game's changes not sent yet go to the others first (the new one's merge has them);
               (in a shared battle the diffs wait: the new one's merge takes them twice then) */
            /* (not while a mode holds the progress: the pouch is a lent loadout then, and its difference
               from the file's own would go out as gains; the shadow is rebased when the mode ends) */
            if (ssNetIsHost() && !ssBattleBusy() && gp != NULL && G.seq == SEQ_GAME && !modeHold()) {
                G.except = player;
                sendDiffs();
                G.except = 0;
            }
            if (!G.watch && !ssNetIsHost() && !coopPickHeard()) {
                sJoinProgress = G.frame + JOIN_PICK_FRAMES; /* (joinProgressFrame) */
            } else if (!G.watch && !worldHost()) {
                sendSnapshot(player); /* (a watcher's progress isn't anyone's, nor a co-op guest's) */
            } else if (G.watch && player == 1 && coopTogether()) {
                worldHello(); /* (a watcher with its file already: the host's whole world, or the deltas it missed) */
            }
            /* (playing together the host waits for the guest's word on what its mirror holds, SS_R_WHAVE, or its
               own file at its join: the deltas it missed, or the whole world; statesync_world_pc.inc) */
            if (!modeHold() && !worldShadowOwned()) {
                readProgress(&G.shadow); /* (what changed while apart is in the merge, not sent again) */
                G.paidPieces = G.paidCoins = 0;
            }
        }
    } else if (player >= 1 && player <= SS_PLAYERS && !coopTogether()) {
        /* a session resumed, each their own game: the two progresses merged again both ways, as a
           new session's are. While the link was down a whole progress taken here (a merge kept for after a battle)
           rebased the shadow over this game's own change, which couldn't go out (ownDiffsOut: not connected); the
           resumed link's backlog never had it and the digests called it a drift at the next two. Done at the next free frame
           (resumeMergeFrame); playing together the guest's auto resync takes the host's world instead */
        sResumeMerge |= 1u << player;
    }
}

/* a guest just in the room: the host's session goes on with what the room plays (C_PICK), a moment after this game's own
   begins here. Its own progress waits for that word: sent at once, it went into the file of a host in the middle of a
   quiz (an older host takes it). A host with nothing picked yet says none: a second, then as before */
static void joinProgressFrame(void) {
    if (sJoinProgress == 0 || (!coopPickHeard() && (int)(G.frame - sJoinProgress) < 0)) {
        return;
    }
    sJoinProgress = 0;
    if (G.baseline && !G.watch && ssNetConnected()) {
        sendSnapshot(1);
    }
}

/* the resumed sessions' merges (ssOnSession): once this game's own changes may go out, those first (to everyone:
   the merge below must not count them again), then its whole progress to that player; their digests are compared
   only once they've taken it (sProgressMark). Their game does the same, so both end the same */
static void resumeMergeFrame(void) {
    int p;
    if (sResumeMerge == 0) {
        return;
    }
    if (coopTogether() || G.watch) {
        sResumeMerge = 0; /* (playing together: the auto resync's; a watcher's progress isn't anyone's) */
        return;
    }
    if (!G.baseline || !ownDiffsOk() || G.seq != SEQ_GAME || !ssNetConnected()) {
        return; /* (no file, a battle or a mode: when it's over) */
    }
    ownDiffsArea();
    sendDiffs();
    for (p = 1; p <= SS_PLAYERS; p++) {
        if ((sResumeMerge & (1u << p)) && ssNetLinked(p)) {
            sResumeMerge &= ~(1u << p);
            if (!progressCrosses(p)) {
                continue;
            }
            ssLog("net: session with player %d resumed: the progress merged again both ways", p);
            sendSnapshot(p);
            sProgressMark[p] = ssNetRelMark(p);
        } else if (!ssPlayerIn(p)) {
            sResumeMerge &= ~(1u << p);
        }
    }
}

/* what comes during a shared battle or scene, but for the battle: kept until it's over (both games
   must stay alike while it runs). Once anything waits, everything of these kinds after it waits behind it:
   they're taken in the order they came, never a newer one before an older (an older absolute word or count
   taken last would undo the newer). */
typedef struct Deferred {
    struct Deferred* next;
    int from;
    int type;
    unsigned gen; /* the session it came in (sHostGen) */
    int floor;    /* the floor its sender stood on then (sRelFloor) */
    size_t n;
    uint8_t data[1];
} Deferred;
static Deferred *sDeferHead, *sDeferTail;
static size_t sDeferBytes; /* (what's kept: a peer that floods one battle with messages can't take all the memory) */
#define DEFER_MAX (16u << 20)
static int sFlushing; /* flushDeferred is taking the queue's head: it isn't queued again behind itself */

static void deferRel(int from, int type, const uint8_t* p, size_t n) {
    Deferred* d;
    if (sDeferBytes + n > DEFER_MAX) {
        static int sSaid;
        if (!sSaid) {
            sSaid = 1;
            ssLog("over 16 MB of messages kept for after a battle: player %d's type %d and later ones left out", from,
                  type);
        }
        return;
    }
    d = (Deferred*)malloc(sizeof(Deferred) + n);
    if (d == NULL) {
        return;
    }
    if (gp != NULL && gp->inBattle && !ssBattleBusy() && type < SS_R_NPC_DEAD) {
        /* (said once for the first progress kept: a room's news kept before it doesn't hide it, as it did when
           the host's room came first under load, online_fuzz_rank_in_battle) */
        const Deferred* q = sDeferHead;
        while (q != NULL && q->type >= SS_R_NPC_DEAD) {
            q = q->next;
        }
        if (q == NULL) {
            ssLog("player %d's progress kept for after this game's own battle (type %d)", from, type);
        }
    }
    sDeferBytes += n;
    d->next = NULL;
    d->from = from;
    d->type = type;
    d->gen = sRelGen;
    d->floor = sRelFloor;
    d->n = n;
    memcpy(d->data, p, n);
    if (sDeferTail != NULL) {
        sDeferTail->next = d;
    } else {
        sDeferHead = d;
    }
    sDeferTail = d;
}

static void deferClear(void) {
    while (sDeferHead != NULL) {
        Deferred* d = sDeferHead;
        sDeferHead = d->next;
        free(d);
    }
    sDeferTail = NULL;
    sDeferBytes = 0;
}

/* a message of the kinds kept (the progress's, the room's) that can't be taken now: a shared battle or scene,
   a mode's lent loadout, a battle here (its pouch and the room are the battle's until it ends), no file's
   game yet (the progress's: its whole merge first) */
static int relMustWait(int type) {
    return ssBattleBusy() || modeHold() || (gp != NULL && gp->inBattle) || (type < SS_R_NPC_DEAD && !G.baseline);
}

static void takeRel(int from, int type, const uint8_t* p, size_t n);

int ssNewsWaiting(void) {
    return sDeferHead != NULL;
}

static void flushDeferred(void) {
    const unsigned gen = sRelGen;
    const int floor = sRelFloor;
    while (sDeferHead != NULL && !relMustWait(sDeferHead->type)) {
        Deferred* d = sDeferHead;
        sDeferHead = d->next;
        if (sDeferHead == NULL) {
            sDeferTail = NULL;
        }
        sDeferBytes -= d->n;
        sFlushing = 1;
        sRelGen = d->gen;
        sRelFloor = d->floor;
        if (!(ssNetIsHost() && worldRefuse(d->from, d->type))) {
            /* (kept while a mode held the world, when the refusal has nothing to go by: asked again now) */
            takeRel(d->from, d->type, d->data, d->n);
        }
        sFlushing = 0;
        free(d);
    }
    sRelGen = gen;
    sRelFloor = floor;
}

void ssProgressRebase(void) {
    /* (the world's host: its shadow is the world as sent, changed by worldOut alone; a rebase would keep a change
       from every guest's mirror, and the next delta's hash would differ: statesync_world_pc.inc) */
    if (G.baseline && gp != NULL && !worldShadowOwned()) {
        uint8_t kept[0x800];
        int i;
        memcpy(kept, G.shadow.gsw, sizeof(kept));
        readProgress(&G.shadow);
        weekPieceWaits();
        G.shadow.starPieces = (int16_t)(G.shadow.starPieces - G.paidPieces); /* (this file's own gain: the next change) */
        G.shadow.coins = (int16_t)(G.shadow.coins - G.paidCoins);
        for (i = 0; i < 0x800 && coopGuestRole(); i++) {
            if (hostWord(i)) {
                /* (the host's, as last taken: this game's copy of the host's scene set its own (the Puni counter's
                   0 in mri_03), and rebased on it the put-back in sendDiffs kept that 0: s51-010's DRIFT) */
                gp->gsw[i] = G.shadow.gsw[i] = kept[i];
            }
        }
    }
}

/* a mode under way gave this player's own file Star Pieces (the week's raid). Its end takes the file as it stands for
   nobody's change, as what was lent went back: with each in their own game the others never heard of the piece, and the
   host's counts took it from its player again within 5 seconds. Coins too where this game alone pays them: a raid's fight
   that every player shares pays each game the same, one that a guest won without the host pays that guest. The piece is
   the week's: every other player's game may have been given it by the same raid (weekPieceSame) */
void portStateSyncPaid(int starPieces, int week, int coins) {
    if (G.on && !G.watch && modeHold()) {
        G.paidPieces = (int16_t)(G.paidPieces + starPieces);
        G.paidCoins = (int16_t)(G.paidCoins + coins);
        if (starPieces != 0) {
            G.pieceWeek = (int16_t)(week + 1);
        }
    }
}

/* versus fights: with one player at a time; the host takes a guest's when it isn't sharing one with
   another. (A shared battle's and a scene's are any player's: statesync_battle_pc.c sorts them.) */
static int battleFrom(int from) {
    if (from == G.battlePeer) {
        return 1;
    }
    /* (not one out of this room while the one it's with is in it: pickBattlePeer keeps that one, and the two took
       turns each frame or so, a guest back from a drop mid-fight replaying its steps: mp_online_goons_quiet3) */
    if (ssNetIsHost() && !ssBattleBusy() && !(G.battlePeer >= 2 && hereIn(G.battlePeer) && !hereIn(from))) {
        ssLog("battle: now with player %d (was %d)", from, G.battlePeer);
        G.battlePeer = from;
        return 1;
    }
    return 0;
}

static void takeRel(int from, int type, const uint8_t* p, size_t n) {
    if ((type >= SS_R_PIECE && type <= SS_R_SHOP) || type == SS_R_FRIEND) {
        wireRel(from, type, p, n); /* (0.7.1's: never deferred, never passed on) */
        return;
    }
    if (type == SS_R_COOP) {
        coopRel(from, p, n);
        return;
    }
    if (type == SS_R_COOP_SAVE) {
        coopSaveRel(from, p, n);
        return;
    }
    if (type == SS_R_ROSTER) {
        rosterRel(from, p, n); /* (the host's word on who's in the room: never deferred) */
        return;
    }
    if (type == SS_R_COOP_ACT) {
        coopActRel(from, p, n); /* (a guest's field action, the host's answer: never deferred, never passed on) */
        return;
    }
    if (type == SS_R_PING) {
        coopPingRel(from, p, n); /* (an arrow: never deferred; the host passes a guest's on) */
        return;
    }
    if (type < SS_R_BATTLE && (relMustWait(type) || (sDeferHead != NULL && !sFlushing))) {
        /* (no file's game here yet: the other's progress waits for it, its whole merge first; a battle here,
           shared or this player's own: the progress and the room's news for the field after; something older
           waiting: this one behind it) */
        deferRel(from, type, p, n);
        return;
    }
    if (type == SS_R_WORLD || type == SS_R_WSNAP) {
        if (from != 1) {
            return; /* (only the host's own word is the world) */
        }
        if (type == SS_R_WORLD) {
            worldRel(p, n);
        } else {
            worldSnapRel(p, n);
        }
    } else if (type == SS_R_WHAVE) {
        worldHaveRel(from, p, n);
    } else if (type == SS_R_DEAD_HELD) {
        ssRoomHeldRel(from, p, n); /* (whose list it is matters: statesync_room_pc.c) */
    } else if (type == SS_R_ROOM_ASK) {
        ssRoomAskRel(from, p, n);
    } else if (type == SS_R_ROOM_STATE) {
        if (from == 1) {
            ssRoomStateRel(p, n);
        }
    } else if (type >= SS_R_NPC_DEAD && type < SS_R_BATTLE) {
        ssRoomRel(from, type, p, n);
    } else if (type >= SS_R_MODES && type < SS_R_MODES_END) {
        ssModesRel(from, type, p, n); /* (the party modes: statesync_modes_pc.c) */
    } else if (type == SS_R_BATTLE || type == SS_R_SETTINGS) {
        if (type == SS_R_BATTLE && ssNetIsHost() && !ssBattleBusy()) {
            (void)battleFrom(from); /* (the one a scene or a versus fight would be with) */
        }
        ssBattleRel(from, type, p, n);
    } else if (type == SS_R_SCENE) {
        ssBattleRel(from, type, p, n); /* (a scene pulls in every player: up to three pull this game) */
    } else if (type >= SS_R_BATTLE) {
        if (battleFrom(from)) {
            ssBattleRel(from, type, p, n);
        } else {
            ssLog("battle: player %d's message (type %d) while sharing with player %d: not taken", from, type,
                  G.battlePeer);
        }
    } else if (progressTaken(from, type, p, n)) { /* (asked as it is taken: one that waited, by what is played now) */
        sRelFrom = from;
        applyRel(type, p, n);
        sRelFrom = 0;
    }
}

/* the host: a guest's message the others need too, tagged with where it came from (urgent: a place whose
   player's state changed, at once in a room as its own player sent it) */
static void forward(int origin, unsigned to, int rel, int type, const uint8_t* p, size_t n, const char* map, int urgent) {
    uint8_t buf[2 + 65536];
    uint8_t* m = n + 2 <= sizeof(buf) ? buf : (uint8_t*)malloc(n + 2);
    int q;
    if (m == NULL) {
        return;
    }
    m[0] = (uint8_t)origin;
    m[1] = (uint8_t)type;
    memcpy(m + 2, p, n);
    for (q = 2; q <= SS_PLAYERS; q++) {
        if (q == origin || !(to & (1u << q)) || (rel && progressType(type) && !progressCrosses(q))) {
            continue;
        }
        if (rel) {
            ssNetSendRelTo(q, SS_R_FWD, m, n + 2);
        } else if (ssNetLinked(q) && (map == NULL || (G.pl[q].info.valid && !strncmp(G.pl[q].info.map, map, 16)))) {
            if (urgent) {
                ssNetSendToNow(q, SS_MSG_FWD, m, n + 2);
            } else {
                ssNetSendTo(q, SS_MSG_FWD, m, n + 2);
            }
        }
    }
    if (m != buf) {
        free(m);
    }
}

/* the reliable ones every game takes: the progress (the host is where they all meet), the rooms' */
/* (the host hand-off's words, statesync_modes_pc.inc's M_HANDOFF: between a guest and the host alone, never passed
   on: a guest's answer carries its relay ticket) */
#define SS_R_HANDOFF_WORD (SS_R_MODES + 6)
static int shared(int type) {
    return (progressType(type) && type <= SS_R_STATS) || (type >= SS_R_NPC_DEAD && type <= SS_R_DEAD_HELD) ||
           (type >= SS_R_MODES && type < SS_R_MODES_END && type != SS_R_HANDOFF_WORD && type != SS_R_FRIEND);
}

/* the host: a guest's message for other players (to: by bit, player p 1 << (p - 1)): this game's
   taken here, the others' passed on tagged with its origin */
static void passOn(int origin, unsigned to, int type, const uint8_t* p, size_t n) {
    uint8_t buf[2 + 4096];
    uint8_t* m = n + 2 <= sizeof(buf) ? buf : (uint8_t*)malloc(n + 2);
    int q;
    if (m == NULL) {
        return;
    }
    m[0] = (uint8_t)origin;
    m[1] = (uint8_t)type;
    memcpy(m + 2, p, n);
    for (q = 2; q <= SS_PLAYERS; q++) {
        if ((to & (1u << (q - 1))) && q != origin) {
            ssNetSendRelTo(q, SS_R_FWD, m, n + 2);
        }
    }
    if (m != buf) {
        free(m);
    }
    if (to & 1u) {
        takeRel(origin, type, p, n);
    }
}

void ssBattleSendTo(unsigned mask, int type, const void* p, size_t n) {
    const int me = ssNetMe();
    int q;
    if (me >= 1 && me <= SS_PLAYERS) {
        mask &= ~(1u << (me - 1));
    }
    if (mask == 0) {
        return;
    }
    if (ssNetIsHost()) {
        for (q = 2; q <= SS_PLAYERS; q++) {
            if (mask & (1u << (q - 1))) {
                ssNetSendRelTo(q, type, p, n);
            }
        }
    } else if (mask == 1u) {
        ssNetSendRelTo(1, type, p, n); /* (the host's alone: as it is) */
    } else {
        /* (for other guests too: once to the host, which passes it on) */
        uint8_t buf[2 + 4096];
        uint8_t* m = n + 2 <= sizeof(buf) ? buf : (uint8_t*)malloc(n + 2);
        if (m == NULL) {
            return;
        }
        m[0] = (uint8_t)(0x80u | (mask & 0x0Fu));
        m[1] = (uint8_t)type;
        memcpy(m + 2, p, n);
        ssNetSendRelTo(1, SS_R_FWD, m, n + 2);
        if (m != buf) {
            free(m);
        }
    }
}

void ssOnRel(int from, int type, const uint8_t* p, size_t n) {
    sRelGen = sHostGen; /* (it came in this session: a queued one keeps its own) */
    sRelFloor = ssFloorOf(type == SS_R_FWD && !ssNetIsHost() && n >= 1 ? p[0] : from);
    if (type == SS_R_FWD ? n >= 2 && !relCrosses(ssNetIsHost() ? from : p[0], p[1], p + 2, n - 2)
                         : !relCrosses(from, type, p, n)) {
        return; /* (what the host's world alone has, in a room where each is in their own: port/progress_share.h) */
    }
    if (type == SS_R_FWD) {
        if (ssNetIsHost() && from >= 2 && from <= SS_PLAYERS && n >= 2 && (p[0] & 0x80u)) {
            if (p[1] != SS_R_BATTLE && p[1] != SS_R_SCENE) {
                /* (all ssBattleSendTo sends this way. Anything else inside would pass by every check on what a guest
                   may say: the world's story, items and coins are the host's) */
                static unsigned sLeftOut;
                if (sLeftOut++ < 4) {
                    ssLog("player %d's message for others holds one of type %d: left out", from, p[1]);
                }
                return;
            }
            passOn(from, p[0] & 0x0Fu, p[1], p + 2, n - 2); /* (a guest's battle message for others) */
        } else if (!ssNetIsHost() && from == 1 && n >= 2 && p[0] >= 2 && p[0] <= SS_PLAYERS && p[0] != ssNetMe() &&
                   !wireOneLink(p[1])) {
            takeRel(p[0], p[1], p + 2, n - 2);
        }
        return;
    }
    if (ssNetIsHost() && worldRefuse(from, type)) {
        return; /* (playing together: a guest's progress is never the world's) */
    }
    if (ssNetIsHost() && progressType(type) && !progressTaken(from, type, p, n)) {
        return; /* (nor passed on, nor said back) */
    }
    if (ssNetIsHost() && from >= 2 && shared(type) && !(type == SS_R_SNAPSHOT && coopTogether())) {
        forward(from, ~0u, 1, type, p, n, NULL, 0);
    }
    takeRel(from, type, p, n);
    if (ssNetIsHost() && from >= 2 && (type == SS_R_GSWF || type == SS_R_GSW || type == SS_R_LSWF || type == SS_R_LSW)) {
        /* (and back to the guest it came from, the same words: the host's own older change to them may have
           crossed it on the way and put that guest's back, while the host took the guest's and, its shadow the
           same, never sent it again: s51-011, a guest's LSW(1) 1 where the host and the others had its own 2, an
           area DRIFT at nok_01. Taken again there it's the value it already has, or the crossing healed) */
        ssNetSendRelTo(from, type, p, n);
    }
}

/* ---- the players' places ---- */

static const char* poseModel(s32 pose) {
    if (pose < 0) {
        return "";
    }
    return animPoseGetAnimBaseDataPtr(pose)->fileName;
}

/* ---- the players' names and Lua mods ---- */

/* A name as it came (at most cap bytes, maybe not ended) as one this game shows: whole UTF-8
 * characters only, no control characters (C0, DEL, C1, the line and paragraph separators, the
 * direction overrides), no markup the game's text or the menus read (< > { }), no spaces at its
 * ends, at most size - 1 bytes. */
static void cleanName(const char* in, size_t cap, char* out, size_t size) {
    const unsigned char* p = (const unsigned char*)in;
    const unsigned char* end = p;
    size_t n = 0;
    while ((size_t)(end - p) < cap && *end != '\0') {
        end++;
    }
    while (p < end && n + 1 < size) {
        unsigned c = *p;
        int len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        int k, ok = len > 0 && p + len <= end;
        for (k = 1; ok && k < len; k++) {
            ok = (p[k] & 0xC0) == 0x80;
        }
        if (!ok) {
            p++; /* (not UTF-8: left out) */
            continue;
        }
        if (len > 1) {
            c &= len == 2 ? 0x1F : len == 3 ? 0x0F : 0x07;
            for (k = 1; k < len; k++) {
                c = (c << 6) | (p[k] & 0x3F);
            }
        }
        if (!(c < 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0) || c == '<' || c == '>' || c == '{' || c == '}' ||
              c == 0x2028 || c == 0x2029 || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) ||
              (len == 2 && c < 0x80) || (len == 3 && c < 0x800) || (len == 4 && c < 0x10000) ||
              (c >= 0xD800 && c <= 0xDFFF) || c > 0x10FFFF || (c == ' ' && n == 0))) {
            if (n + (size_t)len + 1 > size) {
                break;
            }
            memcpy(out + n, p, (size_t)len);
            n += (size_t)len;
        }
        p += len;
    }
    while (n > 0 && out[n - 1] == ' ') {
        n--;
    }
    out[n] = '\0';
}

/* this game's player's name: the Online tab's "Your name" ($TTYD_SYNC_NAME: tests, the headless
   build), cleaned as the others' are */
static const char* ownName(void) {
    static char sName[SS_NAME];
    const char* name = getenv("TTYD_SYNC_NAME");
#ifdef TTYD_BACKEND_AURORA
    if (name == NULL) {
        name = portOnlineMenuName();
    }
#endif
    cleanName(name != NULL ? name : "", name != NULL ? 64 : 1, sName, sizeof(sName)); /* ("": its one byte) */
    return sName;
}

static const char* ownLua(void) {
#ifdef PORT_MODS
    return portLuaHash();
#else
    return "";
#endif
}

/* the host: the roster as it is now (entries by number, 1..SS_PLAYERS) */
static void rosterFill(RosterEntry r[SS_PLAYERS]) {
    int q;
    memset(r, 0, sizeof(RosterEntry) * SS_PLAYERS);
    for (q = 1; q <= SS_PLAYERS; q++) {
        RosterEntry* e = &r[q - 1];
        e->player = (uint8_t)q;
        e->in = (uint8_t)(q == 1 || ssNetLinked(q));
        e->epoch = G.sessEpoch[q];
        e->day = (uint16_t)(q == 1 ? portLockstepDay() : 0);
        snprintf(e->name, sizeof(e->name), "%s", q == 1 ? ownName() : e->in ? G.pl[q].name : "");
    }
}

static void rosterSend(int to) {
    RosterEntry r[SS_PLAYERS];
    if (!ssNetIsHost()) {
        return;
    }
    rosterFill(r);
    ssNetSendRelTo(to, SS_R_ROSTER, r, sizeof(r));
}

/* the host, each frame: the roster to everyone when anything in it changed (a player in or out, a new session, a
   name first heard or changed) */
static void rosterFrame(void) {
    RosterEntry r[SS_PLAYERS];
    unsigned long long h;
    if (!ssNetIsHost() || !ssNetConnected()) {
        return;
    }
    rosterFill(r);
    h = fnv(r, sizeof(r), 0xCBF29CE484222325ull);
    if (h != G.rosterHash) {
        G.rosterHash = h;
        ssNetSendRelTo(SS_ALL, SS_R_ROSTER, r, sizeof(r));
    }
}

/* a guest: the host's roster */
static void rosterRel(int from, const uint8_t* p, size_t n) {
    size_t at;
    int newcomer = 0;
    if (from != 1 || ssNetIsHost()) {
        return;
    }
    for (at = 0; at + sizeof(RosterEntry) <= n; at += sizeof(RosterEntry)) {
        RosterEntry e;
        Other* o;
        char name[SS_NAME];
        memcpy(&e, p + at, sizeof(e));
        if (e.player < 1 || e.player > SS_PLAYERS || e.player == ssNetMe()) {
            continue;
        }
        o = &G.pl[e.player];
        if (e.player != 1 && e.in && (!o->rosterIn || e.epoch != G.sessEpoch[e.player])) {
            newcomer = 1; /* (another guest in the room, or a new session in that number) */
        }
        if (e.player != 1) {
            epochHeard(e.player, e.epoch);
        } else if (e.day != 0 && e.day != portLockstepDayOverride) {
            /* (the host's day: the daily shop's shelves, the day's climb and puzzle the same in both games) */
            portLockstepDayOverride = e.day;
            ssLog("online: the host's day (%u) is this game's daily content's day", (unsigned)e.day);
        }
        o->rosterIn = e.in != 0;
        cleanName(e.name, sizeof(e.name), name, sizeof(name));
        if (o->rosterIn && name[0] != '\0' && strcmp(name, o->name) != 0) {
            snprintf(o->name, sizeof(o->name), "%s", name);
            ssLog("peer: player %d's name: \"%s\" (the host's roster)", e.player, name);
        }
    }
    if (newcomer) {
        ssRoomHeldSend(); /* (the defeat records this game keeps, for the new one: statesync_room_pc.c) */
    }
}

int ssPlayerIn(int p) {
    if (p < 1 || p > SS_PLAYERS || p == ssNetMe() || !ssNetConnected()) {
        return 0;
    }
    if (ssNetIsHost() || p == 1) {
        return ssNetLinked(p);
    }
    return G.pl[p].rosterIn;
}

/* the Playbill's title worn (statesync.h): an id is letters, digits, '.', '_' and '-' only; anything else, none */
static const char* (*sTitleOwn)(void);
static const char* (*sTitleName)(const char* id);

static void titleClean(const char* in, char* out, size_t size) {
    size_t i;
    out[0] = '\0';
    for (i = 0; in[i] != '\0'; i++) {
        const char c = in[i];
        if (i + 1 >= size || !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                               c == '.' || c == '_' || c == '-')) {
            return;
        }
    }
    snprintf(out, size, "%s", in);
}

void portStateSyncTitleSource(const char* (*own)(void), const char* (*nameOf)(const char* id)) {
    sTitleOwn = own;
    sTitleName = nameOf;
}

const char* portStateSyncPlayerTitle(int player) {
    static char sOwn[SS_NAME];
    if (!G.on || player < 1 || player > SS_PLAYERS) {
        return "";
    }
    if (player == ssNetMe()) {
        titleClean(sTitleOwn != NULL ? sTitleOwn() : "", sOwn, sizeof(sOwn));
        return sOwn;
    }
    return G.pl[player].info.valid || G.pl[player].rosterIn ? G.pl[player].title : "";
}

const char* portStateSyncTitleOwn(void) {
    static char sOwn[SS_NAME];
    titleClean(sTitleOwn != NULL ? sTitleOwn() : "", sOwn, sizeof(sOwn));
    return sOwn;
}

const char* portStateSyncPlayerTitleShown(int player) {
    const char* id = portStateSyncPlayerTitle(player);
    const char* name = id[0] != '\0' && sTitleName != NULL ? sTitleName(id) : NULL;
    return name != NULL ? name : ""; /* (an id this game doesn't know, a newer game's: none) */
}

const char* portStateSyncPlayerName(int player) {
    if (!G.on || player < 1 || player > SS_PLAYERS) {
        return "";
    }
    if (player == ssNetMe()) {
        return ownName();
    }
    /* (kept while they're quiet: a shared battle's wait for them is when their messages stop) */
    return G.pl[player].info.valid || G.pl[player].rosterIn ? G.pl[player].name : "";
}

/* The release's font: Latin-1 on the US and EU releases, ASCII on the JP one (its font's
   Shift-JIS has no Latin-1); '?' for what it can't show (pause_online_aurora.c's gameText) */
void portStateSyncPlayerNameShown(int player, char* out, size_t size) {
    const unsigned char* p = (const unsigned char*)portStateSyncPlayerName(player);
    const unsigned char* end = p + strlen((const char*)p); /* (an end the analyzer can see) */
    const int jp = strcmp(PORT_GAME_ID, "G8MJ01") == 0;
    size_t n = 0;
    if (size == 0) {
        return;
    }
    if (portStreamerMode() && player != ssNetMe() && *p != '\0') {
        /* 0.6.0's streamer mode (port/include/port/online_social.h): another player's name never on screen */
        snprintf(out, size, portTrGame("Player %d"), player);
        return;
    }
    while (p < end && n + 1 < size) {
        unsigned c = *p++;
        if (c >= 0x80) {
            int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
            c &= more == 3 ? 0x07 : more == 2 ? 0x0F : 0x1F;
            for (; more > 0 && p < end && (*p & 0xC0) == 0x80; more--) {
                c = (c << 6) | (*p++ & 0x3F);
            }
        }
        if ((jp && (c >= 0x80 || c == '\\' || c == '`')) || c > 0xFF) {
            c = '?';
        }
        out[n++] = (char)c;
    }
    out[n] = '\0';
}

int portStateSyncLuaSame(void) {
    int p;
    if (!G.on) {
        return 1;
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (p != ssNetMe() && present(p) && strcmp(G.pl[p].lua, ownLua()) != 0) {
            return 0;
        }
    }
    return 1;
}

int portStateSyncAllTravel(void) {
    int p;
    if (!G.on) {
        return 1;
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        /* (every linked player, by their travel setting as last heard: one quiet a while, loading a room or a
           battle, was left out as gone by present()'s 2 s and fast travel went on for all while they had it off.
           Asked only apart, not playing together, where no seats are held) */
        const int linked = ssNetIsHost() || p == 1 ? ssNetLinked(p) : ssNetLinked(1);
        if (p != ssNetMe() && linked && G.pl[p].info.valid && !G.pl[p].info.watch && !G.pl[p].travel) {
            return 0;
        }
    }
    return 1;
}

/* ---- a room's diet (statesync_net_pc.c "a room's batches"): what this game's place costs the relay ---- */

/* two places the same, but for the clock and the room's frame count (motion 0: and but for where each
   character is, which way, its pose: the player's state alone). Every message is built from zeros, so its
   bytes compare whole */
static int playerSame(const PlayerMsg* a, const PlayerMsg* b, int motion) {
    static PlayerMsg sSameX, sSameY;
    int k;
    sSameX = *a;
    sSameY = *b;
    sSameX.ms = sSameY.ms = 0;
    sSameX.roomFrames = sSameY.roomFrames = 0;
    sSameX.marioPad = sSameY.marioPad = 0; /* (another every frame: a host standing still would send every place) */
    sSameX.sameMs = sSameY.sameMs = 0; /* (its wait, backing off: no change of the player's) */
    memset(sSameX.stands, 0, sizeof(sSameX.stands)); /* (nor how long they have stood there) */
    memset(sSameY.stands, 0, sizeof(sSameY.stands));
    memset(sSameX.standsHelper, 0, sizeof(sSameX.standsHelper));
    memset(sSameY.standsHelper, 0, sizeof(sSameY.standsHelper));
    if (!motion) {
        PlayerMsg* m[2] = {&sSameX, &sSameY};
        int i;
        for (i = 0; i < 2; i++) {
            PlayerMsg* q = m[i];
            q->x = q->y = q->z = q->dir = 0.0f;
            q->px = q->py = q->pz = q->pdir = 0.0f;
            q->lx = q->ly = q->lz = q->ldir = 0.0f;
            memset(q->model, 0, sizeof(q->model));
            memset(q->anim, 0, sizeof(q->anim));
            memset(q->pmodel, 0, sizeof(q->pmodel));
            memset(q->panim, 0, sizeof(q->panim));
            memset(q->lmodel, 0, sizeof(q->lmodel));
            memset(q->lanim, 0, sizeof(q->lanim));
            for (k = 0; k < 2; k++) {
                q->hx[k] = q->hy[k] = q->hz[k] = q->hdir[k] = 0.0f;
                memset(q->hmodel[k], 0, sizeof(q->hmodel[k]));
                memset(q->hanim[k], 0, sizeof(q->hanim[k]));
            }
        }
    }
    return !memcmp(&sSameX, &sSameY, sizeof(sSameX));
}

/* two places alike but for where (the same room, models, moves, who's out): one can be carried on from the other */
static int drLook(const PlayerMsg* a, const PlayerMsg* b) {
    int k;
    if (strncmp(a->map, b->map, sizeof(a->map)) != 0 || strcmp(a->model, b->model) != 0 ||
        strcmp(a->anim, b->anim) != 0 || a->hasPartner != b->hasPartner || a->hasLuigi != b->hasLuigi) {
        return 0;
    }
    if (a->hasPartner && (strcmp(a->pmodel, b->pmodel) != 0 || strcmp(a->panim, b->panim) != 0)) {
        return 0;
    }
    if (a->hasLuigi && (strcmp(a->lmodel, b->lmodel) != 0 || strcmp(a->lanim, b->lanim) != 0)) {
        return 0;
    }
    for (k = 0; k < 2; k++) {
        if (a->hasHelper[k] != b->hasHelper[k] ||
            (a->hasHelper[k] && (strcmp(a->hmodel[k], b->hmodel[k]) != 0 || strcmp(a->hanim[k], b->hanim[k]) != 0))) {
            return 0;
        }
    }
    return 1;
}

/* a body's place at ms, its game's clock: how long it has stood there, as it goes in a message (STANDS_MOST) */
typedef struct Stood {
    float at[4];
    uint32_t spot, turned, last; /* since when it is there, and looks that way; the last frame seen */
    int any;
} Stood;
static uint8_t standsFor(Stood* s, uint32_t ms, float x, float y, float z, float dir) {
    const float dx = x - s->at[0], dy = y - s->at[1], dz = z - s->at[2], turn = fabsf(fmodf(dir - s->at[3], 360.0f));
    const uint32_t since[2] = {s->spot, s->turned};
    const int cut = !s->any || ms - s->last > STANDS_BREAK_MS;
    unsigned frames[2] = {0, 0};
    int k;
    s->any = 1;
    s->last = ms;
    if (cut || !(dx * dx + dy * dy + dz * dz <= STANDS_EPS * STANDS_EPS)) {
        s->at[0] = x, s->at[1] = y, s->at[2] = z;
        s->spot = ms;
    } else if (ms != since[0]) {
        frames[0] = 1;
    }
    if (cut || !(turn <= STANDS_DIR_EPS || turn >= 360.0f - STANDS_DIR_EPS)) {
        s->at[3] = dir;
        s->turned = ms;
    } else if (ms != since[1]) {
        frames[1] = 1;
    }
    for (k = 0; k < 2; k++) {
        if (frames[k] != 0) {
            const uint32_t n = (ms - since[k]) * 60u / 1000u;
            frames[k] = n < 1 ? 1 : n > STANDS_MOST ? STANDS_MOST : n;
        }
    }
    return (uint8_t)(frames[0] | frames[1] << 4);
}

static Stood sStood[OTHER_EASES];
static void placeStands(PlayerMsg* m) {
    int k;
    m->stands[0] = standsFor(&sStood[0], m->ms, m->x, m->y, m->z, m->dir);
    sStood[1].any &= m->hasPartner != 0;
    m->stands[1] = m->hasPartner ? standsFor(&sStood[1], m->ms, m->px, m->py, m->pz, m->pdir) : 0;
    sStood[2].any &= m->hasLuigi != 0;
    m->stands[2] = m->hasLuigi ? standsFor(&sStood[2], m->ms, m->lx, m->ly, m->lz, m->ldir) : 0;
    for (k = 0; k < 2; k++) {
        sStood[3 + k].any &= m->hasHelper[k] != 0;
        m->standsHelper[k] =
            m->hasHelper[k] ? standsFor(&sStood[3 + k], m->ms, m->hx[k], m->hy[k], m->hz[k], m->hdir[k]) : 0;
    }
}

/* that place says of everyone in it that they stand */
static int allStand(const PlayerMsg* m) {
    return portLineStood(m->stands[0]) && (!m->hasPartner || portLineStood(m->stands[1])) &&
           (!m->hasLuigi || portLineStood(m->stands[2])) && (!m->hasHelper[0] || portLineStood(m->standsHelper[0])) &&
           (!m->hasHelper[1] || portLineStood(m->standsHelper[1]));
}

/* t (from a place of clock a, 0, to one of clock b, 1, and past it) for a body that had stood at b for so many frames: it
   was there by then, and is there still */
static float standT(uint32_t a, uint32_t b, float t, unsigned frames) {
    const uint32_t apart = b - a;
    const float there = apart != 0 ? 1.0f - (float)frames * (1000.0f / 60.0f) / (float)apart : 0.0f;
    if (frames == 0 || apart == 0) {
        return t;
    }
    return there <= 0.0f || t >= there ? 1.0f : t / there;
}
static float standAt(uint32_t a, uint32_t b, float t, uint8_t stands) {
    return standT(a, b, t, stands & STANDS_MOST);
}
static float standDir(uint32_t a, uint32_t b, float t, uint8_t stands) {
    return standT(a, b, t, stands >> 4);
}

/* Where a player is drawn at time at (their clock) from their places a (the one before) and b (the newest, at or
   before at): 1 and *t (from a, b at 1) when b is carried on along a to b ("places between places", above), else 0
   (drawn at b). The sender's own test (drFits) and every game's ghost (placeSpan) take it from here alike */
static int drCarry(const PlayerMsg* a, const PlayerMsg* b, long long at, float* t) {
    return drLook(a, b) && portNetCarryTo(a->ms, b->ms, at, DR_CARRY_MS, t);
}

/* the place the newest of a ring's is carried on from (portNetCarryFrom), NULL none: of the places that came (gotPlayer)
   and of those that went (drFits) alike */
static const PlayerMsg* drFrom(const PlayerMsg* ring, int size, int head, int count) {
    const PlayerMsg* b = &ring[(head + size - 1) % size];
    uint32_t ms[PORT_NET_CARRY_BACK];
    int n, i;
    for (n = 0; n < count && n < PORT_NET_CARRY_BACK; n++) {
        const PlayerMsg* s = &ring[(head + size - 1 - n) % size];
        if (n > 0 && !drLook(s, b)) {
            break;
        }
        ms[n] = s->ms;
    }
    i = portNetCarryFrom(ms, n);
    return i > 0 ? &ring[(head + size - 1 - i) % size] : NULL;
}

static const PlayerMsg* carriedFrom(const Other* o) {
    return drFrom(o->s, SAMPLES, o->head, o->count);
}

/* the two of player p's places around target, as interpolate() draws them: *a and *b (b == a: a alone) and *t,
   carried on past the newest (drCarry); 0 with none */
static int placeSpan(const Other* o, long long target, const PlayerMsg** pa, const PlayerMsg** pb, float* pt) {
    const PlayerMsg *a = NULL, *b = NULL;
    float t = 0.0f;
    int i;
    for (i = 0; i < o->count; i++) {
        const PlayerMsg* s = &o->s[(o->head + SAMPLES - o->count + i) % SAMPLES];
        if ((long long)s->ms <= target) {
            a = s;
        } else {
            b = s;
            break;
        }
    }
    if (a == NULL) {
        if (b == NULL) {
            return 0;
        }
        a = b; /* all newer than the target (just came): the oldest */
    } else if (b != NULL && b->ms != a->ms) {
        t = (float)(target - (long long)a->ms) / (float)(b->ms - a->ms);
    } else if (b == NULL && o->count >= 2) {
        /* (past the newest: carried on from one before it, as its game expects) */
        const PlayerMsg* before = carriedFrom(o);
        if (before != NULL && drCarry(before, a, target, &t)) {
            b = a;
            a = before;
        } else {
            b = a;
        }
    } else {
        b = a;
    }
    *pa = a;
    *pb = b;
    *pt = t;
    return 1;
}

/* another player in this game's room (a watcher too: it watches this one) */
static int anyoneHere(void) {
    int p;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (hereIn(p)) {
            return 1;
        }
    }
    return 0;
}

/* players p and q (neither this game) in the same room, both in the field */
static int bothIn(int p, int q) {
    return present(p) && present(q) && G.pl[p].info.seq == SEQ_GAME && G.pl[q].info.seq == SEQ_GAME &&
           !strcmp(G.pl[p].info.map, G.pl[q].info.map) &&
           floorSame(G.pl[p].info.modeFloor, G.pl[q].info.modeFloor);
}

/* each link's pace (ssNetPace), from where everyone is: a link carries this game's place and, the host's,
   the other guests' passed on, so it's PACE_HERE while the player at its far end shares a room with anyone */
static void roomPace(void) {
    const int me = ssNetMe();
    int p, q;
    if (!ssNetRoom()) {
        return;
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        int pace = PACE_AWAY, watch = 0;
        if (p == me || (!ssNetIsHost() && p != 1)) {
            continue; /* (a guest's one link is the host's) */
        }
        if (G.watch) {
            pace = ssNetLightLink(p) ? PACE_WATCHING_LIGHT : PACE_WATCHING, watch = 1;
        } else if (!present(p)) {
            pace = 0; /* (nothing known of it yet, or away: as before 0.5.1, every 3 frames) */
        } else if (G.pl[p].info.watch) {
            pace = ssNetLightLink(p) ? PACE_TO_WATCHER_LIGHT : PACE_TO_WATCHER, watch = 1;
        } else if (portStateSyncCoopHost() || portStateSyncCoopGuest() || G.pl[p].info.coop) {
            pace = 0; /* (playing together: the host's world and each guest's controller, every 3 frames) */
        } else if (ssNetIsHost()) {
            int here = hereIn(p);
            for (q = 2; q <= SS_PLAYERS && !here; q++) {
                here = q != p && !G.pl[q].info.watch && bothIn(p, q);
            }
            pace = here ? PACE_HERE : PACE_AWAY;
        } else {
            pace = anyoneHere() ? PACE_HERE : PACE_AWAY;
        }
        ssNetPace(p, pace, watch);
    }
}

/* this game's place out. By address each one as before. In a room a place goes when the player's state
   changed (at once), when they moved (each one playing together, the co-op host's every frame; otherwise
   every SEND_EVERY frames with another player in the room, else every PLAYER_AWAY_EVERY), or the same again
   after PLAYER_SAME_MS (PLAYER_SAME_COOP_MS), backing off (sameWaitMs). A still player starting to move: the last
   still one first, so their ghost sets off when they did, not drawn creeping from where they stood a while back */

/* every game in this room takes light places ("Light places", above): a guest's word is the host's, which sees
   them all; the host's, every game linked to it says so */
static int lightPlaces(void) {
    int p;
    if (!ssNetRoom() || !ssNetConnected()) {
        return 0;
    }
    if (!ssNetIsHost()) {
        return ssNetLightLink(1) && G.pl[1].roomLight;
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (ssNetLinked(p) && !ssNetLightLink(p)) {
            return 0;
        }
    }
    return 1;
}

/* the longest this game's still place waits now: light places' LIGHT_SAME_MS, else as a 0.6.0 game takes it */
static unsigned sameCapMs(int coop) {
    return lightPlaces() ? LIGHT_SAME_MS : coop ? PLAYER_SAME_COOP_MAX_MS : PLAYER_SAME_MS;
}

/* a still place's wait before it goes again: doubling each time it went unchanged, up to the cap; a paused game's
   or a watcher's the cap at once */
static unsigned long long sameWaitMs(const PlaceOut* O, const PlayerMsg* m, int coop) {
    const unsigned cap = sameCapMs(coop);
    unsigned long long ms = coop ? PLAYER_SAME_COOP_MS : PLAYER_SAME_MS;
    int k;
    if ((m->paused & 1) || G.watch) {
        return cap;
    }
    for (k = 0; k < O->sameSteps && ms < cap; k++) {
        ms *= 2;
    }
    return ms < cap ? ms : cap;
}

/* every game in this room carries places on ("places between places"): a light room whose games all say so, the
   host's word for a guest */
static int drPlaces(void) {
    int p;
    if (!lightPlaces()) {
        return 0;
    }
    if (!ssNetIsHost()) {
        return (G.pl[1].roomLight & ROOM_DR) != 0;
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (ssNetLinked(p) && !(G.pl[p].caps & PLAYER_CAP_DR)) {
            return 0;
        }
    }
    return 1;
}

static float lerpAngle(float a, float b, float t);

static float drOff(float x, float y, float z, float ax, float ay, float az, float bx, float by, float bz, float t) {
    const float dx = x - (ax + (bx - ax) * t), dy = y - (ay + (by - ay) * t), dz = z - (az + (bz - az) * t);
    return dx * dx + dy * dy + dz * dz;
}

static int drDirOff(float d, float a, float b, float t) {
    float e = d - lerpAngle(a, b, t);
    while (e > 180.0f) {
        e -= 360.0f;
    }
    while (e < -180.0f) {
        e += 360.0f;
    }
    return e > DR_DIR_EPS || e < -DR_DIR_EPS;
}

/* a place m as it is drawn from the two before it, a (NULL: none) and b (drCarry: carried on, or at b), within
   DR_EPS: everything drawn of it (Mario, the partner, Luigi, the helpers), its look the same. stands: by a game that knows
   who stands at b (STANDS_MOST) */
static unsigned sDrMiss[8]; /* (the log's: why a place didn't fit, by what: drFitsOn) */
static int drFitsOn(const PlayerMsg* a, const PlayerMsg* b, const PlayerMsg* m, int stands) {
    const float e2 = DR_EPS * DR_EPS;
    float t = 1.0f, at[OTHER_EASES], turn[OTHER_EASES];
    int k;
    if (!drLook(b, m)) {
        sDrMiss[0]++;
        return 0;
    }
    if (a == NULL || !drCarry(a, b, (long long)m->ms, &t)) {
        a = b; /* (drawn at the last sent) */
        t = 1.0f;
    }
    for (k = 0; k < OTHER_EASES; k++) {
        const uint8_t s = !stands ? 0 : k < 3 ? b->stands[k] : b->standsHelper[k - 3];
        at[k] = standAt(a->ms, b->ms, t, s);
        turn[k] = standDir(a->ms, b->ms, t, s);
    }
    if (drOff(m->x, m->y, m->z, a->x, a->y, a->z, b->x, b->y, b->z, at[0]) > e2) {
        sDrMiss[1]++;
        return 0;
    }
    if (drDirOff(m->dir, a->dir, b->dir, turn[0])) {
        sDrMiss[2]++;
        return 0;
    }
    if (m->hasPartner && drOff(m->px, m->py, m->pz, a->px, a->py, a->pz, b->px, b->py, b->pz, at[1]) > e2) {
        sDrMiss[3]++;
        return 0;
    }
    if (m->hasPartner && drDirOff(m->pdir, a->pdir, b->pdir, turn[1])) {
        sDrMiss[4]++;
        return 0;
    }
    if (m->hasLuigi && (drOff(m->lx, m->ly, m->lz, a->lx, a->ly, a->lz, b->lx, b->ly, b->lz, at[2]) > e2 ||
                        drDirOff(m->ldir, a->ldir, b->ldir, turn[2]))) {
        return 0;
    }
    for (k = 0; k < 2; k++) {
        if (m->hasHelper[k] &&
            (drOff(m->hx[k], m->hy[k], m->hz[k], a->hx[k], a->hy[k], a->hz[k], b->hx[k], b->hy[k], b->hz[k], at[3 + k]) > e2 ||
             drDirOff(m->hdir[k], a->hdir[k], b->hdir[k], turn[3 + k]))) {
            return 0;
        }
    }
    return 1;
}

/* two places drawn the same: where everyone of them stands, and how */
static int drSame(const PlayerMsg* a, const PlayerMsg* b) {
    int k, same = a == b || (drLook(a, b) && drOff(a->x, a->y, a->z, b->x, b->y, b->z, b->x, b->y, b->z, 0.0f) < 0.1f &&
                             (!a->hasPartner || drOff(a->px, a->py, a->pz, b->px, b->py, b->pz, b->px, b->py, b->pz, 0.0f) < 0.1f) &&
                             (!a->hasLuigi || drOff(a->lx, a->ly, a->lz, b->lx, b->ly, b->lz, b->lx, b->ly, b->lz, 0.0f) < 0.1f));
    for (k = 0; k < 2 && same && a != b; k++) {
        same = !a->hasHelper[k] || drOff(a->hx[k], a->hy[k], a->hz[k], b->hx[k], b->hy[k], b->hz[k], b->hx[k], b->hy[k],
                                         b->hz[k], 0.0f) < 0.1f;
    }
    return same;
}

/* this game's place m, as the others' games draw it now from the last ones sent: those that know who stands at the last and
   those that don't (a game before that, or one a host before that passes it to) */
static int drFits(const PlaceOut* O, const PlayerMsg* m) {
    const PlayerMsg* from = drFrom(O->went, PORT_NET_CARRY_BACK, O->wentAt, O->wentN);
    if (from == NULL && O->wentN < 3) {
        return 0; /* (the first after a session's start or a new way: what they carry it on from isn't known) */
    }
    return O->haveSent && drFitsOn(from, &O->sent, m, 0) && drFitsOn(from, &O->sent, m, 1);
}

/* the longest a place that fits waits: until the pace is measured by two far enough apart, not long */
static unsigned drWaitMs(const PlaceOut* O) {
    const uint32_t before = O->went[(O->wentAt + PORT_NET_CARRY_BACK - 2) % PORT_NET_CARRY_BACK].ms;
    return O->wentN > 1 && O->sent.ms - before >= DR_BASE_MS ? DR_MAX_MS : DR_BASE_MS;
}

static void placeWent(PlaceOut* O, const PlayerMsg* m) {
    O->went[O->wentAt] = *m;
    O->wentAt = (O->wentAt + 1) % PORT_NET_CARRY_BACK;
    O->wentN += O->wentN < PORT_NET_CARRY_BACK;
}

/* everyone it goes to (0) or that player has a direct line and nothing else: no relay message to spare */
static int directTo(int to) {
    return to == 0 ? ssNetAllDirect() : ssNetOnlyDirect(to);
}

/* the way of the messages to that player, or to everyone (0): another number, another way. What went last by the old one may
   be lost with it (a direct line is given up seconds after it died) */
static int wayTo(int to) {
    int p, way = 0;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (p != ssNetMe() && (to == 0 || p == to)) {
            way = way * 8 + ssNetWay(p) * 2 + (ssNetOnlyDirect(p) != 0);
        }
    }
    return way + 1;
}

/* a moving player's places by the direct line: every frame while it has room (ssNetDirectRoomyTo), so one lost is made
   good a frame later and a turn is known a frame sooner */
static unsigned directEvery(int to) {
    return ssNetDirectRoomyTo(to) ? 1u : DIRECT_EVERY;
}

/* the moment a character's place is asked for (portNetSmoothHeldAt) */
static uint32_t smoothNow(const PortNetSmooth* s) {
    const uint32_t now = (uint32_t)ssNetMs();
    return sHeldAgainst ? portNetSmoothHeldAt(s, now) : now;
}

/* tests: a place out, once however many it goes to */
static void placeTrace(const PlayerMsg* m) {
    static uint32_t sLast;
    if (portOnl(PORT_ONL_PACE) && (int32_t)(m->ms - sLast) <= 0 && sLast - m->ms < 5000u) {
        return;
    }
    sLast = m->ms;
    ssLookTrace("out", ssNetMe(), SS_MSG_PLAYER, m, sizeof(*m));
}

/* the end of a movement again (END_AGAIN), to each whose line may have lost it, so that one packet of these is enough: the
   place as it is now, which says that they stand, or the last sent with the one it is carried on from. Beside what is counted
   as sent: it says nothing new */
static void endAgain(PlaceOut* O, int to, const PlayerMsg* m, int stands) {
    const unsigned long long now = ssNetMs();
    const PlayerMsg* from = drFrom(O->went, PORT_NET_CARRY_BACK, O->wentAt, O->wentN);
    int p;
    if (O->again >= END_AGAIN || now - (O->again > 0 ? O->againMs : O->sentMs) < END_AGAIN_MS(O->again)) {
        return;
    }
    O->again++;
    O->againMs = now;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (p == ssNetMe() || (to != 0 && p != to) || !ssNetOnlyDirect(p)) {
            continue;
        }
        if (!stands && from != NULL) {
            playerSend(p, from, 0);
        }
        if (!stands || !allStand(m)) {
            playerSend(p, &O->sent, 0);
        }
        if (stands) {
            playerSend(p, m, 0);
        }
    }
}

static void playerOutTo(PlaceOut* O, int to, const PlayerMsg* m) {
    const unsigned long long now = ssNetMs();
    const int coop = portStateSyncCoopHost() || portStateSyncCoopGuest();
    const int way = wayTo(to);
    int state, moved, fits;
    state = !O->haveSent || !playerSame(m, &O->sent, 0);
    moved = state || !playerSame(m, &O->sent, 1);
    if (way != O->way) {
        O->wentN = 0; /* (at once, whole, and the one after it: drFits) */
        memset(O->full, 0, sizeof(O->full));
    }
    fits = !state && drFits(O, m);
    if (!state && (coop || anyoneHere())) {
        endAgain(O, to, m, !moved);
    }
    if (way != O->way) {
        O->way = way;
        moved = 1;
    }
    if (!O->haveSent || state || !drLook(&O->sent, m)) {
        /* (as it is, never rounded up: "now | 1" was a moment after now half the time, and the difference below then
           wrapped round to a long time ago, so the repeat was off before it began) */
        O->lookMs = now != 0 ? now : 1; /* (a new look or state: sent now, and again a moment later, below) */
    }
    if (O->lookMs != 0 && now - O->lookMs < LOOK_REPEAT_MS && now - O->sentMs >= LOOK_REPEAT_GAP_MS) {
        moved = 1; /* (a look or state lately changed: sent again, whatever the waits below would hold) */
        fits = 0;
    } else if (O->lookMs != 0 && now - O->lookMs >= LOOK_REPEAT_MS) {
        O->lookMs = 0;
    }
    if (!moved && now - O->sentMs < sameWaitMs(O, m, coop) && fits) {
        O->held = *m;
        O->heldSame = 1;
        return; /* (the same as the last: the others draw it as it was) */
    }
    if (moved && !state && fits && drPlaces() &&
        (directTo(to) ? G.frame - O->sentFrame < (m->coop ? DIRECT_EVERY : directEvery(to)) /* (its OWN is drawn) */
                      : m->ms - O->sent.ms < drWaitMs(O))) {
        O->held = *m;
        O->heldSame = 1;
        return; /* (carried on there as it is: "places between places") */
    }
    if (!coop && !state && moved && !anyoneHere() && G.frame - O->sentFrame < PLAYER_AWAY_EVERY) {
        O->heldSame = 0;
        return; /* (nobody draws it: fewer places) */
    }
    {
        /* (the log's count of places sent, by why, once a minute: what spends the relay's messages) */
        static unsigned sWhy[6], sHeld;
        static unsigned sWhyAt; /* (G.frame: a minute of play) */
        sWhy[state ? 0 : !drPlaces() ? 5 : moved && !fits ? 1 : moved ? 2 : fits ? 3 : 4]++;
        sHeld += O->heldSame && moved;
        if (G.frame - sWhyAt >= 3600u) {
            if (sWhyAt != 0) {
                ssLog("places: sent %u changed, %u off the line, %u on time, %u still, %u stopped, %u not carried; "
                      "%u last-fitting first; off the line by its look %u, where %u, facing %u, the partner's place %u, "
                      "facing %u",
                      sWhy[0], sWhy[1], sWhy[2], sWhy[3], sWhy[4], sWhy[5], sHeld, sDrMiss[0], sDrMiss[1], sDrMiss[2],
                      sDrMiss[3], sDrMiss[4]);
                memset(sDrMiss, 0, sizeof(sDrMiss));
            }
            ssLog("places: %u sent as their places alone, %u came so, %u of them by a message that isn't here", sPlaces[0],
                  sPlaces[1], sPlaces[2]);
            memset(sPlaces, 0, sizeof(sPlaces));
            memset(sWhy, 0, sizeof(sWhy));
            sHeld = 0;
            sWhyAt = G.frame;
        }
    }
    if (O->heldSame && moved && !(directTo(to) && G.frame - O->sentFrame <= DIRECT_EVERY)) {
        playerSend(to, &O->held, 0);
        placeWhole(O, &O->held);
        placeTrace(&O->held);
        placeWent(O, &O->held);
    }
    if (state || !O->haveSent || !placeSend(O, to, m)) {
        playerSend(to, m, state && !G.watch); /* (a battle, a menu, a map, keys: at once) */
        placeWhole(O, m);
    }
    placeTrace(m);
    placeWent(O, m);
    O->sent = *m;
    O->haveSent = 1;
    O->heldSame = 0;
    O->sentFrame = G.frame;
    O->sentMs = now;
    O->again = moved ? 0 : O->again;
    O->sameSteps = moved ? 0 : O->sameSteps < 8 ? O->sameSteps + 1 : 8;
}

/* tests: $TTYD_ONL_PACE_LOG=<seconds>: how many places went to each player, and by which way */
static void paceSay(int each) {
    static int sEvery = -1;
    static unsigned long long sAt;
    const unsigned long long now = ssNetMs();
    int p;
    if (sEvery < 0) {
        const char* v = getenv("TTYD_ONL_PACE_LOG");
        sEvery = v != NULL ? atoi(v) : 0;
    }
    if (sEvery <= 0 || (sAt != 0 && now - sAt < 1000ull * (unsigned)sEvery)) {
        return;
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        PlaceOut* O = &sPO[each ? p : 0];
        if (sAt != 0 && p != ssNetMe() && ssNetLinked(p)) {
            ssLog("pace: player %d %s: %u places in %llu ms (%u whole)%s", p, ssNetOnlyDirect(p) ? "direct" : "relay",
                  O->said[0] + O->said[1], now - sAt, O->said[0], ssNetDirectRoomyTo(p) ? ", with room" : "");
        }
    }
    for (p = 0; p <= SS_PLAYERS; p++) {
        sPO[p].said[0] = sPO[p].said[1] = 0;
    }
    sAt = now;
}

/* PORT_ONL_PACE: one player on a poor line, or on the relay, slows nobody else's: what is said to each is chosen by
   their own line and by what was last said to them. A still or straight-walking player costs each what they cost now */
static void playerOut(const PlayerMsg* m) {
    int p;
    if (!ssNetRoom()) {
        playerSend(0, m, 0);
        for (p = 0; p <= SS_PLAYERS; p++) {
            sPO[p].haveSent = sPO[p].wentN = 0;
        }
        return;
    }
    if (!portOnl(PORT_ONL_PACE)) {
        playerOutTo(&sPO[0], 0, m);
    } else {
        for (p = 1; p <= SS_PLAYERS; p++) {
            if (p != ssNetMe() && ssNetLinked(p)) {
                playerOutTo(&sPO[p], p, m);
            }
        }
    }
    paceSay(portOnl(PORT_ONL_PACE));
}

static void sendPlayer(void) {
    PlayerMsg m;
    MarioWork* mario = marioGetPtr();
    PartyEntry* party;
    memset(&m, 0, sizeof(m));
    snprintf(m.name, sizeof(m.name), "%s", ownName());
    snprintf(m.lua, sizeof(m.lua), "%s", ownLua());
    titleClean(sTitleOwn != NULL ? sTitleOwn() : "", m.title, sizeof(m.title));
    m.travel = portGameplus("fast_travel") != 0;
    m.ms = (uint32_t)ssNetMs();
    snprintf(m.map, sizeof(m.map), "%s", gp->currentMapName);
    m.seq = G.seq;
    m.inBattle = (uint8_t)(gp->inBattle != 0);
    m.keysOff = (uint8_t)(G.seq == SEQ_GAME && !marioChkKey());
    m.owns = (uint8_t)G.owns;
    m.roomFrames = G.roomFrames;
    m.playAs = portPlayAs();
    m.player = ssNetMe();
    m.watch = G.watch;
    m.coop = (uint8_t)portStateSyncCoopGuest();
    m.caps = getenv("TTYD_SYNC_OLD_CARDS") == NULL ? PLAYER_CAP_ARENAS : 0; /* (tests: as an older game) */
    m.caps |= PLAYER_CAP_RANKS | PLAYER_CAP_ROUNDS;
    if (ssNetRoom()) {
        /* (light places: what this game takes, the host's word for the room, this game's still place's cap) */
        const int light = lightPlaces();
        m.caps |= PLAYER_CAP_LIGHT | PLAYER_CAP_DR;
        m.roomLight = (uint8_t)(ssNetIsHost() && light ? (drPlaces() ? 1 | ROOM_DR : 1) : 0);
        m.sameMs = (uint16_t)(light ? LIGHT_SAME_MS : 0);
    }
    if (m.coop) {
        m.keysOff = (uint8_t)(G.seq == SEQ_GAME && winCheck()); /* (its keys are off: it follows; busy in a menu) */
    }
    {
        const WindowWork* w = winGetPtr();
        /* (the host's: its own Start menu, or the guest playing Mario's, which holds this world too. A test's held
           pause holds in any sequence: the ending's scenes change rooms under it (gor_11, gor_00), and each map
           change read as the pause's end, the guest went on and left while the host still held it, waiting for
           that guest for good: online_story_91_shadow_queen) */
        m.paused = (uint8_t)((G.seq == SEQ_GAME && ((w != NULL && w->menuState > 0 && w->menuState < 100) ||
                                                    portStateSyncCoopMarioMenuHeld())) ||
                             sTestPause);
        if (m.paused && sLastPause) {
            m.paused |= 2; /* (a test's: the host's last pause, portStateSyncMarkLastPause) */
        }
        if (!ssNetIsHost() && (G.pl[1].info.paused & 2)) {
            /* (a test's: the host's last pause is up here, as this game last heard it; the host waits for every
               guest to have seen it end before it goes, "wait_peer !last_seen": a guest whose link stalled through
               it was left waiting for an end it never heard) */
            m.paused |= 4;
        }
    }
    portPlayerMenuCard(m.card);
    coopFillHelpers(&m);
    m.battleId = ssBattleSharedId();
    if (mario != NULL) {
        m.x = mario->position.x;
        m.y = portRemakeSideFloor(mario->position.x, mario->position.y, mario->position.z);
        m.z = mario->position.z;
        m.dir = mario->displayDirection;
        if (G.seq == SEQ_GAME) {
            snprintf(m.model, sizeof(m.model), "%s", poseModel(mario->paperAnimGroupId[marioAnimeId()]));
            snprintf(m.anim, sizeof(m.anim), "%s", mario->animName != NULL ? mario->animName : "");
        }
    }
    party = G.seq == SEQ_GAME ? partyGetPtr(marioGetPartyId()) : NULL;
    if (party != NULL && party->paperAnimGroup >= 0) {
        /* (Luigi as the partner: it walks unseen here, so it's in the party (the seats, a swap) but drawn nowhere) */
        m.hasPartner = portBrothersPartnerUnseen() ? (PARTNER_HERE | PARTNER_UNSEEN) : PARTNER_HERE;
        m.partner = party->currentMemberId;
        m.px = party->position.x;
        m.py = party->position.y;
        m.pz = party->position.z;
        m.pdir = party->displayDirection;
        snprintf(m.pmodel, sizeof(m.pmodel), "%s", poseModel(party->paperAnimGroup));
        snprintf(m.panim, sizeof(m.panim), "%s", party->animName != NULL ? party->animName : "");
        m.pm64 = portPm64PartnerOn(party->currentMemberId);
    }
    {
        /* the costume this player is seen in (unlocked, fitting their pick: portCostumeDraw's), none else */
        const int c = portCostumeCurrent();
        m.costume = c > 0 && portCostumeUnlocked(c - 1) && portCostumeFits(c - 1) ? c : 0;
        sOwnCostume = m.costume;
    }
    m.modeFloor = myModeFloor();
    m.door = G.seq == SEQ_GAME ? portStateSyncDoorInside() : 0;
    m.doorAt = m.door != 0 ? portStateSyncDoorWhere(&m.doorRel) : 0;
    party = G.seq == SEQ_GAME && portBrothersInField() ? portBrothersFieldLuigi() : NULL;
    if (party != NULL && party->paperAnimGroup >= 0) {
        m.hasLuigi = 1;
        m.lx = party->position.x;
        m.ly = party->position.y;
        m.lz = party->position.z;
        m.ldir = party->displayDirection;
        snprintf(m.lmodel, sizeof(m.lmodel), "%s", poseModel(party->paperAnimGroup));
        snprintf(m.lanim, sizeof(m.lanim), "%s", party->animName != NULL ? party->animName : "");
    }
    if (ssNetIsHost()) {
        int q;
        for (q = 1; q <= SS_PLAYERS; q++) {
            m.sessEpoch[q - 1] = G.sessEpoch[q];
        }
        coopOwnFill(&m);
        m.roomAbil = roomAbilNow();
        coopMarioFill(&m);
        ndHostSent();
    }
    placeStands(&m);
    playerOut(&m);
}

static int easeBodies(int p, SsGhostPose out[OTHER_EASES]);

/* how late a ghost could be drawn and still have place m, the newest now, in time (port/net_smooth.h): by its own clock
   when they went on as carried on here meanwhile (or it is on its own: a still player's, sent seldom), else from the
   place before it, where they left that line */
static int32_t placeLate(const Other* o, const PlayerMsg* m, uint32_t now) {
    const PlayerMsg* b = o->count > 0 ? &o->s[(o->head + SAMPLES - 1) % SAMPLES] : NULL;
    const int apart = b != NULL && m->ms - b->ms <= PLACES_APART_MS && !drFitsOn(carriedFrom(o), b, m, 1);
    return (int32_t)(now - (apart ? b->ms : m->ms));
}

/* a place into a ring of them by its clock (at: when each came, or NULL): one older than the newest goes where it belongs.
   1 taken, 0 it is there, or older than all of a full one */
static int ringPut(PlayerMsg* s, unsigned long long* at, int size, int* head, int* count, const PlayerMsg* m,
                   unsigned long long now) {
    int k, i;
    for (k = 0; k < *count; k++) { /* (k newer ones) */
        const uint32_t ms = s[(*head + size - 1 - k) % size].ms;
        if (ms == m->ms) {
            return 0;
        }
        if ((int32_t)(m->ms - ms) > 0) {
            break;
        }
    }
    if (k == size) {
        return 0;
    }
    for (i = 0; i < k; i++) {
        const int to = (*head + size - i) % size, from = (to + size - 1) % size;
        s[to] = s[from];
        if (at != NULL) {
            at[to] = at[from];
        }
    }
    i = (*head + size - k) % size;
    s[i] = *m;
    if (at != NULL) {
        at[i] = now;
    }
    *head = (*head + 1) % size;
    *count += *count < size;
    return 1;
}

/* where player from's bodies are drawn, changed by a word: eased onto it from where they were, never a jump */
static void easeOnto(int from, const SsGhostPose before[OTHER_EASES], int eased) {
    SsGhostPose after[OTHER_EASES];
    const int had = eased & easeBodies(from, after);
    int k;
    for (k = 0; k < OTHER_EASES; k++) {
        if (had >> k & 1) {
            const float dx = before[k].x - after[k].x, dy = before[k].y - after[k].y, dz = before[k].z - after[k].z;
            feelPlayerFit(from, k, dx, dy, dz);
            if (dx * dx + dy * dy + dz * dz > 0.01f) {
                portNetEaseAdd(&G.pl[from].ease[k], (uint32_t)ssNetMs(), dx, dy, dz);
            }
        }
    }
}

static void gotPlayer(int from, const PlayerMsg* m) {
    SsGhostPose before[OTHER_EASES];
    int eased;
    Other* o = &G.pl[from];
    const unsigned long long now = ssNetMs();
    const int last = (o->head + SAMPLES - 1) % SAMPLES;
    /* (their away as they say it now, or said it last: the longer) */
    const unsigned long long away = awayFor(m->sameMs > o->sameMs ? m->sameMs : o->sameMs);
    if (from == 1 && !ssNetIsHost()) {
        /* the host's word: a new session in another player's number (another device there now, its clock
           its own) forgets what this game had of that number's, else its words could all seem older */
        int q;
        for (q = 2; q <= SS_PLAYERS; q++) {
            epochHeard(q, m->sessEpoch[q - 1]);
        }
    }
    if (o->count > 0 && now - o->lastAt > away) {
        forgetPlayer(from); /* (away a while: what comes now may be another device's clock, its own start) */
    }
    if (o->count > 0 && (int32_t)(m->ms - o->s[last].ms) <= 0) {
        if ((int32_t)(m->ms - o->s[last].ms) > -5000) {
            /* (older than the newest: one overtaken, or lost and sent again. The newest is carried on from it) */
            if (!strcmp(o->s[last].map, m->map)) {
                eased = easeBodies(from, before);
                if (ringPut(o->s, o->at, SAMPLES, &o->head, &o->count, m, now)) {
                    easeOnto(from, before, eased);
                }
            }
            return;
        }
        /* (a step back this big is another clock: its game began again, or another game in that place, whose
           every word would be "older" for as long as its clock is behind; its words from now) */
        ssLog("peer: player %d's clock began again: its words from now", from);
        forgetPlayer(from); /* (the one reset: as a new session's in that number, epochHeard, or one away a while) */
    }
    if (m->seq == SEQ_MAP_CHANGE && o->count > 0 && o->s[last].seq == SEQ_GAME) {
        snprintf(o->loadingFrom, sizeof(o->loadingFrom), "%s", o->s[last].map);
    } else if (m->seq == SEQ_GAME && o->loadingFrom[0] != '\0') {
        if (!strcmp(o->loadingFrom, m->map)) {
            o->reloads++;
        }
        o->loadingFrom[0] = '\0';
    }
    if (o->count > 0 && strcmp(o->s[last].map, m->map) != 0) {
        ssLog("peer: player %d moved to %s (from %s)", from, m->map, o->s[last].map);
        o->count = 0; /* nothing to blend with across rooms */
        memset(o->ease, 0, sizeof(o->ease));
    }
    if (gp != NULL && !strcmp(m->map, gp->currentMapName) && !ssNetAfterStall()) {
        /* (one elsewhere: nothing drawn, its places wait on purpose. Nor what waited while this game itself stood
           still, a load: not the link's doing) */
        portNetSmoothAdd(&o->smooth, (uint32_t)now, placeLate(o, m, (uint32_t)now));
    }
    eased = o->count > 0 && easeBodies(from, before);
    ringPut(o->s, o->at, SAMPLES, &o->head, &o->count, m, now);
    if (eased) {
        easeOnto(from, before, eased); /* (a word that came later than it is drawn here) */
    }
    if (!o->info.valid || now - o->lastAt > away) {
        ssLog("peer: player %d is here in this online game (in %s)", from, m->map);
    }
    if (o->renewed) {
        o->renewed = 0;
        ssLog("peer: player %d's words taken again (their new session, in %s)", from, m->map);
    }
    feelPlayerIn(from, m);
    o->lastAt = now;
    o->sameMs = sameMsCapped(m->sameMs);
    o->roomLight = m->roomLight;
    o->roomAbil = from == 1 ? m->roomAbil : 0;
    o->caps = m->caps;
    if (ssNetIsHost() ? from >= 2 : from == 1) {
        ssNetLight(from, (m->caps & PLAYER_CAP_LIGHT) != 0); /* (a link of this game's own: light when it says so) */
    }
    o->info.valid = 1;
    snprintf(o->info.map, sizeof(o->info.map), "%s", m->map);
    o->info.seq = m->seq;
    o->info.inBattle = m->inBattle;
    o->info.keysOff = m->keysOff;
    o->info.paused = m->paused;
    memcpy(o->info.card, m->card, sizeof(o->info.card));
    o->info.owns = m->owns;
    o->info.roomFrames = m->roomFrames;
    o->info.watch = m->watch;
    o->info.coop = m->coop;
    o->info.battleId = m->battleId;
    o->info.modeFloor = m->modeFloor;
    if ((m->travel != 0) != o->travel) {
        o->travel = m->travel != 0;
        ssLog("peer: player %d's fast travel is %s", from, o->travel ? "on" : "off");
    }
    {
        char name[SS_NAME], lua[sizeof(m->lua)], title[SS_NAME];
        cleanName(m->name, sizeof(m->name), name, sizeof(name));
        if (strcmp(name, o->name) != 0) {
            snprintf(o->name, sizeof(o->name), "%s", name);
            ssLog("peer: player %d's name: \"%s\"", from, name);
        }
        titleClean(m->title, title, sizeof(title)); /* (an older game's: none) */
        if (strcmp(title, o->title) != 0) {
            snprintf(o->title, sizeof(o->title), "%s", title);
            ssLog("peer: player %d's title: \"%s\" (%s)", from, title, portStateSyncPlayerTitleShown(from));
        }
        snprintf(lua, sizeof(lua), "%.*s", (int)sizeof(m->lua) - 1, m->lua);
        if (strcmp(lua, o->lua) != 0) {
            snprintf(o->lua, sizeof(o->lua), "%s", lua);
            if (strcmp(o->lua, ownLua()) != 0) {
                ssLog("peer: player %d's Lua mods aren't this game's: they're paused (HUD-only ones still draw)",
                      from);
            }
        }
    }
}

/* who owns this game's room's NPCs and objects: this game (its number), the lowest-numbered other
   player here who says so, 0 none */
static int roomOwner(void) {
    int p;
    if (G.owns) {
        return ssNetMe();
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (hereIn(p) && G.pl[p].info.owns) {
            return p;
        }
    }
    return 0;
}

/* a peer's number: as it is when finite and within any map, else 0 */
static float saneFloat(float v) {
    return isfinite(v) && fabsf(v) < 1e6f ? v : 0.0f;
}

/* ---- the host passes a guest's places on ----
 * Their game goes quiet when the host has its player right, and knows nothing of the others' lines: so the host sees to
 * it that each of them ends up with what it has itself. A place alone goes to those with room on a direct line; the
 * others have the whole ones, and the one a movement ends at as a whole one too, with the one before it (two at the same
 * spot: they stand). What a line may have lost goes again (END_AGAIN) */

static const PlayerMsg* passFrom(const PassOut* T) {
    return drFrom(T->went, PORT_NET_CARRY_BACK, T->head, T->count);
}

/* the newest that went there stands where m does, and is drawn so */
static int passStands(const PassOut* T, const PlayerMsg* m) {
    const PlayerMsg* from = T->count > 0 ? passFrom(T) : NULL;
    return from != NULL && playerSame(from, m, 1) &&
           playerSame(&T->went[(T->head + PORT_NET_CARRY_BACK - 1) % PORT_NET_CARRY_BACK], m, 1);
}

static int passHas(const PassOut* T, uint32_t ms) {
    int i;
    for (i = 0; i < T->count; i++) {
        if (T->went[(T->head + PORT_NET_CARRY_BACK - 1 - i) % PORT_NET_CARRY_BACK].ms == ms) {
            return 1;
        }
    }
    return 0;
}

static void passWent(PassOut* T, const PlayerMsg* m) {
    (void)ringPut(T->went, NULL, PORT_NET_CARRY_BACK, &T->head, &T->count, m, 0);
    T->at = ssNetMs();
}

static void passWhole(PassOut* T, int from, int to, const PlayerMsg* m, int now) {
    forward(from, 1u << to, 0, SS_MSG_PLAYER, (const uint8_t*)m, PLAYER_070, NULL, now); /* (as a guest's game sends it) */
    passWent(T, m);
}

/* where it stands with that player: the way there new, what went is counted as lost */
static PassOut* passTo(int from, int to) {
    PassOut* T = &sPass[from - 2][to - 2];
    const int way = wayTo(to);
    if (way != T->way) {
        T->way = way;
        T->count = T->again = T->still = 0;
    }
    return T;
}

/* guest from's newest place, just taken (gotPlayer), on to the others, as it came: SS_MSG_PLAYER, or SS_MSG_PLACE by the
   whole one made at base. now: their state changed */
static void passPlace(int from, int type, const uint8_t* p, size_t n, uint32_t base, int now) {
    const Other* o = &G.pl[from];
    const PlayerMsg* m = &o->s[(o->head + SAMPLES - 1) % SAMPLES];
    const PlayerMsg* before = carriedFrom(o);
    const int stands = before != NULL && playerSame(before, m, 1), alone = type == SS_MSG_PLACE;
    int q;
    for (q = 2; q <= SS_PLAYERS; q++) {
        PassOut* T;
        int known;
        if (q == from || !ssNetLinked(q)) {
            continue;
        }
        T = passTo(from, q);
        if (o->count == 1) {
            T->count = T->still = 0; /* (their first, or another clock or room: nothing before it counts) */
        }
        known = stands && passStands(T, m);
        if (alone && !stands && !(ssNetDirectRoomyTo(q) && passHas(T, base))) {
            continue; /* (the next whole one is on its heels; if not, passFrame) */
        }
        if (known && !ssNetOnlyDirect(q) && ssNetMs() - T->at < PASS_SAME_MS) {
            T->stood = *m;
            T->still = 1;
            continue; /* (said again for the line to here alone) */
        }
        if (T->still && !stands) {
            passWhole(T, from, q, &T->stood, 0); /* (so they set off when they did, not creep from a moment before) */
        }
        T->still = 0;
        if (stands && !known && !passHas(T, before->ms)) {
            passWhole(T, from, q, before, 0);
        }
        if (alone && !(ssNetDirectRoomyTo(q) && passHas(T, base))) {
            passWhole(T, from, q, m, now);
        } else {
            forward(from, 1u << q, 0, type, p, n, NULL, now);
            passWent(T, m);
        }
        T->again = known ? T->again : 0;
    }
}

/* each frame: a guest gone quiet whose last place someone hasn't, or may have lost */
static void passFrame(void) {
    const unsigned long long now = ssNetMs();
    int p, q;
    for (p = 2; p <= SS_PLAYERS && ssNetIsHost(); p++) {
        const Other* o = &G.pl[p];
        const PlayerMsg *m = &o->s[(o->head + SAMPLES - 1) % SAMPLES], *before;
        if (o->count == 0 || !present(p) || now - o->lastAt < END_AGAIN_MS(0)) {
            continue;
        }
        before = carriedFrom(o);
        for (q = 2; q <= SS_PLAYERS; q++) {
            PassOut* T;
            int lacks;
            if (q == p || !ssNetLinked(q)) {
                continue;
            }
            T = passTo(p, q);
            lacks = (!passHas(T, m->ms) && !(T->still && T->stood.ms == m->ms)) ||
                    (before != NULL && playerSame(before, m, 1) && !passStands(T, m));
            if (T->again >= END_AGAIN || (lacks ? now - o->lastAt < PASS_QUIET_MS
                                                : !ssNetOnlyDirect(q) || now - T->at < END_AGAIN_MS(T->again))) {
                continue;
            }
            T->again++;
            if (before != NULL && (lacks ? !passHas(T, before->ms) : !allStand(m))) {
                passWhole(T, p, q, before, 0);
            }
            passWhole(T, p, q, m, 0);
        }
    }
}

/* SS_MSG_PLACE: the message it goes by, as this game has it, with these places in it */
static void gotPlace(int from, const uint8_t* p, size_t n) {
    PlaceHead h;
    const Other* o = &G.pl[from];
    int i;
    if (n < sizeof(h) || n > PLACE_MOST) {
        return;
    }
    memcpy(&h, p, sizeof(h));
    if (h.of == PLACE_OF_OWN) {
        gotOwnPlace(from, &h, p, n);
        return;
    }
    if (h.of != PLACE_OF_PLAYER) {
        return;
    }
    for (i = 0; i < o->count; i++) {
        const PlayerMsg* b = &o->s[(o->head + 2 * SAMPLES - 1 - i) % SAMPLES];
        if (b->ms == h.ms - h.back) {
            PlayerMsg m;
            sPlaces[1]++;
            if (placeFrom(&m, b, p, n)) {
                coopMarioWordCheck(from, &m);
                gotPlayer(from, &m);
                if (ssNetIsHost() && o->s[(o->head + SAMPLES - 1) % SAMPLES].ms == h.ms) {
                    passPlace(from, SS_MSG_PLACE, p, n, h.ms - h.back, 0);
                }
            }
            return;
        }
    }
    sPlaces[1]++;
    sPlaces[2]++;
}

void ssOnMessage(int from, int type, const uint8_t* p, size_t n) {
    if (type == SS_MSG_FWD) {
        if (!ssNetIsHost() && from == 1 && n >= 2 && p[0] >= 2 && p[0] <= SS_PLAYERS && p[0] != ssNetMe()) {
            ssOnMessage(p[0], p[1], p + 2, n - 2);
        }
        return;
    }
    if (from < 1 || from > SS_PLAYERS) {
        return;
    }
    if (type == SS_MSG_PAD) {
        gotPad(from, p, n); /* (a co-op guest's controller: the host's alone) */
        return;
    }
    if (type == SS_MSG_PLAYER || type == SS_MSG_OWN) {
        ssLookTrace("in", from, type, p, n);
    }
    if (type == SS_MSG_OWN) {
        gotOwn(from, p, n); /* (a co-op guest's own character, as its game walks it: the host's alone) */
        return;
    }
    if (type == SS_MSG_MARIO) {
        gotMario(from, p, n); /* (a co-op guest's own Mario: the host's alone) */
        return;
    }
    if (type == SS_MSG_SEEN) {
        return; /* (the link's own, taken there: inside a message passed on it is nobody's) */
    }
    if (type == SS_MSG_PLACE) {
        gotPlace(from, p, n);
        return;
    }
    if (ssNetIsHost() && from >= 2 && (type == SS_MSG_NPCS || type == SS_MSG_MOBJS || type == SS_MSG_ROOM)) {
        /* (a room's lists only to those in that room) */
        forward(from, ~0u, 0, type, p, n, n < 16 ? NULL : (const char*)p, 0);
    }
    if (type == SS_MSG_PLAYER && n >= PLAYER_MIN) {
        PlayerMsg m;
        int k;
        memset(&m, 0, sizeof(m)); /* (an older game's, shorter: the fields added since are none) */
        memcpy(&m, p, n < sizeof(m) ? n : sizeof(m));
        /* (every name ends inside its field; every place is a number within any map) */
        m.map[15] = m.model[23] = m.anim[31] = m.pmodel[23] = m.panim[31] = m.lmodel[23] = m.lanim[31] = '\0';
        m.lua[sizeof(m.lua) - 1] = m.name[sizeof(m.name) - 1] = m.title[sizeof(m.title) - 1] = '\0';
        for (k = 0; k < 2; k++) {
            m.hmodel[k][23] = m.hanim[k][31] = '\0';
            m.hx[k] = saneFloat(m.hx[k]), m.hy[k] = saneFloat(m.hy[k]), m.hz[k] = saneFloat(m.hz[k]);
            m.hdir[k] = saneFloat(m.hdir[k]);
        }
        m.x = saneFloat(m.x), m.y = saneFloat(m.y), m.z = saneFloat(m.z), m.dir = saneFloat(m.dir);
        m.px = saneFloat(m.px), m.py = saneFloat(m.py), m.pz = saneFloat(m.pz), m.pdir = saneFloat(m.pdir);
        m.lx = saneFloat(m.lx), m.ly = saneFloat(m.ly), m.lz = saneFloat(m.lz), m.ldir = saneFloat(m.ldir);
        coopMarioWordCheck(from, &m);
        {
            /* (its player's state changed: passed on at once, as its game sent it) */
            const Other* o = &G.pl[from];
            const int now = o->count == 0 || !playerSame(&m, &o->s[(o->head + SAMPLES - 1) % SAMPLES], 0);
            gotPlayer(from, &m);
            if (ssNetIsHost() && from >= 2 && o->s[(o->head + SAMPLES - 1) % SAMPLES].ms == m.ms) {
                passPlace(from, SS_MSG_PLAYER, p, n, 0, now);
            }
        }
    } else if (gp != NULL && from == roomOwner() && from != ssNetMe()) {
        ssRoomMessage(type, p, n); /* (the room's owner's only) */
    }
}

const SsPeer* ssPeer(void) {
    return G.battlePeer >= 1 && G.battlePeer <= SS_PLAYERS && present(G.battlePeer) ? &G.pl[G.battlePeer].info
                                                                                     : &kNobody;
}

int ssBattlePeer(void) {
    return G.battlePeer;
}

const SsPeer* ssPeerOf(int player) {
    return present(player) ? &G.pl[player].info : &kNobody;
}

/* wait_peer's WHAT (input_pc.c): "card", "paused" (the host's), "paused_last" (the host's pause marked its last:
   "online last_pause"), "last_seen" (a guest that still sees that last pause up), "here" (linked at all), "host" (the host heard
   now: "!paused" alone also holds while the host is unheard, a link out), "battle" (in a
   battle), "field" (in the field: seq 2), "room" (in this game's room), "coop" (a co-op guest following the
   host), "free" (in the field, keys on), "busy" (a player not free), "map=NAME" (in that room); a count after it (e.g. "here3", "room2") asks that many other players at
   least, else one; '!' before it: none shows it */
#define LAST_SEEN_BACK_MS 15000 /* "!last_seen": the guests' time to be back after this host's own link was out */
static unsigned hoOvers(void); /* statesync_handoff_pc.inc */
static int testStep(const char* what); /* statesync_test_pc.inc: "act:talk", "act:block", "acts:N", "world" */
int portStateSyncPeerShows(const char* what) {
    const int negate = what[0] == '!';
    const int fewer = what[0] == '<'; /* ("<here3": fewer than 3 show it, as the frame one leaves) */
    char name[24];
    size_t n;
    int p, shows = 0, need = 1, stale = 0;
    if ((p = testStep(what)) >= 0) {
        return p;
    }
    snprintf(name, sizeof(name), "%s", negate || fewer ? what + 1 : what);
    if (strcmp(name, "handoff_over") == 0) {
        /* (onlhand 12-09) "handoff_over": this game saw a hand-off end, moved or not: the other guests of a
           netmatrix hand-off row stay till then (a fixed wait ran out while the host still waited for a stalled
           taker, and the host then waited for them for good) */
        shows = hoOvers() > 0;
        return negate ? !shows : shows;
    }
    if (strncmp(name, "look=", 5) == 0) {
        /* "look=P,N": this game took player P's Wardrobe colours N times at least (1: heard at all; each change
           is one more): two games' scripts and clips meet on a change of colours (a game with no picture: at once) */
#ifdef TTYD_BACKEND_AURORA
        int who = 0, times = 1;
        sscanf(name + 5, "%d,%d", &who, &times);
        shows = portCosmeticsLookTaken(who) >= times;
#else
        shows = 1;
#endif
        return negate ? !shows : shows;
    }
    if (strcmp(name, "fresh") == 0) {
        need = 0; /* (bare "fresh": every linked player fresh, none at all too: the others' scripts may be over) */
    }
    n = strlen(name);
    if (strncmp(name, "map=", 4) != 0) {
        while (n > 0 && name[n - 1] >= '0' && name[n - 1] <= '9') {
            n--;
        }
        if (name[n] != '\0') {
            need = atoi(name + n);
            name[n] = '\0';
        }
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        const SsPeer* o = ssPeerOf(p);
        if (strcmp(name, "fresh") == 0) {
            /* (fresh: a player's link heard within 1.5 s and answering pings, live both ways now: a stalled one's
               isn't. Not its player messages: a guest sends none while the host's world is paused) */
            /* (and one whose relay place a game holds while not linked: a stall's reconnect, its hello held) */
            if (p != ssNetMe() && (ssNetLinked(p) || ssNetPlaceHeld(p)) && !(o->valid && o->watch)) {
                /* (a light link's keep-alive and still places come up to 3 s apart, its pings with them) */
                const int light = ssNetLightLink(p);
                if (ssNetLinked(p) && ssNetQuietMs(p) >= 0 && ssNetQuietMs(p) < (light ? 4000 : 1500) &&
                    ssNetPongMs(p) >= 0 && ssNetPongMs(p) < (light ? 10000 : 6000)) {
                    shows++;
                } else {
                    stale++; /* (every linked player fresh: one stalled or half open holds it) */
                }
            }
            continue;
        }
        if (!o->valid) {
            continue;
        }
        /* (unpaused: the host here and its world not held: "!paused" passes as well with the host out of reach, and a
           guest on a half-open link took that for its pause's end and ended its script, c61-000) */
        if ((strcmp(name, "card") == 0 && (o->card[0] & 1)) || (strcmp(name, "paused") == 0 && p == 1 && o->paused) ||
            (strcmp(name, "unpaused") == 0 && p == 1 && !(o->paused & 1)) ||
            (strcmp(name, "paused_last") == 0 && p == 1 && (o->paused & 2)) ||
            (strcmp(name, "last_seen") == 0 && p >= 2 && (o->paused & 4)) ||
            strcmp(name, "here") == 0 || (strcmp(name, "host") == 0 && p == 1) ||
            (strcmp(name, "battle") == 0 && o->inBattle) ||
            (strcmp(name, "field") == 0 && o->seq == 2 && !o->inBattle) || (strcmp(name, "coop") == 0 && o->coop) ||
            (strcmp(name, "room") == 0 && gp != NULL && strcmp(o->map, gp->currentMapName) == 0) ||
            /* (free: in the field with its keys on, as a versus fight or a party game asks of the others; busy:
               a player, not a watcher, who isn't: on the title, loading, in a battle, a scene or a menu) */
            (strcmp(name, "free") == 0 && !o->watch && o->seq == 2 && !o->inBattle && !o->keysOff) ||
            (strcmp(name, "busy") == 0 && !o->watch && (o->seq != 2 || o->inBattle || o->keysOff)) ||
            (strncmp(name, "map=", 4) == 0 && strcmp(o->map, name + 4) == 0)) {
            shows++;
        }
    }
    if (negate && strcmp(name, "last_seen") == 0) {
        /* (no guest still sees the host's last pause up: each one still in the room heard saying so. A guest linked
           (or its place held for a reconnect) but unheard counts as still seeing it: the relay went quiet both ways
           in the pause, the guest's words stopped, and the host read the silence as "none sees it", went on and
           left; the guest, its link back, waited for a pause's end from a host already gone (42_egg, 63, 71 online,
           "wait_peer !paused" never). A guest really gone (no link, no place) holds nothing). Nor while this game's
           own way to the relay is out, or just back: it knows no place then, so the guest read as gone, the host
           went on and ended before it reconnected, and the guest came back to an empty room (80_cannon) */
        static unsigned long long sDownAt;
        const unsigned long long now = ssNetMs();
        if (ssNetSelfDown()) {
            sDownAt = now;
        }
        if (sDownAt != 0 && now - sDownAt < LAST_SEEN_BACK_MS) {
            return 0;
        }
        for (p = 2; p <= SS_PLAYERS; p++) {
            if (p != ssNetMe() && (ssNetLinked(p) || ssNetPlaceHeld(p)) && !ssPeerOf(p)->valid) {
                return 0;
            }
        }
        return shows == 0;
    }
    if (negate && strcmp(name, "paused") == 0) {
        /* (the host's pause seen over: the host heard now and not paused. A link out read as "!paused" too, so a guest
           took its own stall for the pause's end, went on and ended while the host still held its pause waiting for
           it) */
        return shows == 0 && (ssNetIsHost() || ssPeerOf(1)->valid);
    }
    return negate ? shows == 0 : fewer ? shows < need : shows >= need && stale == 0;
}

void portStateSyncTestPause(int on) {
    sTestPause = on;
    ssLog("test: this game reads as paused to the others: %s", on ? "on" : "off");
}

void portStateSyncMarkLastPause(void) {
    sLastPause = 1;
    ssLog("test: this game's pauses from now on are marked its last");
}

int ssPlayerHere(int player) {
    return gp != NULL && hereIn(player);
}

int ssNearestOther(float x, float y, float z, float* ox, float* oy, float* oz) {
    MarioWork* mario = marioGetPtr();
    float best;
    int p, found = 0;
    if (gp == NULL || mario == NULL) {
        return 0;
    }
    best = (mario->position.x - x) * (mario->position.x - x) + (mario->position.z - z) * (mario->position.z - z);
    for (p = 1; p <= SS_PLAYERS; p++) {
        const PlayerMsg* s;
        float d;
        if (p == ssNetMe() || !hereIn(p) || G.pl[p].info.watch || G.pl[p].info.keysOff || G.pl[p].info.inBattle ||
            G.pl[p].count == 0) {
            continue;
        }
        s = &G.pl[p].s[(G.pl[p].head + SAMPLES - 1) % SAMPLES];
        d = (s->x - x) * (s->x - x) + (s->z - z) * (s->z - z);
        (void)y;
        if (d < best) {
            best = d;
            *ox = s->x;
            *oy = s->y;
            *oz = s->z;
            found = 1;
        }
    }
    return found;
}

int ssBattleLinked(void) {
    return G.battlePeer != 0 && ssNetLinked(G.battlePeer);
}

int ssBattleRoomHeld(void) {
    /* (the host's battle begun while the relay was down was fought alone, never shared: battle id 0, and the guests
       back in the room a moment later had nothing to join, c60-049/087) */
    return G.on && (ssNetConnected() || (ssNetIsHost() && !G.watch));
}

/* the battle's player in this game's room (statesync_battle_pc.c) */
int ssSameRoom(void) {
    return gp != NULL && ssBattleLinked() && hereIn(G.battlePeer);
}

/* who a shared battle or scene would be with: a guest's, the host; the host's, while none runs, a
   guest free in its room (the lowest number), else one in its room, else any */
static void pickBattlePeer(void) {
    int p, pick = 0;
    if (!ssNetIsHost()) {
        G.battlePeer = 1;
        return;
    }
    if (ssBattleBusy() || ssBattleHeld()) {
        return;
    }
    if (G.battlePeer >= 2 && hereIn(G.battlePeer)) {
        return; /* (kept while it's in this room) */
    }
    for (p = 2; p <= SS_PLAYERS && pick == 0; p++) {
        if (hereIn(p) && !G.pl[p].info.inBattle && !G.pl[p].info.keysOff && !G.pl[p].info.watch) {
            pick = p;
        }
    }
    for (p = 2; p <= SS_PLAYERS && pick == 0; p++) {
        if (hereIn(p) && !G.pl[p].info.watch) {
            pick = p;
        }
    }
    for (p = 2; p <= SS_PLAYERS && pick == 0; p++) {
        if (present(p) && !G.pl[p].info.watch) {
            pick = p;
        }
    }
    if (pick != 0 && pick != G.battlePeer) {
        ssLog("battle: shared battles and scenes now with player %d", pick);
        G.battlePeer = pick;
    }
}

static float lerpAngle(float a, float b, float t) {
    float d = fmodf(b - a, 360.0f);
    if (d > 180.0f) {
        d -= 360.0f;
    } else if (d < -180.0f) {
        d += 360.0f;
    }
    return a + d * t;
}

/* player p where their game was a moment ago, between the two samples around it (a, b: their clocks; stands: how long the
   body had stood at b) */
static void between(SsGhostPose* out, const PlayerMsg* a, const PlayerMsg* b, float t, uint8_t stands, float ax, float ay,
                    float az, float adir, float bx, float by, float bz, float bdir, const char* model, const char* aanim,
                    const char* banim) {
    const float at = standAt(a->ms, b->ms, t, stands);
    out->x = ax + (bx - ax) * at;
    out->y = ay + (by - ay) * at;
    out->z = az + (bz - az) * at;
    out->dir = lerpAngle(adir, bdir, standDir(a->ms, b->ms, t, stands));
    snprintf(out->model, sizeof(out->model), "%s", model);
    snprintf(out->anim, sizeof(out->anim), "%s", t < 0.5f ? aanim : banim);
    out->chr = 0;
    out->costume = 0;
    out->pm64 = 0;
}

/* the time (their clock) a player's ghost is drawn at (port/net_smooth.h) */
static long long interpTarget(int p) {
    return (long long)(uint32_t)(smoothNow(&G.pl[p].smooth) - (uint32_t)portNetSmoothNow(&G.pl[p].smooth));
}

/* player p stands still from where they're drawn to where they should be: all of them drawn the same either way */
static int stillBetween(int p) {
    const Other* o = &G.pl[p];
    const long long to = (long long)(uint32_t)((uint32_t)ssNetMs() - (uint32_t)portNetSmoothWanted(&o->smooth, INTERP_MAX_MS));
    const long long from = interpTarget(p), lo = to < from ? to : from, hi = to < from ? from : to;
    const PlayerMsg *a, *b, *c, *d;
    float t, u;
    int i;
    if (!placeSpan(o, lo, &a, &b, &t) || !placeSpan(o, hi, &c, &d, &u)) {
        return 1; /* (nothing drawn) */
    }
    if (!drSame(a, b) || !drSame(b, c) || !drSame(c, d)) {
        return 0;
    }
    for (i = 0; i < o->count; i++) {
        const PlayerMsg* s = &o->s[(o->head + SAMPLES - o->count + i) % SAMPLES];
        if ((long long)s->ms > lo && (long long)s->ms < hi && !drSame(a, s)) {
            return 0;
        }
    }
    return 1;
}

/* each frame: how far behind each ghost is drawn, eased on; said in the log as it settles somewhere else */
static void interpStep(void) {
    const uint32_t now = (uint32_t)ssNetMs();
    int p;
    for (p = 1; p <= SS_PLAYERS; p++) {
        static int sSaid[SS_PLAYERS + 1];
        static uint32_t sSaidAt[SS_PLAYERS + 1];
        int behind;
        if (G.pl[p].smooth.n == 0) {
            continue;
        }
        portNetSmoothCalm(&G.pl[p].smooth, portOnl(PORT_ONL_NPC));
        portNetSmoothStep(&G.pl[p].smooth, now, INTERP_MAX_MS, stillBetween(p));
        behind = portNetSmoothBehindMs(&G.pl[p].smooth);
        if (now - sSaidAt[p] >= 5000u && abs(behind - sSaid[p]) >= 12) {
            sSaid[p] = behind;
            sSaidAt[p] = now;
            ssLog("smooth: player %d drawn %d ms past the way there (jitter %d ms, %s)", p, behind,
                  portNetSmoothJitterMs(&G.pl[p].smooth), ssNetDirect(p) ? "direct" : ssNetRoom() ? "relay" : "address");
        }
    }
}

int portStateSyncPlayerSmooth(int player, int* jitterMs) {
    if (!G.on || player < 1 || player > SS_PLAYERS || G.pl[player].smooth.n == 0) {
        return -1;
    }
    *jitterMs = portNetSmoothJitterMs(&G.pl[player].smooth);
    return portNetSmoothBehindMs(&G.pl[player].smooth);
}

/* player p at the time their ghost is drawn at, straight from their places (no correction eased in): what's there of
   out[]'s OTHER_EASES bodies, a bit each */
static int bodiesAt(int p, SsGhostPose out[OTHER_EASES]) {
    const PlayerMsg *a = NULL, *b = NULL;
    float t = 0.0f;
    int k, had = 1;
    SsGhostPose* me = &out[0];
    if (!placeSpan(&G.pl[p], interpTarget(p), &a, &b, &t)) {
        return 0;
    }
    between(me, a, b, t, b->stands[0], a->x, a->y, a->z, a->dir, b->x, b->y, b->z, b->dir, a->model, a->anim, b->anim);
    me->chr = a->playAs;
    me->costume = a->costume;
    /* (one walking unseen in their game, Luigi in its place, isn't drawn here either) */
    if (a->hasPartner && b->hasPartner && !((a->hasPartner | b->hasPartner) & PARTNER_UNSEEN) &&
        !strcmp(a->pmodel, b->pmodel)) {
        had |= 2;
        between(&out[1], a, b, t, b->stands[1], a->px, a->py, a->pz, a->pdir, b->px, b->py, b->pz, b->pdir, a->pmodel,
                a->panim, b->panim);
        out[1].pm64 = a->pm64; /* their own pick, drawn on their partner's ghost */
    }
    if (a->hasLuigi && b->hasLuigi && !strcmp(a->lmodel, b->lmodel)) {
        had |= 4;
        between(&out[2], a, b, t, b->stands[2], a->lx, a->ly, a->lz, a->ldir, b->lx, b->ly, b->lz, b->ldir, a->lmodel,
                a->lanim, b->lanim);
    }
    for (k = 0; k < 2; k++) {
        if (a->hasHelper[k] && b->hasHelper[k] && strcmp(a->hmodel[k], b->hmodel[k]) == 0) {
            had |= 8 << k;
            between(&out[3 + k], a, b, t, b->standsHelper[k], a->hx[k], a->hy[k], a->hz[k], a->hdir[k], b->hx[k], b->hy[k],
                    b->hz[k], b->hdir[k], a->hmodel[k], a->hanim[k], b->hanim[k]);
        }
    }
    return had;
}

/* the same for gotPlayer: nothing for one not drawn here (no ghost up: nothing to ease) */
static int easeBodies(int p, SsGhostPose out[OTHER_EASES]) {
    int had;
    sHeldAgainst = 1;
    had = G.pl[p].ghostShown ? bodiesAt(p, out) : 0;
    sHeldAgainst = 0;
    return had;
}

static void easeIn(int p, int body, SsGhostPose* at) {
    portNetEaseAt(&G.pl[p].ease[body], (uint32_t)ssNetMs(), &at->x, &at->y, &at->z);
}

static int interpolate(int p, SsGhostPose* me, SsGhostPose* partner, int* hasPartner, SsGhostPose* luigi,
                       int* hasLuigi) {
    SsGhostPose at[OTHER_EASES];
    const int had = bodiesAt(p, at);
    int k;
    if (!had) {
        return 0;
    }
    for (k = 0; k < 3; k++) {
        if (had >> k & 1) {
            easeIn(p, k, &at[k]);
        }
    }
    *me = at[0];
    *hasPartner = (had & 2) != 0;
    if (*hasPartner) {
        *partner = at[1];
    }
    *hasLuigi = (had & 4) != 0;
    if (*hasLuigi) {
        *luigi = at[2];
    }
    return 1;
}

/* ---- the frame ---- */

static void watchSet(void);
static void modesFrame(void); /* statesync_modes_pc.inc */
/* the host hand-off (statesync_handoff_pc.inc) */
static void handoffFrame(void);
static const char* handoffWaitName(void);
static int handoffSaveHere(int asked);
static int handoffKeep(const char* why);  /* the room's adventure hosted on here: this player's copy of it, now */
static int successionNamed(void);
static int resumeAsPlayer(const SsResumeFile* r);
static void handoffWorldGone(void);
static int handoffAway(void);
static int handoffBack(void);
static int succLeave(void);
static void titleJoinImage(const uint8_t* p, size_t n);
static int sLeftPassed; /* (succLeave: the room goes on with a guest: not over) */
static int sHoQuiet; /* (coopLeave: this session is left for the hand-off: no goodbye, no "where now" window) */
static int sLeaveEnd; /* (portStateSyncLeaveEnd: the host's Leave ends the room for everyone, nobody takes it) */

int portStateSyncOn(void) {
    if (!G.checked) {
        const char* v = getenv("TTYD_SYNC_LOG");
        G.checked = 1;
        G.on = ssNetStart(); /* (tests: the environment's; players: the menu, the launcher, an invite) */
        G.logEvery = v != NULL && (int)strtol(v, NULL, 10) > 0 ? (unsigned)(int)strtol(v, NULL, 10) : 60;
        G.lastSeq = -1;
        if (G.on) {
            watchSet();
        }
    }
    return G.on;
}

int portStateSyncLinked(void) {
    return portStateSyncOn() && ssNetConnected();
}

static void roomFrame(void) {
    const int me = ssNetMe();
    const int follows = G.watch || portStateSyncCoopGuest(); /* (the host's world: never this game's room) */
    int same = 0, owner = 0, lowest = follows ? 0 : me, p;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (hereIn(p) && !G.pl[p].info.watch) { /* (a watcher never owns a room) */
            same = 1;
            if (owner == 0 && G.pl[p].info.owns) {
                owner = p;
            }
            if (lowest == 0 || p < lowest) {
                lowest = p;
            }
        }
    }
    if (strcmp(G.map, gp->currentMapName) != 0 || G.seq != SEQ_GAME) {
        if (strcmp(G.map, gp->currentMapName) != 0) {
            snprintf(G.map, sizeof(G.map), "%s", gp->currentMapName);
            G.roomFrames = 0;
            G.owns = 0;
            ssRoomReset();
        }
    } else {
        G.roomFrames++;
    }
    /* who owns the room's enemies and objects: whoever was here first among everyone (one coming
       into a room another owns follows it); at once (two claim, or none does), the lowest player
       number: the host first */
    if (G.seq == SEQ_GAME) {
        if (follows && (ssNetConnected() || guestGrace())) {
            G.owns = 0;
        } else if (!same) {
            G.owns = 1;
        } else if (G.owns && owner != 0 && owner < me) {
            G.owns = 0;
            ssLog("room: player %d and this game both claimed %s; player %d keeps it", owner, G.map, owner);
        } else if (!G.owns && owner == 0 && lowest == me) {
            G.owns = 1;
        }
    }
    ssRoomFrame(G.frame, same, G.owns);
}

/* Tests (headless has no menu): the Start menu's actions at a frame, as a player would choose them.
 * $TTYD_SYNC_MENU_JOIN_AT=<frame>:<code or address> joins then (portStateSyncJoin; with
 * TTYD_SYNC_TEST_RELAY for a code), $TTYD_SYNC_MENU_HOST_AT=<frame>[:address] hosts a room (or by
 * address: on $TTYD_SYNC_PORT), $TTYD_SYNC_LEAVE_AT=<frame> leaves (portStateSyncLeave). */
static void menuTests(void) {
    static unsigned sFrame;
    static int sRead, sJoinAt = -1, sHostAt = -1, sLeaveAt = -1, sHostAddress, sHostListed, sAgainAt = -1;
    static char sJoin[64], sAgain[16];
    sFrame++;
    if (!sRead) {
        const char* v;
        sRead = 1;
        if ((v = getenv("TTYD_SYNC_MENU_JOIN_AT")) != NULL && strchr(v, ':') != NULL) {
            sJoinAt = (int)strtol(v, NULL, 10);
            snprintf(sJoin, sizeof(sJoin), "%s", strchr(v, ':') + 1);
        }
        if ((v = getenv("TTYD_SYNC_MENU_HOST_AT")) != NULL) {
            sHostAt = (int)strtol(v, NULL, 10);
            sHostAddress = strstr(v, ":address") != NULL;
            sHostListed = strstr(v, ":listed") != NULL;
        }
        /* $TTYD_SYNC_MENU_AGAIN_AT=<frame>:<code>: Play again with a friend whose room this game hosted */
        if ((v = getenv("TTYD_SYNC_MENU_AGAIN_AT")) != NULL && strchr(v, ':') != NULL) {
            sAgainAt = (int)strtol(v, NULL, 10);
            snprintf(sAgain, sizeof(sAgain), "%s", strchr(v, ':') + 1);
        }
        if ((v = getenv("TTYD_SYNC_LEAVE_AT")) != NULL) {
            sLeaveAt = (int)strtol(v, NULL, 10);
        }
    }
    if ((int)sFrame == sJoinAt) {
        ssLog("test: the menu's Join with %s: %s", sJoin, portStateSyncJoin(sJoin) ? "on" : portStateSyncNote());
    }
    if ((int)sFrame == sAgainAt) {
        ssLog("test: the menu's Play again: %s", portStateSyncHostCode(sAgain) ? "hosting" : portStateSyncNote());
    }
    if ((int)sFrame == sHostAt) {
        const char* port = getenv("TTYD_SYNC_PORT");
        if (sHostListed) {
            portStateSyncListAs("Tester");
        }
        ssLog("test: the menu's Host%s: %s", sHostAddress ? " by address" : " a room",
              portStateSyncHost(sHostAddress, port != NULL ? (int)strtol(port, NULL, 10) : 0) ? portStateSyncCode()
                                                                            : portStateSyncNote());
    }
    if ((int)sFrame == sLeaveAt) {
        const unsigned long long t0 = ssNetMs();
        ssLog("test: the menu's Leave");
        portStateSyncLeave();
        /* (the game never waits on the network: a relay thread stuck connecting is let go, not waited for) */
        ssLog("test: Leave took %llu ms", (unsigned long long)(ssNetMs() - t0));
    }
    /* $TTYD_SYNC_MENU_AT=<frame>:<pit|tower|versus|raid>[,<frame>:...]: the Online tab's rows for the modes,
       chosen at those frames (versus+N: the opponent N steps on from the first one). A refusal that can clear (the
       other game not connected yet, busy, or a shared battle or scene under way) is tried again each frame
       for up to $TTYD_SYNC_MENU_RETRY frames (3600): a loaded machine's other game once reached the field
       after the one frame named, and the fight never happened. */
    {
        enum { MENU_AT_ROWS = 32 }; /* (testpass.py's lint menu_at_rows keeps scenarios within it) */
        static const char* sAt;
        static int sAtRead, sRetry, sTooMany;
        static unsigned char sDone[MENU_AT_ROWS], sStepped[MENU_AT_ROWS], sSaid[MENU_AT_ROWS];
        const char* v;
        int row = 0;
        if (!sAtRead) {
            const char* r = getenv("TTYD_SYNC_MENU_RETRY");
            sAtRead = 1;
            sAt = getenv("TTYD_SYNC_MENU_AT");
            sRetry = r != NULL && *r ? (int)strtol(r, NULL, 10) : 3600;
        }
        for (v = sAt; v != NULL && *v != '\0'; row++) {
            const char* what = strchr(v, ':');
            const char* why = "";
            int ok = 0;
            const int at = (int)strtol(v, NULL, 10);
            if (what == NULL) {
                break;
            }
            what++;
            if (row >= MENU_AT_ROWS && !sTooMany) {
                /* (never skipped without a word: a check on a later effect alone would pass untried) */
                sTooMany = 1;
                ssLog("test: TTYD_SYNC_MENU_AT has more than %d rows: row %d on never run", MENU_AT_ROWS, row + 1);
            }
            if (row < MENU_AT_ROWS && !sDone[row] && (int)sFrame >= at) {
                if (!strncmp(what, "pit", 3) || !strncmp(what, "tower", 5)) {
                    ok = portStateSyncTogether(what[0] == 'p' ? PORT_TOGETHER_PIT : PORT_TOGETHER_TOWER, &why);
                } else if (!strncmp(what, "versus", 6) && what[6] == '+' && !sStepped[row] &&
                           portStateSyncVersusChoices() < (int)strtol(what + 7, NULL, 10) + 1) {
                    /* (versus+N: N steps on needs N + 1 opponents it can choose. One still joining (a slower game's boot:
                       nothing held for it in each player's own game) left the step wrapped back to player 2,
                       online_a_versus3: tried again each frame till the deadline) */
                    why = "Not connected yet: the opponent named isn't here";
                } else if (!strncmp(what, "versus", 6)) {
                    int k;
                    /* (stepped once: a retry asks the same opponent again. Counted from the first opponent, not
                       the battle peer of the moment: that moves to whoever last shared a battle or scene, and
                       versus+1 once wrapped from player 3 back to player 2) */
                    if (what[6] == '+' && !sStepped[row]) {
                        portStateSyncVersusStep(0);
                    }
                    for (k = what[6] == '+' && !sStepped[row] ? (int)strtol(what + 7, NULL, 10) : 0; k > 0; k--) {
                        portStateSyncVersusStep(1);
                    }
                    sStepped[row] = 1;
                    ok = portStateSyncVersus(&why);
                } else if (!strncmp(what, "raid", 4)) {
#ifdef TTYD_BACKEND_AURORA
                    ok = portRaidStart(&why);
#else
                    why = "Not in this build.";
#endif
                }
                {
                    const char* said = why != NULL ? why : "";
                    const int clears = !ok && (strstr(said, "Not connected") != NULL || strstr(said, "busy") != NULL ||
                                               strstr(said, "under way") != NULL);
                    const int last = !clears || (int)sFrame - at >= sRetry;
                    if (ok || last) {
                        sDone[row] = 1;
                        ssLog("test: the menu's %.*s: %s%s", (int)strcspn(what, ","), what, ok ? "begun" : said,
                              !ok && clears ? " (tried until the deadline)" : "");
                    } else if (!sSaid[row]) {
                        sSaid[row] = 1; /* (the first refusal said once, then tried each frame) */
                        ssLog("test: the menu's %.*s: %s (trying again each frame)", (int)strcspn(what, ","), what,
                              said);
                    }
                }
            }
            v = strchr(what, ',');
            v = v != NULL ? v + 1 : NULL;
        }
    }
}

/* ---- watchers ----
 * A watcher's game follows the host's: warped to the host's room as the host goes, its own Mario and
 * partner hidden and kept where the host's Mario is (the camera follows it), the host's ghost drawn
 * there. It sends no progress (it takes the others', as any player's game does), owns no room, isn't
 * drawn in the others' games and isn't asked into scenes or versus fights. A shared battle takes it
 * as a watcher: it plays the battle from the players' controllers and is never waited for
 * (statesync_battle_pc.c). */

void portCoopNotice(const char* english); /* second_player_pc.c: a notice over the picture */
void portCoopNoticeMade(const char* shown); /* second_player_pc.c: one already the game's (keeps the pointer) */

static int sWatchNext; /* the menu's choice for the next join */

void portStateSyncWatchNext(int on) {
    sWatchNext = on != 0;
}

int portStateSyncWatcher(void) {
    return G.on && G.watch;
}

int portStateSyncHostPick(void) {
    const Other* o = &G.pl[1];
    if (!G.on || ssNetIsHost() || o->count <= 0) {
        return -1;
    }
    return o->s[(o->head + SAMPLES - 1) % SAMPLES].playAs;
}

/* a room come into with no place of the host's known yet: portStateSyncArriveLate */
static struct {
    char map[16];
    unsigned long long since;
} sArriveNone;
#define ARRIVE_WAIT_MS 5000

/* the host's newest place in that room, in its field: the follow's warps go where the host is */
static int hostPlaceIn(const char* map, float* x, float* y, float* z) {
    int i;
    for (i = 0; i < G.pl[1].count; i++) {
        const PlayerMsg* s = &G.pl[1].s[(G.pl[1].head + SAMPLES - 1 - i) % SAMPLES];
        if (strncmp(s->map, map, sizeof(s->map)) != 0) {
            break; /* (onlfollow2 12-09: older words of that room are from an earlier stay there, not this one) */
        }
        /* (only a place said from that room's field: while the host's game still loads it, its word names
           the room but Mario is still where he was in the last one; the follow now starts then) */
        if (s->inBattle || s->seq != SEQ_GAME || !isfinite(s->x) || !isfinite(s->y) || !isfinite(s->z) ||
            fabsf(s->x) >= 1e6f || fabsf(s->y) >= 1e6f || fabsf(s->z) >= 1e6f) {
            continue;
        }
        *x = s->x;
        *y = s->y;
        *z = s->z;
        return 1;
    }
    return 0;
}

int portStateSyncArrivePlace(const char* map, float* x, float* y, float* z) {
    sArriveNone.map[0] = '\0';
    if (!G.on || map == NULL || map[0] == '\0' || x == NULL || y == NULL || z == NULL) {
        return 0;
    }
    if (ssBattlePullArrive(map, x, y, z)) {
        ssLog("arrive: %s by no entrance, beside the other player's scene (%.0f, %.0f, %.0f)", map, *x, *y, *z);
        return 1;
    }
    if (!portStateSyncCoopGuest() && !G.watch) {
        return 0;
    }
    if (hostPlaceIn(map, x, y, z)) {
        ssLog("arrive: %s by no entrance, at the host's place (%.0f, %.0f, %.0f)", map, *x, *y, *z);
        return 1;
    }
    ssLog("arrive: %s by no entrance, no place of the host's there yet: the room's origin", map);
    snprintf(sArriveNone.map, sizeof(sArriveNone.map), "%s", map);
    sArriveNone.since = 0;
    return 0;
}

/* that room loaded, its script not begun: the host's own game may still be loading it (this one quicker). Begun at the
   room's origin, a script there took this game's Mario alone (tik_01's Goomba bullies, on this screen only) */
int portStateSyncArriveLate(const char* map, float* x, float* y, float* z) {
    const Other* h = &G.pl[1];
    unsigned long long waited;
    if (sArriveNone.map[0] == '\0' || map == NULL || strcmp(sArriveNone.map, map) != 0 || !G.on) {
        return 0;
    }
    if (sArriveNone.since == 0) {
        sArriveNone.since = ssNetMs();
    }
    waited = ssNetMs() - sArriveNone.since;
    if (ssBattlePullArrive(map, x, y, z) || hostPlaceIn(map, x, y, z)) {
        ssLog("arrive: %s by no entrance, at the host's place (%.0f, %.0f, %.0f), %llu ms waited for", map, *x, *y, *z,
              waited);
        sArriveNone.map[0] = '\0';
        return 1;
    }
    if (ssNetLinked(1) && h->count > 0 && h->info.seq == SEQ_MAP_CHANGE && !strncmp(h->info.map, map, sizeof(h->info.map)) &&
        waited < ARRIVE_WAIT_MS) {
        return -1;
    }
    ssLog("arrive: %s: no place of the host's after %llu ms: on from the room's origin", map, waited);
    sArriveNone.map[0] = '\0';
    return 0;
}

int portStateSyncCoopHostPartnerOut(void) {
    const PlayerMsg* s;
    if (!portStateSyncCoopGuest() || G.pl[1].count == 0) {
        return -1;
    }
    s = &G.pl[1].s[(G.pl[1].head + SAMPLES - 1) % SAMPLES]; /* (the newest) */
    if (s->inBattle || !s->hasPartner) {
        return -1;
    }
    return (s->hasPartner & PARTNER_UNSEEN) ? 0 : 1;
}

int ssWatchChosen(void) {
    const char* v = getenv("TTYD_SYNC_WATCH");
    const int want = sWatchNext || (v != NULL && (int)strtol(v, NULL, 10) > 0);
    /* (watching is a Lab: online supports co-op; off, the join plays a seat) */
    return want && portOnlineLabOr("online_watch", "joining to watch");
}

static void watchSet(void) {
    G.watch = !ssNetIsHost() && ssWatchChosen();
    G.watchWarp[0] = 0;
    G.watchNotice = 0;
    if (G.watch) {
        ssLog("watch: this game watches the host's");
    }
}

static void watchShow(int hidden) {
    MarioWork* mario = marioGetPtr();
    PartyEntry* party = partyGetPtr(marioGetPartyId());
    if (mario != NULL) {
        mario->dispFlags = hidden ? (mario->dispFlags | MARIO_DISP_FLAG_HIDDEN)
                                  : (mario->dispFlags & ~(u32)MARIO_DISP_FLAG_HIDDEN);
    }
    if (party != NULL) {
        party->flags2 = hidden ? (party->flags2 | PARTY_DISP_FLAG_HIDDEN) : (party->flags2 & ~PARTY_DISP_FLAG_HIDDEN);
    }
}

/* A watcher's status bar pinned open: its hidden Mario is set where the one watched stands each sample, so the
   game's own open-when-still / close-when-moving rule flipped it every few seconds (the spectate strip jumping
   with it). Pinned only while nothing else forces it (a message window's force wins; ours comes back after) and let
   go when watching ends. */
StatusWindowWork* portStatusWinWork(void); /* statuswindow.c */
static int sWatchHudPinned;

static void watchHudPin(int on) {
    StatusWindowWork* w = portStatusWinWork();
    const WindowWork* menu = winGetPtr();
    if (w == NULL) {
        return;
    }
    if (on && menu != NULL && menu->menuState > 0 && menu->menuState < 100) {
        /* (the Start menu up: let go, so the bars hide under it as in a game alone; pinned again once it's closed.
           Pinned, the HP bars and coins drew through the tab row, raid2_online_lobby's watch_ask, J2 11-20) */
        on = 0;
    }
    if (on) {
        if (!(w->flags & (STATUSWIN_FLAG_FORCE_OPEN | STATUSWIN_FLAG_FORCE_CLOSE))) {
            statusWinForceOpen();
            sWatchHudPinned = 1;
        }
    } else if (sWatchHudPinned) {
        sWatchHudPinned = 0;
        if (w->flags & STATUSWIN_FLAG_FORCE_OPEN) {
            statusWinForceOff();
        }
    }
}

/* The host's name as this screen shows it, else "the host" (translated) */
static void hostName(char* out, size_t size) {
    portStateSyncPlayerNameShown(1, out, size);
    if (out[0] == '\0') {
        snprintf(out, size, "%s", portTrGame("the host"));
    }
}

/* A guest that joins with its Start menu up (it joined from its Online page): the menu is closed for it,
   through the menu's own close (win_root.c: the Online page's Close, or B at the tabs: the camera, the map,
   the sound, the letterbox and the system level put back as ever), and its game follows the host's from
   there. "Joining <host>'s game..." meanwhile. If the menu can't close by itself in 10 seconds (a page of
   the game's own open: the player is in it), it's the player's, as any menu opened later is (followHeld). */
static struct {
    int want;
    unsigned at;
    int told;
} sJoinClose;

static void joinMenuBegin(int player) {
    if (ssNetIsHost() || player != 1 || gp == NULL || seqGetSeq() != SEQ_GAME || !winCheck()) {
        return;
    }
    sJoinClose.want = 1;
    sJoinClose.at = G.frame;
    sJoinClose.told = 0;
    ssLog("join: this game's Start menu is up: closed for the host's game");
}

static void joinMenuFrame(void) {
    if (!sJoinClose.want) {
        return;
    }
    if (!winCheck() || !ssNetConnected()) {
        ssLog("join: this game's Start menu %s", winCheck() ? "stays (not linked any more)" : "closed");
        sJoinClose.want = 0;
        return;
    }
    if (!sJoinClose.told && (G.pl[1].name[0] != '\0' || G.frame - sJoinClose.at > 60)) {
        static char sText[160];
        char name[SS_NAME * 2];
        hostName(name, sizeof(name));
        snprintf(sText, sizeof(sText), portTrGame("Joining %s's game..."), name);
        portCoopNoticeMade(sText);
        sJoinClose.told = 1;
    }
    if (G.frame - sJoinClose.at > 600) {
        ssLog("join: this game's Start menu didn't close by itself (a page of the game's open): the player's");
        sJoinClose.want = 0;
    }
}

int portStateSyncMenuCloseWanted(void) {
    return sJoinClose.want && portStateSyncOn();
}

/* A guest's warp after the host's world (co-op's, a watcher's; the Pit's follow checks winCheck itself) waits
   while its Start menu is up: a map change under the open menu wiped it before its close put the field back
   (its backdrop's 3D camera and map off: the guests saw only black). The menu up at the join is closed for
   the player (above); one opened later is the player's: "<host> went to another room: close the menu to
   follow", and closing it takes the guest along at once. 1: held (said once a map). */
static int followHeld(const char* who, const char* map) {
    static char sSaid[16];
    if (!strcmp(map, "gor_td")) {
        /* (the card duels' own stage, its two players' alone: whoever came along had no duel there, was sent back,
           and came along again until the duel was over. Waited for where they are) */
        return 1;
    }
    if (!winCheck()) {
        sSaid[0] = '\0';
        return 0;
    }
    if (strcmp(sSaid, map) != 0 && !sJoinClose.want) {
        static char sText[192];
        char name[SS_NAME * 2];
        snprintf(sSaid, sizeof(sSaid), "%s", map);
        ssLog("%s: the host is in %s: along once this game's Start menu is closed", who, map);
        hostName(name, sizeof(name));
        snprintf(sText, sizeof(sText), portTrGame("%s went to another room: close the menu to follow."), name);
        portCoopNoticeMade(sText);
    }
    return 1;
}

/* The Pit's floors are a handful of maps, and which floor one is a word of each player's own file says, which never crosses
   (GSW_JON_FLOOR). Who plays in the host's world, or watches it, came to their own file's floor: other enemies than the
   host's, and stood there while the host went down. The word is the host's in that copy: set by the floor their place says
   (SsPeer.modeFloor), before the room loads here */
static int peerFloorOk(const SsPeer* o); /* statesync_modes_pc.inc */
static int sHostWorld;                   /* statesync_coop_pc.inc */

/* the floor the host's room is, 1 to 100; 0 it is no floor of the Pit (or a run's room, which are the Pit's maps too) */
static int pitHostFloor(const Other* h) {
    return h->info.modeFloor / 1000 == 1 && peerFloorOk(&h->info) ? h->info.modeFloor % 1000 : 0;
}

/* on the way to the host's room */
static void pitFloorTake(const Other* h) {
    const int floor = sHostWorld ? pitHostFloor(h) : 0;
    G.pitHost = floor;
    G.pitReloads = h->reloads;
    if (floor != 0 && swByteGet(GSW_JON_FLOOR) != floor - 1) {
        ssLog("pit: the host is on floor %d: here too (this game's was %d)", floor, swByteGet(GSW_JON_FLOOR) + 1);
        swByteSet(GSW_JON_FLOOR, floor - 1);
    }
}

/* the host is settled in this map on another floor of it. (Once: a floor this game's room doesn't take isn't tried again
   until the host moves on) */
static int pitFloorOther(const Other* h) {
    const int floor = sHostWorld && h->info.seq == SEQ_GAME ? pitHostFloor(h) : 0;
    return floor != 0 && myModeFloor() / 1000 == 1 && myModeFloor() != h->info.modeFloor &&
           !(G.pitHost == floor && G.pitReloads == h->reloads);
}

/* a watcher in the host's room: after the host to another floor of the same map. 1: on the way */
static int watchPitFloor(const Other* h) {
    if (!pitFloorOther(h) || followHeld("watch", gp->currentMapName)) {
        return 0;
    }
    snprintf(G.watchWarp, sizeof(G.watchWarp), "%s", gp->currentMapName);
    G.watchWarpAt = G.frame;
    ssLog("watch: the host went on to floor %d: after them", pitHostFloor(h));
    pitFloorTake(h);
    seqSetSeq(SEQ_MAP_CHANGE, G.watchWarp, NULL); /* (this game's copy: seqSetSeq keeps the pointer) */
    return 1;
}

/* A guest in the host's room: what its screen shows, once it has been there a second and a half with no menu
   up (port/screen_live.h: "live", or what hides the field), and again if that changes (tests read the line); a
   new room or a gap (a battle, a scene, a session over) starts it again */
static void screenNote(const char* who) {
    static char sMap[16];
    static unsigned sFrames, sLast;
    static int sLive = -1;
    char what[96];
    int live;
    const int gap = G.frame != sLast + 1;
    sLast = G.frame;
    if (gap || strcmp(sMap, gp->currentMapName) != 0) {
        snprintf(sMap, sizeof(sMap), "%s", gp->currentMapName);
        sFrames = 0;
        sLive = -1;
    }
    if (winCheck() || ++sFrames < 90) {
        return;
    }
    live = portScreenLive(what, sizeof(what));
    if (live != sLive) {
        sLive = live;
        ssLog("%s: this game's screen in %s: %s", who, gp->currentMapName, what);
    }
}

/* the spectator camera (statesync_spectate_pc.inc): whom a watcher follows; the host's is watchFrame's own */
enum { SPOT_HOST, SPOT_FOLLOW, SPOT_ROOM, SPOT_HOLD };
static int spectateSpot(char map[16], float pos[3]);
static void spectateGo(int how, const char* map, const float pos[3], MarioWork* mario);

static void watchFrame(void) {
    const Other* h = &G.pl[1];
    MarioWork* mario = marioGetPtr();
    {
        /* $TTYD_SYNC_WATCH_AT=<frame> (tests): a guest playing until then watches from then (to come
           into the host's room while a battle is under way) */
        static int sAt = -1;
        if (sAt < 0) {
            const char* v = getenv("TTYD_SYNC_WATCH_AT");
            sAt = v != NULL ? (int)strtol(v, NULL, 10) : 0;
        }
        if (sAt > 0 && !G.watch && !ssNetIsHost() && G.frame >= (unsigned)sAt) {
            sAt = 0;
            G.watch = 1;
            ssLog("watch: (test) this game watches the host's from now");
        }
    }
    if (!G.watch || !ssNetConnected()) {
        watchHudPin(0);
        return;
    }
    if (G.seq != SEQ_GAME || seqCheckSeq() || gp->inBattle || ssBattleBusy() || mario == NULL) {
        return;
    }
    ssKeysHold();
    watchShow(1);
    watchHudPin(1);
    if (portSpectateFollowed() == 1 && (G.watchNotice == 0 || G.frame - G.watchNotice >= 600)) {
        /* (by name, as the spectator camera's own "Watching Test Guest.": "Watching the host's game." read as
           another thing, review) */
        static char sText[160];
        char name[SS_NAME * 2];
        G.watchNotice = G.frame; /* (another player followed, or the free camera: its own notice said it) */
        hostName(name, sizeof(name));
        snprintf(sText, sizeof(sText), portTrGame("Watching %s."), name);
        portCoopNoticeMade(sText);
    }
    if (!present(1) || h->count == 0 || (h->info.seq != SEQ_GAME && h->info.seq != SEQ_BATTLE)) {
        return;
    }
    {
        /* the spectator camera's pick (statesync_spectate_pc.inc): another player followed, or the free camera */
        char spotMap[16];
        float spot[3];
        const int how = spectateSpot(spotMap, spot);
        if (how == SPOT_FOLLOW && !strcmp(spotMap, gp->currentMapName)) {
            /* (their name over them: who is followed shows. A partner's tag sits low over them, but beside the
               host's Mario it ran into his cap (review, r63_mpfix7 strip_guest): there it goes up to his tag's
               height, clear of him) */
            float at[3] = {spot[0], spot[1], spot[2]};
            SsGhostPose hm, hp, hl;
            int hasP = 0, hasL = 0;
            if (portSpectateFollowed() != 1 && !strcmp(h->info.map, gp->currentMapName) &&
                interpolate(1, &hm, &hp, &hasP, &hl, &hasL) && fabsf(hm.x - spot[0]) < 50.0f &&
                fabsf(hm.z - spot[2]) < 40.0f && at[1] < hm.y + 12.0f) {
                at[1] = hm.y + 12.0f; /* (+ the mark's 32 for players 2-4: Mario's 44) */
            }
            portSpectateMark(portSpectateFollowed(), at);
        } else if (how == SPOT_HOST && !strcmp(h->info.map, gp->currentMapName) && h->info.seq == SEQ_GAME) {
            SsGhostPose hm, hp, hl;
            int hasP = 0, hasL = 0;
            if (interpolate(1, &hm, &hp, &hasP, &hl, &hasL)) {
                const float at[3] = {hm.x, hm.y, hm.z};
                portSpectateMark(1, at);
            }
        }
        if (how != SPOT_HOST) {
            spectateGo(how, spotMap, spot, mario);
            return;
        }
    }
    if (strcmp(h->info.map, gp->currentMapName) != 0) {
        /* (once, then again every few seconds while this game is settled in another room: an entry script that
           moved it on, a warp that didn't take) */
        const int again = !strcmp(G.watchWarp, h->info.map) && G.frame - G.watchWarpAt >= FOLLOW_RETRY_FRAMES;
        if ((strcmp(G.watchWarp, h->info.map) != 0 || again) && ssMapNameOk(h->info.map, sizeof(h->info.map)) &&
            !followHeld("watch", h->info.map)) {
            snprintf(G.watchWarp, sizeof(G.watchWarp), "%s", h->info.map);
            G.watchWarpAt = G.frame;
            ssLog("watch: the host went to %s: after them%s", h->info.map, again ? " (again: this game is elsewhere)" : "");
            pitFloorTake(h);
            seqSetSeq(SEQ_MAP_CHANGE, G.watchWarp, NULL); /* (this game's copy: seqSetSeq keeps the pointer) */
        }
        return;
    }
    if (watchPitFloor(h)) {
        return;
    }
    if (h->info.seq != SEQ_GAME) {
        return; /* (in a battle: joined under way, statesync_battle_pc.c) */
    }
    screenNote("watch");
    {
        const PlayerMsg* m = &h->s[(h->head + SAMPLES - 1) % SAMPLES];
        mario->position.x = m->x;
        mario->position.y = m->y;
        mario->position.z = m->z;
    }
}

static int sRestoreKeys, sRestoreWatchShow, sRestoreCoopHide;
static void ssModesReset(void);
static int worldHasMirror(void);

#include "statesync_coop_pc.inc"
#include "statesync_hold_pc.inc"
#include "statesync_world_pc.inc"
#include "statesync_resync_pc.inc"
#include "statesync_party_pc.inc"
#include "statesync_spectate_pc.inc"
#include "statesync_follow_pc.inc"
#include "statesync_wire_pc.inc"
#include "mario_lead_rooms.inc"
#include "statesync_mario_pc.inc"
#include "statesync_apart_pc.inc"
#include "statesync_call_pc.inc"
#include "statesync_feel_pc.inc"
#include "statesync_test_pc.inc"

static void launchFrame(void);

/* the tests' stuck-screen check (testpass.py's online checks, docs/TESTING.md): the field hidden (portScreenLive:
   black, covered by a fade, a fade that never ends; not a battle or a map change) said once it has been for 300
   frames, every 600 after, when the picture shows again, and at the end (portStateSyncExitDrain) */
static unsigned sCoveredSince, sCoveredSaid;
static char sCoveredWhat[96];

static void screenFrame(void) {
    char what[96];
    unsigned n;
    if (portScreenLive(what, sizeof(what)) || strncmp(what, "not the field", 13) == 0) {
        if (sCoveredSince != 0 && G.frame - sCoveredSince >= 300) {
            ssLog("screen: shown again after %u frames covered (%s)", G.frame - sCoveredSince, sCoveredWhat);
        }
        sCoveredSince = 0;
        return;
    }
    if (sCoveredSince == 0) {
        sCoveredSince = G.frame;
        sCoveredSaid = 0;
    }
    snprintf(sCoveredWhat, sizeof(sCoveredWhat), "%s", what);
    n = G.frame - sCoveredSince;
    if (n >= 300 && (sCoveredSaid == 0 || n - sCoveredSaid >= 600)) {
        sCoveredSaid = n;
        ssLog("screen: covered %u frames (%s) map %s", n, what, gp->currentMapName);
    }
}

/* the host: its coins, star pieces and shines as they now are, to the guests (asked by sCountsAbs) */
static void sendCountsAbs(void) {
    int16_t c[3];
    uint8_t m[10]; /* (the counts, then their sequence: an older one is never taken after a newer) */
    if (!sCountsAbs || !ssNetIsHost() || !ssNetConnected() || !G.baseline || G.seq != SEQ_GAME || ssBattleBusy() ||
        modeHold()) {
        return;
    }
    sendDiffs(); /* (after this frame's own changes went out as deltas: the guests end where the host is) */
    if (worldHost()) {
        sCountsAbs = 0; /* (playing together the world's deltas carry the counts as they are) */
        return;
    }
    c[0] = pouchGetPtr()->coins;
    c[1] = pouchGetPtr()->starPieceCount;
    c[2] = pouchGetPtr()->shineSpriteCount;
    sAbsOut++;
    memcpy(m, c, sizeof(c));
    memcpy(m + 6, &sAbsOut, 4);
    progressOut(SS_ALL, SS_R_COUNTS_ABS, m, sizeof(m));
    sCountsAbs = 0;
}

/* the frames after a Leave in which this game's screen is said whenever it changes (a guest left from the settings
   page saw its world go black behind it, r26/r32 online_leave_settings: what covered it) */
static int sLeaveScreenFrames;

static void leaveScreenFrame(void) {
    static int sLive = -2;
    static char sWhat[96];
    char what[96];
    int live;
    if (sLeaveScreenFrames <= 0 || gp == NULL) {
        sLive = -2;
        return;
    }
    sLeaveScreenFrames--;
    live = portScreenLive(what, sizeof(what));
    if (live != sLive || strcmp(what, sWhat) != 0) {
        sLive = live;
        snprintf(sWhat, sizeof(sWhat), "%s", what);
        printf("[sync] after the leave: this game's screen in %s: %s (seq %d%s)\n", gp->currentMapName, what,
               seqGetSeq(), gp->inBattle ? ", a battle" : "");
        fflush(stdout);
    }
    if (sLeaveScreenFrames % 60 == 0) {
        /* (and once a second: Mario's place, whether he's drawn, his keys: "no Mario in view" after a Leave) */
        MarioWork* m = marioGetPtr();
        if (m != NULL) {
            printf("[sync] after the leave: Mario at (%.0f, %.0f, %.0f), %s, keys %s\n", m->position.x,
                   m->position.y, m->position.z, (m->dispFlags & MARIO_DISP_FLAG_HIDDEN) ? "hidden" : "drawn",
                   marioChkKey() ? "on" : "off");
            fflush(stdout);
        }
    }
}

void ssRoomDeferredThaw(void);

static void deferredRestoreFrame(void) {
    if (gp == NULL || seqGetSeq() != SEQ_GAME || gp->inBattle) {
        return;
    }
    if (sRestoreWatchShow) {
        sRestoreWatchShow = 0;
        watchShow(0);
    }
    if (sRestoreCoopHide) {
        sRestoreCoopHide = 0;
        coopHideOwn(0);
    }
    if (sRestoreKeys) {
        sRestoreKeys = 0;
        ssKeysGive();
    }
}

void portStateSyncGameFrame(void) {
    int p;
    marioDrawnEnd(); /* (Mario back from where he was drawn) */

    /* (portStallStage: a stall's report names the online step the main thread was last in, crash_pc.c; online_story
       69f's guest hung 60 s, of1, its stack unreadable) */
    portStallStage("online: the frame's start (menus, the room's end, the hand-off)");
    {
        /* (a frame that stood: which of the last frame's steps it was. A room's load is one too) */
        const char* what;
        const unsigned ms = portStallLongest(&what);
        unsigned own;
        int busy;
        portStallWork(&own, &busy);
        if (G.on && ms >= STOOD_SAY_MS) {
            /* (three games on one computer once stood 9 to 14 s in their own frames and went on at the same moment:
               its cause, the graphics, a disk, the computer's other work, was in no line) */
            char all[48] = "";
            if (busy >= 0) {
                snprintf(all, sizeof(all), ", the computer %d%% busy", busy);
            }
            ssLog("frame: this game stood %u ms in: %s (%u ms of its own work in that frame%s)", ms, what, own, all);
        }
    }
    leaveScreenFrame();
    menuTests();
    launchFrame();
    portOnlineEndFrame(); /* (the host gone, removed, left, the service unreachable: where now; online_end_pc.c) */
    portOnlineStatusFrame(); /* (the join's steps, the connection's quality: online_status_pc.c) */
    portLanFindFrame(); /* (0.6.0: a shown room said on the local network, the join page's listener: lan_find_pc.c) */
    ssBattleFieldFrame(); /* (on or off line: a battle taken from another game ends in the field all the same) */
    handoffFrame();       /* (the host hand-off's next step: on or off line, a switch leaves and comes back) */
    ssRoomDeferredThaw();
    ssKeysFrame();
    deferredRestoreFrame();
    if (!portStateSyncOn()) {
        sFileRefuseFrom = 0;
        sFileRemoveWho = 0;
        return;
    }
    ownRefusalFrame();
    fileRefusalFrame(); /* (a file of another kind refused: that player turned away, or this guest leaves) */
    if (!portStateSyncOn()) {
        return;
    }
    if (!G.frameEnded && G.frame > 0) {
        portStateSyncFrameEnd(); /* (the last frame's end never came: a loop of its own, a hook in its place) */
    }
    G.frame++;
    G.seq = seqGetSeq();
    G.frameEnded = 0;
    if (gp == NULL) {
        return;
    }
    screenFrame();
    /* the progress's copy: taken when a file's game starts (new, loaded, or a test's warp) */
    if (G.seq != G.lastSeq) {
        if (G.seq == SEQ_TITLE || G.seq == SEQ_LOAD || G.seq == SEQ_LOGO) {
            G.baseline = 0;
        }
        G.lastSeq = G.seq;
    }
    /* the Pit's floor this room is (taken as it's entered: a floor gone down by another player
       changes the shared word before this player follows) */
    if (G.seq == SEQ_GAME && G.pitSeq != SEQ_GAME && G.pitSeq != SEQ_BATTLE) {
        G.pitFloor = swByteGet(GSW_JON_FLOOR);
    }
    G.pitSeq = G.seq;
    if (!G.baseline && G.seq == SEQ_GAME && !portGameOpening() && /* (nobody's progress: port/file_in_play.h) */
        (getenv("TTYD_SYNC_FILE_AT") == NULL || G.frame >= (unsigned)atoi(getenv("TTYD_SYNC_FILE_AT")))) {
        /* (tests: $TTYD_SYNC_FILE_AT=<frame>: this game's file counts as begun for the sync only from that frame, as a
           game whose load is slow: the other's whole progress comes before it) */
        if (!worldCarriedBegin()) {
            readProgress(&G.shadow); /* (a carried world's shadow kept: its differences are the next revision) */
            worldHoldsClear(SS_ALL); /* (another file: nobody holds its world yet) */
        }
        G.baseline = 1;
        ssLog("a file's game began on %s, story %d: its progress is the shadow's", gp->currentMapName, gp->gsw0);
        if (ssNetConnected() && !G.watch && !ssNetIsHost() && !coopPickHeard()) {
            sJoinProgress = G.frame + JOIN_PICK_FRAMES; /* (joinProgressFrame) */
        } else if (ssNetConnected() && !G.watch) {
            sendSnapshot(SS_ALL); /* (another file here: merged again) */
        } else if (ssNetConnected() && coopTogether()) {
            /* (a watcher: no progress of its own to give, but the host's whole world to ask for, as a co-op
               guest's hello does. The host answers what its mirror holds, SS_R_WHAVE, and never sends it
               unasked: without this a watcher kept its own file's world, keys 0 to the host's 1, every digest
               "story differs", grad_spectate_play) */
            worldHello();
        }
    }
    {
        static int sRaidHeld;
        const int held = raidHold();
        if (sRaidHeld && !held) {
            ssProgressRebase(); /* (the raid's over, the game's own loadout back: not a change) */
            ssLog("raid: over: the progress is shared again");
        } else if (!sRaidHeld && held) {
            G.pieceWeek = G.pieceOwed = 0; /* (another raid: whoever is given the week's by it, it's another piece) */
            ssLog("raid: under way: the progress isn't shared until it's over");
        }
        sRaidHeld = held;
    }
    {
        static int sVersusHeld;
        const int held = versusHold();
        if (sVersusHeld && !held) {
            ssProgressRebase(); /* (the fight's over, the file's own loadout and words back: not a change) */
            ssLog("versus: over: the progress is shared again");
        } else if (!sVersusHeld && held) {
            ssLog("versus: under way: the progress isn't shared until it's over");
        }
        sVersusHeld = held;
    }
    {
        static int sLentHeld;
        const int held = lentHold();
        if (sLentHeld && !held) {
            ssProgressRebase(); /* (the run's over, the file's own pouch back: not a change) */
            ssLog("modes: lent loadout back: the progress is shared again");
        } else if (!sLentHeld && held) {
            ssLog("modes: a lent loadout: the progress isn't shared until it's given back");
        }
        sLentHeld = held;
    }
    {
        static int sLuaHeld;
        const int held = luaHold();
        if (sLuaHeld && !held) {
            ssProgressRebase(); /* (the Lua party mode's over: what each game got in it stays its own, not a change) */
            for (p = 1; p <= SS_PLAYERS && sharePlay() == PORT_SHARE_OWN; p++) {
                sResumeMerge |= 1u << p; /* (each played on in the field meanwhile: the two files made one, as after a party
                                            game. The host's counts alone took a guest's Star Pieces, their places empty) */
            }
            ssLog("luaparty: over: the progress is shared again");
        } else if (!sLuaHeld && held) {
            ssLog("luaparty: under way, each player apart: the progress isn't shared until it's over");
        }
        sLuaHeld = held;
    }
    if ((G.paidPieces != 0 || G.paidCoins != 0) && ownDiffsOk() && ssNetConnected() && !G.watch) {
        /* (what a mode paid goes before a whole progress that has it: that one taken first, and the piece added to it
           after, the others had one too many) */
        ownDiffsArea();
        sendDiffs();
    }
    if (G.snapOwed != 0 && !modeHold() && ((G.paidPieces == 0 && G.paidCoins == 0) || ownDiffsOk())) {
        /* (the whole progresses asked for while a mode held it: the file's own now) */
        const unsigned owed = G.snapOwed;
        int p;
        G.snapOwed = 0;
        if (G.baseline && ssNetConnected() && !G.watch) {
            if (owed & 1u) {
                sendSnapshot(SS_ALL);
            } else {
                for (p = 1; p <= SS_PLAYERS; p++) {
                    if (owed & (1u << p)) {
                        sendSnapshot(p);
                    }
                }
            }
        }
    }
    worldHoldsFrame();
    joinProgressFrame();
    resumeMergeFrame(); /* (a resumed session's merge both ways, its own changes out first) */
    if (ownDiffsOk()) {
        ownDiffsArea();
        if (ssNetConnected() && !G.watch) {
            ownTwiceFrame();
            sendDiffs(); /* (a co-op guest's too: an item it uses from its own menu is the shared pouch's) */
            corruptProgress(); /* (tests: this game's progress put wrong on purpose, unsaid: $TTYD_SYNC_CORRUPT) */
        } else {
            /* not connected: the changes wait in the shadow's difference until the session
               (the new session's merge carries them) */
        }
    }
    portStallStage("online: the merge, the pace, the pump (statesync_pc.c)");
    lifecycleTest(); /* (tests: $TTYD_SYNC_BACKGROUND_AT, a phone's app to the background and back) */
    roomPace(); /* (a room's: each link's pace from where everyone is, before this frame's places go) */
    if (!ssBattleBusy() && !gp->inBattle && G.baseline && !modeHold()) {
        flushDeferred(); /* (before this frame's pump: what waited is taken before anything newer comes) */
    }
    ssNetPump(G.frame);
    passFrame(); /* (the host: the guests' last places to everyone) */
    rosterFrame(); /* (the host: who's in the room, their names, to everyone on a change) */
    if (sCountsAbs) {
        sendCountsAbs();
    }
    if (G.frame % SEND_EVERY == 0 && ssNetConnected() && !coopSendsEveryFrame()) {
        sendPlayer(); /* (a co-op host's: every frame, at the frame's end, portStateSyncFrameEnd) */
    }
    if (G.frame % 300 == 0 && ssNetConnected() && G.baseline && !modeHold()) {
        /* (none while a mode holds the progress: a co-op guest took the host's lent versus loadout as the
           host's progress when the digests differed, and kept it after: pm64x_online_versus) */
        DigestMsg d;
        if (ssNetIsHost()) {
            /* the host's counts just before its digest, never just after: a guest compares the digest as it
               comes, and with the counts a frame behind it, a guest back from away (its coins merged into the
               host's, the host's older counts taken meanwhile) differed at two digests running: "DRIFT
               progress: pouch differs" (the online soak's seed 101) */
            sCountsAbs = 1;
            sendCountsAbs();
        }
        readProgress(&G.scratch);
        for (int p = 1; p <= SS_PLAYERS; p++) {
            if (p != ssNetMe() && ssNetLinked(p) && progressCrosses(p)) {
                digestAll(&G.scratch, &d, p);
                d.flags = progressSettled() && !ownOldDiffers(p) ? DIGEST_SETTLED : 0;
                progressOut(p, SS_R_DIGEST, &d, sizeof(d));
            }
        }
    }
    portStallStage("online: rooms, co-op seats, the follow, own characters, acts (statesync_coop_pc.inc)");
    pickBattlePeer();
    roomFrame();
    watchFrame();
    joinMenuFrame(); /* (a Start menu up at the join: closed for the player) */
    coopSeatsFrame();
    coopMarioMenuFrame();
    coopFollowFrame();
    coopOwnFrame(); /* (each guest's own character: the host's hold, the guest's own walk) */
    coopActFrame(); /* (the guests' field actions: answers waited for, the host's watched ones) */
    wireFrame();    /* (0.7.1's parts: a leading Mario, a guest apart, calls, friends) */
    resyncFrame();  /* (a guest's auto resync: the host's whole state again when the small heals didn't do) */
    followFrame();  /* (tests: where this game is, each time it changes: statesync_follow_pc.inc) */
    portStallStage("online: the co-op save copy, the players (coop_save_pc.c, statesync_coop_pc.inc)");
    coopSaveFrame();
    if (coopPeopleFrame()) {
        return; /* (this game left: the room is over, online_end_pc.c asks where to go) */
    }
    if (G.frame % 60 == 30) {
        resumeWrite(0); /* (the session's file, for coming back after a crash: when it changed) */
    }
    /* (coopPeopleFrame above: the players list, the host gone, removals, welcome back: statesync_coop_pc.inc) */
    coopHostLog();
    if (portStateSyncSoloOnly() != NULL && ssNetConnected()) {
        ssLog("solo: %s: off line", portStateSyncSoloOnly());
        ssNetGuestLeftNote("solo_only");
        portStateSyncLeave();
        portCoopNotice(portStateSyncSoloOnly()); /* (after the leave, or it's dropped with the room's) */
        return;
    }
    if (sLabLeave && ssNetConnected()) {
        sLabLeave = 0;
        ssLog("labs: the host plays a mode that is a Lab here (off): off line");
        ssNetGuestLeftNote("lab_off");
        portStateSyncLeave();
        portCoopNotice("The host is playing an experimental mode. Turn it on in Settings to join."); /* (as above) */
        return;
    }
    portStallStage("online: modes, battles and scenes (statesync_modes_pc.inc, statesync_battle_pc.c)");
    modesFrame();
    ssBattleFrame(G.frame, ssSameRoom());
    portStallStage("online: the other players' ghosts and the frame's log");
    interpStep();
    /* the ghosts: every other player in this room, with their partner */
    for (p = 1; p <= SS_PLAYERS; p++) {
        Other* o = &G.pl[p];
        const int slot = otherIndex(p);
        SsGhostPose me, partner, luigi;
        int hasPartner = 0, hasLuigi = 0;
        if (p == ssNetMe() || slot < 0) {
            continue;
        }
        /* (a co-op guest has no character of its own here: the host's game draws the one it plays) */
        if (hereDrawn(p) && !G.pl[p].info.watch && !G.pl[p].info.coop && !gp->inBattle &&
            interpolate(p, &me, &partner, &hasPartner, &luigi, &hasLuigi)) {
            holdQuietPose(p, &me);
            if (p == 1) {
                holdFold(0, &me);
                holdFold(1, &partner);
                holdFold(2, &luigi);
            }
            if (p == 1) {
                coopOwnNewest(&partner, &hasPartner, &luigi, &hasLuigi); /* (a co-op guest's own character) */
            }
            coopHelperGhosts(p, slot, (portStateSyncCoopGuest() || (G.watch && coopTogether())) && p == 1);
            if (p == 1) {
                marioOwnLook(&me);
            }
            if (p == 1 && marioDrawnHere()) {
                ssGhostHide(slot, 0); /* (this game's own Mario is drawn) */
            } else {
                ssGhostDraw(slot, 0, &me);
            }
            if (me.costume > 0) {
                portCostumeWantOther(me.costume); /* (its pose loaded here too: else it's never drawn) */
            }
            if (hasPartner) {
                ssGhostDraw(slot, 1, &partner);
            } else {
                ssGhostHide(slot, 1);
            }
            if (hasLuigi) {
                ssGhostDraw(slot, 2, &luigi);
            } else {
                ssGhostHide(slot, 2);
            }
            if (!o->ghostShown) {
                ssLog("ghost: player %d is here in %s", p, gp->currentMapName);
            }
            o->ghostShown = 1;
            if (G.frame % G.logEvery == 0) {
                MarioWork* mario = marioGetPtr();
                ssLog("ghost: player %d at (%.1f, %.1f, %.1f) dir %.0f %s/%s partner %s/%s at (%.1f, %.1f, %.1f); me at "
                      "(%.1f, %.1f, %.1f)",
                      p, me.x, me.y, me.z, me.dir, me.model, me.anim, hasPartner ? partner.model : "-",
                      hasPartner ? partner.anim : "-", hasPartner ? partner.x : 0.0f, hasPartner ? partner.y : 0.0f,
                      hasPartner ? partner.z : 0.0f, mario->position.x, mario->position.y, mario->position.z);
            }
        } else if (o->ghostShown) {
            o->ghostShown = 0;
            ssGhostHide(slot, -1);
            ssLog("ghost: player %d gone (%s)", p, present(p) ? o->info.map : "not here");
        }
    }
    if (portStateSyncCoopGuest()) {
        ndGuestFrame(1); /* (the delay log: this guest's own character as drawn now) */
    }
    ndLateFrame();
    feelFrame();
    if (G.frame % G.logEvery == 0) {
        unsigned long long d[2] = {0, 0};
        const SsPeer* bp = ssPeer();
        char progress[40];
        if (G.baseline) {
            readProgress(&G.scratch);
            digest(&G.scratch, &d[0], &d[1], 0);
        }
        /* (a party game's or a battle's isn't the shared progress: held, so a log's last progress line is
           the field's, as portStateSyncExitDrain's; a test that ends with a game still in the versus ring or
           a battle compares what was shared before it) */
        if (G.baseline && (modeHold() || ssBattleBusy() || gp->inBattle)) {
            snprintf(progress, sizeof(progress), "held (%s)", gp->inBattle || ssBattleBusy() ? "a battle" : "a party game");
        } else {
            snprintf(progress, sizeof(progress), "%016llx/%016llx", d[0], d[1]);
        }
        ssLog("status: %s seq %d map %s story %d coins %d keys %d | peer %s %s | owns %d | progress %s | "
              "merges %u applied %u sent %u | %s",
              ssNetIsHost() ? "host" : "guest", G.seq, gp->currentMapName, gp->gsw0, pouchGetPtr()->coins,
              G.seq == SEQ_GAME ? (int)marioChkKey() : -1, ssNetConnected() ? "linked" : "not linked",
              bp->valid ? bp->map : "-", G.owns, progress, G.merges, G.applied, G.sentOps, ssNetSummary());
        {
            const PouchData* pd = pouchGetPtr(); /* (what the HUD and the menus show here: the same on every screen) */
            ssLog("status: party HP %d/%d FP %d/%d star power %d, %d badges worn, BP left %d, %d items, coins %d",
                  pd->currentHP, pd->maximumHP, pd->currentFP, pd->maximumFP, pd->currentSP, pouchGetEquipBadgeCnt(),
                  pd->availableBP, pouchGetHaveItemCnt(), pd->coins);
            if (portBrothersOn()) {
                int hp = 0, fp = 0;
                portBrothersGetStats(&hp, &fp);
                ssLog("status: Luigi HP %d FP %d", hp, fp);
            }
        }
        if (G.baseline && (worldHost() || worldMirrorHeld())) {
            char world[256];
            worldStatus(world, sizeof(world));
            ssLog("status: %s", world);
        }
    }
    portStallStage("the game's update after the online steps (map, scripts, characters, sound)");
}

/* a test game's last frame (fingerprint_pc.c portTestExit): its reliable messages delivered, and its
   progress as it ends, after what came meanwhile (the logs' last progress line) */
void portStateSyncExitDrain(void) {
    unsigned long long d[2] = {0, 0};
    if (!G.on || gp == NULL) {
        return;
    }
    ssNetDrain(4000);
    if (sCoveredSince != 0) {
        ssLog("screen: at the end, covered %u frames (%s) map %s", G.frame - sCoveredSince, sCoveredWhat,
              gp->currentMapName);
    } else {
        ssLog("screen: at the end, shown (seq %d map %s battle %d)", G.seq, gp->currentMapName, (int)gp->inBattle);
    }
    if (G.baseline && !modeHold() && !ssBattleBusy() && !gp->inBattle) { /* (a party game's or a battle's isn't progress) */
        readProgress(&G.scratch);
        digest(&G.scratch, &d[0], &d[1], 0);
        ssLog("status: at the end, map %s story %d coins %d | progress %016llx/%016llx", gp->currentMapName, gp->gsw0,
              pouchGetPtr()->coins, d[0], d[1]);
    }
    {
        /* (the desyncs this session found and healed: the tests count them) */
        unsigned found, healed, unhealed;
        ssRoomDesyncCounts(&found, &healed, &unhealed);
        ssLog("desync: rooms %u found, %u healed, %u can't be | progress %u healed | battle stages %u healed", found,
              healed, unhealed, G.progressDrifts, ssBattleStageDrifts());
    }
    portNetFeelEnd();
    /* (the connections closed now: the others see this game go at once, never a connection left open and
       silent while the program winds down, dropped as "quiet" seconds later) */
    ssNetStop();
}

/* the frame's end (marioStMain, after every system's update): the host's word to its co-op guests every frame,
   as the frame left it (its guests' characters moved by the controllers it just played); a room's batch; the
   tests' pace (where a real game waits for the screen) */
void portStateSyncFrameEnd(void) {
    if (!portStateSyncOn() || G.frameEnded) {
        return;
    }
    G.frameEnded = 1;
    portStallStage("online: the frame's end (the world pin, the sends, the pace)");
    worldPinFrame(); /* (a guest playing together: its game's world the host's again, before the draw) */
    if (gp != NULL && ssNetConnected() && coopSendsEveryFrame()) {
        sendPlayer();
    }
    if (gp != NULL) {
        holdStand(); /* (a guest's own character just taken: still where it was, whatever its update did) */
    }
    if (gp != NULL && ssNetConnected()) {
        coopOwnSend(); /* (a co-op guest: its own character as this frame left it) */
        coopMarioSend();
        seenOut();
        if (portStateSyncCoopGuest() && portStateSyncCoopLocalSeat() != 0) {
            ndGuestFrame(1); /* (the delay log: walked here, it's drawn as this frame's update left it) */
        }
    }
    if (gp != NULL) {
        marioDrawnBegin(); /* (after every word of his place went) */
    }
    if (gp != NULL) {
        feelFrameEnd();
    }
    ssNetFrameEnd();
    {
        /* $TTYD_SYNC_PACE=<fps> (tests): two unpaced test games ($TTYD_FAST) kept to one rate, so
           their frames line up roughly in time as two players' would */
        static double sNext;
        static int sPace = -1;
        if (sPace < 0) {
            const char* v = getenv("TTYD_SYNC_PACE");
            sPace = v != NULL ? (int)strtol(v, NULL, 10) : 0;
        }
        const int speed = portStateSyncCatchUp();
        if (sPace > 0 && speed <= 2) { /* (catching up a shared battle: as fast as it can) */
            const double now = (double)ssNetMs();
            if (sNext == 0.0 || now - sNext > 500.0) {
                sNext = now;
            }
            sNext += 1000.0 / (sPace * speed);
            if (now < sNext - 1.0) {
                ssNetSleep((int)(sNext - now)); /* (a sleep: a wait would end at once on what came meanwhile) */
            }
        }
    }
    portStallStage("online: the frame's end done (the game's own update and the draw next)");
}

void portStateSyncApplyPad(PADStatus* pads) {
    marioDrawnEnd();
    if (!G.on) {
        return;
    }
    if (portStateSyncCoopHost() && gp != NULL && !gp->inBattle) {
        ssNetPoll(); /* (the guests' controller frames come since the frame's pump: played now, not next frame) */
    }
    idlePad(&pads[0]);
    coopApplyPad(pads);
    ssBattleApplyPad(pads);
}

/* ---- the Start menu's (pause_online_aurora.c; port/include/port/statesync.h) ---- */

int ssNetFailed(void); /* statesync_net_pc.c */

/* on from the menu: this game's progress is the shadow's at its next field frame, merged with the
   other's once they're there */
static void menuStarted(void) {
    portOnlineEndStale(); /* (the last room's leave window: over, this is a new session) */
    G.on = 1;
    G.lastSeq = -1;
    G.baseline = 0;
    memset(G.pl, 0, sizeof(G.pl));
    memset(G.sessEpoch, 0, sizeof(G.sessEpoch));
    lookForgetAll();
    ssModesReset();
    G.rosterHash = 0;
    G.battlePeer = 0;
    G.map[0] = '\0';
    G.owns = 0;
    watchSet();
}

static const char* sSoloNote;

/* the last Host or Join as asked (Try again: portStateSyncRetry) */
static struct {
    int kind; /* 0 none, 1 host, 2 join */
    int byAddress, port, watch;
    char text[128];
} sLastAsk;

static char sHostCode[16]; /* the next Host's room code (a resumed room's), "" a new one */
static void resumeForget(void);

int portStateSyncRetry(void) {
    const int kind = sLastAsk.kind;
    char text[sizeof(sLastAsk.text)];
    snprintf(text, sizeof(text), "%s", sLastAsk.text);
    if (G.on && ssNetRetry()) {
        return 1; /* (a room's host: the same room, not a new one; also one that joined it and hosts it on now) */
    }
    portStateSyncLeave(); /* (the failed one off first) */
    if (kind == 1) {
        return portStateSyncHost(sLastAsk.byAddress, sLastAsk.port);
    }
    if (kind == 2) {
        portStateSyncWatchNext(sLastAsk.watch);
        return portStateSyncJoin(text);
    }
    return 0;
}

int portStateSyncHost(int byAddress, int port) {
    if (portStateSyncOn()) {
        return 1;
    }
    sLastAsk.kind = 1;
    sLastAsk.byAddress = byAddress;
    sLastAsk.port = port;
    if ((sSoloNote = portStateSyncSoloOnly()) != NULL) {
        return 0; /* (portStateSyncNote says why) */
    }
    /* (a room resumed after this game closed: the same code, so its players, waiting for it, find it again) */
    if (!ssNetBegin(1, !byAddress, !byAddress && sHostCode[0] != '\0' ? sHostCode : NULL, port)) {
        return 0;
    }
    menuStarted();
    return 1;
}

/* 0.6.0 (friends by code, port/include/port/online_social.h): a room hosted again under a code this game
   hosted before, so the friends who keep it find it. Never in the room list: a listing asked for an earlier room
   stayed set, and this one's whole code went into the public list with it (the hand-off lists its own by itself) */
int portStateSyncHostCode(const char* code) {
    SsResumeFile r;
    int ok;
    portStateSyncListAs(NULL);
    if (ssResumeRead(&r) && r.net.host && r.net.room && strcmp(r.net.where, code) == 0) {
        ssNetHostedSet(r.net.where, r.net.ticket, r.net.hostN); /* (hosted as the game closed: still its room) */
    }
    snprintf(sHostCode, sizeof(sHostCode), "%s", code);
    ok = portStateSyncHost(0, 0);
    sHostCode[0] = '\0';
    return ok;
}

int portStateSyncJoin(const char* text) {
    char code[16];
    int n = 0;
    const char* c;
    if (strcmp(text, "new") == 0 && getenv("TTYD_SYNC_TEST_AGAIN") != NULL) {
        /* tests ("online join new"): the page's Start a new room, while the old code is refused
           (the refused room is still on: before the check below) */
        const int ok = (ssNetRoomBack() || portOnlineRoomGone()) && portOnlineNewRoom();
        ssLog("test: Start a new room: %s", ok ? "on" : "not offered");
        return ok;
    }
    if (portStateSyncOn()) {
        return 1;
    }
    if (strcmp(text, "again") == 0 && (c = getenv("TTYD_SYNC_TEST_AGAIN")) != NULL) {
        /* tests ("online join again"): Play again on the first friend, as the Multiplayer page's button.
           $TTYD_SYNC_TEST_AGAIN=1; fresh: as a game started anew, its last room's ticket not known any more */
        const char* why = "";
        int ok;
        if (strcmp(c, "fresh") == 0) {
            ssNetHostedSet("", "", 0);
        }
        ok = portFriendsPlayAgain(0, &why);
        ssLog("test: Play again: %s", ok ? "on" : why);
        return ok;
    }
    sLastAsk.kind = 2;
    sLastAsk.watch = sWatchNext;
    snprintf(sLastAsk.text, sizeof(sLastAsk.text), "%s", text);
    if ((sSoloNote = portStateSyncSoloOnly()) != NULL) {
        return 0;
    }
    /* a code: 8 of the code's characters (a dash and spaces left out); anything else an address */
    for (c = text; *c != '\0' && n < 15; c++) {
        if (*c != '-' && *c != ' ') {
            code[n++] = *c;
        }
    }
    code[n] = '\0';
    if (!ssNetBegin(0, n == 8 && strchr(text, '.') == NULL && strchr(text, ':') == NULL, text, 0)) {
        return 0;
    }
    menuStarted();
    return 1;
}

void portStateSyncAppQuit(void) {
    handoffKeep("the app closes");
    if (!G.on) {
        portBgFlush();
        return;
    }
    ssLog("quit: the app closes on purpose: this game leaves the room first (the others told at once%s)",
          ssNetIsHost() && portStateSyncSuccessionCan(0) ? ", the room passed on" : "");
    portStateSyncLeave();
    portBgFlush(); /* (the copy and the session's file, written before the program ends) */
}

void portStateSyncLeave(void) {
    if (!G.on) {
        return;
    }
    if (!sHoQuiet) {
        handoffKeep("this player leaves");
    }
    ssBattleStop();
    ssRoomStop();
    ssModesReset();
    ssGhostHide(-1, -1);
    wireReset();
    sLeftPassed = 0;
    coopLeave();
    if (!sHoQuiet && !sLeftPassed) {
        ssNetHostOver(); /* (a host's: its code is free again) */
    }
    ssNetStop();
    sLeaveScreenFrames = 600; /* (its screen said for ten seconds: leaveScreenFrame) */
    resumeForget(); /* (a Leave: nothing to come back to) */
    deferClear();
    portLockstepDayOverride = 0; /* (this game's own day again) */
    sAbsAny = 0;
    worldReset();
    G.on = 0;
    G.baseline = 0;
    memset(G.pl, 0, sizeof(G.pl));
    G.battlePeer = 0;
    G.owns = 0;
    if (G.watch && gp != NULL) {
        if (seqGetSeq() == SEQ_GAME && !gp->inBattle) {
            watchShow(0);
            ssKeysGive();
        } else if (gp->inBattle || seqGetSeq() == SEQ_BATTLE || seqGetSeq() == SEQ_MAP_CHANGE) {
            sRestoreWatchShow = 1;
            sRestoreKeys = 1;
        } else {
            watchShow(0);
        }
    }
    if (gp != NULL) {
        watchHudPin(0);
    }
    G.watch = 0;
}

int portStateSyncPhase(void) {
    if (!portStateSyncOn()) {
        return ssNetNote()[0] != '\0' ? PORT_SYNC_FAILED : PORT_SYNC_OFF;
    }
    if (ssNetConnected()) {
        return PORT_SYNC_LINKED;
    }
    return ssNetFailed() ? PORT_SYNC_FAILED : PORT_SYNC_WAITING;
}

const char* portStateSyncCode(void) {
    return ssNetCode();
}

int portStateSyncPort(void) {
    return ssNetPort();
}

const char* portStateSyncNote(void) {
    if (sSoloNote != NULL && !G.on) {
        return sSoloNote;
    }
    return ssNetNote();
}

/* ---- a phone's app in the background, and a session resumed after the game closed ----
 * (docs/STATE_SYNC.md "Leaving and coming back"; port/include/port/statesync.h) */

static struct {
    int linked;                /* this session has been linked (worth coming back to) */
    unsigned long long writtenAt;
    SsResumeFile last;         /* as last written (its "at" left out of the comparison) */
    int offer;                 /* 0 not looked yet, 1 there, 2 none */
    SsResumeFile offered;
} sRes;

/* the session as it stands, to <user>/online_resume.txt when it changed (or a minute went by, or now) */
static void resumeWrite(int now) {
    SsResumeFile r;
    int p;
    memset(&r, 0, sizeof(r));
    if (!G.on || !ssNetResumeInfo(&r.net)) {
        return;
    }
    sRes.linked |= ssNetConnected();
    if (!sRes.linked) {
        return; /* (never in the room yet: a Join again is the same) */
    }
    r.watch = G.watch;
    r.player = ssNetMe();
    r.seat = r.player >= 1 ? seatOf(r.player) : 0;
    snprintf(r.hostName, sizeof(r.hostName), "%s", portStateSyncPlayerName(1));
    if (ssNetIsHost()) {
        for (p = 2; p <= SS_PLAYERS; p++) {
            r.lastSeat[p] = seatOf(p) != 0 ? seatOf(p) : K.lastSeat[p];
        }
        r.hostSeat = K.hostSeat;
        if (r.net.room && ssNetSelfDown() && sRes.writtenAt != 0) {
            return; /* (out of its room: the file stays as of its last moment in it. Written on, a game that ended
                       later still looked just gone, and took the room back from the guest hosting it on) */
        }
        r.succ = successionNamed(); /* (then every 2 s: its "at" says when this game went) */
    }
    if (!now && !memcmp(&r, &sRes.last, sizeof(r)) && ssNetMs() - sRes.writtenAt < (r.succ ? 2000 : 60000)) {
        return;
    }
    sRes.last = r;
    sRes.writtenAt = ssNetMs();
    ssResumeWrite(&r);
}

static void resumeForget(void) {
    if (sRes.linked || sRes.writtenAt != 0) {
        ssLog("resume: the session's file let go (a Leave)");
    }
    ssResumeDelete();
    memset(&sRes, 0, sizeof(sRes));
    sRes.offer = 2; /* (this run's own session is over: nothing to offer) */
}

/* the window's loop runs and no game frame does (port/statesync.h). It said nothing and answered nothing: the others
   dropped this player after 8 s, and a room could go to a guest while its host looked at Control Centre */
#define HELD_SAY_MS 5000
static struct {
    unsigned long long at; /* held since, 0 not */
    int said;              /* away said for it */
} sHeld;

int portStateSyncHeld(int held) {
    if (!G.on || !held) {
        if (G.on && sHeld.said) {
            coopAwaySend(0);
        }
        memset(&sHeld, 0, sizeof(sHeld));
        return G.on;
    }
    if (sHeld.at == 0) {
        sHeld.at = ssNetMs() | 1;
    }
    if (!sHeld.said && !K.awaySelf && msSince(sHeld.at, ssNetMs()) > HELD_SAY_MS) {
        coopAwaySend(1);
        sHeld.said = K.awaySelf;
    }
    ssNetPump(0xFFFFFFFFu); /* (what came, the answers, and what is due; nothing while the app's connections are closed) */
    return 1;
}

void portStateSyncBackground(int state) {
    if (state == PORT_SYNC_APP_AWAY || state == PORT_SYNC_APP_SUSPEND) {
        if (handoffKeep("the app goes to the background") && !G.on) {
            portBgFlush(); /* (the system may end it there without a word) */
        }
    }
    if (!G.on) {
        return;
    }
    if (state == PORT_SYNC_APP_AWAY || state == PORT_SYNC_APP_SUSPEND) {
        /* the others told first (the message out before the app is held), the file as it is now (the
           system may end an app in the background without a word) */
        handoffAway(); /* (a phone's room, hosted here: to the guest with the best link, its go with it) */
        coopAwaySend(1);
        resumeWrite(1);
        ssNetBackground(1, state == PORT_SYNC_APP_SUSPEND);
        portBgFlush();
        return;
    }
    sHeld.at = 0;  /* (its picture not back yet: counted from now) */
    handoffBack(); /* (a hand-off begun as it went: its wait for the new host counts from now) */
    if (K.awaySelf) {
        ssNetBackground(0, 0); /* (connected again first: the word that it's back goes with the resume) */
        coopAwaySend(0);
    }
}

/* tests: $TTYD_SYNC_BACKGROUND_AT=<frame>:<ms>[:close|:kill|:crash|:quit] the app to the background at that frame
   (b<step>: at a shared battle's step; h: a guest's, as its host goes) for ms, as a phone's: the others told, then the game held that long
   (Android's: its connections kept); close (iOS's): its connections closed too, then held; kill: the system
   ends it there (no Leave: its session's file stays); gone: closed as close, then ended ms on (never back);
   crash: it ends at once, without even the word */
static struct {
    int read, at, step, ms, stepHit, hostGone;
    char mode[8];
} sLife = {0, -1, -1};

static void lifecycleGo(int ms, const char* mode);

void ssLifecycleBattleStep(unsigned step) {
    if (sLife.step >= 0 && (int)step >= sLife.step) {
        sLife.step = -1;
        sLife.stepHit = 1; /* (at the next frame's start: never in the middle of the battle's own step) */
    }
}

static void lifecycleTest(void) {
    if (!sLife.read) {
        const char* v = getenv("TTYD_SYNC_BACKGROUND_AT");
        const char* c = v != NULL ? strchr(v, ':') : NULL;
        sLife.read = 1;
        if (c != NULL) {
            const char* m = strchr(c + 1, ':');
            if (v[0] == 'h') {
                sLife.hostGone = 1; /* (h:<ms>:...: once the host it played with is out of reach) */
            } else if (v[0] == 'b') {
                sLife.step = (int)strtol(v + 1, NULL, 10);
            } else {
                sLife.at = (int)strtol(v, NULL, 10);
            }
            sLife.ms = (int)strtol(c + 1, NULL, 10);
            snprintf(sLife.mode, sizeof(sLife.mode), "%s", m != NULL ? m + 1 : "");
        }
    }
    if (sLife.hostGone && !ssNetIsHost()) {
        sLife.hostGone = ssNetLinked(1) ? 2 : sLife.hostGone;
        if (sLife.hostGone == 2 && !ssNetLinked(1)) {
            sLife.hostGone = 0;
            sLife.stepHit = 1;
        }
    }
    if (!sLife.stepHit && (sLife.at < 0 || G.frame != (unsigned)sLife.at)) {
        return;
    }
    sLife.at = -1;
    sLife.stepHit = 0;
    lifecycleGo(sLife.ms, sLife.mode);
}

static void lifecycleGo(int ms, const char* mode) {
    ssLog("test: the app to the background at frame %u for %d ms%s%s", G.frame, ms, mode[0] ? ", " : "", mode);
    if (!strcmp(mode, "quit")) {
        ssLog("test: the app quits on purpose (the window closed)");
        portStateSyncAppQuit(); /* (as vi_aurora.c's AURORA_EXIT) */
        fflush(stdout);
#ifdef TTYD_BACKEND_AURORA
        portMemGuardQuit(); /* (the memory guard's record and the run's peak: a clean end) */
#endif
        _Exit(0);
    }
    if (!strcmp(mode, "crash")) {
        ssLog("test: the game ends at once (a crash: no word, no Leave)");
        fflush(stdout);
        _Exit(0);
    }
    portStateSyncBackground(!strcmp(mode, "close") || !strcmp(mode, "gone") ? PORT_SYNC_APP_SUSPEND
                                                                            : PORT_SYNC_APP_AWAY);
    if (!strcmp(mode, "gone")) {
        /* (iOS's, never back: its connections closed as going away, then the system ends it; the relay's health
           counts that player "away" once its place's wait is over) */
        ssNetSleep(ms > 0 ? ms : 500); /* (the close on its way first) */
        ssLog("test: the system ends the app in the background, its connections closed (no Leave)");
        fflush(stdout);
        _Exit(0);
    }
    if (!strcmp(mode, "kill")) {
        ssLog("test: the system ends the app in the background (no Leave)");
        fflush(stdout);
        _Exit(0);
    }
    ssNetSleep(ms); /* (the game's thread held, as the system holds a phone's app) */
    ssLog("test: the app in front again");
    portStateSyncBackground(PORT_SYNC_APP_BACK);
}

int portStateSyncResumeOffer(char* hostName, size_t cap, int* hosted) {
    if (G.on) {
        return 0;
    }
    if (sRes.offer == 0) {
        sRes.offer = ssResumeRead(&sRes.offered) ? 1 : 2;
        if (sRes.offer == 1) {
            ssLog("resume: this game closed in a room %lld s ago without leaving it: offered (%s)",
                  ssResumeNow() - sRes.offered.at,
                  sRes.offered.net.host ? "its host: the same room again" : "a player: back in their seat");
        }
    }
    if (sRes.offer != 1 || ssResumeNow() - sRes.offered.at > ssResumeMaxS()) {
        return 0;
    }
    if (hostName != NULL && cap > 0) {
        snprintf(hostName, cap, "%s", sRes.offered.hostName);
    }
    if (hosted != NULL) {
        *hosted = sRes.offered.net.host;
    }
    return 1;
}

int portStateSyncResumeRoom(char* out, size_t size) {
    if (!portStateSyncResumeOffer(NULL, 0, NULL) || !sRes.offered.net.room) {
        return 0;
    }
    snprintf(out, size, "%s", sRes.offered.net.where);
    return 1;
}

void portStateSyncResumeForget(void) {
    ssResumeDelete();
    sRes.offer = 2;
}

/* tests: $TTYD_SYNC_TEST_TAKE=old: a modified game that brings its old ticket back, its number one higher */
static int takeTestOld(void) {
    const char* v = getenv("TTYD_SYNC_TEST_TAKE");
    return v != NULL && strcmp(v, "old") == 0;
}

/* a host gone this long (seconds) has its room hosted on by a guest when it had one named (succession: the first
   takes it 15 s after the relay says the host's place is empty; tests: $TTYD_SYNC_SUCCESSION_WAIT=<s>) */
static long long resumeSuccS(void) {
    const char* v = getenv("TTYD_SYNC_SUCCESSION_WAIT");
    return v != NULL && atoi(v) > 0 ? atoi(v) : 10;
}

int portStateSyncResume(void) {
    SsResumeFile r;
    int ok;
    if (G.on || !portStateSyncResumeOffer(NULL, 0, NULL)) {
        return 0;
    }
    r = sRes.offered;
    sRes.offer = 2;
    if (r.net.host && r.net.room && r.succ && r.net.hostN == 0 && !takeTestOld() &&
        ssResumeNow() - r.at >= resumeSuccS()) {
        /* a host gone long enough for its guests' succession (one of them hosts the room on from its own game, with
           this game's session and ticket): back as a player, a new one, never with that ticket (it would take the
           room back from the one hosting it, its world from before it went) */
        ssLog("resume: this game hosted the room and went %lld s ago: a player named to host on after it has the "
              "room by now (succession): joining it as a player",
              ssResumeNow() - r.at);
        ok = resumeAsPlayer(&r); /* (and its host again at once if the relay says no one hosts it) */
        ssLog("resume: back in the room this game hosted, as a player: %s", ok ? "on" : portStateSyncNote());
        if (ok) {
            sRes.linked = 1;
        }
        return ok;
    }
    ssNetResumeSet(r.net.nonce, r.net.ticket, r.net.asPeer, r.net.host ? r.net.peers : NULL);
    if (r.net.host && r.net.hostN != 0) {
        /* (the relay knows whether another game hosts by now: then this one is told, and joins as a player) */
        ssNetResumeHost(r.net.hostN + (takeTestOld() ? 1u : 0u), SS_HOST_OWN);
    }
    if (r.net.host) {
        /* (each player's seat theirs again as they come back: coopSeatsFrame) */
        memcpy(K.lastSeat, r.lastSeat, sizeof(K.lastSeat));
        K.hostSeat = r.hostSeat;
        snprintf(sHostCode, sizeof(sHostCode), "%s", r.net.room ? r.net.where : "");
        ok = portStateSyncHost(!r.net.room, r.net.port);
        sHostCode[0] = '\0';
    } else {
        if (r.net.room && r.seat >= 1) {
            /* ("Welcome back: you're 2P again." when the host gives the seat back) */
            snprintf(K.lastRoom, sizeof(K.lastRoom), "%.4s-%s", r.net.where, r.net.where + 4);
            K.lastMySeat = r.seat;
            K.welcomed = 0;
        }
        portStateSyncWatchNext(r.watch);
        ok = portStateSyncJoin(r.net.where);
    }
    ssLog("resume: %s the room this game was in (player %d, seat %d): %s",
          r.net.host ? "hosting again" : "back in", r.player, r.seat, ok ? "on" : portStateSyncNote());
    if (ok) {
        sRes.linked = 1; /* (it was: its file is kept while it comes back) */
    }
    return ok;
}

/* ---- invite links and the launcher ---- */

static int sameNoCase(const char* a, const char* b, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        const int x = a[i] >= 'a' && a[i] <= 'z' ? a[i] - 32 : a[i];
        const int y = b[i] >= 'a' && b[i] <= 'z' ? b[i] - 32 : b[i];
        if (x != y) {
            return 0;
        }
        if (x == '\0') {
            return 1;
        }
    }
    return 1;
}

/* papercut://join/K7P2-QX9M (any case, the dash or none, anything after a / ? or # left out) */
int portStateSyncInviteCode(const char* url, char* out, size_t size) {
    char code[PORT_ONLINE_CODE_LENGTH + 1];
    size_t n = 0;
    const char* p;
    if (url == NULL || size < sizeof(code) || !sameNoCase(url, "papercut:", 9)) {
        return 0;
    }
    for (p = url + 9; *p == '/'; p++) {
    }
    if (!sameNoCase(p, "join/", 5)) {
        return 0;
    }
    for (p += 5; *p != '\0' && *p != '/' && *p != '?' && *p != '#'; p++) {
        const char c = *p >= 'a' && *p <= 'z' ? (char)(*p - 32) : *p;
        if (c == '-') {
            continue;
        }
        if (strchr(PORT_ONLINE_CODE_CHARS, c) == NULL || n >= PORT_ONLINE_CODE_LENGTH) {
            return 0;
        }
        code[n++] = c;
    }
    if (n != PORT_ONLINE_CODE_LENGTH) {
        return 0;
    }
    code[n] = '\0';
    snprintf(out, size, "%s", code);
    return 1;
}

int portStateSyncInviteLink(char* out, size_t size) {
    const char* code = ssNetCode();
    if (code[0] == '\0') {
        return 0;
    }
    snprintf(out, size, "papercut://join/%s", code);
    return 1;
}

static struct {
    int set, host, byAddress, port, watch;
    char code[128];
} sLaunch;

void portStateSyncLaunch(int host, int byAddress, const char* code, int port, int watch) {
    sLaunch.set = 1;
    sLaunch.host = host;
    sLaunch.byAddress = byAddress;
    sLaunch.port = port;
    sLaunch.watch = watch;
    snprintf(sLaunch.code, sizeof(sLaunch.code), "%s", code != NULL ? code : "");
}

/* each frame: the launcher's choice once the game runs ($TTYD_SYNC_INVITE: a link's, tests); and
   an invite link that came while it runs (Aurora: invite.cpp), told once (the Start menu's Online
   tab offers its room: it never joins by itself) */
#ifdef TTYD_BACKEND_AURORA
int portOnlinePeekInvite(char* out, size_t size); /* invite.cpp */
#endif
static void launchFrame(void) {
    static int sRead;
    if (!sRead) {
        const char* link = getenv("TTYD_SYNC_INVITE");
        char code[16];
        sRead = 1;
        if (link != NULL && *link) {
            if (portStateSyncInviteCode(link, code, sizeof(code))) {
                /* (the room's half only: logs go out with crash reports) */
                ssLog("invite: a link to room %.4s-****: joining it", code);
                portStateSyncLaunch(0, 0, code, 0, 0);
            } else {
                ssLog("invite: not an invite link");
            }
        }
    }
    {
        /* tests ($TTYD_SYNC_RESUME=1): the Multiplayer page's "Rejoin" taken at once, as a player would (a game
           relaunched after it was ended in a room) */
        static int sResumeLooked;
        const char* v = getenv("TTYD_SYNC_RESUME");
        char who[SS_NAME];
        int hosted = 0;
        if (!sResumeLooked && v != NULL && *v == '1' && !G.on && gp != NULL && G.frame == 0) {
            sResumeLooked = 1;
            if (portStateSyncResumeOffer(who, sizeof(who), &hosted)) {
                ssLog("test: the Multiplayer page's %s", hosted ? "Open your room again" : "Rejoin your last room");
                portStateSyncResume();
            } else {
                ssLog("test: nothing to resume");
            }
        }
    }
    if (sLaunch.set && !G.on) {
        int ok;
        sLaunch.set = 0;
        portStateSyncWatchNext(sLaunch.watch);
        ok = sLaunch.host ? portStateSyncHost(sLaunch.byAddress, sLaunch.port) : portStateSyncJoin(sLaunch.code);
        ssLog("launch: %s%s: %s", sLaunch.host ? "host" : sLaunch.watch ? "watch" : "join",
              sLaunch.host ? (sLaunch.byAddress ? " by address" : " a room") : "",
              ok ? "on" : portStateSyncNote());
        if (ok && sLaunch.host && !sLaunch.byAddress) {
            portCoopNotice("Your room is open: its code is in the Start menu, Multiplayer, Online.");
        }
    }
#ifdef TTYD_BACKEND_AURORA
    {
        static char sTold[16];
        static unsigned sAt;
        char code[16];
        if (++sAt % 30 == 0 && !G.on && portOnlinePeekInvite(code, sizeof(code)) && strcmp(code, sTold) != 0) {
            snprintf(sTold, sizeof(sTold), "%s", code);
            portCoopNotice("An invite link came: the Start menu's Multiplayer page offers its room.");
        }
    }
#endif
}

/* the party modes (their own file, included) */
#include "statesync_modes_pc.inc"
#include "statesync_handoff_pc.inc"

/* what kind of thing a reliable message is (port/progress_share.h). A new one gets its line here, or it goes nowhere but in
   the host's world (tests/port/online_files_check.py says so) */
static PortShareKind relKind(int type) {
    switch (type) {
        case SS_R_SNAPSHOT:
        case SS_R_GSWF:
        case SS_R_GSW:
        case SS_R_GSW0:
        case SS_R_LSWF:
        case SS_R_LSW:
        case SS_R_ITEMS:
        case SS_R_COUNTS:
        case SS_R_STATS:
        case SS_R_DIGEST:
        case SS_R_COUNTS_ABS:
            return PORT_SHARE_K_PROGRESS;
        case SS_R_WORLD:
        case SS_R_WSNAP:
        case SS_R_ROOM_ASK: /* (a guest's room made as the host's is) */
        case SS_R_ROOM_STATE:
        case SS_R_COOP_ACT:
        case SS_R_SCENE: /* (its start alone is asked: relCrosses) */
            return PORT_SHARE_K_HOST;
        case SS_R_WHAVE: /* (what a guest holds of the host's world: it holds it on through a party game) */
        case SS_R_NPC_DEAD: /* what is beaten and gone in a place both stand in */
        case SS_R_ITEM_GONE:
        case SS_R_MOBJ_GONE:
        case SS_R_MOBJ_HIT:
        case SS_R_DEAD_HELD:
        case SS_R_BATTLE: /* a battle both are in (its invitation asks where a player stands), its settings */
        case SS_R_SETTINGS:
        case SS_R_COOP: /* the seats, the pick, who is away, the players */
        case SS_R_ROSTER:
        case SS_R_PING:
        case SS_R_COOP_SAVE: /* (kept as a copy beside this player's own files) */
        case SS_R_ROOM_GO: /* splitting up: its own part asks (statesync_apart_pc.inc) */
        case SS_R_ROOM_OK:
        case SS_R_TX:
        case SS_R_SHOP:
        case SS_R_CALL: /* (answered by the player: statesync_call_pc.inc) */
        case SS_R_PIECE: /* the link's; one passed on is asked by what is in it */
        case SS_R_FWD:
        case SS_R_DIRECT:
        case M_PARTY_STATE: /* the party modes' words. A raid or a climb told of is begun once the player is free for it */
        case M_PARTY_PRESS:
        case M_RAID_START:
        case M_TOGETHER:
        case M_PARTY_LEAVE:
        case M_ROGUE:
        case M_HANDOFF:
        case M_LUA:
        case M_MAIL:
        case M_LOOK:
        case M_FRIEND:
            return PORT_SHARE_K_ROOM;
        default:
            return PORT_SHARE_K_NEW;
    }
}
_Static_assert(M_HANDOFF == SS_R_HANDOFF_WORD, "the hand-off's word is never passed on (shared)");

/* every message's size, the same in every build (port/statesync.h WIRE_SIZE) */
WIRE_SIZE(PlayerMsg, 612); /* (584 before 0.7.1's roomAbil and Mario's word, still what 0.7.0 gets: PLAYER_070; 536 before 0.6.0's title: PLAYER_MIN; 568 before 0.7.0's light places, 572 before
                              its house doors, 576 before their places) */
_Static_assert(offsetof(PlayerMsg, roomAbil) == 584, "0.7.0's PLAYER message is the start of this one");
_Static_assert(offsetof(PlayerMsg, stands) == PLAYER_STANDS && offsetof(PlayerMsg, standsHelper) == PLAYER_STANDS_HELPER &&
                   offsetof(PlayerMsg, hasPartner) == PLAYER_HAS_PARTNER && offsetof(PlayerMsg, hasLuigi) == PLAYER_STANDS - 1 &&
                   offsetof(PlayerMsg, hasHelper) == PLAYER_HAS_HELPER,
               "portLineStops reads these");
_Static_assert(offsetof(PlayerMsg, title) == 536, "an older game's PLAYER message is the start of this one");
WIRE_SIZE(RosterEntry, 40);
WIRE_SIZE(Stats, 98);
WIRE_SIZE(Progress, 8368);
WIRE_SIZE(DigestMsg, 40);

/* tests: $TTYD_SYNC_LOOK_TRACE=1: each change of the poses (and models) in what this game sends of its players and
   gets of the others', with the sender's own time of it, and each time it was sent again in the next moment: testpass's
   "looks_lost" pairs them and counts the poses the others still had wrong, and those with no second try */
void ssLookTrace(const char* way, int who, int type, const void* p, size_t n) {
    static int sOn = -1;
    static uint32_t sHad[2][SS_PLAYERS + 1][2], sSince[SS_PLAYERS + 1][2];
    const int own = type == SS_MSG_OWN, in = way[0] == 'i';
    uint32_t h = 2166136261u, ms;
    size_t i;
    if (sOn < 0) {
        const char* v = getenv("TTYD_SYNC_LOOK_TRACE");
        sOn = v != NULL && v[0] == '1';
    }
    if (!sOn || who < 1 || who > SS_PLAYERS) {
        return;
    }
#define LOOK_ADD(s) \
    for (i = 0; i < sizeof(s) && (s)[i] != '\0'; i++) { \
        h = (h ^ (uint8_t)(s)[i]) * 16777619u; \
    } \
    h = (h ^ 0xFFu) * 16777619u
    if (own) {
        OwnMsg m;
        if (n != sizeof(m)) {
            return;
        }
        memcpy(&m, p, n);
        ms = m.ms;
        LOOK_ADD(m.anim);
    } else {
        static PlayerMsg m;
        memset(&m, 0, sizeof(m));
        memcpy(&m, p, n < sizeof(m) ? n : sizeof(m));
        ms = (uint32_t)m.ms;
        LOOK_ADD(m.model);
        LOOK_ADD(m.anim);
        if (m.hasPartner) {
            LOOK_ADD(m.pmodel);
            LOOK_ADD(m.panim);
        }
    }
#undef LOOK_ADD
    if (sHad[in][who][own] != h) {
        sHad[in][who][own] = h;
        sSince[who][own] = in ? sSince[who][own] : ms;
        ssLog("look: %s p%d %s %u %08X", way, who, own ? "own" : "place", ms, h);
    } else if (!in && ms - sSince[who][own] < 600u) {
        ssLog("look: again p%d %s %u %08X", who, own ? "own" : "place", ms, h); /* (sent again, soon after) */
    }
}
