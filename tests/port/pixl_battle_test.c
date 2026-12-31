/* What a Pixl's battle move keeps past its own end (port/include/port/pixl.h btlStart, btlEnemyActs, btlUnitGone):
 * Boomer's Remote Blast goes with the battle, its foe or himself; Barry's Barrier on Mario ends with its Defense whoever
 * stands there, and not before; Thoreau's tossed block goes with a toss cut short or the battle; and a foe that Boomer's
 * own first blast beats, whose unit goes away in the middle of the move, is passed over. The scripts, the event runner, the units and the targets are the game's. */
#include "pixl_battle_redirect.h"
#ifdef PIXL_BOOMER_SRC /* (another copy of the file: the one before the cure) */
#include PIXL_BOOMER_SRC
#else
#include "pixl_boomer_pc.c"
#endif
#include "mario/mariost.h"
#include "memory.h"
#include "port/look_hp.h"
#include <stdio.h>
#include <stdlib.h>

extern const PixlDef gPixl_barry, gPixl_thoreau;
void evtmgrInit(void);
void evtmgrMain(void);

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static BattleWork sWork;
BattleWork* _battleWorkPointer = &sWork;
static int sPixl; /* the Pixl at the partner's place */
static BattleUnitKindPart sKindPart;
static BattleUnitKind sKind;
static BattleWeapon* sWeapon;
static BattleUnit* sOf[BATTLE_UNIT_MAX];
static int sDies[BATTLE_UNIT_MAX]; /* the frame its unit goes */
static int sNow, sPaid, sBooed, sHits, sLeftHits;

/* --- the battle's units (battle.c) */
BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 i) { (void)wp; return i >= 0 && i < BATTLE_UNIT_MAX ? sWork.units[i] : NULL; }
void BattleSetUnitPtr(BattleWork* wp, s32 i, BattleUnit* u) { (void)wp; sWork.units[i] = u; }
BattleUnitPart* BattleGetUnitPartsPtr(s32 i, s32 part) { (void)part; return sWork.units[i]->parts; }
BattleUnit* BattleGetMarioPtr(BattleWork* wp) { (void)wp; return sWork.units[1]; }
BattleUnit* BattleGetPartyPtr(BattleWork* wp) { (void)wp; return sWork.units[2]; }
BattleUnit* BattleGetSystemPtr(BattleWork* wp) { (void)wp; return sWork.units[0]; }
s32 BattleTransPartyId(BattleUnitType k) { return k == UNIT_KOOPS ? 2 : k == UNIT_FLURRIE ? 5 : 0; }
int portSpmPixlInBattle(int host) { return host == 2 ? sPixl : 0; }
void BattleFree(void* p) { free(p); }
void BattleStatusEffectDelete(BattleUnit* u) { (void)u; }
void BattleStatusIconDelete(BattleUnit* u) { (void)u; }
void animPoseSetEffect(s32 p, const char* n, s32 v) { (void)p; (void)n; (void)v; }
void animPoseRelease(s32 p) { (void)p; }
BattlePoseType _GetStatusPoseType(BattleUnit* u) { (void)u; return (BattlePoseType)0; } /* (stub_undefined.py leaves _Names out) */

/* --- a hit: its damage, and a beaten foe's unit gone 168 frames later (60 hurt, 30, then subsetevt_dead_core's 78) */
s32 BattlePreCheckDamage(BattleUnit* a, BattleUnit* t, BattleUnitPart* p, BattleWeapon* w, u32 f) {
    (void)a; (void)t; (void)p; (void)w; (void)f;
    return 1;
}
s32 BattleCheckDamage(BattleUnit* a, BattleUnit* t, BattleUnitPart* p, BattleWeapon* w, s32 f) {
    (void)a; (void)p; (void)f;
    sHits++;
    sLeftHits += w == &sWeaponRemoteLate;
    t->currentHp -= (s16)(w == &sWeaponRemote ? 5 : 3);
    if (t->currentHp <= 0) {
        t->currentHp = 0;
        sDies[t->unitId] = sNow + 168;
    }
    return 1;
}
s32 BattleActionCommandGetPrizeLv(BattleWork* wp, BattleUnit* u, s32 v) { (void)wp; (void)u; (void)v; return 0; }

