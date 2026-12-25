/* "Enemies must see you" (the setting's key is still remake_notice_range; port/include/port/field_remake.h): npcdrv.c
 * npcMain asks here, for each field enemy each frame, whether it finds Mario, loses him or goes home.
 *
 * It finds him when he is within the angle it really faces, near enough, not too far above or below, inside the area it
 * chases in, and nothing of the room stands between; there is no small circle in which it knows of him anyway, so he can
 * walk up behind it. It loses him only once he has been out of both its sight and its area for a while. Off, the
 * GameCube's own code runs untouched.
 *
 * What an enemy goes by is what the GameCube's room gave it. With the remake linked, an enemy both rooms have by the same
 * name goes by the remake's numbers instead, read from the player's own copy when the room is entered: none is kept
 * here. Not online: there the host's game alone runs the enemies, by the numbers every copy has.
 *
 * Enemies that hang from a ceiling (Piders, Swoopers, Buzzy Beetles before they drop) keep the GameCube's look.
 * $TTYD_NOTICE_LOG=1 (rows): who finds and loses him, and where the rule and the GameCube would have differed;
 * $TTYD_NOTICE_TURN=away|toward (rows): an enemy that wanders has its back to him, or its face, each time it looks. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/field_remake.h"
#include "port/notice_math.h"
#include "port/remake_bridge.h"
#include "port/remake_elf.h"
#include "port/remake_names.h"
#include "port/rules.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "driver/hitdrv.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "koopa.h"
#include "manager/evtmgr.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "npc_event.h"
#include "party/party_vivian.h"
#include "system.h"

static int on(void) {
    int* v;
    portFieldRemakeDeclare();
    v = portSettingsFind("remake_notice_range");
    return v != NULL && *v != 0 && portStateSyncRules071();
}

static int logging(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("TTYD_NOTICE_LOG");
        v = e != NULL && e[0] == '1';
    }
    return v;
}

/* --- The linked remake's numbers for this room's enemies --- */

#define ROW_SIZE 0x180
#define KIND_SIZE 0x108
#define ROWS_MAX 64

typedef struct Row {
    char name[32]; /* as the GameCube's NPC names (Shift-JIS) */
    PnmSight sight;
    PnmArea area;
    int noLine; /* walls don't hide him from this one */
} Row;
static Row sRows[ROWS_MAX];
static int sRowCount;
static char sRoom[16];
static int sTurned; /* areas left alone: turned ones */

/* the numbers a kind of enemy has where the room's own are 0 */
static void kindNumbers(RtElf** kinds, const char* kind, float v[4]) {
    static const char kTable[] = "data/character/#h4a85e600fba8e0bd.elf.zst";
    const char* rel = rtNameOf(kTable);
    const RtSym* s;
    uint64_t at;
    int k;
    if (kind == NULL || rtNameHasKey(rel) || (*kinds == NULL && (*kinds = rtElfLoad(rel)) == NULL)) {
        return;
    }
    s = rtElfSymSuffix(*kinds, "9s_npcDataE");
    if (s == NULL || !rtElfCheckTable(rel, s, KIND_SIZE, rtElfNum(*kinds, "7npc_numE"))) {
        return;
    }
    for (at = 0; at + KIND_SIZE <= s->size; at += KIND_SIZE) {
        const char* name = rtElfStr(*kinds, s, at);
        if (name != NULL && strcmp(name, kind) == 0) {
            for (k = 0; k < 4; k++) {
                if (v[k] == 0.0f) {
                    v[k] = rtElfF32(*kinds, s, at + 0x3C + 4 * (uint64_t)k);
                }
            }
            return;
        }
    }
}

