/* 0.7.1's Remake rules and its pipe room, on the game's real sources with no game run: the Pit's shop, Appeal, Power
 * Bounce, the Flower Fuzzy, the Glitz Pit's conditions (waking a sleeper: battle_rules_test.c), which pipe is open when, and the voices'
 * filters. Built and run by tests/port/rules071_test.py, which compiles this file once for each PART (the source it
 * takes in, so its own functions can be asked) and links them; what the sources ask of the rest of the game and no
 * test reaches ends the program by name.
 *
 * The linked remake here is made up: a shop and parameters with numbers of our own, in the shape rules_pc.c reads. */

#if defined(PART_RULES)
#include "../../port/src/common/rules_pc.c"
void tPitShop(int want) { pitShop(want); }

#elif defined(PART_SYNC)
#include "../../port/src/common/statesync_battle_pc.c"
void tHostSet(const char* s) {
    free(sHostSet);
    sHostSet = NULL;
    if (s != NULL) {
        sHostSet = (char*)malloc(strlen(s) + 1);
        strcpy(sHostSet, s);
    }
}

#elif defined(PART_MAPS)
#include "port/map_edits.h"
void tAddBuiltin(const char* source, const char* room, const PortMapThing* t);
#define portMapEditsAddBuiltin tAddBuiltin
#include "../../port/src/common/remake_maps_pc.c"
PortMapThing tThing[128];
char tRoom[128][12];
int tThings;
void tAddBuiltin(const char* source, const char* room, const PortMapThing* t) {
    (void)source;
    snprintf(tRoom[tThings], sizeof(tRoom[0]), "%s", room);
    tThing[tThings++] = *t;
}
void tBuiltin(void) { builtinSet(); }

#elif defined(PART_EDITS)
#include "../../port/src/common/map_edits_pc.c"
int tUnlocked(const PortMapThing* t) { return unlocked(t); }

#elif defined(PART_SFX)
#include "../../port/src/common/remake_sfx_pc.c"
double tLowHz(float a) { return lowPassHz(a); }
double tHighHz(float a) { return highPassHz(a); }
void tFilter(short* pcm, unsigned n, unsigned from, unsigned to, double rate, float low, float high, float band) {
    Pitch v;
    memset(&v, 0, sizeof(v));
    v.muffle = low;
    v.highPass = high;
    v.bandPass = band;
    waveFilter(pcm, n, from, to, rate, &v);
}

#else /* --- the test itself --- */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "battle/battle.h"
#include "battle/battle_actrecord.h"
#include "battle/battle_audience.h"
#include "battle/battle_unit.h"
#include "data/item_data.h"
#include "driver/hitdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_badgeshop.h"
#include "evt/evt_bero.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "mario/mariost.h"
#include "port/gameplus.h"
#include "port/map_edits.h"
#include "port/remake_elf.h"
#include "port/remake_maps.h"
#include "port/rules.h"
#include "port/save_words.h"
#include "port/statesync.h"

static int sBad, sDone;
#define CHECK(c, ...)                              \
    do {                                           \
        sDone++;                                   \
        if (!(c)) {                                \
            if (sBad++ < 40) {                     \
                printf("FAIL %d: ", __LINE__);     \
                printf(__VA_ARGS__);               \
                printf("\n");                      \
            }                                      \
        }                                          \
    } while (0)

void tPitShop(int want);
void tHostSet(const char* s);
void tBuiltin(void);
int tUnlocked(const PortMapThing* t);
double tLowHz(float a);
double tHighHz(float a);
void tFilter(short* pcm, unsigned n, unsigned from, unsigned to, double rate, float low, float high, float band);
extern PortMapThing tThing[128];
extern char tRoom[128][12];
extern int tThings;

/* --- the rest of the game --- */
static GlobalWork sGp;
GlobalWork* gp = &sGp;
static BattleWork sBattle;
BattleWork* _battleWorkPointer = &sBattle;

static struct {
    char key[48];
    int v;
} sSet[512];
static int sSets;
int* portSettingsFind(const char* key) {
    int i;
    for (i = 0; i < sSets; i++) {
        if (strcmp(sSet[i].key, key) == 0) {
            return &sSet[i].v;
        }
    }
    return NULL;
}
int* portSettingsDeclare(const char* key, int def, int min, int max) {
    int* v = portSettingsFind(key);
    (void)min;
    (void)max;
    if (v == NULL) {
        snprintf(sSet[sSets].key, sizeof(sSet[0].key), "%s", key);
        v = &sSet[sSets++].v;
        *v = def;
    }
    return v;
}
static void set(const char* key, int v) { *portSettingsDeclare(key, 0, 0, 1) = v; }

