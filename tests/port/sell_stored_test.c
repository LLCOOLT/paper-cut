/* sell_stored_test: a shop's Sell with items in storage (Shop improvements, port/include/port/qol.h), its scripts run
 * by the game's own event engine (src/manager/evtmgr.c, evtmgr_cmd.c) on each release's build. The Japanese release's
 * sell_evt is a script of its own (src/event/evt_shop.c) and never asked "from your bag or from storage?": with an
 * empty bag the shopkeeper had nothing to buy. The windows, the pouch and the player are played here; what the scripts
 * name beside that is in sell_stored_stubs.c. Run by CTest. */
#include "../../src/event/evt_shop.c"
#include "port/battlex.h" /* PORT_ITEM_TABLE_SIZE */
#include <stdarg.h>

static GlobalWork sGp;
GlobalWork* gp = &sGp;
ItemData itemDataTable[PORT_ITEM_TABLE_SIZE];
static PouchData sPouch;
static ShopWork sWork;
static char sTag[32][8];
static union {
    ShopperData data;
    const char* room[3 + 32];
} sShopper; /* (its messages run on past the struct) */

static int sBad;
static int sPlus;                 /* the setting */
static int sAnswers[16], sAnswer; /* the player's rows, one for each question */
static int sSales;                /* how often the item list still has something picked from it */
static char sLog[4096];
static int sCoins, sCoinWindows, sPrices, sQuestions;
static const char* sPriceArgs[2];

static void note(const char* fmt, ...) {
    va_list ap;
    const size_t n = strlen(sLog);
    va_start(ap, fmt);
    vsnprintf(sLog + n, sizeof(sLog) - n, fmt, ap);
    va_end(ap);
}
static void want(int ok, const char* what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) {
        printf("      %s\n", sLog);
    }
    sBad += !ok;
}

static int held(const s16* items, int n) {
    int i, k = 0;
    for (i = 0; i < n; i++) {
        k += items[i] != 0;
    }
    return k;
}
static int takeOut(s16* items, int n, int at) {
    const int item = at >= 0 && at < n ? items[at] : 0;
    int i;
    for (i = at; item != 0 && i < n; i++) {
        items[i] = i + 1 < n ? items[i + 1] : 0;
    }
    return item;
}
PouchData* pouchGetPtr(void) {
    return &sPouch;
}
s32 pouchGetHaveItemCnt(void) {
    return held(sPouch.heldItems, MAX_HELD_ITEMS);
}
s32 pouchGetKeepItemCnt(void) {
    return held(sPouch.storedItems, MAX_STORED_ITEMS);
}
const char* msgSearch(const char* tag) {
    return tag;
}
OSTime OSGetTime(void) {
    return 0;
}
void* __memAlloc(s32 heap, u32 size) {
    (void)heap;
    return calloc(1, size);
}