/* the chase area in our room's units; 0 when it has none, or is turned (how, isn't known) */
static int rowArea(const RtElf* e, const RtSym* s, uint64_t at, const char* room, PnmArea* out) {
    float v[7], c[3], p[3], q[3], gc[3], ax[3], az[3];
    int k;
    for (k = 0; k < 7; k++) {
        v[k] = rtElfF32(e, s, at + 4 * (uint64_t)k);
        if (!isfinite(v[k])) {
            return 0;
        }
    }
    if (!(v[3] > 0.0f) || !(v[5] > 0.0f)) {
        return 0;
    }
    if (v[6] != 0.0f) {
        sTurned++;
        return 0;
    }
    memcpy(c, v, sizeof(c));
    memcpy(p, v, sizeof(p));
    memcpy(q, v, sizeof(q));
    p[0] += v[3];
    q[2] += v[5];
    if (!portRemakeBridgeRoomToGc(room, c, gc) || !portRemakeBridgeRoomToGc(room, p, ax) ||
        !portRemakeBridgeRoomToGc(room, q, az)) {
        return 0;
    }
    ax[0] = fabsf(ax[0] - gc[0]);
    ax[2] = fabsf(ax[2] - gc[2]);
    az[0] = fabsf(az[0] - gc[0]);
    az[2] = fabsf(az[2] - gc[2]);
    if (ax[0] > 0.01f * ax[2] && ax[2] > 0.01f * ax[0]) {
        sTurned++; /* (the room itself is fitted at a slant) */
        return 0;
    }
    out->kind = PNM_AREA_BOX;
    out->x = gc[0];
    out->y = gc[1];
    out->z = gc[2];
    out->hx = ax[0] + az[0];
    out->hz = ax[2] + az[2];
    c[1] += v[4];
    portRemakeBridgeRoomToGc(room, c, ax);
    out->hy = v[4] > 0.0f ? fabsf(ax[1] - gc[1]) : 0.0f;
    return 1;
}

static void readRoom(const char* room) {
    static const float kZero[3] = {0.0f, 0.0f, 0.0f}, kUp[3] = {0.0f, 1.0f, 0.0f};
    char rel[96];
    float a[3], b[3], scale;
    RtElf *e, *kinds = NULL;
    const RtSym* s;
    long n, i;
    sRowCount = sTurned = 0;
    snprintf(rel, sizeof(rel), "data/map/%s/%s.elf.zst", room, rtNameOf("#h0c66a7c19822db89"));
    if (rtRemakeVersion() != RT_REMAKE_SUPPORTED || !portRemakeBridgeRoomToGc(room, kZero, a) ||
        !portRemakeBridgeRoomToGc(room, kUp, b) || !((scale = fabsf(b[1] - a[1])) > 0.0f) || rtNameHasKey(rel) ||
        (e = rtElfLoad(rel)) == NULL) {
        return;
    }
    s = rtElfSymSuffix(e, "s_disposNpcE");
    n = rtElfNum(e, "disposNpc_numE");
    if (s == NULL || n <= 0 || !rtElfCheckTable(rel, s, ROW_SIZE, n)) {
        rtElfFree(e);
        return;
    }
    for (i = 0; i < n && sRowCount < ROWS_MAX; i++) {
        const uint64_t at = (uint64_t)i * ROW_SIZE;
        const char* name = rtElfStr(e, s, at + 8);
        const uint8_t* enemy = rtElfData(e, s, at + 0x2A, 1);
        const uint8_t* noLine = rtElfData(e, s, at + 0xBC, 1);
        Row* r = &sRows[sRowCount];
        float v[4];
        int k;
        if (name == NULL || enemy == NULL || *enemy == 0) {
            continue;
        }
        memset(r, 0, sizeof(*r));
        portTextSjis(name, r->name, sizeof(r->name));
        for (k = 0; k < 4; k++) {
            v[k] = rtElfF32(e, s, at + 0xAC + 4 * (uint64_t)k);
        }
        kindNumbers(&kinds, rtElfStr(e, s, at + 0x10), v);
        /* (an angle, a length and two heights round 0, or the record isn't what it is taken for) */
        if (r->name[0] == '\0' || !(v[0] > 0.0f && v[0] <= 360.0f) || !(v[1] > 0.0f && v[1] < 1.0e5f) ||
            !(v[2] >= 0.0f && v[2] < 1.0e5f) || !(v[3] <= 0.0f && v[3] > -1.0e5f)) {
            continue;
        }
        r->sight.view = v[0];
        r->sight.range = v[1] * scale;
        r->sight.high = v[2] * scale;
        r->sight.low = v[3] * scale;
        r->noLine = noLine != NULL && *noLine != 0;
        rowArea(e, s, at + 0xE0, room, &r->area);
        sRowCount++;
    }
    rtElfFree(kinds);
    rtElfFree(e);
    if (logging()) {
        printf("[notice] %s: %d enemies by the linked remake, %d turned areas left alone\n", room, sRowCount, sTurned);
    }
}

