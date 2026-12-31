/* Where it's sold (port/include/port/tlog_ledger.h): each shop's stock as this save file last saw it open, kept
 * beside the memory card (<user>/ShopLedger/<game id>/file<n>.txt; port/include/port/record_file.h), and an item's
 * shops and prices as a line of its description (badge_numbers_pc.c puts it there). Display only: nothing here
 * changes what a shop sells. */
#include "port/file_in_play.h"
#include "port/tlog_ledger.h"
#include "port/ap_native.h"
#include "port/battlex.h" /* PORT_SELECT_MERCHANT, PORT_ITEM_TABLE_SIZE */
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/font_ext.h"
#include "port/open_world.h"
#include "port/place_names.h"
#include "port/port_text.h"
#include "port/practice.h"
#include "port/rando_pool.h" /* portRandoDazzleRow */
#include "port/record_file.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/star_finder.h" /* PORT_BADGE_STAR_FINDER */
#include "port/statesync.h"
#include "port/tr.h"
#include "data/item_data.h"
#include "driver/swdrv.h"
#include "evt/evt_badgeshop.h"
#include "evt/evt_cmd.h"
#include "evt/evt_shop.h"
#include "evt/evt_story.h"
#include "manager/evtmgr_cmd.h"
#include "manager/winmgr.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef TTYD_BACKEND_AURORA
#include "port/postgame.h"  /* portDailyShopSpecial: today's special isn't the shelf's own */
#include "port/pm64_media.h" /* portPm64MerchantStock: Rowf's list */
#endif

/* the badge shops' tables (evt_badgeshop.c) */
extern s32 badge_special_table[];
extern s32 badge_special_table_stage_1_clear[];
extern s32 badge_special_table_stage_2_clear[];
extern s32 badge_special_table_stage_3_clear[];
extern s32 badge_special_table_stage_4_clear[];
extern s32 badge_special_table_stage_5_clear[];
extern s32 badge_special_table_stage_6_clear[];
extern s32 badge_starmaniac_table[];
extern s32 badge_bteresa_table[];
extern s32 badge_bteresa_table_card_special[];
extern s32 badge_bteresa_table_card_silver[];
extern s32 badge_bteresa_table_card_gold[];
extern s32 badge_bteresa_table_card_platinum[];

const void* (*gPortShopLedgerTable)(const char* name);
int (*gPortShopLedgerDiscStock)(void);

enum { CUR_COINS, CUR_STAR_PIECES, CUR_PIANTAS };

/* the shops this knows by name: the shelf shops by their room (the area's place name, or Paper Cut's), the badge
   shops' lists by window */
typedef struct {
    const char* key;     /* the record's: the room, or the list's name */
    const char* area;    /* the area code for its place name (portPlaceGameName), NULL: english alone */
    const char* english; /* its name (portTrGame) */
    const char* table;   /* a shelf shop's goods list by the game's name (the disc's, for "Every shop") */
    int currency;
} Known;

static const Known kKnown[] = {
    {"gor_01", "gor", "Rogueport", "gor/gor_01::goods_list", CUR_COINS},
    {"gor_03", NULL, "Westside", "gor/gor_03::goods_list", CUR_COINS},
    {"tik_00", "tik", "Rogueport Sewers", "tik/tik_00::goods_list", CUR_COINS},
    {"nok_00", "nok", "Petalburg", "nok/nok_00::goods_list", CUR_COINS},
    {"mri_07", "mri", "The Great Tree", "mri/mri_07::goods_list", CUR_COINS},
    {"tou_01", "tou", "Glitzville", "tou/tou_01::goods_list", CUR_COINS},
    {"usu_01", "usu", "Twilight Town", "usu/usu_01::goods_list", CUR_COINS},
    {"muj_01", "muj", "Keelhaul Key", "muj/muj_01::goods_list", CUR_COINS},
    {"rsh_03", "rsh", "Excess Express", "rsh/rsh_03::goods_list", CUR_COINS},
    {"bom_02", "bom", "Fahr Outpost", "bom/bom_02::goods_list", CUR_COINS},
    {"howz", NULL, "Howz of Badges", NULL, CUR_COINS},
    {"charlieton", NULL, "Charlieton", NULL, CUR_COINS},
    {"pit_charlieton", NULL, "Charlieton in the Pit", NULL, CUR_COINS},
    {"dazzle", NULL, "Dazzle", NULL, CUR_STAR_PIECES},
    {"parlor", NULL, "Pianta Parlor", NULL, CUR_PIANTAS},
    {"merchant", NULL, "Merchant", NULL, CUR_COINS},
    {"rowf", NULL, "Rowf", NULL, CUR_COINS},
};
#define KNOWN ((int)(sizeof(kKnown) / sizeof(kKnown[0])))

