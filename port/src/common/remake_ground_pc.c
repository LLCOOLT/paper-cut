/* The ground's effects in a remake room (port/include/port/remake_ground.h): what Mario stands or wades in, the
 * remake effect that goes with his hammer, his landing and his steps there, the splash as he goes in and comes out,
 * and the ring that stays round him while he is in. The room's surfaces: port/settings/hd/remake_3d_api/ground.inc;
 * the effects: port/settings/hd/remake_fx.cpp's portRemakeFxGround.
 *
 * A surface over his feet is what he wades in; else a named patch at his feet; else what the GameCube's floor under
 * him is (its hit attributes: grass, shallow water, snow), else plain ground.
 *
 * Cost a frame: one look into a grid cell or two; nothing drawn unless an effect runs. Never more alive than one loop
 * and kOnce others of these; each GameCube puff that has one takes it along when it ends.
 * $TTYD_REMAKE_GROUND=0: the effects of the table's rows alone, as before. */
#include "port/remake_ground.h"
#include "port/remake_fx.h"
#include "port/remake_toggle.h"
#include "port/bg_write.h"
#include "../../settings/hd/remake_3d_api/ground.h"
#include "../../settings/hd/remake_fx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/hitdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "system.h"

/* ours: how many of the once-only effects this file starts itself may run (a new one ends the oldest), how many
 * frames before a splash in, a splash out, a landing or a loop that ran out may start again */
#define kOnce 24
enum { kAgain = 10, kLoopAgain = 6, kDashStep = 7 };

typedef struct Ground {
    int surface;
    int wade; /* a surface over his feet: he is in it */
    float y;  /* its height (his feet's on a floor) */
    char object[64];
} Ground;

static int sNext = -1;
static char sKeys[kOnce];
static int sKeyAt;
static char sLoopKey;
static struct {
    int act, surface, style; /* the loop asked for (act -1: none) */
    int found;               /* it has an effect */
    unsigned flags;
    unsigned at; /* the frame it was last started */
} sLoop = {-1, 0, 0, 0, 0, 0};
static struct {
    int known;
    Ground g;
    char room[16];
} sHere;
static unsigned sFrame, sInAt, sOutAt, sLandAt;
static int sLandHid;

static int groundOn(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("TTYD_REMAKE_GROUND");
        on = !(e != NULL && e[0] == '0');
    }
    return on;
}

/* a remake room with its effects, and Mario himself walking in it */
static MarioWork* groundMario(void) {
    MarioWork* m;
    if (!groundOn() || gp->inBattle || !portRemakeFxOn() || portRemakeLookHeld() || portRemake3dGroundUnit() <= 0.0f) {
        return NULL;
    }
    m = marioGetPtr();
    return m != NULL && m->characterId == 0 ? m : NULL;
}

static float bodyHeight(const MarioWork* m) {
    return m->wPlayerCollisionBox.y > 1.0f ? m->wPlayerCollisionBox.y : 30.0f;
}

static u32 floorAttr(MarioWork* m) {
    HitEntry* hit = m->hitobjStandOn != NULL ? m->hitobjStandOn : m->hitobjJumpFrom;
    return hit != NULL ? (u32)hitGetAttr(hit) : 0;
}

static void groundAt(MarioWork* m, float x, float z, Ground* g) {
    const float feet = m->position.y;
    PortGroundHit hit;
    u32 attr;
    memset(g, 0, sizeof *g);
    g->y = feet;
    /* (ours: from 2 units under them, for a sheet that lies on the floor) */
    if (portRemake3dGroundAt(1, x, z, feet - 2.0f, feet + bodyHeight(m), &hit)) {
        g->wade = 1;
    }
    /* (ours: a patch counts within 6 units of his feet; the two games' floors aren't at one height everywhere) */
    if (g->wade || portRemake3dGroundAt(0, x, z, feet - 6.0f, feet + 6.0f, &hit)) {
        g->surface = hit.surface;
        g->y = hit.y;
        strncpy(g->object, hit.object, sizeof g->object - 1);
        return;
    }
    attr = floorAttr(m);
    g->surface = (attr & HIT_ATTR_GRASS)           ? PORT_GROUND_GRASS
                 : (attr & HIT_ATTR_SHALLOW_WATER) ? PORT_GROUND_PUDDLE
                 : (attr & 0x100000)               ? PORT_GROUND_SNOW
                                                   : PORT_GROUND_PLAIN;
}

