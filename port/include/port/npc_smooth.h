#ifndef PORT_NPC_SMOOTH_H
#define PORT_NPC_SMOOTH_H
/* Online: the room owner's enemies and townsfolk drawn smoothly between its lists, at the moment the host's Mario is
 * drawn at, or a little later where the lists need it (port/src/common/npc_smooth_pc.c; docs/STATE_SYNC.md). An enemy
 * that touches Mario on the host's screen then touches him on a guest's too, or a frame or two after. Plain C with no game types: statesync_room_pc.c feeds it and moves the NPCs.
 *
 * How an NPC is drawn at the moment asked for:
 * - between the two lists around it. Pose, facing, hidden, dead and gone wait with the place;
 * - an owner whose lists don't change doesn't send them: a list numbered right after the one before means "stood
 *   until just now", and a number missing says how many lists of moving were lost;
 * - with no newer list, on in a line for PORT_NPC_CARRY_MS at most (its last part slowing down), then it stands.
 *   The game's own walls stop it earlier (PortNpcClear);
 * - what a new list corrects is eased out, never through a wall; a move too big to have been walked is shown there.
 *
 * The lists come less often than Mario's own places, which may come every frame: at his moment alone the NPCs would
 * often be carried on past the newest list and put right where they turned. So how late the lists themselves need to
 * be drawn is measured the way his is (port/net_smooth.h), and the later of the two counts, 60 ms past his at most.
 * PortNpcSmooth.at is the moment drawn: what is judged by what this screen shows goes by that, never by Mario's.
 *
 * What feeds what (the wire: the entries of SS_MSG_NPCS and the fields after the last one):
 *   PortNpcList.clock    the tail's owner's clock (ms, the clock of its PlayerMsg.ms)
 *   PortNpcList.number   the tail's list number. The owner adds one for each list it SENDS (all parts of a list have
 *                        the same number and clock); a list held back because nothing changed takes no number
 *   PortNpcList.part     the tail's part, from 0
 *   PortNpcList.parts    the tail's parts: 1 is a whole list (SS_ABIL_PARTS: up to 8 parts of 9 entries)
 *   PortNpcList.n, .e    the entries in this message (ListHead.count is this message's, checked against its length);
 *                        PortNpcPlace is laid out as the wire's NpcSync
 *   PortNpcList.owner    the player who owns the room (from the link, never from the message)
 *   PortNpcList.session  this game's own number for the session with that player (anything that changes with it)
 *   at (Frame)           interpTarget(owner), the same player as PortNpcList.owner: the owner's clock its Mario is drawn
 *                        at now. Not always player 1: without co-op whoever was in the room first owns it, and no two
 *                        players' clocks have anything to do with each other. With no place of that player's yet, or a
 *                        clock that isn't the lists', this goes by the lists' own clock by itself
 *   now                  ssNetMs()
 * A list without a tail (a 0.7.0 owner) isn't given here: today's way (npcsTake, npcsLater) draws it.
 * The caller has checked the map (ListHead.map). A model's name is checked by the caller too (modelNameOk) before a
 * stand-in is made from it: this only bounds and passes it on.
 *
 * Every value in a list is another player's: one bad value drops that message, counted in why[]. */
#include "port/net_smooth.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_NPC_LIST_MAX 64  /* entries in a list */
#define PORT_NPC_PARTS_MAX 8
#define PORT_NPC_SLOTS 80     /* (a list's, and some on their way out) */
#define PORT_NPC_SAMPLES 32
#define PORT_NPC_LISTS 32     /* the lists remembered, to tell a whole one and one come twice */
#define PORT_NPC_CARRY_MS 250

#define PORT_NPC_DEAD 1u /* PortNpcPlace.status, as the wire's */
#define PORT_NPC_HIDDEN 2u

typedef struct PortNpcPlace {
    char name[32];
    float x, y, z, dir;
    char anim[32];
    uint32_t status;
    char model[32];
} PortNpcPlace;

