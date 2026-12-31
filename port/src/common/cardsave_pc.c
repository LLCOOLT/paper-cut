/* Memory card save conversion (GameCube card image <-> native structs).
 * See port/include/port/cardsave_pc.h for the policy. */
#include "port/cardsave_pc.h"
#include "port/ap_native.h"
#include "port/bedecode.h"
#include "manager/cardmgr.h"
#include "party.h"
#include "port/battlex.h" /* PORT_ITEM_TABLE_SIZE */

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

extern const PortType portBE_cardsave_GlobalWork;
extern const PortType portBE_cardsave_PouchData;
extern const PortType portBE_cardsave_NpcDeadInfo;
extern const PortType portBE_cardsave_BadgeShopWork;

/* GameCube offsets inside CardSaveSlot (include/manager/cardmgr.h comments). */
enum {
    GC_FLAGS = 0x0,
    GC_PAD2 = 0x2,
    GC_GLOBAL = 0x8,
    GC_POUCH = 0x13E0,
    GC_DEAD = 0x19B4,
    GC_BADGE = 0x1EB4,
    GC_PARLOR = 0x1FD8,
#ifdef VERSION_G8ME01
    GC_INFORMANT = 0x2230,     /* the US parlor work is 0x120 bytes bigger */
    GC_TAIL = 0x225B,
#else
    GC_INFORMANT = 0x2110,
    GC_TAIL = 0x213B,
#endif
    GC_VERSION = 0x3FF0,
    GC_SIZE = 0x3FF4,
    GC_CK1 = 0x3FF8,
    GC_CK2 = 0x3FFC,
    GC_GW_SIZE = 0x13D8,
    GC_GW_SAVEPOS = 0x11D4,    /* GlobalWork.savePlayerPos (Vec, not in the spec) */
    GC_POUCH_SIZE = 0x5D4,
    GC_DEAD_SIZE = 0x14,
    GC_BADGE_SIZE = 0x124,
    GC_PARLOR_SIZE = GC_INFORMANT - GC_PARLOR,
    GC_INFORMANT_SIZE = 0x2B,
    GC_META_OPT = 0x1E40,      /* CardMetadata.data.rumbleEnabled/soundMode/lastSlot */
    GC_META_CK1 = 0x1FF8,
    GC_META_CK2 = 0x1FFC,
    GC_META_DATA_SIZE = 0x1E46
};

#define MAIL_COUNT 44 /* mail_data's letters (src/data/mail_data.c) */

_Static_assert(sizeof(CardSaveSlot) == PORT_CARD_SLOT_SIZE, "CardSaveSlot must stay 0x4000 bytes");
_Static_assert(offsetof(CardSaveSlot, version) == GC_VERSION, "CardSaveSlot trailer offset");
_Static_assert(sizeof(CardMetadata) == PORT_CARD_META_SIZE, "CardMetadata size");
_Static_assert(offsetof(CardMetadata, data.rumbleEnabled) == GC_META_OPT, "CardMetadata layout");
_Static_assert(offsetof(CardMetadata, checksum1) == GC_META_CK1, "CardMetadata layout");
_Static_assert(sizeof(((CardSaveSlot*)0)->data.parlor) == GC_PARLOR_SIZE, "PiantaParlorWork size");
_Static_assert(sizeof(((CardSaveSlot*)0)->data.informant) == GC_INFORMANT_SIZE, "InformantUnknown size");
_Static_assert(sizeof(lottery_info) == 0x40, "lottery_info size");

static uint32_t byteSum(const uint8_t* p, uint32_t n) {
    uint32_t s = 0, i;
    for (i = 0; i < n; i++) {
        s += p[i];
    }
    return s;
}

static int nativeSlotValid(const CardSaveSlot* s) {
    return s->size == (int32_t)sizeof(s->data) && s->checksum2 == ~s->checksum1 &&
           s->checksum1 == byteSum((const uint8_t*)&s->data, sizeof(s->data));
}

static void noPanic(PortDecodeCtx* ctx, const char* msg) {
    (void)ctx;
    (void)msg; /* ctx->failed is set: the slot is converted as invalid */
}