static int sOnline, sHost, sAll071 = 1, sAp, sOpen, sTrack[9];
int portStateSyncOn(void) { return sOnline; }
int ssNetIsHost(void) { return sHost; }
int ssNetAllRules071(void) { return sAll071; }
int portApSessionOn(void) { return sAp; }
int portOpenOn(void) { return sOpen; }
/* (an open-world file: a room's story is its chapter's own, the sewers' and the plaza's Rogueport's) */
static int trackHere(void) {
    const char* m = gp->currentMapName;
    return strncmp(m, "tou", 3) == 0 ? 3 : strncmp(m, "usu", 3) == 0 ? 4 : strncmp(m, "muj", 3) == 0 ? 5 : strncmp(m, "bom", 3) == 0 ? 7 : 0;
}
s32 portOpenStoryGet(s32 v) { return sOpen ? sTrack[trackHere()] : v; }
s32 portOpenStoryPeek(s32 v) { return portOpenStoryGet(v); }
int portOpenChapterStory(int c) { return sOpen && c >= 1 && c <= 8 ? sTrack[c] : 0; }
int portOpenStoryNow(int t) { return sOpen ? sTrack[t] : 0; }
void portLogFlushSoon(void) {}
s32 psndSFXOn_3D(const char* name, Vec* position) { return -1; }
void psndSFX_vol(s32 id, u8 vol) {}
int portApNativeOption(int option) { return 0; }
#undef pow
#undef sin
#undef cos
/* (the C library's) */
double pow(double, double);
double sin(double);
double cos(double);
double ttyd_pow(double x, double e) { return pow(x, e); }
double ttyd_sin(double x) { return sin(x); }
double ttyd_cos(double x) { return cos(x); }

BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 i) { return i >= 0 ? wp->units[i] : NULL; }
BattleUnit* BattleGetMarioPtr(BattleWork* wp) { return wp->units[1]; }
BattleUnit* BattleGetPartyPtr(BattleWork* wp) { return wp->units[2]; }
static int sCharged, sDifficulty;
BOOL BtlUnit_CheckStatus(BattleUnit* u, StatusEffectType t) { return sCharged && t == STATUS_CHARGE; }
s32 BattleActionCommandGetDifficulty(BattleWork* w) { return sDifficulty; }
s32 battleAcTimingA_GetSuccessFrame(BattleWork* work);

/* --- a made-up linked remake --- */
typedef struct Row {
    const char* a;
    const char* b;
    unsigned u;
    float f;
} Row;
static Row sShopRows[20], sFieldRows[4], sBattleRows[2];
static int sShopN, sFieldN, sBattleN, sVersion;
struct RtElf {
    const Row* rows;
    int n;
    RtSym sym;
    int room; /* the plaza's: 1 its links (one, by a pipe to the remake's pipe room), 2 its things (that pipe) */
};
static int sPlaza; /* the made-up remake has the plaza's pipe */
int rtRemakeVersion(void) { return sVersion; }
RtElf* rtElfLoad(const char* rel) {
    static struct RtElf e[3], room[2] = {{NULL, 1, {0}, 1}, {NULL, 1, {0}, 2}};
    if (sPlaza && strstr(rel, "map/gor_01/")) {
        RtElf* r = &room[strstr(rel, "data_Mobj") != NULL];
        r->sym.size = 0x158;
        return r;
    }
    const int k = strstr(rel, "data_ui") ? 0 : strstr(rel, "param_field") ? 1 : strstr(rel, "battle/data_Parameter") ? 2 : -1;
    if (k < 0) {
        return NULL;
    }
    e[k].rows = k == 0 ? sShopRows : k == 1 ? sFieldRows : sBattleRows;
    e[k].n = k == 0 ? sShopN : k == 1 ? sFieldN : sBattleN;
    e[k].sym.size = (uint64_t)e[k].n * 24;
    return e[k].n > 0 ? &e[k] : NULL;
}
void rtElfFree(RtElf* e) {}
const RtSym* rtElfSymSuffix(const RtElf* e, const char* suffix) { return &((RtElf*)e)->sym; }
long rtElfNum(const RtElf* e, const char* suffix) { return e->n; }
int rtElfCheckTable(const char* rel, const RtSym* s, uint64_t stride, long n) { return stride == 24 || stride == 0x158; }
const RtSym* rtElfPtr(const RtElf* e, const RtSym* s, uint64_t off, uint64_t* into) {
    *into = 0;
    return &e->sym;
}
const char* rtElfStr(const RtElf* e, const RtSym* s, uint64_t off) {
    if (e->room == 1) {
        return off == 0x38 ? "pipe/0" : off == 0x40 ? "#hee705af2b035441c" : NULL;
    }
    if (e->room == 2) {
        return off == 8 ? "pipe" : NULL;
    }
    return off % 24 == 0 ? e->rows[off / 24].a : e->rows[off / 24].b;
}
uint32_t rtElfU32(const RtElf* e, const RtSym* s, uint64_t off) { return e->room ? 1 : e->rows[off / 24].u; }
float rtElfF32(const RtElf* e, const RtSym* s, uint64_t off) { return e->room ? (float)off : e->rows[off / 24].f; }
static int sFits; /* the rooms' fits are made (on a first launch they aren't yet) */
int portRemakeBridgeRoomToGc(const char* gcMap, const float r[3], float gc[3]) {
    if (sFits) {
        gc[0] = r[0] * 10.0f;
        gc[1] = 0.0f;
        gc[2] = r[2] * 10.0f;
    }
    return sFits;
}
/* (a floor at 0 everywhere) */
HitEntry* hitCheckFilter(HitFilterCallback filter, f32* hx, f32* hy, f32* hz, f32* d, f32* nx, f32* ny, f32* nz, f32 x,
                         f32 y, f32 z, f32 dx, f32 dy, f32 dz) {
    static int sFloor;
    *hx = x;
    *hy = 0.0f;
    *hz = z;
    return dy < 0.0f ? (HitEntry*)&sFloor : NULL;
}
void portGameplus2Declare(void) {}
int rtNameEq(const char* key, const char* name) { return strcmp(key, name) == 0; }

