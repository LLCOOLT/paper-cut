/* Who leaves footprints in a remake room's snow (port/include/port/remake_prints.h): Mario on his feet, Yoshi with him
 * on his back, and the partner out if it walks on feet (not Flurrie, who flies, nor Vivian, who has none). Left and
 * right in turn, a step apart, turned the way they go. None while standing, in the air, as paper, rolled up, as a
 * plane or on a spring jump. Cost a frame: two distances. */
#include "port/remake_prints.h"
#include "port/remake_toggle.h"
#include "port/bg_write.h"
#include "../../settings/hd/remake_3d_api/ground.h"
#include "../../settings/hd/remake_3d_api/prints.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/hitdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "party.h"
#include "system.h"

enum { FEET_A, FEET_B, FEET_C }; /* the three pairs of models, by the feet they suit: ours */
#define FLOOR_SNOW 0x100000      /* the GameCube's floors its own prints are left on (mario_kemuri.c) */

static Walker sWalkers[PRINTS_WALKERS];
static unsigned sFrame;

/* tests: each print and the way its walker went ($TTYD_REMAKE_FX_LOG=1), the toes' way worked out from its turn */
static void printLog(int walker) {
    static int log = -1;
    const Walker* w = &sWalkers[walker];
    const Print* p = &w->ring[(w->next + PRINTS_EACH - 1) % PRINTS_EACH];
    if (log < 0) {
        const char* e = getenv("TTYD_REMAKE_FX_LOG");
        log = e != NULL && e[0] == '1';
    }
    if (log) {
        const float x = -sinf(p->yaw), z = -cosf(p->yaw);
        printf("[remake3d] footprint: walker %d %s foot at %.0f %.0f %.0f, toes %s\n", walker, p->side ? "right" : "left",
               p->pos[0], p->pos[1], p->pos[2],
               fabsf(x) > fabsf(z) ? (x > 0.0f ? "right" : "left") : (z > 0.0f ? "near" : "far"));
        portLogFlushSoon();
    }
}

static int onSnow(HitEntry* floor) {
    return floor != NULL && (hitGetAttr(floor) & FLOOR_SNOW) != 0;
}

int portRemakePrintsHere(void) {
    return !gp->inBattle && !portRemakeLookHeld() && portRemake3dPrintsReady();
}

const Print* portRemakePrintsList(int walker, int* count, unsigned* frame) {
    *count = PRINTS_EACH;
    *frame = sFrame;
    return sWalkers[walker].ring;
}

void portRemakePrintsFrame(void) {
    static char room[16];
    MarioWork* m = marioGetPtr();
    PartyEntry* p = partyGetPtr(PARTY_SLOT_PARTY);
    const float unit = portRemake3dGroundUnit();
    int walks, kind = -1;
    if (strncmp(room, gp->currentMapName, sizeof room - 1) != 0) {
        strncpy(room, gp->currentMapName, sizeof room - 1);
        memset(sWalkers, 0, sizeof sWalkers);
    }
    if (m == NULL || !portRemakePrintsHere() || marioStGetSystemLevel() != 0) {
        return; /* (they wait with the game: no frame counted) */
    }
    sFrame++;
    walks = m->characterId == 0 && onSnow(m->hitobjStandOn) &&
            !(m->flags & (MARIO_FLAG_TUBE_MODE | MARIO_FLAG_PAPER_MODE)) &&
            !(m->dispFlags & MARIO_DISP_FLAG_HIDDEN) &&
            (m->currMotionId == MARIO_MOTION_WALK || m->currMotionId == MARIO_MOTION_DASH ||
             m->currMotionId == MARIO_MOTION_YOSHI);
    if (printWalk(&sWalkers[PRINTS_MARIO], walks, m->currMotionId == MARIO_MOTION_YOSHI ? FEET_B : FEET_A,
                  m->position.x, m->position.y, m->position.z, unit, sFrame)) {
        printLog(PRINTS_MARIO);
    }
    if (p != NULL && (p->flags & PARTY_FLAG_IS_ACTIVE)) {
        switch (p->currentMemberId) {
            case PARTY_MEMBER_GOOMBELLA:
            case PARTY_MEMBER_BOBBERY:
                kind = FEET_A;
                break;
            case PARTY_MEMBER_YOSHI:
                kind = m->currMotionId == MARIO_MOTION_YOSHI ? -1 : FEET_B; /* (under him: Mario's own above) */
                break;
            case PARTY_MEMBER_KOOPS:
            case PARTY_MEMBER_MS_MOWZ:
                kind = FEET_C;
                break;
            default:
                break;
        }
        if ((p->flags & (PARTY_FLAG_PAPER_MODE | PARTY_FLAG_IS_JUMPING | PARTY_FLAG_IS_FALLING |
                         PARTY_FLAG_IS_BEING_USED)) ||
            !onSnow(p->hitobjStandOn)) {
            kind = -1;
        }
        if (printWalk(&sWalkers[PRINTS_PARTNER], kind >= 0, kind, p->position.x, p->position.y, p->position.z, unit,
                      sFrame)) {
            printLog(PRINTS_PARTNER);
        }
    }
}
