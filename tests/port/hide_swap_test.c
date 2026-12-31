/* Native test: a partner picked over another while both hide in the floor (Vivian's Veil, Screamy's Shade on her
 * engine) never leaves Mario there. The game's own hide and goodbye (party_vivian.c, party.c), Luigi's partners' places
 * and Screamy (luigi_partners_pc.c, luigi_screamy_pc.c) and the question who is out (host_jobs_pc.c) play it. Then the
 * same with Flurrie's gust (party_cloud.c) and Hayzee, who walks on her place (luigi_hayzee_pc.c):
 * 1. Screamy to Vivian and Vivian to Screamy: the one out rises with Mario, goes, and the place is the picked one's.
 * 2. Luigi's partners turned off while Screamy hides: he stays until the hide is over.
 * 3. A look put on and taken back in the menu while they hide: the same partner stays out, still hiding.
 * 4. Hayzee taken off and put back before he has gone, or in the middle of his belt: he walks on, never floats like
 *    Flurrie, and leaves his own way. Flurrie picked over him: he walks until he has gone, she flies.
 * 5. Luigi's partners turned on in the middle of Flurrie's gust, Hayzee on her place: she blows it to its end, Mario is let
 *    go, and only then Hayzee comes. */
#include "../../port/src/common/luigi_partners_pc.c"
#undef PORT_HOOK

#include "driver/camdrv.h"
#include "eff/eff_ripple.h"
#include "eff/n64/eff_kumokumo_n64.h"
#include "party/party_cloud.h"
#include "party/party_kuribo.h"
#include "party/party_motion.h"
#include "party/party_vivian.h"
#include "port/hook_slot.h"
#include "port/players.h"
#include "unit/party/unit_party_clauda.h"

extern PartyEntry* partyPtrTbl[PORT_PARTY_SLOTS];
extern void partyChgRunMode(PartyEntry* party, s32 mode);

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static MarioWork sMario;
static PouchData sPouch;
static AnimationPoseData sPose; /* the model of the partner out */
static AnimationPose sAnimPose;
BattleUnitKind unitdata_Party_Clauda = {0}; /* (Hayzee's unit in battle starts from hers: not played here) */
static int sSetting = 1, sRises, sKills, sBad, sWorn /* who is worn on Vivian's place: 0 herself, else one of Luigi's */;
static int sWorn5 /* on Flurrie's */, sWalks, sFlies;
static void (*sFrame[8])(void);
static int sFrames;

