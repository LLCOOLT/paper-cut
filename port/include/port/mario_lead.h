#ifndef PORT_MARIO_LEAD_H
#define PORT_MARIO_LEAD_H
/* Online: a guest in Mario's seat whose own Mario moves at once (statesync_mario_pc.inc; the rules alone are in
 * port/mario_lead_core.h). What the game's own files ask. Off, alone, or on any other game: each answers "as always". */
#ifdef __cplusplus
extern "C" {
#endif
struct NpcEntry;

/* a guest, around marioMain: the co-op's own key lock is open only in between, and what this Mario touched is told to
   nobody after it (blocks, doors, switches and pickups are the host's) */
void portMarioLeadBegin(void);
void portMarioLeadEnd(void);
/* 1: a guest whose own Mario leads now */
int portMarioLeads(void);
/* around partyMain, inside marioMain: the lock closed again for this game's hidden party */
void portMarioLeadParty(int begin);
/* marioChgMot's question: 0 refused (a move the host's Mario makes first) */
int portMarioLeadMotionOk(int motion);
/* how he moves (his jump, his fall) is the host's Mario's while he leads, whoever this screen draws; else own */
enum { PORT_MARIO_LEAD_HIGH_JUMP = 32, PORT_MARIO_LEAD_PARASOL = 64, PORT_MARIO_LEAD_MOON = 128 };
int portMarioLeadMoves(int which, int own);
/* the most Peach's parasol holds her up after a jump's top, in frames, a unit down each */
#define PORT_PARASOL_FRAMES 105
/* the run speed of a leading Mario (the host's setting), else own */
float portMarioLeadRun(float own);
/* the direction the stick is turned by: the guest's camera for the host's Mario it plays, else own */
float portMarioLeadStickYaw(float own);
/* the host: 1 the guest's game is slower than this one, no step of Mario's is due this frame */
int portMarioLeadSkip(void);
/* the host: the NPC a guest's Mario talks to, asked for this frame, NULL none */
struct NpcEntry* portMarioLeadTalk(void);
/* the host, around Mario's own hit check: 0 nothing touches him this frame; the enemies where the guest saw them */
int portMarioLeadHitsBegin(void);
void portMarioLeadHitsEnd(struct NpcEntry* hit); /* (the enemy found, NULL none) */

#ifdef __cplusplus
}
#endif
#endif