int portCardSlotToImage(const void* nativeSlot, uint8_t* image) {
    const CardSaveSlot* s = (const CardSaveSlot*)nativeSlot;
    GlobalWork gw;
    int ok = nativeSlotValid(s), i;
    uint32_t ck;

    memset(image, 0, PORT_CARD_SLOT_SIZE);
    portPutBE16(image + GC_FLAGS, s->data.flags);
    memcpy(image + GC_PAD2, s->data.pad_2, sizeof(s->data.pad_2));

    gw = s->data.global;
    ok &= portEncode(&portBE_cardsave_GlobalWork, &gw, image + GC_GLOBAL, GC_GW_SIZE);
    {
        uint32_t v;
        memcpy(&v, &s->data.global.savePlayerPos.x, 4);
        portPutBE32(image + GC_GLOBAL + GC_GW_SAVEPOS + 0, v);
        memcpy(&v, &s->data.global.savePlayerPos.y, 4);
        portPutBE32(image + GC_GLOBAL + GC_GW_SAVEPOS + 4, v);
        memcpy(&v, &s->data.global.savePlayerPos.z, 4);
        portPutBE32(image + GC_GLOBAL + GC_GW_SAVEPOS + 8, v);
    }
    ok &= portEncode(&portBE_cardsave_PouchData, &s->data.pouch, image + GC_POUCH, GC_POUCH_SIZE);
    for (i = 0; i < 64; i++) {
        ok &= portEncode(&portBE_cardsave_NpcDeadInfo, &s->data.deadInfo[i], image + GC_DEAD + i * GC_DEAD_SIZE,
                         GC_DEAD_SIZE);
    }
    ok &= portEncode(&portBE_cardsave_BadgeShopWork, &s->data.badgeShop, image + GC_BADGE, GC_BADGE_SIZE);
    for (i = 0; i < GC_PARLOR_SIZE / 4; i++) {
        uint32_t v;
        memcpy(&v, (const uint8_t*)&s->data.parlor + 4 * i, 4);
        portPutBE32(image + GC_PARLOR + 4 * i, v);
    }
    memcpy(image + GC_INFORMANT, &s->data.informant, GC_INFORMANT_SIZE);
    memcpy(image + GC_TAIL, s->data.pad_tail, sizeof(s->data.pad_tail));

    memcpy(image + GC_VERSION, s->version, sizeof(s->version));
    portPutBE32(image + GC_SIZE, s->size == (int32_t)sizeof(s->data) ? PORT_CARD_GC_DATA_SIZE : (uint32_t)s->size);
    if (ok) {
        ck = byteSum(image, PORT_CARD_GC_DATA_SIZE);
        portPutBE32(image + GC_CK1, ck);
        portPutBE32(image + GC_CK2, ~ck);
    } else {
        portPutBE32(image + GC_CK1, 0); /* stays invalid (ck2 != ~ck1) */
        portPutBE32(image + GC_CK2, 0);
    }
    return ok;
}

static int itemOk(int id) {
    return id >= 0 && id < PORT_ITEM_TABLE_SIZE;
}

/* entries of a list the game keeps by item number: one no item has is taken out, the ones after it moved up; with:
 * a list beside it, place for place (the worn badges), or NULL */
static int mendItems(s16* list, s16* with, int count) {
    int i, n = 0, bad = 0;
    for (i = 0; i < count; i++) {
        if (with != NULL && !itemOk(with[i])) {
            with[i] = 0;
            bad++;
        }
        if (itemOk(list[i])) {
            if (with != NULL) {
                with[n] = with[i];
            }
            list[n++] = list[i];
        }
    }
    bad += count - n;
    for (i = n; i < count; i++) {
        list[i] = 0;
        if (with != NULL) {
            with[i] = 0;
        }
    }
    return bad;
}

