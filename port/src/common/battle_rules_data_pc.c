/* The Remake rules' numbers read from the player's own linked remake (port/include/port/battle_rules_data.h), once for
 * each linked copy, never shipped. Names are keys (port/remake_names.h). */
#include <stdio.h>
#include <string.h>

#include "battle/battle.h"
#include "battle/battle_item_data.h"
#include "battle/battle_unit.h"
#include "port/battle_rules_data.h"
#include "port/battle_rules_math.h"
#include "port/remake_elf.h"
#include "port/remake_names.h"
#include "port/remake_script.h"
#include "port/rules.h"
#include "port/statesync.h"
#include "mario/mario_pouch.h"

/* a session's games may have linked different copies, or none: Paper Cut's own numbers then, the same for all */
static int linkedNow(void) {
    return !portStateSyncOn() && rtRemakeVersion() == RT_REMAKE_SUPPORTED;
}

/* --- The battle parameters: a table of {name, float} --- */

#define PARAM_MAX 64
#define PARAM_STRIDE 24

static struct {
    const char* key;
    float value;
    int found;
} sParams[PARAM_MAX];
static int sParamCount;

/* the parameter's value (key: a string literal), 0 when the linked copy hasn't it */
static int param(const char* key, float* out) {
    static int sReadFor = -2;
    static const char kRel[] = "data/battle/data_Parameter.elf.zst";
    const int version = rtRemakeVersion();
    RtElf* e;
    int i;
    if (version != sReadFor) {
        sReadFor = version;
        sParamCount = 0;
    }
    for (i = 0; i < sParamCount; i++) {
        if (strcmp(sParams[i].key, key) == 0) {
            *out = sParams[i].value;
            return sParams[i].found;
        }
    }
    if (sParamCount == PARAM_MAX) {
        return 0;
    }
    sParams[i].key = key;
    sParams[i].found = 0;
    sParams[i].value = 0.0f;
    sParamCount++;
    if (version == RT_REMAKE_SUPPORTED && (e = rtElfLoad(kRel)) != NULL) {
        const RtSym* s = rtElfSymSuffix(e, "6s_DataE");
        const long n = rtElfNum(e, "DataNumE");
        long k;
        if (s != NULL && n > 0 && rtElfCheckTable(kRel, s, PARAM_STRIDE, n)) {
            for (k = 0; k < n; k++) {
                const char* name = rtElfStr(e, s, (uint64_t)k * PARAM_STRIDE);
                if (name != NULL && rtNameEq(key, name)) {
                    sParams[i].value = rtElfF32(e, s, (uint64_t)k * PARAM_STRIDE + 8);
                    sParams[i].found = 1;
                    break;
                }
            }
        }
        rtElfFree(e);
    }
    *out = sParams[i].value;
    return sParams[i].found;
}

int portRulesDataRunStreak(void) {
    float v;
    return linkedNow() && param("#h6bf9974c8078692a", &v) && v >= 1.0f && v <= 100.0f ? (int)(v + 0.5f) : 0;
}

/* --- A hurt Mario's mercies --- */

/* a percentage, as the table has it: 0 to 100, or a part of one */
static int percentParam(const char* key, int* out) {
    float v;
    if (!param(key, &v) || !(v >= 0.0f && v <= 100.0f)) {
        return 0;
    }
    *out = (int)((v > 0.0f && v < 1.0f ? v * 100.0f : v) + 0.5f);
    return 1;
}

int portRulesDataMercy(int what, int step[2], int percent[2]) {
    static const char* const kStep[2] = {"#hd9103df50dd3d792", "#hd9103cf50dd3d5df"};
    static const char* const kPercent[5][2] = {
        {"#h3e5f96a15a9d35e2", "#hac158f37c3243f6f"}, /* PORT_MERCY_HEART */
        {"#h8ffba1262601f24c", "#h6a07879b49cad037"}, /* _THROW */
        {"#h7f74b21eb1f96b7a", "#hdc1dc7444762632b"}, /* _NOZZLE */
        {"#h4e76ae6b7933a9f1", "#h4af017b707016122"}, /* _WALLS */
        {"#hf7b5f06086cbcb8a", "#habda812fc4ec57f7"}, /* _COINS */
    };
    if (!linkedNow()) {
        return 0;
    }
    if (what == PORT_MERCY_FORK || what == PORT_MERCY_WATER) {
        return percentParam(what == PORT_MERCY_FORK ? "#h2e7ed7a6e5263770" : "#h156acbb0fb7bc143", &percent[0]);
    }
    return what >= 0 && what < 5 && percentParam(kStep[0], &step[0]) && percentParam(kStep[1], &step[1]) &&
           percentParam(kPercent[what][0], &percent[0]) && percentParam(kPercent[what][1], &percent[1]);
}