/* --- the script commands the sale calls --- */
USER_FUNC(evt_msg_print) {
    (void)isFirstCall;
    note("print %s, ", (const char*)evtGetValue(event, event->args[1]));
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_msg_print_add) {
    (void)isFirstCall;
    note("add %s, ", (const char*)evtGetValue(event, event->args[1]));
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_msg_print_insert) {
    (void)isFirstCall;
    note("price %s, ", (const char*)evtGetValue(event, event->args[1]));
    sPrices++;
    sPriceArgs[0] = (const char*)evtGetValue(event, event->args[4]);
    sPriceArgs[1] = (const char*)evtGetValue(event, event->args[5]);
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_msg_select) {
    (void)isFirstCall;
    sQuestions++;
    event->lwData[0] = sAnswer < 16 ? sAnswers[sAnswer++] : 1;
    note("select %d, ", (int)event->lwData[0]);
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_msg_continue) {
    (void)event;
    (void)isFirstCall;
    note("continue, ");
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_sub_get_language) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], gp->language);
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_win_coin_on) {
    (void)isFirstCall;
    sCoinWindows++;
    evtSetValue(event, event->args[1], 1);
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_win_coin_off) {
    (void)event;
    (void)isFirstCall;
    sCoinWindows--;
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_win_coin_wait) {
    (void)event;
    (void)isFirstCall;
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_win_item_select) { /* (1, the list: 3 the bag's, 5 storage's; the item, its row) */
    const int list = (int)evtGetValue(event, event->args[1]);
    const s16* items = list == 5 ? sPouch.storedItems : sPouch.heldItems;
    (void)isFirstCall;
    note("list %d, ", list);
    evtSetValue(event, event->args[2], sSales > 0 ? items[0] : -1);
    evtSetValue(event, event->args[3], 0);
    sSales--;
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_pouch_remove_keepitem) {
    (void)isFirstCall;
    note("%s from storage, ", itemDataTable[evtGetValue(event, event->args[0])].name);
    evtSetValue(event, event->args[2],
                takeOut(sPouch.storedItems, MAX_STORED_ITEMS, (int)evtGetValue(event, event->args[1])));
    return EVT_RETURN_DONE;
}
USER_FUNC(N_evt_pouch_remove_item_index) {
    (void)isFirstCall;
    note("%s from the bag, ", itemDataTable[evtGetValue(event, event->args[0])].name);
    evtSetValue(event, event->args[2],
                takeOut(sPouch.heldItems, MAX_HELD_ITEMS, (int)evtGetValue(event, event->args[1])));
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_pouch_add_coin) {
    (void)isFirstCall;
    sCoins += (int)evtGetValue(event, event->args[0]);
    return EVT_RETURN_DONE;
}
#if VERSION >= VERSION_US
static char sFilled[2][64];
USER_FUNC(evt_msg_fmt_int) { /* (the price into the line, its first marker) */
    (void)isFirstCall;
    snprintf(sFilled[0], sizeof(sFilled[0]), "%d", (int)evtGetValue(event, event->args[3]));
    evtSetValue(event, event->args[1], evtGetValue(event, event->args[2]));
    return EVT_RETURN_DONE;
}
USER_FUNC(evt_msg_fmt_str) {
    (void)isFirstCall;
    sPrices++;
    sPriceArgs[0] = (const char*)evtGetValue(event, event->args[3]);
    sPriceArgs[1] = (const char*)(EvtWord)atoi(sFilled[0]);
    evtSetValue(event, event->args[1], evtGetValue(event, event->args[2]));
    return EVT_RETURN_DONE;
}
#endif
/* Paper Cut's own, as qol_pc.c, gameplus2_pc.c and shop_qty_pc.c answer them */
USER_FUNC(portEvtQolOn) {
    const int kind = (int)evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    evtSetValue(event, event->args[1],
                sPlus && ((kind == PORT_QOL_EVT_SELL_STORED && pouchGetKeepItemCnt() > 0) ||
                          (kind == PORT_QOL_EVT_SELL_AGAIN && pouchGetHaveItemCnt() > 0)));
    return EVT_RETURN_DONE;
}
USER_FUNC(portEvtStorageText) {
    (void)isFirstCall;
    evtSetValue(
        event, event->args[1],
        (EvtWord)(evtGetValue(event, event->args[0]) == PORT_STORAGE_TEXT_SELL_ASK ? "bag or storage?" : "(its rows)"));
    return EVT_RETURN_DONE;
}
USER_FUNC(portEvtShopQty) {
    (void)isFirstCall;
    evtSetValue(event, event->args[5], 0);
    return EVT_RETURN_DONE;
} /* (one held) */

/* Sell with that in the bag and in storage, the player's answers in turn, `sales` items picked from the list, then B */
static int sell(int plus, const s16 bag[2], const s16 storage[2], const int* answers, int sales) {
    EventEntry* e;
    int frame, id;
    memset(&sPouch, 0, sizeof(sPouch));
    memcpy(sPouch.heldItems, bag, 2 * sizeof(s16));
    memcpy(sPouch.storedItems, storage, 2 * sizeof(s16));
    memset(sAnswers, 0, sizeof(sAnswers));
    memcpy(sAnswers, answers, 6 * sizeof(int));
    sPlus = plus;
    sSales = sales;
    sAnswer = sCoins = sCoinWindows = sPrices = sQuestions = 0;
    sPriceArgs[0] = sPriceArgs[1] = NULL;
    sLog[0] = '\0';
    e = evtEntry(sell_evt, 0, 0);
    id = e->eventId;
    e->lwData[10] = (EvtWord)&sWork;
    for (frame = 0; frame < 2000 && evtCheckID(id); frame++) {
        gp->renderTime += OSMillisecondsToTicks(16);
        evtmgrMain();
    }
    return frame < 2000;
}