/* a name of the save's (room bytes) that the game shows among its messages: ended in its room, no tags of its own */
static int mendName(char* name, size_t room) {
    size_t i;
    int n = 0;
    if (memchr(name, '\0', room) == NULL) {
        name[room - 1] = '\0';
        n++;
    }
    for (i = 0; name[i] != '\0'; i++) {
        if (name[i] == '<' || name[i] == '>') {
            name[i] = name[i] == '<' ? '(' : ')';
            n++;
        }
    }
    return n;
}

static int mendRange(s16* v, int lo, int hi) {
    const int was = *v;
    *v = (s16)(was < lo ? lo : was > hi ? hi : was);
    return *v != was;
}

/* a map's name is a folder of the disc (m/<name>): letters, digits and '_' as the game's are; a mod's room may have
 * others, never one that leaves the folder or ends past the name's room */
static int mapNameOk(const char* name, size_t room) {
    size_t i;
    for (i = 0; i < room; i++) {
        const unsigned char c = (unsigned char)name[i];
        if (c == '\0') {
            return 1;
        }
        if (c <= 0x20 || c >= 0x7F || strchr("/\\:%.*?\"<>|", c) != NULL) {
            return 0;
        }
    }
    return 0;
}

int portCardSlotMend(void* nativeSlot) {
    CardSaveSlot* s = (CardSaveSlot*)nativeSlot;
    PouchData* p = &s->data.pouch;
    GlobalWork* g = &s->data.global;
    BadgeShopWork* shop = &s->data.badgeShop;
    float* at[3] = {&g->savePlayerPos.x, &g->savePlayerPos.y, &g->savePlayerPos.z};
    int i, n = 0;
    if (!mapNameOk(g->currentMapName, sizeof(g->currentMapName))) {
        return -1;
    }
    n += mendItems(p->keyItems, NULL, MAX_KEY_ITEMS);
    n += mendItems(p->heldItems, NULL, MAX_HELD_ITEMS);
    n += mendItems(p->storedItems, NULL, MAX_STORED_ITEMS);
    n += mendItems(p->badges, p->equippedBadges, MAX_BADGES);
    for (i = 0; i < 8; i++) { /* (ranks: _party_max_hp_table's four columns, and as many moves) */
        n += mendRange(&p->partyData[i].HPLevel, 0, 3);
        n += mendRange(&p->partyData[i].attackLevel, 0, 3);
        n += mendRange(&p->partyData[i].techLevel, 0, 3);
    }
    n += mendRange(&p->rank, 0, 3); /* (the stage: haiti_data, battle_stage_nozzle_data) */
    for (i = 0; i < (int)sizeof(p->emailIds); i++) {
        if (p->emailIds[i] >= MAIL_COUNT) {
            p->emailIds[i] = 0;
            n++;
        }
    }
    for (i = 0; i < 2; i++) {
        if (g->savePartyId[i] < -1 || g->savePartyId[i] > PARTY_MEMBER_MS_MOWZ_FOLLOWER) {
            g->savePartyId[i] = PARTY_MEMBER_NONE;
            n++;
        }
    }
    for (i = 0; i < 5; i++) {
        if (!itemOk(shop->bargainBadges[i])) {
            shop->bargainBadges[i] = 0;
            n++;
        }
    }
    if (shop->bargainNum < 0 || shop->bargainNum > 5) {
        shop->bargainNum = 0;
        n++;
    }
    if (memchr(g->beroEnterName, '\0', sizeof(g->beroEnterName)) == NULL) {
        g->beroEnterName[sizeof(g->beroEnterName) - 1] = '\0';
        n++;
    }
    n += mendName(p->yoshiName, sizeof(p->yoshiName));
    n += mendName((char*)g->playerName, sizeof(g->playerName));
    for (i = 0; i < 3; i++) {
        if (!isfinite(*at[i])) {
            *at[i] = 0.0f;
            n++;
        }
    }
    return n;
}