/* --- What a Glitz Pit match pays: groups of rows, a team each, only a group's first row named --- */

#define PAY_STRIDE 0x18
#define PAY_ROWS 5   /* the team's place; the pay and the condition's part, before and after chapter 3 */
#define PAY_PLACES 20

static short sPay[PAY_PLACES][PAY_ROWS - 1];
static signed char sPayTeams[PAY_PLACES]; /* how many groups name this place: one, or it isn't used */
static int sPayLoss;                      /* -1 none */

static void readPay(void) {
    static int sReadFor = -2;
    static const char kRel[] = "data/param/data_param_field.elf.zst";
    static const char kTeam[] = "#p58b0ccfd7f036254";
    static const char kLoss[] = "#h699fb4418c7c6d65";
    const int version = rtRemakeVersion();
    const RtSym* s;
    RtElf* e;
    if (version == sReadFor) {
        return;
    }
    sReadFor = version;
    memset(sPayTeams, 0, sizeof(sPayTeams));
    sPayLoss = -1;
    if (version != RT_REMAKE_SUPPORTED || (e = rtElfLoad(kRel)) == NULL) {
        return;
    }
    if ((s = rtElfSymSuffix(e, "6s_dataE")) != NULL && rtElfCheckTable(kRel, s, PAY_STRIDE, 1)) {
        const uint64_t n = s->size / PAY_STRIDE;
        uint64_t at;
        for (at = 0; at < n; at++) {
            const char* name = rtElfStr(e, s, at * PAY_STRIDE);
            float v[PAY_ROWS];
            int i, ok = 1;
            if (name == NULL || !rtNamePrefixIs(name, kTeam, 11)) {
                continue;
            }
            v[0] = rtElfF32(e, s, at * PAY_STRIDE + 8);
            if (rtNameEq(kLoss, name)) {
                sPayLoss = v[0] >= 0.0f && v[0] <= 999.0f ? (int)v[0] : -1;
                continue;
            }
            for (i = 1; i < PAY_ROWS && ok; i++) {
                const char* next = at + (uint64_t)i < n ? rtElfStr(e, s, (at + (uint64_t)i) * PAY_STRIDE) : "x";
                v[i] = rtElfF32(e, s, (at + (uint64_t)i) * PAY_STRIDE + 8);
                ok = (next == NULL || next[0] == '\0') && v[i] >= 0.0f && v[i] <= 999.0f;
            }
            if (ok && v[0] >= 0.0f && v[0] < (float)PAY_PLACES) {
                const int place = (int)v[0];
                sPayTeams[place]++;
                for (i = 1; i < PAY_ROWS; i++) {
                    sPay[place][i - 1] = (short)v[i];
                }
            }
        }
    }
    rtElfFree(e);
    portRuleTrace("rules_glitz_pay", 1, "the pay table read from the linked remake");
}

int portRulesDataGlitzPay(int place, int won, int after, int* pay, int* bonus) {
    if (!linkedNow()) {
        return 0;
    }
    readPay();
    if (!won) {
        if (sPayLoss < 0) {
            return 0;
        }
        *pay = sPayLoss;
        *bonus = 0;
        return 1;
    }
    if (place < 0 || place >= PAY_PLACES || sPayTeams[place] != 1) {
        return 0;
    }
    *pay = sPay[place][after ? 2 : 0];
    *bonus = sPay[place][after ? 3 : 1];
    return 1;
}

/* --- A battle's bounty: a row for each of an area's battles, its name first --- */

#define GROUP_STRIDE 0x80
#define GROUP_BOUNTY 0x58

