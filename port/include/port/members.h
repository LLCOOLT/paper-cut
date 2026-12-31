#pragma once
/* Standalone members (PM64 partners and Pixls as party members of their own).
 *
 * Member IDs (a port namespace, not PartyId):
 *   0       PORT_MEMBER_NONE
 *   1..7    TTYD partners (same as PartyId)
 *   8..15   Paper Mario 64 partners (1..8 -> 8..15)
 *   16..28  Super Paper Mario Pixls (1..13 -> 16..28)
 *   29..34  Luigi's partners (port/superluigi.h's PORT_SL_FRIEND_* 1..6 -> 29..34: Blooey, Jerry, Torque, Hayzee,
 *           Screamy, Patty), on engines 1, 3, 2, 5, 6, 4
 *
 * The worn word per engine (GSW PM64 2012..2018): 0 the engine itself, 1..8 a PM64 partner, 9..21 a Pixl (8 + i),
 * 22..27 a Luigi's partner (21 + friend).
 *
 * Every member runs on its TTYD engine (PartyId 1..7) underneath so story scripts
 * and partner gates work by construction, while keeping its own joined bit, rank,
 * HP/maxHP record, battle unit setup, move list, and menu identity. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct BattleUnitSetup;
struct BattleWeapon;

enum {
    PORT_MEMBER_NONE = 0,
    PORT_MEMBER_PM64_FIRST = 8,
    PORT_MEMBER_PIXL_FIRST = 16,
    PORT_MEMBER_LUIGI_FIRST = 29, /* (also the Pixls' end: loop Pixls to < PORT_MEMBER_LUIGI_FIRST) */
    PORT_MEMBER_COUNT = 35,
};

int portMemberOfPm64(int p);
int portMemberPm64(int m);
int portMemberOfPixl(int i);
int portMemberPixl(int m);
int portMemberOfLuigi(int friendId); /* 1..6 -> 29..34, else 0 */
int portMemberLuigi(int m);          /* 29..34 -> 1..6, else 0 */
int portMemberEngine(int m);

/* Is this friend with Mario now? One question for all of them (the game's seven, Paper Mario 64's, the Pixls, Luigi's),
 * and only portMemberAvailable answers it: what a list shows and what a pick takes is this, everywhere. It asks a mode's
 * lend first (portMembersLend) and the file only when nothing is lent.
 *   portMemberAvailable(m): he can be listed and picked: joined, his place there (or he needs none), his game on.
 *   portMemberJoined(m):    its first half, for a list that shows one who can't come now greyed with the reason (the
 *                           Party tab) and for ranks and HP: in the party, by the lend or the file.
 *   portPm64PartnerAvailable, portSpmPixlAvailable: portMemberAvailable by their game's number; with nothing lent also
 *                           one whose joining the next free moment marks (his boss just beaten).
 *   portMemberFileJoined(m): something else: met on the FILE (his joining marked in it), whatever a mode lends. So are
 *                           portPm64PartnerMet and portSpmPixlMet. Never for a list or a pick.
 * tools/port/friend_question_lint.py finds a new caller of the file's own marks. */
int portMemberJoined(int m);
int portMemberFileJoined(int m);
void portMemberSetJoined(int m); /* (on the file, and with a mode's lend too while one runs) */
int portMemberAvailable(int m);
/* 1 while Doopliss has Mario's name and party and Mario is in Twilight Town, its trail or the steeple: nobody comes
 * without his place's partner then (one of Luigi's, a randomizer's find): the scenes and the second fight there go by
 * Mario being alone, or with Vivian */
int portMembersTaken(void);
int portMemberEngineUsable(int engine);
int portMemberStandIn(int engine);
void portMemberPartyJoined(int engine);
const char* portMemberUnavailableReason(int m);

int portMemberRank(int m);
void portMemberSetRank(int m, int rank);
void portMemberRaiseRankFlags(int m, int rank);

int portMemberWorn(int engine);
/* Each game's partners on its own page only: while on (the Start menu's Party tab, its Thousand-Year Door page), every
 * TTYD place reads as its own partner (portMemberWorn: the engine; no Paper Mario 64 partner or Pixl worn there),
 * whoever is out in the field. Returns the state before (callers put it back). */
