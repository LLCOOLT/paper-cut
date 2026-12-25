/* notice_check.py's program: npcMain's look at Mario, taken from src/driver/npcdrv.c twice (gcLook: the GameCube's lines
 * alone; pcLook: the port's too) with the real port/src/common/notice_pc.c, over made-up enemies.
 *   rule off: tens of thousands of enemies of every shape decide exactly as the GameCube's lines do;
 *   rule on:  behind it, a wall, the area, a paper Mario, giving up, going home, another player's character;
 *   the linked numbers: from a made-up table, never the remake's. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/hitdrv.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "koopa.h"
#include "manager/evtmgr.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "npc_event.h"
#include "party/party_vivian.h"
#include "port/field_remake.h"
#include "port/notice_math.h"
#include "port/remake_elf.h"
#include "system.h"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static MarioWork sMario;
static NpcEntry sEntries[NPC_FIELD_MAX_COUNT];
static NpcWork sWork;
static EventEntry sEvt;
static int sRule, sFriend070, sVeil, sSeq = SEQ_GAME, sWall, sRays, sOnline, sLinked, sStar, sLevel;
static int sFailed;

EvtWord piders_find_event[1], basabasa_find_event[1], met_find_event[1];
static EvtWord sFind[1], sReturn[1];

#define CHECK(cond)                                          \
    do {                                                     \
        if (!(cond)) {                                       \
            printf("FAILED line %d: %s\n", __LINE__, #cond); \
            sFailed++;                                       \
        }                                                    \
    } while (0)

static int roll(void) {
    static u32 r = 14;
    r = r * 1103515245u + 12345u;
    return (int)((r >> 16) & 0x7FFF);
}

/* --- what the two files ask of the game --- */
MarioWork* marioGetPtr(void) { return &sMario; }
s32 vivianGetStatus(void) { return sVeil; }
SequenceType seqGetSeq(void) { return (SequenceType)sSeq; }
s32 kpaGetLevel(void) { return sLevel; }
s32 kpaMutekiCheck(void) { return sStar; }
EventEntry* evtGetPtrID(s32 id) { return id != 0 ? &sEvt : NULL; }
NpcWork* portNpcFieldWork(void) { return &sWork; }
f32 reviseAngle(f32 a) {
    a = (f32)fmod(a, 360.0);
    return a < 0.0f ? a + 360.0f : a;
}
f32 compAngle(f32 a, f32 b) {
    f32 d = b - a;
    return d > 180.0f ? d - 360.0f : d < -180.0f ? d + 360.0f : d;
}
f32 angleABf(f32 x1, f32 y1, f32 x2, f32 y2) {
    return reviseAngle((f32)(atan2f(x2 - x1, -(y2 - y1)) * 180.0f / 3.14159265f));
}
void C_VECSubtract(const Vec* a, const Vec* b, Vec* out) { *out = (Vec){a->x - b->x, a->y - b->y, a->z - b->z}; }
void portFieldRemakeDeclare(void) {}
int* portSettingsFind(const char* key) { return strcmp(key, "remake_notice_range") == 0 ? &sRule : NULL; }
int portStateSyncRules071(void) { return sFriend070 ? 0 : 25; }
int portStateSyncOn(void) { return sOnline; }
void portRuleTrace(const char* key, int isOn, const char* fmt, ...) { (void)key, (void)isOn, (void)fmt; }
float portNoticeDistScale(void) { return sRule && sFriend070 ? 1.0f / 0.65f : 1.0f; }
HitEntry* hitCheckFilter(HitFilterCallback cb, f32* hx, f32* hy, f32* hz, f32* d, f32* nx, f32* ny, f32* nz, f32 x,
                         f32 y, f32 z, f32 dx, f32 dy, f32 dz) {
    static HitEntry wall;
    (void)hx, (void)hy, (void)hz, (void)d, (void)nx, (void)ny, (void)nz, (void)x, (void)y, (void)z;
    CHECK(fabsf(dx * dx + dy * dy + dz * dz - 1.0f) < 1.0e-3f);
    sRays++;
    wall.attributes = (s32)(sWall == 2 ? HIT_ATTR_MOBJ : 0);
    return sWall && cb(NULL, &wall) ? &wall : NULL;
}

