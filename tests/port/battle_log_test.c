/* Unit test for the battle log's words (port/src/common/battle_log_pc.c) with the game's own damage code
 * (battle_damage.c, battle_unit.c): a status that is taken off is neither given nor resisted, one that lands or doesn't
 * is said as before, and the stage, the crowd and Admiral Bobbery's bombs are never "System", "Invalid Item" or
 * "BOMBZO GLOBAL 1701". */
#define PORT_HOOK(...)
#include "port/hook_list.h"
#undef PORT_HOOK
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "battle/battle_damage.h"
#include "battle/battle_unit.h"
#include "data/item_data.h"
#include "eff/n64/eff_stamp_n64.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "port/battle_notes.h"
#include "port/hook_slot.h"
#include "unit/party/unit_party_sanders.h"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static BattleWork sWork;
BattleWork* _battleWorkPointer = &sWork;
BattleWeapon partyWeapon_SandersTimeBombSet = {.name = "btl_wn_pbm_lv1"};
BattleWeapon badgeWeapon_TatsumakiJumpInvolved;
extern BattleWeapon ItemWeaponData_Sukkiri_Drink;
extern BattleUnitKind unit_system, unit_bomzou;

static int sOn = 1, sRoll, sResisted;
int* portSettingsDeclare(const char* key, int value, int lo, int hi) { return (void)key, (void)value, (void)lo, (void)hi, &sOn; }
int portLabOn(const char* key) { return (void)key, 1; }
int portTurnReplayPlaying(void) { return 0; }
const char* portTrGame(const char* english) { return english; }
void portPauseWrapCols(const char* s, char* out, size_t size, int cols) { (void)cols, snprintf(out, size, "%s", s); }
int portMsgHas(const char* tag) { return strncmp(tag, "btl_wn_", 7) == 0; }
BattlePoseType _GetStatusPoseType(BattleUnit* u) { return (void)u, (BattlePoseType)0; } /* (stub_undefined.py leaves _Names out) */
s32 irand(s32 max) { return sRoll % max; }
void portPopupResisted(BattleUnit* u, int type) { (void)u, (void)type, sResisted++; }
/* the game's text, as the discs have it */
const char* msgSearch(const char* tag) {
    return strcmp(tag, "btl_un_system") == 0      ? "System"
           : strcmp(tag, "btl_un_bomzou") == 0    ? "BOMBZO GLOBAL 1701"
           : strcmp(tag, "btl_wn_pbm_lv1") == 0   ? "Bomb Squad"
           : strcmp(tag, "btl_un_goomba") == 0    ? "Goomba"
           : strcmp(tag, "btl_un_mario") == 0     ? "Mario"
                                                  : "Invalid Item";
}
const char* portUnitShownNameQuiet(const char* kind, const char* part, int yoshi) { return (void)part, (void)yoshi, msgSearch(kind); }

int portVersusOn(void) { return 0; }
int portVersusStopTime(const void* u, int turns) { return (void)u, turns; }
int portRulesStatusTurns(const BattleUnit* u, int type, int turns, int chance) { return (void)u, (void)type, (void)chance, turns; }
int portRulesClearHead(const BattleUnit* u, int type, int turns) { return (void)u, (void)type, (void)turns, 0; }
PortHookSlot portHookSlots[PORT_HOOK_COUNT];
int gPortRemakeFxStatus;
void portRemakeFxStatusMiss(int status, float x, float y, float z) { (void)status, (void)x, (void)y, (void)z; }
s32 psndSFXOn_3D(const char* name, Vec* at) { return (void)name, (void)at, 0; }
void BattleStatusChangeMsgSetAnnouce(BattleUnit* u, s32 type, s32 turns) { (void)u, (void)type, (void)turns; }
void BattleStatusChangeInfoSetAnnouce(BattleUnit* u, s32 type, s32 strength, s32 change) { (void)u, (void)type, (void)strength, (void)change; }
static EffStampN64Work sStamp;
static EffectEntry sEffect = {.userdata = &sStamp};
EffectEntry* effStampN64Entry(s32 type, f32 x, f32 y, f32 z) { return (void)type, (void)x, (void)y, (void)z, &sEffect; }
EffectEntry* effVaporN64Entry(s32 type, s32 time, f32 x, f32 y, f32 z, f32 a) { return (void)type, (void)time, (void)x, (void)y, (void)z, (void)a, &sEffect; }

