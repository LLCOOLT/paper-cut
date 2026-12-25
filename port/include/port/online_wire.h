#ifndef PORT_ONLINE_WIRE_H
#define PORT_ONLINE_WIRE_H

/* What crosses between the games since 0.7.1 (docs/STATE_SYNC.md "The abilities"). Protocol 14, which 0.7.0 (13) doesn't
 * play with. Each of these goes only to a game that said it takes it (Hello.abil, ssNetAbil): a part may be off there. The layouts are
 * settled here once; a part that isn't built yet leaves its message unanswered. Fixed-width fields only, every value
 * checked as it comes. */

#include "port/statesync.h"

/* SS_MSG_SEEN: the clock (PlayerMsg.ms) of the newest place this game holds of each player, by number - 1 (0 none) */
typedef struct SeenMsg {
    uint32_t ms[SS_PLAYERS];
} SeenMsg;
WIRE_SIZE(SeenMsg, 16);

/* SS_MSG_PLACE: a PLAYER message (612 bytes) or an OWN one (100) that differs from an earlier one, the one made `back` ms
   before it, by places, who stands and clocks alone: these 12 bytes, 4 floats (x, y, z, direction) of the character and the
   byte that says how long it has stood there (PlayerMsg.stands), as much for each PLACE_* of `has`, and the
   controller's frame (u32) with PLACE_PAD. A game that doesn't hold that earlier one lets it go */
typedef struct PlaceHead {
    uint32_t ms;
    uint16_t back, roomFrames; /* since the earlier one */
    uint8_t of;                /* PLACE_OF_PLAYER, PLACE_OF_OWN */
    uint8_t has;
    int16_t face;              /* OwnMsg.face */
} PlaceHead;
WIRE_SIZE(PlaceHead, 12);
enum { PLACE_OF_PLAYER, PLACE_OF_OWN };
enum { PLACE_PARTNER = 1, PLACE_LUIGI = 2, PLACE_HELPER = 4 /* and 8 */, PLACE_PAD = 16, PLACE_ALL = 31 };
#define PLACE_BODY 17
#define PLACE_MOST (12 + 5 * PLACE_BODY + 4)

/* where a place says who stands, for the line, which lets such a one through at once (portLineStops): bytes of PlayerMsg
   (statesync_pc.c) and OwnMsg (statesync_coop_pc.inc), checked there */
#define PLAYER_HAS_PARTNER 27
#define PLAYER_STANDS 257 /* the player's, the partner's, Luigi's; hasLuigi before it */
#define PLAYER_HAS_HELPER 345
#define PLAYER_STANDS_HELPER 518
#define OWN_STANDS 92

/* SS_MSG_PAD (statesync_coop_pc.inc PadMsg) to a game with SS_ABIL_SEEN: its two spare bytes, 0 from 0.7.0, which never
   reads them, say how many button changes there were up to its newest frame (u16, 1 to 65535 and round again:
   port/online_line.h) */

/* SS_MSG_MARIO: a guest in Mario's seat, its own Mario, to the host */
typedef struct MarioMsg {
    uint32_t ms;       /* the guest's clock */
    uint32_t epoch;    /* the host's PlayerMsg.marioEpoch as last taken */
    uint32_t padFrame; /* the controller frame (PadMsg.frame) this place comes after */
    uint32_t seen;     /* the host's clock its screen draws the enemies at (ssDrawnMoment), 0 not known */
    float x, y, z;
    int16_t vy, speed; /* hundredths of a unit a frame */
    int16_t dir, face; /* tenths of a degree; face biased as OwnMsg.face, 0 not said */
    uint8_t motion;    /* currMotionId */
    uint8_t sub;       /* currSubMotionId's low byte */
    uint16_t flags;    /* MARIO_* below */
    uint32_t ground;   /* a hash of the name of what it stands on, 0 none */
    float rx, ry, rz;  /* its place in that floor's own frame (moving floors, later) */
    struct {
        uint8_t seq, kind; /* MARIO_ACT_* */
        uint16_t frame;    /* the controller frame's low bits */
        uint32_t target;   /* a hash of the NPC's or object's name, 0 none */
    } act[2];              /* the last two presses that mean something, in every message until the host's word */
    uint32_t spare[2];     /* 0 */
} MarioMsg;
WIRE_SIZE(MarioMsg, 80);
enum {
    MARIO_LEADS = 1, MARIO_GROUND = 2, MARIO_JUMPS = 4, MARIO_FALLS = 8, MARIO_PAPER = 16, MARIO_TUBE = 32,
    MARIO_AT_EXIT = 64, MARIO_WAITS = 128, MARIO_FLAGS_ALL = 255
};
enum {
    MARIO_ACT_NONE, MARIO_ACT_JUMP, MARIO_ACT_TALK, MARIO_ACT_CHECK, MARIO_ACT_HAMMER, MARIO_ACT_SPIN_HAMMER,
    MARIO_ACT_PAPER, MARIO_ACT_TUBE, MARIO_ACT_PLANE, MARIO_ACT_BOAT, MARIO_ACT_PARTNER, MARIO_ACT_SPIN_DASH,
    MARIO_ACT_COUNT
};
/* the groups of moves (PlayerMsg.marioGroups) */
enum { MARIO_G_WALK = 1, MARIO_G_STRIKE = 2, MARIO_G_PAPER = 4, MARIO_G_CRAFT = 8, MARIO_G_REWIND = 16, MARIO_G_ALL = 31 };
/* in the same field: how the host's Mario moves, whoever each screen draws him as: Luigi's higher jump, Peach's
   parasol, the Moon's gravity everywhere */