static void link_(int on) {
    static int sSerial = 1;
    /* (each table is read once a link: unlinked first, so a new one is read again) */
    sVersion = on ? RT_REMAKE_SUPPORTED : sVersion == 0 ? 0 : RT_REMAKE_SUPPORTED + 100 + sSerial++;
}

/* --- the Pit's shop --- */
static const s32 kGameGoods[] = {ITEM_MUSHROOM, ITEM_SUPER_SHROOM, ITEM_HONEY_SYRUP,
                                 ITEM_MAPLE_SYRUP, ITEM_FIRE_FLOWER, ITEM_THUNDER_RAGE, 0};

static void goods(const s32* want, const char* what) {
    int i;
    for (i = 0; want[i] != 0; i++) {
        CHECK(badge_bottakuru100_table[i] == want[i], "%s: good %d is 0x%X, not 0x%X", what, i,
              (unsigned)badge_bottakuru100_table[i], (unsigned)want[i]);
    }
    CHECK(badge_bottakuru100_table[i] == 0, "%s: more than %d goods", what, i);
    CHECK(getBadgeBottakuru100TableMaxCount() == i, "%s: the menu's count", what);
}

/* every good on every floor: the price x (floor + add) / 10, at most most, or a fixed one */
static void prices(int add, int most, int fixedItem, int fixed, const char* what) {
    int floor, i;
    for (floor = 0; floor < 100; floor++) {
        for (i = 0; badge_bottakuru100_table[i] != 0; i++) {
            const int item = badge_bottakuru100_table[i], buy = itemDataTable[item].buy_price;
            int want = item == fixedItem ? fixed : (floor + add) * buy / 10;
            want = most > 0 && want > most ? most : want;
            CHECK(portRulesPitPrice(item, buy, floor) == want, "%s: item 0x%X on floor %d: %d, not %d", what, item, floor,
                  portRulesPitPrice(item, buy, floor), want);
        }
    }
}

static void pit(void) {
    static const s32 kOurs[] = {ITEM_MUSHROOM,    ITEM_SUPER_SHROOM, ITEM_HONEY_SYRUP,  ITEM_MAPLE_SYRUP,
                                ITEM_FIRE_FLOWER, ITEM_THUNDER_RAGE, ITEM_ULTRA_SHROOM, ITEM_JAMMIN_JELLY, 0};
    static const s32 kMade[] = {ITEM_ICE_STORM, ITEM_MUSHROOM, ITEM_LIFE_SHROOM, 0};
    static const s32 kMade2[] = {ITEM_ICE_STORM, 0};
    char name[4][64], said[1024];
    int i;
    link_(0);
    tPitShop(0);
    goods(kGameGoods, "off");
    prices(11, 0, 0, 0, "off");
    CHECK(portRulesPitShare(said, sizeof(said)) == 0, "off: nothing for a guest");
    set("rules_pit_shop", 1);
    tPitShop(1);
    goods(kOurs, "on, unlinked");
    prices(11, 0, 0, 0, "on, unlinked");
    tPitShop(1);
    goods(kOurs, "on, asked again");
    set("rules_pit_shop", 0);
    tPitShop(0);
    goods(kGameGoods, "off again");
    /* a linked one, its rows among other shops' (names in another case, as the remake's) */
    for (i = 0; i < 3; i++) {
        snprintf(name[i], sizeof(name[i]), "xx_yy_%s", itemDataTable[kMade[i]].name + 3);
        name[i][6] = (char)(name[i][6] >= 'a' && name[i][6] <= 'z' ? name[i][6] - 32 : name[i][6]);
    }
    sShopRows[0] = (Row){"another_shop", name[2], 7, 0};
    sShopRows[1] = (Row){"badge_bottakuru100_table", name[0], 0, 0};
    sShopRows[2] = (Row){NULL, name[1], 33, 0};
    sShopRows[3] = (Row){NULL, name[2], 0, 0};
    sShopRows[4] = (Row){"a_third", name[1], 5, 0};
    sShopN = 5;
    sFieldRows[0] = (Row){"something else", NULL, 0, 4};
    sFieldRows[1] = (Row){"#hb1069c88d38fe1a5", NULL, 0, 23};
    sFieldRows[2] = (Row){"#ha694125ab0b6f8d2", NULL, 0, 120};
    sFieldN = 3;
    link_(1);
    tPitShop(0);
    goods(kGameGoods, "linked, off");
    prices(11, 0, 0, 0, "linked, off");
    set("rules_pit_shop", 1);
    tPitShop(1);
    goods(kMade, "linked");
    prices(23, 120, ITEM_MUSHROOM, 33, "linked");
    /* online: a guest with no remake plays the host's; a guest with another plays the host's too */
    sOnline = sHost = 1;
    CHECK(portRulesPitShare(said, sizeof(said)) > 0, "a host has its shop to tell");
    CHECK(portRulesPitShare(said, 40) == 0, "no room: nothing half told");
    portRulesPitShare(said, sizeof(said));
    {
        char all[1200];
        snprintf(all, sizeof(all), "rules_pit_shop=1\n%s=%d\n%s", PORT_RULES071_KEY, portStateSyncRules071(), said);
        sHost = 0;
        tHostSet(all);
    }
    link_(0);
    tPitShop(1);
    goods(kMade, "an unlinked guest");
    prices(23, 120, ITEM_MUSHROOM, 33, "an unlinked guest");
    tHostSet("rules_pit_shop=1\nrules071_appeal=25\n");
    link_(1);
    tPitShop(1);
    tPitShop(0);
    tPitShop(1);
    goods(kOurs, "a linked guest of an unlinked host");
    prices(11, 0, 0, 0, "a linked guest of an unlinked host");
    sOnline = 0;
    tHostSet(NULL);
    tPitShop(0);
    goods(kGameGoods, "after all of it");
    /* files not as expected: 0.7.0's */
    sShopRows[2].b = "xx_yy_no_such_item";
    link_(0);
    tPitShop(1);
    link_(1);
    tPitShop(1);
    goods(kOurs, "an unknown good");
    tPitShop(0);
    sShopRows[2].b = name[1];
    sFieldN = 2;
    link_(0);
    tPitShop(1);
    link_(1);
    tPitShop(1);
    goods(kOurs, "no most price");
    tPitShop(0);
    sFieldN = 3;
    (void)kMade2;
    set("rules_pit_shop", 0);
    goods(kGameGoods, "off at last");
}

