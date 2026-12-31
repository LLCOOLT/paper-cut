/* rando_pool_files_test: whose partners wait to be found, file by file (rando_pool_pc.c, with the game's flags and the
 * gates of ap_native_game_pc.c played here): a classic run's finds are only those of a file begun in it; an ordinary
 * file played in that run, or a run's file played without it, locks nobody; Luigi's partners join by themselves only
 * once found. And what a Crystal Star's scene gives and says in an Archipelago seed that shuffles the stars
 * (portEvtRandoStarPlace), the client's side of a place played here. Run by CTest. */
#include "../../port/src/common/rando_pool_pc.c"

static u8 sFlags[8192];
static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
ItemData itemDataTable[PORT_ITEM_TABLE_SIZE];
static int sOpen, sGated, sJoined[PORT_MEMBER_COUNT], sBad;

BOOL swGet(s32 i) { return sFlags[i]; }
void swSet(s32 i) { sFlags[i] = 1; }
void swClear(s32 i) { sFlags[i] = 0; }
static u8 sWords[2048];
s32 swByteGet(s32 i) { return sWords[i]; }
void swByteSet(s32 i, s32 v) { sWords[i] = (u8)v; }
PouchData* pouchGetPtr(void) { return &sPouch; }
BOOL pouchGetItem(ItemType t) { (void)t; return 1; }
s32 pouchAddCoin(s32 n) { return n; }
s32 seqGetSeq(void) { return SEQ_GAME; }
BOOL seqCheckSeq(void) { return 0; }
EvtWord evtGetValue(EventEntry* e, EvtWord v) { (void)e; return v; }
static EvtWord sOut; /* (the star scene's answer) */
EvtWord evtSetValue(EventEntry* e, EvtWord v, EvtWord w) { (void)e; (void)v; return sOut = w; }
s32 psndSFXOn(const char* n) { (void)n; return 0; }
static int sApOn;
int portApNativeOn(void) { return sApOn; }
static int sSlot;
int portPcApOtherSlots(void) { return sSlot; }
static unsigned sApKey; /* the Archipelago slot kept in the file, and whether the player said it isn't its */
static int sApNo;
unsigned portApFileSlot(int* no) {
    if (no != NULL) {
        *no = sApKey != 0 && sApNo;
    }
    return sApKey;
}
int portOpenOn(void) { return sOpen; }
int portOpenApFile(void) { return 0; }
void portOpenRulesRead(PortOpenRules* r) { memset(r, 0, sizeof(*r)); }
int portOpenDazzleItem(int n) { (void)n; return 0; }
int portOpenFindPlaced(int rom) { (void)rom; return 0; }
int portOpenStarPlaceItem(int c) { (void)c; return 0; }
const char* portOpenText(const char* s) { return s; }
const char* portTr(const char* s) { return s; }
const char* portTrGame(const char* s) { return s; }
const char* portItemName(int i) { (void)i; return ""; }
const char* portItemNameText(int i) { return i == ITEM_SUPER_HAMMER ? "Super Hammer" : ""; }
const char* portPm64BadgeEnglish(int i) { (void)i; return NULL; }
const char* portPm64PartnerName(int i) { (void)i; return "PM64"; }
const char* portSpmPixlName(int i) { (void)i; return "Pixl"; }
const char* portSlFriendName(int i) { (void)i; return "friend"; }
void portTextFromGame(const char* in, char* out, size_t n) { snprintf(out, n, "%s", in); }
int portPm64Linked(void) { return 1; }
int portPm64PartnersActive(void) { return 1; }
void portPm64PartnerSetMet(int p) { (void)p; }
int portSpmLinked(void) { return 1; }
int portSpmPixlPartyOn(void) { return 1; }
int portSsLinked(void) { return 1; }
int portSsKerstiOn(void) { return 1; }
int portLuigiPartnersSetting(void) { return 1; }
int portReplayActive(void) { return 0; }
int portStateSyncCoopGuest(void) { return 0; }
void portSaveStateNotice(const char* t) { (void)t; }
int portMemberOfPm64(int i) { return PORT_MEMBER_PM64_FIRST + i - 1; }
int portMemberOfPixl(int i) { return PORT_MEMBER_PIXL_FIRST + i - 1; }
int portMemberOfLuigi(int i) { return PORT_MEMBER_LUIGI_FIRST + i - 1; }
int portMemberPm64(int m) { return m - PORT_MEMBER_PM64_FIRST + 1; }
int portMemberPixl(int m) { return m - PORT_MEMBER_PIXL_FIRST + 1; }
int portMemberEngine(int m) { (void)m; return 1; }
int portMemberEngineUsable(int e) { (void)e; return 1; }
int portMemberJoined(int m) { return sJoined[m]; }
int portMemberFileJoined(int m) { return sJoined[m]; }
void portMemberSetJoined(int m) { sJoined[m] = 1; }
int portMemberAvailable(int m) { (void)m; return 1; }
int portMemberWorn(int e) { (void)e; return 0; }
void portMemberWornGet(unsigned char* w) { memset(w, 0, 8); }
const char* portMemberName(int m) { (void)m; return ""; }
const char* portMemberGameName(int m) { (void)m; return ""; }