enum { MARIO_M_HIGH_JUMP = 32, MARIO_M_PARASOL = 64, MARIO_M_MOON = 128, MARIO_M_ALL = 224 };

/* after the last entry of a room's enemy and object lists (SS_MSG_NPCS, SS_MSG_MOBJS): 0.7.0 checks only that a list
   is long enough, so a whole list may carry it to anyone; one in parts goes only to SS_ABIL_PARTS */
typedef struct ListTail {
    uint32_t ms;   /* the owner's clock as it made the list */
    uint16_t list; /* the list's number, counting up (each kind its own) */
    uint8_t part, parts; /* 0 of 1: a whole list */
} ListTail;
WIRE_SIZE(ListTail, 8);
#define SS_LIST_PARTS 8 /* at most: 64 entries, 9 a part */

/* SS_R_PIECE: a long reliable message in pieces, in order on the same line; joined in the link layer */
typedef struct PieceHead {
    uint32_t id; /* the whole message's, counting up */
    uint16_t piece, count;
    uint8_t type; /* the whole message's own */
    uint8_t spare[3];
} PieceHead;
WIRE_SIZE(PieceHead, 12);
#define SS_PIECE_MAX 1100         /* bytes after the head; every piece but the last is full */
#define SS_WHOLE_MAX (64u << 10)  /* a joined message at most */

/* SS_R_ROOM_GO: a guest asks to go alone; SS_R_ROOM_OK: the host's answer */
typedef struct RoomGoMsg {
    uint32_t ask;
    char map[16];
    char entrance[32];
    uint32_t rev; /* the world revision its mirror holds */
} RoomGoMsg;
WIRE_SIZE(RoomGoMsg, 56);
typedef struct RoomOkMsg {
    uint32_t ask;
    uint32_t rev;   /* the host's revision as it answered: loading starts once the mirror has it */
    uint32_t grant; /* names this visit: each of its bundles carries it; 0 with a no */
    uint8_t why;    /* 0 yes, else why not (ROOM_NO_*) */
    uint8_t spare[3];
    int64_t playTime; /* the host's file's play time now (gp->retraceLocalTime's ticks, not the clock on the wall): the
                         marks a lone guest's scripts take from it (Zess's lens, Frankly's reading) are the host's file's */
} RoomOkMsg;
WIRE_SIZE(RoomOkMsg, 24);
enum {
    ROOM_YES, ROOM_NO_SHUT, ROOM_NO_TAKEN, ROOM_NO_STORY, ROOM_NO_SCENE, ROOM_NO_BATTLE, ROOM_NO_WAITING, ROOM_NO_AREA,
    ROOM_NO_RULE, ROOM_NO_VERSION, ROOM_NO_COUNT
};

/* SS_R_TX: a lone guest's changes, counted once: this head, then `changes` TxChange */
typedef struct TxHead {
    uint64_t who;     /* the guest's name for this (ssNetCountName): what "done up to" is kept by */
    uint32_t bundle;  /* 1, 2, 3... in that session */
    uint32_t grant;
    int32_t story;    /* the story's step the room was made at (with a seed, its chapter's) */
    uint16_t changes;
    uint16_t flags;   /* TX_RESTART: numbered on from the host's word after a refusal */
} TxHead;
WIRE_SIZE(TxHead, 24);
#define TX_RESTART 1
/* one change, or (op | TX_EXPECT, before and after the same) a value that must still be so, changing nothing. The host
   takes a bundle whole or not at all. A flag, a word, a shelf: only when the host's is `before`. Counts (items, coins,
   Star Pieces, Shine Sprites, Star Points) and shop points going up: the difference is added to the host's; shop points
   going down (the 300-point prize): only from `before` */