static BattleUnitKind sMarioKind = {.name = "btl_un_mario"}, sFoeKind = {.name = "btl_un_goomba"};
static BattleVulnerableStatus sWeak; /* (all 100) */
static BattleUnitPart sPart;
static int sBad;

static void unitIs(BattleUnit* u, BattleUnitKind* kind, int k, int alliance) {
    memset(u, 0, sizeof(*u));
    u->kindParams = kind, u->currentKind = k, u->alliance = alliance, u->currentHp = u->maxHp = 10;
    u->vulnStatus = &sWeak;
}

/* what the log says now, its heading off */
static const char* log1(void) {
    static char out[1024];
    portBattleLogNewestTurn(out, sizeof(out));
    return out;
}

static void expect(const char* what, const char* want) {
    const char* got = log1();
    const char* s = strstr(got, "Turn 1. ");
    const int ok = strcmp(s != NULL ? s + 8 : got, want) == 0;
    printf("  %s: \"%s\"%s\n", what, got, ok ? "" : ": FAIL, wanted ");
    if (!ok) {
        printf("    \"%s\"\n", want);
        sBad = 1;
    }
    portBattleLogStart();
}

int main(void) {
    static BattleUnit mario, foe, stage, bomb;
    static BattleWeapon sleep, boo, wind, can, blast;
    setvbuf(stdout, NULL, _IONBF, 0);
    memset(&sWeak, 100, sizeof(sWeak));
    sGp.inBattle = 1, sWork.turnCount = 1;
    unitIs(&mario, &sMarioKind, UNIT_MARIO, 0);
    unitIs(&foe, &sFoeKind, UNIT_GOOMBA, 1);
    unitIs(&stage, &unit_system, UNIT_SYSTEM, 2);
    unitIs(&bomb, &unit_bomzou, UNIT_BOMB_SQUAD_BOMB, 0);
    sWork.units[0] = &stage, sWork.units[1] = &mario, sWork.units[2] = &foe;
    sPart.owner = &mario;
    portBattleLogStart();
    /* Tasty Tonic: every status off, all of them or none there */
    BattleSetStatusDamageFromWeapon(&mario, &mario, &sPart, &ItemWeaponData_Sukkiri_Drink, 0x100);
    expect("Tasty Tonic", "");
    sRoll = 99, sWeak.sleepRate = 50;
    BattleSetStatusDamageFromWeapon(&mario, &mario, &sPart, &ItemWeaponData_Sukkiri_Drink, 0x100);
    expect("Tasty Tonic, a status it can't take off", "");
    if (sResisted != 0) {
        printf("  Tasty Tonic: %d Resisted pop-ups: FAIL\n", sResisted);
        sBad = 1;
    }
    sleep.sleepChance = 100, sleep.sleepTime = 3;
    BattleSetStatusDamageFromWeapon(&mario, &foe, &sPart, &sleep, 0x100);
    expect("a sleep that doesn't land", "Goomba resists Sleep.");
    sRoll = 0;
    BattleSetStatusDamageFromWeapon(&mario, &foe, &sPart, &sleep, 0x100);
    expect("one that lands", "Goomba gets Sleep for 3 turns.");
    portBattleLogAttack(&stage, &wind);
    expect("a spray of the stage", "The stage attacks.");
    can.itemId = ITEM_AUDIENCE_CAN;
    portBattleLogAttack(&stage, &can);
    expect("a can from the crowd", "The crowd throws something.");
    boo.invisibleChance = 100;
    portBattleLogAttack(&stage, &boo);
    expect("a Boo of the crowd", "A Boo flies out of the crowd.");
    portBattleLogAttack(&stage, &badgeWeapon_TatsumakiJumpInvolved);
    expect("Tornado Jump's wind", "");
    portBattleLogAttack(&bomb, &blast);
    expect("a bomb of the Bomb Squad", "Bomb Squad attacks.");
    portBattleLogAttack(&foe, &blast);
    expect("a foe with a move of no name", "Goomba attacks.");
    printf("battle_log_test: %s\n", sBad ? "FAIL" : "ok");
    return sBad;
}
