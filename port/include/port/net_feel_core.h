#ifndef PORT_NET_FEEL_CORE_H
#define PORT_NET_FEEL_CORE_H
/* How online play feels, written down in one small file a player can send (port/src/common/net_feel_core_pc.c;
 * tools/port/net_feel.py reads both players' files and prints the table with pass or fail). Test builds only.
 *
 * What is in the file: numbers. No function here takes a text, so a name, a room code, an address or chat can't get
 * in. Players are 1..4, everyone else in the room is a place in a list. The one value from outside the session is the
 * game's own millisecond clock (since the device started), which lines the two files up.
 *
 * The caller has one PortNetFeel (about 40 KB, static) and calls it from ONE thread, the game's. Every call is
 * a few additions; the lines are made every 2 s and handed to the caller's writer every 10 s at most. Values from
 * other players may be anything: they are held to a range, never trusted for a size or an index.
 *
 * ---- What feeds what (the wire's names, 0.7.1's new ones too; nothing here includes statesync.h) ----
 *
 * now            ssNetMs(), always, whole (64 bits)
 * portNetFeelStart
 *   self         ssNetPlayer(): PlayerMsg.player of this game (1 the host)
 *   host         1 for the host
 * portNetFeelRoute
 *   who          PlayerMsg.player of the other game
 *   route        from ssNetDirect(who): SS_ABIL_TURN's way PORT_FEEL_TURN, a direct one
 *                PORT_FEEL_DIRECT, the room's WebSocket PORT_FEEL_RELAY, a typed address PORT_FEEL_ADDRESS; for a player
 *                whose word comes through the host (seats 2-4 for each other) the way to the host. NONE: it left
 * portNetFeelHeard, for each PLAYER message taken (before any smoothing) and, with hasClock 0, for anything else
 *   theirClock   PlayerMsg.ms (that player's own clock, also when the host passes it on); the room's owner's clock
 *                at the end of the NPC list is the same clock as its PlayerMsg.ms
 *   quietMs      how long that player's next word may take on purpose: 0 when this place differs from the one before,
 *                else the larger of PlayerMsg.sameMs (as sameMsCapped() holds it) and PLAYER_SAME_COOP_MAX_MS
 * portNetFeelPacket, the direct and TURN ways only
 *   number       the packet's own count (online_ice_pc.c message()'s count), before late ones are thrown away.
 *                The WebSocket has none: don't call it there (its losses show as jitter and stalls)
 * portNetFeelRtt
 *   ms           the newest SS_MSG_PING's round trip (ssNetRtt's value, or online_ice_pc.c's sample r). A guest has
 *                one for the host; for another guest leave it out
 * portNetFeelDrawn, each frame a player's character is drawn
 *   theirMoment  interpTarget(who) as 32 bits: the moment, by that player's clock, it is drawn at
 * portNetFeelDrawnRoom, each frame the room's NPCs are drawn from lists of their owner's
 *   theirMoment  the same for them: the moment, by their owner's clock (PlayerMsg.ms's), they are drawn at
 * portNetFeelOwner
 *   who          whose game runs this room's NPCs: the host; after SS_R_ROOM_OK (split up) maybe this one
 * portNetFeelPlace, each frame, where portLookCheck is called now (statesync_ghost_pc.c)
 *   id           PORT_FEEL_PLAYER(p), PORT_FEEL_PARTNER(p), PORT_FEEL_NPC(place in the SS_R_NPCS list)
 *   flags        WALK: its pose is a walk or a run (poseIs W_1, R_1) and it isn't walking against a wall;
 *                PUT: a room's change, a fold, a scene put it there; UNSEEN: hidden or off the screen.
 *                Standing ones too: how long each was watched is in the file, and too little of it proves nothing
 * portNetFeelCorrect, each time a newer place is held against where the character is drawn: beside portNetEaseAdd, but
 *                before its "is it worth easing" test
 *   units        length of what is eased out (dx, dy, dz), 0 when it fits: the zeros count too (none at all would mean that
 *                nobody looked)
 * portNetFeelHeld, each time the host takes or gives back this game's own character (SEAT: PlayerMsg.seatEpoch,
 *   seatHeld, seatFree; a guest leading Mario: the lead lost)
 *   units        how far the DRAWN character moved for it, 0 when both agreed: the zeros count too
 * portNetFeelHeldStep, half a second after each of those
 *   units        the longest way it went in one frame meanwhile, past what a run covers: an eased one is short
 * portNetFeelPress / Shown
 *   frame        this game's frame counter (G.frame) as the press is read, and as the character first moves for it.
 *                Press only while the character is free to do it: one that shows nothing within 2 s counts as later than
 *                any limit, so a press in a talk, a menu, a scene or against a wall must not be told; one that
 *                turns out to be such a one (the host takes the character meanwhile): portNetFeelUnpress
 * portNetFeelJudged, a guard, a Stylish or an action command of this player as the battle's owner answers
 *   good         it was in time on this screen;  calledMiss: the answer was a miss
 *   owner        who judged
 * portNetFeelCount: things to count, below; ACT_NEAR's refusal, SS_R_TX refused, SS_R_ROOM_OK waited for
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_FEEL_PLAYERS 4
#define PORT_FEEL_NPCS 64
#define PORT_FEEL_CHARS (2 * PORT_FEEL_PLAYERS + PORT_FEEL_NPCS)
#define PORT_FEEL_PLAYER(p) ((p) - 1)
#define PORT_FEEL_PARTNER(p) (PORT_FEEL_PLAYERS + (p) - 1)
#define PORT_FEEL_NPC(i) (2 * PORT_FEEL_PLAYERS + (i))

/* the ways to another game (the numbers are in the file: only add at the end; so with every list here) */
enum { PORT_FEEL_NONE,
       PORT_FEEL_RELAY,
       PORT_FEEL_DIRECT,
       PORT_FEEL_TURN,
       PORT_FEEL_ADDRESS,
       PORT_FEEL_ROUTES };