/* a linked room of one enemy, its numbers made up */
#define ROW 0x180
static unsigned char sTable[ROW];
static const RtSym kTable = {"s_disposNpcE", 0, 0, ROW};
int rtRemakeVersion(void) { return sLinked ? RT_REMAKE_SUPPORTED : RT_REMAKE_NONE; }
int portRemakeBridgeReady(void) { return 1; }
int portRemakeBridgeRoomToGc(const char* map, const float r[3], float g[3]) {
    int k;
    (void)map;
    for (k = 0; k < 3; k++) {
        g[k] = r[k] * 10.0f;
    }
    return 1;
}
const char* rtNameOf(const char* s) { return s; }
int rtNameHasKey(const char* s) { (void)s; return 0; }
RtElf* rtElfLoad(const char* rel) { return strncmp(rel, "data/map/", 9) == 0 ? (RtElf*)sTable : NULL; }
void rtElfFree(RtElf* e) { (void)e; }
const RtSym* rtElfSymSuffix(const RtElf* e, const char* s) { (void)e, (void)s; return &kTable; }
long rtElfNum(const RtElf* e, const char* s) { (void)e, (void)s; return 1; }
int rtElfCheckTable(const char* r, const RtSym* s, uint64_t n, long c) { (void)r, (void)s, (void)n, (void)c; return 1; }
const uint8_t* rtElfData(const RtElf* e, const RtSym* s, uint64_t o, uint64_t n) { (void)e, (void)s, (void)n; return sTable + o; }
const char* rtElfStr(const RtElf* e, const RtSym* s, uint64_t o) { (void)e, (void)s; return o == 8 ? "linked" : NULL; }
float rtElfF32(const RtElf* e, const RtSym* s, uint64_t o) {
    float f;
    (void)e, (void)s;
    memcpy(&f, sTable + o, 4);
    return f;
}
void portTextSjis(const char* u, char* out, size_t n) { snprintf(out, n, "%s", u); }

static u32 sTook;
static int take(NpcEntry* npc) {
    sTook = npc->interruptFlags;
    npc->interruptFlags = 0;
    return 0;
}
#define npcCheckInterrupt take
static int npcCheckBlow(NpcEntry* npc) { (void)npc; return 0; }

#include "notice_blocks.inc" /* NPC_CHKMARIO, gcLook, pcLook: notice_check.py takes them out of npcdrv.c */

static u32 look(void (*f)(NpcEntry*, Vec), NpcEntry* npc, int st) {
    sEvt.wNpcEventType = st;
    sTook = npc->interruptFlags = 0;
    f(npc, sMario.position);
    return sTook;
}

static f32 rnd(f32 lo, f32 hi) { return lo + (hi - lo) * (f32)roll() / (f32)32767; }