/* --- Appeal --- */
s32 BattleAudience_GetPPAudienceNum(void); /* (the source declares it itself) */
static int appeal(int crowd, int badges) {
    BattleUnit u;
    int i;
    memset(&u, 0, sizeof(u));
    memset(&sBattle.audience, 0, sizeof(sBattle.audience));
    for (i = 0; i < crowd; i++) {
        sBattle.audience.members[i].flags = 1; /* present */
    }
    CHECK(BattleAudience_GetPPAudienceNum() == crowd, "the crowd counts %d of %d", (int)BattleAudience_GetPPAudienceNum(), crowd);
    u.badgesEquipped.SuperAppeal = (s8)badges;
    BattleAudience_Case_Appeal(&u);
    return (int)sBattle.audience.starPowerGain;
}

static void appeals(void) {
    int crowd, badges, turn;
    sBattleRows[0] = (Row){"#he43c467f6a9dcd7d", NULL, 0, 41};
    sBattleN = 1;
    for (turn = 0; turn < 4; turn++) { /* linked or not, remake balance on or off */
        const int linked = turn & 1, on = turn >> 1, base = linked && on ? 41 : 25;
        link_(linked);
        set("remake_balance", on);
        for (crowd = 0; crowd <= 200; crowd += 7) {
            for (badges = 0; badges < 3; badges++) {
                const int want = crowd == 0 ? 0 : crowd / 4 + base + 25 * badges;
                CHECK(appeal(crowd, badges) == want, "Appeal, linked %d, on %d, crowd %d, badges %d: %d, not %d", linked, on,
                      crowd, badges, appeal(crowd, badges), want);
            }
        }
    }
    link_(1);
    CHECK(portRulesAppealBase(25) == 41, "on, linked");
    sOnline = 1;
    sHost = 0;
    link_(0);
    tHostSet("rules071_appeal=41\n");
    CHECK(portRulesAppealBase(25) == 41, "a guest counts from the host's");
    sOnline = 0;
    tHostSet(NULL);
    set("remake_balance", 0);
}

/* --- Power Bounce --- */
static void bounces(void) {
    static u8 work[4096]; /* (the timing's own work: its flags only) */
    int n, on, window[7][30];
    (void)work;
    for (on = 0; on < 2; on++) {
        set("remake_balance", on);
        for (sDifficulty = 0; sDifficulty < 7; sDifficulty++) {
            for (n = 0; n < 30; n++) {
                int w;
                sBattle.actionCommands.resultCount = n;
                memset(sBattle.actionCommands.work, 0xFF, sizeof(sBattle.actionCommands.work)); /* (it narrows: flag 2) */
                w = battleAcTimingA_GetSuccessFrame(&sBattle);
                CHECK(on == 0 || w == window[sDifficulty][n], "difficulty %d, bounce %d: %d frames, the game's %d", sDifficulty,
                      n, w, window[sDifficulty][n]);
                CHECK(n == 0 || on == 1 || w <= window[sDifficulty][n - 1], "it narrows");
                window[sDifficulty][n] = w;
            }
            CHECK(window[sDifficulty][0] > window[sDifficulty][8], "the window does narrow");
        }
    }
    set("remake_balance", 0);
}

/* --- the Flower Fuzzy --- */
static BattleUnit sUnit[4];
static void units(void) {
    int i;
    memset(sUnit, 0, sizeof(sUnit));
    sUnit[1].currentKind = UNIT_MARIO;
    sUnit[2].currentKind = UNIT_GOOMBELLA;
    sUnit[3].currentKind = UNIT_FLOWER_FUZZY;
    sUnit[3].alliance = 1;
    for (i = 0; i < 4; i++) {
        sBattle.units[i] = &sUnit[i];
    }
}

static int targets(int multiple, int mario) {
    static BattleWeapon w;
    BattleWorkWeaponTargets* d = &sBattle.weaponTargets;
    memset(d, 0, sizeof(*d));
    memset(&w, 0, sizeof(w));
    w.targetClassFlags = multiple ? TARGET_CLASS_MULTIPLE : 0;
    d->weapon = &w;
    d->unitId = 3;
    d->targets[0].unitIdx = 2;
    d->targets[1].unitIdx = 1;
    d->targetIndices[0] = 0;
    d->targetIndices[1] = 1;
    d->numTargets = (s8)(mario ? 2 : 1);
    portRulesTargets(d);
    return d->numTargets * 10 + d->targets[d->targetIndices[0]].unitIdx;
}

