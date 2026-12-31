/* What a save state brings back and what it doesn't, on the game's and the port's real sources (tests/port/
 * state_carry_check.py builds it, each file's data where CMakeLists.txt puts it, and plays its cases; no disc, no game
 * run). A state is a copy of the save states' sections and of the save-state heap; a load puts both back. The second
 * screen's frame does the same with the sections alone. Whatever a file outside them knows of what is inside, or the
 * other way round, must still be true after it:
 *
 *   units   the Pixls' battle units, made once a run, are there after a state older than the first battle
 *   frame   the same made first inside the second screen's frame
 *   dizzy   Dizzy Stomp over Sleepy Stomp's weapon: a battle's retry state, a Game Over, a Retry, the battle's end
 *   remake  Remake balance's numbers: a state made with it off loaded with it on, and the reverse
 *   strike  Torque's and Jerry's first strikes, made and loaded around taking them off
 *   place   a friend's field moves and poses in his host's place, his setting off since the state
 *   step    Hayzee's belt, his place's partner's gust: a state made in it, loaded after its end
 *   prices  the open world's badge costs, a rule's Sleepy Sheep and Pit shop: made with them on, loaded with them off
 *   linked  an item and a badge of Paper Mario's, its game linked since the state
 *   boo     the restored Boo, her setting off or on since the state
 *   picks   the remake's icons of the items that share one, turned on or off since the state
 *   fight   a guest boss's fight (Sticker Star's, Super Paper Mario's, the Dojo's, Dark Boo's, a story boss of Paper
 *           Mario's), its track and a refight's strength, a Shine block's ceremony: made in it, loaded later
 *   files   a model and a texture file of the second screen's, decoded after the state
 *   texts   a text of Luigi's made after the state
 *   seat    a companion drawn as one of Luigi's partners after a room change (no state: the pose pool)
 *   kept    a pose, an effect and a file taken, their places another's since: a Thing's, the Wardrobe's stage, the PM64
 *           bosses' block, the warp page's map
 *   renamed a model whose file has another name inside (a mod's): its pose is taken once, drawn each frame, let go of
 *           (the companions', the echoes', an online ghost's and a costume's too, as drawn over again);
 *           and the Wardrobe's stage with no room in the pool draws nobody else, and its own once there is */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef PART
#error "built by state_carry_check.py, one object a part"
#endif

#define PART_TEST 1
#define PART_GAME 2
#define PART_GAMEPLUS 3
#define PART_TORQUE 4
#define PART_JERRY 5
#define PART_PARTNERS 6
#define PART_LUIGI 7
#define PART_MODEL 8
#define PART_QUIET 9
#define PART_ECHOES 101
#define PART_HUB 102
#define PART_SSGHOST 103
#define PART_COSTUME 104
#define PART_RACE 105
#define PART_RULES 10
#define PART_SSB 11
#define PART_SPMB 12
#define PART_DOJO 13
#define PART_DARKBOO 14
#define PART_THINGS 15
#define PART_WARDROBE 16
#define PART_BLOCK 17
#define PART_WARP 18
#define PART_STORY 19
#define PART_RANKS 20
#define PART_TELLS 21
#define PART_STICKER 22
#define PART_HAYZEE 23

/* ------------------------------------------------------------------ the port's own files, a way into each */
#if PART == PART_GAMEPLUS
#include "../../port/src/common/gameplus_pc.c"
void carryRemake(int on) {
    remakeData(on);
}

#elif PART == PART_TORQUE
#include "../../port/src/common/luigi_torque_pc.c"
void carryTorque(int on) {
    swapped(on);
}

#elif PART == PART_JERRY
#include "../../port/src/common/luigi_jerry_pc.c"
void carryJerry(int on) {
    swapped(on);
}

#elif PART == PART_PARTNERS
#include "../../port/src/common/luigi_partners_pc.c"
void carryPlace(int mask) {
    swapFriends(mask);
}
/* the frame's own question: who is worn now, against who is in place */
void carryPlaceFrame(int wanted) {
    if (wanted != sFriends) {
        swapFriends(wanted);
    }
}

#elif PART == PART_HAYZEE
#define portSlFriendHayzee carryFriendHayzee /* (nobody's asked for here: PART_QUIET's) */
#include "../../port/src/common/luigi_hayzee_pc.c"
static int sGusts;
void cloud_use(PartyEntry* party) { /* (Flurrie's gust, at its last frame) */
    sGusts++;
    party->flags &= ~PARTY_FLAG_IS_BEING_USED;
}
/* the belt begun; or a frame of the move of the partner who is in one: 1 the gust went on, to its end */
int carryBelt(int begin) {
    static PartyEntry party;
    memset(&party, 0, sizeof(party));
    if (begin) {
        sMode = HZ_BELT;
        sBeltT = 40;
        return 0;
    }
    party.currentMemberId = SLOT;
    party.flags = PARTY_FLAG_IS_ACTIVE | PARTY_FLAG_IS_BEING_USED;
    sGusts = 0;
    hayzeeUse(&party);
    return sGusts == 1 && sMode == HZ_IDLE;
}