/* --- the port and the game around them --- */
PortHookSlot portHookSlots[PORT_HOOK_COUNT];
void portHookInit_src_party_party_vivian(void);
void portModHostAddHook(int kind, int slot, void* fn) {
    PortHookSlot* s = &portHookSlots[slot];
    if (slot == kSlot_marioStMain) {
        sFrame[sFrames++] = (void (*)(void))fn;
        return;
    }
    (kind == 0 ? s->pre : s->post)[kind == 0 ? s->preCount++ : s->postCount++] = fn;
    s->active = 1;
}
void* __memAlloc(s32 heap, u32 size) { return (void)heap, calloc(1, size); }
void __memFree(s32 heap, void* p) { (void)heap, free(p); }
MarioWork* marioGetPtr(void) { return &sMario; }
s32 marioGetPartyId(void) { return partyPtrTbl[0] != NULL ? 0 : -1; }
s32 marioGetParty(void) { return partyPtrTbl[0] != NULL ? partyPtrTbl[0]->currentMemberId : 0; }
s32 marioGetExtraPartyId(void) { return -1; }
s32 seqGetSeq(void) { return SEQ_GAME; }
PouchData* pouchGetPtr(void) { return &sPouch; }
u32 marioStGetSystemLevel(void) { return 0; }
int portLuigiFriendsFit(void) { return 1; }
int portGameplus(const char* key) { return strcmp(key, "luigi_partners") == 0 && sSetting; }
int portMemberOfLuigi(int f) { return f >= 1 && f < PORT_SL_FRIENDS ? 28 + f : 0; }
int portMemberLuigi(int m) { return m > 28 ? m - 28 : 0; }
int portMemberEngine(int m) {
    return m == 28 + PORT_SL_FRIEND_SCREAMY ? 6 : m == 28 + PORT_SL_FRIEND_HAYZEE ? 5 : m > 28 ? 1 : m;
}
int portMemberAvailable(int m) { return m < 8 || sSetting; }
int portMemberSceneHeld(int engine) { return (void)engine, 0; }
int portMemberWorn(int engine) {
    const int f = !sSetting ? 0 : engine == 6 ? sWorn : engine == 5 ? sWorn5 : 0;
    return f != 0 ? 28 + f : engine;
}
void portMemberWornGet(unsigned char out[8]) {
    memset(out, 0, 8);
    out[4] = (unsigned char)(sWorn5 != 0 ? PORT_SL_WORN_CODE(sWorn5) : 0);
    out[5] = (unsigned char)(sWorn != 0 ? PORT_SL_WORN_CODE(sWorn) : 0);
}
const PortSlFriend* portSlFriendBlooey(void) { return NULL; }
const PortSlFriend* portSlFriendJerry(void) { return NULL; }
const PortSlFriend* portSlFriendTorque(void) { return NULL; }
const PortSlFriend* portSlFriendPatty(void) { return NULL; }
void portMemberRegisterMoves(int first, int last, PortMemberMovesFn fn) { (void)first, (void)last, (void)fn; }
const char* portMemberName(int m) {
    return m == 28 + PORT_SL_FRIEND_SCREAMY ? "Screamy" : m == 28 + PORT_SL_FRIEND_HAYZEE ? "Hayzee" : "?";
}
int portLuigiPattyModel(void) { return 0; }
void portMemberRegisterUnit(int m, const BattleUnitSetup* setup) { (void)m, (void)setup; }
int portLuigiHostJobAllowed(int friendId) { return (void)friendId, 1; }
void portLuigiFriendsModels(void) {}
void portLuigiSetStoryAnim(const char* name) { (void)name; }
void portLuigiJoinRegister(void) {}
void portLuigiRankRegister(void) {}
void portMemberMigrate(void) {}
const char* portSlFriendIconOf(int f) { return (void)f, NULL; }
int pixlOut(void) { return 0; }
void L_partyForceSlitOff(PartyEntry* p) { (void)p; }
void partyChgMot(PartyEntry* p, s32 m) { (void)p, (void)m; }
void partyChgMoveMode(PartyEntry* p, s32 m) { p->moveMode = (u8)m; }
void partyClearJumpPara(PartyEntry* p) { (void)p; }
const char* portKeepStr(const char* s) { return s; }
s32 partyGetHp(PartyId id) { return (void)id, 10; }
const char* portCoopSlotPose(int slot, int id, int pose) { return (void)slot, (void)id, (void)pose, NULL; }
BOOL marioChkKey(void) { return TRUE; }
s32 marioKeyOffChk(void) { return 0; }
s32 marioCtrlOffChk(void) { return 0; }
void marioChgMot(s32 mot) { sMario.currMotionId = mot; }
void marioChgSmallJumpMotion(void) { sMario.currMotionId = MARIO_MOTION_STAY, sRises++; }
void marioAdjustMoveDir(void) {}
s32 marioAnimeId(void) { return 0; }
BOOL marioPaperOn(const char* n) { return (void)n, TRUE; }
void marioPaperOff(void) {}
void marioChgPaper(const char* n) { (void)n; }
void marioChgPose(const char* n) { (void)n; }
HitEntry* marioSearchGround(f32* x, f32* y, f32* z, f32 up, f32 down) { return (void)x, (void)y, (void)z, (void)up, (void)down, NULL; }
void marioGetScreenPos(Vec p, f32* x, f32* y, f32* z) { (void)p, *x = *y = *z = 0.0f; }
static void leaves(void) { /* (partyKill's: the engine's exit, then gone) */
    PartyEntry* p = partyPtrTbl[0];
    if (p != NULL && partyDataTbl[p->currentMemberId].exit_func != NULL) {
        partyDataTbl[p->currentMemberId].exit_func(p);
    }
    partyPtrTbl[0] = NULL;
}
void marioPartyKill(void) { leaves(), sKills++; }
s32 marioPartyEntry(s32 id);
AnimationPoseData* animPoseGetAnimBaseDataPtr(s32 id) { return (void)id, &sPose; }
AnimationPose* animPoseGetAnimPosePtr(s32 id) { return (void)id, &sAnimPose; }
void animPoseSetLocalTime(s32 id, f32 t) { (void)id, (void)t; }
void animPoseSetPaperAnimGroup(s32 id, const char* g, BOOL v) { (void)id, (void)g, (void)v; }
s32 animPaperPoseEntry(const char* g, s32 k) { return (void)g, (void)k, 1; }
void animPaperPoseRelease(s32 id) { (void)id; }
const char* portCosmeticFindAnim(AnimationPoseData* d, const char* name) { return (void)d, name; }
EffectEntry* effRippleEntry(s32 k, f32 x, f32 y, f32 z) {
    static EffectEntry e;
    return (void)k, (void)x, (void)y, (void)z, e.flags = 1, &e;
}
void effRippleSetPosition(EffectEntry* e, f32 x, f32 y, f32 z) { (void)e, (void)x, (void)y, (void)z; }
void effRippleSetCamId(EffectEntry* e, s32 c) { (void)e, (void)c; }
s32 psndSFXOn_3D(const char* n, Vec* p) { return (void)n, (void)p, 0; }
s32 psndSFXOn(const char* n) { return (void)n, 0; }
void psndSFXOff(s32 id) { (void)id; }
BOOL psndSFXChk(s32 id) { return (void)id, 0; }
void psndSFX_pit(s32 id, s16 p) { (void)id, (void)p; }
s32 sysMsec2Frame(s32 ms) { return ms * 60 / 1000; }
f32 angleABf(f32 a, f32 b, f32 c, f32 d) { return (void)a, (void)b, (void)c, (void)d, 0.0f; }
f32 distABf(f32 a, f32 b, f32 c, f32 d) { return (void)a, (void)b, (void)c, (void)d, 0.0f; }
f32 revise360(f32 a) { return a; }
f32 toMovedir(f32 a) { return a; }
f32 toMovedirSimple(f32 a) { return a; }
double ttyd_sin(double x) { return x * 0.0; } /* (which way they face: no matter here) */
double ttyd_cos(double x) { return x * 0.0; }
double ttyd_hypot(double x, double y) { return sqrt(x * x + y * y); }
void movePos(f32* x, f32* z, f32 v, f32 dir) { (void)x, (void)z, (void)v, (void)dir; }
void sincosf(f32* s, f32* c, f32 a) { (void)a, *s = 0.0f, *c = 1.0f; }
/* (the gust: her breath's effect, its rays that meet nothing) */
EffectEntry* effKumokumoN64Entry(s32 k, s32 t, f32 x, f32 y, f32 z, f32 a, f32 b, f32 c) {
    static EffectEntry e;
    static EffKumokumoN64Particle p[4];
    return (void)k, (void)x, (void)y, (void)z, (void)a, (void)b, (void)c, (void)t, e.flags = 1, e.userdata = p, &e;
}
void effSoftDelete(EffectEntry* e) { e->flags = 0; }
EffectEntry* effOnpuN64Entry(s32 k, f32 x, f32 y, f32 z) { return (void)k, (void)x, (void)y, (void)z, NULL; }
EffectEntry* effFlowerN64Entry(s32 k, f32 x, f32 y, f32 z, s32 t) { return (void)k, (void)x, (void)y, (void)z, (void)t, NULL; }
EffectEntry* effFallLeafN64Entry(s32 k, f32 x, f32 y, f32 z, s32 t) { return (void)k, (void)x, (void)y, (void)z, (void)t, NULL; }
HitEntry* hitCheckFilter(HitFilterCallback f, f32* x, f32* y, f32* z, f32* d, f32* nx, f32* ny, f32* nz, f32 px, f32 py, f32 pz, f32 vx,
                         f32 vy, f32 vz) {
    return (void)f, (void)x, (void)y, (void)z, (void)d, (void)nx, (void)ny, (void)nz, (void)px, (void)py, (void)pz, (void)vx,
           (void)vy, (void)vz, NULL;
}
int portRemakeRoadGust(int side) { return (void)side, 0; }
void partyChkGnd(PartyEntry* p) { (void)p; }
void partyMoveWalk(PartyEntry* p) { (void)p, sWalks++; }
void partyMoveFlyInit(PartyEntry* p, s32 k) { (void)p, (void)k; }
void partyFlyMain(PartyEntry* p) { (void)p, sFlies++; }

