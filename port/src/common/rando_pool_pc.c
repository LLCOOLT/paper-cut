/* The randomizer's more finds, the game's side (port/include/port/rando_pool.h): the partners of the linked games and
 * of Luigi found as items, Kersti, and the Crystal Stars found anywhere. What was found is kept in the flags a Paper
 * Cut Archipelago slot gates its partners by (ap_native.h's portPcApLocked), so every place that asks whether a
 * partner is with Mario already asks it; the seed and what it shuffles are the open world's stamp's. */
#include "port/ui_kit.h" /* PORT_SFX_REFUSED */
#include "port/rando_pool.h"
#include "port/ap_native.h"
#include "port/battlex.h"
#include "port/item_wheel.h"
#include "port/members.h"
#include "port/open_world.h"
#include "port/pixl.h"
#include "port/pm64.h"
#include "port/pm64_media.h"
#include "port/replay.h"
#include "port/save_words.h"
#include "port/savestate.h"
#include "port/spm.h"
#include "port/ss_kersti.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "port/superluigi.h"
#include "port/tr.h"
#include "data/item_data.h"
#include "driver/msgdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "icon_ids.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include "pmario_sound.h"
#include <stdio.h>
#include <string.h>

#define FLAG_FIND(bit) (PORT_GSWF_RANDO_FINDS_FIRST + (bit))
#define FLAG_KERSTI_GATE (PORT_GSWF_RANDO_FINDS_FIRST + 18)
#define FLAG_KERSTI_FOUND (PORT_GSWF_RANDO_FINDS_FIRST + 19)
#define FLAG_SET_UP (PORT_GSWF_RANDO_FINDS_FIRST + 20)
_Static_assert(PORT_GSWF_RANDO_FINDS_FIRST + 20 <= PORT_GSWF_RANDO_FINDS_LAST, "rando_pool: its flags");
#define FLAG_BEGUN PORT_GSWF_RANDO_RUN_FIRST
#define FLAG_MARK (PORT_GSWF_RANDO_RUN_FIRST + 1) /* + bit 0..15 */
#define FLAG_LUIGI_FOUND(f) (PORT_GSWF_RANDO_RUN_FIRST + 17 + (f) - 1)
_Static_assert(PORT_GSWF_RANDO_RUN_FIRST + 17 + 5 <= PORT_GSWF_RANDO_RUN_LAST, "rando_pool: the run's flags");
_Static_assert(PORT_ICON_FIND_BASE + PORT_FIND_PARTNERS <= 0x7A00, "rando_pool: its icons");

/* the classic randomizer's run (portRandoPoolRun) */
static unsigned sRunFinds, sRunPlaced, sRunMark;
static int sRunPm64Gate;

void portRandoPoolRun(unsigned finds, unsigned placed, int pm64Gate, unsigned mark) {
    sRunFinds = finds;
    sRunMark = mark & 0xFFFFu;
    sRunPlaced = placed;
    sRunPm64Gate = pm64Gate;
}

static unsigned fileMark(void) {
    unsigned v = 0;
    int i;
    for (i = 0; i < 16; i++) {
        v |= swGet(FLAG_MARK + i) ? 1u << i : 0u;
    }
    return v;
}

/* the file in play was begun in this start's classic run */
static int runsFile(void) {
    return (sRunFinds != 0 || sRunPm64Gate) && swGet(FLAG_BEGUN) && fileMark() == sRunMark;
}

/* a file 0.7.0's classic "PM64 partners" locked them on: no mark says which run's it is */
static int oldPm64File(void) {
    return !swGet(FLAG_BEGUN) && !swGet(FLAG_SET_UP) && !portOpenOn() && portPcApGated(PORT_PCAP_PM64) &&
           !portPcApOtherSlots();
}

/* an Archipelago slot's own file (ap_native.h portApFileSlot): what waits on it is the slot's, never a classic run's */
static int slotsOwnFile(void) {
    int no = 0;
    return portApFileSlot(&no) != 0 && !no;
}

int portRandoPoolPm64Gates(void) {
    return gp != NULL && sRunPm64Gate && !portOpenOn() && !slotsOwnFile() && (runsFile() || oldPm64File());
}

void portRandoPoolNewFile(void) {
    int i;
    if (gp == NULL) {
        return;
    }
    for (i = PORT_GSWF_RANDO_FINDS_FIRST; i <= PORT_GSWF_RANDO_FINDS_LAST; i++) {
        swClear(i);
    }
    for (i = PORT_GSWF_RANDO_RUN_FIRST; i <= PORT_GSWF_RANDO_RUN_LAST; i++) {
        swClear(i);
    }
    if (sRunFinds == 0 && !sRunPm64Gate) {
        return;
    }
    swSet(FLAG_BEGUN);
    for (i = 0; i < 16; i++) {
        if (sRunMark & (1u << i)) {
            swSet(FLAG_MARK + i);
        }
    }
    printf("[randopool] a new file of this run (mark %04X, finds 0x%X)\n", sRunMark, sRunFinds);
    fflush(stdout);
}