static void off(void) {
    static const int kSt[] = {1, 2, 4, 3, 5};
    static const u32 kFlags[] = {0, 0, 0, 0, 0, MARIO_FLAG_KEY_OFF, MARIO_FLAG_BG_MODE};
    int i, seen[8] = {0};
    for (i = 0; i < 200000; i++) {
        NpcEntry* npc = &sEntries[i % NPC_FIELD_MAX_COUNT];
        const int st = kSt[roll() % 5];
        u32 a, b;
        memset(npc, 0, sizeof(*npc));
        npc->position = npc->prevPosition = (Vec){rnd(-300, 300), rnd(-60, 60), rnd(-300, 300)};
        npc->prevPosition.x += rnd(-3, 3);
        npc->direction = rnd(0, 360);
        npc->moveDir = rnd(0, 360);
        npc->jumpFlags = roll() % 2 ? NPC_STATUS_FACE_MOVE_DIR : 0;
        npc->flags = roll() % 8 ? 0 : (s32)NPC_FLAG_KOOPA_MODE;
        npc->regularEvtId = 1 + roll() % 3;
        npc->findEvent = roll() % 5 ? sFind : piders_find_event;
        npc->returnEvent = roll() % 5 ? sReturn : NULL;
        npc->territoryType = (NpcTerritoryType)(roll() % 3);
        npc->territoryBase = (Vec){rnd(-100, 100), 0, rnd(-100, 100)};
        npc->territoryLoiter = (Vec){rnd(0, 300), rnd(0, 100), rnd(0, 300)};
        npc->territoryHoming = (Vec){rnd(0, 500), rnd(0, 100), rnd(0, 500)};
        npc->searchRange = rnd(50, 400);
        npc->searchAngle = rnd(30, 360);
        npc->homingRange = rnd(50, 1000);
        npc->homingAngle = rnd(30, 360);
        sMario.position = (Vec){rnd(-300, 300), rnd(-60, 60), rnd(-300, 300)};
        sMario.flags = kFlags[roll() % 7];
        sMario.currMotionId = roll() % 10 ? MARIO_MOTION_WALK : MARIO_MOTION_SHIP;
        sVeil = roll() % 6 ? 0 : roll() % 4;
        sLevel = roll() % 4;
        a = look(gcLook, npc, st);
        b = look(pcLook, npc, st);
        if (a != b) {
            printf("FAILED: enemy %d, event %d: the GameCube %x, here %x\n", i, st, a, b);
            sFailed++;
            return;
        }
        seen[a & 7]++;
    }
    printf("rule off: %d enemies as on the GameCube (%d found, %d lost, %d went home)\n", i, seen[1], seen[2], seen[4]);
    CHECK(seen[1] > 1000 && seen[2] > 1000 && seen[4] > 1000);
    CHECK(sRays == 0);
}

/* a Koopa-like enemy at 0 0 0, facing right, Mario 40 behind it (too near for the GameCube not to know) */
static NpcEntry* stand(void) {
    NpcEntry* npc = &sEntries[0];
    static int id = 100;
    memset(npc, 0, sizeof(*npc));
    memset(&sMario, 0, sizeof(sMario));
    sVeil = sWall = sStar = sLevel = sFriend070 = 0;
    sSeq = SEQ_GAME;
    npc->regularEvtId = id++;
    npc->findEvent = sFind;
    npc->returnEvent = sReturn;
    npc->direction = 90.0f;
    npc->height = 30.0f;
    npc->territoryType = NPC_TERRITORY_TYPE_SQUARE;
    npc->territoryLoiter = (Vec){100, 50, 100};
    npc->territoryHoming = (Vec){200, 50, 200};
    npc->searchRange = 200;
    npc->searchAngle = 200;
    npc->homingRange = 1000;
    npc->homingAngle = 360;
    sMario.position.x = -40;
    sMario.wPlayerCollisionBox.y = 37;
    return npc;
}

/* found within two frames (a line is looked along every other one) */
static int found(NpcEntry* npc, int st) {
    return ((look(pcLook, npc, st) | look(pcLook, npc, st) | look(pcLook, npc, st)) & NPC_INTERRUPT_FIND) != 0;
}