int main(void) {
    static const s16 kNone[2] = {0, 0}, kBag[2] = {ITEM_FIRE_FLOWER, 0},
                     kStored[2] = {ITEM_MUSHROOM, ITEM_SLEEPY_SHEEP};
    static const int kStorageYes[6] = {1, 0}, kStorageNo[6] = {1, 1}, kBagYes[6] = {0, 0}, kLeave[6] = {2},
                     kYes[6] = {0};
    int i, ended;
    for (i = 0; i < 32; i++) {
        snprintf(sTag[i], sizeof(sTag[i]), "m%d", i);
        ((const char**)sShopper.data.msgs)[i] = sTag[i];
    }
    sWork.shopper = &sShopper.data;
    _wp = &sWork;
    gp->framerate = 60;
    gp->language = VERSION == VERSION_JP ? 0 : 1; /* (mariost.c, osfont_pc.c) */
    itemDataTable[ITEM_MUSHROOM].name = "Mushroom";
    itemDataTable[ITEM_MUSHROOM].sell_price = 2;
    itemDataTable[ITEM_SLEEPY_SHEEP].name = "Sleepy Sheep";
    itemDataTable[ITEM_SLEEPY_SHEEP].sell_price = 6;
    itemDataTable[ITEM_FIRE_FLOWER].name = "Fire Flower";
    itemDataTable[ITEM_FIRE_FLOWER].sell_price = 8;
    evtmgrInit();

    ended = sell(1, kNone, kStored, kStorageYes, 1);
    want(ended && strstr(sLog, "bag or storage?") != NULL, "an empty bag, two in storage: asked from where");
    want(sCoins == 2 && sPouch.storedItems[0] == ITEM_SLEEPY_SHEEP && sPouch.storedItems[1] == 0,
         "the Mushroom sold from storage for its 2 coins, the other kept");
    want(sPrices == 1 && sPriceArgs[0] != NULL && strcmp(sPriceArgs[0], "Mushroom") == 0 && (EvtWord)sPriceArgs[1] == 2,
         "the price's line has the item, then its price");
    want(sCoinWindows == 0 && strstr(sLog, "list 5, print m22, ") != NULL,
         "back to the list, B: goodbye, the coin window closed");
    sell(1, kNone, kStored, kStorageYes, 2);
    want(sCoins == 8 && pouchGetKeepItemCnt() == 0 && sCoinWindows == 0 && strstr(sLog, "add m11, ") != NULL,
         "both sold one after the other: nothing left to sell, the coin window closed");
    ended = sell(1, kNone, kStored, kStorageNo, 1);
    want(ended && sCoins == 0 && pouchGetKeepItemCnt() == 2 && sCoinWindows == 0, "No to the price: nothing sold");
    sell(1, kBag, kStored, kLeave, 1);
    want(sCoins == 0 && pouchGetKeepItemCnt() == 2 && pouchGetHaveItemCnt() == 1 && strstr(sLog, "add m22, ") != NULL,
         "neither: goodbye");
    sell(1, kBag, kStored, kBagYes, 1);
    want(sCoins == 8 && pouchGetKeepItemCnt() == 2 && pouchGetHaveItemCnt() == 0 && strstr(sLog, "list 3") != NULL,
         "from the bag: the bag's list and item");
    want(sPriceArgs[0] != NULL && strcmp(sPriceArgs[0], "Fire Flower") == 0 && (EvtWord)sPriceArgs[1] == 8,
         "its price's line the same way round");
    sell(0, kNone, kStored, kYes, 1);
    want(sCoins == 0 && sQuestions == 0 && strcmp(sLog, "add m6, ") == 0,
         "Shop improvements off: nothing to sell, as the game has it");
    printf(sBad ? "sell_stored_test: %d FAILED\n" : "sell_stored_test: ok\n", sBad);
    return sBad != 0;
}