int portRandoPoolIdle(void) {
    if (gp == NULL) {
        return 0;
    }
    if (slotsOwnFile() && !portPcApOtherSlots() && swGet(FLAG_BEGUN)) {
        return 1; /* (begun in a classic run, a slot's since: nobody the run locked stays locked) */
    }
    if (portOpenOn()) {
        return 0;
    }
    if (swGet(FLAG_BEGUN) || swGet(FLAG_SET_UP)) {
        return !portPcApOtherSlots() && !runsFile();
    }
    return sRunMark == 0 && oldPm64File(); /* (with a classic run on, it is left as it is) */
}

static short sRunDazzle[15];

void portRandoPoolRunDazzle(const short items[15]) {
    if (items != NULL) {
        memcpy(sRunDazzle, items, sizeof(sRunDazzle));
    } else {
        memset(sRunDazzle, 0, sizeof(sRunDazzle));
    }
}

/* a partner's item: its kind (a PORT_FINDS_ bit) and number there from 1; 0 none */
static unsigned kindOf(int item, int* index) {
    static const struct {
        int first, count;
        unsigned kind;
    } kKinds[] = {{PORT_FIND_PM64, 8, PORT_FINDS_PM64},
                  {PORT_FIND_PIXL, 13, PORT_FINDS_PIXLS},
                  {PORT_FIND_LUIGI, 6, PORT_FINDS_LUIGI},
                  {PORT_FIND_KERSTI, 1, PORT_FINDS_KERSTI}};
    size_t i;
    for (i = 0; i < sizeof(kKinds) / sizeof(kKinds[0]); i++) {
        if (item >= kKinds[i].first && item < kKinds[i].first + kKinds[i].count) {
            *index = item - kKinds[i].first + 1;
            return kKinds[i].kind;
        }
    }
    *index = 0;
    return 0;
}

static int pcapOf(unsigned kind) {
    return kind == PORT_FINDS_PM64 ? PORT_PCAP_PM64 : kind == PORT_FINDS_PIXLS ? PORT_PCAP_PIXL : PORT_PCAP_LUIGI;
}

unsigned portRandoPoolFinds(void) {
    PortOpenRules rules;
    if (gp == NULL || portApNativeOn() || portPcApOtherSlots() || slotsOwnFile()) {
        return 0;
    }
    if (portOpenOn()) {
        if (portOpenApFile()) {
            return 0;
        }
        portOpenRulesRead(&rules);
        return rules.finds;
    }
    return runsFile() ? sRunFinds : 0;
}

unsigned portRandoPoolWorldFinds(void) {
    return gp == NULL || portApNativeOn() || portPcApOtherSlots() ? 0 : portOpenOn() ? portRandoPoolFinds() : sRunFinds;
}

unsigned portRandoPoolKinds(void) {
    const unsigned finds = portRandoPoolFinds();
    unsigned kinds = sRunPm64Gate && !portOpenOn() ? 1u << PORT_PCAP_PM64 : 0u;
    kinds |= finds & PORT_FINDS_PM64 ? 1u << PORT_PCAP_PM64 : 0u;
    kinds |= finds & PORT_FINDS_PIXLS ? 1u << PORT_PCAP_PIXL : 0u;
    kinds |= finds & PORT_FINDS_LUIGI ? 1u << PORT_PCAP_LUIGI : 0u;
    return kinds;
}

int portRandoPoolDazzle(int n) {
    if (n < 0 || n >= 15 || !(portRandoPoolWorldFinds() & PORT_FINDS_PIT)) {
        return 0;
    }
    return portOpenOn() ? portOpenDazzleItem(n) : sRunDazzle[n];
}

int portRandoPoolStars(void) {
    return gp != NULL && portOpenOn() && !portOpenApFile() && swGet(FLAG_FIND(0)) ? 1 : 0;
}

int portRandoPoolMember(int item) {
    int i;
    switch (kindOf(item, &i)) {
        case PORT_FINDS_PM64: return portMemberOfPm64(i);
        case PORT_FINDS_PIXLS: return portMemberOfPixl(i);
        case PORT_FINDS_LUIGI: return portMemberOfLuigi(i);
        default: return PORT_MEMBER_NONE;
    }
}