static void fuzzy(void) {
    units();
    CHECK(targets(0, 1) == 22 && targets(1, 1) == 22, "off: both, as the game has it");
    set("rules_flower_fuzzy", 1);
    CHECK(targets(0, 1) == 11, "on: the drains are Mario's");
    CHECK(targets(1, 1) == 22, "on: the magic is on both");
    CHECK(targets(0, 0) == 12, "Mario out of reach: the partner");
    sUnit[3].currentKind = UNIT_FUZZY;
    CHECK(targets(0, 1) == 22, "another Fuzzy: as the game has it");
    set("rules_flower_fuzzy", 0);
}

/* --- the Glitz Pit's conditions --- */
static void glitz(void) {
    static FieldBattleInfo info;
    const char* speech = "as it was";
    int mode, after, id = -7, param = -7, param2 = -7, fp, attacks, supports, on;
    for (mode = 0; mode < 40; mode++) {
        for (after = 0; after < 2; after++) {
            CHECK(portRulesGlitzRule(mode, after, 1, &speech, &id, &param, &param2) == 0 && id == -7 && param == -7 && param2 == -7 &&
                      strcmp(speech, "as it was") == 0,
                  "off: match %d is the game's own", mode);
        }
    }
    sBattle.fbatInfo = &info;
    for (on = 0; on < 2; on++) {
        set("rules_glitz_conditions", on);
        for (fp = 0; fp < 3; fp++) {
            for (attacks = fp; attacks < 4; attacks++) {
                for (supports = 0; supports < 3; supports++) {
                    const int kept = on ? attacks + supports > 0 : fp > 0;
                    sBattle.actRecord.partnerFpMoves = (u8)fp;
                    sBattle.actRecord.partnerAttackMoves = (u8)attacks;
                    sBattle.actRecord.partnerSupportMoves = (u8)supports;
                    info.ruleType = ACT_RECORD_COND_PARTNERS_USE_MOVES_MORE;
                    info.ruleParam = 1;
                    info.ruleParam2 = 255;
                    info.ruleKeepResult = 0;
                    BtlActRec_JudgeRuleKeep();
                    CHECK((info.ruleKeepResult == 6) == kept, "conditions %d: %d FP moves, %d attacks, %d supports: %d", on, fp,
                          attacks, supports, (int)info.ruleKeepResult);
                }
            }
        }
    }
    for (mode = 0; mode < 40; mode++) {
        const int got = portRulesGlitzRule(mode, 0, 1, &speech, &id, &param, &param2);
        CHECK(got == (mode == 0 || mode == 10), "on: match %d", mode);
        CHECK(mode != 0 || id == 0, "Rawk Hawk: none");
        CHECK(mode != 10 || (id == ACT_RECORD_COND_PARTNERS_USE_MOVES_MORE && param == 1 && param2 == 255), "the Iron Adonises");
    }
    set("rules_glitz_conditions", 0);
}

/* --- the pipe room --- */
static void room(const char* map, const char* enter) {
    snprintf(gp->currentMapName, sizeof(gp->currentMapName), "%s", map);
    snprintf(gp->beroEnterName, sizeof(gp->beroEnterName), "%s", enter);
}

/* pipes to `to` in `map` now, as the map edits place them */
static int pipes(const char* map, const char* to) {
    int i, n = 0;
    room(map, "");
    for (i = 0; i < tThings; i++) {
        n += tThing[i].setting == PORT_RM_PIPE_ROOM && strcmp(tRoom[i], map) == 0 && strcmp(tThing[i].to, to) == 0 &&
             !tThing[i].hidden && tUnlocked(&tThing[i]);
    }
    return n;
}

static int raw(int flag) { return (gp->gswf[flag / 32] >> (flag % 32)) & 1; }

/* the four floor pairs, by number: the sewer room, the town, the first story step they're open at */
static const struct {
    const char *sewer, *town;
    int number, step;
} kPairs[] = {{"tik_16", "gor_01", 0, 0},
              {"tik_16", "tou_01", 3, STORY_STG3_50_THOUSAND_YEAR_DOOR},
              {"tik_17", "usu_01", 4, STORY_STG4_30_THOUSAND_YEAR_DOOR},
              {"tik_17", "bom_02", 7, STORY_STG7_52_THE_PEDESTAL}};
static const struct {
    int flag, step;
} kLedge[] = {{GSWF_TIK16_PIPE_NOK_OPEN, STORY_STG1_30_ZESS_T},
              {GSWF_TIK16_PIPE_MRI_OPEN, STORY_STG2_40_THOUSAND_YEAR_DOOR},
              {GSWF_TIK17_PIPE_MUJ_OPEN, STORY_STG5_63_KEELHAUL_ANYTIME},
              {GSWF_TIK17_PIPE_PIK_OPEN, STORY_STG6_70_THOUSAND_YEAR_DOOR},
              {GSWF_TIK16_BIG_BLOCK_BROKEN, STORY_STG1_30_ZESS_T},
              {GSWF_TIK17_BIG_BLOCK_BROKEN, STORY_STG5_63_KEELHAUL_ANYTIME}};

/* Mario comes into map with an entrance table of the room's own: the new entrances' count, each one's far end there */
static int entrances(const char* map, int blueSwitch) {
    static BeroEntry own[3];
    static EventEntry ev;
    const BeroEntry* t;
    int n = 0;
    memset(own, 0, sizeof(own));
    memset(&ev, 0, sizeof(ev));
    own[0].hitName = "first";
    own[1].hitName = "second";
    room(map, "");
    ev.lwData[0] = (EvtWord)own;
    portRemakePipesRoom(&ev);
    t = (const BeroEntry*)ev.lwData[0];
    CHECK(strcmp(t[0].hitName, "first") == 0 && strcmp(t[1].hitName, "second") == 0, "%s: its own entrances stay", map);
    for (t += 2; t->hitName != NULL; t++, n++) {
        CHECK(t->nextMapName != NULL && t->nextBeroName != NULL && portRemakePipeEntrance(t->hitName), "%s: %s", map, t->hitName);
    }
    (void)blueSwitch;
    return n;
}

