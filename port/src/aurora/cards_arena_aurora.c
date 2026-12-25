/* The Tattle card duels' stages (port/include/port/cards_arena.h).
 *
 * Each is the disc's own battle stage for an area, with its scenery where the area's battle table puts it (the US
 * release's <area>_btlstage_data: the names and places only, so the remake's pieces pair with them too). The tables
 * are here and not read from the areas because an area's are its REL's, loaded only while the player is in it; a duel
 * stays on its own map (gor_td) wherever its stage is from. Nothing on them moves or falls: the areas' background
 * scripts (the snow, the waves, the train's window) are left out, and every layer is marked as not to be knocked down.
 * Two need a script to look right at all: the Great Tree's plants are hidden until asked for, and the Glitz Pit's
 * big screen shows the fight. */
#include "port/cards_arena.h"
#include "port/cards_journey.h"
#include "port/party.h"
#include "battle/battle.h"
#include "battle/battle_monosiri.h"
#include "battle/battle_stage.h"
#include "driver/mapdrv.h"
#include "evt/evt_cmd.h"
#include "evt/evt_map.h"
#include "manager/evtmgr_cmd.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* a piece: its map object, no unit of its own (2), its layer, its place, when and how long it would fall. The
 * foremost bushes and ferns of three (hei, mri, gra) stand further out or between the rows, not in front of a unit */