#elif PART == PART_RULES
#define seqGetSeq handSeq /* (a battle of its own round the stagehand: the test's stand-ins are everyone's) */
#define _battleWorkPointer handBattle
#define BattleGetUnitPtr handUnit
#define BattleGetPartyPtr handPartner
#define BtlUnit_CanActStatus handCanAct
#define portGameplus handGameplus
#define psndSFXOn_3D handSfxOn
#define psndSFXChk handSfxChk
#define psndSFXOff handSfxStop
#define dispCalcZ handCalcZ
#define dispEntry handDispEntry
#include "../../port/src/common/rules_pc.c"
#undef portGameplus
static BattleUnit sFoe, sPartner;
static int sInBattle;
BattleWork* handBattle;
SequenceType handSeq(void) {
    return sInBattle ? SEQ_BATTLE : 0;
}
BattleUnit* handUnit(BattleWork* wp, s32 i) {
    return i == 0 ? &sFoe : i == 1 ? &sPartner : NULL;
}
BattleUnit* handPartner(BattleWork* wp) {
    return &sPartner;
}
BOOL handCanAct(BattleUnit* u) {
    return u != &sPartner; /* (asleep) */
}
int handGameplus(const char* key) {
    extern int portGameplus(const char* key);
    return sInBattle ? !strcmp(key, "rules_tremor_stagehand") : portGameplus(key);
}
s32 handSfxOn(const char* name, Vec* at) {
    return -1;
}
s32 handSfxChk(s32 id) {
    return -1;
}
void handSfxStop(s32 id) {
}
f32 handCalcZ(Vec* at) {
    return 0.0f;
}
void handDispEntry(CameraId cam, f32 order, s32 mode, DispCallback fn, void* param) {
}
void carryRules(int on) {
    sleepySheep(on);
    pitShop(on);
}
/* a quake at a partner who can't act: the stagehand's pose still its own, frame after frame, and let go of */
int carryHand(int n) {
    static BattleWork work;
    static BattleWeapon quake;
    static BattleWorkWeaponTargets at;
    int i, own;
    handBattle = &work;
    sInBattle = 1;
    sFoe.alliance = 1;
    sPartner.currentHp = 10;
    quake.targetClassFlags = TARGET_CLASS_MULTIPLE;
    quake.targetPropertyFlags = TARGET_PROP_NO_FLOATING;
    at.weapon = &quake;
    at.numTargets = 1;
    at.targets[0].unitIdx = 1;
    stagehandTargets(&at);
    own = sHand.state == HAND_OFF_IN && at.numTargets == 0;
    for (i = 0; i < n; i++) {
        own &= handPoseOurs();
        stagehandFrame();
    }
    handReset();
    handBattle = NULL;
    sInBattle = 0;
    return own;
}

/* a model drawn over again (n times), then let go: whether its pose was still its own each time */
#elif PART == PART_ECHOES
#include "../../port/src/aurora/echoes_aurora.c"
int carryEchoes(int n) {
    int i, own = 1;
    for (i = 0; i < n; i++) {
        own &= load(0, "c_walker") && ours(0);
    }
    letGo(0);
    return own;
}

#elif PART == PART_RACE
#define seqGetSeq raceSeq
#define marioAnimeGroupData raceModels
#define camGetPtr raceCam
#include <dolphin/mtx.h>
#undef PSMTX44MultVec
#define PSMTX44MultVec raceMultVec
static void raceMultVec(const Mtx44 m, const Vec* src, Vec* dst) {
}
#define dispEntry raceDispEntry
#include "../../port/src/aurora/ghost_aurora.c"
static CameraEntry sRaceCam;
const char* raceModels[4][3] = {{"c_walker", "c_walker", "c_walker"}};
SequenceType raceSeq(void) {
    return SEQ_GAME;
}
CameraEntry* raceCam(CameraId id) {
    return &sRaceCam;
}
void raceDispEntry(CameraId cam, f32 order, s32 mode, DispCallback fn, void* param) {
}
/* a ghost raced in the room for n frames: its pose still its own each time; the room's end lets go of it */
int carryRace(int n) {
    static Sample there;
    static char room[1][16];
    int i, own = 1;
    there.anim = -1;
    snprintf(room[0], sizeof(room[0]), "%s", gp->currentMapName);
    sRace = (Track){&there, 1, 1, room, 1, NULL, 0};
    sPose[0] = -1;
    for (i = 0; i < n; i++) {
        raceFrame();
        own &= sDrawOn && poseOurs(0);
    }
    animPoseRelease(sPose[0]);
    sPose[0] = -1;
    memset(&sRace, 0, sizeof(sRace));
    return own;
}

#elif PART == PART_HUB
#include "../../port/src/common/hub_pc.c"
int carryHub(int n) {
    int i, own = 1;
    for (i = 0; i < n; i++) {
        own &= load(0, "c_walker") && ours(0);
    }
    letGo(0);
    return own;
}

#elif PART == PART_SSGHOST
#include "../../port/src/common/statesync_ghost_pc.c"
void ssLog(const char* fmt, ...) {
    (void)fmt;
}
int carrySsGhost(int n) {
    int i, own = 1;
    for (i = 0; i < n; i++) {
        own &= load(0, "c_walker") && ours(0);
    }
    letGo(0);
    return own;
}

#elif PART == PART_COSTUME
#define portCosmeticPoolRoom costumePoolRoom /* (the test's own is the parts') */
#define portCosmeticFindAnim costumeFindAnim
#define animGetPtr costumeAnimWork
#include "../../port/src/common/costume_pc.c"
static AnimationWork sCostumeWork; /* (nothing in it: room for all) */
static AnimationPose sCostumePoses[64];
static AnimationPoseFile sCostumeFiles[64];
static AnimationTextureFile sCostumeTextures[64];
int portAnimGamePool(void) {
    return 1;
}
AnimationWork* costumeAnimWork(void) {
    sCostumeWork.poses = sCostumePoses;
    sCostumeWork.files = sCostumeFiles;
    sCostumeWork.textures = sCostumeTextures;
    sCostumeWork.totalPoses = sCostumeWork.totalFiles = sCostumeWork.totalTextures = 64;
    return &sCostumeWork;
}
int carryCostume(void) {
    int own;
    loadPose("c_walker", "S_1");
    own = ours(0);
    letGo(0);
    return own;
}

#elif PART == PART_SSB
#include "../../port/src/aurora/ss_bosses_aurora.c"
int carrySsb(int set, int b) {
    if (set) {
        sFighting = b;
    }
    return sFighting;
}

#elif PART == PART_SPMB
#include "../../port/src/aurora/spm_bosses_aurora.c"
int carrySpmb(int set, int b) {
    if (set) {
        sFighting = b;
        sRematch = b == 0;
    }
    return sFighting + 100 * sRematch;
}

#elif PART == PART_DOJO
#include "../../port/src/aurora/pm64_dojo_aurora.c"
int carryDojo(int set, int code) {
    if (set) {
        sFighting = code;
    }
    return sFighting;
}

#elif PART == PART_DARKBOO
#include "../../port/src/common/dark_boo_pc.c"
/* the field's frame after it: its Tattle entry given back */
int carryDarkBoo(int back) {
    if (back && sTattleHeld) {
        tattleGiveBack();
    }
    return sTattleHeld;
}

#elif PART == PART_STORY
#include "../../port/src/aurora/pm64_story_aurora.c"
int carryStory(int set, int row) {
    if (set) {
        sFighting = row;
        sFightEvt = row + 100;
    }
    return sFighting + sFightEvt;
}

#elif PART == PART_RANKS
#include "../../port/src/aurora/rank_blocks_aurora.c"
int carryCeremony(int set, int frame) {
    if (set) {
        sCer.f = frame;
        sCer.member = frame + 1;
    }
    return sCer.f + sCer.member;
}