static void ruled(void) {
    static EvtWord* const kHang[] = {piders_find_event, basabasa_find_event, met_find_event};
    NpcEntry* npc = stand();
    int i;
    /* behind it */
    CHECK(look(gcLook, npc, 1) == NPC_INTERRUPT_FIND && !found(npc, 1));
    sMario.position.x = 40;
    CHECK(found(npc, 1));
    /* it faces away from us, up the screen: the GameCube takes that for a side */
    npc = stand();
    npc->direction = angleABf(0, 0, 0, -100);
    npc->searchAngle = 60;
    sMario.position = (Vec){0, 0, -150};
    CHECK(look(gcLook, npc, 1) == 0 && found(npc, 1));
    /* a wall, and a map object, which hides nobody */
    npc = stand();
    sMario.position.x = 40;
    sWall = 1;
    CHECK(!found(npc, 1));
    sWall = 2;
    CHECK(found(npc, 1));
    /* every other frame at most, and none for one that can't see him anyway */
    npc = stand();
    sMario.position.x = 40;
    sWall = 1;
    for (sRays = i = 0; i < 100; i++) {
        look(pcLook, npc, 1);
    }
    CHECK(sRays >= 49 && sRays <= 51);
    sMario.position.x = -40;
    look(pcLook, npc, 1);
    for (sRays = i = 0; i < 100; i++) {
        look(pcLook, npc, 1);
    }
    CHECK(sRays == 0);
    /* outside its area; an enemy with none, or one of no size, goes by its sight */
    npc = stand();
    sMario.position.x = 190;
    CHECK(found(npc, 1));
    npc->territoryHoming.x = 180;
    CHECK(!found(npc, 1));
    npc->territoryHoming = (Vec){0, 50, 0};
    CHECK(found(npc, 1));
    npc->territoryType = NPC_TERRITORY_TYPE_NOTHING;
    CHECK(found(npc, 1) && found(npc, 4));
    /* hidden, paper, busy */
    npc = stand();
    sMario.position.x = 40;
    sVeil = 2;
    CHECK(!found(npc, 1));
    sVeil = 0;
    sMario.currMotionId = MARIO_MOTION_ROLL;
    CHECK(!found(npc, 1));
    sMario.currMotionId = MARIO_MOTION_PLANE;
    CHECK(!found(npc, 1));
    sMario.currMotionId = MARIO_MOTION_WALK;
    sMario.dispFlags = MARIO_DISP_FLAG_SLIT;
    CHECK(!found(npc, 1));
    sMario.dispFlags = 0;
    sMario.flags = MARIO_FLAG_KEY_OFF;
    CHECK(!found(npc, 1) && look(pcLook, npc, 2) == NPC_INTERRUPT_LOST);
    sMario.flags = 0;
    CHECK(found(npc, 1));
    /* a chase: out of sight inside its area, for ever; out of both, until it gives up; a wall counts for nothing */
    npc = stand();
    sWall = 1;
    for (i = 0; i < 1000; i++) {
        CHECK(look(pcLook, npc, 2) == 0);
    }
    sMario.position.x = -500;
    for (i = 1; i < PNM_LOSE_FRAMES; i++) {
        CHECK(look(pcLook, npc, 2) == 0);
    }
    sMario.position.x = 40; /* (back for a frame: counted anew) */
    CHECK(look(pcLook, npc, 2) == 0);
    sMario.position.x = -500;
    for (i = 1; i < PNM_LOSE_FRAMES; i++) {
        CHECK(look(pcLook, npc, 2) == 0);
    }
    CHECK(look(pcLook, npc, 2) == NPC_INTERRUPT_LOST);
    /* into the Veil during a chase: the same wait */
    npc = stand();
    sVeil = 2;
    for (i = 1; i < PNM_LOSE_FRAMES; i++) {
        CHECK(look(pcLook, npc, 2) == 0);
    }
    CHECK(look(pcLook, npc, 2) == NPC_INTERRUPT_LOST);
    /* one that runs away faces away: goes on running while he is in its area */
    npc = stand();
    npc->position.x = 60;
    sMario.position.x = 20;
    for (i = 0; i < 300; i++) {
        CHECK(look(pcLook, npc, 2) == 0);
    }
    /* lured out: home at once; on the way it finds him again as soon as it is in its area */
    npc = stand();
    npc->position.x = 201;
    sMario.position.x = 199;
    npc->direction = 270;
    CHECK(look(pcLook, npc, 2) == NPC_INTERRUPT_RETURN && !found(npc, 4));
    npc->position.x = 199;
    sMario.position.x = 150;
    CHECK(look(gcLook, npc, 4) == 0 && found(npc, 4));
    /* what hangs from a ceiling keeps the GameCube's look; a Buzzy Beetle until it has dropped */
    for (i = 0; i < 3; i++) {
        npc = stand();
        npc->findEvent = kHang[i];
        npc->battleInfo.btlSetupWork[0] = 1;
        CHECK(look(pcLook, npc, 1) == NPC_INTERRUPT_FIND);
    }
    npc->battleInfo.btlSetupWork[0] = 0;
    CHECK(!found(npc, 1));
    /* another player's character is the nearest, behind it; Mario himself in its sight: found, and the other way */
    npc = stand();
    sEvt.wNpcEventType = 1;
    pcLook(npc, (Vec){100, 0, 0});
    i = (int)sTook;
    pcLook(npc, (Vec){100, 0, 0});
    CHECK((i | sTook) == NPC_INTERRUPT_FIND);
    npc = stand();
    sMario.position.x = 40;
    sMario.currMotionId = MARIO_MOTION_ROLL; /* (Mario himself is rolled up; the other isn't) */
    pcLook(npc, (Vec){100, 0, 0});
    i = (int)sTook;
    pcLook(npc, (Vec){100, 0, 0});
    CHECK((i | sTook) == NPC_INTERRUPT_FIND);
    /* with a 0.7.0 friend: that version's rule, a shorter range */
    npc = stand();
    sFriend070 = 1;
    CHECK(look(pcLook, npc, 1) == 0); /* 40 x 1.54 is past the quarter of its range */
    sMario.position.x = -30;
    CHECK(look(pcLook, npc, 1) == NPC_INTERRUPT_FIND);
    sFriend070 = 0;
}