/* the file remembers its finds itself (the open world's stamp; a classic run's written by setUp), so a partner found
   stays with the file whatever the settings say later */
int portRandoPoolFree(int m) {
    int bit;
    if (gp == NULL || pouchGetPtr() == NULL || m < PORT_MEMBER_PM64_FIRST || m >= PORT_MEMBER_LUIGI_FIRST) {
        return 0;
    }
    bit = m < PORT_MEMBER_PIXL_FIRST ? 6 : 7;
    return swGet(FLAG_SET_UP) && swGet(FLAG_FIND(bit)) && portMemberFileJoined(m) &&
           !(pouchGetPtr()->partyData[portMemberEngine(m)].flags & POUCH_PARTY_FLAG_AWAY) &&
           portPcApUnlocked(bit == 6 ? PORT_PCAP_PM64 : PORT_PCAP_PIXL, bit == 6 ? portMemberPm64(m) : portMemberPixl(m));
}

int portRandoPoolCarried(int engine) {
    unsigned char worn[8];
    int v, m;
    if (gp == NULL || engine < 1 || engine > 7 || portMemberEngineUsable(engine)) {
        return 0;
    }
    portMemberWornGet(worn);
    v = worn[engine - 1];
    m = v >= 1 && v <= 8 ? portMemberOfPm64(v) : v >= 9 && v <= 8 + PORT_SPM_PIXLS ? portMemberOfPixl(v - 8) : 0;
    return m > 0 && portMemberEngine(m) == engine && portMemberAvailable(m); /* (there without his place's partner) */
}

int portRandoPoolHeldMove(const PartyEntry* party) {
    if (party == NULL || (party->flags & PARTY_FLAG_IS_EVT_USE) || !portRandoPoolCarried(party->currentMemberId)) {
        return 0;
    }
    psndSFXOn(PORT_SFX_REFUSED);
    printf("[randopool] %s's field move held: partner %d hasn't joined\n",
           portMemberName(portMemberWorn(party->currentMemberId)), (int)party->currentMemberId);
    fflush(stdout);
    return 1;
}

unsigned portRandoPoolHeld(void) {
    unsigned mask = 0;
    int item, i;
    if (gp == NULL || !swGet(FLAG_SET_UP)) {
        return 0;
    }
    for (item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_PARTNER_END; item++) {
        const unsigned kind = kindOf(item, &i);
        if (kind == PORT_FINDS_KERSTI ? swGet(FLAG_KERSTI_FOUND) : kind != 0 && portPcApUnlocked(pcapOf(kind), i)) {
            mask |= 1u << (item - PORT_FIND_PARTNER_MIN);
        }
    }
    return mask;
}

int portRandoPoolKerstiLocked(void) {
    return gp != NULL && swGet(FLAG_KERSTI_GATE) && !swGet(FLAG_KERSTI_FOUND) && !portRandoPoolIdle();
}

/* --- the file's first look --- */

static int placed(int item) {
    return portOpenOn() ? portOpenFindPlaced(item) : (int)((sRunPlaced >> (item - PORT_FIND_PARTNER_MIN)) & 1u);
}

static void setUp(unsigned finds) {
    int item, i, waiting = 0;
    if (!portOpenOn()) {
        for (i = 0; i < 10; i++) {
            if (finds & (1u << i)) {
                swSet(FLAG_FIND(i));
            }
        }
    }
    if ((finds & PORT_FINDS_KERSTI) && placed(PORT_FIND_KERSTI)) {
        swSet(FLAG_KERSTI_GATE);
        waiting++;
    }
    for (item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_KERSTI; item++) {
        const unsigned kind = kindOf(item, &i);
        if (!(finds & kind)) {
            continue;
        }
        /* one the seed had no place for comes the usual way; one with Mario already stays */
        if (!placed(item) || portMemberFileJoined(portRandoPoolMember(item))) {
            portPcApUnlock(pcapOf(kind), i);
        } else {
            waiting++;
        }
    }
    swSet(FLAG_SET_UP);
    printf("[randopool] this file's finds 0x%X: %d partners wait to be found\n", finds, waiting);
    fflush(stdout);
}

int portRandoPoolLuigiWaits(int friendId) {
    return gp != NULL && swGet(FLAG_SET_UP) && !portPcApOtherSlots() && friendId >= 1 && friendId <= 6 &&
           !swGet(FLAG_LUIGI_FOUND(friendId));
}