#elif PART == PART_TELLS
#include "../../port/src/aurora/boss_tells_aurora.c"

#elif PART == PART_STICKER
#include "../../port/src/common/sticker_star_pc.c"
/* (one track linked: the fight's) */
int carryTrack(int set, int on) {
    static Track sOne;
    sTracks = &sOne;
    sTrackCount = 1;
    if (set) {
        sOverride = on ? 0 : -1;
        sOverrideBattleOnly = on;
    }
    return sOverride == 0 && sOverrideBattleOnly == 1;
}

#elif PART == PART_THINGS
#include "../../port/src/common/ss_things_pc.c"
/* a Thing's model out on the stage (thingOut's end), and it put away */
void carryThing(int out) {
    if (out) {
        snprintf(sAs[1], sizeof(sAs[1]), "c_thing");
        sOut.thing = 1;
        sOut.pose = animPoseEntry("c_thing", 1) + 1;
#ifdef THING_POSE
        portPoseTake(sOut.pose - 1, THING_POSE, sAs[1]);
#endif
    } else {
        release();
    }
}

#elif PART == PART_WARDROBE
#include "../../port/src/aurora/wardrobe_aurora.c"
void carryWardrobe(int open) {
    if (open) {
#ifdef STAGE_POSE
        sPartner[1] = stageTake(1, kPartnerModel[1].model, kPartnerModel[1].idle);
#else
        sPartner[1] = animPoseEntry(kPartnerModel[1].model, 0);
#endif
        takeYoshi();
    } else {
        portPauseWardrobeExit(NULL);
    }
}
/* a drawn frame with that partner's row on: the pose drawn, -1 none */
int carryStage(int party) {
#ifdef STAGE_POSE
    return party == 4 ? takeYoshi() : stagePose(party, &sPartner[party], kPartnerModel[party].model, kPartnerModel[party].idle);
#else
    if (party == 4) {
        takeYoshi();
    }
    return sPartner[party];
#endif
}

#elif PART == PART_BLOCK
#include "../../port/src/aurora/pm64_bosses_aurora.c"
void carryBlock(EffectEntry* e, int dropped) {
    static const float kAt[3] = {0.0f, 0.0f, 0.0f};
    if (dropped) {
        blockFall(kAt, 4);
    } else {
        sBlock = e;
    }
}

#elif PART == PART_WARP
#include "../../port/src/aurora/warp_map_aurora.c"
void carryWarp(FileEntry* f) {
    if (f != NULL) {
        sMapRes = f;
    } else {
        wmFree();
    }
}

#elif PART == PART_LUIGI
#include "../../port/src/common/luigi_pc.c"

#elif PART == PART_MODEL
/* anim_test.c's model */
#define main animTestMain
#include "anim_test.c"
#undef main
unsigned char* carryModel(unsigned* size) {
    *size = MODEL_SIZE;
    return buildModel();
}
unsigned carryModelVertices(void) {
    return O_TEXVTX;
}

/* ------------------------------------------------------------------ asked, and nothing to it here */
#elif PART == PART_QUIET
#define NONE(name)   \
    int name(void) { \
        return 0;    \
    }
NONE(portConsoleAccurate) NONE(portStateSyncOn) NONE(portPm64PartnersActive) NONE(portBrothersSetting) NONE(portVersusOn)
NONE(portCharPackChosen) NONE(portLuigiChallengeLiftCosts)
NONE(portRulesDataHammerThrow) NONE(portModHostAddHook) NONE(seqGetSeq) NONE(marioGetParty) NONE(portPm64UnitsInit)
NONE(portSpmPixlMemberMoves) NONE(OSDisableInterrupts) NONE(OSRestoreInterrupts) NONE(portCheckHostAddress)
NONE(portSlFriendBlooey) NONE(portSlFriendHayzee) NONE(portSlFriendScreamy) NONE(portSlFriendPatty) NONE(portGameplus2Declare)
NONE(portPm64Linked) NONE(portRandoPoolWorldFinds) NONE(portSpmPixlName) NONE(portTranslationActive)
NONE(portTextLanguageDir) NONE(partyGetPtr) NONE(marioGetPartyId) NONE(portLabOn) NONE(portCharPackCount)
NONE(rtRemakeVersion) NONE(portItemsInit) NONE(portPm64Item) NONE(portTrMessage) NONE(portDiscoverUsed)
NONE(portTattlesPlusFoe) NONE(portOpenPrepareItems) NONE(portNpcFieldWork) NONE(portPm64Move) NONE(portBadgeRealCost)
NONE(pouchGetPartyColor) NONE(marioGetPtr)
int portBadgeMakerPrice(int bp) {
    return bp + 10;
}
void portLuigiChallengeSetCost(int id, int cost) {
    (void)id, (void)cost;
}
unsigned portPm64Generation(void) {
    return 1;
}
int portStateSyncRuleValue(const char* key, int own) {
    (void)key;
    return own;
}
int pbrThrowCount(int on, int linked) { /* (rules_pc.c's: how Hammer Throw counts) */
    return on ? linked + 1 : 0;
}
int portPm64Active(void) {
    return 1;
}

/* ------------------------------------------------------------------ the game's data, in the sections */
#elif PART == PART_GAME
#include "battle/battle_monosiri.h"
#include "battle/battle_unit.h"
#include "battle/battle_weapon_power.h"
#include "data/item_data.h"
#include "data/npc_data.h"
#include "driver/animdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "data/party_data.h"
#include "party.h"
#include "port/battlex.h"
#include "port/spm.h"

char* yoshigroup[7] = {"c_yoshi_g", "c_yoshi_r", "c_yoshi_b", "c_yoshi_o", "c_yoshi_p", "c_yoshi_k", "c_yoshi_w"};
NpcTribeInfo npcTribe[2] = {{.nameJp = "boo", .modelName = "c_bteresa2"}};