int portCardSlotFromImage(const uint8_t* image, void* nativeSlot) {
    CardSaveSlot* s = (CardSaveSlot*)nativeSlot;
    PortDecodeCtx ctx;
    uint32_t ck1 = portBE32(image + GC_CK1), ck2 = portBE32(image + GC_CK2), gcSize = portBE32(image + GC_SIZE);
    int ok = gcSize == PORT_CARD_GC_DATA_SIZE && ck2 == ~ck1 && ck1 == byteSum(image, PORT_CARD_GC_DATA_SIZE);
    int i;

    memset(s, 0, sizeof(*s));
    s->data.flags = portBE16(image + GC_FLAGS);
    memcpy(s->data.pad_2, image + GC_PAD2, sizeof(s->data.pad_2));

    portDecodeBegin(&ctx, image, PORT_CARD_SLOT_SIZE, "card save");
    ctx.onError = noPanic;
    portDecodeInto(&ctx, &portBE_cardsave_GlobalWork, GC_GLOBAL, &s->data.global);
    portDecodeInto(&ctx, &portBE_cardsave_PouchData, GC_POUCH, &s->data.pouch);
    for (i = 0; i < 64; i++) {
        portDecodeInto(&ctx, &portBE_cardsave_NpcDeadInfo, GC_DEAD + i * GC_DEAD_SIZE, &s->data.deadInfo[i]);
    }
    portDecodeInto(&ctx, &portBE_cardsave_BadgeShopWork, GC_BADGE, &s->data.badgeShop);
    portDecodeEnd(&ctx);
    portDecodeArenaFree(&ctx.arena); /* flat types: nothing was allocated */
    if (ctx.failed) {
        ok = 0;
    }
    s->data.global.savePlayerPos.x = portBEF32(image + GC_GLOBAL + GC_GW_SAVEPOS + 0);
    s->data.global.savePlayerPos.y = portBEF32(image + GC_GLOBAL + GC_GW_SAVEPOS + 4);
    s->data.global.savePlayerPos.z = portBEF32(image + GC_GLOBAL + GC_GW_SAVEPOS + 8);
    for (i = 0; i < GC_PARLOR_SIZE / 4; i++) {
        uint32_t v = portBE32(image + GC_PARLOR + 4 * i);
        memcpy((uint8_t*)&s->data.parlor + 4 * i, &v, 4);
    }
    memcpy(&s->data.informant, image + GC_INFORMANT, GC_INFORMANT_SIZE);
    memcpy(s->data.pad_tail, image + GC_TAIL, sizeof(s->data.pad_tail));

    memcpy(s->version, image + GC_VERSION, sizeof(s->version));
    s->size = gcSize == PORT_CARD_GC_DATA_SIZE ? (int32_t)sizeof(s->data) : (int32_t)gcSize;
    if (ok && !(s->data.flags & (CARD_SAVE_FLAG_EMPTY | CARD_SAVE_FLAG_CORRUPT))) {
        const int mended = portCardSlotMend(s);
        if (mended < 0) {
            printf("[card] a save whose map has no name a map can have: not loaded\n");
            ok = 0;
        } else if (mended > 0) {
            printf("[card] a save with numbers no save of the game's has: %d put right\n", mended);
        }
        if (mended != 0) {
            fflush(stdout);
        }
    }
    if (ok) {
        s->checksum1 = byteSum((const uint8_t*)&s->data, sizeof(s->data));
        s->checksum2 = ~s->checksum1;
    } else {
        s->checksum1 = 0; /* fails dataCheck */
        s->checksum2 = 0;
    }
    return ok;
}

void portCardMetaToImage(const void* nativeMeta, uint8_t* image) {
    const uint8_t* m = (const uint8_t*)nativeMeta;
    int i;
    memcpy(image, m, PORT_CARD_META_SIZE);
    for (i = 0; i < 3; i++) {
        uint16_t v;
        memcpy(&v, m + GC_META_OPT + 2 * i, 2);
        portPutBE16(image + GC_META_OPT + 2 * i, v);
    }
    for (i = 0; i < 2; i++) {
        uint32_t v;
        memcpy(&v, m + GC_META_CK1 + 4 * i, 4);
        portPutBE32(image + GC_META_CK1 + 4 * i, v);
    }
}

