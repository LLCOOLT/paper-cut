#ifndef PORT_KEEP_STR_H
#define PORT_KEEP_STR_H
/* Strings the game keeps by pointer (port/src/common/keep_str_pc.c).
 *
 * Some of the game's functions keep the name they are given as a pointer, not a copy: a pose's name
 * (partyChgPose, partyChgPaper, marioChgPose and its kin, Peach's), the next room's map and entrance
 * (seqSetSeq, read at the next sequence's start), a help box's message tag and title (winMsgEntry, read at
 * every draw). On the GameCube every caller handed them a string that lasts (a literal, a table). The port's
 * own callers may not: a copy on the stack, a buffer written again later, a network message. Those functions
 * hand the name to portKeepStr first: one lasting copy per text ever seen, the same pointer for the same text,
 * never freed or written again. NULL stays NULL. */
#ifdef __cplusplus
extern "C" {
#endif

const char* portKeepStr(const char* s);

#ifdef __cplusplus
}
#endif
#endif