BattleWeapon badgeWeapon_NemuraseFumi = {.name = "sleepy", .description = "sleepy_desc", .sleepChance = 80, .sleepTime = 2};
BattleWeapon badgeWeapon_HammerNageru = {.name = "throw", .hpDamageWork = {1, 1, 3, 1, 5, 1}};
BattleWeapon ItemWeaponData_Nemure_Yoikoyo = {.name = "sheep", .sleepTime = 2};
s32 badge_bottakuru100_table[9] = {ITEM_MUSHROOM, ITEM_HONEY_SYRUP, 0};
static TattleEntry sTattle = {.enemyTag = "boo"};
TattleEntry* battleGetUnitMonosiriPtr(s32 kind) {
    (void)kind;
    return &sTattle;
}
BattleWeapon partyWeapon_NokotarouFirstAttack = {.name = "koops", .attackEvtScript = (EvtWord*)0x1000};
BattleWeapon partyWeapon_SandersFirstAttack = {.name = "bobbery", .attackEvtScript = (EvtWord*)0x2000};
ItemData itemDataTable[PORT_ITEM_TABLE_SIZE] = {[ITEM_SLEEPY_STOMP] = {.description = "sleepy_badge", .bp_cost = 1},
                                                [ITEM_FIRST_ATTACK] = {.bp_cost = 1}};
PartyData partyDataTbl[8];
char* partyPoseTbl[20][15];

static BattleUnitKindPart sPart[2];
static BattleUnitKind sHost = {.name = "host", .numParts = 1, .parts = sPart};
BattleUnitSetup entryunit_party[7] = {{.unitKindParams = &sHost}, {.unitKindParams = &sHost}, {.unitKindParams = &sHost},
                                      {.unitKindParams = &sHost}, {.unitKindParams = &sHost}, {.unitKindParams = &sHost},
                                      {.unitKindParams = &sHost}};
static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
PouchData* pouchGetPtr(void) {
    return &sPouch;
}

/* ------------------------------------------------------------------ the cases */
#elif PART == PART_TEST
#include "battle/battle_monosiri.h"
#include "battle/battle_unit.h"
#include "battle/battle_weapon_power.h"
#include "data/item_data.h"
#include "data/npc_data.h"
#include "driver/animdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "data/party_data.h"
#include "party.h"
#include "port/anim_pc.h"
#include "port/ap_native.h"
#include "port/battlex.h"
#include "port/bedecode.h"
#include "port/boss_tells.h"
#include "port/dark_boo.h"
#include "port/gx_arrays.h"
#include "port/luigi.h"
#include "port/members.h"
#include "port/play_as_picks.h"
#include "port/pm64_media.h"
#include "port/remake_icons.h"
#include "port/restorations.h"
#include "port/snapheap.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#include "port/superluigi.h"
#include "port/tpl_pc.h"
#include "sdk/texPalette.h"

void carryRemake(int on);
void carryTorque(int on);
void carryJerry(int on);
void carryPlace(int mask);
void carryPlaceFrame(int wanted);
int carryBelt(int begin);
void carryRules(int on);
int carrySsb(int set, int b);
int carrySpmb(int set, int b);
int carryDojo(int set, int code);
int carryDarkBoo(int back);
int carryStory(int set, int row);
int carryCeremony(int set, int frame);
int carryTrack(int set, int on);
void carryThing(int out);
void carryWardrobe(int open);
int carryStage(int party);
int carryEchoes(int n);
int carryHub(int n);
int carrySsGhost(int n);
int carryCostume(void);
int carryRace(int n);
int carryHand(int n);
void carryBlock(EffectEntry* e, int dropped);
void carryWarp(FileEntry* f);
void carryHooks(void);
unsigned char* carryModel(unsigned* size);
unsigned carryModelVertices(void);

extern BattleWeapon ItemWeaponData_Nemure_Yoikoyo;
extern s32 badge_bottakuru100_table[9];
extern BattleWeapon badgeWeapon_NemuraseFumi, badgeWeapon_HammerNageru;
extern BattleWeapon partyWeapon_NokotarouFirstAttack, partyWeapon_SandersFirstAttack;

static int sFailed;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            sFailed++;                                                   \
            printf("state_carry_test.c:%d: not so: %s\n", __LINE__, #c); \
        }                                                                \
    } while (0)

/* --- a state --- */

#if defined(__APPLE__)
extern char sDataLo __asm("section$start$__DATA$__ttyd_snapd");
extern char sDataHi __asm("section$end$__DATA$__ttyd_snapd");
extern char sBssLo __asm("section$start$__DATA$__ttyd_snapb");
extern char sBssHi __asm("section$end$__DATA$__ttyd_snapb");
#elif defined(_WIN32)
extern char portSnapDataStart, portSnapDataEnd, portSnapBssStart, portSnapBssEnd;
#define sDataLo portSnapDataStart
#define sDataHi portSnapDataEnd
#define sBssLo portSnapBssStart
#define sBssHi portSnapBssEnd
#else
extern char __start_ttyd_snapd[], __stop_ttyd_snapd[], __start_ttyd_snapb[], __stop_ttyd_snapb[];
#define sDataLo (*__start_ttyd_snapd)
#define sDataHi (*__stop_ttyd_snapd)
#define sBssLo (*__start_ttyd_snapb)
#define sBssHi (*__stop_ttyd_snapb)
#endif

typedef struct State {
    size_t size[3];
    char* copy[3];
} State;

static void parts(char** at, size_t* size) {
    void* heap;
    at[0] = &sDataLo;
    size[0] = (size_t)(&sDataHi - &sDataLo);
    at[1] = &sBssLo;
    size[1] = (size_t)(&sBssHi - &sBssLo);
    portSnapHeapExtent(&heap, &size[2]);
    at[2] = (char*)heap;
}

static State stateMade(void) {
    State s;
    char* at[3];
    int i;
    parts(at, s.size);
    for (i = 0; i < 3; i++) {
        s.copy[i] = (char*)malloc(s.size[i] + 1);
        memcpy(s.copy[i], at[i], s.size[i]);
    }
    return s;
}

/* heap 0: the second screen's frame, whose end puts the sections alone back; 1: a load, which then calls what
 * portSnapMetaPut has for it (savestate_aurora.c's own list, read by state_carry_check.py) */
static void stateLoaded(const State* s, int heap) {
    char* at[3];
    size_t size[3];
    int i;
    parts(at, size);
    for (i = 0; i < 2 + (heap != 0); i++) {
        memcpy(at[i], s->copy[i], s->size[i]);
    }
    if (heap) {
        carryHooks();
    }
}

int portSnapOwns(const void* p) {
    char* at[3];
    size_t size[3];
    int i;
    parts(at, size);
    for (i = 0; i < 3; i++) {
        if ((const char*)p >= at[i] && (const char*)p < at[i] + size[i]) {
            return 1;
        }
    }
    return 0;
}