int portMemberOwnLooks(int on);
int portMemberOwnLooksOn(void);
void portMemberWear(int m);
/* a look put on the partner out in the field: it goes and comes back in it (members_pc.c). Before/After around a
 * worn word's write (portMemberWear, portPm64PartnerWear); Wanted: the switch asked for on current (gameplus_pc.c's
 * portQuickSwapPoll); Held: its old look's party slot and look (-1 itself) while it goes (second_player_pc.c's
 * lookFrame), 0 none; Done: it comes back (win_main.c 102) */
int portMemberRelookBefore(int engine);
void portMemberRelookAfter(int engine, int before);
int portMemberRelookWanted(int current);
int portMemberRelookHeld(int* slot);
void portMemberRelookDone(void);
int portMemberOut(void);
void portMemberWornGet(unsigned char out[8]);
void portMemberWornSet(const unsigned char in[8]);
/* Whose friends stand in the places now, as this game would fight with them (PORT_MEMBERS_*, always told): a worn code
 * alone says less, the file keeps it with its game off or not linked, and Ms. Mowz's place can be a Pixl's with none.
 * Another player's game can only build the battle with those games linked too (statesync_battle_pc.c manifestBad).
 * Luigi's partners need no other game. */
enum { PORT_MEMBERS_PM64 = 1, PORT_MEMBERS_SPM = 2, PORT_MEMBERS_TOLD = 0x80 };
unsigned portMembersGamesWorn(void);
int portMembersGameOf(int m); /* the game member m is from (PORT_MEMBERS_PM64 or _SPM), 0 this one */

int portMemberMaxHp(int m, int rank);
void portMemberHp(int m, int* hp, int* maxHp);
int portMemberDefense(int m);
void portMemberRegisterStats(int m, const short hp[3], int defense);
void portMemberRegisterUnit(int m, const struct BattleUnitSetup* setup);
const struct BattleUnitSetup* portMemberUnitSetup(int m);
/* the member a battle unit in host's place is (kindParams: the unit's own, BattleUnit.kindParams): a member whose own
 * unit it was spawned from, else the host when the member worn there now has a unit of its own and this is not it
 * (worn since the unit came on: its moves are still its own kind's), else portMemberWorn(host) (a Pixl, on the host's
 * own unit). The battle's menu and the auto battle's computer list the moves of this one: by portMemberWorn alone,
 * Goombario's unit was given Goombella's TTYD moves (Rally Wink) when the two disagreed */
int portMemberOfUnit(int host, const void* kindParams);
struct BattleUnit;
/* battle_unit_event.c (BattleRunHitEventDirect, TARGET_PC): unit is hit while its own move runs, and the hit ends the
 * move's script (a counter, a Superguard, something falling on it): the end that sets it upright, at its size, in its
 * place on the sprite never runs. A Paper Mario 64 partner's, a Pixl's or a Luigi's partner's unit is set back to how
 * it waits, before the hurt plays (partner_move_cut_pc.c); the game's own partners as the game has them */
void portPartnerMoveCut(struct BattleUnit* unit);
/* a script's: waits while an added partner's move or a Bros. Attack is still under way (they can have several last hits,
 * each of which starts the target's hurt over, and with it a scene played in it); no wait in the game's own attacks */
struct EventEntry;
int portAddedAttackWait(struct EventEntry* event, int isFirstCall);
/* battle_seq.c: unit's act starts (its attack event made): how every other unit stands is kept for a cut */
void portPartnerMoveBegin(struct BattleUnit* unit);

typedef int (*PortMemberMovesFn)(int m, int rank, struct BattleWeapon** out, const char** names, int max);
void portMemberRegisterMoves(int firstMember, int lastMember, PortMemberMovesFn fn);
int portMemberMoves(int m, int rank, struct BattleWeapon** out, const char** names, int max);
/* the menu's name for a PM64 partner's or a Pixl's move w (its weapon's name is a tag with no text: "pm64_mv_3_0");
   NULL: not one of theirs */
const char* portMemberMoveShownName(const struct BattleWeapon* w);

const char* portMemberName(int m);
/* m's name (8..28) as a message tag its battle unit carries (the game prints a unit's name through msgSearch), its
 * text set to portMemberName(m) again on each call (headless: the name itself) */