int portRulesDataBounty(const char* area, const char* group) {
    static struct {
        char area[8], group[24]; /* (a battle asks for one or two, each frame) */
        int value;
    } sRead[4];
    static int sReadFor = -2, sNext;
    char rel[64];
    const RtSym* s;
    RtElf* e;
    int i, value = -1;
    if (!linkedNow()) {
        return -1;
    }
    if (sReadFor != rtRemakeVersion()) {
        sReadFor = rtRemakeVersion();
        memset(sRead, 0, sizeof(sRead));
    }
    for (i = 0; i < 4; i++) {
        if (strcmp(sRead[i].area, area) == 0 && strcmp(sRead[i].group, group) == 0) {
            return sRead[i].value;
        }
    }
    snprintf(rel, sizeof(rel), "data/battle/dispos/%s/data_BattleDispos.elf.zst", area);
    if ((e = rtElfLoad(rel)) != NULL) {
        if ((s = rtElfSymSuffix(e, "10btlgrp_tblE")) != NULL && rtElfCheckTable(rel, s, GROUP_STRIDE, 1)) {
            uint64_t at;
            for (at = 0; at + GROUP_STRIDE <= s->size && value < 0; at += GROUP_STRIDE) {
                const char* name = rtElfStr(e, s, at);
                if (name != NULL && rtNameEq(group, name)) {
                    const int v = (int)rtElfU32(e, s, at + GROUP_BOUNTY);
                    value = v >= 0 && v <= 999 ? v : -1;
                    break;
                }
            }
        }
        rtElfFree(e);
    }
    snprintf(sRead[sNext].area, sizeof(sRead[0].area), "%s", area);
    snprintf(sRead[sNext].group, sizeof(sRead[0].group), "%s", group);
    sRead[sNext].value = value;
    sNext = (sNext + 1) % 4;
    portRuleTrace("rules_boss_coins", 1, "the battle's bounty %s", value >= 0 ? "read from the linked remake" : "isn't in the linked remake");
    return value;
}

/* --- The battle tables: a row for each enemy and each weapon, its name first --- */

typedef struct KindKey {
    short kind; /* an enemy's (battle_unit.h) */
    short what;
    const char* key;
} KindKey;
#include "battle_rules_keys.inc"
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* the words at off (count of them, 4 bytes each) of each row whose name is one of the n keys (step bytes apart from the
 * first), to out[key * count...]; what isn't there or is outside 0 to most is -1 */
static void tableWords(const char* rel, const char* sym, uint64_t stride, const char* const* keys, size_t step, int n,
                       int off, int count, int most, short* out) {
    const RtSym* s;
    RtElf* e;
    uint64_t at;
    int i, k;
    for (i = 0; i < n * count; i++) {
        out[i] = -1;
    }
    if (rtRemakeVersion() != RT_REMAKE_SUPPORTED || (e = rtElfLoad(rel)) == NULL) {
        return;
    }
    if ((s = rtElfSymSuffix(e, sym)) != NULL && rtElfCheckTable(rel, s, stride, 1)) {
        for (at = 0; at + stride <= s->size; at += stride) {
            const char* name = rtElfStr(e, s, at);
            if (name == NULL || name[0] == '\0') {
                continue;
            }
            for (i = 0; i < n; i++) {
                if (!rtNameEq(*(const char* const*)((const char*)keys + (size_t)i * step), name)) {
                    continue;
                }
                for (k = 0; k < count; k++) {
                    const int v = (int)rtElfU32(e, s, at + (uint64_t)(off + k * 4));
                    out[i * count + k] = (short)(v >= 0 && v <= most ? v : -1);
                }
            }
        }
    }
    rtElfFree(e);
}

#define ENEMY_WEAPONS "data/battle/weapon/data_battle_weapon_enemy.elf.zst", "12s_weaponDataE", 0x288
#define UNITS "data/battle/unit/data_BattleUnit_enemy.elf.zst", "10s_unitDataE", 0x200

int portRulesDataLevel(int kind) {
    static int sReadFor = -2;
    static short sLevels[COUNT(kLevels)];
    int i;
    if (!linkedNow()) {
        return 0;
    }
    if (sReadFor != rtRemakeVersion()) {
        sReadFor = rtRemakeVersion();
        tableWords(UNITS, &kLevels[0].key, sizeof(kLevels[0]), COUNT(kLevels), 0x30, 1, 99, sLevels);
    }
    for (i = 0; i < COUNT(kLevels); i++) {
        if (kLevels[i].kind == kind) {
            return sLevels[i] > 0 ? sLevels[i] : 0;
        }
    }
    return 0;
}

int portRulesDataTurns(int kind, int type, int* low, int* high) {
    static int sReadFor = -2;
    static short sTurns[COUNT(kTurns)][8]; /* the words from the sleep's turns to the poison's most */
    int i;
    if (!linkedNow()) {
        return 0;
    }
    if (sReadFor != rtRemakeVersion()) {
        sReadFor = rtRemakeVersion();
        tableWords(ENEMY_WEAPONS, &kTurns[0].key, sizeof(kTurns[0]), COUNT(kTurns), 0x170, 8, 99, sTurns[0]);
    }
    for (i = 0; i < COUNT(kTurns); i++) {
        if (kTurns[i].kind == kind && kTurns[i].what == type) {
            const short* t = sTurns[i];
            *low = type == 1 ? t[0] : type == 2 ? t[2] : t[6];
            *high = type == 4 ? t[7] : *low;
            return *low > 0 && *high >= *low;
        }
    }
    return 0;
}