enum { PORT_FEEL_WALK = 1,
       PORT_FEEL_PUT = 2,
       PORT_FEEL_UNSEEN = 4 };

enum {
    PORT_FEEL_PRESS_WALK,
    PORT_FEEL_PRESS_JUMP,
    PORT_FEEL_PRESS_HAMMER,
    PORT_FEEL_PRESS_SPIN,
    PORT_FEEL_PRESS_PARTNER,
    PORT_FEEL_PRESS_SWAP,
    PORT_FEEL_PRESS_TALK,
    PORT_FEEL_PRESS_OTHER,
    PORT_FEEL_PRESSES
};

enum {
    PORT_FEEL_LOST_SESSION,   /* the session ended and nobody asked for it */
    PORT_FEEL_LOST_SEAT,      /* a player's seat went to someone else, or it came back to another */
    PORT_FEEL_LOST_CHARACTER, /* a player who is there isn't drawn */
    PORT_FEEL_REFUSED_FAR,    /* an action refused as too far (ACT_NEAR) */
    PORT_FEEL_REFUSED,        /* ... for another reason */
    PORT_FEEL_BUNDLE_REFUSED, /* split up: a room's changes refused */
    PORT_FEEL_DOOR_WAIT_MS,   /* split up: ms a door made a player wait */
    PORT_FEEL_HOST_WINS,      /* leading Mario: the host's place won */
    PORT_FEEL_LEAD_OFF,       /* ... three in 10 s: leading off until the next room */
    PORT_FEEL_NO_LEAD_MS,     /* ... ms this player's Mario waited for the host's answer to each step */
    PORT_FEEL_PIT_SETTLED,    /* ... the jump over a pit the host's Mario didn't make */
    PORT_FEEL_BATTLE_FAST_MS, /* a battle seen faster than 2x */
    PORT_FEEL_BATTLE_WAIT_MS, /* a battle standing still for another player */
    PORT_FEEL_COUNTS
};

#define PORT_FEEL_LATES 320 /* 4 ms each, from 256 ms before the soonest to 1 s after */
#define PORT_FEEL_LATE_0 64
#define PORT_FEEL_WAITING 256
#define PORT_FEEL_HELDS 96
#define PORT_FEEL_FRAMES 17
#define PORT_FEEL_BUF 16384

/* hands len bytes on (to the file); 0: it couldn't, and the recorder stops for good */
typedef int (*PortNetFeelWrite)(void* user, const char* data, size_t len);

/* frames drawn, by how late */
typedef struct PortNetFeelLates {
    uint16_t n[2][PORT_FEEL_LATES];
    uint16_t waiting[PORT_FEEL_WAITING]; /* drawn since the last word: whose group isn't known yet */
    uint16_t waitingN;
    uint32_t at;
} PortNetFeelLates;

/* counts in two groups: [0] as the line normally is, [1] in a stall and until play is as it was before it */
typedef struct PortNetFeelPeer {
    uint8_t route, hasBase, hasHeard, stall /* 1 silent, 2 heard again but not yet as before */, moved, hasNumber;
    uint8_t hasLate, hasDiff, movedN;
    uint8_t woke;   /* this device slept: no word by its clock since */
    uint8_t newWay; /* the route changed: 1 no word by the new one yet, 2 its first two seconds */
    uint32_t newWayAt;
    uint32_t since;             /* the last lines written of it */
    uint32_t heardAt, quiet;    /* the last word, and how long it said the next may take */
    uint32_t stallAt, stallEnd; /* this stall's */
    uint32_t lastStallMs, lastStallAt;
    uint32_t stallCorr, stallPops;            /* the most any one character had in it */
    int32_t base, diffMin, diffMax, diffLast; /* this clock less theirs; the least is the soonest way here */
    int32_t movedTo, movedMin;
    uint32_t movedAt, heard, gapMax;
    float jitter;
    int32_t diffPrev;
    uint32_t rttN, rttMax;
    uint64_t rttSum;
    uint64_t number, seen; /* the packets' newest, and which of the 64 up to it came */
    uint32_t got, again, reordered;
    int32_t lost[2];
    float usualLate; /* past the base, outside stalls */
    int32_t late;
    PortNetFeelLates drawn[2]; /* its own character; the room's NPCs while it runs them */
    uint8_t charWaits[PORT_FEEL_CHARS];
    uint8_t charWaitN;
} PortNetFeelPeer;