const char* portMemberNameTag(int m);
const char* portMemberGameName(int m);
/* The name a battle unit's target box, speech and order list show: a standalone member's own (its kind's name tag:
 * pc_member_name_N, sl_name_*), not the TTYD partner's part name or the given Yoshi name its engine slot holds.
 * kindTag: kindParams->name; partTag: the part's partName; isYoshi: the unit is on Yoshi's engine */
const char* portUnitShownName(const char* kindTag, const char* partTag, int isYoshi);
const char* portUnitShownNameQuiet(const char* kindTag, const char* partTag, int isYoshi); /* (no log line) */

void portMemberCanonical(int ttydRecords);
void portMemberSceneHold(int engine);
int portMemberSceneHeld(int engine);
/* who stands in engine's place picked by the player: the scene hold ends as soon as Mario is free (portMemberWear's
   and portPm64PartnerWear's) */
void portMemberPicked(int engine);
/* the scene hold as it is kept with a save state (port/savestate.h: it lives outside the state) */
typedef struct PortSceneHold {
    int engine; /* the place held as its own partner, 0 none */
    int picked; /* who stands there picked meanwhile */
    int field;  /* Mario free when the field last ran */
    int over;   /* free since the hold began: its scene is over */
    char room[16];
} PortSceneHold;
void portMemberSceneHoldGet(PortSceneHold* out);
void portMemberSceneHoldSet(const PortSceneHold* in);
void portMemberSceneHoldStateLoaded(void); /* a state loaded: the hold goes, unless its scene plays in the state */
void portMemberFrame(void);
/* GitHub #149 (rank_mend_pc.c): once a file, Shine Sprites paid Merlon for ranks the seven don't hold given back;
   CALL(portEvtMerlonPartner, party, LW(n)) in Merlon's list: the partner ranked shown, not a friend worn there */
void portMemberMendFrame(void);
void portMemberMendNow(void); /* (at once, whoever has the controls: before two files are joined online) */
struct EventEntry;
int portEvtMerlonPartner(struct EventEntry* event, int isFirstCall);
void portMemberMigrate(void);
/* a save loaded from a file (portPracticeFileLoaded): its migration from 0.6.0 may keep the default Pixls it showed */
void portMemberFileLoaded(void);

/* mario_pouch.c hook: returns 1 if engine currently holds a non-TTYD member and writes its baseMaxHP */
int portMemberHookMaxHp(int engine, int* outBaseMaxHp);

/* A mode that lends Mario a pouch (the roguelike, the boss modes, versus, the Pit of 1000 ...) lends the partners with
 * it. The pouch holds only the seven places: each member's own rank, its HP while put away and who is worn on each
 * place are save words, so without this the file's came into the run (a friend drawn in a roguelike run stood at the
 * rank the finished file gave him, with all his moves) and the run's went back into the file.
 *   portMembersLend(who, kind): before the pouch is copied or changed. The file's words are kept.
 *     PORT_LEND_PLACES  the pouch is the mode's own: a member's rank and HP are its place's in that pouch (everyone on
 *                       a place shares them), the save words are neither read for a rank nor written, only partners
 *                       in that pouch can come (none of Luigi's without his place's partner), Legend rank is off;
 *     PORT_LEND_OWN     the pouch is a copy of the file's: every member as he is on the file (a run continued: as he was
 *                       in it), whatever changes put back.
 *   portMembersReturn(who): right after the file's pouch is back, before anything syncs. Nothing if not lent. Who was out
 *                       with Mario at the lend is out again (port/walkers.h): the last fighter of a mode's battle stayed.
 * A co-op guest's save words are the host's world's: only the reading changes there, nothing is put back. */
enum { PORT_LEND_PLACES = 1, PORT_LEND_OWN = 2 };
void portMembersLend(const char* who, int kind);
void portMembersReturn(const char* who);
int portMembersLent(void);       /* PORT_LEND_PLACES or PORT_LEND_OWN now, 0 none */
int portMembersPlaceRanks(void); /* 1 while PORT_LEND_PLACES */
/* m is with Mario for this lend, met on the file or not (forgotten at its end) */
void portMemberLentJoin(int m);
/* The lend just made is a run whose partners are picked in it (the roguelike): nobody of the file's comes along, only
 * who portMemberLentJoin brings, and a friend picked for a place is there instead of its own partner (every friend met
 * on the file came with the first partner of his place: four from one pick) */