/* --- the script's command and walks */
static int sGood = 1; /* the presses land */
USER_FUNC(t_nothing) { return EVT_RETURN_DONE; }
USER_FUNC(t_SetupAC) { return EVT_RETURN_DONE; }
USER_FUNC(t_StartAC) { return isFirstCall ? (event->userdata[0] = 22, EVT_RETURN_BLOCK) : --event->userdata[0] > 0 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE; }
USER_FUNC(t_AcPress) { return isFirstCall ? (event->userdata[0] = 40, EVT_RETURN_BLOCK) : --event->userdata[0] > 0 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE; }
USER_FUNC(t_ResultAC) { return EVT_RETURN_DONE; }
USER_FUNC(t_GetResultAC) { evtSetValue(event, event->args[0], sGood ? 2 : 1); return EVT_RETURN_DONE; }
USER_FUNC(t_AcOutput) { evtSetValue(event, event->args[1], 100); return EVT_RETURN_DONE; }
USER_FUNC(t_AcDifficulty) { evtSetValue(event, event->args[event->args[0] == BTL_UNIT_SELF ? 1 : 0], 0); return EVT_RETURN_DONE; }
USER_FUNC(t_Weapon) { evtSetValue(event, event->args[1], (EvtWord)sWeapon); return EVT_RETURN_DONE; }
USER_FUNC(t_Pay) { sPaid++; return EVT_RETURN_DONE; }
USER_FUNC(t_Audience) { sBooed += evtGetValue(event, event->args[1]) < 0; return EVT_RETURN_DONE; }
USER_FUNC(t_Move) {
    BattleUnit* u = sWork.units[event->unitId];
    if (isFirstCall) {
        const float dx = evtGetValue(event, event->args[1]) - u->position.x, dy = evtGetValue(event, event->args[2]) - u->position.y;
        event->userdata[0] = (s32)(sqrtf(dx * dx + dy * dy) / PIXL_FLY_SPEED);
    }
    if (event->userdata[0]-- > 0) {
        return EVT_RETURN_BLOCK;
    }
    u->position.x = evtGetValue(event, event->args[1]);
    u->position.y = evtGetValue(event, event->args[2]);
    return EVT_RETURN_DONE;
}
#define NOTHING(n) USER_FUNC(n) { return EVT_RETURN_DONE; }
NOTHING(evt_btl_camera_set_mode)
NOTHING(evt_btl_camera_set_homing_unitparts)
NOTHING(evt_btl_camera_set_moveSpeedLv)
NOTHING(evt_btl_camera_set_zoom)
NOTHING(evt_btl_camera_shake_h)
NOTHING(evt_eff64)
NOTHING(evt_audience_ap_recovery)
EVT_BEGIN(btldefaultevt_SuitoruBadgeEffect) RETURN EVT_END()