/* the gates: kind k's row i at 100 * k + i of a table of the file's own */
static u8 sRow[8][64];
void portPcApMarkFile(unsigned kinds) { sGated = (int)kinds; }
void portPcApUnlock(int k, int i) { sRow[k][i] = 1; }
int portPcApGated(int k) { return sGated >> k & 1; }
int portPcApUnlocked(int k, int i) { return sRow[k][i]; }
int portPcApLocked(int k, int i) { return !portRandoPoolIdle() && (sGated >> k & 1) && !sRow[k][i]; }
static int sLuigiJoined;
void portPcApLuigiFrame(void) {
    int f;
    for (f = 1; f <= 6; f++) {
        if (!portPcApLocked(PORT_PCAP_LUIGI, f) && !portRandoPoolLuigiWaits(f)) {
            sLuigiJoined |= 1 << f;
        }
    }
}

/* a place of the seed's, as the client keeps it (port/archipelago/ttyd_ap.cpp): its item, checked, and that the game
 * gives it there (asked for its item, apPlaceItem; not when there was no room), when the server's copy is passed over */
static struct {
    int item, room, checked, gamesOwn, gives, copied; /* (copied: the server gave it first; the place holds 0x71) */
    const char* whose;
} sPlace;
long long portApNativePlaceOf(int kind, int key) { return kind == PORT_AP_PLACE_STAR ? 100 + key : -1; }
int portApNativePlaceHolds(long long place) { return place > 0 ? sPlace.item : 0; }
int portApNativePlaceItem(long long place) {
    sPlace.gamesOwn = 1;
    return sPlace.copied ? PORT_AP_ROM_REMOTE : portApNativePlaceHolds(place);
}
int portApNativePlaceDone(long long place) { return place > 0 && sPlace.checked; }
int portApNativePlaceGive(long long place) {
    portApNativePlaceItem(place);
    sPlace.checked = 1;
    if (sPlace.copied || sPlace.item == PORT_AP_ROM_REMOTE || sPlace.room) {
        sPlace.gives++;
        return 1;
    }
    sPlace.gamesOwn = 0;
    return 2;
}
const char* portApPlaceRemoteName(long long place) {
    return portApNativePlaceItem(place) == PORT_AP_ROM_REMOTE ? sPlace.whose : NULL;
}
int portApProgressiveItem(int i) {
    return i == ITEM_SUPER_HAMMER && (sPlace.checked || sPlace.copied) ? ITEM_ULTRA_HAMMER : i;
}
int portApItemShown(int rom, char* name, int size) {
    const int i = portApProgressiveItem(rom);
    snprintf(name, (size_t)size, "%s", i == ITEM_L_EMBLEM ? "L Emblem" : i == ITEM_SUPER_HAMMER ? "Super Hammer"
                                       : i == ITEM_ULTRA_HAMMER ? "Ultra Hammer" : "");
    return 0;
}
void portTextForGame(const char* in, char* out, size_t n) { snprintf(out, n, "%s", in); }
static int passedOver(void) { /* givenInGame: the server's copy of this slot's own item is never given */
    return sPlace.checked && sPlace.gamesOwn && sPlace.item != PORT_AP_ROM_REMOTE;
}