static void pipeRoom(void) {
    int story, i, k, set_;
    link_(0);
    tBuiltin();
    /* off: nothing of it anywhere, every flag the save's own */
    set("remake_pipe_room", 0);
    for (story = 0; story <= 405; story++) {
        gp->gsw0 = story;
        for (k = 0; k < 4; k++) {
            CHECK(pipes(kPairs[k].sewer, kPairs[k].town) == 0 && pipes(kPairs[k].town, kPairs[k].sewer) == 0, "off, story %d", story);
        }
        for (i = GSWF_TIK16_PIPE_MRI_OPEN - 5; i <= GSWF_TIK17_BIG_BLOCK_BROKEN + 5; i++) {
            CHECK(!swGet(i), "off, story %d: flag %d", story, i);
        }
        CHECK(portRemakePipeLeads("tik_17", "dokan_2") == NULL, "off, story %d: the beach", story);
    }
    CHECK(entrances("tik_16", 0) == 0 && entrances("tik_17", 0) == 0 && entrances("gor_01", 0) == 0, "off: no entrance");
    CHECK(!raw(PORT_GSWF_PIPE_ROOM_SEEN), "off: the save untouched");
    /* on, a story file, every step, with Rogueport's switch hit or not */
    set("remake_pipe_room", 1);
    for (set_ = 0; set_ < 2; set_++) {
        memset(gp->gswf, 0, sizeof(gp->gswf));
        if (set_) {
            swSet(PORT_GSWF_PIPE_ROOM_ROGUEPORT);
        }
        for (story = 0; story <= 405; story++) {
            int links = 0;
            const char *a, *b;
            gp->gsw0 = story;
            for (k = 0; k < 4; k++) {
                const int want = k == 0 ? set_ : story >= kPairs[k].step;
                CHECK(pipes(kPairs[k].sewer, kPairs[k].town) == want, "story %d: pipe %d in the sewers", story, kPairs[k].number);
                CHECK(pipes(kPairs[k].town, kPairs[k].sewer) == want, "story %d: pipe %d in its town", story, kPairs[k].number);
                links += 2 * want;
            }
            for (k = 0; k < 6; k++) {
                room("tik_16", "");
                CHECK(!!swGet(kLedge[k].flag) == (story >= kLedge[k].step), "story %d: flag %d", story, kLedge[k].flag);
                CHECK(!raw(kLedge[k].flag), "the save's own flag stays");
            }
            /* number 5's old end on the beach is for who raised it; the village's stands with the ledge's */
            room("muj_02", "");
            CHECK(!swGet(GSWF_TIK17_PIPE_MUJ_OPEN), "story %d: the beach", story);
            CHECK(pipes("muj_01", "tik_17") == (story >= STORY_STG5_63_KEELHAUL_ANYTIME), "story %d: the village", story);
            CHECK((portRemakePipeLeads("tik_17", "dokan_2") != NULL) == (story >= STORY_STG5_63_KEELHAUL_ANYTIME), "leads");
            links += story >= STORY_STG5_63_KEELHAUL_ANYTIME;
            for (i = 0; portRemakePipeLink(i, &a, &b); i++) {
            }
            CHECK(i == links, "story %d: the Tracker shows %d ways, %d are there", story, i, links);
            /* no way to be shut in: where a ledge's pipe is open, the block before the lift is gone */
            CHECK(!(swGet(GSWF_TIK16_PIPE_NOK_OPEN) || swGet(GSWF_TIK16_PIPE_MRI_OPEN)) || swGet(GSWF_TIK16_BIG_BLOCK_BROKEN), "tik_16 shut");
            CHECK(!(swGet(GSWF_TIK17_PIPE_MUJ_OPEN) || swGet(GSWF_TIK17_PIPE_PIK_OPEN)) || swGet(GSWF_TIK17_BIG_BLOCK_BROKEN), "tik_17 shut");
        }
    }
    /* Mario coming out of a pipe that isn't open yet: it stands there */
    gp->gsw0 = 0;
    room("tou_01", PORT_RM_PIPE_NAME(3));
    for (i = k = 0; i < tThings; i++) {
        k += strcmp(tRoom[i], "tou_01") == 0 && strcmp(tThing[i].bero, PORT_RM_PIPE_NAME(3)) == 0 && tUnlocked(&tThing[i]);
    }
    CHECK(k == 1, "the pipe he comes out of");
    /* an old save (no flag of the pipe room's): Rogueport's open from where 0.7.0 had it, never later by itself */
    for (story = 0; story <= 405; story++) {
        memset(gp->gswf, 0, sizeof(gp->gswf));
        gp->gsw0 = story;
        CHECK(entrances("tik_16", 0) == 2, "tik_16's two");
        CHECK(raw(PORT_GSWF_PIPE_ROOM_ROGUEPORT) == (story >= STORY_STG1_31_FRANKLYS_HOUSE), "an old save at story %d", story);
        CHECK(raw(PORT_GSWF_PIPE_ROOM_SEEN), "looked at once");
        gp->gsw0 = 405;
        (void)entrances("tik_16", 0);
        CHECK(raw(PORT_GSWF_PIPE_ROOM_ROGUEPORT) == (story >= STORY_STG1_31_FRANKLYS_HOUSE), "only once (from story %d)", story);
        CHECK(entrances("tik_17", 0) == 2 && entrances("gor_01", 0) == 1 && entrances("tou_01", 0) == 1 &&
                  entrances("usu_01", 0) == 1 && entrances("muj_01", 0) == 1 && entrances("bom_02", 0) == 1 &&
                  entrances("hei_00", 0) == 0,
              "each room's");
    }
    /* an open-world file: a floor's pipe by its own chapter, at both ends alike, whatever Rogueport's story; the
       ledges and the blocks the game's */
    sOpen = 1;
    memset(gp->gswf, 0, sizeof(gp->gswf));
    for (i = 0; i <= 405; i += 5) {
        sTrack[0] = i;
        gp->gsw0 = i;
        for (k = 1; k < 4; k++) {
            for (story = kPairs[k].step - 2; story <= kPairs[k].step + 2; story++) {
                const int want = story >= kPairs[k].step;
                memset(&sTrack[1], 0, sizeof(sTrack) - sizeof(sTrack[0]));
                sTrack[kPairs[k].number] = story;
                CHECK(pipes(kPairs[k].sewer, kPairs[k].town) == want && pipes(kPairs[k].town, kPairs[k].sewer) == want,
                      "open world, Rogueport %d, chapter %d at %d", i, kPairs[k].number, story);
            }
        }
        room("tik_16", "");
        for (k = 0; k < 6; k++) {
            CHECK(!swGet(kLedge[k].flag), "open world, story %d: flag %d is the game's", i, kLedge[k].flag);
        }
        CHECK(pipes("muj_01", "tik_17") == 0 && portRemakePipeLeads("tik_17", "dokan_2") == NULL, "open world: 5 is the game's");
    }
    CHECK(entrances("muj_01", 0) == 0 && entrances("tik_17", 0) == 2, "open world: no entrance in the village");
    sTrack[0] = STORY_STG1_31_FRANKLYS_HOUSE - 1;
    memset(gp->gswf, 0, sizeof(gp->gswf));
    (void)entrances("tik_16", 0);
    CHECK(!raw(PORT_GSWF_PIPE_ROOM_ROGUEPORT), "open world: Rogueport's by Rogueport's story");
    sOpen = 0;
    /* Archipelago in a story file: the ledges and the blocks the game's too */
    sAp = 1;
    room("tik_16", "");
    for (story = 0; story <= 405; story++) {
        gp->gsw0 = story;
        for (k = 0; k < 6; k++) {
            CHECK(!swGet(kLedge[k].flag), "Archipelago, story %d: flag %d", story, kLedge[k].flag);
        }
        CHECK(pipes("tik_16", "tou_01") == (story >= kPairs[1].step), "Archipelago, story %d: Glitzville's", story);
        room("tik_16", "");
    }
    for (k = 0; k < 6; k++) {
        swSet(kLedge[k].flag);
        CHECK(swGet(kLedge[k].flag), "a switch hit counts");
    }
    sAp = 0;
    set("remake_pipe_room", 0);
}

