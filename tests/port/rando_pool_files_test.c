/* rando_pool_files_test: whose partners wait to be found, file by file (rando_pool_pc.c, with the game's flags and the
 * gates of ap_native_game_pc.c played here): a classic run's finds are only those of a file begun in it; an ordinary
 * file played in that run, or a run's file played without it, locks nobody; Luigi's partners join by themselves only
 * once found. Run by CTest. */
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
PouchData* pouchGetPtr(void) { return &sPouch; }
BOOL pouchGetItem(ItemType t) { (void)t; return 1; }
s32 pouchAddCoin(s32 n) { return n; }
s32 seqGetSeq(void) { return SEQ_GAME; }
BOOL seqCheckSeq(void) { return 0; }
EvtWord evtGetValue(EventEntry* e, EvtWord v) { (void)e; return v; }
EvtWord evtSetValue(EventEntry* e, EvtWord v, EvtWord w) { (void)e; (void)v; return w; }
s32 psndSFXOn(const char* n) { (void)n; return 0; }
int portApNativeOn(void) { return 0; }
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
const char* portItemNameText(int i) { (void)i; return ""; }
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

static void fresh(void) {
    memset(sFlags, 0, sizeof(sFlags));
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
    printf(sBad ? "rando_pool_files_test: %d FAILED\n" : "rando_pool_files_test: ok\n", sBad);
    return sBad != 0;
}
