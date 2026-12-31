/* level_hold_test: "New level here" (port/settings/features/levels.cpp): the hold is asked for and the editor opens at
 * once, which takes Mario's keys on the next frame. The file must be kept by the time the editor lets go (Tab, a test
 * play), so a coin at Mario's feet is the level's and never the file's. The real levels_aurora.c and map_edits_pc.c,
 * run by the hooks they set; the rest of the game stands in (level_hold_stubs.c). */
#include "driver/seqdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "port/levels.h"
#include "port/map_edits.h"
#include "port/shops_kept.h"
#include <stdio.h>
#include <string.h>

void portLevelsInit(void);
void portMapEditsInit(void);

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static MarioWork sMario;
static PouchData sPouch;
MarioWork* marioGetPtr(void) { return &sMario; }
PouchData* pouchGetPtr(void) { return &sPouch; }
static BadgeShopWork sShop;
static PiantaParlorWork sParlor;
BadgeShopWork* bdsw = &sShop;
PiantaParlorWork* yuwp = &sParlor;
InformantWork _jdt;
BOOL marioChkCtrl(void) { return sMario.ctrlOffCount == 0; }
BOOL marioChkKey(void) { return sMario.keyOffCount == 0; }
s32 marioCtrlOffChk(void) { return sMario.ctrlOffCount; }
s32 marioKeyOffChk(void) { return sMario.keyOffCount; }
s32 marioKeyOff(void) { return ++sMario.keyOffCount; }
s32 marioKeyOn(void) { return --sMario.keyOffCount; }
SequenceType seqGetSeq(void) { return SEQ_GAME; }
/* (modes_aurora.c's: held for any reason, or not Mario) */
int portModeStartWaits(void) { return sMario.characterId != 0 || sMario.keyOffCount > 0 || sMario.ctrlOffCount > 0; }

/* (who walks with Mario is kept with the file and put back as the hold ends: walkers_test.c has the rest) */
#include "port/walkers.h"
static int sWalkersKept, sWalkersPut;
void portWalkersKeep(PortWalkers* w) { (void)w; sWalkersKept++; }
void portWalkersPut(const PortWalkers* w, const char* who) { (void)w, (void)who; sWalkersPut++; }

static int (*sPre)(void);
static void (*sPost)(void);
void portModHostAddHook(int kind, int slot, void* fn) {
    (void)slot;
    if (kind == 0) {
        sPre = (int (*)(void))fn;
    } else {
        sPost = (void (*)(void))fn;
    }
}

static int sFails;
static void check(const char* what, int is, int want) {
    if (is != want) {
        printf("FAIL %s: %d, should be %d\n", what, is, want);
        sFails++;
    }
}

/* one game frame: the hooks before and after marioStMain; coin: the items' turn between them picks one up */
static int frame(int coin) {
    int kept = -1;
    sPre();
    if (coin) {
        kept = portLevelCoinsKept(1);
        sPouch.coins = (s16)(sPouch.coins + (kept ? 0 : 1));
    }
    sPost();
    return kept;
}

static void begin(int keyOff, int ctrlOff, int hero) {
    int i;
    portMapEditsHold(0);
    portLevelHoldEnd();
    for (i = 0; i < 4; i++) {
        frame(0);
    }
    memset(&sMario, 0, sizeof(sMario));
    sMario.keyOffCount = (s8)keyOff;
    sMario.ctrlOffCount = (s8)ctrlOff;
    sMario.characterId = (s8)hero;
    sPouch.coins = 10;
    portLevelHoldBegin(0); /* (portLevelEditorOpen: the hold asked, then start()'s) */
    portMapEditsHold(1);
}

int main(void) {
    int i;
    strcpy(sGp.currentMapName, "gor_01");
    portMapEditsInit();
    portLevelsInit();

    begin(0, 0, 0);
    for (i = 0; i < 5; i++) {
        frame(0);
    }
    check("the file is kept while the editor is open", portLevelHoldKept(), 1);
    portMapEditsHold(0); /* Tab */
    check("a coin in the first frame of play is the level's", frame(1), 1);
    check("the file's coins", sPouch.coins, 10);

    /* a badge bought in the level, the stock a level's later story brings to Rogueport (seq_mapchange.c's restock, with
       the word that says so), the parlor's tokens and a rumour: none of it is the file's once the hold is over */
    portMapEditsHold(0);
    portLevelHoldEnd();
    for (i = 0; i < 4; i++) {
        frame(0);
    }
    sShop.special_table[3] = 1;
    sParlor.tokens = 40;
    begin(0, 0, 0);
    for (i = 0; i < 5; i++) {
        frame(0);
    }
    sShop.special_table[3] = 0;
    sShop.special_table[7] = 1;
    sGp.gswf[GSWF_BADGESHOP_STG4_STOCK_ADDED / 32] |= 1u << (GSWF_BADGESHOP_STG4_STOCK_ADDED % 32);
    sParlor.tokens = 0;
    _jdt.readFlags.ketiRead[0] = 1;
    portMapEditsHold(0);
    portLevelHoldEnd();
    for (i = 0; i < 4; i++) {
        frame(0);
    }
    check("a badge bought in a level is in the shop again", sShop.special_table[3], 1);
    check("a later chapter's stock doesn't stay", sShop.special_table[7], 0);
    check("nor the word for it", (int)(sGp.gswf[GSWF_BADGESHOP_STG4_STOCK_ADDED / 32] >>
                                       (GSWF_BADGESHOP_STG4_STOCK_ADDED % 32)) & 1, 0);
    check("the parlor's tokens", sParlor.tokens, 40);
    check("a rumour heard", _jdt.readFlags.ketiRead[0], 0);

    /* a scene's own hold is still waited for, and the file is kept as it ends, the editor still open */
    begin(1, 0, 0);
    for (i = 0; i < 5; i++) {
        frame(0);
    }
    check("not in the middle of a scene", portLevelHoldKept(), 0);
    sMario.keyOffCount--;
    frame(0);
    check("kept once the scene is over", portLevelHoldKept(), 1);

    begin(0, 0, 1);
    for (i = 0; i < 5; i++) {
        frame(0);
    }
    check("not in Peach's part", portLevelHoldKept(), 0);
    check("who walks with Mario kept with the file", sWalkersKept > 0, 1);
    check("and put back as each hold ended", sWalkersPut, sWalkersKept);

    printf("level_hold_test: %s\n", sFails ? "FAILED" : "ok");
    return sFails != 0;
}