/* --- the voices' filters --- */
#define RATE 48000
static short sPcm[RATE * 2];

/* the level (dB) a sine of hz keeps through the filters */
static double kept(double hz, float low, float high, float band) {
    double in = 0, out = 0;
    int i;
    for (i = 0; i < RATE; i++) {
        sPcm[i * 2] = sPcm[i * 2 + 1] = (short)floor(9000.0 * sin(6.283185307179586 * hz * i / RATE) + 0.5);
    }
    for (i = RATE / 2; i < RATE; i++) {
        in += (double)sPcm[i * 2] * sPcm[i * 2];
    }
    tFilter(sPcm, RATE, 0, 0, RATE, low, high, band);
    for (i = RATE / 2; i < RATE; i++) {
        out += (double)sPcm[i * 2] * sPcm[i * 2];
        if (sPcm[i * 2] != sPcm[i * 2 + 1]) {
            return -999.0;
        }
    }
    return 10.0 * log10((out + 1e-3) / in);
}

static void filters(void) {
    static short whole[2000 * 2], again[2000 * 2];
    double last;
    int i;
    /* the curves: off, falling and rising, inside what can be heard */
    CHECK(tLowHz(0.0f) == 0.0 && tLowHz(0.1f) == 0.0, "a touch of low-pass is none");
    for (i = 11, last = 1e9; i <= 100; i++) {
        const double hz = tLowHz((float)i / 100.0f);
        CHECK(hz > 0.0 && hz <= last && hz >= 80.0 && hz < 20000.0, "low-pass %d%%: %.0f Hz", i, hz);
        last = hz;
    }
    for (i = 1, last = 0.0; i <= 100; i++) {
        const double hz = tHighHz((float)i / 100.0f);
        CHECK(hz > last && hz > 100.0 && hz < 20000.0, "high-pass %d%%: %.0f Hz", i, hz);
        last = hz;
    }
    /* none asked: the wave to the sample */
    for (i = 0; i < 2000; i++) {
        whole[i * 2] = again[i * 2] = (short)(i * 37 % 20011 - 10000);
        whole[i * 2 + 1] = again[i * 2 + 1] = (short)(i * 53 % 17011 - 8000);
    }
    tFilter(again, 2000, 0, 0, RATE, 0.0f, 0.0f, 0.0f);
    CHECK(memcmp(whole, again, sizeof(whole)) == 0, "no filter: untouched");
    /* each one: 3 dB or so at its frequency, more beyond, next to nothing on its own side */
    for (i = 3; i <= 8; i++) {
        const float a = (float)i / 10.0f;
        const double c = tLowHz(a), h = tHighHz(a);
        const double at = kept(c, a, 0, 0), under = kept(c / 8, a, 0, 0);
        CHECK(at < -2.0 && at > -4.0, "low-pass %.1f at %.0f Hz: %.1f dB", a, c, at);
        CHECK(under > -0.5 && under < 0.2, "low-pass %.1f under it: %.1f dB", a, under);
        if (c * 4 < RATE / 3) {
            CHECK(kept(c * 4, a, 0, 0) < -8.0, "low-pass %.1f past it: %.1f dB", a, kept(c * 4, a, 0, 0));
        }
        CHECK(kept(h, 0, a, 0) < 0.0 && kept(h, 0, a, 0) > -3.0, "high-pass %.1f at %.0f Hz: %.1f dB", a, h, kept(h, 0, a, 0));
        CHECK(kept(h / 4, 0, a, 0) < -18.0, "high-pass %.1f under it: %.1f dB", a, kept(h / 4, 0, a, 0));
    }
    CHECK(kept(700, 0, 0, 1) > -0.5 && kept(700, 0, 0, 1) < 0.2, "the band's middle: %.1f dB", kept(700, 0, 0, 1));
    CHECK(kept(20, 0, 0, 1) < -6.0 && kept(20000, 0, 0, 1) < -3.0, "the band's ends: %.1f, %.1f dB", kept(20, 0, 0, 1),
          kept(20000, 0, 0, 1));
    /* a loop runs on into its start: the sample after its end is the one the filter would have made there */
    for (i = 0; i < 2000; i++) {
        again[i * 2] = again[i * 2 + 1] = (short)(9000.0 * sin(6.283185307179586 * i / 100.0));
    }
    tFilter(again, 2000, 1000, 2000, RATE, 0.6f, 0.0f, 0.0f);
    CHECK(abs(again[1000 * 2] - again[1900 * 2]) <= 2 && abs((again[1999 * 2] - again[1998 * 2]) - (again[1000 * 2] - again[1999 * 2])) < 60,
          "the loop's joint: %d after %d, %d", again[1000 * 2], again[1998 * 2], again[1999 * 2]);
    /* the loudest wave doesn't wrap round where the filter throws it past full: right after each step (later it swings back
     * through 0 by itself, as such a filter does) */
    for (i = 0; i < 2000; i++) {
        again[i * 2] = again[i * 2 + 1] = (i / 50) & 1 ? 32767 : -32768;
    }
    tFilter(again, 2000, 0, 0, RATE, 0.0f, 0.2f, 0.0f);
    for (i = 0; i < 20; i++) {
        CHECK(again[(1000 + i) * 2] <= 0, "no wrap at %d: %d", i, again[(1000 + i) * 2]);
    }
}