typedef struct PortNpcList {
    int owner;
    uint32_t session;
    uint32_t clock, number, part, parts;
    uint32_t n;
    const PortNpcPlace* e;
} PortNpcList;

/* May the NPC go in a line from from[] to to[] in this game's room? 1: yes. 0: a wall is in the way, and to[] is now
   the last free place on the line. Either way to[1] may be set to the floor's height there, however far below: it
   only holds an NPC up (one that flies or jumps isn't put down on it, one the owner has in the ground isn't lifted out).
   from[] and to[] can be one place: then only the floor there is asked for. Asked once a list for an NPC carried on or
   turning, and once a frame for one being corrected by more than a little. NULL: nothing is in the way */
typedef int (*PortNpcClear)(void* user, const char* name, const float from[3], float to[3]);

enum {
    PORT_NPC_NONE = 0, /* (a free slot) */
    PORT_NPC_WAIT,     /* new to the room, not there yet at the moment drawn: not to be shown */
    PORT_NPC_SHOWN,
    PORT_NPC_DIED,     /* dead in the owner's room by now (SS_R_NPC_DEAD does the defeat itself) */
    PORT_NPC_GONE      /* no longer in the owner's room: said for one frame, then the slot is free */
};

/* what to do with an NPC this frame */
typedef struct PortNpcDraw {
    int state;
    float x, y, z, dir;
    const char* name;  /* (these three good until the next Take or Reset) */
    const char* anim;
    const char* model;
    uint8_t hidden;
    uint8_t jumped; /* moved at once this frame (a script's move, or a correction too big to ease): it may fold */
    uint8_t paused; /* it was on its way when the lists stopped: stands now, its pose held (no running in place) */
} PortNpcDraw;

typedef struct PortNpcSample {
    uint32_t clock, number;
    float p[3], dir;
    uint32_t status;
    uint16_t order; /* its part and place in the list: of two with one name, the first counts */
    uint8_t cut;    /* it was gone in between */
    uint8_t wall;   /* the way here from the one before: 0 not asked, 1 clear, 2 blocked, 3 clear by bend[] */
    uint8_t floor;  /* the floor here: 0 not asked, 1 it's on it or over it, 2 it's under it */
    float bend[3];
    char anim[32];
} PortNpcSample;

typedef struct PortNpc {
    char name[32];
    char model[32];
    PortNpcSample s[PORT_NPC_SAMPLES]; /* oldest first */
    int count;
    int used, fresh;     /* fresh: came after the room's first lists (WAITs for its moment) */
    int gone;            /* a whole list without it: at that list's clock */
    uint32_t goneClock, goneNumber;
    int changed;         /* new samples since the last frame */
    int drawn, wasHidden;
    uint32_t stepped;    /* the list of the last move at once drawn */
    float raw[3], at[3]; /* last frame's: by the lists alone, and as drawn */
    float ease[3];
    float easeMs;
    float carry[3];      /* the way on from the newest (its whole carry), as far as it's free */
    float carryPart;     /* how much of the whole that is (0 to 1) */
    int carrySet, carryMoving;
} PortNpc;

enum { PORT_NPC_WHY_FORM, PORT_NPC_WHY_VALUE, PORT_NPC_WHY_TWICE, PORT_NPC_WHY_OLD, PORT_NPC_WHY_CLOCK, PORT_NPC_WHYS };