/* --- what the files ask of the rest of the game --- */

/* a setting by its key: the hero is Luigi, Paper Mario's badges are on */
int* portSettingsFind(const char* key) {
    static int sLuigi = PORT_PLAY_AS_LUIGI, sOn = 1;
    return !strcmp(key, "playable_luigi") ? &sLuigi : !strcmp(key, "pm64_badges") ? &sOn : NULL;
}
static int sRestored; /* the restorations' settings */
int* portSettingsDeclare(const char* key, int def, int min, int max) {
    (void)def, (void)min, (void)max;
    return !strncmp(key, "rs_", 3) ? &sRestored : NULL;
}

/* --- the pose pool, as animdrv.c's: the first free one is given, a room change frees the field's --- */

#define POSES 4
static AnimationPose sPool[POSES];
static const char* sPoolModel[POSES];
static int sStepped[POSES], sDrawn[POSES];
static int sTaken;           /* poses taken so far */
static const char* sRenamed; /* the name in every model file, NULL its own */
static AnimationPoseData sPoolData;
static AnimTableEntry sPoolAnims[1];
static AnimData sPoolAnim;

s32 animPoseEntry(const char* model, s32 type) {
    int i;
    for (i = 0; i < POSES; i++) {
        if (!sPool[i].flags) {
            memset(&sPool[i], 0, sizeof(sPool[i]));
            sPool[i].flags = ANIM_POSE_FLAG_USED;
            sPool[i].type = type;
            sPoolModel[i] = model;
            sTaken++;
            return i;
        }
    }
    return -1;
}
AnimationPose* animPoseGetAnimPosePtr(s32 poseId) {
    return &sPool[poseId];
}
AnimationPoseData* animPoseGetAnimBaseDataPtr(s32 poseId) {
    if (!sPool[poseId].flags) {
        printf("the model of a freed pose was asked for (a crash in the game)\n");
        sFailed++;
    }
    snprintf(sPoolData.fileName, sizeof(sPoolData.fileName), "%s", sRenamed != NULL ? sRenamed : sPoolModel[poseId]);
    snprintf(sPoolAnims[0].name, sizeof(sPoolAnims[0].name), "S_1");
    sPoolAnims[0].data = &sPoolAnim;
    sPoolData.anims = sPoolAnims;
    sPoolData.animCount = 1;
    return &sPoolData;
}
AnimTableEntry* animPoseGetCurrentAnim(s32 poseId) {
    (void)poseId;
    return NULL;
}
int portCosmeticPoolRoom(void) {
    return 1;
}
const char* portCosmeticFindAnim(AnimationPoseData* d, const char* name) {
    return !strcmp(d->anims[0].name, name) ? d->anims[0].name : NULL;
}
void animPoseSetAnim(s32 poseId, const char* name, BOOL force) {
    (void)poseId, (void)name, (void)force;
}
void animPoseSetMaterialFlagOn(s32 poseId, u32 mask) {
    (void)poseId, (void)mask;
}
void animPoseMain(s32 poseId) {
    sStepped[poseId]++;
}
void animPoseDrawMtx(s32 poseId, Mtx matrix, s32 xluMode, f32 rotY, f32 scale) {
    (void)matrix, (void)xluMode, (void)rotY, (void)scale;
    sDrawn[poseId]++;
}
void animPoseRelease(s32 poseId) {
    sPool[poseId].flags = 0;
}
static void roomChange(void) {
    memset(sPool, 0, sizeof(sPool));
    memset(sStepped, 0, sizeof(sStepped));
    memset(sDrawn, 0, sizeof(sDrawn));
}

/* --- the cases --- */

static void units(int screen) {
    const int tippi = portMemberOfPixl(1);
    const State before = stateMade();
    const struct BattleUnitSetup* s = portMemberUnitSetup(tippi);
    CHECK(s != NULL && s->unitKindParams != NULL);
    stateLoaded(&before, !screen);
    s = portMemberUnitSetup(tippi);
    CHECK(s != NULL && s->unitKindParams != NULL);
    CHECK(s != NULL && s->unitKindParams != NULL && s->unitKindParams->numParts == 1 && s->unitKindParams->parts != NULL);
}

static void dizzy(void) {
    const BattleWeapon disc = badgeWeapon_NemuraseFumi;
    const char* const text = itemDataTable[ITEM_SLEEPY_STOMP].description;
    State retry;
    pouchGetPtr()->equippedBadges[0] = PORT_PM64_BADGE_DIZZY_STOMP;
    gp->inBattle = 1;
    portPm64BadgesBattleFrame();
    CHECK(badgeWeapon_NemuraseFumi.dizzyChance == 80 && badgeWeapon_NemuraseFumi.sleepChance == 0);
    retry = stateMade();
    gp->inBattle = 0; /* Game Over */
    portPm64BadgesBattleFrame();
    CHECK(!memcmp(&badgeWeapon_NemuraseFumi, &disc, sizeof(disc)));
    stateLoaded(&retry, 1);
    portPm64BadgesBattleFrame();
    CHECK(badgeWeapon_NemuraseFumi.dizzyChance == 80);
    gp->inBattle = 0; /* won */
    portPm64BadgesBattleFrame();
    CHECK(!memcmp(&badgeWeapon_NemuraseFumi, &disc, sizeof(disc)));
    CHECK(itemDataTable[ITEM_SLEEPY_STOMP].description == text);
}

static void remake(void) {
    const BattleWeapon disc = badgeWeapon_HammerNageru;
    State off, on;
    off = stateMade();
    carryRemake(1);
    CHECK(itemDataTable[ITEM_FIRST_ATTACK].bp_cost == 0 && badgeWeapon_HammerNageru.hpDamageWork[2] == 1);
    on = stateMade();
    stateLoaded(&off, 1); /* still on: the next frame puts it on again */
    carryRemake(1);
    CHECK(itemDataTable[ITEM_FIRST_ATTACK].bp_cost == 0 && badgeWeapon_HammerNageru.hpDamageWork[2] == 1);
    carryRemake(0);
    CHECK(itemDataTable[ITEM_FIRST_ATTACK].bp_cost == 1 && !memcmp(&badgeWeapon_HammerNageru, &disc, sizeof(disc)));
    stateLoaded(&on, 1); /* off since: the next frame takes it off */
    carryRemake(0);
    CHECK(itemDataTable[ITEM_FIRST_ATTACK].bp_cost == 1 && !memcmp(&badgeWeapon_HammerNageru, &disc, sizeof(disc)));
    carryRemake(1);
    carryRemake(0);
    CHECK(itemDataTable[ITEM_FIRST_ATTACK].bp_cost == 1 && !memcmp(&badgeWeapon_HammerNageru, &disc, sizeof(disc)));
}