typedef struct TxChange {
    uint8_t op;   /* TX_* */
    uint8_t list; /* TX_ITEM: the list; TX_PARTY: the partner (0-7); TX_LEVEL: the pick (0 HP, 1 FP, 2 BP);
                     TX_STOCK: the shop's table (STOCK_*); else 0 */
    uint16_t index;
    int32_t before, after;
} TxChange;
WIRE_SIZE(TxChange, 12);
#define TX_CHANGES_MAX 512
enum {
    TX_GSWF = 1, /* a flag: index the bit, 0 or 1 (flags are cleared too) */
    TX_GSW,      /* a word: index, 0-255 */
    TX_LSWF,     /* the area's */
    TX_LSW,
    TX_ITEM,     /* index the item, how many */
    TX_COINS, TX_STAR_PIECES, TX_SHINES,
    TX_POINTS,   /* Star Points */
    TX_LEVEL,
    TX_PARTY,    /* index 0 its flags, 1 HP level, 2 attack, 3 tech */
    TX_STAT,     /* index 0 rank, 1 jump, 2 hammer, 3 star powers */
    TX_SHOP_POINTS, /* the item shops' */
    TX_SHOP_GIFT,   /* index the reward flag's bit */
    TX_GSW_ADD,     /* a word that counts (inn stays): index; before 0, after how many more */
    TX_STOCK,       /* a badge shop's shelves: index the byte of its table (four badges, 2 bits each, as BadgeShopWork) */
    TX_COUNT,       /* (more kinds go here: an older host answers one it doesn't know with DONE_NO_KIND) */
    TX_EXPECT = 0x80
};
/* the badge shops' tables, in BadgeShopWork's order: Lovely Howz, its bargains, Dazzle, Charlieton, the Parlor */
enum { STOCK_HOWZ, STOCK_BARGAIN, STOCK_DAZZLE, STOCK_CHARLIETON, STOCK_PARLOR, STOCK_TABLES };
#define STOCK_SMALL 25 /* the first three's bytes */
#define STOCK_LARGE 85 /* the last two's */

/* SS_R_SHOP: the host's shops, to each guest that may split up: whole at its session's start, on any change, and always
   before an SS_R_ROOM_OK that says yes. Beside the world: not in its hash, never written into a game playing together */
typedef struct ShopMsg {
    uint32_t rev;         /* the world's revision as it was sent */
    int16_t points;       /* the item shops' points, 0-300 */
    uint16_t gifts;       /* the prizes taken, by bit */
    uint8_t small[3][STOCK_SMALL]; /* STOCK_HOWZ to STOCK_DAZZLE */
    uint8_t large[2][STOCK_LARGE]; /* STOCK_CHARLIETON, STOCK_PARLOR */
    uint8_t spare[3];
    int32_t bargain[5];   /* the badges Lovely Howz sells for less, 0 none */
    int32_t bargainNum;
    int32_t reserved;     /* 0 */
    uint16_t restock;     /* bit 0: new stock at the next visit */
    uint16_t spare2;
} ShopMsg;
WIRE_SIZE(ShopMsg, 288);

/* what the host has counted of a player's bundles: with the world (statesync_world_pc.inc's W_DONE, and after the
   whole world), so a guest who takes the room over knows it too. By session, never by player number; and by the
   session's name for this (ssNetCountName), never its id: everyone reads the table, and an id takes that player's place */
typedef struct WorldDone {
    uint64_t who;
    uint32_t upTo;
    uint8_t refused; /* 1: the bundle after upTo was refused, and every later one until the guest starts again */
    uint8_t why;     /* refused: DONE_NO_*, else 0; one a later game added is read as DONE_NO_VALUE */
    uint8_t spare[2];
} WorldDone;
WIRE_SIZE(WorldDone, 16);
enum {
    DONE_OK,
    DONE_NO_TAKEN, /* the item, flag or prize was taken meanwhile */
    DONE_NO_COINS, /* not enough coins (or pieces, or of an item) left */
    DONE_NO_STOCK, /* sold out */
    DONE_NO_ROOM,  /* the bag is full */
    DONE_NO_STORY, /* the story moved on */
    DONE_NO_VALUE, /* another value isn't what it was, or no game has it */
    DONE_NO_KIND,  /* a kind of change this host doesn't know */
    DONE_NO_COUNT
};
#define WORLD_DONE_MAX 8

/* SS_R_CALL: a call between players; a guest's for another guest goes to the host, which sends it on as its own
   message with `from` as it knows it */
typedef struct CallMsg {
    uint8_t kind;   /* CALL_* */
    uint8_t from, to; /* player numbers; to 0: everyone */
    uint8_t answer; /* CALL_ANSWER: 1 coming, 2 later, 3 can't */
    uint32_t id;    /* the caller's number for it; an answer names it */
    char map[16];
    float x, y, z;
    uint8_t why;    /* what it's about (CALL_WHY_*); one a later game added is read as CALL_WHY_NONE */
    uint8_t spare[3];
} CallMsg;
WIRE_SIZE(CallMsg, 40);
enum {
    CALL_WHY_NONE,
    CALL_WHY_STORY, /* the story isn't done here yet */
    CALL_WHY_HOST,  /* this is for the host to do */
    CALL_WHY_RIDE,  /* a ride leaves from here */
    CALL_WHY_SHUT,  /* the room is shut for one alone */
    CALL_WHY_BUSY,  /* an answer: in a battle, a scene or a menu */
    CALL_WHY_COUNT
};
enum { CALL_COME = 1, CALL_EVERYONE, CALL_GO_TO, CALL_ANSWER, CALL_COUNT };

#endif
