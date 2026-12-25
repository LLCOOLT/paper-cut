/* Hold to Spring Jump (Controls, "hold_spring", off): with the Ultra Boots, Mario standing, the jump button held
 * for a fifth of a second is the Spring Jump, with no stick to turn: the game's own steps (hold A, turn the
 * stick, let go) start from the same hold. A tap is the plain jump, as ever, only begun when the button is let go
 * (the setting is off by default for that: with it on, a standing jump waits for the button to come up). That jump
 * rises to a held jump's top: the game cuts a jump short once the button is up, and here it is up from the start, so
 * a standing jump was always the lowest one and a block or ledge that needs a full one out of reach.
 * The button is the game's A however it arrives (a controller's, a key, a mouse button or the touch jump control).
 * While the Spring Jump crouches, a held A charges it a level every CHARGE frames (the turns' own three levels);
 * turning the stick works as ever. Tests: "[jump] ..." lines with TTYD_JUMP_LOG=1. */
#include "port/settings.h"
#include "driver/npcdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "mario/mario_motion.h"
#include "mot/mot_jabara.h"
#include "system.h"
#include <dolphin/pad.h>
#include <stdio.h>

int portMarioAThing(void);                /* port/include/port/notes.h */
void portRulesJumpLog(const char* what);  /* port/include/port/rules.h */

#define HOLD_FRAMES 12 /* frames A is held before it is the Spring Jump */
#define CHARGE 20      /* frames of the crouch per level */

static int sPend;   /* frames the standing jump has waited (0 none) */
static int sAuto;   /* the Spring Jump under way began from a hold */
static int sCharge; /* its crouch's frames */
static int sTap;    /* a tap's jump is about to take off */
static int sFull;   /* the jump under way is a tap's: it rises as if A were held, to its top */

static int enabled(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("hold_spring", 0, 0, 1);
    }
    return *sOn;
}

/* mot_stay, where it would try the jump; newMot: the stay motion has just begun. 1: handled (waiting, the Spring
 * Jump or the jump begun), the stay motion is done for this frame */
int portHoldSpringStay(int newMot) {
    MarioWork* mario = marioGetPtr();
    sTap = 0;
    sFull = 0;
    if (newMot) {
        sPend = 0;
        sAuto = 0;
    }
    if (!enabled() || mario->characterId != 0 || !marioPriCheckJabara() ||
        (mario->flags & (MARIO_FLAG_IS_8_BIT | MARIO_FLAG_IS_CARRYING_BOBBERY | MARIO_FLAG_PAPER_MODE))) {
        sPend = 0;
        return 0;
    }
    if (sPend == 0) {
        /* a press that is a jump (not what marioChkJump leaves to A: an NPC, a sign, a pipe, a hinted block) */
        if (!(mario->buttonTrg & PAD_BUTTON_A) || portMarioAThing() || fbatNpcTalkCheck() != NULL ||
            mario->currMotionId == MARIO_MOTION_YOSHI) {
            return 0;
        }
        sPend = 1;
        return 1;
    }
    if (!(mario->buttonHold & PAD_BUTTON_A)) {
        char line[80];
        snprintf(line, sizeof(line), "a plain jump (a tap, begun as A comes up, %d frames after it)", sPend);
        portRulesJumpLog(line);
        sPend = 0;
        sTap = 1;
        marioChgMot(MARIO_MOTION_JUMP);
        return 1;
    }
    if (++sPend > HOLD_FRAMES) {
        sPend = 0;
        sAuto = 1;
        sCharge = 0;
        portRulesJumpLog("a Spring Jump from holding A");
        marioChgMot(MARIO_MOTION_JABARA);
    }
    return 1;
}

/* marioPreJump, every take-off: whether it is a tap's (the next one is not) */
void portHoldSpringTakeOff(void) {
    sFull = sTap && marioGetPtr()->currMotionId == MARIO_MOTION_JUMP;
    sTap = 0;
}

/* marioJump, where a button let go cuts the rise: 1 while a tap's jump rises (asked only there: nothing else takes
 * the button for held) */
int portHoldSpringFull(void) {
    return sFull && marioGetPtr()->currMotionId == MARIO_MOTION_JUMP;
}

/* mot_jabara's crouch, each frame: 1 when a hold has charged it one more level */
int portHoldSpringCharge(void) {
    MarioWork* mario = marioGetPtr();
    if (!sAuto) {
        return 0;
    }
    if (!(mario->buttonHold & PAD_BUTTON_A)) {
        sAuto = 0;
        return 0;
    }
    if (++sCharge >= CHARGE) {
        sCharge = 0;
        return 1;
    }
    return 0;
}