typedef struct PortNpcSmooth {
    PortNpc npc[PORT_NPC_SLOTS];
    PortNpcDraw draw[PORT_NPC_SLOTS]; /* this frame's, by slot */
    struct {
        uint32_t number, clock, parts, got; /* got: a bit a part */
        uint8_t who[(PORT_NPC_SLOTS + 7) / 8];
        uint8_t used, changed;
    } list[PORT_NPC_LISTS];
    int listNext;
    int has, whole; /* a list was taken; a whole one was */
    int owner;
    uint32_t session;
    uint32_t number, clock, came; /* the newest list, and this game's clock when it came */
    int floorSet;                 /* a room left: what was sent before that doesn't count */
    uint32_t floorNumber, floorClock;
    int odd; /* lists in a row that fit nothing so far but each other: another clock */
    uint32_t oddNumber, oddClock;
    uint32_t gaps[8]; /* between lists that both changed: the owner's pace */
    int gapN, gapNext;
    int32_t ownOff; /* the owner's clock less this one's, as the lists have come */
    PortNetSmooth need; /* how late the lists themselves need to be drawn */
    int32_t later;      /* ... and by how much the last frame was drawn later than asked for that */
    uint32_t lostAt;    /* this game's clock at the last list lost or overtaken; lost: there was one */
    int lost;
    /* the last frame */
    int framed, own; /* own: drawn by the lists' own clock (the moment asked for can't be right) */
    int turning; /* the other one would be right, since turnAt */
    uint32_t turnAt;
    uint32_t now, at;
    /* for the logs and the recorder */
    uint32_t taken, why[PORT_NPC_WHYS], clocks, jumps;
    uint32_t corrected; /* corrections a player could see eased (over 6 units) */
} PortNpcSmooth;

/* another session, or the first use: everything forgotten */
void portNpcSmoothReset(PortNpcSmooth* s);
/* another room (or the same one entered again): its NPCs forgotten; lists sent before are still known as old */
void portNpcSmoothRoom(PortNpcSmooth* s);
/* a list, or a part of one, came: 1 taken, 0 dropped (why[] says what for) */
int portNpcSmoothTake(PortNpcSmooth* s, uint32_t now, const PortNpcList* l);
/* once a frame: s->draw[] for the owner's clock at. Returns how many slots aren't PORT_NPC_NONE */
int portNpcSmoothFrame(PortNpcSmooth* s, uint32_t now, uint32_t at, PortNpcClear clear, void* user);
/* this frame's for that name, or NULL */
const PortNpcDraw* portNpcSmoothFind(const PortNpcSmooth* s, const char* name);
/* no list for this long (ms); 0xFFFFFFFF with none yet */
uint32_t portNpcSmoothQuietMs(const PortNpcSmooth* s, uint32_t now);

/* The owner: is this list to be sent now? changed: it differs from the last one sent (compared without the clock,
   the number and the parts). since: frames since that one. every: frames after which an unchanged one goes again
   (NPC_SAME_EVERY). again: how often the first unchanged one goes at once (1 by the relay, 2 on a line that loses):
   it says "it stopped here", so nobody is carried on past a stop for the rest of the wait */
/* The owner's link is down for a moment while this player's seat is kept (following, not owning the room): 1, the NPCs
   stay as they are here, neither let loose nor their stand-ins taken away. Asked each frame the owner isn't here. After
   the link is back there's a little time until the owner's first word */
#define PORT_NPC_KEEP_MS 12000 /* (longer than a seat is kept: whoever keeps it ends it) */
#define PORT_NPC_KEEP_BACK_MS 2000
typedef struct PortNpcKeep {
    int on, back;
    uint32_t since, backAt;
} PortNpcKeep;
int portNpcKeep(PortNpcKeep* k, uint32_t now, int following, int own, int linkDown);

/* a pose stopped at the frame it shows (a walk whose lists ended), each frame: frame is the one its clock shows now.
   Returns the frame to set its clock to, or below 0 to leave it running (it then goes on from where it stood) */
typedef struct PortNpcPose {
    int held;
    float frame;
} PortNpcPose;
float portNpcPoseFrame(PortNpcPose* h, int hold, float frame);

typedef struct PortNpcSend {
    int same;
} PortNpcSend;
int portNpcSendDue(PortNpcSend* s, int changed, unsigned since, unsigned every, int again);

#ifdef __cplusplus
}
#endif
#endif