/* the scene of chapter 3 (tou_03) played with that place: gave: 1 when it gives something else than its star */
static int sCopied; /* (the next scene's) */
static const char* scene(int item, int room, int checked, const char* whose, int* gave) {
    static EventEntry ev;
    static EvtWord args[2] = {3, 0};
    memset(&sPlace, 0, sizeof(sPlace));
    sPlace.copied = sCopied;
    sPlace.item = item;
    sPlace.room = room;
    sPlace.checked = checked;
    sPlace.whose = whose;
    ev.args = args;
    sOut = -1;
    portEvtRandoStarPlace(&ev, 1);
    *gave = (int)sOut;
    return portRandoPoolMsg("stg3_tou_475");
}
static int says(const char* text, const char* line) {
    char all[600];
    snprintf(all, sizeof(all), "<system>\n%s\n<k>", line);
    if (text != NULL && strcmp(text, all) == 0) {
        return 1;
    }
    printf("      \"%s\", not \"%s\"\n", text != NULL ? text : "(the disc's line)", all);
    return 0;
}

static void starScenes(void);
static void dazzle(void);

static void fresh(void) {
    memset(sFlags, 0, sizeof(sFlags));
    memset(sWords, 0, sizeof(sWords));
    memset(sRow, 0, sizeof(sRow));
    memset(sJoined, 0, sizeof(sJoined));
    sGated = 0;
    sLuigiJoined = 0;
}
static void want(int ok, const char* what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    sBad += !ok;
}
static int locked(void) { /* how many of the 27 and Kersti */
    int item, i, n = portRandoPoolKerstiLocked();
    for (item = PORT_FIND_PARTNER_MIN; item < PORT_FIND_KERSTI; item++) {
        const unsigned kind = kindOf(item, &i);
        n += portPcApLocked(pcapOf(kind), i);
    }
    return n;
}

int main(void) {
    const unsigned all = PORT_FINDS_PM64 | PORT_FINDS_PIXLS | PORT_FINDS_LUIGI | PORT_FINDS_KERSTI;
    const unsigned everyone = (1u << PORT_FIND_PARTNERS) - 1;
    /* a file of the run */
    portRandoPoolRun(all, everyone, 0, 0x1234);
    fresh();
    portRandoPoolNewFile();
    portRandoPoolFrame();
    want(locked() == 28, "a file begun in the run: all 28 wait");
    want(sLuigiJoined == 0, "none of Luigi's joins before he is found");
    want(portRandoPoolGetItem(PORT_FIND_PIXL + 12) && portRandoPoolGetItem(PORT_FIND_LUIGI) &&
             portRandoPoolGetItem(PORT_FIND_KERSTI) && locked() == 25, "three found: 25 wait");
    portRandoPoolFrame();
    want(sLuigiJoined == 1 << 1, "the one of Luigi's found joins, nobody else");
    /* the same file with the randomizer off, then in another run, then in its own again */
    portRandoPoolRun(0, 0, 0, 0);
    portRandoPoolFrame();
    want(locked() == 0, "its run off: nobody locked");
    portMemberSetJoined(portMemberOfPm64(3));
    portRandoPoolFrame();
    portRandoPoolRun(all, everyone, 0, 0x4321);
    portRandoPoolFrame();
    want(locked() == 0 && portRandoPoolFinds() == 0, "in another run: nobody locked");
    portRandoPoolRun(all, everyone, 0, 0x1234);
    portRandoPoolFrame();
    want(locked() == 24, "in its own again: the rest wait, whoever joined meanwhile stays");
    /* an ordinary file (or one from another device) loaded in the run */
    fresh();
    portRandoPoolFrame();
    want(locked() == 0 && !swGet(FLAG_SET_UP) && !swGet(FLAG_KERSTI_GATE) && sGated == 0,
         "an ordinary file in the run: nobody locked, nothing written");
    want(portRandoPoolGetItem(PORT_FIND_PIXL) && sJoined[portMemberOfPixl(1)], "a partner it picks up still joins");
    /* a run with no place for Luigi's partners */
    portRandoPoolRun(PORT_FINDS_LUIGI, 0, 0, 7);
    fresh();
    portRandoPoolNewFile();
    portRandoPoolFrame();
    want(locked() == 0 && sLuigiJoined == 0, "none of Luigi's placed: free to be met, nobody joins by himself");
    /* the classic "PM64 partners" option by itself (0.7.0's), as ttyd_ap.cpp's pm64Frame marks a file with it */
#define PM64_FRAME() (portRandoPoolFrame(), portRandoPoolPm64Gates() ? portPcApMarkFile(portRandoPoolKinds()) : (void)0)
    portRandoPoolRun(0, 0, 1, 0x55);
    fresh();
    portRandoPoolNewFile();
    PM64_FRAME();
    want(locked() == 8, "PM64 partners, a file begun in the run: all 8 wait");
    portPcApUnlock(PORT_PCAP_PM64, 2);
    PM64_FRAME();
    want(locked() == 7, "one found: 7 wait");
    portRandoPoolRun(0, 0, 0, 0);
    PM64_FRAME();
    want(locked() == 0, "marked, the randomizer off: nobody locked");
    portRandoPoolRun(0, 0, 1, 0x66);
    PM64_FRAME();
    want(locked() == 0 && !portRandoPoolPm64Gates(), "marked, in another run: nobody locked");
    portRandoPoolRun(0, 0, 1, 0x55);
    PM64_FRAME();
    want(locked() == 7, "marked, in its own run again: 7 wait");
    fresh();
    PM64_FRAME();
    want(locked() == 0 && sGated == 0, "an ordinary file in the run: nobody locked, nothing written");
    fresh();
    sGated = 1 << PORT_PCAP_PM64; /* (as 0.7.0 left it) */
    portPcApUnlock(PORT_PCAP_PM64, 5);
    PM64_FRAME();
    want(locked() == 7 && portRandoPoolPm64Gates(), "locked by 0.7.0, the randomizer on: left as it is");
    portRandoPoolRun(0, 0, 0, 0x77);
    PM64_FRAME();
    want(locked() == 7, "locked by 0.7.0, a run without the option on: left as it is");
    portRandoPoolRun(0, 0, 0, 0);
    PM64_FRAME();
    want(locked() == 0, "locked by 0.7.0, the randomizer off: they come along");
    sSlot = 1;
    want(locked() == 7, "an Archipelago slot's file: its gates hold with the randomizer off");
    sSlot = 0;
    /* an Archipelago slot's own file with the classic option on: never gated by the run */
    portRandoPoolRun(0, 0, 1, 0x55);
    fresh();
    portRandoPoolNewFile();
    sApKey = 0x1234567;
    PM64_FRAME();
    want(locked() == 0 && sGated == 0 && !portRandoPoolPm64Gates(), "an Archipelago slot's own file in the run: nobody locked, nothing written");
    sApNo = 1;
    PM64_FRAME();
    want(locked() == 8 && portRandoPoolPm64Gates(), "the player said it isn't that slot's: the run's, all 8 wait");
    sApNo = 0; /* (and then that it is) */
    PM64_FRAME();
    want(locked() == 0 && !portRandoPoolPm64Gates(), "begun in the run, the slot's since: nobody stays locked");
    portRandoPoolRun(all, everyone, 0, 0x55);
    want(portRandoPoolFinds() == 0, "the run's finds aren't in a slot's own file");
    sApKey = 0;
    starScenes();
    dazzle();
    printf(sBad ? "rando_pool_files_test: %d FAILED\n" : "rando_pool_files_test: ok\n", sBad);
    return sBad != 0;
}