static const Row* rowOf(const NpcEntry* npc) {
    int i;
    if (portStateSyncOn()) {
        return NULL;
    }
    if (strncmp(sRoom, gp->currentMapName, sizeof(sRoom)) != 0) {
        if (!portRemakeBridgeReady()) {
            return NULL; /* (a first launch still makes the rooms' fits: asked again) */
        }
        snprintf(sRoom, sizeof(sRoom), "%s", gp->currentMapName);
        readRoom(sRoom);
    }
    for (i = 0; i < sRowCount; i++) {
        if (strcmp(sRows[i].name, npc->description) == 0) {
            return &sRows[i];
        }
    }
    return NULL;
}

/* --- The look --- */

static struct {
    s32 evt;  /* the chase it counts for */
    int left; /* frames until it gives up */
    int rest; /* frames until it may look along a line again */
    int said;
} sSlots[NPC_FIELD_MAX_COUNT];

/* it hangs from a ceiling: its find event is its drop */
static int hangs(const NpcEntry* npc) {
    return npc->findEvent == piders_find_event || npc->findEvent == basabasa_find_event ||
           (npc->findEvent == met_find_event && npc->battleInfo.btlSetupWork[0] == 1);
}

static PnmArea gcArea(const NpcEntry* npc) {
    PnmArea a = {PNM_AREA_NONE};
    const Vec* h = &npc->territoryHoming;
    if ((npc->territoryType == NPC_TERRITORY_TYPE_CIRCLE && h->x > 0.0f) ||
        (npc->territoryType == NPC_TERRITORY_TYPE_SQUARE && (h->x > 0.0f || h->z > 0.0f))) {
        a.kind = npc->territoryType == NPC_TERRITORY_TYPE_CIRCLE ? PNM_AREA_CIRCLE : PNM_AREA_BOX;
        a.x = npc->territoryBase.x;
        a.z = npc->territoryBase.z;
        a.hx = h->x;
        a.hz = h->z;
    }
    return a;
}

/* the GameCube's return test while it wanders (npcMain, event 1) */
static int strayed(const NpcEntry* npc) {
    const f32 dx = npc->position.x - npc->territoryBase.x, dz = npc->position.z - npc->territoryBase.z;
    if (npc->territoryType == NPC_TERRITORY_TYPE_CIRCLE) {
        return sqrtf(dx * dx + dz * dz) > npc->territoryHoming.x;
    }
    return npc->territoryType == NPC_TERRITORY_TYPE_SQUARE &&
           (fabsf(dx) > npc->territoryLoiter.x || fabsf(dz) > npc->territoryLoiter.z);
}

/* nobody can be fought now, as npcdrv.c's NPC_CHKMARIO has it (Vivian's Veil apart: hidden) */
static int fightable(const MarioWork* m) {
    return !(m->flags & (MARIO_FLAG_IS_8_BIT | MARIO_FLAG_BG_MODE | MARIO_FLAG_CTRL_OFF | MARIO_FLAG_KEY_OFF)) &&
           gp->mapEventId == 0 && seqGetSeq() == SEQ_GAME && m->currMotionId != MARIO_MOTION_SHIP;
}

static int veiled(void) {
    const s32 v = vivianGetStatus();
    return v != 0 && v != 1;
}

/* Mario himself can't be made out: paper-thin, rolled up, a plane; Bowser with a star */
static int disguised(const NpcEntry* npc, const MarioWork* m) {
    return (m->dispFlags & MARIO_DISP_FLAG_SLIT) || m->currMotionId == MARIO_MOTION_SLIT ||
           m->currMotionId == MARIO_MOTION_ROLL || m->currMotionId == MARIO_MOTION_PLANE ||
           ((npc->flags & NPC_FLAG_KOOPA_MODE) && kpaMutekiCheck());
}

static BOOL opaque(HitCheckQuery* query, HitEntry* hit) {
    (void)query;
    /* the room itself: not its map objects, what Mario walks through, or water */
    return !(hit->attributes & (HIT_ATTR_MOBJ | HIT_ATTR_PASS_THROUGH | HIT_ATTR_SHALLOW_WATER | HIT_ATTR_DEEP_WATER |
                                HIT_ATTR_DAMAGE_LIQUID | HIT_ATTR_DAMAGE_RETURN));
}

