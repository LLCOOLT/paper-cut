#ifndef PORT_REMAKE_TALK_H
#define PORT_REMAKE_TALK_H
/* The remake's text voices (port/src/common/remake_talk_pc.c): with the remake's sounds on, each message speaks as the
 * remake's does: the speaker's own voice (a tribe's, a partner's, a battle unit's, or the one the text itself belongs
 * to), one blip a letter but none on a full stop, a letter's running sound, small talk's soft voice. msgdrv.c calls
 * these; each answers 0 where the game's own blip goes on (the sounds off, no copy linked, a guest partner's text).
 * TTYD_REMAKE_SND_TALK=0: as before, a blip by the speaker's model or the game's. Game thread */

#include <stddef.h>

struct MsgWinData;
struct MsgChar;

#ifdef __cplusplus
extern "C" {
#endif

/* a letter is printed (spaces and full stops too): 1 the remake's way was taken, whatever it plays */
int portRemakeTalkChar(struct MsgWinData* data, const struct MsgChar* letter);
/* the script's own label of the message it is about to print (evt_msg.c): the next window that opens is its */
void portRemakeTalkLabel(const char* label);
/* that window is there, its speaker known; more text for it (label NULL: a literal one) */
void portRemakeTalkOpened(struct MsgWinData* data);
void portRemakeTalkAdded(struct MsgWinData* data, const char* label);
/* the page waits or the text ends; the window closes */
void portRemakeTalkStop(struct MsgWinData* data);
void portRemakeTalkClosed(struct MsgWinData* data);

/* (remake_bridge_build_pc.c) the names the remake may have for a battle unit's kind, by its number, best first, a space
 * between them; 0 none */
int portRemakeBridgeUnitNames(int kind, char* out, size_t size);

#ifdef __cplusplus
}
#endif
#endif
