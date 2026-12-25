#ifndef PORT_MARIO_LEAD_CORE_H
#define PORT_MARIO_LEAD_CORE_H
/* An online guest playing Mario, without the wait: the rules alone (port/src/common/mario_lead_core_pc.c).
 *
 * The guest's game runs its own Mario at once (he "leads"). The host's game plays the same controller frames on its
 * own, real Mario and is pulled onto the guest's path, within limits. Whenever the host's world wants Mario (a talk, a
 * scene, a battle, a door, damage), or the two Marios can't be brought together, the host holds him, and the guest
 * draws the host's Mario, as without this.
 *
 * Nothing here reads or moves the game: places, buttons, clocks and the room's answers come in as arguments, and what
 * to do goes out. tests/port/mario_lead_test.c drives both sides over made-up bad links.
 *
 * WHO CALLS WHAT, AND WHICH WIRE FIELD FEEDS WHICH ARGUMENT
 *
 * SS_MSG 18 MARIO, guest to host. portMarioGuestSay() fills a PortMarioSay, portMarioHostSay() takes one:
 *     ms, epoch, padFrame, seen      say.ms, .epoch, .pad, .seen
 *     x y z, ground, motion, sub     say.at.x .y .z, .ground, .motion, .sub
 *     vy, speed (hundredths)         say.at.vy, .speed (units a frame)
 *     dir, face (tenths)             say.at.dir, .face (degrees); face's bias is the wire's, taken off by the caller
 *     flags                          say.at.flags (PORT_MARIO_* below have the wire's values)
 *     act[2] seq, kind, low 16 bits of the controller frame, hash   say.act[i].seq, .kind, .pad, .what
 *     rx ry rz                       not used (moving floors, later)
 * SS_MSG_PAD (PadMsg, unchanged): portMarioHostPad(frame, rec, n), rec[i] being frame - i. PadRec is PortMarioPad
 *     byte for byte (16 bytes); its yaw goes on to the camera with the frame that is played.
 * PlayerMsg's tail, host to guest. portMarioHostFrame() fills out.word, portMarioGuestWord() takes a PortMarioWord:
 *     marioEpoch, marioPad           word.epoch, .pad
 *     marioHeld                      word.held (0 free, else AR_*: PORT_MARIO_WHY_* below have the same values)
 *     marioMotion                    word.at.motion
 *     marioActSeq, marioActWhy       word.actSeq, .actWhy
 *     marioRun, marioGroups          word.run, .groups
 *     marioGround                    word.at.ground
 *     PlayerMsg.ms, x, y, z, dir     word.ms, word.at.x .y .z .dir (the host's Mario in that same message)
 * SS_ABIL_MARIO on both ends, seat 1's holder, the room's list (mario_lead_rooms.inc), a normal Mario:
 *     in.may, on both sides. PlayerMsg.sameMs' promise by the guest: hostIn.sameMs.
 * marioPad changes every frame: playerSame() must leave it out.
 *
 * A SLOW GUEST. Each of its controller frames is one step of the host's Mario, whatever the two frame rates are: see
 * skip and part in PortMarioHostOut. Without skip he runs farther than the guest did, and off edges it jumped from.
 *
 * THE FRAME COUNT. The online step runs before marioMain, so the Mario it sees is the one after the previous
 * controller frame. On both sides: in.own / in.mario is the place before this frame's marioMain. The guest gives
 * in.pad, the controller frame this frame's marioMain will play; its place comes after in.pad - 1, and that is what
 * portMarioGuestSay() writes. Off by one is a steady 2.25 units. */
#include <stdint.h>

#include "port/net_smooth.h"