#define SHOPS 32
#define STOCK 64
typedef struct {
    char key[24];
    int currency;
    int n;
    short item[STOCK];
    short price[STOCK];
} Shop;

static Shop sShops[SHOPS];
static int sShopN;
static char sPath[1024];
static char sName[20];
static int sTestTried;

int portShopLedgerMode(void) {
    static int* sMode;
    if (sMode == NULL) {
        sMode = portSettingsDeclare("shop_ledger", 1, 0, 2);
    }
    return sMode == NULL ? 1 : *sMode;
}

static const Known* known(const char* key) {
    int i;
    for (i = 0; i < KNOWN; i++) {
        if (strcmp(kKnown[i].key, key) == 0) {
            return &kKnown[i];
        }
    }
    return NULL;
}

static Shop* shopOf(const char* key, int make) {
    int i;
    for (i = 0; i < sShopN; i++) {
        if (strcmp(sShops[i].key, key) == 0) {
            return &sShops[i];
        }
    }
    if (!make || sShopN >= SHOPS || strlen(key) >= sizeof(sShops[0].key)) {
        return NULL;
    }
    memset(&sShops[sShopN], 0, sizeof(sShops[0]));
    snprintf(sShops[sShopN].key, sizeof(sShops[0].key), "%s", key);
    return &sShops[sShopN++];
}

/* --- the record: "<shop> <currency> <item>:<price> ..." a line --- */

static void writeOut(void) {
    FILE* f;
    int i, k;
    if (sPath[0] == '\0') {
        return;
    }
    portPracticeGameDir("ShopLedger");
    if ((f = portRecordWriteOpen(sPath)) == NULL) {
        portRecordOwed(writeOut);
        return;
    }
    fprintf(f, "name=%s\n", sName);
    for (i = 0; i < sShopN; i++) {
        fprintf(f, "%s %d", sShops[i].key, sShops[i].currency);
        for (k = 0; k < sShops[i].n; k++) {
            fprintf(f, " %d:%d", sShops[i].item[k], sShops[i].price[k]);
        }
        fputc('\n', f);
    }
    if (!portRecordWriteClose(f, sPath, 1)) { /* (with its backup, not synced: it is written as the game plays, port/record_file.h) */
        portRecordOwed(writeOut);
    }
}

static void readIn(FILE* f) {
    char line[1024];
    while (fgets(line, sizeof(line), f) != NULL) {
        char key[24];
        int currency, at = 0, used;
        Shop* s;
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "name=", 5) == 0 || sscanf(line, "%23s %d%n", key, &currency, &used) != 2 || currency < 0 ||
            (s = shopOf(key, 1)) == NULL) {
            continue;
        }
        s->currency = currency;
        s->n = 0;
        at = used;
        for (;;) {
            int item, price;
            if (sscanf(line + at, " %d:%d%n", &item, &price, &used) != 2 || s->n >= STOCK) {
                break;
            }
            at += used;
            if (item > 0 && item < PORT_ITEM_TABLE_SIZE && price >= 0) {
                s->item[s->n] = (short)item;
                s->price[s->n] = (short)price;
                s->n++;
            }
        }
    }
}

static void pathFor(int slot) {
    snprintf(sName, sizeof(sName), "%.16s", (const char*)gp->playerName);
    snprintf(sPath, sizeof(sPath), "%s/ShopLedger/%s/file%d.txt", portPracticeUserDir(), PORT_GAME_ID, slot + 1);
}