static int styleOf(const MarioWork* m) {
    if (m->flags & MARIO_FLAG_TUBE_MODE) {
        return PORT_GROUND_ROLL;
    }
    if (m->currMotionId == MARIO_MOTION_SLIT) {
        /* (mot_slit.c: under 4 he turns into paper, from 0x64 he turns back) */
        return m->slitState < 4 ? PORT_GROUND_TURN_IN : m->slitState >= 0x64 ? PORT_GROUND_TURN_OUT : PORT_GROUND_PAPER;
    }
    return (m->flags & MARIO_FLAG_PAPER_MODE) ? PORT_GROUND_PAPER : PORT_GROUND_UPRIGHT;
}

static int facesRight(const MarioWork* m) {
    return m->displayDirection < 90.0f || m->displayDirection > 270.0f;
}

static int isWater(int surface) {
    return surface == PORT_GROUND_WATER || surface == PORT_GROUND_DEEP || surface == PORT_GROUND_SOAP;
}

/* a one-time effect of our own, no GameCube effect behind it */
static int startOnce(MarioWork* m, int act, const Ground* g, int style, float x, float y, float z) {
    char* key = &sKeys[sKeyAt];
    int r;
    portRemakeFxStop(key);
    r = portRemakeFxGround(act, (m->flags & MARIO_FLAG_BG_MODE) != 0, g->surface, style, g->object,
                           gp->currentMapName, x, y, z, 1.0f, key, NULL);
    if (r != 0) {
        sKeyAt = (sKeyAt + 1) % kOnce;
    }
    return r;
}

static void loopStop(void) {
    if (sLoop.act >= 0) {
        portRemakeFxStop(&sLoopKey);
        sLoop.act = -1;
    }
}

/* the hammer's: on a floor the effect's front goes the way he faces, on water it keeps the world's; on a wall it
 * stands out of the wall */
static void hammerTurn(MarioWork* m, int act, int surface, float x, float y, float z, const void* effect) {
    float n[3], a[3], len, frame[9];
    if (act == PORT_GROUND_HAMMER) {
        if (!isWater(surface)) {
            portRemakeFxTurn(effect, facesRight(m) ? 90.0f : -90.0f, 0);
        }
        return;
    }
    n[0] = facesRight(m) ? -1.0f : 1.0f;
    n[1] = n[2] = 0.0f;
    {
        const float dx = x - m->position.x, dz = z - m->position.z;
        const float d = sqrtf(dx * dx + dz * dz);
        f32 hx, hy, hz, nx, ny, nz, dist = d + 20.0f; /* (ours: the wall is within that of the hammer's head) */
        if (d > 1.0f &&
            hitCheckFilter(NULL, &hx, &hy, &hz, &dist, &nx, &ny, &nz, m->position.x, y, m->position.z, dx / d, 0.0f,
                           dz / d) != NULL) {
            n[0] = nx;
            n[1] = ny;
            n[2] = nz;
        }
    }
    /* right = up x n, n, and the third of the three */
    a[0] = n[2];
    a[1] = 0.0f;
    a[2] = -n[0];
    len = sqrtf(a[0] * a[0] + a[2] * a[2]);
    if (len < 1e-3f) {
        return; /* (it faces up: as made) */
    }
    a[0] /= len;
    a[2] /= len;
    frame[0] = a[0], frame[3] = a[1], frame[6] = a[2];
    frame[1] = n[0], frame[4] = n[1], frame[7] = n[2];
    frame[2] = a[1] * n[2] - a[2] * n[1];
    frame[5] = a[2] * n[0] - a[0] * n[2];
    frame[8] = a[0] * n[1] - a[1] * n[0];
    portRemakeFxTurnTo(effect, frame, 0);
}

void portRemakeGroundNext(int act) {
    sNext = act;
}