static void strike(void) {
    State on;
    int i;
    for (i = 0; i < 2; i++) {
        BattleWeapon* const w = i == 0 ? &partyWeapon_NokotarouFirstAttack : &partyWeapon_SandersFirstAttack;
        void (*const swap)(int) = i == 0 ? carryTorque : carryJerry;
        EvtWord* const disc = w->attackEvtScript;
        swap(1);
        CHECK(w->attackEvtScript != disc);
        on = stateMade();
        swap(0);
        CHECK(w->attackEvtScript == disc);
        stateLoaded(&on, 1);
        swap(1); /* (as the frame does when he is worn in the state and wasn't a moment ago) */
        swap(0);
        CHECK(w->attackEvtScript == disc);
    }
}

static void place(void) {
    const int torque = PORT_SL_BIT(PORT_SL_FRIEND_TORQUE);
    State on;
    partyDataTbl[2].name = "c_nokonoko";
    partyDataTbl[2].use_func = (void*)0x3000;
    partyPoseTbl[2][0] = "PNK_S_1";
    carryPlace(torque);
    CHECK(strcmp(partyDataTbl[2].name, "c_nokonoko") != 0);
    on = stateMade();
    carryPlaceFrame(0);
    CHECK(!strcmp(partyDataTbl[2].name, "c_nokonoko") && partyDataTbl[2].use_func == (void*)0x3000);
    stateLoaded(&on, 1);
    carryPlaceFrame(0); /* (Luigi's partners switched off since) */
    CHECK(!strcmp(partyDataTbl[2].name, "c_nokonoko") && partyDataTbl[2].use_func == (void*)0x3000 &&
          !strcmp(partyPoseTbl[2][0], "PNK_S_1"));
}

static void step(void) {
    State belt;
    carryBelt(1);
    belt = stateMade();
    CHECK(carryBelt(0));
    stateLoaded(&belt, 1); /* (Luigi braced in the gust again, in the state's memory) */
    CHECK(carryBelt(0));
}

static void prices(void) {
    ItemData* const remote = &itemDataTable[PORT_AP_ROM_REMOTE];
    State off, on;
    int i, bp = 0;
    remote->icon_id = 21;
    for (i = 0; i < 8; i++) {
        itemDataTable[ITEM_POWER_JUMP + i].bp_cost = (s8)(i + 1);
    }
    off = stateMade();
    portApNativeSet(1); /* a session, its file in play: the slot's side on, then the seed's costs */
    CHECK(remote->icon_id == PORT_ICON_AP);
    portApNativeCosts(7, 1, 0, 0, 0);
    for (i = 0; i < 8; i++) {
        bp += itemDataTable[ITEM_POWER_JUMP + i].bp_cost != i + 1;
    }
    CHECK(bp != 0);
    carryRules(1);
    CHECK(ItemWeaponData_Nemure_Yoikoyo.sleepTime == 3 && badge_bottakuru100_table[2] == ITEM_ULTRA_SHROOM);
    on = stateMade();
    portApNativeSet(0); /* (left, or the player says this file isn't the slot's) */
    carryRules(0);
    stateLoaded(&on, 1); /* off since: the load itself takes the seed's off, the next frame the rules */
    carryRules(0);
    for (i = 0; i < 8; i++) {
        CHECK(itemDataTable[ITEM_POWER_JUMP + i].bp_cost == i + 1);
    }
    CHECK(remote->icon_id == 21);
    CHECK(ItemWeaponData_Nemure_Yoikoyo.sleepTime == 2 && badge_bottakuru100_table[2] == 0);
    carryRules(1);
    stateLoaded(&off, 1); /* on since: the next frame puts them on */
    carryRules(1);
    CHECK(ItemWeaponData_Nemure_Yoikoyo.sleepTime == 3 && badge_bottakuru100_table[2] == ITEM_ULTRA_SHROOM);
    carryRules(0);
    CHECK(ItemWeaponData_Nemure_Yoikoyo.sleepTime == 2 && badge_bottakuru100_table[2] == 0);
}

static void linked(void) {
    const ItemData* d = &itemDataTable[PORT_PM64_FOOD_MIN];
    const State before = stateMade();
    portPm64FoodFill();
    CHECK(d->battle_params != NULL && d->buy_price >= 4);
    stateLoaded(&before, 1);
    CHECK(d->battle_params == NULL);
    portPm64FoodFill(); /* (asked before each use) */
    CHECK(d->battle_params != NULL && d->battle_params->itemId == PORT_PM64_FOOD_MIN && d->buy_price >= 4);
    stateLoaded(&before, 1);
    d = &itemDataTable[PORT_PM64_BADGE_DIZZY_STOMP];
    portPm64BadgesFill();
    CHECK(d->buy_price >= 10);
    stateLoaded(&before, 1);
    CHECK(d->buy_price == 0);
    portPm64BadgesFill();
    CHECK(d->buy_price >= 10);
}

static void boo(void) {
    State off, on;
    portRestorationsApply();
    CHECK(!strcmp(npcTribe[0].modelName, "c_bteresa2"));
    off = stateMade();
    sRestored = 1;
    portRestorationsApply();
    CHECK(!strcmp(npcTribe[0].modelName, "c_bteresa"));
    on = stateMade();
    stateLoaded(&off, 1); /* on since: the next frame puts her in */
    portRestorationsApply();
    CHECK(!strcmp(npcTribe[0].modelName, "c_bteresa"));
    sRestored = 0;
    portRestorationsApply();
    stateLoaded(&on, 1); /* off since */
    portRestorationsApply();
    CHECK(!strcmp(npcTribe[0].modelName, "c_bteresa2"));
}

