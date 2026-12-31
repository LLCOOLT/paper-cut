/* A wanted poster's bounty and a save state (tests/port/wanted_state_check.py): the port's own
 * wanted_posters_aurora.c, its data where the build puts it, and a room of the test's own. The state made beside the
 * bounty is loaded after another room: the one Mario meets is still the wanted one, its battle the poster's.
 * Compiled twice: WANTED, the real file with a few ways in; else the test and the little of the game it asks. */
#ifdef WANTED
#include "wanted_posters_aurora.c"

/* as evt_wp_place leaves it, the bounty standing in its room */
int wantedPlace(int p) {
    if (!makeBattle(p)) {
        return 0;
    }
    sPlaced = p;
    return 1;
}
int wantedBattle(BattleWork* wp) { /* the poster whose bounty's battle this is, -1 none */
    BOOL result = 0;
    unitSetupPre(&result, &wp);
    return sFought;
}
int wantedHere(void) { return sPlaced; }
int wantedKind(void) { /* whom the battle its NPC points at is with */
    return sInfo.select == NULL ? -1 : (int)sInfo.select->groupSetup->enemyData->unitKindParams->unitType;
}
#else
#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "data/mapdata.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "mario/mariost.h"
#include "port/enemy_variant.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

size_t portSnapSection(int which, char** start);
int wantedPlace(int p);
int wantedBattle(BattleWork* wp);
int wantedKind(void);
int wantedHere(void);
void portWantedFrame(void);

/* --- the game asked --- */
static GlobalWork sGame;
GlobalWork* gp = &sGame;
static NpcEntry sNpc;
static NpcWork sNpcs;
static FieldBattleInfo sField;
static BattleWork sBattle;
static PortEnemyVariant sArmed[PORT_VARIANT_ARMED_MAX];
static int sArmedCount;

static BattleUnitKind sKinds[2];
static BattleUnitSetup sUnits[1];
static BattleGroupSetup sGroups;
static NpcBattleSelect sSelects[2];
static NpcSetupBattleInfo sTable[2];
static union {
    AreaData area;
    char room[sizeof(AreaData) + 8 * sizeof(void*)];
} sArea;

AreaData* areaDataPtr(const char* area) { /* (the area's table: one fight with the kind of the poster there) */
    const int hei = strcmp(area, "hei") == 0;
    sKinds[hei].unitType = hei ? UNIT_GOOMBA : UNIT_DARK_PUFF;
    sKinds[hei].maxHp = 2;
    sUnits[0].unitKindParams = &sKinds[hei];
    sUnits[0].alliance = 1;
    sGroups.numEnemies = 1;
    sGroups.enemyData = sUnits;
    sSelects[0].weight = 1;
    sSelects[0].groupSetup = &sGroups;
    sSelects[0].stageData = (void*)&sArea;
    sTable[0].name = "a fight";
    sTable[0].select = sSelects;
    sArea.area.btlSetupTbl = sTable;
    return &sArea.area;
}
NpcWork* portNpcFieldWork(void) { return &sNpcs; }
struct NpcEntry* npcNameToPtr_NoAssert(const char* name) {
    return (sNpc.flags & NPC_FLAG_USED) != 0 && strcmp(sNpc.description, name) == 0 ? &sNpc : NULL;
}
unsigned int gPortRoomVisit;
int portSideJobOn(const char* key) { return 1; }
int portStoryReached(int story) { return 0; }
const char* sjTr(const char* english) { return english; }
BOOL swGet(s32 id) { return 0; }
s32 seqCheckSeq(void) { return 0; }
SequenceType seqGetSeq(void) { return SEQ_GAME; }
FieldBattleData* fbatGetPointer(void) {
    static FieldBattleData data;
    return &data;
}
s32 BattleInformationGetResult(FieldBattleInfo* info) { return 4; } /* (each battle here is fled) */
u32 marioStGetSystemLevel(void) { return 0; }
int marioChkCtrl(void) { return 0; }
void* battleGetUnitMonosiriPtr(int kind) { return NULL; }
const char* portGameLayout(const char* text, int columns, int lines) { return text; }
void portEnemyVariantInit(PortEnemyVariant* v, int baseKind) {
    memset(v, 0, sizeof(*v));
    v->baseKind = baseKind;
}
int portEnemyVariantArmed(const PortEnemyVariant** list) {
    *list = sArmed;
    return sArmedCount;
}
void portEnemyVariantArm(const PortEnemyVariant* list, int count) {
    memcpy(sArmed, list, sizeof(PortEnemyVariant) * (size_t)count);
    sArmedCount = count;
}

/* --- a state: the sections, as savestate_aurora.c copies them --- */
static char* sKept[2];
static void state(int load) {
    int k;
    for (k = 0; k < 2; k++) {
        char* at;
        const size_t size = portSnapSection(k, &at);
        if (size == 0) {
            printf("no sections\n");
            exit(2);
        }
        if (!load) {
            sKept[k] = malloc(size + 1);
            memcpy(sKept[k], at, size);
        } else {
            memcpy(at, sKept[k], size);
        }
    }
}

static void room(const char* map) {
    snprintf(sGame.currentMapName, sizeof(sGame.currentMapName), "%s", map);
    gPortRoomVisit++; /* (as seq_mapchange.c's _load) */
    portWantedFrame();
}

static int sBad;
static void check(const char* what, int is, int wanted) {
    if (is != wanted) {
        printf("FAILED %s: %d, wanted %d\n", what, is, wanted);
        sBad = 1;
    }
}

int main(void) {
    sNpcs.entries = &sNpc;
    sNpcs.total = 1;
    sNpc.flags = NPC_FLAG_USED;
    snprintf(sNpc.description, sizeof(sNpc.description), "pc_wp_bounty");
    sField.setup = &sNpc.battleInfo;
    sBattle.fbatInfo = &sField;

    room("hei_03");
    check("the Grand Goomba placed", wantedPlace(0), 1);
    check("its battle", wantedBattle(&sBattle), 0);
    sArmedCount = 0;
    portWantedFrame();
    state(0);
    room("win_00");
    check("none in the next room", wantedBattle(&sBattle), -1);
    check("another there", wantedPlace(1), 1);
    check("that one's battle", wantedBattle(&sBattle), 1);
    sArmedCount = 0;

    snprintf(sGame.currentMapName, sizeof(sGame.currentMapName), "hei_03"); /* (the game's memory, the state's too) */
    state(1);
    portWantedFrame();
    check("the state loaded: the wanted one's battle", wantedBattle(&sBattle), 0);
    check("... armed", sArmedCount, 1);
    check("... with the poster's own", strcmp(sArmed[0].name, "Grand Goomba"), 0);
    check("the fight its NPC points at", wantedKind(), UNIT_GOOMBA);

    /* a save loaded in the very room: its people are new, the bounty not placed yet */
    sNpc.flags = 0;
    room("hei_03");
    check("the same room loaded anew: no bounty there yet", wantedHere(), -1);
    return sBad;
}
#endif