/* whoever joined while the file's run was off stays when it is on again */
static void idleFrame(void) {
    int item, i;
    for (item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_KERSTI; item++) {
        const unsigned kind = kindOf(item, &i);
        if (!portPcApUnlocked(pcapOf(kind), i) && portMemberFileJoined(portRandoPoolMember(item))) {
            portPcApUnlock(pcapOf(kind), i);
        }
    }
}

void portRandoPoolFrame(void) {
    const unsigned finds = portRandoPoolFinds();
    if (seqGetSeq() == SEQ_GAME && !seqCheckSeq() && !portStateSyncCoopGuest() && portRandoPoolIdle()) {
        idleFrame();
    }
    if (finds == 0 || seqGetSeq() != SEQ_GAME || seqCheckSeq() || portReplayActive() || portStateSyncCoopGuest()) {
        return;
    }
    if (finds & (PORT_FINDS_PM64 | PORT_FINDS_PIXLS | PORT_FINDS_LUIGI)) {
        portPcApMarkFile(portRandoPoolKinds());
    }
    if (!swGet(FLAG_SET_UP)) {
        setUp(finds);
    }
    if (finds & PORT_FINDS_LUIGI) {
        portPcApLuigiFrame();
    }
}

/* --- the partners as items --- */

/* the name in the game's encoding */
static const char* partnerName(int item) {
    int i;
    const char* name = "";
    switch (kindOf(item, &i)) {
        case PORT_FINDS_PM64:
            name = portPm64PartnerName(i);
            return name != NULL && name[0] != '\0' ? name : portTrGame("Paper Mario 64 partner");
        case PORT_FINDS_PIXLS: return portSpmPixlName(i);
        case PORT_FINDS_LUIGI: return portTrGame(portSlFriendName(i));
        case PORT_FINDS_KERSTI: return portTrGame("Kersti");
        default: return name;
    }
}

/* the game a partner needs that isn't linked here, or NULL */
static const char* gameMissing(unsigned kind) {
    return kind == PORT_FINDS_PM64 && portPm64Linked() == PM64_NONE   ? "Paper Mario 64"
           : kind == PORT_FINDS_PIXLS && !portSpmLinked()             ? "Super Paper Mario"
           : kind == PORT_FINDS_KERSTI && !portSsLinked()             ? "Paper Mario: Sticker Star"
                                                                      : NULL;
}

static int kindOn(unsigned kind) {
    return kind == PORT_FINDS_PM64     ? portPm64PartnersActive()
           : kind == PORT_FINDS_PIXLS  ? portSpmPixlPartyOn()
           : kind == PORT_FINDS_LUIGI  ? portLuigiPartnersSetting() > 0
                                       : portSsKerstiOn();
}

int portRandoPoolGetItem(int item) {
    int i;
    const unsigned kind = kindOf(item, &i);
    const char* game;
    char name[64], text[240];
    if (kind == 0 || gp == NULL) {
        return 0;
    }
    portTextFromGame(partnerName(item), name, sizeof(name));
    if (kind == PORT_FINDS_KERSTI) {
        swSet(FLAG_KERSTI_FOUND);
    } else {
        portPcApUnlock(pcapOf(kind), i);
        if (kind == PORT_FINDS_LUIGI) {
            swSet(FLAG_LUIGI_FOUND(i));
        }
        if (kind == PORT_FINDS_PM64) {
            portPm64PartnerSetMet(i);
        }
        if (kind != PORT_FINDS_LUIGI) {
            portMemberSetJoined(portRandoPoolMember(item)); /* (Luigi's: portPcApLuigiFrame, with his fanfare) */
        }
    }
    game = gameMissing(kind);
    if (game != NULL) {
        snprintf(text, sizeof(text), portOpenText("%s was found! They join once %s is linked."), name, game);
    } else if (!kindOn(kind)) {
        snprintf(text, sizeof(text), portOpenText("%s was found! They join once they're turned on in the settings."),
                 name);
    } else if (kind != PORT_FINDS_KERSTI && kind != PORT_FINDS_LUIGI &&
               !portMemberAvailable(portRandoPoolMember(item))) {
        char host[64];
        portTextFromGame(portMemberGameName(portMemberEngine(portRandoPoolMember(item))), host, sizeof(host));
        snprintf(text, sizeof(text), portOpenText("%s was found! They wait until %s is back."), name, host);
    } else {
        snprintf(text, sizeof(text), portOpenText("%s joins the party!"), name);
    }
    if (kind != PORT_FINDS_LUIGI || !kindOn(kind)) {
        portSaveStateNotice(text);
    }
    printf("[randopool] found item 0x%X: %s\n", item, text);
    fflush(stdout);
    return 1;
}