static int lineClear(const NpcEntry* npc, const MarioWork* m, const Vec* at) {
    f32 hx, hy, hz, nx, ny, nz, dist;
    const f32 y = npc->position.y + PNM_EYE * npc->height;
    const f32 dx = at->x - npc->position.x, dz = at->z - npc->position.z;
    const f32 dy = at->y + PNM_AIM * m->wPlayerCollisionBox.y - y;
    dist = sqrtf(dx * dx + dy * dy + dz * dz);
    if (dist < 1.0f) {
        return 1;
    }
    return hitCheckFilter(opaque, &hx, &hy, &hz, &dist, &nx, &ny, &nz, npc->position.x, y, npc->position.z, dx / dist,
                          dy / dist, dz / dist) == NULL;
}

static const char* kindOf(const NpcEntry* npc) {
    return npc->tribe != NULL && npc->tribe->modelName != NULL ? npc->tribe->modelName : "?";
}

/* $TTYD_NOTICE_TURN: 0 none, 1 away, 2 toward */
static int turned(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("TTYD_NOTICE_TURN");
        v = e == NULL ? 0 : strcmp(e, "away") == 0 ? 1 : strcmp(e, "toward") == 0 ? 2 : 0;
    }
    return v;
}

/* one of the places a player's character is (Mario's own: 1) */
typedef struct Target {
    Vec at;
    int mario;
} Target;

enum { SAID_OFF = 1, SAID_BEHIND = 2, SAID_WALL = 4, SAID_AREA = 8 };

static void sayOnce(int slot, int bit, const NpcEntry* npc, const char* what, f32 dist) {
    if (logging() && !(sSlots[slot].said & bit)) {
        sSlots[slot].said |= bit;
        printf("[notice] %s %d %s: %s, %.0f away\n", gp->currentMapName, slot, kindOf(npc), what, dist);
        fflush(stdout);
    }
}

static f32 offFrom(f32 facing, f32 dx, f32 dz) {
    return fabsf(compAngle(facing, angleABf(0.0f, 0.0f, dx, dz)));
}