/* a new visit to the plaza: where its pipe to the pipe room stands; 1 our own spot, 2 the remake's */
static int plazaPipe(void) {
    static const float kOwn[3] = {PORT_RM_PIPE_GOR};
    float at[3];
    gp->mapEventId++;
    room("gor_01", "");
    if (!portRemakePipeAt(PORT_RM_PIPE_NAME(0), at)) {
        return 0;
    }
    return at[0] == kOwn[0] && at[1] == kOwn[1] && at[2] == kOwn[2] ? 1 : at[0] == 240.0f && at[2] == 320.0f ? 2 : 3;
}

static void pipePlace(void) {
    sPlaza = 1;
    /* the first launch after linking: the rooms' fits come only after the first visit */
    link_(1);
    sFits = 0;
    CHECK(plazaPipe() == 1, "no fits yet: our own spot");
    sFits = 1;
    CHECK(plazaPipe() == 1, "the fits made since: the pipe stays where it was");
    CHECK(plazaPipe() == 1, "and stays");
    /* the remake unlinked, then linked again, in the same run */
    link_(0);
    CHECK(plazaPipe() == 1, "unlinked: our own spot");
    link_(1);
    CHECK(plazaPipe() == 2, "linked with the fits there: the remake's");
    CHECK(plazaPipe() == 2, "and stays");
    link_(0);
    CHECK(plazaPipe() == 1, "unlinked again: back at our own");
    sPlaza = sFits = 0;
}

int main(void) {
    static const struct {
        const char* name;
        void (*run)(void);
    } kTests[] = {{"the Pit's shop", pit},       {"Appeal", appeals}, {"Power Bounce", bounces}, {"Flower Fuzzy", fuzzy},
                  {"Glitz Pit", glitz}, {"the pipe room", pipeRoom}, {"a pipe's place", pipePlace},
                  {"filters", filters}};
    int i, all = 0;
    portGameplusDeclare();
    for (i = 0; i < (int)(sizeof(kTests) / sizeof(kTests[0])); i++) {
        sBad = sDone = 0;
        kTests[i].run();
        printf("%-18s %s (%d checks, %d failed)\n", kTests[i].name, sBad ? "FAILED" : "ok", sDone, sBad);
        fflush(stdout);
        all += sBad;
    }
    printf("rules071_test: %s\n", all ? "FAILED" : "ok");
    return all != 0;
}
#endif