#ifdef __cplusplus
extern "C" {
#endif

/* groups of moves a guest may lead (PlayerMsg.marioGroups; $TTYD_ONL_MARIO_GROUPS) */
enum { PORT_MARIO_WALK = 1, PORT_MARIO_STRIKE = 2, PORT_MARIO_PAPER = 4, PORT_MARIO_CRAFT = 8, PORT_MARIO_REWIND = 16 };

/* PortMarioPlace.flags */
enum {
    PORT_MARIO_LEADS = 1,
    PORT_MARIO_GROUND = 2,
    PORT_MARIO_JUMPING = 4,
    PORT_MARIO_FALLING = 8,
    PORT_MARIO_IS_PAPER = 16,
    PORT_MARIO_IS_TUBE = 32,
    PORT_MARIO_AT_EXIT = 64,
    PORT_MARIO_WAITS = 128
};

/* PortMarioPress.kind */
enum {
    PORT_MARIO_ACT_NONE,
    PORT_MARIO_ACT_JUMP,
    PORT_MARIO_ACT_TALK,
    PORT_MARIO_ACT_CHECK,
    PORT_MARIO_ACT_HAMMER,
    PORT_MARIO_ACT_SPIN_HAMMER,
    PORT_MARIO_ACT_PAPER,
    PORT_MARIO_ACT_TUBE,
    PORT_MARIO_ACT_PLANE,
    PORT_MARIO_ACT_BOAT,
    PORT_MARIO_ACT_PARTNER,
    PORT_MARIO_ACT_SPIN_DASH,
    PORT_MARIO_ACT_COUNT
};

/* why the host holds Mario or refused a press: statesync_coop_pc.inc's AR_* in their order (the connecting code
   checks that with a static assert) */
enum {
    PORT_MARIO_WHY_NONE = 0,
    PORT_MARIO_WHY_TALKING = 1,
    PORT_MARIO_WHY_SCENE = 2,
    PORT_MARIO_WHY_MENU = 3,
    PORT_MARIO_WHY_BATTLE = 4,
    PORT_MARIO_WHY_ROOM = 5,
    PORT_MARIO_WHY_MOVED = 6,
    PORT_MARIO_WHY_NOTALK = 7,
    PORT_MARIO_WHY_CANT = 9,
    PORT_MARIO_WHY_BUSYMOVE = 11,
    PORT_MARIO_WHY_MISMATCH = 15
};

typedef struct PortMarioPlace {
    float x, y, z;
    float vy, speed; /* units a frame */
    float dir, face; /* degrees */
    uint32_t ground; /* hash of the name of what he stands on, 0 none or not known */
    uint8_t motion, sub;
    uint16_t flags;
} PortMarioPlace;

typedef struct PortMarioPress {
    uint8_t seq, kind;
    uint16_t pad;  /* the low bits of the controller frame it was pressed in */
    uint32_t what; /* hash of the NPC or object */
} PortMarioPress;

typedef struct PortMarioSay {
    uint32_t ms, epoch;
    uint32_t pad; /* the controller frame this place comes after */
    uint32_t seen; /* the host's clock at which the guest's screen draws enemies, 0 not known */
    PortMarioPlace at;
    PortMarioPress act[2];
} PortMarioSay;

typedef struct PortMarioWord {
    uint32_t ms, epoch, pad;
    PortMarioPlace at;
    uint8_t held, actSeq, actWhy;
    uint16_t run, groups;
} PortMarioWord;

/* a controller's frame: PadRec's bytes */
typedef struct PortMarioPad {
    uint16_t button;
    int8_t sx, sy, cx, cy;
    uint8_t l, r, a, b;
    uint8_t yaw[2];
    uint32_t ext;
} PortMarioPad;

/* the room as this game has it. A NULL function answers "no floor known" and "a wall": nothing is settled then */
typedef struct PortMarioFloor {
    float y;
    uint32_t name;
    int still; /* its matrix doesn't change and nothing carries what stands on it */
} PortMarioFloor;
typedef struct PortMarioWorld {
    void* ctx;
    /* the first floor on a ray straight down that starts up over (x, y, z) and ends down under it: 1 found */
    int (*floor)(void* ctx, float x, float y, float z, float up, float down, PortMarioFloor* out);
    /* 1: a wall or closed gate lies between a and b (the points themselves: the core has raised them to his waist) */
    int (*wall)(void* ctx, const float a[3], const float b[3]);
} PortMarioWorld;

/* the group a move belongs to, 0 none: never led (damage, a pit, a pipe, a ride, a spring, a scene's jump) */
int portMarioMotionGroup(int motion);

/* ---- the guest ---- */

enum { PORT_MARIO_OFF, PORT_MARIO_LEAD, PORT_MARIO_WAIT, PORT_MARIO_HELD };

#define PORT_MARIO_PRESSES 8
#define PORT_MARIO_TRAIL 256

typedef struct PortMarioGuest {
    int state;
    uint32_t epoch; /* led under */
    PortMarioWord word;
    int haveWord;
    uint32_t wordAt; /* this game's clock as it came */
    uint32_t pad;
    uint32_t waitAt, waitMs, exitAt, exitPad;
    uint32_t doneMs; /* the host's clock in the word that answered the press WAIT is for with done */
    int done;
    int atExit, waiting; /* atExit: 1 on an exit's floor, 2 it took nobody.
                            waiting: the press WAIT is for, its seq; -1 a refused move */
    uint8_t seq;
    PortMarioPress press[PORT_MARIO_PRESSES]; /* not confirmed yet, oldest first */
    int presses;
    int groups;
    /* where this Mario was after each of the last controller frames: how far the host's was from it (the log's
       "mean pull", and the recorder's) */
    struct {
        uint32_t pad;
        float x, y, z;
    } trail[PORT_MARIO_TRAIL];
    float drift, driftMost;
    unsigned drifts, leads, holds, waits, lostPresses;
    double driftSum;
} PortMarioGuest;

typedef struct PortMarioGuestIn {
    uint32_t now, rttMs;
    uint32_t pad;   /* the controller frame this frame's marioMain plays */
    int may;        /* seat 1 is this player's, both ends have the bit, a normal Mario, the room allowed, the field,
                       in the host's room */
    int groups;     /* this game's groups that are on */
    int locked;     /* a key or control lock other than the co-op one; a menu of this player's own; a moving floor */
    int exitFloor;  /* he stands on a road exit's own floor */
    PortMarioPlace own;   /* this game's Mario */
    float ghost[3];       /* the host's Mario as drawn here */
} PortMarioGuestIn;

typedef struct PortMarioGuestOut {
    int state;
    int lead;      /* open the door in the key lock around marioMain, draw this game's Mario, hide the host's ghost */
    int stand;     /* lead, but the stick and the buttons count as let go (Wait, an exit reached) */
    int place;     /* put this game's Mario at to, standing, a paper form cancelled, no touched objects */
    PortMarioPlace to;
    int fold;      /* the change of the drawn Mario is too far to glide */
    int ease;      /* else: add from[] to the drawn place and let it go to nothing (portNetEaseAdd) */
    float from[3];
    int run;       /* the run speed to use, percent */
    int why;       /* a press was refused: PORT_MARIO_WHY_*, said once */
} PortMarioGuestOut;

void portMarioGuestReset(PortMarioGuest* g);
/* the host's word (any order; an older one is dropped). 1 taken */
int portMarioGuestWord(PortMarioGuest* g, uint32_t now, const PortMarioWord* w);
void portMarioGuestFrame(PortMarioGuest* g, const PortMarioGuestIn* in, PortMarioGuestOut* out);
/* marioChgMot's question, for a guest's own Mario: 1 go on; 0 refused, he waits for the host's */
int portMarioGuestMotion(PortMarioGuest* g, uint32_t now, int motion);
/* a press that means something, in the frame marioMain plays it. A jump goes on at once; a talk, a check, the
   partner's move and a move whose group is off wait for the host. 1 taken */
int portMarioGuestPress(PortMarioGuest* g, uint32_t now, int kind, uint32_t what);
/* what to send now (before marioMain): 1 filled, 0 nothing to say */
int portMarioGuestSay(const PortMarioGuest* g, uint32_t ms, uint32_t seen, const PortMarioPlace* own, PortMarioSay* out);

/* ---- the host ---- */

enum {
    PORT_MARIO_HOST_NONE,  /* no guest leads or may */
    PORT_MARIO_HOST_HELD,  /* the host's world has him */
    PORT_MARIO_HOST_AWAIT, /* free: he stands until the guest's first word of this epoch */
    PORT_MARIO_HOST_LATE,  /* ... which didn't come in time: today's way until it does */
    PORT_MARIO_HOST_LEAD,
    PORT_MARIO_HOST_SLIDE, /* the guest was right about the place: he goes there, nothing can touch him */
    PORT_MARIO_HOST_SHUT   /* three host wins in 10 s, six in two minutes: today's way until the next room */
};

/* what portMarioHostSay made of a message */
enum {
    PORT_MARIO_SAY_TAKEN,
    PORT_MARIO_SAY_OLD,    /* another epoch, an older or repeated one, or nobody asked */
    PORT_MARIO_SAY_BROKEN, /* numbers no game has */
    PORT_MARIO_SAY_FAST,   /* farther than he can have gone */
    PORT_MARIO_SAY_HIGH,   /* higher than he can have jumped, or flying */
    PORT_MARIO_SAY_AHEAD,  /* more controller frames than the time allows */
    PORT_MARIO_SAY_APART,  /* the first of an epoch, not where he was given back */
    PORT_MARIO_SAY_COUNT
};

/* why the host's place won (PortMarioHost.lostTo), for the log and the recorder */
enum {
    PORT_MARIO_LOST_NONE,
    PORT_MARIO_LOST_LIES,   /* a run of places nobody can reach */
    PORT_MARIO_LOST_AIR,    /* never came down */
    PORT_MARIO_LOST_TRUST,  /* too far, or too often */
    PORT_MARIO_LOST_FLOOR,  /* no such floor in the host's room, or a moving one */
    PORT_MARIO_LOST_GROUND, /* no way there on foot or by a jump */
    PORT_MARIO_LOST_WALL,
    PORT_MARIO_LOST_SLIDE   /* on the way there */
};

#define PORT_MARIO_PATH 64
#define PORT_MARIO_PADS 128
#define PORT_MARIO_WINS 6

typedef struct PortMarioStep {
    uint32_t ms, pad, seen;
    PortMarioPlace at;
} PortMarioStep;

typedef struct PortMarioTask {
    uint8_t seq, kind;
    uint32_t pad, what;
} PortMarioTask;

typedef struct PortMarioHost {
    int state, why;
    uint32_t epoch, room;
    int run, groups;
    float rise, air, hover;
    uint32_t awaitAt;
    int noShow; /* gave him back and heard nothing, times in a row */
    /* the guest's path under this epoch, oldest first */
    PortMarioStep path[PORT_MARIO_PATH];
    int paths;
    float baseY, bank; /* the last checked ground's height; units he may be ahead of a run */
    uint32_t basePad;
    float credit; /* controller frames the guest may still claim */
    uint32_t creditAt;
    int badRun;
    /* its controller frames */
    struct {
        uint32_t frame;
        int have;
        PortMarioPad rec;
    } pad[PORT_MARIO_PADS];
    uint32_t next, newest; /* the frame to play next; the newest known of */
    int padAny;
    PortMarioPad cur; /* as last played, its A as it came */
    int padWait, strip;
    int ranOn; /* steps made as the last one, since the frames due aren't here */
    uint16_t carry;   /* buttons pressed in frames dropped in a hurry */
    uint8_t mark;     /* ... and an emote or a pick */
    uint32_t pressTo; /* every press up to this frame has been told */
    PortMarioPlace mario; /* the host's, as the last frame had it */
    uint32_t jumped; /* the frame whose A was let through as a jump */
    int haveJumped;
    PortNetSmooth smooth;
    float msPad; /* the guest's ms a frame, measured */
    uint32_t heardAt, saidAt;
    int padOnly, padOnlyMs; /* its controller comes, for so long, and no place */
    int heard, silentMs; /* the silence that just ended (ms), until the two are together again */
    /* presses */
    PortMarioTask task[PORT_MARIO_PRESSES];
    int tasks, asked, askWait;
    uint8_t taken, dealt, dealtWhy;
    /* apart */
    int apart, oddAir, startWait;
    uint32_t togetherAt; /* when the two were last at one place: how far apart they can be by now */
    PortMarioPlace firm; /* the host's Mario's last place on a still floor */
    int haveFirm;
    float trust;
    uint32_t trustAt;
    float way[4][3];
    int ways, wayAt, slideFrames, slideBlocked;
    uint32_t winAt[PORT_MARIO_WINS];
    int wins, lose, lostTo;
    /* for the recorder and the log */
    unsigned hostWins, settles, holds, lateJumps, dropped, filled, letGo, skips, shuts, said[PORT_MARIO_SAY_COUNT];
    unsigned pulls;
    double pullSum;
    float pullMost, apartMost;
} PortMarioHost;

typedef struct PortMarioHostIn {
    uint32_t now, rttMs;
    int may;        /* a guest holds seat 1, both ends have the bit, a normal Mario, the room allowed, $TTYD_ONL_MARIO */
    int groups;     /* the groups both have on */
    int free;       /* the field, no battle, system level 0, both lock counts 0, no menu (not marioChkKey alone) */
    int why;        /* else why not (PORT_MARIO_WHY_*) */
    uint32_t room;  /* a number for this visit to this room */
    int run;        /* this game's run speed, percent, sprint included */
    float rise, air; /* his highest jump and the frames until he is down again (0: 46 and 34). The Moon, Luigi */
    float hover;    /* frames he can float after his highest, a unit down each (Peach's parasol), 0 none */
    int sameMs;     /* how long the guest may leave an unchanged place unsaid */
    PortMarioPlace mario;
} PortMarioHostIn;

enum { PORT_MARIO_MOVE_NONE, PORT_MARIO_MOVE_STEP, PORT_MARIO_MOVE_SLIDE };
enum {
    PORT_MARIO_PAD_TODAY, /* seat 1's controller the way it goes without this */
    PORT_MARIO_PAD_PLAY,  /* pad */
    PORT_MARIO_PAD_LETGO  /* nothing pressed, the stick in the middle */
};

typedef struct PortMarioHostOut {
    PortMarioWord word; /* PlayerMsg's tail (ms and at: the caller's own message has them) */
    int state;
    int move;     /* before marioMain: STEP: put him at to (checked against walls and edges); SLIDE: the same, and no
                     gravity, no walking and no touch of an enemy this frame */
    float to[3];
    int padKind;
    PortMarioPad pad;
    int skip;     /* 1: no controller frame of the guest's is due (its game is slower than this one). marioMain goes
                     the short way it has for noclip: display, partner, camera, its end; no buttons, no motion, no
                     movement, no timers of his. move still counts, and pad stays what the scripts and blocks see */
    float part;   /* 0 to 1: draw him this far from where he was before his last step to where he is now. The place
                     itself, and what is sent, stay as they are */
    int start;    /* PORT_MARIO_ACT_*: start this move with the game's own function, its press was lost */
    /* a press for the host's game to do now; answer with portMarioHostAnswer (this frame or a later one) */
    int ask;
    uint32_t askWhat;
    PortMarioPlace askAt; /* where the guest stood */
    int hostWon, guestWon; /* this frame, for the recorder */
} PortMarioHostOut;

/* another player in seat 1, a new session: everything forgotten, a new epoch */
void portMarioHostReset(PortMarioHost* h);
/* as they come. rec[i] is frame - i */
void portMarioHostPad(PortMarioHost* h, uint32_t now, uint32_t frame, const PortMarioPad* rec, int n);
int portMarioHostSay(PortMarioHost* h, uint32_t now, const PortMarioWorld* world, const PortMarioSay* say);
/* each game frame, before marioMain */
void portMarioHostFrame(PortMarioHost* h, const PortMarioHostIn* in, const PortMarioWorld* world, PortMarioHostOut* out);
void portMarioHostAnswer(PortMarioHost* h, int why);
/* a talk asked for: is that NPC near enough, where it is or where the guest saw it? (reach: the game's own) */
int portMarioTalkFits(const PortMarioPlace* guest, const float npc[3], const float npcSeen[3], float reach);

/* ---- enemies judged where the guest saw them: port/seen_past.h, for every seat ---- */

/* the moment (the host's clock) the guest drew the enemies at when its Mario was where the host has him now, 0 when it
   isn't said or the guest doesn't lead */
uint32_t portMarioHostSeen(const PortMarioHost* h);

#ifdef __cplusplus
}
#endif
#endif