int portNoticeLook(NpcEntry* npc, int st, const float own[3], unsigned* bits) {
    NpcWork* work = portNpcFieldWork();
    MarioWork* m = marioGetPtr();
    const Row* row;
    PnmSight sight;
    PnmSight gc;
    PnmArea area, whole;
    Target t[2];
    int slot, n, k, inView = 0, inArea = 0, mayFind;
    f32 cut = 0.0f;
    if ((st != 1 && st != 2 && st != 4) || gp->inBattle || work == NULL || npc < work->entries ||
        (slot = (int)(npc - work->entries)) >= NPC_FIELD_MAX_COUNT || npc->findEvent == NULL || hangs(npc)) {
        return 0;
    }
    gc = (PnmSight){npc->searchAngle, npc->searchRange, npc->territoryLoiter.y, npc->territoryHoming.y, 1};
    if (sSlots[slot].evt != npc->regularEvtId) {
        sSlots[slot].evt = npc->regularEvtId;
        sSlots[slot].left = PNM_LOSE_FRAMES;
        sSlots[slot].said = 0;
    }
    if (st == 1 && turned() != 0) {
        npc->direction = reviseAngle(angleABf(npc->position.x, npc->position.z, m->position.x, m->position.z) +
                                     (turned() == 1 ? 180.0f : 0.0f));
    }
    if (!on()) {
        if (logging() && st == 1 && fightable(m) && !veiled()) {
            const f32 dx = m->position.x - npc->position.x, dz = m->position.z - npc->position.z;
            const f32 dist = sqrtf(dx * dx + dz * dz);
            if (offFrom(npc->direction, dx, dz) > 0.5f * gc.view &&
                pnmGcSees(&gc, dist, m->position.y - npc->position.y,
                          offFrom(reviseAngle(npc->direction) < 180.0f ? 90.0f : 270.0f, dx, dz))) {
                sayOnce(slot, SAID_OFF, npc, "rule off, knows of him behind it", dist);
            }
        }
        return 0;
    }
    portRuleTrace("remake_notice_range", 1, "%s looks for Mario where it faces", kindOf(npc));

    row = rowOf(npc);
    sight = row != NULL ? row->sight : gc;
    area = whole = gcArea(npc);
    /* (the remake's area only where the enemy lives in it: a room or an enemy that was moved keeps its own) */
    if (row != NULL && row->area.kind != PNM_AREA_NONE && whole.kind != PNM_AREA_NONE &&
        pnmInside(&row->area, npc->territoryBase.x, row->area.y, npc->territoryBase.z)) {
        area = row->area;
    }
    if (npc->flags & NPC_FLAG_KOOPA_MODE) {
#if VERSION >= VERSION_US
        static const f32 kBowser[4] = {0.0f, 0.0f, 30.0f, 100.0f}; /* (npcMain's) */
        cut = kBowser[kpaGetLevel() & 3];
#endif
    }

    if (st == 1 && strayed(npc)) {
        *bits |= NPC_INTERRUPT_RETURN;
        return 1;
    }
    /* out of the area it chases in, at whatever height */
    if (st == 2 && area.kind != PNM_AREA_NONE && !pnmInside(&area, npc->position.x, area.y, npc->position.z)) {
        *bits |= NPC_INTERRUPT_RETURN;
        return 1;
    }
    if (!fightable(m)) {
        if (st == 2) {
            *bits |= NPC_INTERRUPT_LOST;
        }
        return 1;
    }

    /* the character npcMain put in Mario's place (online and co-op: the nearest player's), then Mario himself */
    n = 0;
    t[n].at = m->position;
    t[n++].mario = own[0] == m->position.x && own[1] == m->position.y && own[2] == m->position.z;
    if (!t[0].mario) {
        t[n].at = (Vec){own[0], own[1], own[2]};
        t[n++].mario = 1;
    }
    mayFind = st != 2 && !(npc->flags & NPC_FLAG_NO_FIND_EVENTS) && !(npc->jumpFlags & NPC_STATUS_NO_FIND_EVENT) &&
              !(npc->interruptFlags & NPC_INTERRUPT_NO_FIND) &&
              /* (on its way home, or where it would only turn back at once: not before it is in its area) */
              (area.kind == PNM_AREA_NONE || (st == 1 && npc->returnEvent == NULL) ||
               pnmInside(&area, npc->position.x, area.y, npc->position.z));
    if (sSlots[slot].rest > 0) {
        sSlots[slot].rest--;
    }
    if (st != 2 && !mayFind) {
        return 1;
    }
    for (k = 0; k < n && !veiled(); k++) {
        const f32 dx = t[k].at.x - npc->position.x, dy = t[k].at.y - npc->position.y, dz = t[k].at.z - npc->position.z;
        const f32 dist = sqrtf(dx * dx + dz * dz);
        int in, sees;
        if (t[k].mario && disguised(npc, m)) {
            continue;
        }
        in = pnmInside(&area, t[k].at.x, t[k].at.y, t[k].at.z);
        sees = pnmSees(&sight, dx, dy, dz, offFrom(npc->direction, dx, dz), cut);
        inArea |= in;
        inView |= sees;
        if (st == 2) {
            continue;
        }
        if (logging() && !sees && offFrom(npc->direction, dx, dz) > 0.5f * sight.view &&
            pnmGcSees(&gc, dist, dy, offFrom(reviseAngle(npc->direction) < 180.0f ? 90.0f : 270.0f, dx, dz))) {
            sayOnce(slot, SAID_BEHIND, npc, "he is behind it, not noticed", dist);
        }
        if (!sees) {
            continue;
        }
        if (area.kind != PNM_AREA_NONE && !in) {
            sayOnce(slot, SAID_AREA, npc, "he is outside its area, not noticed", dist);
            continue;
        }
        if (row == NULL || !row->noLine) {
            if (sSlots[slot].rest > 0) {
                continue; /* (the next frame) */
            }
            sSlots[slot].rest = PNM_RAY_EVERY;
            if (!lineClear(npc, m, &t[k].at)) {
                sayOnce(slot, SAID_WALL, npc, "something stands between, not noticed", dist);
                continue;
            }
        }
        *bits |= NPC_INTERRUPT_FIND;
        if (logging()) {
            printf("[notice] %s %d %s: found him, %.0f away\n", gp->currentMapName, slot, kindOf(npc), dist);
            fflush(stdout);
        }
        return 1;
    }
    if (st == 2 && pnmLose(&sSlots[slot].left, inView || inArea)) {
        *bits |= NPC_INTERRUPT_LOST;
        sSlots[slot].left = PNM_LOSE_FRAMES; /* (one with no lost event goes on: told again later) */
        if (logging()) {
            printf("[notice] %s %d %s: lost him after %d frames\n", gp->currentMapName, slot, kindOf(npc),
                   PNM_LOSE_FRAMES);
            fflush(stdout);
        }
    }
    return 1;
}