/* this file's record couldn't be read as it was loaded, and can be now */
static void fileAgain(FILE* f, const char* path) {
    if (strcmp(path, sPath) == 0) {
        readIn(f);
        portRecordOwed(writeOut);
    }
}

void portShopLedgerFileLoaded(void) {
    FILE* f;
    sShopN = 0;
    sPath[0] = '\0';
    if (gp == NULL || gp->lastSlot < 0 || gp->lastSlot > 3 || portReplayApart()) {
        return;
    }
    pathFor((int)gp->lastSlot);
    if (portFileNewGame()) {
        portRecordSetAside(sPath, "shop ledger"); /* a new game: no shop visited yet */
        return;
    }
    if ((f = portRecordOpen(sPath, sName, "shop ledger", NULL, 0, fileAgain)) != NULL) {
        readIn(f);
        fclose(f);
    }
}

/* tests: $TTYD_ACHIEVEMENT_FILE=<1-4> keeps a game booted into a map (no file loaded) as that file, as the stats */
static int recording(void) {
    if (!portFileInPlay() || portReplayActive() || portReplayApart() || portStateSyncCopyHeld()) {
        return 0; /* (a replay, a co-op guest in the host's world: not this file's) */
    }
    if (sPath[0] == '\0' && !sTestTried) {
        const char* file = getenv("TTYD_ACHIEVEMENT_FILE");
        sTestTried = 1;
        if (file != NULL && atoi(file) >= 1 && atoi(file) <= 4) {
            pathFor(atoi(file) - 1);
        }
    }
    return sPath[0] != '\0';
}

/* a shop's stock as it opens now: kept (its record written when it changed) */
static void saw(const char* key, int currency, const int* items, const int* prices, int n) {
    Shop* s;
    Shop was;
    int i;
    if (!recording() || (s = shopOf(key, 1)) == NULL) {
        return;
    }
    was = *s;
    s->currency = currency;
    s->n = 0;
    for (i = 0; i < n && s->n < STOCK; i++) {
        int k, dup = 0;
        if (items[i] <= 0 || items[i] >= PORT_ITEM_TABLE_SIZE || prices[i] < 0) {
            continue;
        }
        for (k = 0; k < s->n; k++) {
            dup |= s->item[k] == items[i];
        }
        if (!dup) {
            s->item[s->n] = (short)items[i];
            s->price[s->n] = (short)prices[i];
            s->n++;
        }
    }
    if (was.n != s->n || was.currency != s->currency || memcmp(was.item, s->item, sizeof(s->item[0]) * (size_t)s->n) != 0 ||
        memcmp(was.price, s->price, sizeof(s->price[0]) * (size_t)s->n) != 0) {
        writeOut();
    }
    printf("[ledger] %s: %d items\n", key, s->n);
    fflush(stdout);
}

void portShopLedgerShelves(const char* map, const int* items, const int* prices, const int* sold, int count) {
    int its[16], prs[16], n = 0, i;
    if (map == NULL || count <= 0) {
        return;
    }
    for (i = 0; i < count && i < 16; i++) {
        if (sold != NULL && sold[i]) {
            continue; /* (an Archipelago seed's one-off item, bought: the shelf sells nothing) */
        }
#ifdef TTYD_BACKEND_AURORA
        {
            /* today's special (Daily shop specials) isn't what the shelf sells: left out */
            int d, it, pr, usual, special = 0;
            for (d = 0; d < portDailyShopCount(); d++) {
                if (strcmp(portDailyShopName(d), map) == 0 && portDailyShopSpecial(d, &it, &pr, &usual) &&
                    it == items[i] && pr == prices[i]) {
                    special = 1;
                }
            }
            if (special) {
                continue;
            }
        }
#endif
        its[n] = items[i];
        prs[n] = prices[i];
        n++;
    }
    saw(map, CUR_COINS, its, prs, n);
}