/* --- what else the files ask */
const PixlDef* pixlDef(int which) {
    return which == PIXL_BOOMER ? &gPixl_boomer : which == PIXL_BARRY ? &gPixl_barry : which == PIXL_THOREAU ? &gPixl_thoreau : NULL;
}
void* mapalloc_base_ptr;
void* __memAlloc(HEAP_TYPE heap, u32 size) { (void)heap; return calloc(1, size); }
void marioStSystemLevel(s32 level) { (void)level; }
void evt_msg_init(void) {}
void portApEvtBegin(EventEntry* e) { (void)e; }
void portApEvtEnd(void) {}
void portApEvtCommand(EventEntry* e, const void* a, int n) { (void)e; (void)a; (void)n; }
void portCoopNpcTargetBegin(EventEntry* e) { (void)e; }
void portCoopNpcTargetEnd(void) {}
void portStateSyncBattleEvtBegin(EventEntry* e) { (void)e; }
void portStateSyncBattleEvtEnd(void) {}
void portStateSyncNpcTargetBegin(EventEntry* e) { (void)e; }
void portStateSyncNpcTargetEnd(void) {}
void portTroubleEvtBegin(EventEntry* e) { (void)e; }
void portTroubleEvtEnd(void) {}
int gPortDmLive;
void* portOpenChildScript(EventEntry* e, void* script) { (void)e; return script; }
int portTroubleCompare(int cur, int want) { (void)want; return cur; }
void portTroubleSwitchMark(const void* e, int depth, int on) { (void)e; (void)depth; (void)on; }
int portTroubleSwitchMarked(const void* e, int depth) { (void)e; (void)depth; return 0; }
void portTraceCmd(void) {}
void portKoAt0TargetsNow(BattleUnit* a) { (void)a; }
void portAcFramesTarget(void) {}
void portPm64HitLog(BattleUnit* a, BattleUnit* t, s32 hp, s32 total, s32 res, s32 element) { (void)a; (void)t; (void)hp; (void)total; (void)res; (void)element; }
int pixlSfx(const char* n, const char* t) { (void)n; (void)t; return 0; }
/* models put in the world: one kept drawn stays until it is ended, any other ends by itself */
static int sModels, sStray;
static char sKept[256];
int pixlFxModel(const char* m, const char* a, const float p[3], float s, float r) { (void)m; (void)a; (void)p; (void)s; (void)r; return sModels++ & 255; }
void pixlFxModelKeep(int h) { sKept[h] = 1; }
void pixlFxModelMove(int h, const float p[3]) { (void)p; sStray += !sKept[h]; }
void pixlFxModelEnd(int h) { sStray += !sKept[h]; sKept[h] = 0; }
int pixlSfxAt(const char* n, const char* t, const float p[3]) { (void)n; (void)t; (void)p; return 0; }
static int kept(void) {
    int i, n = 0;
    for (i = 0; i < 256; i++) {
        n += sKept[i];
    }
    return n;
}
int portMemberOfPixl(int which) { (void)which; return 0; }
const char* portSpmPixlName(int which) { return which == PIXL_BOOMER ? "Boomer" : which == PIXL_BARRY ? "Barry" : "Thoreau"; }
int* portSettingsDeclare(const char* k, int def, int lo, int hi) { static int v = 1; (void)k; (void)def; (void)lo; (void)hi; return &v; }

/* --- the test's battle */
static int sBad, sDone;
static void ok(int good, const char* what) {
    sDone++;
    if (!good) {
        sBad++;
        printf("FAILED: %s\n", what);
    }
}

static BattleUnit* put(int i, int kind, int ally, int hp, float x) {
    BattleUnit* u = calloc(1, sizeof(*u));
    u->parts = calloc(1, sizeof(*u->parts));
    u->parts->kindPartParams = &sKindPart;
    u->parts->owner = u;
    u->parts->attributes = PART_ATTR_MAIN;
    u->parts->poseId = u->parts->handle = -1;
    u->kindParams = &sKind;
    u->currentKind = kind;
    u->alliance = (s8)ally;
    u->unitId = i;
    u->currentHp = u->maxHp = (s16)hp;
    u->width = 20, u->height = 30;
    u->scale.x = u->scale.y = u->scale.z = 1.0f;
    u->position.x = u->homePosition.x = x;
    u->faceDirection = ally ? -1 : 1;
    sWork.units[i] = u;
    sDies[i] = 0;
    return u;
}

static void unitsGo(void) {
    int i;
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        if (sWork.units[i] != NULL) {
            BtlUnit_Delete(sWork.units[i]);
        }
    }
}