int portRulesDataWake(const struct BattleWeapon* weapon, int other, int kind) {
    static int sReadFor = -2;
    static short sEnemies[COUNT(kWakeEnemies)], sItems[COUNT(kWakeItems)], sOthers[PORT_WAKE_OTHERS];
    int i, first = -1;
    if (!linkedNow()) {
        return -1;
    }
    if (sReadFor != rtRemakeVersion()) {
        sReadFor = rtRemakeVersion();
        tableWords(ENEMY_WEAPONS, &kWakeEnemies[0].key, sizeof(kWakeEnemies[0]), COUNT(kWakeEnemies), 0x270, 1, 100,
                   sEnemies);
        tableWords("data/battle/weapon/data_battle_weapon_item.elf.zst", "12s_weaponDataE", 0x288, &kWakeItems[0].key,
                   sizeof(kWakeItems[0]), COUNT(kWakeItems), 0x270, 1, 100, sItems);
        tableWords("data/battle/weapon/data_battle_weapon_other.elf.zst", "12s_weaponDataE", 0x288, kWakeOthers,
                   sizeof(kWakeOthers[0]), PORT_WAKE_OTHERS, 0x270, 1, 100, sOthers);
    }
    if (weapon == NULL) {
        return -1;
    }
    for (i = 0; i < COUNT(kWakeItems); i++) {
        if (kWakeItems[i].weapon == weapon) {
            return sItems[i];
        }
    }
    if (other >= 0) {
        return other < PORT_WAKE_OTHERS ? sOthers[other] : -1;
    }
    for (i = 0; i < COUNT(kWakeEnemies); i++) {
        if (kWakeEnemies[i].kind == kind) {
            if (kWakeEnemies[i].what == weapon->element) {
                return sEnemies[i];
            }
            first = first < 0 ? sEnemies[i] : first;
        }
    }
    return first;
}

int portRulesDataHammerThrow(int words[6]) {
    static const char* const kKey[1] = {"#hd96f914bbc0b94c0"};
    static int sReadFor = -2;
    static short sWords[12]; /* (8 bytes each in the table: the low halves count) */
    int i;
    if (!linkedNow()) {
        return 0;
    }
    if (sReadFor != rtRemakeVersion()) {
        sReadFor = rtRemakeVersion();
        tableWords("data/battle/weapon/data_battle_weapon_mario.elf.zst", "12s_weaponDataE", 0x288, kKey, sizeof(kKey[0]), 1,
                   0x58, 12, 99, sWords);
    }
    for (i = 0; i < 6; i++) {
        if (sWords[i * 2] < 0 || sWords[i * 2 + 1] != 0) {
            return 0;
        }
        words[i] = sWords[i * 2];
    }
    return 1;
}

/* --- Star Power: what a move's command and Stylish count for, what the crowd weighs, the multipliers --- */

#define WEAPON_STRIDE 0x288
#define WEAPON_COMMAND 0x34
#define WEAPON_STYLISH 0x38
#define WEAPON_BINGO 0x48
#define CROWD_STRIDE 0x260
#define CROWD_WEIGHT 0x20
#define RATE_MOST 10.0f
#define CROWD_MOST 100.0f

static struct {
    float command, stylish;
    int bingo;
    int found;
} sStarMoves[COUNT(kStarMoves)];
static float sCrowd[PORT_AUDIENCE_KINDS];
static int sCrowdFound;

static int rateIn(float v, float most) {
    return v >= 0.0f && v <= most;
}

static void readStarMoves(const char* rel, int from, int to) {
    RtElf* e = rtElfLoad(rel);
    const RtSym* s = e != NULL ? rtElfSymSuffix(e, "12s_weaponDataE") : NULL;
    uint64_t at;
    int i;
    if (s != NULL && rtElfCheckTable(rel, s, WEAPON_STRIDE, 1)) {
        for (at = 0; at + WEAPON_STRIDE <= s->size; at += WEAPON_STRIDE) {
            const char* name = rtElfStr(e, s, at);
            for (i = from; name != NULL && name[0] != '\0' && i < to; i++) {
                if (!sStarMoves[i].found && rtNameEq(kStarMoves[i].key, name)) {
                    const float c = rtElfF32(e, s, at + WEAPON_COMMAND), y = rtElfF32(e, s, at + WEAPON_STYLISH);
                    const int b = (int)rtElfU32(e, s, at + WEAPON_BINGO);
                    sStarMoves[i].command = c;
                    sStarMoves[i].stylish = y;
                    sStarMoves[i].bingo = b;
                    sStarMoves[i].found = rateIn(c, RATE_MOST) && rateIn(y, RATE_MOST) && b >= 0 && b <= 100;
                    break;
                }
            }
        }
    }
    if (e != NULL) {
        rtElfFree(e);
    }
}