/* --- the partner out, and the frames --- */
static PartyEntry sEntry[2];
s32 marioPartyEntry(s32 id) {
    PartyEntry* p = &sEntry[partyPtrTbl[0] == &sEntry[0]];
    memset(p, 0, sizeof(*p));
    p->flags = PARTY_FLAG_IS_ACTIVE;
    p->currentMemberId = (s8)id;
    p->playerPtr = &sMario;
    p->paperPoseId = -1;
    p->camId = 4;
    snprintf(sPose.fileName, sizeof(sPose.fileName), "%s", partyDataTbl[id].name);
    partyPtrTbl[0] = p;
    partyDataTbl[id].init_func(p);
    partyChgRunMode(p, 2);
    return 0;
}

static void frames(int n) {
    while (n-- > 0) {
        PartyEntry* p = partyPtrTbl[0];
        int i;
        if (p != NULL && p->runMode == 3) { /* (partyMain's run modes 3, 8 and 14) */
            p->flags |= PARTY_FLAG_IS_BEING_USED;
            partyDataTbl[p->currentMemberId].use_func(p);
        } else if (p != NULL && p->runMode == 8) {
            partyDataTbl[p->currentMemberId].bye_func(p);
        } else if (p != NULL && p->runMode == 14) {
            leaves();
        } else if (p != NULL && p->runMode == 2 && p->currentMemberId == 5) { /* (how Flurrie's place follows) */
            partyDataTbl[5].move_func(p);
        }
        for (i = 0; i < sFrames; i++) {
            sFrame[i]();
        }
    }
}