static BattleStageObjectData sHei[] = {
    {"ki_1", 2, 0, {136.0f, 0.0f, -63.0f}, 0, 60, {0}},
    {"ki_2", 2, 0, {86.0f, 0.0f, -30.0f}, 10, 50, {0}},
    {"ki_3", 2, 0, {40.0f, 0.0f, -50.0f}, 20, 40, {0}},
    {"kusa_1", 2, 1, {-150.0f, 0.0f, -30.0f}, 0, 60, {0}},
    {"kusa_2", 2, 1, {216.0f, 0.0f, 65.0f}, 10, 50, {0}},
    {"kusa_3", 2, 1, {-216.0f, 0.0f, 49.0f}, 20, 40, {0}},
    {"hana_1", 2, 1, {100.0f, 0.0f, 76.0f}, 30, 30, {0}},
    {"hana_2", 2, 1, {-44.0f, 0.0f, 74.0f}, 0, 60, {0}},
    {"saku_1", 2, 1, {-24.0f, 0.0f, -39.0f}, 10, 50, {0}},
    {"saku_2", 2, 1, {172.0f, 0.0f, -33.0f}, 20, 40, {0}},
    {"saku_3", 2, 1, {-99.0f, 0.0f, -70.0f}, 30, 30, {0}},
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sStn[] = {
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sGon[] = {
    {"haikei_B_a", 2, 2, {0}, 0, 60, {0}},
    {"haikei_C_a", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sWin[] = {
    {"A1", 2, 0, {92.0f, 0.0f, -46.0f}, 0, 60, {0}},
    {"S_hana", 2, 1, {2.0f, 0.0f, -46.0f}, 0, 60, {0}},
    {"S_kusa", 2, 1, {2.0f, 0.0f, 64.0f}, 0, 60, {0}},
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sMri[] = {
    {"S_ueki_01", 2, 1, {-232.0f, 0.0f, 48.0f}, 0, 60, {0}},
    {"S_ueki_02", 2, 1, {-147.0f, 0.0f, -52.0f}, 0, 60, {0}},
    {"S_ueki_03", 2, 1, {-56.0f, 0.0f, -46.0f}, 0, 60, {0}},
    {"S_ueki_04", 2, 1, {38.0f, 0.0f, -57.0f}, 0, 60, {0}},
    {"S_ueki_05", 2, 1, {157.0f, 0.0f, -50.0f}, 0, 60, {0}},
    {"S_ueki_06", 2, 1, {236.0f, 0.0f, 57.0f}, 0, 60, {0}},
    {"S_ueki_07", 2, 1, {-204.0f, 0.0f, -64.0f}, 0, 60, {0}},
    {"S_kusa_01", 2, 1, {-1.0f, 0.0f, 76.0f}, 0, 60, {0}},
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sTou[] = {
    {"gamen", 2, 0, {0.0f, 0.0f, -50.0f}, 0, 60, {0}},
    {"etc", 2, 0, {0.0f, 0.0f, -54.0f}, 10, 50, {0}},
    {"side__L", 2, 0, {-137.0f, 0.0f, -40.0f}, 20, 40, {0}},
    {"side__R", 2, 0, {137.0f, 0.0f, -40.0f}, 30, 30, {0}},
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sGra[] = {
    {"kusa_1", 2, 1, {205.0f, 0.0f, 76.0f}, 0, 60, {0}},
    {"kusa_2", 2, 1, {0.0f, 0.0f, 80.0f}, 10, 50, {0}},
    {"kusa_3", 2, 1, {-125.0f, 0.0f, 77.0f}, 20, 40, {0}},
    {"kusa_4", 2, 1, {-205.0f, 0.0f, 71.0f}, 30, 30, {0}},
    {"kusamura_mae", 2, 1, {0.0f, 0.0f, 72.0f}, 0, 60, {0}},
    {"kusamura_usiro", 2, 1, {0.0f, 0.0f, -65.0f}, 10, 50, {0}},
    {"iwa", 2, 1, {0.0f, 0.0f, -71.0f}, 20, 40, {0}},
    {"ki_1", 2, 0, {100.0f, 0.0f, -51.0f}, 0, 60, {0}},
    {"ki_2", 2, 0, {-123.0f, 0.0f, -48.0f}, 10, 50, {0}},
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"murasaki", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sJin[] = {
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sMuj[] = {
    {"A1", 2, 0, {0.0f, 0.0f, -56.0f}, 0, 60, {0}},
    {"kusa_mae", 2, 1, {0.0f, 0.0f, 70.0f}, 0, 60, {0}},
    {"kusa_usiro", 2, 1, {0.0f, 0.0f, -44.0f}, 10, 50, {0}},
    {"kusa_01", 2, 1, {-79.0f, 0.0f, -28.0f}, 20, 40, {0}},
    {"kusa_02", 2, 1, {128.0f, 0.0f, -33.0f}, 30, 30, {0}},
    {"necco", 2, 1, {0.0f, 0.0f, -34.0f}, 0, 60, {0}},
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sDou[] = {
    {"taki", 2, 2, {0}, 0, 60, {0}},
    {"B_kabe", 2, 2, {0}, 10, 50, {0}},
    {"zabu_1", 2, 2, {0}, 20, 40, {0}},
    {"zabu_2", 2, 2, {0}, 30, 30, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sEki[] = {
    {"A1", 2, 0, {0.0f, 0.0f, 3.0f}, 0, 60, {0}},
    {"A2", 2, 1, {0.0f, 0.0f, -30.0f}, 0, 60, {0}},
    {"B", 2, 2, {0.0f, 0.0f, 5.0f}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sRsh[] = {
    {"r_mae", 2, 1, {170.0f, 0.0f, -50.0f}, 0, 60, {0}},
    {"r_oku", 2, 1, {170.0f, -1000.0f, -50.0f}, 10, 50, {0}},
    {"l_mae", 2, 1, {-170.0f, 0.0f, -50.0f}, 20, 40, {0}},
    {"l_oku", 2, 1, {-170.0f, -1000.0f, -50.0f}, 30, 30, {0}},
    {"iwayama_1", 2, 2, {0}, 0, 60, {0}},
    {"iwayama_2", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sSin[] = {
    {"C", 2, 3, {0}, 0, 60, {0}},
    {"A2", 2, 1, {0.0f, 0.0f, -74.0f}, 0, 60, {0}},
};
static BattleStageObjectData sBom[] = {
    {"yuki_front", 2, 1, {0.0f, 0.0f, 76.0f}, 0, 60, {0}},
    {"yuki_back", 2, 1, {0.0f, 0.0f, -40.0f}, 10, 50, {0}},
    {"kusa_01", 2, 1, {-167.0f, 0.0f, -21.0f}, 20, 40, {0}},
    {"kusa_02", 2, 1, {162.0f, 0.0f, -11.0f}, 30, 30, {0}},
    {"kabe_01", 2, 1, {194.0f, 0.0f, 66.0f}, 0, 60, {0}},
    {"kabe_02", 2, 1, {111.0f, 0.0f, -25.0f}, 10, 50, {0}},
    {"kabe_03", 2, 0, {-71.0f, 0.0f, -60.0f}, 0, 60, {0}},
    {"ki_01", 2, 0, {185.0f, 0.0f, -55.0f}, 10, 50, {0}},
    {"ki_02", 2, 0, {76.0f, 0.0f, -50.0f}, 20, 40, {0}},
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sMoo[] = {
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"space", 2, 3, {0}, 0, 60, {0}},
    {"star_01", 2, 3, {0}, 0, 60, {0}},
    {"star_02", 2, 3, {0}, 0, 60, {0}},
    {"star_03", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sAji[] = {
    {"haikei_C_a", 2, 3, {0}, 0, 60, {0}},
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"A2", 2, 1, {0.0f, 0.0f, -74.0f}, 0, 60, {0}},
};
static BattleStageObjectData sLas[] = {
    {"B", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sShiga[] = {
    {"B_0", 2, 2, {0}, 0, 60, {0}},
    {"jon_0", 2, 3, {0}, 0, 60, {0}},
};
static BattleStageObjectData sTik[] = {
    {"isi_1", 2, 1, {-202.0f, 0.0f, -17.0f}, 0, 60, {0}},
    {"isi_2", 2, 1, {200.0f, 0.0f, -30.0f}, 10, 50, {0}},
    {"A1", 2, 0, {0.0f, 0.0f, -50.0f}, 0, 60, {0}},
    {"B_mati", 2, 2, {0}, 0, 60, {0}},
    {"C", 2, 3, {0}, 0, 60, {0}},
};

void tou_gamen_screen_tev(struct MapTevCallbackInfo* info); /* battle_stage.c */

/* the Great Tree's plants shown (mri's stg_02_1_init_evt) */
static EVT_BEGIN(sPlantsEvt)
    CALL(evt_mapobj_flag_onoff, MAPOBJ_GROUP, 0, STRING("S_ueki"), MAPOBJ_FLAG_HIDE)
    RETURN
EVT_END()

/* the Glitz Pit's big screen (tou2's bgset_tou_screen_evt) */
static EVT_BEGIN(sScreenEvt)
    CALL(tou_gamen_screen_tev_init)
    WAIT_FRAMES(1)
    CALL(evt_map_set_tevcallback, 8, PTR(tou_gamen_screen_tev))
    CALL(evt_mapobj_flag_onoff, MAPOBJ_GROUP, 1, STRING("gamen"), MAPOBJ_TEV_CALLBACK(8))
    CALL(evt_mapobj_flag_onoff, MAPOBJ_GROUP, 0, STRING("gamen"), MAPOBJ_FLAG_DISPLAY_LIST)
    RETURN
EVT_END()

typedef struct Arena {
    const char* area;  /* the Tattle Log's place, less its "menu_monosiri_" */
    const char* stage; /* its folder on the disc */
    BattleStageObjectData* objects;
    int count;
    EvtWord* init;
    EvtWord* back;
} Arena;

static const Arena kArenas[] = {
    {"gor", NULL, NULL, 0, NULL, NULL}, /* 0: PORT_ARENA_HOME */
    {"hei", "stg_01_0", sHei, COUNT(sHei), NULL, NULL}, /* 1: Petal Meadows */
    {"stn", "stg_01_2", sStn, COUNT(sStn), NULL, NULL}, /* 2: Shhwonk Fortress */
    {"gon", "stg_01_3", sGon, COUNT(sGon), NULL, NULL}, /* 3: Hooktail Castle */
    {"win", "stg_02_0", sWin, COUNT(sWin), NULL, NULL}, /* 4: Boggly Woods */
    {"mri", "stg_02_1", sMri, COUNT(sMri), sPlantsEvt, NULL}, /* 5: the Great Tree */
    {"tou", "stg_03_0", sTou, COUNT(sTou), NULL, sScreenEvt}, /* 6: the Glitz Pit */
    {"gra", "stg_04_1", sGra, COUNT(sGra), NULL, NULL}, /* 7: Twilight Trail */
    {"jin", "stg_04_2", sJin, COUNT(sJin), NULL, NULL}, /* 8: Creepy Steeple */
    {"muj", "stg_05_2", sMuj, COUNT(sMuj), NULL, NULL}, /* 9: Keelhaul Key */
    {"dou", "stg_05_4", sDou, COUNT(sDou), NULL, NULL}, /* 10: Pirate's Grotto */
    {"eki", "stg_06_2", sEki, COUNT(sEki), NULL, NULL}, /* 11: Riverside Station */
    {"rsh", "stg_06_0", sRsh, COUNT(sRsh), NULL, NULL}, /* 12: the Excess Express */
    {"sin", "stg_06_4", sSin, COUNT(sSin), NULL, NULL}, /* 13: Poshley Heights (its sanctum) */
    {"bom", "stg_07_0", sBom, COUNT(sBom), NULL, NULL}, /* 14: Fahr Outpost */
    {"moo", "stg_07_4", sMoo, COUNT(sMoo), NULL, NULL}, /* 15: the Moon */
    {"aji", "stg_07_1", sAji, COUNT(sAji), NULL, NULL}, /* 16: the X-Naut Fortress */
    {"las", "stg_08_0", sLas, COUNT(sLas), NULL, NULL}, /* 17: the Palace of Shadow */
    {"shiga", "stg_00_3", sShiga, COUNT(sShiga), NULL, NULL}, /* 18: the Pit of 100 Trials */
    {"tik", "stg_00_1", sTik, COUNT(sTik), NULL, NULL}, /* 19: Rogueport Sewers */
};

int portCardsArenaCount(void) {
    return COUNT(kArenas);
}

const char* portCardsArenaName(int arena) {
    return arena > PORT_ARENA_HOME && arena < COUNT(kArenas) ? kArenas[arena].area : kArenas[PORT_ARENA_HOME].area;
}

/* the area the Tattle Log gives a card's kind (a signature card: its host kind's); -1 no one area */
static int arenaOf(int card) {
    static const char kPlace[] = "menu_monosiri_";
    const int kind = portCardsHost(card);
    const TattleEntry* t;
    const char* area;
    int i;
    if (kind <= 0 || kind >= PORT_PARTY_UNITS) {
        return -1; /* (a linked game's) */
    }
    t = battleGetUnitMonosiriPtr(kind);
    if (t == NULL || t->locationTag == NULL || strncmp(t->locationTag, kPlace, sizeof(kPlace) - 1) != 0) {
        return -1;
    }
    area = t->locationTag + sizeof(kPlace) - 1;
    if (strcmp(area, "jon") == 0) {
        area = "shiga"; /* (the Pit's own rooms and the Log's name for it) */
    }
    for (i = PORT_ARENA_HOME; i < COUNT(kArenas); i++) {
        if (strcmp(area, kArenas[i].area) == 0) {
            return i;
        }
    }
    return -1; /* ("Various places") */
}

int portCardsArenaFor(const short* deck, int n) {
    const char* force = getenv("TTYD_CARDS_ARENA");
    int best = 0, bestStars = 0, bestPower = 0, i;
    if (force != NULL && force[0] != '\0') {
        static int sTurn;
        const int arena = strcmp(force, "all") == 0 ? sTurn++ % COUNT(kArenas) : atoi(force);
        return arena > 0 && arena < COUNT(kArenas) ? arena : PORT_ARENA_HOME;
    }
    for (i = 0; i < n; i++) {
        const int card = deck[i];
        PortCardStats c;
        int stars, power;
        if (card <= 0 || arenaOf(card) < 0) {
            continue;
        }
        c = portCardStats(card);
        stars = portCardStars(card);
        power = c.hp + 3 * c.atk + 4 * c.def; /* (as the cards' cost weighs them: cards_aurora.c's power) */
        if (best == 0 || stars > bestStars || (stars == bestStars && power > bestPower) ||
            (stars == bestStars && power == bestPower && card < best)) {
            best = card;
            bestStars = stars;
            bestPower = power;
        }
    }
    i = best > 0 ? arenaOf(best) : PORT_ARENA_HOME;
    printf("[cards2] arena: the strongest card with a home is %d (%d stars): %s\n", best, bestStars, portCardsArenaName(i));
    fflush(stdout);
    return i;
}

struct BattleStageData* portCardsArenaStage(int arena) {
    static BattleStageData sStage; /* (one battle at a time) */
    const Arena* a;
    if (arena <= PORT_ARENA_HOME || arena >= COUNT(kArenas)) {
        return NULL;
    }
    a = &kArenas[arena];
    memset(&sStage, 0, sizeof(sStage));
    sStage.globalStageDataDir = "bti_01";
    sStage.specificStageDataDir = (char*)a->stage;
    sStage.numObjects = (u32)a->count;
    sStage.objects = a->objects;
    sStage.initEvt = a->init;
    sStage.bgCEvt = a->back;
    sStage.disableBgA1Destroy = sStage.disableBgA2Destroy = sStage.disableBgBDestroy = 1;
    return &sStage;
}