/* a list's price of item, as winmgr.c's list draws it (type: the window's) */
static int listPrice(int type, int item) {
    const ItemData* d = &itemDataTable[item];
    switch (type) {
    case 13: {
        int price = d->star_piece_price;
        portApDazzleNext(NULL, &price, NULL); /* (an Archipelago seed's Dazzle: the step's price) */
        if (!portApDazzleSeeds() && item != PORT_BADGE_STAR_FINDER) { /* (the built-in randomizer's: its own prices) */
            int row, it, cost;
            for (row = 0; portRandoDazzleRow(row, &it, &cost) >= 0; row++) {
                if (it == item) {
                    return cost;
                }
            }
        }
        return price;
    }
    case 14:
        return d->buy_price * 12 / 10;
    case 15:
        return d->buy_price * (evtGetValue(NULL, GSW(GSW_JON_FLOOR)) + 11) / 10;
    case 16:
        return (d->buy_price * 2 + 2) / 3;
    default:
        return d->buy_price;
    }
}

void portShopLedgerList(long long rawType, int type, const void* items, int count, int stride) {
    int its[STOCK], prs[STOCK], n = 0, i;
    const char* key;
    if (items == NULL || count <= 0) {
        return;
    }
    if (rawType == PORT_SELECT_MERCHANT) {
        /* Paper Cut's merchant, Rowf, or another's list through the same window (the Glitz Pit career's shop) */
        static char sOther[24];
        key = "merchant";
        if (gPortMerchantStockHook != NULL) {
#ifdef TTYD_BACKEND_AURORA
            if (gPortMerchantStockHook == portPm64MerchantStock) {
                key = "rowf";
            } else
#endif
            {
                snprintf(sOther, sizeof(sOther), "merchant:%.12s", gp->currentMapName);
                key = sOther;
            }
        }
    } else if (rawType == 11) {
        key = "howz";
    } else if (rawType == 13) {
        key = "dazzle";
    } else if (rawType == 14) {
        key = "charlieton";
    } else if (rawType == 15) {
        key = "pit_charlieton";
    } else if (rawType == 16) {
        key = "parlor";
    } else {
        return; /* (not a shop: the bag, the partners, a map edit's own shop) */
    }
    for (i = 0; i < count && n < STOCK; i++) {
        const WinMgrSelectItem* it = (const WinMgrSelectItem*)((const char*)items + (size_t)i * (size_t)stride);
        if (it->id > 0 && it->id < PORT_ITEM_TABLE_SIZE) {
            its[n] = it->id;
            prs[n] = listPrice(type, it->id);
            n++;
        }
    }
    saw(key, type == 13 ? CUR_STAR_PIECES : type == 16 ? CUR_PIANTAS : CUR_COINS, its, prs, n);
}

/* --- the line --- */

/* "Every shop": the shops' stock on the disc (a file whose shops are the disc's: no shuffle) */
static int discStock(void) {
    return portShopLedgerMode() == 2 && !portOpenOn() && gPortShopLedgerDiscStock != NULL &&
           gPortShopLedgerDiscStock();
}

static int inTable(const s32* t, int item) {
    for (; *t != 0; t++) {
        if (*t == item) {
            return 1;
        }
    }
    return 0;
}

/* a shop not visited: its price of item from the disc's table, -1 not sold there */
static int discPrice(const Known* k, int item) {
    const ItemData* d = &itemDataTable[item];
    if (k->table != NULL) {
        /* (found once: a name's lookup walks the statics' index, and a help box asks every frame) */
        static const ShopItem* sTable[KNOWN];
        static char sTried[KNOWN];
        const int at = (int)(k - kKnown);
        const ShopItem* s;
        int i;
        if (!sTried[at] && gPortShopLedgerTable != NULL) {
            sTried[at] = 1;
            sTable[at] = (const ShopItem*)gPortShopLedgerTable(k->table);
        }
        s = sTable[at];
        for (i = 0; s != NULL && i < 6; i++) {
            if (s[i].id == item) {
                return (int)s[i].price;
            }
        }
        return -1;
    }
    if (strcmp(k->key, "howz") == 0) {
        return inTable(badge_special_table, item) || inTable(badge_special_table_stage_1_clear, item) ||
                       inTable(badge_special_table_stage_2_clear, item) ||
                       inTable(badge_special_table_stage_3_clear, item) ||
                       inTable(badge_special_table_stage_4_clear, item) ||
                       inTable(badge_special_table_stage_5_clear, item) || inTable(badge_special_table_stage_6_clear, item)
                   ? d->buy_price
                   : -1;
    }
    if (strcmp(k->key, "dazzle") == 0) {
        return inTable(badge_starmaniac_table, item) ? d->star_piece_price : -1;
    }
    if (strcmp(k->key, "charlieton") == 0) {
        return inTable(badge_bottakuru_table, item) ? d->buy_price * 12 / 10 : -1;
    }
    if (strcmp(k->key, "parlor") == 0) {
        return inTable(badge_bteresa_table, item) || inTable(badge_bteresa_table_card_special, item) ||
                       inTable(badge_bteresa_table_card_silver, item) || inTable(badge_bteresa_table_card_gold, item) ||
                       inTable(badge_bteresa_table_card_platinum, item)
                   ? (d->buy_price * 2 + 2) / 3
                   : -1;
    }
    return -1; /* (the Pit's Charlieton's price is the floor's; the merchants' stock is the player's own) */
}