/* a battle starts (Btl_UnitSetup): Mario, the Pixl, foes with these HP */
static void battle(int pixl, int a, int b, int c) {
    const int hp[3] = {a, b, c};
    int i;
    unitsGo();
    memset(&sWork.weaponTargets, 0, sizeof(sWork.weaponTargets));
    evtmgrInit();
    sPixl = pixl;
    put(0, 1, 0, 1, 0.0f);
    put(1, UNIT_MARIO, 0, 50, -95.0f);
    put(2, UNIT_KOOPS, 0, 30, -140.0f);
    for (i = 0; i < 3; i++) {
        if (hp[i] > 0) {
            put(3 + i, 2, 1, hp[i], 40.0f + 40.0f * i);
        }
    }
    pixlBtlStart();
}

static void frames(int n) {
    int i;
    while (n-- > 0) {
        sNow++;
        for (i = 0; i < BATTLE_UNIT_MAX; i++) {
            if (sWork.units[i] != NULL && sDies[i] != 0 && sNow >= sDies[i]) {
                sDies[i] = 0;
                BtlUnit_Delete(sWork.units[i]);
            }
        }
        if (sNow % 14 == 0) {
            pixlAnimEnded(2, 1);
        }
        evtmgrMain();
    }
}

/* every foe a target, front to back */
static void foesListed(BattleWorkWeaponTargets* t, BattleWeapon* w) {
    int i;
    memset(t, 0, sizeof(*t));
    t->weapon = w;
    for (i = 3; i < BATTLE_UNIT_MAX; i++) {
        if (sWork.units[i] != NULL) {
            t->targets[t->numTargets].unitIdx = (s16)i;
            t->targets[t->numTargets].partIdx = 1;
            t->targetIndices[t->numTargets] = t->numTargets;
            t->numTargets++;
        }
    }
}
BOOL BattleSamplingEnemy(BattleWorkWeaponTargets* t, BattleWeapon* w, s32 id, s8 b, u32 c, u32 p, s8 dir) {
    (void)id; (void)b; (void)c; (void)p; (void)dir;
    foesListed(t, w);
    return t->numTargets > 0;
}

/* the Pixl's move on foe `on` (0 first; every foe for a move on all) begins: its script's id */
static int begin(const PixlDef* d, int slot, int on) {
    BattleWorkWeaponTargets* t = &sWork.weaponTargets;
    EventEntry* e;
    sWeapon = d->moves[slot].weapon;
    foesListed(t, sWeapon);
    if (sWeapon->targetClassFlags & TARGET_CLASS_ONLY_MARIO) {
        t->targets[0].unitIdx = 1;
        t->numTargets = 1;
    }
    t->currentTarget = (s8)on;
    sPaid = sBooed = sHits = sLeftHits = 0;
    e = evtEntry(sWeapon->attackEvtScript, 10, 0);
    e->unitId = 2;
    return e->eventId;
}

/* ... and runs to its end; the frames it took */
static int move(const PixlDef* d, int slot, int on) {
    const int id = begin(d, slot, on);
    int n = 0;
    while (evtCheckID(id) && n < 3000) {
        frames(1);
        n++;
    }
    ok(n < 3000, "a move ends");
    pixlBtlAfterMove(sWork.units[2]);
    return n;
}

static int home(void) { return fabsf(sWork.units[2]->position.x - sWork.units[2]->homePosition.x) < 1.0f; }
static int spiky(void) { return (sWork.units[1]->parts->counterAttributes & COUNTER_ATTR_TOP_SPIKY) != 0; }
static void defense(int turns) {
    sWork.units[1]->defChangeTurns = (s8)turns;
    sWork.units[1]->defChangeStrength = (s8)(turns > 0);
}