int portRemakeGroundTake(float x, float y, float z, const void* effect) {
    const int act = sNext;
    MarioWork* m;
    Ground g;
    int r;
    sNext = -1;
    if (act < 0 || (m = groundMario()) == NULL) {
        return 0;
    }
    if (act == PORT_GROUND_LEAVE) {
        /* the GameCube's take-off splash: he comes out of what he stood in, now */
        if (!sHere.known || !sHere.g.wade || sFrame - sOutAt < kAgain ||
            startOnce(m, PORT_GROUND_OUT, &sHere.g, PORT_GROUND_UPRIGHT, m->position.x, sHere.g.y, m->position.z) == 0) {
            return 0;
        }
        sOutAt = sFrame;
        return 3;
    }
    if (act == PORT_GROUND_LAND && sLandHid && sFrame - sLandAt < kAgain) {
        return 3; /* (the GameCube splashes every frame of the landing) */
    }
    if (act == PORT_GROUND_HAMMER || act == PORT_GROUND_WALL) {
        groundAt(m, x, z, &g);
        if (act == PORT_GROUND_WALL) {
            g.surface = PORT_GROUND_PLAIN; /* (what a wall is made of isn't known: the table's plain one) */
            g.object[0] = '\0';
        } else if (g.wade) {
            y = g.y;
        }
    } else {
        groundAt(m, m->position.x, m->position.z, &g);
        if (g.wade) {
            y = g.y;
        }
    }
    r = portRemakeFxGround(act, (m->flags & MARIO_FLAG_BG_MODE) != 0, g.surface, styleOf(m), g.object,
                           gp->currentMapName, x, y, z, 1.0f, effect, NULL);
    if (act == PORT_GROUND_LAND) {
        sLandHid = r == 1;
        sLandAt = sFrame;
    }
    if (r != 0 && (act == PORT_GROUND_HAMMER || act == PORT_GROUND_WALL)) {
        hammerTurn(m, act, g.surface, x, y, z, effect);
    }
    return r;
}

/* tests: the ring's turn ($TTYD_REMAKE_FX_LOG=1), said when it stands a quarter turn on or changes form */
static void turnLog(int style, float view, float yaw, int mirrored) {
    static int log = -1, was = -1;
    const int now = style * 8 + ((int)(reviseAngle(yaw + 45.0f) / 90.0f) & 3) * 2 + (mirrored != 0);
    if (log < 0) {
        const char* e = getenv("TTYD_REMAKE_FX_LOG");
        log = e != NULL && e[0] == '1';
    }
    if (log && now != was) {
        was = now;
        printf("[remakefx] ground ring: form %d, he goes %s, turned %d%s\n", style,
               view > 45.0f && view < 135.0f ? "right" : view > 225.0f && view < 315.0f ? "left"
               : view >= 135.0f && view <= 225.0f                                      ? "near"
                                                                                       : "far",
               ((int)(reviseAngle(yaw + 45.0f) / 90.0f) & 3) * 90, mirrored ? " mirrored" : "");
        portLogFlushSoon();
    }
}

/* the ring round him while he is in it */
static void loopFrame(MarioWork* m, const Ground* g, int style, int moving) {
    const int act = moving && style != PORT_GROUND_TURN_IN && style != PORT_GROUND_TURN_OUT ? PORT_GROUND_MOVE
                                                                                            : PORT_GROUND_STAND;
    const float x = m->position.x, z = m->position.z, tall = bodyHeight(m);
    float size = 1.0f;
    if (style == PORT_GROUND_ROLL && isWater(g->surface)) {
        size = portRemakeGroundTube(g->y - m->position.y, tall);
        if (size <= 0.0f) {
            loopStop();
            return;
        }
    }
    if (sLoop.act != act || sLoop.surface != g->surface || sLoop.style != style ||
        (sLoop.found && !portRemakeFxAlive(&sLoopKey) && sFrame - sLoop.at >= kLoopAgain)) {
        loopStop();
        sLoop.act = act;
        sLoop.surface = g->surface;
        sLoop.style = style;
        sLoop.flags = 0;
        sLoop.at = sFrame;
        sLoop.found = portRemakeFxGround(act, 0, g->surface, style, "", gp->currentMapName, x, g->y, z, size,
                                         &sLoopKey, &sLoop.flags) != 0;
    }
    if (!sLoop.found) {
        return;
    }
    portRemakeFxMove(&sLoopKey, x, g->y, z);
    if (style == PORT_GROUND_ROLL) {
        portRemakeFxSize(&sLoopKey, size);
    }
    if (sLoop.flags & 0x40) { /* (the table's: it turns with him; else it keeps the world's axes) */
        const float view = reviseAngle(m->directionView);
        float yaw = 180.0f - m->displayDirection;
        int mirrored = 0;
        if (style == PORT_GROUND_ROLL) {
            yaw = 270.0f - view; /* (its axis level and across his way) */
        } else if (style == PORT_GROUND_PAPER) {
            yaw = view < 180.0f ? 180.0f : 0.0f;
        } else {
            /* with the drawn sheet: 0 facing left, 180 facing right and there mirrored front to back, as it is */
            mirrored = facesRight(m);
        }
        portRemakeFxTurn(&sLoopKey, yaw, mirrored);
        turnLog(style, view, yaw, mirrored);
    }
}

