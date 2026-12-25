/* Who bends the remake rooms' grass (port/include/port/remake_grass.h). The grass itself, its map and its fades:
 * port/settings/hd/remake_3d_grass.inc; a disc's `steps` are its steps, two frames each.
 *
 * Every size here that isn't the room's own record (portRemakeGrassReach) or the GameCube's own width is ours, and so
 * is every length of time. At most rgrs::Discs::kMax discs press at once; a frame costs the walk over the NPC list and,
 * every second frame, a few hundred texels a disc. */
#include "port/remake_grass.h"
#include "port/host_jobs.h"
#include "../../settings/hd/remake_3d_api/grass.h"
#include "../../settings/hd/remake_3d_api/ground.h"

#include <math.h>

#include "driver/npcdrv.h"
#include "manager/evtmgr.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "mario/mario_sbr.h"
#include "party.h"
#include "party/party_cloud.h"
#include "party/party_nokonoko.h"
#include "system.h"

/* one disc each: Mario 0, the two partner places, the gust, then the NPCs by their place in the list */
enum { WHO_MARIO, WHO_PARTY, WHO_GUST = WHO_PARTY + 2, WHO_NPC };
/* ours: how many steps a trail's disc presses on */
enum { SHELL_STEPS = 12, BLAST_STEPS = 10, HAMMER_STEPS = 5 };
#define HAMMER_REACH 15.0f /* ours, GameCube units */
#define SPIN_REACH 18.0f
#define SPIN_OUT 34.0f /* (about where the GameCube's own swing puts its dust) */
#define SPIN_EVERY 30.0f
#define BLAST_REACH 30.0f /* the GameCube's own hit test for the blast (npcdrv.c) */

static float sUnit;

static void disc(int who, float x, float y, float z, float reachGc, int steps) {
    portRemakeGrassDisc(who, x, y, z, reachGc / sUnit, steps);
}

void portRemakeGrassHammer(float x, float y, float z) {
    if (portRemakeGrassOn() && (sUnit = portRemake3dGroundUnit()) > 0.0f) {
        disc(-1, x, y, z, HAMMER_REACH, HAMMER_STEPS);
    }
}

static void marioDiscs(MarioWork* m) {
    static float spun;
    static int spinning;
    /* on the ground, or lying flat where a Spring Jump met the ceiling and dropped him */
    if (!(m->dispFlags & MARIO_DISP_FLAG_HIDDEN) &&
        (m->hitobjStandOn != NULL ||
         (m->currMotionId == MARIO_MOTION_JABARA && (m->flags & MARIO_FLAG_IS_TOUCHING_CEILING)))) {
        portRemakeGrassDisc(WHO_MARIO, m->position.x, m->position.y, m->position.z, portRemakeGrassReach(0), 1);
    }
    /* the spin hammer's head, all the way it went this frame */
    if (m->currMotionId == MARIO_MOTION_HAMMER_2 && m->currSubMotionId == 20) {
        if (spinning) {
            float d = spun;
            int k;
            const float to = m->displayDirection;
            const float step = to >= spun ? SPIN_EVERY : -SPIN_EVERY;
            for (k = 0; k < 12 && (step > 0.0f ? d + step <= to : d + step >= to); k++) {
                float x = m->position.x, z = m->position.z;
                d += step;
                movePos(&x, &z, SPIN_OUT, toMovedir(reviseAngle(d)));
                disc(-1, x, m->position.y, z, SPIN_REACH, HAMMER_STEPS);
            }
            spun = k == 12 ? to : d;
        } else {
            spinning = 1;
            spun = m->displayDirection;
        }
    } else {
        spinning = 0;
    }
}

static void partyDiscs(unsigned frame) {
    static Vec bombAt;
    static int bombWas;
    int i;
    for (i = 0; i < 2; i++) {
        PartyEntry* p = partyGetPtr(i);
        int member;
        if (p == NULL || !(p->flags & PARTY_FLAG_IS_ACTIVE)) {
            continue;
        }
        member = p->currentMemberId;
        if (p->hitobjStandOn != NULL && !(p->flags & PARTY_FLAG_PAPER_MODE)) {
            portRemakeGrassDisc(WHO_PARTY + i, p->position.x, p->position.y, p->position.z,
                                portRemakeGrassReach(member >= 1 && member <= 7 ? member : 0), 1);
        }
        if (i != PARTY_SLOT_PARTY) {
            continue;
        }
        if (member == PARTY_MEMBER_KOOPS) {
            const int st = nokonokoGetStatus(p);
            if (st >= 2 && st <= 5 && frame % 2 == 0) { /* (his shell is out and hits) */
                portRemakeGrassDisc(-1, p->position.x, p->position.y, p->position.z,
                                    portRemakeGrassReach(PARTY_MEMBER_KOOPS), SHELL_STEPS);
            }
        }
        if (member == PARTY_MEMBER_BOBBERY && !portFieldHostStateMasked(p)) {
            const int out = (p->flags & PARTY_FLAG_IS_BEING_USED) && p->useMotionId >= 60 && p->useMotionId <= 71;
            if (out && !bombWas) { /* (the frame he goes off; he flies up from the next) */
                disc(-1, bombAt.x, bombAt.y, bombAt.z, BLAST_REACH, BLAST_STEPS);
            }
            bombWas = out;
            bombAt = p->position;
        } else {
            bombWas = 0;
        }
    }
    {
        const float reach = cloudGetBreathDist();
        portRemakeGrassBlown(reach > 0.0f);
        if (reach > 0.0f) {
            PartyEntry* p = partyGetPtr(PARTY_SLOT_PARTY);
            float x = p->position.x, z = p->position.z;
            movePos(&x, &z, reach * 0.5f, cloudGetBreathDir());
            disc(WHO_GUST, x, p->position.y, z, reach * 0.5f, 1);
        }
    }
}

static void npcDiscs(void) {
    NpcWork* wp = npcGetWorkPtr();
    /* (ours: where the room has a record of its own for its grass, everyone walking about bends it) */
    const int all = portRemakeGrassOwn();
    int i;
    for (i = 0; wp != NULL && wp->entries != NULL && i < wp->total; i++) {
        const NpcEntry* n = &wp->entries[i];
        float reach = 0.0f;
        if ((n->flags & (NPC_FLAG_USED | NPC_FLAG_ACTIVE)) != (NPC_FLAG_USED | NPC_FLAG_ACTIVE) ||
            (n->flags & (NPC_FLAG_HIDDEN | NPC_FLAG_NO_DISPLAY))) {
            continue;
        }
        if (n->flags & NPC_FLAG_ENEMY) {
            /* it has seen him and comes, or goes back to its place (npcdrv.c's events 2 and 4) */
            const EventEntry* e = n->regularEvtId != 0 && evtCheckID(n->regularEvtId) ? evtGetPtrID(n->regularEvtId) : NULL;
            if (e != NULL && (e->wNpcEventType == 2 || e->wNpcEventType == 4)) {
                reach = n->width;
            }
        } else if (all) {
            reach = n->width * 0.5f;
        }
        if (reach > 0.0f) {
            disc(WHO_NPC + i, n->position.x, n->position.y, n->position.z, reach, 1);
        }
    }
}

void portRemakeGrassFrame(void) {
    static unsigned frame;
    MarioWork* m;
    frame++;
    if (gp->inBattle || !portRemakeGrassOn() || (sUnit = portRemake3dGroundUnit()) <= 0.0f ||
        (m = marioGetPtr()) == NULL) {
        return;
    }
    marioDiscs(m);
    partyDiscs(frame);
    npcDiscs();
}