typedef struct PortNetFeelChar {
    float x, y, z;
    uint32_t at, corrAt;
    uint8_t has, hasCorr, waits;
    uint16_t wWalk, wStill, wCorr, wPops;         /* waiting, as the peer's */
    uint32_t wMs, ms[2], asked;                   /* how long it was watched; how often a newer place was held against it */
    uint32_t walk[2], still[2], corr[2], pops[2]; /* [0] as the line normally is, [1] in a stall */
    uint32_t stallCorr, stallPops;                /* in this stall */
    float corrMax, popMax;
} PortNetFeelChar;

typedef struct PortNetFeel {
    int on, self, host, owner;
    PortNetFeelWrite write;
    void* user;
    unsigned long long now;
    uint32_t t, clock0; /* ms since the start; this clock (32 bits) at 0 */
    uint32_t lineAt, slowAt, sentAt, period;
    size_t cap, used;
    uint32_t dropped, hitches, hitchMs;
    /* the files the game's own thread wrote so far, and the ms that took (NULL: not known): set after the start. A stand
       with one in it is said to have it */
    unsigned (*files)(unsigned* ms);
    unsigned filesN, filesMs;
    uint32_t hitchFiles, hitchFileMs;
    PortNetFeelPeer peer[PORT_FEEL_PLAYERS];
    PortNetFeelChar ch[PORT_FEEL_CHARS];
    uint32_t helds[PORT_FEEL_HELDS], heldsN;
    uint32_t steps[PORT_FEEL_HELDS], stepsN;
    struct {
        uint32_t frame, at;
        uint8_t on;
    } press[PORT_FEEL_PRESSES];
    uint32_t shown[PORT_FEEL_PRESSES][PORT_FEEL_FRAMES], never[PORT_FEEL_PRESSES], shownMs[PORT_FEEL_PRESSES];
    uint32_t good, missed, missedLong;
    uint32_t count[PORT_FEEL_COUNTS][PORT_FEEL_PLAYERS + 1];
    uint32_t linesN;
    size_t len, line;
    int lineBad;
    char buf[PORT_FEEL_BUF];
} PortNetFeel;

/* a new file: cap its most bytes (0: 2 MB; held to 64 KB..16 MB). Long before it is full the lines come at longer
   times, so an evening fits. build: the version as a number (701) */
void portNetFeelStart(PortNetFeel* f, unsigned long long now, int self, int host, int build, size_t cap,
                      PortNetFeelWrite write, void* user);
/* the last lines, all of it handed on. Safe twice, and on one never started (zeroed) */
void portNetFeelStop(PortNetFeel* f, unsigned long long now);
/* once a frame, after the frame's other calls */
void portNetFeelTick(PortNetFeel* f, unsigned long long now);

void portNetFeelRoute(PortNetFeel* f, unsigned long long now, int who, int route);
void portNetFeelHeard(PortNetFeel* f, unsigned long long now, int who, int hasClock, uint32_t theirClock,
                      unsigned quietMs);
void portNetFeelPacket(PortNetFeel* f, unsigned long long now, int who, uint64_t number);
void portNetFeelRtt(PortNetFeel* f, unsigned long long now, int who, int ms);
void portNetFeelDrawn(PortNetFeel* f, unsigned long long now, int who, uint32_t theirMoment);
void portNetFeelDrawnRoom(PortNetFeel* f, unsigned long long now, uint32_t theirMoment);
void portNetFeelOwner(PortNetFeel* f, unsigned long long now, int who);
void portNetFeelPlace(PortNetFeel* f, unsigned long long now, int id, float x, float y, float z, int flags);
void portNetFeelCorrect(PortNetFeel* f, unsigned long long now, int id, float units);
void portNetFeelHeld(PortNetFeel* f, unsigned long long now, float units);
void portNetFeelHeldStep(PortNetFeel* f, unsigned long long now, float units);
void portNetFeelPress(PortNetFeel* f, unsigned long long now, int kind, uint32_t frame);
void portNetFeelShown(PortNetFeel* f, unsigned long long now, int kind, uint32_t frame);
void portNetFeelUnpress(PortNetFeel* f, int kind);
void portNetFeelJudged(PortNetFeel* f, unsigned long long now, int owner, int good, int calledMiss);
/* who: the player it happened to, 0 nobody's */
void portNetFeelCount(PortNetFeel* f, unsigned long long now, int count, int who, uint32_t n);

#ifdef __cplusplus
}
#endif

#endif