static void starScenes(void) {
    static char longName[256], line[300];
    const char* text;
    int gave;
    sApOn = 1;
    text = scene(ITEM_L_EMBLEM, 1, 0, NULL, &gave);
    want(says(text, "You got L Emblem!") && gave == 1 && sPlace.gives == 1 && passedOver(),
         "the slot's own item: given and named, the server's copy passed over");
    text = scene(PORT_AP_ROM_REMOTE, 1, 0, "Luigi's Hookshot", &gave);
    want(says(text, "You got Luigi's Hookshot!") && gave == 1 && sPlace.gives == 1 && sPlace.checked,
         "another player's: checked, its name and whose");
    text = scene(ITEM_L_EMBLEM, 0, 0, NULL, &gave);
    want(says(text, "No room for L Emblem: it comes once there's room.") && gave == 1 && !passedOver(),
         "no room: said so, the server's copy still comes");
    text = scene(ITEM_L_EMBLEM, 1, 1, NULL, &gave);
    want(says(text, "You got L Emblem!") && gave == 1 && sPlace.gives == 0, "checked before the scene: named, not given twice");
    want(!passedOver(), "checked before with no room for it: the server's copy still comes");
    text = scene(PORT_AP_ROM_REMOTE, 1, 1, "Luigi's Hookshot", &gave);
    want(says(text, "You got Luigi's Hookshot!") && gave == 1 && sPlace.gives == 0, "another player's, checked before: named");
    text = scene(PORT_AP_ROM_TEN_COINS, 1, 0, NULL, &gave);
    want(says(text, "You got 10 Coins!") && sPlace.gives == 1, "10 Coins, which have no name of the game's");
    text = scene(ITEM_SUPER_HAMMER, 1, 0, NULL, &gave);
    want(says(text, "You got Super Hammer!"), "a progressive hammer: the tier it gives");
    text = scene(ITEM_SUPER_HAMMER, 1, 1, NULL, &gave);
    want(says(text, "You got Super Hammer!"), "a progressive hammer that came before: not the next tier");
    sCopied = 1; /* (an older save loaded: the server gave this slot's own item before the scene) */
    text = scene(ITEM_SUPER_HAMMER, 1, 0, NULL, &gave);
    want(says(text, "You already have Super Hammer.") && gave == 1 && sPlace.checked,
         "had from the server: said so, by the tier that came, and checked");
    text = scene(ITEM_GOLD_STAR, 1, 0, NULL, &gave);
    want(text == NULL && gave == 0, "its own star had from the server: the game's scene and line");
    sCopied = 0;
    memset(longName, 'm', sizeof(longName) - 1);
    snprintf(line, sizeof(line), "You got %s!", longName);
    text = scene(PORT_AP_ROM_REMOTE, 1, 0, longName, &gave);
    want(says(text, line), "the longest name another world's item can have: whole, the key wait after it");
    text = scene(ITEM_GOLD_STAR, 1, 0, NULL, &gave);
    want(text == NULL && gave == 0 && sPlace.gives == 0 && !passedOver(), "the chapter's own star there: the game's scene and line");
    text = scene(ITEM_GOLD_STAR, 1, 1, NULL, &gave);
    want(text == NULL && gave == 0, "its own star, checked before: the game's scene and line");
    sApOn = 0;
    text = scene(ITEM_L_EMBLEM, 1, 0, NULL, &gave);
    want(text == NULL && gave == 0 && sPlace.gives == 0, "no Archipelago session: the game's scene and line");
}