static void readCrowd(void) {
    static const char* const kKeys[PORT_AUDIENCE_KINDS] = {
        "#hca564741f4be1cba", "#h98f18ad4b41570ac", "#h55f5eefdbaef7bd1", "#h94e78e491cde77a8", "#hcc7a95de09e9636f",
        "#h9f1303c29fa889f3", "#h370df165ce8a1539", "#h0b06cf6b7636bae5", "#h1b0250e2b713c9e1", "#hc5197f9f0d9ea96e",
        "#h9e808abb78430a7b", "#hed05423454bbf30d", "#h3d6a29f6269568aa",
    };
    static const char kRel[] = "data/battle/audience/data_battle_audiencekind.elf.zst";
    RtElf* e = rtElfLoad(kRel);
    const RtSym* s = e != NULL ? rtElfSymSuffix(e, "6s_dataE") : NULL;
    uint64_t at;
    int i, found = 0;
    if (s != NULL && rtElfCheckTable(kRel, s, CROWD_STRIDE, 1)) {
        for (at = 0; at + CROWD_STRIDE <= s->size; at += CROWD_STRIDE) {
            const char* name = rtElfStr(e, s, at);
            for (i = 0; name != NULL && i < PORT_AUDIENCE_KINDS; i++) {
                if (rtNameEq(kKeys[i], name)) {
                    sCrowd[i] = rtElfF32(e, s, at + CROWD_WEIGHT);
                    found += rateIn(sCrowd[i], CROWD_MOST);
                    break;
                }
            }
        }
    }
    sCrowdFound = found == PORT_AUDIENCE_KINDS;
    if (e != NULL) {
        rtElfFree(e);
    }
}

int portRulesDataStarPower(const struct BattleWeapon* command, const struct BattleWeapon* stylish, PortStarPower* out) {
    /* both done, the command alone, the Stylish alone; Mario in Danger, in Peril; the partner; the BINGO rows */
    static const char* const kKeys[11] = {
        "#h3b996f6419f3ee41", "#hc06665c92ca92024", "#h1a96b817abb24c22", "#h2d3147248a15d987", "#h8458db04b1a69c6e",
        "#h67c9f2ef2d6d2a07", "#h6d1544583f0465ee", "#hfa3d8a55610bf95e", "#h636ac1a1be4943f0", "#h46c50794b98cae3b",
        "#h0839ef106648f6f2",
    };
    static int sReadFor = -2;
    float v[11];
    int i, c = STAR_PARTNER, y = STAR_PARTNER;
    if (!linkedNow()) {
        return 0;
    }
    if (sReadFor != rtRemakeVersion()) {
        sReadFor = rtRemakeVersion();
        memset(sStarMoves, 0, sizeof(sStarMoves));
        readStarMoves("data/battle/weapon/data_battle_weapon_mario.elf.zst", 0, STAR_PARTNER);
        readStarMoves("data/battle/weapon/data_battle_weapon_party.elf.zst", STAR_PARTNER, COUNT(kStarMoves));
        readCrowd();
        portRuleTrace("remake_balance, Star Power", 1, "the moves' and the crowd's numbers read from the linked remake");
    }
    for (i = 0; i < 11; i++) {
        if (!param(kKeys[i], &v[i]) || !rateIn(v[i], RATE_MOST)) {
            return 0;
        }
    }
    for (i = 0; i < COUNT(kStarMoves); i++) {
        c = kStarMoves[i].weapon == command ? i : c;
        y = kStarMoves[i].weapon == stylish ? i : y;
    }
    if (!sCrowdFound || !sStarMoves[c].found || !sStarMoves[y].found) {
        return 0;
    }
    out->command = sStarMoves[c].command;
    out->stylish = sStarMoves[y].stylish;
    out->bingoChance = sStarMoves[command != NULL ? c : y].bingo;
    memcpy(out->done, &v[0], sizeof(out->done));
    memcpy(out->mario, &v[3], sizeof(out->mario));
    memcpy(out->partner, &v[5], sizeof(out->partner));
    memcpy(out->bingo, &v[7], sizeof(out->bingo));
    memcpy(out->crowd, sCrowd, sizeof(out->crowd));
    return 1;
}