/* X, and in the floor */
static void hide(const char* what) {
    int n;
    sRises = sKills = 0;
    partyChgRunMode(partyPtrTbl[0], 3);
    for (n = 0; n < 200 && vivianGetStatus() != 2; n++) {
        frames(1);
    }
    if (vivianGetStatus() != 2 || sMario.currMotionId != MARIO_MOTION_VIVIAN) {
        printf("%s: he never got into the floor (state %d, motion %d)\n", what, (int)vivianGetStatus(), sMario.currMotionId);
        sBad++;
    }
}

static void check(int ok, const char* what, const char* why) {
    if (!ok) {
        printf("%s: %s\n", what, why);
        sBad++;
    }
}

/* the wheel's pick on the same place: the new worn word and the hold, then the game's own switch (win_main.c 100-102) */
static void pick(const char* what, int to) {
    const int was = sWorn;
    int n;
    sWorn = to;
    portLuigiSlotLook(0, was != 0 ? was : -1);
    frames(2);
    partyChgRunMode(partyPtrTbl[0], 8);
    for (n = 0; n < 600 && partyPtrTbl[0] != NULL; n++) {
        frames(1);
    }
    check(partyPtrTbl[0] == NULL, what, "the one out never went: Mario stays in the floor, the pick never ends");
    check(sRises == 1 && sMario.currMotionId != MARIO_MOTION_VIVIAN, what, "Mario was left in the hide's motion");
    if (partyPtrTbl[0] != NULL) {
        partyPtrTbl[0] = NULL;
    }
    portLuigiSlotLook(0, 0);
    marioPartyEntry(6);
    frames(3);
    check(sKills == 0, what, "the partner was taken away at once, not by the switch");
    check(portSlFriendOut(6) == (to != 0 ? portSlGetFriend(to) : NULL), what, "the place isn't the picked one's");
    check((partyDataTbl[6].use_func == vivian_use) == (to == 0), what, "the field move isn't the picked one's");
    sMario.currMotionId = MARIO_MOTION_STAY;
}

/* X held on Flurrie's place, until the gust blows (hers, or in Hayzee's belt) */
static void gust(const char* what) {
    int n;
    sRises = sKills = 0;
    sGp.button[0] = PAD_BUTTON_X;
    partyChgRunMode(partyPtrTbl[0], 3);
    for (n = 0; n < 200 && partyPtrTbl[0]->useMotionId != 12; n++) {
        frames(1);
    }
    check(partyPtrTbl[0]->useMotionId == 12 && sMario.currMotionId == MARIO_MOTION_CLOUD, what, "the gust never blew");
}

/* whoever is out on Flurrie's place follows now: walking (Hayzee) or flying (she) */
static void follows(const char* what, int walks) {
    sWalks = sFlies = 0;
    frames(3);
    check(walks ? sWalks == 3 && sFlies == 0 : sFlies == 3 && sWalks == 0, what,
          walks ? "Hayzee doesn't walk: he floats like Flurrie" : "Flurrie doesn't fly");
    check((partyDataTbl[5].exit_func == cloud_exit) == !walks, what, "the way out isn't the one's who is out");
    check((partyDataTbl[5].init_func == cloud_init) == !walks, what, "the entry isn't the one's who is out");
}