static void picks(void) {
    const char* const names[2] = {"key_a", "key_b"};
    ItemData* const a = &itemDataTable[ITEM_CASTLE_KEY_0x0C];
    ItemData* const b = &itemDataTable[ITEM_CASTLE_KEY_0x0D];
    State off, on;
    a->name = (char*)names[0], b->name = (char*)names[1];
    a->icon_id = 11, b->icon_id = 12;
    off = stateMade();
    portRemakeIconPicksApply(names, 2, 3);
    CHECK(a->icon_id == PORT_ICON_REMAKE_PICK_BASE && b->icon_id == PORT_ICON_REMAKE_PICK_BASE + 1);
    on = stateMade();
    stateLoaded(&off, 1); /* on since */
    CHECK(a->icon_id == PORT_ICON_REMAKE_PICK_BASE && b->icon_id == PORT_ICON_REMAKE_PICK_BASE + 1);
    portRemakeIconPicksApply(NULL, 0, 0);
    CHECK(a->icon_id == 11 && b->icon_id == 12);
    stateLoaded(&on, 1); /* off since */
    CHECK(a->icon_id == 11 && b->icon_id == 12);
}

/* a refight's strength: a weapon of 1, from the boss */
static int refight(void) {
    static BattleWeapon sHit = {.hpDamageWork = {1}};
    return portBossRefightPower(NULL, &sHit, NULL, NULL);
}

static void fight(void) {
    static BattleUnit sBoo;
    State in;
    carrySsb(1, 2);
    carrySpmb(1, 0);
    carryDojo(1, 3);
    carryStory(1, 2);
    carryTrack(1, 1);
    carryCeremony(1, 60);
    pouchGetPtr()->level = 30;
    portBossRefightSet("a boss", 1);
    CHECK(refight() == 7);
    portDarkBooEntered(&sBoo, 1, 1, 1, 1, 0);
    CHECK(strcmp(battleGetUnitMonosiriPtr(0)->enemyTag, "boo") != 0);
    in = stateMade();
    carrySsb(1, -1); /* over: its end, or a Game Over */
    carrySpmb(1, -1);
    carryDojo(1, -1);
    carryStory(1, -1);
    carryTrack(1, 0);
    carryCeremony(1, 0); /* another block's, begun since */
    pouchGetPtr()->level = 1;
    portBossRefightSet("another", 1);
    CHECK(refight() == 1);
    carryDarkBoo(1);
    CHECK(!strcmp(battleGetUnitMonosiriPtr(0)->enemyTag, "boo"));
    stateLoaded(&in, 1);
    CHECK(carrySsb(0, 0) == 2);
    CHECK(carrySpmb(0, 0) == 100);
    CHECK(carryDojo(0, 0) == 3);
    CHECK(carryStory(0, 0) == 104);
    CHECK(carryTrack(0, 0));
    CHECK(carryCeremony(0, 0) == 121);
    CHECK(refight() == 7);
    carryDarkBoo(1); /* the fight over again */
    CHECK(!strcmp(battleGetUnitMonosiriPtr(0)->enemyTag, "boo"));
}

static unsigned char* tplMade(void) {
    unsigned char* t = (unsigned char*)calloc(1, 0x100);
    portPutBE32(t + 0x00, PORT_TPL_VERSION);
    portPutBE32(t + 0x04, 1);
    portPutBE32(t + 0x08, 0x0C);
    portPutBE32(t + 0x0C, 0x14);
    portPutBE16(t + 0x14, 8);
    portPutBE16(t + 0x16, 16);
    portPutBE32(t + 0x18, 1); /* I8 */
    portPutBE32(t + 0x1C, 0x40);
    return t;
}

static void files(void) {
    unsigned size, more;
    int le, i;
    unsigned char* const model = carryModel(&size);
    unsigned char* const tpl = tplMade();
    void* junk[8];
    State before;
    AnimationPoseData* root;
    portSnapFree(portSnapMalloc(64)); /* (a heap to copy) */
    before = stateMade();
    root = portAnimDecode(model, size, "c_test");
    portGXRegisterDiscBlob(model, size);
    CHECK(root != NULL && portTplDecode(tpl, 0x100, "test.tpl") != NULL);
    stateLoaded(&before, 1);
    for (i = 0; i < 8; i++) { /* the game's next files take what is free now */
        junk[i] = portSnapMalloc(4096);
        memset(junk[i], 0xA5, 4096);
    }
    CHECK(portAnimRoot(model) == root && root->animCount == 3 && !strcmp(root->anims[1].name, "W_1"));
    CHECK(!portSnapOwns(root) && !portSnapOwns(((TEXPalette*)tpl)->descriptorArray));
    CHECK(portTplIsLive(tpl) && ((TEXPalette*)tpl)->descriptorArray[0].textureHeader->width == 16);
    CHECK(portGXArrayInfo(model + carryModelVertices(), &more, &le) && !le);
    /* asked for again: found, not decoded a second time over its own marker */
    CHECK(portAnimDecode(model, size, "c_test") == root);
    /* one in the game's own memory goes with the state, as it always did */
    {
        unsigned char* const own = (unsigned char*)portSnapMalloc(size);
        unsigned char* const from = carryModel(&size);
        const uint32_t was = portAnimLiveCount();
        const State s = stateMade();
        memcpy(own, from, size);
        CHECK(portSnapOwns(portAnimDecode(own, size, "c_own")) && portAnimLiveCount() == was + 1);
        stateLoaded(&s, 1);
        CHECK(portAnimLiveCount() == was);
        free(from);
    }
}

static void texts(void) {
    char msg[] = "Mario! A letter for you, Mario.";
    char said[96];
    const char* first;
    void* junk[8];
    State before;
    int i;
    portSnapFree(portSnapMalloc(64));
    before = stateMade();
    first = portLuigiTextTag(NULL, msg);
    snprintf(said, sizeof(said), "%s", first);
    CHECK(strcmp(said, msg) != 0);
    stateLoaded(&before, 1);
    for (i = 0; i < 8; i++) {
        junk[i] = portSnapMalloc(256);
        memset(junk[i], 0xA5, 256);
    }
    CHECK(!strcmp(portLuigiTextTag(NULL, msg), said));
}