void portCardMetaFromImage(const uint8_t* image, void* nativeMeta) {
    uint8_t* m = (uint8_t*)nativeMeta;
    int i;
    memcpy(m, image, PORT_CARD_META_SIZE);
    for (i = 0; i < 3; i++) {
        uint16_t v = portBE16(image + GC_META_OPT + 2 * i);
        memcpy(m + GC_META_OPT + 2 * i, &v, 2);
    }
    for (i = 0; i < 2; i++) {
        uint32_t v = portBE32(image + GC_META_CK1 + 4 * i);
        memcpy(m + GC_META_CK1 + 4 * i, &v, 4);
    }
}

/* ------------------------------------------------------------ cardmgr glue */
/* One CARD operation is in flight at a time (cardmgr's busy flag), so one
 * staging buffer per direction is enough. 32-byte aligned for CARD DMA. */
static uint8_t sWriteImage[PORT_CARD_SLOT_SIZE] __attribute__((aligned(32)));
static uint8_t sReadImage[PORT_CARD_SLOT_SIZE] __attribute__((aligned(32)));
static void* sReadDst;
static int32_t sReadLen, sReadOff;

static int isSlot(int32_t length, int32_t offset) {
    return length == (int32_t)PORT_CARD_SLOT_SIZE && offset >= (int32_t)PORT_CARD_META_SIZE &&
           (offset - (int32_t)PORT_CARD_META_SIZE) % (int32_t)PORT_CARD_SLOT_SIZE == 0;
}

static int isMeta(int32_t length, int32_t offset) {
    return offset == 0 && length == (int32_t)PORT_CARD_META_SIZE;
}

void (*gPortCardWillWrite)(void);

/* ------------------------------------------------- Paper Cut's slot block */
_Static_assert(PORT_CARD_EXTRA_AT >= PORT_CARD_GC_DATA_SIZE && PORT_CARD_EXTRA_AT + PORT_CARD_EXTRA_SIZE <= GC_VERSION,
               "the block sits between the GameCube data and the slot's trailer");
static char sExtra[4][PORT_CARD_EXTRA_SIZE];
static int sExtraKeep[4]; /* (2: Continue's) */
void (*gPortCardExtraForSave)(int slot, const char* old, int copy, char* out, int cap);
void (*gPortCardExtraApply)(int slot, const char* text);
void (*gPortCardExtraPlaying)(int slot, const char* text);
void (*gPortCardExtraContinue)(int slot, const char* text);
void (*gPortCardSlotWritten)(int slot, const uint8_t* image);
void (*gPortCardSlotSaved)(int slot, const uint8_t* image);
int (*gPortCardKeepGame)(int slot, const uint8_t* image);

static int slotIndex(int32_t offset) {
    return (int)(((offset - (int32_t)PORT_CARD_META_SIZE) / (int32_t)PORT_CARD_SLOT_SIZE) & 7);
}

const char* portCardSlotExtra(int slot) {
    return slot >= 0 && slot < 4 ? sExtra[slot] : "";
}

int portCardSlotId(int slot, char* out, int size) {
    return portCardBlockId(portCardSlotExtra(slot), out, size);
}

int portCardBlockId(const char* block, char* out, int size) {
    const char* at = block != NULL ? strstr(block, "\nid=") : NULL;
    int n = 0;
    if (size <= 0) {
        return 0;
    }
    if (at != NULL) {
        for (at += 4; at[n] != '\0' && at[n] != '\n' && at[n] != '\r' && n < size - 1; n++) {
            out[n] = at[n];
        }
    }
    out[n] = '\0';
    return n;
}

void portCardSlotExtraSet(int slot, const char* text) {
    if (slot < 0 || slot >= 4) {
        return;
    }
    if (text == NULL) {
        text = "";
    }
    strncpy(sExtra[slot], text, PORT_CARD_EXTRA_SIZE - 1);
    sExtra[slot][PORT_CARD_EXTRA_SIZE - 1] = '\0';
}