static const char* shopName(const char* key) {
    const Known* k = known(key);
    if (k == NULL) {
        /* (another merchant's list; a mod's or a Paper Cut room's shelves: its room) */
        return strncmp(key, "merchant:", 9) == 0 ? portTrGame("Merchant") : key;
    }
    if (k->area != NULL) {
        const char* game = portPlaceGameName(k->area, k->english);
        if (game != NULL) {
            return game;
        }
    }
    return portPlaceNameGame(k->english);
}

static const char* const kPriceFmt[3] = {"%s %d coins", "%s %d Star Pieces", "%s %d Piantas"};

/* a help box's line, in columns (a wide CJK letter two) */
static int cols(const char* s) {
    int c = 0;
    while (*s != '\0') {
        c += (int)portTextCharCols(s);
        s += portTextCharLen(s);
    }
    return c;
}

static void cat(char* out, int size, const char* s) {
    const size_t at = strlen(out);
    if (at + 1 < (size_t)size) {
        snprintf(out + at, (size_t)size - at, "%s", s);
    }
}

int portShopLedgerLines(int item, char* out, int size, int width) {
    char frag[24][96], line[512];
    int n = 0, i, k, any = 0;
    if (out == NULL || size <= 0 || item <= 0 || item >= PORT_ITEM_TABLE_SIZE || portShopLedgerMode() == 0) {
        return 0;
    }
    recording(); /* (a test's file, as the counts) */
    /* the shops visited, in the order first seen */
    for (i = 0; i < sShopN && n < 24; i++) {
        for (k = 0; k < sShops[i].n; k++) {
            if (sShops[i].item[k] == item) {
                snprintf(frag[n++], sizeof(frag[0]), portTrGame(kPriceFmt[sShops[i].currency % 3]),
                         shopName(sShops[i].key), (int)sShops[i].price[k]);
                break;
            }
        }
    }
    /* and with "Every shop", the others from the disc (in the game's order of places) */
    if (discStock()) {
        for (i = 0; i < KNOWN && n < 24; i++) {
            int price;
            if (shopOf(kKnown[i].key, 0) != NULL || (price = discPrice(&kKnown[i], item)) < 0) {
                continue;
            }
            snprintf(frag[n++], sizeof(frag[0]), portTrGame(kPriceFmt[kKnown[i].currency]),
                     shopName(kKnown[i].key), price);
        }
    }
    if (n == 0) {
        return 0;
    }
    /* "Sold:" and the shops, broken between them at about width columns */
    snprintf(line, sizeof(line), "%s ", portTrGame("Sold:"));
    for (i = 0; i < n; i++) {
        if (i > 0 && width > 0 && cols(line) + 2 + cols(frag[i]) > width) {
            cat(line, (int)sizeof(line), ",");
            if (out[0] != '\0') {
                cat(out, size, "\n");
            }
            cat(out, size, line);
            snprintf(line, sizeof(line), "%s", frag[i]);
            any = 1;
            continue;
        }
        if (i > 0) {
            cat(line, (int)sizeof(line), ", ");
        }
        cat(line, (int)sizeof(line), frag[i]);
    }
    if (out[0] != '\0') {
        cat(out, size, "\n");
    }
    cat(out, size, line);
    (void)any;
    return 1;
}