static void seat(void) {
    float m[3][4] = {{0}};
    int npc, own;
    roomChange();
    own = animPoseEntry("host", 0); /* the ghost's own pose */
    CHECK(portLuigiDrawPoseAs(own, m, 1, 0.0f, 1.0f, PORT_SL_FRIEND_TORQUE) == 1);
    CHECK(sDrawn[1] == 1);
    roomChange();
    own = animPoseEntry("host", 0);
    npc = animPoseEntry("c_kinopio", 0); /* the new room's NPC, in the companion's old place */
    CHECK(portLuigiDrawPoseAs(own, m, 1, 0.0f, 1.0f, PORT_SL_FRIEND_TORQUE) == 1);
    CHECK(sStepped[npc] == 0 && sDrawn[npc] == 0 && sDrawn[2] == 1);
    roomChange();
    own = animPoseEntry("host", 0);
    npc = animPoseEntry(portSlGetFriend(PORT_SL_FRIEND_TORQUE)->model, 0); /* the guest's own partner, the same friend */
    animPoseEntry("c_kinopio", 0);
    CHECK(portLuigiDrawPoseAs(own, m, 1, 0.0f, 1.0f, PORT_SL_FRIEND_TORQUE) == 1);
    CHECK(sStepped[npc] == 0 && sDrawn[npc] == 0 && sDrawn[3] == 1);
    roomChange();
    own = animPoseEntry("host", 0); /* and nobody there */
    CHECK(portLuigiDrawPoseAs(own, m, 1, 0.0f, 1.0f, PORT_SL_FRIEND_TORQUE) == 1);
}

static int sFilesFreed;
void fileFree(FileEntry* f) {
    (void)f;
    sFilesFreed++;
}

static void kept(void) {
    static FileEntry sFile;
    static EffectEntry sEffect;
    static char sOther[0x400], sSame[0x400];
    int foe, i;
    for (i = 0; i < 2; i++) {
        roomChange();
        i == 0 ? carryThing(1) : carryWardrobe(1);
        roomChange(); /* a battle's end, a state put back */
        foe = animPoseEntry("c_kuriboo", 1);
        i == 0 ? carryThing(0) : carryWardrobe(0);
        CHECK(sPool[foe].flags & ANIM_POSE_FLAG_USED);
        roomChange();
        i == 0 ? carryThing(1) : carryWardrobe(1); /* its own still: let go */
        i == 0 ? carryThing(0) : carryWardrobe(0);
        CHECK(!(sPool[0].flags & ANIM_POSE_FLAG_USED));
    }
    sEffect.flags = 1;
    sEffect.type = "Smoke";
    memset(sOther, 0x55, sizeof(sOther));
    memcpy(sSame, sOther, sizeof(sOther));
    sEffect.userdata = sOther;
    carryBlock(&sEffect, 0);
    carryBlock(NULL, 1);
    CHECK(!memcmp(sOther, sSame, sizeof(sOther)));
    sFile.state = 1;
    snprintf(sFile.filename, sizeof(sFile.filename), "root/w/us/map7.tpl");
    carryWarp(&sFile);
    carryWarp(NULL);
    CHECK(sFilesFreed == 1); /* its own: let go */
    carryWarp(&sFile);
    snprintf(sFile.filename, sizeof(sFile.filename), "root/a/c_kuriboo"); /* another's now */
    carryWarp(NULL);
    CHECK(sFilesFreed == 1);
}

static void renamed(void) {
    float m[3][4] = {{0}};
    int i, own, had;
    sRenamed = "c_as_exported";
    roomChange();
    own = animPoseEntry("host", 0);
    had = sTaken;
    for (i = 0; i < 5; i++) {
        CHECK(portLuigiDrawPoseAs(own, m, 1, 0.0f, 1.0f, PORT_SL_FRIEND_TORQUE) == 1);
    }
    CHECK(sTaken == had + 1);
    roomChange();
    carryThing(1);
    carryThing(0);
    CHECK(!sPool[0].flags);
    roomChange();
    had = sTaken;
    CHECK(carryEchoes(5) && sTaken == had + 1 && !sPool[0].flags);
    CHECK(carryHub(5) && sTaken == had + 2 && !sPool[0].flags);
    CHECK(carrySsGhost(5) && sTaken == had + 3 && !sPool[0].flags);
    CHECK(carryCostume() && sTaken == had + 4 && !sPool[0].flags);
    CHECK(carryRace(5) && sTaken == had + 5 && !sPool[0].flags);
    CHECK(carryHand(5) && sTaken == had + 6 && !sPool[0].flags);
    roomChange();
    carryWardrobe(1);
    had = sTaken;
    for (i = 0; i < 5; i++) {
        CHECK(carryStage(1) == 0 && carryStage(4) == 1);
    }
    CHECK(sTaken == had);
    carryWardrobe(0);
    CHECK(!sPool[0].flags && !sPool[1].flags);
    /* no room: a state put back with the page open, the pool full in it */
    carryWardrobe(1);
    roomChange();
    for (i = 0; i < POSES; i++) {
        animPoseEntry("c_kuriboo", 0);
    }
    CHECK(carryStage(1) == -1 && carryStage(4) == -1);
    animPoseRelease(2);
    animPoseRelease(3);
    CHECK(carryStage(1) == 2 && carryStage(4) == 3);
    carryWardrobe(0);
    CHECK(sPool[0].flags && sPool[1].flags && !sPool[2].flags && !sPool[3].flags);
}

int main(int argc, char** argv) {
    const char* const c = argc > 1 ? argv[1] : "";
    setvbuf(stdout, NULL, _IONBF, 0);
    if (&sDataHi - &sDataLo < 64 || !portSnapOwns(&badgeWeapon_NemuraseFumi) || portSnapOwns(&sFailed)) {
        printf("the sections hold %d and %d bytes: this compiler left the game's data out of them\n",
               (int)(&sDataHi - &sDataLo), (int)(&sBssHi - &sBssLo));
        return 2;
    }
    if (!strcmp(c, "units")) {
        units(0);
    } else if (!strcmp(c, "frame")) {
        units(1);
    } else if (!strcmp(c, "dizzy")) {
        dizzy();
    } else if (!strcmp(c, "remake")) {
        remake();
    } else if (!strcmp(c, "strike")) {
        strike();
    } else if (!strcmp(c, "place")) {
        place();
    } else if (!strcmp(c, "step")) {
        step();
    } else if (!strcmp(c, "prices")) {
        prices();
    } else if (!strcmp(c, "linked")) {
        linked();
    } else if (!strcmp(c, "boo")) {
        boo();
    } else if (!strcmp(c, "picks")) {
        picks();
    } else if (!strcmp(c, "fight")) {
        fight();
    } else if (!strcmp(c, "files")) {
        files();
    } else if (!strcmp(c, "texts")) {
        texts();
    } else if (!strcmp(c, "seat")) {
        seat();
    } else if (!strcmp(c, "kept")) {
        kept();
    } else if (!strcmp(c, "renamed")) {
        renamed();
    } else {
        printf("no case %s\n", c);
        return 2;
    }
    return sFailed != 0;
}
#endif