const char* portCardImageExtra(const uint8_t* image) {
    static char text[PORT_CARD_EXTRA_SIZE];
    const char* at = (const char*)image + PORT_CARD_EXTRA_AT;
    if (memcmp(at, PORT_CARD_EXTRA_MAGIC, sizeof(PORT_CARD_EXTRA_MAGIC) - 1) != 0) {
        return NULL;
    }
    memcpy(text, at, PORT_CARD_EXTRA_SIZE - 1);
    text[PORT_CARD_EXTRA_SIZE - 1] = '\0';
    return text;
}

void (*gPortCardPlanSave)(char* block, int cap, const char* old, int copy, int from);
void (*gPortCardPlanLoaded)(const char* block);

void portCardExtraSave(int slot) {
    char out[PORT_CARD_EXTRA_SIZE];
    if (slot < 0 || slot >= 4 || gPortCardExtraForSave == NULL) {
        return;
    }
    out[0] = '\0';
    gPortCardExtraForSave(slot, sExtra[slot], 0, out, (int)sizeof(out));
    if (gPortCardPlanSave != NULL) {
        gPortCardPlanSave(out, (int)sizeof(out), sExtra[slot], 0, -1);
    }
    portCardSlotExtraSet(slot, out);
}

void (*gPortCardExtraSaved)(int slot);

void portCardExtraSaved(int slot) {
    if (gPortCardExtraSaved != NULL) {
        gPortCardExtraSaved(slot);
    }
}

void portCardExtraCopy(int from, int to) {
    char out[PORT_CARD_EXTRA_SIZE];
    if (from < 0 || from >= 4 || to < 0 || to >= 4) {
        return;
    }
    if (gPortCardExtraForSave == NULL) {
        portCardSlotExtraSet(to, sExtra[from]);
        return;
    }
    out[0] = '\0';
    gPortCardExtraForSave(to, sExtra[from], 1, out, (int)sizeof(out));
    if (gPortCardPlanSave != NULL) {
        gPortCardPlanSave(out, (int)sizeof(out), sExtra[from], 1, from != to ? from : -1); /* (the same: an image put in) */
    }
    portCardSlotExtraSet(to, out);
}

void portCardExtraErase(int slot) {
    portCardSlotExtraSet(slot, "");
}

void portCardExtraKeepNext(int slot) {
    if (slot >= 0 && slot < 4) {
        sExtraKeep[slot] = 1;
    }
}

void portCardExtraContinueNext(int slot) {
    if (slot >= 0 && slot < 4) {
        sExtraKeep[slot] = 2;
    }
}

void portCardExtraLoaded(int slot) {
    portApFileChanged(1); /* (the Archipelago client: another file from here; port/include/port/ap_native.h) */
    if (slot < 0 || slot >= 4) {
        return;
    }
    if (gPortCardPlanLoaded != NULL) {
        gPortCardPlanLoaded(sExtra[slot]); /* (before its world is made, or a start for its run) */
    }
    if (sExtraKeep[slot]) {
        const int keep = sExtraKeep[slot];
        sExtraKeep[slot] = 0;
        if (keep == 2 && gPortCardExtraContinue != NULL) {
            gPortCardExtraContinue(slot, sExtra[slot]);
        } else if (gPortCardExtraPlaying != NULL) {
            gPortCardExtraPlaying(slot, sExtra[slot]); /* (the settings as they are, the file known) */
        }
        return;
    }
    if (gPortCardExtraApply != NULL) {
        gPortCardExtraApply(slot, sExtra[slot]);
    }
}

/* a slot image's block, from what is kept for its slot (main and backup) */
static void putExtra(int index, uint8_t* image) {
    const char* text = sExtra[index & 3];
    const size_t n = strlen(text), magic = sizeof(PORT_CARD_EXTRA_MAGIC) - 1;
    uint8_t* at = image + PORT_CARD_EXTRA_AT;
    memset(at, 0, PORT_CARD_EXTRA_SIZE);
    if (n >= magic && memcmp(text, PORT_CARD_EXTRA_MAGIC, magic) == 0) {
        memcpy(at, text, n < PORT_CARD_EXTRA_SIZE - 1 ? n : PORT_CARD_EXTRA_SIZE - 1);
    }
}