/* the randomizer's Dazzle (GitHub #163): all of the rewards at once, in any order */
static void dazzle(void) {
    static short items[15];
    int i, item, price, sum = 0;
    for (i = 0; i < 15; i++) {
        items[i] = (short)(300 + i);
    }
    items[9] = items[4]; /* (a badge there twice, for 4 and for 7) */
    portRandoPoolRun(PORT_FINDS_PIT, 0, 0, 0x99);
    portRandoPoolRunDazzle(items);
    fresh();
    portRandoPoolNewFile();
    for (i = 0; portRandoDazzleRow(i, &item, &price) >= 0; i++) {
        sum += price;
        sBad += item != items[i];
    }
    want(i == 15 && portRandoDazzleLeft() == 15 && sum == 100, "Dazzle: fifteen at once, 100 Star Pieces in all");
    want(portRandoDazzleTake(items[14]) && portRandoDazzleLeft() == 14 && portRandoDazzleTaken(14) &&
             !portRandoDazzleTaken(0) && swByteGet(1726) == 1, "the last one first: only it is gone");
    portRandoDazzlePick(9);
    want(portRandoDazzleTake(items[9]) && portRandoDazzleTaken(9) && !portRandoDazzleTaken(4),
         "one there twice: the row picked is the one taken");
    want(portRandoDazzleTake(items[4]) && portRandoDazzleTaken(4) && !portRandoDazzleTake(items[4]) &&
             swByteGet(1726) == 3, "then the other, and no third");
    want(!portRandoDazzleTake(999) && portRandoDazzleLeft() == 12, "an item that isn't his: nothing taken");
    fresh();
    portRandoPoolNewFile();
    swByteSet(1726, 3); /* (as 0.7.1 left it) */
    want(portRandoDazzleLeft() == 12 && portRandoDazzleRow(0, &item, &price) == 3 && item == items[3] && price == 4,
         "a file from 0.7.1 with three taken: the other twelve");
    want(portRandoDazzleTake(items[10]) && portRandoDazzleTaken(2) && portRandoDazzleTaken(10) &&
             !portRandoDazzleTaken(3) && swByteGet(1726) == 4, "it goes on from there in any order");
    swByteSet(1726, 5); /* (0.7.1 again, one more taken) */
    want(portRandoDazzleLeft() == 10, "played in 0.7.1 again: what it gave stays given");
    portRandoPoolRunDazzle(NULL);
    portRandoPoolRun(0, 0, 0, 0);
    fresh();
    want(portRandoDazzleLeft() == 0 && !portRandoDazzleTake(300), "the randomizer off: his own shop");
}