/* Hayzee and Flurrie on her place */
static void flurriesPlace(void) {
    const char* what = "Hayzee's look taken off and put back before he had gone";
    int n;
    sSetting = 1;
    sWorn = 0;
    sWorn5 = PORT_SL_FRIEND_HAYZEE;
    sPouch.partyData[5].flags = POUCH_PARTY_FLAG_JOINED;
    partyPtrTbl[0] = NULL;
    frames(2);
    marioPartyEntry(5);
    follows("Hayzee comes", 1);
    sWorn5 = 0;
    portLuigiSlotLook(0, PORT_SL_FRIEND_HAYZEE);
    frames(2);
    sWorn5 = PORT_SL_FRIEND_HAYZEE;
    portLuigiSlotLook(0, 0);
    frames(2);
    follows(what, 1);

    what = "Luigi's partners off and on again in Hayzee's belt";
    gust(what);
    sSetting = 0;
    frames(5);
    sSetting = 1;
    frames(5);
    check(partyPtrTbl[0]->useMotionId == 12 && portSlFriendOut(5) == portSlFriendHayzee(), what, "the belt was cut off");
    sGp.button[0] = 0;
    frames(60);
    check(sMario.currMotionId == MARIO_MOTION_STAY && partyPtrTbl[0]->useStruct == NULL, what, "Mario stays braced");
    check(sKills == 0, what, "Hayzee was taken away");
    follows(what, 1);

    what = "Hayzee to Flurrie";
    sWorn5 = 0;
    portLuigiSlotLook(0, PORT_SL_FRIEND_HAYZEE);
    frames(1);
    sWalks = sFlies = 0;
    frames(3);
    check(sWalks == 3 && sFlies == 0, what, "Hayzee floats like Flurrie as he goes");
    partyChgRunMode(partyPtrTbl[0], 8);
    for (n = 0; n < 200 && partyPtrTbl[0] != NULL; n++) {
        frames(1);
    }
    portLuigiSlotLook(0, 0);
    marioPartyEntry(5);
    follows(what, 0);

    what = "Luigi's partners turned on in Flurrie's gust";
    sSetting = 0;
    sWorn5 = PORT_SL_FRIEND_HAYZEE;
    frames(2);
    gust(what);
    sSetting = 1;
    frames(5);
    check(sKills == 0 && partyPtrTbl[0]->useMotionId == 12 && cloudGetStatus() == 2, what, "her gust was taken off her");
    sGp.button[0] = 0;
    frames(60);
    check(sMario.currMotionId == MARIO_MOTION_STAY, what, "Mario stays braced for a gust nobody blows");
    check(sKills == 1 && strcmp(sPose.fileName, "c_lp_pansy") == 0, what, "Hayzee didn't come once it was over");
    follows(what, 1);
}

int main(void) {
    const char* what;
    setvbuf(stdout, NULL, _IONBF, 0);
    portHookInit_src_party_party_vivian();
    sPouch.partyData[6].flags = POUCH_PARTY_FLAG_JOINED;
    snprintf(sGp.currentMapName, sizeof(sGp.currentMapName), "jin_08");
    portLuigiPartnerRegister();
    marioPartyEntry(6);
    frames(3);

    what = "Vivian to Screamy";
    hide(what);
    pick(what, PORT_SL_FRIEND_SCREAMY);
    what = "Screamy to Vivian";
    hide(what);
    pick(what, 0);
    what = "a look put on and taken back (Vivian out)";
    hide(what);
    sWorn = PORT_SL_FRIEND_SCREAMY;
    portLuigiSlotLook(0, -1);
    frames(5);
    sWorn = 0;
    portLuigiSlotLook(0, 0);
    frames(5);
    check(sKills == 0 && vivianGetStatus() == 2, what, "Vivian isn't hiding with Mario any more");
    pick("and Screamy picked then", PORT_SL_FRIEND_SCREAMY);
    what = "a look put on and taken back (Screamy out)";
    hide(what);
    sWorn = 0;
    portLuigiSlotLook(0, PORT_SL_FRIEND_SCREAMY);
    frames(5);
    sWorn = PORT_SL_FRIEND_SCREAMY;
    portLuigiSlotLook(0, 0);
    frames(5);
    check(sKills == 0 && vivianGetStatus() == 2, what, "Screamy isn't hiding with Mario any more");
    what = "Luigi's partners turned off in the hide";
    sSetting = 0;
    frames(5);
    check(sKills == 0 && vivianGetStatus() == 2, what, "Screamy was taken away with Mario in the floor");
    vivianUnhold(partyPtrTbl[0]);
    frames(200);
    check(sRises == 1 && sMario.currMotionId != MARIO_MOTION_VIVIAN, what, "Mario was left in the hide's motion");
    check(sKills == 1 && strcmp(sPose.fileName, "c_vivian") == 0 && partyDataTbl[6].use_func == vivian_use, what,
          "Vivian didn't come back once the hide was over");
    flurriesPlace();
    printf("hide_swap_test: %s\n", sBad ? "FAILED" : "ok");
    return sBad != 0;
}