void portRemakeGroundFrame(void) {
    static float px, pz;
    static int air, dash;
    MarioWork* m = groundMario();
    const int ready = m != NULL && portRemake3dGroundReady();
    const u32 attr = m != NULL ? floorAttr(m) : 0;
    Ground now;
    int style, landed, moving;
    sNext = -1;
    sFrame++;
    if (!ready || (m->dispFlags & MARIO_DISP_FLAG_HIDDEN) || m->currMotionId == MARIO_MOTION_DOKAN) {
        loopStop();
        sHere.known = 0;
        air = 0;
        return;
    }
    if (strncmp(sHere.room, gp->currentMapName, sizeof sHere.room - 1) != 0) {
        loopStop();
        strncpy(sHere.room, gp->currentMapName, sizeof sHere.room - 1);
        sHere.known = 0;
    }
    if (marioStGetSystemLevel() != 0) {
        if (sLoop.act >= 0 && sLoop.found) { /* (a menu over the room: it only stays with him) */
            portRemakeFxMove(&sLoopKey, m->position.x, sHere.g.y, m->position.z);
        }
        return;
    }
    groundAt(m, m->position.x, m->position.z, &now);
    style = styleOf(m);
    moving = fabsf(m->position.x - px) + fabsf(m->position.z - pz) > 0.3f; /* (ours) */
    px = m->position.x;
    pz = m->position.z;
    landed = m->hitobjStandOn != NULL && air > 0;
    air = m->hitobjStandOn == NULL ? air + 1 : 0;
    if (!sHere.known) {
        /* (what he first stands on in a room is no change) */
        if (m->hitobjStandOn != NULL) {
            sHere.g = now;
            sHere.known = 1;
        }
    } else {
        if (now.surface != sHere.g.surface || now.wade != sHere.g.wade) {
            if (sHere.g.wade && sFrame - sOutAt >= kAgain &&
                startOnce(m, PORT_GROUND_OUT, &sHere.g, style, px, sHere.g.y, pz)) {
                sOutAt = sFrame;
            }
            if (now.wade && sFrame - sInAt >= kAgain && startOnce(m, PORT_GROUND_IN, &now, style, px, now.y, pz)) {
                sInAt = sFrame;
            }
        }
        sHere.g = now;
    }
    if (sHere.known && now.wade) {
        loopFrame(m, &now, style, moving);
    } else {
        loopStop();
    }
    /* what the GameCube has no puff of its own for: the landing on grass and snow, and the steps through grass (its
       wheat puffs are hidden for the remake: the dust its plain floors have, as often) */
    if (style != PORT_GROUND_ROLL && (attr & (HIT_ATTR_GRASS | 0x100000)) && !(attr & HIT_ATTR_SHALLOW_WATER)) {
        if (landed && sFrame - sLandAt >= kAgain && startOnce(m, PORT_GROUND_LAND, &now, style, px, now.y, pz)) {
            sLandAt = sFrame;
        }
        if (!(attr & HIT_ATTR_GRASS) || m->currMotionId != MARIO_MOTION_DASH || m->hitobjStandOn == NULL ||
            strncmp(gp->currentMapName, "mri", 3) == 0) {
            dash = 0; /* (the Great Tree's wet floors have their own rows) */
        } else if (++dash >= kDashStep) {
            dash = 0;
            startOnce(m, PORT_GROUND_WALK, &now, style, px, now.y, pz);
        }
    }
}