void portCardImagePutExtra(int slot, uint8_t* image) {
    if (slot >= 0 && slot < 4 && image != NULL) {
        putExtra(slot, image);
    }
}

void portCardImageDropExtra(uint8_t* image) {
    if (image != NULL) {
        memset(image + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
    }
}

/* a slot just read into the game's card data (the copy the load chose, main
 * or backup): its block kept. The reads that only check a slot's two copies
 * (before a write, or for a load's choice) leave it: before a write, the
 * block cardWrite made for the new save waits there (portCardExtraSave). */
static int sReadIsCheck;

void portCardReadCheckOnly(int check) {
    sReadIsCheck = check;
}

static void takeExtra(int index, const uint8_t* image) {
    if (!sReadIsCheck) {
        portCardSlotExtraSet(index & 3, portCardImageExtra(image));
    }
}

/* a write of more than one part, each whole: the header and the main slots
 * from 0, or four slots (a card file's creation) */
static int wholeRegions(int32_t length, int32_t offset) {
    const int32_t meta = (int32_t)PORT_CARD_META_SIZE, slot = (int32_t)PORT_CARD_SLOT_SIZE;
    if (offset == 0) {
        return length > meta && length <= meta + 4 * slot && (length - meta) % slot == 0;
    }
    return offset >= meta && (offset - meta) % slot == 0 && length > slot && length <= 4 * slot && length % slot == 0;
}

void* portCardWriteImage(const void* native, int32_t length, int32_t offset) {
    if (gPortCardWillWrite != NULL) {
        gPortCardWillWrite();
    }
    if (isSlot(length, offset)) {
        const int index = slotIndex(offset);
        portCardSlotToImage(native, sWriteImage);
        putExtra(index, sWriteImage);
        if (index < 4 && gPortCardSlotWritten != NULL) {
            gPortCardSlotWritten(index, sWriteImage);
        }
        if (index < 4 && gPortCardSlotSaved != NULL) {
            gPortCardSlotSaved(index, sWriteImage);
        }
    } else if (isMeta(length, offset)) {
        portCardMetaToImage(native, sWriteImage);
    } else if (wholeRegions(length, offset)) {
        /* a new card file's header and four empty slots, then their backups
         * (create_main): each part as the GameCube lays it out */
        static uint8_t sCreateImage[PORT_CARD_META_SIZE + 4 * PORT_CARD_SLOT_SIZE] __attribute__((aligned(32)));
        const uint8_t* src = (const uint8_t*)native;
        int32_t at = 0;
        while (at < length) {
            if (offset + at == 0) {
                portCardMetaToImage(src, sCreateImage);
                at += (int32_t)PORT_CARD_META_SIZE;
            } else {
                portCardSlotToImage(src + at, sCreateImage + at);
                putExtra(slotIndex(offset + at), sCreateImage + at);
                at += (int32_t)PORT_CARD_SLOT_SIZE;
            }
        }
        return sCreateImage;
    } else if (length > 0 && length <= (int32_t)sizeof(sWriteImage)) {
        memcpy(sWriteImage, native, (size_t)length); /* not a known region: raw */
    } else {
        return (void*)native;
    }
    return sWriteImage;
}

void* portCardReadBegin(void* native, int32_t length, int32_t offset) {
    if (length <= 0 || length > (int32_t)sizeof(sReadImage)) {
        sReadDst = NULL;
        return native;
    }
    sReadDst = native;
    sReadLen = length;
    sReadOff = offset;
    return sReadImage;
}

void portCardReadEnd(int32_t result) {
    void* dst = sReadDst;
    sReadDst = NULL;
    if (!dst || result < 0) {
        return;
    }
    if (isSlot(sReadLen, sReadOff)) {
        portCardSlotFromImage(sReadImage, dst);
        takeExtra(slotIndex(sReadOff), sReadImage);
    } else if (isMeta(sReadLen, sReadOff)) {
        portCardMetaFromImage(sReadImage, dst);
    } else {
        memcpy(dst, sReadImage, (size_t)sReadLen);
    }
}
