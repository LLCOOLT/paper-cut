#ifndef PORT_SCENE_TEXT_H
#define PORT_SCENE_TEXT_H

/* A scene's text as one game sends it to the players who see the scene with it (statesync_battle_pc.c SceneText's
 * direct): a message's name, looked up there in the same release's texts, or the text itself. A text itself comes with
 * whose it is: only Paper Cut's own (port/port_text.h) is broken into lines that fit the bubble as the window opens
 * (src/driver/msgdrv.c portMsgPageGuard), and the letters alone don't tell. Without it such a line fitted the bubble in
 * the game that said it and ran out of it on the other players' screens. (A game before this sends 1 for any text
 * itself, and reads any but 0 as one.) */
#include <string.h>

#include "port/port_text.h"

#define PORT_SCENE_TEXT_NAME 0 /* a message's name */
#define PORT_SCENE_TEXT_SELF 1 /* the text itself */
#define PORT_SCENE_TEXT_OURS 2 /* (with SELF) Paper Cut's own */

/* the sender: tag the message's name, "DIRECT" or NULL (text itself) */
static inline unsigned char portSceneTextKind(const char* tag, const char* text) {
    if (tag != NULL && strcmp(tag, "DIRECT") != 0) {
        return PORT_SCENE_TEXT_NAME;
    }
    return (unsigned char)(PORT_SCENE_TEXT_SELF | (portTextIsOwn(text) ? PORT_SCENE_TEXT_OURS : 0));
}

/* the receiver: text, where it will be shown from, marked as it was where it came from */
static inline const char* portSceneTextTaken(unsigned char kind, const char* text) {
    return (kind & PORT_SCENE_TEXT_OURS) != 0 ? portTextOwn(text) : text;
}

#endif