/* --- What a badge costs, costs at a sale and sells for --- */

#define ITEM_STRIDE 0xA0
#define ITEM_COST 0x40 /* (its second half; the sale's is the next word's first, the selling price the one's after) */

int portRulesDataPrice(int i, int* item, int price[3]) {
    static const char kRel[] = "data/character/data_character_item.elf.zst";
    static short sPrices[COUNT(kPriced)][3];
    static int sReadFor = -2;
    int k;
    if (i < 0 || i >= COUNT(kPriced) || !linkedNow()) {
        return 0;
    }
    if (sReadFor != rtRemakeVersion()) {
        RtElf* e = rtElfLoad(kRel);
        const RtSym* s = e != NULL ? rtElfSymSuffix(e, "4data6s_DataE") : NULL;
        uint64_t at;
        sReadFor = rtRemakeVersion();
        memset(sPrices, 0, sizeof(sPrices));
        if (s != NULL && rtElfCheckTable(kRel, s, ITEM_STRIDE, 1)) {
            for (at = 0; at + ITEM_STRIDE <= s->size; at += ITEM_STRIDE) {
                const char* name = rtElfStr(e, s, at);
                for (k = 0; name != NULL && k < COUNT(kPriced); k++) {
                    if (rtNameEq(kPriced[k].key, name)) {
                        const unsigned v[3] = {rtElfU32(e, s, at + ITEM_COST) >> 16, rtElfU32(e, s, at + ITEM_COST + 4) & 0xFFFF,
                                               rtElfU32(e, s, at + ITEM_COST + 8) & 0xFFFF};
                        int n;
                        for (n = 0; n < 3; n++) {
                            sPrices[k][n] = v[n] <= 999 ? (short)v[n] : 0;
                        }
                        break;
                    }
                }
            }
        }
        if (e != NULL) {
            rtElfFree(e);
        }
    }
    *item = kPriced[i].item;
    for (k = 0; k < 3; k++) {
        price[k] = sPrices[i][k];
    }
    return 1;
}

int portRulesDataDooplissRun(void) {
    static const char* const kKey[1] = {"#h423a85fe81b5666c"};
    static int sReadFor = -2;
    static short sRate[1];
    if (!linkedNow()) {
        return 0;
    }
    if (sReadFor != rtRemakeVersion()) {
        sReadFor = rtRemakeVersion();
        tableWords(UNITS, kKey, sizeof(kKey[0]), 1, 0x48, 1, 100, sRate);
    }
    return sRate[0] > 0 ? sRate[0] : 0;
}

/* --- What the audience throws --- */

int portRulesDataThrows(int weights[4]) {
    static const char* const kKeys[4] = {"#h820ce3f55e5e159a", "#h8b758223e4cf5ecb", "#h752d2ed056c17b74",
                                         "#hb2fc2d1ec7ceae7d"};
    float v[4], sum = 0.0f;
    int i;
    if (!linkedNow()) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        if (!param(kKeys[i], &v[i]) || !(v[i] >= 0.0f && v[i] <= 100.0f)) {
            return 0;
        }
        sum += v[i];
    }
    for (i = 0; i < 4; i++) {
        weights[i] = pbrWeight(v[i], sum <= 1.01f);
    }
    return weights[0] + weights[1] + weights[2] + weights[3] > 0;
}