static void put(int at, float v) { memcpy(sTable + at, &v, 4); }

static void linked(void) {
    NpcEntry* npc = stand();
    sLinked = 1;
    strcpy(sGp.currentMapName, "tst_01");
    sTable[0x2A] = 1;
    put(0xAC, 90.0f);
    put(0xB0, 12.0f); /* x 10 */
    put(0xEC, 11.0f);
    put(0xF0, 1.0f);
    put(0xF4, 13.0f);
    strcpy(npc->description, "linked");
    sMario.position = (Vec){105, 40, 0};
    CHECK(!found(npc, 1)); /* over the area's height */
    sMario.position.y = 5;
    CHECK(found(npc, 1));
    sMario.position.x = 115;
    CHECK(!found(npc, 1)); /* its range, not its area */
    sMario.position = (Vec){60, 0, 70};
    CHECK(!found(npc, 1)); /* its angle */
    sOnline = 1;
    CHECK(found(npc, 1)); /* online: the numbers every copy has */
    sOnline = 0;
    sTable[0xBC] = 1;
    strcpy(sGp.currentMapName, "tst_02");
    sMario.position = (Vec){60, 0, 0};
    sWall = 1;
    CHECK(found(npc, 1)); /* one that walls don't bother */
    sTable[0xBC] = 0;
    put(0xF8, 30.0f);
    strcpy(sGp.currentMapName, "tst_03");
    sWall = 0;
    sMario.position = (Vec){105, 40, 0};
    CHECK(found(npc, 1)); /* a turned area: the GameCube's stays */
    strcpy(npc->description, "another");
    sMario.position.x = 180;
    CHECK(found(npc, 1)); /* no such enemy there */
}

int main(void) {
    sWork.total = NPC_FIELD_MAX_COUNT;
    sWork.entries = sEntries;
    off();
    sRule = 1;
    ruled();
    linked();
    printf(sFailed ? "notice_test: %d failed\n" : "notice_test: ok\n", sFailed);
    return sFailed != 0;
}