int portRandoPoolIconItem(unsigned iconId) {
    return iconId >= PORT_ICON_FIND_BASE && iconId < PORT_ICON_FIND_BASE + PORT_FIND_PARTNERS
               ? (int)(iconId - PORT_ICON_FIND_BASE) + PORT_FIND_PARTNER_MIN
               : 0;
}

unsigned portRandoPoolIconBin(unsigned iconId) {
    static const u16 kFace[8] = {0, ICON_155, ICON_156, ICON_157, ICON_158, ICON_15F, ICON_160, ICON_161};
    const int item = portRandoPoolIconItem(iconId);
    int i, m;
    const unsigned kind = kindOf(item, &i);
    if (item == 0) {
        return iconId;
    }
    m = portRandoPoolMember(item);
    if (kind == PORT_FINDS_KERSTI || gameMissing(kind) != NULL || m <= 0) {
        return itemDataTable[ITEM_MYSTERY].icon_id;
    }
    return kFace[portMemberEngine(m)];
}

static char sTags[PORT_FIND_PARTNERS][2][16];

void portRandoPoolItems(void) {
    int k;
    for (k = 0; k < PORT_FIND_PARTNERS; k++) {
        const int item = PORT_FIND_PARTNER_MIN + k;
        ItemData* d = &itemDataTable[item];
        snprintf(sTags[k][0], sizeof(sTags[k][0]), "pc_find_%03x", item);
        snprintf(sTags[k][1], sizeof(sTags[k][1]), "pc_findh_%03x", item);
        d->name = sTags[k][0];
        d->description = d->menu_description = sTags[k][1];
        d->icon_id = (u16)(PORT_ICON_FIND_BASE + k);
    }
}

const char* portRandoPoolLogName(int item) {
    int i;
    const char* name;
    if (kindOf(item, &i) != 0) {
        return partnerName(item);
    }
    name = portPm64BadgeEnglish(item);
    return name != NULL && name[0] != '\0' ? name : portItemName(item);
}

/* --- the Crystal Stars --- */

static int sStarItem; /* what the star scene now playing gave instead of its star */

/* a thing the scene hands over with no refusal: into the bag, else into storage */
static void giveSure(int item) {
    PouchData* pouch = pouchGetPtr();
    int i;
    if (pouchGetItem((ItemType)item)) {
        return;
    }
    for (i = 0; i < MAX_STORED_ITEMS; i++) {
        if (pouch->storedItems[i] == 0) {
            pouch->storedItems[i] = (s16)item;
            printf("[randopool] the bag is full: item %d goes into storage\n", item);
            fflush(stdout);
            return;
        }
    }
    pouchAddCoin(itemDataTable[item].sell_price);
}

int portEvtRandoStarPlace(EventEntry* event, int isFirstCall) {
    const int chapter = (int)evtGetValue(event, event->args[0]);
    int item = 0;
    (void)isFirstCall;
    sStarItem = 0;
    if (chapter >= 1 && chapter <= 7 && portRandoPoolStars()) {
        item = portOpenStarPlaceItem(chapter);
    }
    if (item != 0) {
        giveSure(item);
        sStarItem = item;
        printf("[randopool] chapter %d's Crystal Star place: item %d\n", chapter, item);
        fflush(stdout);
    }
    evtSetValue(event, event->args[1], item != 0);
    return EVT_RETURN_DONE;
}

const char* portRandoPoolMsg(const char* tag) {
    static char text[256];
    static const char* const kGot[7] = {"stg1_gon_33_18", "stg2_mri_e25_03", "stg3_tou_475", "stg4_jin_39",
                                        "stg5_dou_29_01", "stg6_pik_20", "stg7_aji_42_02"};
    unsigned item = 0;
    int i;
    if (strncmp(tag, "pc_find", 7) == 0) {
        const int help = tag[7] == 'h';
        const char* game;
        if (sscanf(tag + (help ? 9 : 8), "%x", &item) != 1) {
            return NULL;
        }
        if (!help) {
            return partnerName((int)item);
        }
        game = gameMissing(kindOf((int)item, &i));
        if (game == NULL) {
            return portTrGame("A partner who joins Mario's party.");
        }
        snprintf(text, sizeof(text), portTrGame("A partner from %s, who joins once it is linked."), game);
        return text;
    }
    for (i = 0; sStarItem != 0 && i < 7; i++) {
        if (strcmp(tag, kGot[i]) == 0 && portRandoPoolStars()) {
            char line[160];
            snprintf(line, sizeof(line), portTrGame("You got %s!"), portItemNameText(sStarItem));
            snprintf(text, sizeof(text), "<system>\n%s\n<k>", line);
            return text;
        }
    }
    return NULL;
}