static const struct {
    const char* key;
    int type; /* AudienceMemberType */
    int size; /* 0 the small stages (and every other without a list of its own), 1 the middle one, 2 the large one */
} kAudience[] = {
    {"#hca564741f4be1cba", 0, 0},
    {"#h24bfb7545cddd582", 0, 1},
    {"#h1bb8145457a6b15b", 0, 2},
    {"#h98f18ad4b41570ac", 1, 0},
    {"#h55f5eefdbaef7bd1", 2, 0},
    {"#h94e78e491cde77a8", 3, 0},
    {"#hcc7a95de09e9636f", 4, 0},
    {"#h9f1303c29fa889f3", 5, 0},
    {"#h0b06cf6b7636bae5", 7, 0},
    {"#h1b0250e2b713c9e1", 8, 0},
    {"#h9e808abb78430a7b", 10, 0},
    {"#h3d6a29f6269568aa", 12, 0},
};
static const struct {
    const char* key;
    int item;
} kGifts[] = {
    {"#h260a3af1e4a259e2", ITEM_COIN},
    {"#hfe115ccc718b6a95", ITEM_HEART},
    {"#hc4ec171908782ab8", ITEM_FLOWER},
    {"#h5d69f4fc79a9a106", ITEM_MUSHROOM},
    {"#h3c33373e98e9d4ee", ITEM_SUPER_SHROOM},
    {"#h1ccd3079ff1f3279", ITEM_ULTRA_SHROOM},
    {"#h9b370db841da8c43", ITEM_LIFE_SHROOM},
    {"#h2b81a82df25be3d2", ITEM_HONEY_SYRUP},
    {"#h4385046f17d80663", ITEM_FIRE_FLOWER},
    {"#h4571afdb7c80be4a", ITEM_THUNDER_RAGE},
    {"#h3cfe90506bb4e01a", ITEM_SHOOTING_STAR},
    {"#h9b5f00bfc2f2b6e5", ITEM_AUDIENCE_ROCK},
    {"#h9e5474bec07f5418", ITEM_AUDIENCE_CAN},
    {"#h173447a41f180451", ITEM_REPEL_CAPE},
    {"#ha11d07ae8aab3016", ITEM_BOOS_SHEET},
    {"#h8198badf76c9d613", ITEM_SPITE_POUCH},
    {"#hefaf65ee613ceed6", ITEM_AUDIENCE_HAMMER},
    {"#h6093dbaeb5ab0686", ITEM_AUDIENCE_BONE},
    {"#hd891f0f9e226e731", ITEM_ICE_STORM},
    {"#h66d6dd8fe62804f1", ITEM_EARTH_QUAKE},
    {"#hb791c8e60e88f8e9", ITEM_VOLT_SHROOM},
    {"#h98fecb90de02f4d3", ITEM_SLEEPY_SHEEP},
    {"#h871d8dd1552dda7a", ITEM_DIZZY_DIAL},
    {"#h39efbccf7e49bf43", ITEM_RUIN_POWDER},
    {"#h849b37eb9bf0fb2a", ITEM_POWER_PUNCH},
    {"#hda9301928b8e3813", ITEM_STOPWATCH},
    {"#h4092f6612c26a646", ITEM_MINI_MR_MINI},
    {"#h39ae6eba2bf91e54", ITEM_MR_SOFTENER},
    {"#h4d4bd3505a5cd91c", ITEM_POINT_SWAP},
    {"#haffff7392e502504", ITEM_FRIGHT_MASK},
    {"#h10c817fc70bea24f", ITEM_MYSTERY},
    {"#h5fe5f861e9ac69d5", ITEM_HP_DRAIN_ITEM},
    {"#h6499f16fbcb1b420", ITEM_DRIED_SHROOM},
    {"#h2c95922f31ec2c58", ITEM_MAPLE_SYRUP},
    {"#h220421cd99bc6809", ITEM_JAMMIN_JELLY},
    {"#h159833316d9ce358", ITEM_TASTY_TONIC},
    {"#h82e5e2016312ca71", ITEM_SLOW_SHROOM},
    {"#h90b83a7e8d12ef9b", ITEM_GRADUAL_SYRUP},
    {"#h38035cd788485e34", ITEM_COURAGE_SHELL},
    {"#hecdb865459da7d3d", ITEM_POW_BLOCK},
};

#define KIND_STRIDE 0x260
#define KIND_LIST 0x28   /* {name, s32 weight} */
#define KIND_LIST_MAX 19

static int sLists[PORT_AUDIENCE_KINDS][3][(KIND_LIST_MAX + 1) * 2];
static unsigned char sHaveList[PORT_AUDIENCE_KINDS][3];

static int giftOf(const char* name) {
    unsigned i;
    for (i = 0; i < sizeof(kGifts) / sizeof(kGifts[0]); i++) {
        if (rtNameEq(kGifts[i].key, name)) {
            return kGifts[i].item;
        }
    }
    return 0;
}

static void readList(const RtElf* e, const RtSym* s, uint64_t at, int* list) {
    int i, j, n = 0;
    for (i = 0; i < KIND_LIST_MAX; i++) {
        const char* name = rtElfStr(e, s, at + KIND_LIST + (uint64_t)i * 16);
        const int weight = (int)rtElfU32(e, s, at + KIND_LIST + (uint64_t)i * 16 + 8);
        const int item = name != NULL && name[0] != '\0' ? giftOf(name) : 0;
        if (item == 0 || weight <= 0 || weight > 10000) {
            continue;
        }
        for (j = 0; j < n && list[j * 2] != item; j++) {
        }
        if (j == n) { /* (an item may be named twice: one entry, its weights added) */
            list[j * 2] = item;
            n++;
        }
        list[j * 2 + 1] += weight;
    }
}