int main(int argc, char** argv) {
    enum { BLAST, CHAIN, REMOTE, BURST, BARRIER = 1, TOSS = 2 };
    const int only = argc > 1 ? atoi(argv[1]) : 0;
    int i, id;
    sKindPart.partNum = 1;

    /* 1: Remote Blast on a weak foe that never acted; next turn's Chain Blast blows him first */
    for (i = 0; i < 3 && (only == 0 || only == 1); i++) {
        const int hp[3] = {i == 0 ? 2 : 20, i == 1 ? 2 : 20, i == 2 ? 2 : 20};
        battle(PIXL_BOOMER, hp[0], hp[1], hp[2]);
        move(&gPixl_boomer, REMOTE, i);
        ok(pixlBtlPlantedOut(sWork.units[2]) && !home(), "planted at the foe");
        move(&gPixl_boomer, CHAIN, 0);
        frames(200);
        ok(sLeftHits == 1 && sWork.units[3 + i] == NULL, "the left blast beats the weak foe");
        ok(sHits == 3, "the other two are hopped on, the beaten one passed over");
        ok(home(), "and Boomer is home");
    }
    if (only == 0 || only == 1) {
        battle(PIXL_BOOMER, 2, 0, 0);
        move(&gPixl_boomer, REMOTE, 0);
        move(&gPixl_boomer, CHAIN, 0);
        ok(sHits == 1 && sPaid == 0 && sBooed == 0, "the only foe beaten by the left blast: the move ends there, unpaid");
        battle(PIXL_BOOMER, 20, 2, 0);
        move(&gPixl_boomer, REMOTE, 1);
        move(&gPixl_boomer, BLAST, 1);
        ok(sHits == 1 && sPaid == 0, "Boomer Blast on it: the same");
        battle(PIXL_BOOMER, 20, 2, 20);
        move(&gPixl_boomer, REMOTE, 1);
        move(&gPixl_boomer, BURST, 0);
        ok(sHits == 3 && home(), "Pixl Burst: the two others");
        battle(PIXL_BOOMER, 20, 20, 20);
        move(&gPixl_boomer, CHAIN, 0);
        ok(sHits == 3 && sPaid == 1 && home(), "Chain Blast alone: all three");
    }

    /* 2: the arm ends with the battle, with the foe and with Boomer */
    if (only == 0 || only == 2) {
        battle(PIXL_BOOMER, 20, 20, 0);
        move(&gPixl_boomer, REMOTE, 0);
        battle(PIXL_BOOMER, 20, 20, 0);
        ok(pixlBtlEnemyAttack(3) == 0, "the next battle: the first foe acts");
        move(&gPixl_boomer, BLAST, 1);
        ok(sLeftHits == 0 && sHits == 1, "and Boomer's move has no blast before it");

        battle(PIXL_BOOMER, 20, 20, 0);
        move(&gPixl_boomer, REMOTE, 0);
        BtlUnit_Delete(sWork.units[3]); /* (Mario beat it) */
        ok(home() && !pixlBtlPlantedOut(sWork.units[2]), "his foe gone: Boomer is home again");
        put(3, 2, 1, 20, 40.0f); /* (another called in, in its slot) */
        ok(pixlBtlEnemyAttack(3) == 0, "a foe that came in its place acts");

        battle(PIXL_BOOMER, 20, 20, 0);
        move(&gPixl_boomer, REMOTE, 0);
        BtlUnit_Delete(sWork.units[2]); /* (changed out, and back) */
        put(2, UNIT_KOOPS, 0, 30, -140.0f);
        ok(pixlBtlEnemyAttack(3) == 0, "Boomer changed out: his foe acts");

        battle(PIXL_BOOMER, 20, 20, 0);
        move(&gPixl_boomer, REMOTE, 0);
        ok(pixlBtlEnemyAttack(4) == 0, "another foe acts");
        ok(pixlBtlEnemyAttack(3) == 1, "the planted one is stopped");
        frames(120);
        ok(sWork.units[3]->currentHp == 15 && home(), "and hit for 5, Boomer home");
        ok(pixlBtlEnemyAttack(3) == 0, "once");

        battle(PIXL_BOOMER, 20, 20, 0);
        move(&gPixl_boomer, REMOTE, 0);
        sWork.units[2]->currentHp = 0;
        ok(pixlBtlEnemyAttack(3) == 0 && home(), "Boomer beaten: no blast");
    }

    /* 3: Barry's Barrier: spikes on Mario as long as its Defense */
    if (only == 0 || only == 3) {
        battle(PIXL_BARRY, 20, 20, 0);
        for (i = 0; i < 2; i++) {
            move(&gPixl_barry, BARRIER, 0);
            defense(2);
            pixlBtlEnemyAttack(3);
            ok(spiky(), i == 0 ? "Barrier: Mario is spiky" : "and in the next battle too");
            battle(PIXL_BARRY, 20, 20, 0);
        }
        defense(2);
        pixlBtlEnemyAttack(3);
        ok(!spiky(), "another battle's Defense, no Barrier: no spikes");

        battle(PIXL_BARRY, 20, 20, 0);
        move(&gPixl_barry, BARRIER, 0);
        battle(PIXL_BARRY, 20, 20, 0); /* (won before a foe acted) */
        defense(2);
        pixlBtlEnemyAttack(3);
        ok(!spiky(), "a Barrier of a battle won at once gives none in the next");

        battle(PIXL_BARRY, 20, 20, 0);
        move(&gPixl_barry, BARRIER, 0);
        defense(2);
        pixlBtlEnemyAttack(3);
        BtlUnit_Delete(sWork.units[2]); /* (Change Partner) */
        put(2, UNIT_FLURRIE, 0, 30, -140.0f);
        pixlBtlEnemyAttack(4);
        ok(spiky(), "Barry changed out: they stay with the Defense");
        defense(0);
        pixlBtlEnemyAttack(3);
        ok(!spiky(), "and end with it");
    }

    /* 4: Thoreau's block: up while he tosses it, gone with a toss cut short, with him and with the battle */
    if (only == 0 || only == 4) {
        sStray = 0;
        battle(PIXL_THOREAU, 20, 20, 20);
        move(&gPixl_thoreau, TOSS, 0);
        ok(sHits == 3 && sPaid == 1 && home() && kept() == 0, "Block Toss: three hit, the block shattered");

        for (i = 0; i < 4; i++) {
            battle(PIXL_THOREAU, 20, 20, 20);
            id = begin(&gPixl_thoreau, TOSS, 0);
            frames(30);
            ok(evtCheckID(id) && kept() == 1, "his block is up");
            if (i == 0) {
                BtlUnit_Delete(sWork.units[5]); /* (a foe that fled) */
                ok(kept() == 1, "a foe gone doesn't take it");
            }
            evtDeleteID(id); /* (the script goes in the middle: its end never runs) */
            if (i == 0) {
                pixlBtlMoveCut(sWork.units[2]);
                ok(kept() == 0, "the toss cut short by a hit: gone");
            } else if (i == 1) {
                BtlUnit_Delete(sWork.units[2]);
                ok(kept() == 0, "Thoreau gone: gone with him");
            } else if (i == 2) {
                unitsGo();
                ok(kept() == 0, "the battle's end: not left in the field");
            } else {
                pixlBtlStart();
                ok(kept() == 0, "nor in a battle that starts");
            }
        }
        battle(PIXL_THOREAU, 20, 20, 0);
        move(&gPixl_thoreau, TOSS, 0);
        ok(sHits == 2 && kept() == 0 && sStray == 0, "and the next toss has its own, ended once");
    }
    printf("pixl_battle_test: %d checks, %d failed\n", sDone, sBad);
    return sBad != 0;
}

/* the maths of a dive (port_prefix.h), here the C library's */
#undef sin
#undef cos
#undef atan2
double sin(double);
double cos(double);
double atan2(double, double);
double ttyd_sin(double x) { return sin(x); }
double ttyd_cos(double x) { return cos(x); }
double ttyd_atan2(double y, double x) { return atan2(y, x); }