void portMembersLentDraft(void);
int portMemberDraftable(int m); /* a Pixl or a partner of Luigi's such a run may offer: met, on, his place free */
/* Another player's lend, followed here (a co-op guest of the host's run, his battle shared): everyone with Mario in his
 * game, worn or put away, and nobody else. A friend only drawn in his mode is in none of this game's words, and one put
 * away was in his Change Partner list and not in this one's.
 *   portMembersLentWith(): his game's word: 0 nothing lent, else its top bit and a bit a member from 8 on who can be
 *                                    picked there, and whether another holds Ms. Mowz's place;
 *   portMembersLentTake(worn, with): that word here with who is worn on each place there (portMemberWornGet's); with 0
 *                                    (not told): those worn join whoever is known */
unsigned portMembersLentWith(void);
void portMembersLentTake(const unsigned char worn[8], unsigned with);
/* The lend's own part of a run kept to continue: written after the run's own record in its file, which a run kept
 * before it doesn't have. PORT_LEND_PLACES: who came with the run (the rest is its pouch's); PORT_LEND_OWN: who was with
 * it, every rank, put-away HP and Legend mark as the run had them, and whether another held Ms. Mowz's place */
#define PORT_LENT_WORDS 70
#define PORT_LENT_FLAGS 172
typedef struct PortLentKeep {
    unsigned magic, size;
    int kind;
    unsigned char joined[8]; /* bit m % 8 of byte m / 8: member m; 27 on from his: he needs no place's partner */
    unsigned char words[PORT_LENT_WORDS];
    unsigned char flags[PORT_LENT_FLAGS];
    unsigned char standIn; /* Ms. Mowz's place: 2 another's who stands in for her, 1 hers, 0 not told */
    unsigned char pad;
} PortLentKeep;
void portMembersLentKeep(PortLentKeep* out);
/* a kept run's file (lent_run_file_pc.c): its own record, then that part. Read: 1 the whole record there; k NULL not
 * asked for, zeroes in a file without it */
int portLentRunWrite(const char* path, const void* record, size_t size, const PortLentKeep* k);
int portLentRunRead(const char* path, void* record, size_t size, PortLentKeep* k);
/* a kept run's pouch just put in: who was worn in it (portMemberWornGet's) and its kept part (NULL or zeroes: a run
 * kept before there was one. Each worn there owns his place's numbers, and has exactly their rank) */
void portMembersLentWear(const unsigned char worn[8], const PortLentKeep* keep);
/* the partner standing in place engine goes a rank up (at most Ultra), full HP: the pouch's numbers and, on a copy of
   the file's pouch, his own; the new rank */
int portMemberPlaceRankUp(int engine);
/* every member at rank, full HP, no Legend rank: a chapter's lent kit (the file's words are kept by the caller) */
void portMembersAllAtRank(int rank);

/* Super Blocks (0..15) and Ultra Stone flags */
int portMemberSuperBlockUsed(int idx);
void portMemberSetSuperBlockUsed(int idx);
int portMemberUltraStoneFound(void);
void portMemberSetUltraStoneFound(void);
/* 1: no Ultra Stone yet and a joined PM64 partner waits at Super for one (the Party page says so) */
int portMemberUltraStoneWanted(void);

/* Online shared battle: pack/apply 7 engines' worn member records (rank, hp, max: 21 bytes) */
void portMemberPackWornRecords(unsigned char out[21]);
void portMemberApplyWornRecords(const unsigned char in[21]);

/* A NAMED partner's own face: a partner picture (ICON_155 .. ICON_1B0, the lists' and the HUD's) drawn as that
 * partner's own, never the Paper Mario 64 partner, Pixl or Luigi's partner worn in her place (a chat's speaker, a
 * recap's cast, a sticker). The id is the port's (PORT_ICON_OWN_FACE_BASE ..): icondrv.c draws it in the game icon's
 * frame, portIconTexOverride with every worn look's override off. Other ids come back as they are. */
#define PORT_ICON_OWN_FACE_BASE 0x7900
#define PORT_ICON_OWN_FACE_COUNT 0x60
unsigned portIconOwnFace(unsigned gameIcon);
/* the game's icon an own-face id draws (the id itself when it is none) */
unsigned portIconOwnFaceGame(unsigned iconId);

#ifdef __cplusplus
}
#endif