static void readAudience(void) {
    static int sReadFor = -2;
    static const char kRel[] = "data/battle/audience/data_battle_audiencekind.elf.zst";
    const int version = rtRemakeVersion();
    const RtSym* s;
    RtElf* e;
    unsigned k, found = 0;
    if (version == sReadFor) {
        return;
    }
    sReadFor = version;
    memset(sHaveList, 0, sizeof(sHaveList));
    memset(sLists, 0, sizeof(sLists));
    if (version != RT_REMAKE_SUPPORTED || (e = rtElfLoad(kRel)) == NULL) {
        return;
    }
    if ((s = rtElfSymSuffix(e, "6s_dataE")) != NULL && rtElfCheckTable(kRel, s, KIND_STRIDE, 1)) {
        uint64_t at;
        for (at = 0; at + KIND_STRIDE <= s->size; at += KIND_STRIDE) {
            const char* name = rtElfStr(e, s, at);
            for (k = 0; name != NULL && k < sizeof(kAudience) / sizeof(kAudience[0]); k++) {
                if (rtNameEq(kAudience[k].key, name)) {
                    readList(e, s, at, sLists[kAudience[k].type][kAudience[k].size]);
                    sHaveList[kAudience[k].type][kAudience[k].size] = 1;
                    found++;
                    break;
                }
            }
        }
    }
    rtElfFree(e);
    portRuleTrace("rules_audience_gifts", 1, "%u of the audience's lists read from the linked remake", found);
}

const int* portRulesDataAudience(int type, int size) {
    if (type < 0 || type >= PORT_AUDIENCE_KINDS || !linkedNow()) {
        return NULL;
    }
    readAudience();
    size = size < 0 || size > 2 || !sHaveList[type][size] ? 0 : size;
    return sHaveList[type][size] ? sLists[type][size] : NULL;
}

/* --- Mystery's items: two lists of {weight, item} at the start of its script --- */

#define MYSTERY_MAX 16

const int* portRulesDataMystery(int late, const int** weights, int (*playable)(int item)) {
    static const char* const kLists[2] = {"#h978ecfce30b81bf6", "#h0297c90e9a174642"};
    static int sReadFor = -2;
    static int sItems[2][MYSTERY_MAX + 1], sWeights[2][MYSTERY_MAX + 1], sHave[2];
    int l, i;
    if (!linkedNow()) {
        return NULL;
    }
    if (sReadFor != rtRemakeVersion()) {
        sReadFor = rtRemakeVersion();
        for (l = 0; l < 2; l++) {
            static RtScriptStart start[MYSTERY_MAX * 2];
            const int n = rtScriptGlobalStart("script/wld/btl/unit/item/btl_unit_item_naniga_okorukana.bin", kLists[l], 0,
                                              1.0, 10000.0, start, MYSTERY_MAX * 2);
            memset(sItems[l], 0, sizeof(sItems[l]));
            sHave[l] = n >= 2 && n % 2 == 0;
            for (i = 0; i < n / 2 && sHave[l]; i++) {
                const int item = !start[i * 2].isText && start[i * 2 + 1].isText ? giftOf(start[i * 2 + 1].text) : 0;
                if (item == 0 || !playable(item)) {
                    sHave[l] = 0;
                }
                sItems[l][i] = item;
                sWeights[l][i] = start[i * 2].i;
            }
        }
    }
    *weights = sWeights[late != 0];
    return sHave[late != 0] ? sItems[late != 0] : NULL;
}

/* --- A Swoopula's roll: two numbers at the start of its script --- */

int portRulesDataSwoop(int weights[2]) {
    static const char* const kKeys[2] = {"#hbc66b1011b3a5c71", "#h42d1b25572c39964"};
    static int sReadFor = -2, sWeights[2], sHave;
    if (!linkedNow()) {
        return 0;
    }
    if (sReadFor != rtRemakeVersion()) {
        int i;
        sReadFor = rtRemakeVersion();
        sHave = 1;
        for (i = 0; i < 2; i++) {
            RtScriptStart start;
            if (rtScriptGlobalStart("script/wld/btl/unit/enemy/btl_unit_enemy_basabasa_chururu.bin", kKeys[i], 0, 0.0,
                                    10000.0, &start, 1) != 1 ||
                start.isText) {
                sHave = 0;
            } else {
                sWeights[i] = start.i;
            }
        }
        sHave = sHave && sWeights[0] + sWeights[1] > 0;
    }
    weights[0] = sWeights[0];
    weights[1] = sWeights[1];
    return sHave;
}
