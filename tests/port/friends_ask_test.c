/* Native test: "is this friend with Mario now?" asked in every place that lists or picks one, for all 34 of them (the
 * game's seven, Paper Mario 64's, the Pixls, Luigi's), through the game's real files: the battle's Change Partner, the
 * field's partner wheel and player 1's card, the looks of a place, the Party tab, an item's targets, the Super Block's
 * list. Over many made-up files: with nothing lent every answer is the one 0.7.1 gave before one function answered for
 * all; and by the file alone, in a run continued on another file, in a run followed from another player's, with one
 * joined during it and after it, whoever a place lists can be picked there, comes, and nobody else can. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include "port/ap_native.h"
#include "port/gameplus.h"
#include "port/look_hp.h"
#include "port/members.h"
#include "port/platform.h"
#include "port/pm64.h"
#include "port/rando_pool.h"
#include "port/rank_blocks.h"
#include "port/save_words.h"
#include "port/spm.h"
#include "port/spm_bosses.h"
#include "port/superluigi.h"
#include "port/walkers.h"

int friendsBattleRows(int* kinds, int max);
int friendsPartyTab(int* members, int max);

/* --- the game played here --- */
static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
s16 _party_max_hp_table[9][4] = {
    {0, 0, 0, 0},      {10, 20, 30, 200}, {10, 15, 25, 200}, {10, 20, 30, 200}, {10, 20, 30, 200},
    {10, 20, 30, 200}, {10, 15, 25, 200}, {10, 15, 25, 200}, {0, 0, 0, 0},
};
/* what a player's game is set to and has linked, and its Archipelago slot */
typedef struct {
    int join64, met64, joinPixl, metPixl, bosses, on64, pixls, luigi, replay;
    unsigned char gate[3], found[3][14];
    int slots;
} Rest;
static Rest sRest;
static int sGuest;

void swSet(s32 no) { sGp.gswf[no / 32] |= 1u << (no % 32); }
void swClear(s32 no) { sGp.gswf[no / 32] &= ~(1u << (no % 32)); }
BOOL swGet(s32 no) { return (sGp.gswf[no / 32] >> (no % 32)) & 1; }
void swByteSet(s32 no, s32 v) { sGp.gsw[no] = (u8)v; }
s32 swByteGet(s32 no) { return sGp.gsw[no]; }
int swStoryPeek(void) { return sGp.gsw[0]; }
int portStoryReached(int s) { return sGp.gsw[0] >= s; }

PouchData* pouchGetPtr(void) { return &sPouch; }
void pouchRevisePartyParam(void) {
    int i, base;
    for (i = 1; i <= 7; i++) {
        PouchPartyData* d = &sPouch.partyData[i];
        base = _party_max_hp_table[i][d->HPLevel];
        portMemberHookMaxHp(i, &base);
        d->baseMaxHP = d->maximumHP = (s16)base;
        if (d->currentHP > d->maximumHP) {
            d->currentHP = d->maximumHP;
        }
    }
}
s32 pouchEquipCheckBadge(s32 id) { (void)id; return 0; }
void pouchSetPartyHP(s32 id, s32 hp) { sPouch.partyData[id].currentHP = hp; }
s32 pouchGetPartyHP(PartyId id) { return sPouch.partyData[id].currentHP; }
char* pouchGetYoshiName(void) { static char n[] = "Yoshi"; return n; }
s32 marioChkCtrl(void) { return 1; }
s32 marioChkKey(void) { return 1; }
s32 marioGetPartyId(void) { return -1; }
PartyId marioGetParty(void) { return 0; }
PartyEntry* partyGetPtr(s32 id) { (void)id; return NULL; }
BOOL partyChkJoin(PartyId id) { return (sPouch.partyData[id].flags & POUCH_PARTY_FLAG_JOINED) != 0; }
u32 marioStGetSystemLevel(void) { return 0; }
BOOL marioCheckMenuDisable(void) { return 0; }
MarioWork* marioGetPtr(void) { static MarioWork m; return &m; }
BOOL marioBgmodeChk(void) { return 0; }
s32 seqGetSeq(void) { return SEQ_GAME; }
BOOL seqCheckSeq(void) { return 0; }
s32 winCheck(void) { return 1; } /* (a window up: nobody's joining is told, only marked) */
const char* msgSearch(const char* key) { return key; }
void portWalkersKeep(PortWalkers* w) { (void)w; } /* (their own test: walkers_test.c) */
void portWalkersPut(const PortWalkers* w, const char* who) { (void)w, (void)who; }
const PortVersionInfo* portVersionSelf(void) { static PortVersionInfo v; return &v; }
s32 pouchGetPartyColor(PartyId id) { (void)id; return 0; }
BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 id) { static BattleUnit u; (void)wp, (void)id; return &u; }
BattleUnit* BattleGetPartnerPtr(BattleWork* wp, BattleUnit* unit) {
    static BattleUnit u;
    (void)wp, (void)unit;
    return &u;
}
static const s32 kUnits[8] = {0, UNIT_GOOMBELLA, UNIT_KOOPS, UNIT_BOBBERY, UNIT_YOSHI, UNIT_FLURRIE, UNIT_VIVIAN, UNIT_MS_MOWZ};
s32 BattleTransPartyId(BattleUnitType kind) {
    int i;
    for (i = 1; i <= 7; i++) {
        if ((s32)kind == kUnits[i]) {
            return i;
        }
    }
    return 0;
}

/* the settings: every one asked for is a slot of its own, at what it is declared as but for the ones the files vary */
static struct { char key[40]; int v; } sSet[64];
int* portSettingsFind(const char* key) {
    int i;
    for (i = 0; i < 64 && sSet[i].key[0] != '\0' && strcmp(sSet[i].key, key) != 0; i++) {
    }
    if (i == 64) {
        printf("too many settings\n");
        exit(3);
    }
    snprintf(sSet[i].key, sizeof(sSet[i].key), "%s", key);
    return &sSet[i].v;
}
int* portSettingsDeclare(const char* key, int def, int lo, int hi) {
    int* v = portSettingsFind(key);
    (void)lo, (void)hi;
    if (strncmp(key, "pm64_", 5) != 0 && strncmp(key, "spm_", 4) != 0) {
        *v = def;
    }
    return v;
}
static void restIn(const Rest* r) {
    sRest = *r;
    *portSettingsFind("pm64_join") = r->join64;
    *portSettingsFind("pm64_met_all") = r->met64;
    *portSettingsFind("pm64_partners") = r->on64;
    *portSettingsFind("spm_pixl_join") = r->joinPixl;
    *portSettingsFind("spm_pixl_met_all") = r->metPixl;
    *portSettingsFind("spm_bosses") = r->bosses;
}
int portSettingsExtraRaw(const char* k, int* v) { (void)k, (void)v; return 0; }
int portSettingsExtraWasSet(const char* k) { (void)k; return 0; }
int portGameplus(const char* k) { return strcmp(k, "luigi_partners") == 0 ? sRest.luigi : 0; }
int portLabOn(const char* k) { return strcmp(k, "spm_pixl_party") == 0 ? sRest.pixls : 1; }
int portPm64Linked(void) { return PM64_NONE + 1; }
unsigned portPm64Generation(void) { return 1; }
int portSpmLinked(void) { return 1; }
int portReplayActive(void) { return sRest.replay; }
int portLuigiFriendsFit(void) { return 1; }
int portLuigiPattyModel(void) { return 1; }
const int gPortPartnerMenuOrder[PORT_PARTNER_MENU_COUNT] = {1, 2, 5, 4, 6, 3, 7};
const char* portSpmPixlName(int i) { (void)i; return "Pixl"; }
const char* portPm64PartnerName(int p) { (void)p; return "Partner"; }
static const PortSlFriend sFriend;
const PortSlFriend* portSlFriendBlooey(void) { return &sFriend; }
const PortSlFriend* portSlFriendJerry(void) { return &sFriend; }
const PortSlFriend* portSlFriendTorque(void) { return &sFriend; }
const PortSlFriend* portSlFriendHayzee(void) { return &sFriend; }
const PortSlFriend* portSlFriendScreamy(void) { return &sFriend; }
const PortSlFriend* portSlFriendPatty(void) { return &sFriend; }
int portStateSyncOn(void) { return 0; }
int portStateSyncLinked(void) { return 0; }
static int sWordHeld; /* a dropped player's place is kept (statesync_net_pc.c) */
int ssNetWordHeld(void) { return sWordHeld; }
int portStateSyncCoopHost(void) { return 0; }
int portStateSyncCoopGuest(void) { return sGuest; }
int portStateSyncHostWorld(void) { return sGuest; }
int portStateSyncCoopHostWorn(int p, int* w) { (void)p, (void)w; return 0; }
/* a shared battle's: the games whose friends every player in it has (all of them but for agree's own look) */
static unsigned sEveryone = PORT_MEMBERS_PM64 | PORT_MEMBERS_SPM;
static int sShared; /* a battle shared online */
int portStateSyncBattlePlayers(void) { return sShared ? 2 : 0; }
int portStateSyncBattleMemberOk(int m) { return (portMembersGameOf(m) & ~sEveryone) == 0; }
int portPlayerMenuWheelField(void) { return -1; }
int portRunRulesPartnerMayFight(int e) { (void)e; return 1; }
int portCoopExtrasEngineTaken(int e) { (void)e; return 0; }
const char* portSkinMenuName(int e) { (void)e; return NULL; }
int portApNativeOn(void) { return 0; }
unsigned portApFileSlot(int* no) {
    *no = 0;
    return 0; /* (no Archipelago slot's file) */
}
int portOpenOn(void) { return 0; }
int portPcApOtherSlots(void) { return sRest.slots; }
int portPcApGated(int k) { return sRest.gate[k]; }
static int row(int k) { return k == PORT_PCAP_PM64 ? 0 : k == PORT_PCAP_PIXL ? 1 : 2; }
int portPcApUnlocked(int k, int i) { return sRest.found[row(k)][i]; }
int portPcApLocked(int k, int i) { return !portRandoPoolIdle() && sRest.gate[row(k)] && !sRest.found[row(k)][i]; }
int portLegendRank(int p) { (void)p; return 0; }
int portMsgHas(const char* t) { (void)t; return 0; }
void portModsSetMessage(const char* t, const char* x) { (void)t, (void)x; }
const char* portTrGameNoPlayAs(const char* s) { return s; }
const char* portTrGame(const char* s) { return s; }
void portMemberMendFrame(void) {}
int portUiTouchOn(void) { return 0; }
void portUiPostNotice(const char* id, int at, unsigned flags, const char* text) {
    (void)id, (void)at, (void)flags, (void)text;
}
int portPm64MessageText(unsigned id, int lang, char* out, size_t n) { (void)id, (void)lang, (void)out, (void)n; return 0; }
void portPm64UnitsInit(void) {}
void portPixlUnitsInit(void) {}
void portPm64SfxGreet(int p) { (void)p; }

/* --- the test --- */
static int sBad;
static unsigned long sAsked, sTaken;
static const char* sWhen = "";
static int sFile;

static void fail(const char* what, int m, int a, int b) {
    static struct {
        const char *when, *what;
        int n;
    } sTold[64];
    int i;
    sBad++;
    for (i = 0; i < 63 && sTold[i].when != NULL && (sTold[i].when != sWhen || sTold[i].what != what); i++) {
    }
    sTold[i].when = sWhen;
    sTold[i].what = what;
    if (++sTold[i].n <= 3) {
        printf("FAILED %s, file %d, member %d: %s (%d, %d)\n", sWhen, sFile, m, what, a, b);
    }
}

static unsigned sRng = 1;
static int pct(int p) {
    sRng = sRng * 1103515245u + 12345u;
    return (int)((sRng >> 12) % 100u) < p;
}
static int upto(int n) {
    sRng = sRng * 1103515245u + 12345u;
    return (int)((sRng >> 12) % (unsigned)n);
}

/* a Pixl's place through its partner's joining and first lesson (spm_pixl_party_pc.c inPrimer) */
static int primer(int host) {
    static const short k[8][2] = {{0, -1}, {7, 11}, {33, 34}, {239, 242}, {137, 137}, {87, 88}, {206, 206}, {0, -1}};
    return sGp.gsw[0] >= k[host][0] && sGp.gsw[0] <= k[host][1];
}

/* --- what each question answered with nothing lent before one function answered them all --- */
static int mark(int m) {
    return swGet(m < PORT_MEMBER_LUIGI_FIRST ? PORT_GSWF_MEMBER_JOINED_FIRST + m - 1
                                             : PORT_GSWF_LUIGI_PARTNERS_FIRST + m - PORT_MEMBER_LUIGI_FIRST);
}
static unsigned placeFlags(int h) { return sPouch.partyData[h].flags; }
static int placeIn(int h) {
    return (placeFlags(h) & POUCH_PARTY_FLAG_JOINED) && !(placeFlags(h) & POUCH_PARTY_FLAG_AWAY);
}
static int standIn(int h) { return h == 7 && (sGp.gsw[PORT_GSW_PM64_FIRST + 8] & 0x80); }
static int gateOf(int m) {
    return m >= PORT_MEMBER_LUIGI_FIRST  ? portPcApLocked(PORT_PCAP_LUIGI, portMemberLuigi(m))
           : m >= PORT_MEMBER_PIXL_FIRST ? portPcApLocked(PORT_PCAP_PIXL, portMemberPixl(m))
                                         : portPcApLocked(PORT_PCAP_PM64, portMemberPm64(m));
}
/* Doopliss has Mario's party and Mario is in Twilight: nobody comes without his place's partner there (since 1.0) */
static int taken(void) {
    const char* map = sGp.currentMapName;
    return !portMembersLent() && sGp.gsw[0] >= STORY_STG4_10_02_TRADING_PLACES &&
           sGp.gsw[0] < STORY_STG4_15_02_BACK_TO_NORMAL &&
           (strncmp(map, "usu_", 4) == 0 || strncmp(map, "gra_", 4) == 0 || strncmp(map, "jin_", 4) == 0);
}
static int wasFree(int m) {
    const int bit = m < PORT_MEMBER_PIXL_FIRST ? 6 : 7;
    return m >= 8 && m < PORT_MEMBER_LUIGI_FIRST && swGet(PORT_GSWF_RANDO_FINDS_FIRST + 20) &&
           swGet(PORT_GSWF_RANDO_FINDS_FIRST + bit) && mark(m) &&
           !(placeFlags(portMemberEngine(m)) & POUCH_PARTY_FLAG_AWAY) &&
           (bit == 6 ? portPcApUnlocked(PORT_PCAP_PM64, portMemberPm64(m))
                     : portPcApUnlocked(PORT_PCAP_PIXL, portMemberPixl(m)));
}
static int wasJoined(int m) {
    return m <= 7 ? (placeFlags(m) & POUCH_PARTY_FLAG_JOINED) && !standIn(m) : mark(m);
}
static int pixlsOn(void) { return sRest.pixls && !sRest.replay; }
static int wasAvailable(int m) {
    const int h = portMemberEngine(m);
    if (m >= PORT_MEMBER_LUIGI_FIRST) {
        return mark(m) && !(placeFlags(h) & POUCH_PARTY_FLAG_AWAY) && (placeIn(h) || !taken()) && sRest.luigi &&
               !sRest.replay && !gateOf(m);
    }
    if (!placeIn(h) && (!wasFree(m) || taken())) {
        return 0;
    }
    if (m <= 7) {
        return !standIn(m);
    }
    return mark(m) && (m < PORT_MEMBER_PIXL_FIRST ? sRest.on64 : pixlsOn()) && !gateOf(m);
}
static int wasPm64Met(int p) {
    const u8* w = &sGp.gsw[PORT_GSW_PM64_FIRST];
    return mark(portMemberOfPm64(p)) || (w[0] & 1) || (p < 8 ? w[0] >> p & 1 : w[8] >> (p - 8) & 1);
}
static int wasPm64Available(int p) {
    const int m = portMemberOfPm64(p), h = portMemberEngine(m);
    if (!sRest.on64 || gateOf(m) ||
        !((wasFree(m) && !taken()) || placeIn(h) ||
          (p == PM64_PARTNER_WATT && !(placeFlags(h) & POUCH_PARTY_FLAG_AWAY) && portPm64WattTime()))) {
        return 0;
    }
    return !(sRest.join64 && !sRest.met64) || wasPm64Met(p) || portPm64BossBeaten(portPm64BossOf(p));
}
static int wasPixlAvailable(int i) {
    const int m = portMemberOfPixl(i), h = portMemberEngine(m);
    if (!pixlsOn() || primer(h) || gateOf(m)) {
        return 0;
    }
    if (wasFree(m) && !taken()) {
        return 1;
    }
    return ((placeIn(h) && (!standIn(h) || mark(m))) || (i == 9 && portStoryReached(STORY_STG4_31_FRANKLYS_HOUSE) &&
                           !(placeFlags(h) & POUCH_PARTY_FLAG_AWAY))) &&
           (!(sRest.joinPixl && !sRest.metPixl && sRest.bosses) || mark(m) || portSpmBossBeaten(portSpmPixlBoss(i)));
}

/* --- the places that ask --- */
typedef unsigned long long Set;
#define BIT(m) (1ull << (m))

static int memberOfRow(int kind) {
    const int h = BattleTransPartyId((BattleUnitType)PM64_BTL_KIND_OF(kind)), look = PM64_BTL_LOOK_OF(kind);
    return PM64_BTL_LUIGI_OF(kind) != 0                    ? portMemberOfLuigi(PM64_BTL_LUIGI_OF(kind))
           : look == 0 || look == PM64_LOOK_TTYD           ? h
           : look > PM64_LOOK_PIXL && look < PM64_LOOK_TTYD ? portMemberOfPixl(portSpmPixlNthOn(h, look - PM64_LOOK_PIXL))
                                                            : portMemberOfPm64(look);
}

static Set battleList(void) {
    int kinds[64], i;
    const int n = friendsBattleRows(kinds, 64);
    Set s = 0;
    for (i = 0; i < n; i++) {
        s |= BIT(memberOfRow(kinds[i]));
    }
    return s;
}

static int memberOfWheel(int id) {
    return id > LUIGI_WHEEL_BASE       ? portMemberOfLuigi(id - LUIGI_WHEEL_BASE)
           : id > PORT_PIXL_WHEEL_BASE ? portMemberOfPixl(id - PORT_PIXL_WHEEL_BASE)
           : id > PM64_WHEEL_BASE      ? portMemberOfPm64(id - PM64_WHEEL_BASE)
                                       : id;
}
static int wheelOf(int m) {
    return m >= PORT_MEMBER_LUIGI_FIRST  ? LUIGI_WHEEL_BASE + portMemberLuigi(m)
           : m >= PORT_MEMBER_PIXL_FIRST ? PORT_PIXL_WHEEL_BASE + portMemberPixl(m)
                                         : PM64_WHEEL_BASE + portMemberPm64(m);
}

static Set wheelList(void) {
    int ids[64], cur, i;
    const int n = portPartnerWheelList(ids, 64, &cur);
    Set s = 0;
    for (i = 0; i < n; i++) {
        s |= BIT(memberOfWheel(ids[i]));
    }
    return s;
}

/* the looks of every place (a place's own partner's and Luigi's are other lists') */
static Set looksList(void) {
    int looks[PORT_LOOKS_MAX], h, i;
    Set s = 0;
    for (h = 1; h <= 7; h++) {
        const int n = portPartnerLooks(h, looks, PORT_LOOKS_MAX);
        for (i = 0; i < n; i++) {
            s |= looks[i] == 0                ? 0
                 : looks[i] > PORT_LOOK_PIXL ? BIT(portMemberOfPixl(looks[i] - PORT_LOOK_PIXL))
                                             : BIT(portMemberOfPm64(looks[i]));
        }
    }
    return s;
}

/* those the Party tab shows who aren't greyed */
static Set partyTab(void) {
    int members[64], i;
    const int n = friendsPartyTab(members, 64);
    Set s = 0;
    for (i = 0; i < n; i++) {
        s |= portMemberAvailable(members[i]) ? BIT(members[i]) : 0;
        /* (greyed: with the reason, but for one a randomizer's or an Archipelago slot's file still holds back,
           and a replay's, whose menu nobody plays) */
        if (!portMemberAvailable(members[i]) && portMemberUnavailableReason(members[i]) == NULL && !gateOf(members[i]) &&
            !sRest.replay) {
            fail("greyed in the Party tab with no reason", members[i], 0, 0);
        }
    }
    return s;
}

static Set itemTargets(void) {
    int out[PORT_MEMBER_COUNT], i;
    const int n = portMemberItemTargets(out);
    Set s = 0;
    for (i = 0; i < n; i++) {
        s |= BIT(out[i]);
    }
    return s;
}

/* who stands in each place */
static Set worn(void) {
    Set s = 0;
    int h;
    for (h = 1; h <= 7; h++) {
        s |= BIT(portMemberWorn(h));
    }
    return s;
}

static Set byGame(void) {
    Set s = 0;
    int m;
    for (m = 8; m < PORT_MEMBER_COUNT; m++) {
        s |= (Set)((m >= PORT_MEMBER_LUIGI_FIRST  ? portLuigiPartnerAvailable(portMemberLuigi(m))
                    : m >= PORT_MEMBER_PIXL_FIRST ? portSpmPixlAvailable(portMemberPixl(m))
                                                  : portPm64PartnerAvailable(portMemberPm64(m))) != 0)
             << m;
    }
    return s;
}

static Set available(void) {
    Set s = 0;
    int m;
    for (m = 1; m < PORT_MEMBER_COUNT; m++) {
        s |= (Set)(portMemberAvailable(m) != 0) << m;
    }
    return s;
}

#define FRIENDS (~0xFFull)
#define PM64_PIXLS (FRIENDS & (BIT(PORT_MEMBER_LUIGI_FIRST) - 1))

static void same(const char* what, Set got, Set want) {
    int m;
    for (m = 1; m < PORT_MEMBER_COUNT; m++) {
        sAsked++;
        if ((got ^ want) >> m & 1) {
            fail(what, m, (int)(got >> m & 1), (int)(want >> m & 1));
        }
    }
}

/* refused by the file for its primer alone (its partner's first lesson: outside a mode only, as ever); the Party tab
   shows them */
static Set lessons(void) {
    Set s = 0;
    int i;
    for (i = 1; i <= PORT_SPM_PIXLS && !portMembersLent(); i++) {
        s |= primer(portSpmPixlHost(i)) ? BIT(portMemberOfPixl(i)) : 0;
    }
    return s;
}

/* every place lists the same friends, and each pick takes those and no other */
static void agree(void) {
    const Set a = available(), off = lessons();
    int m;
    same("the battle's list", battleList(), a & ~off);
    for (sEveryone = 0; sEveryone < (PORT_MEMBERS_PM64 | PORT_MEMBERS_SPM); sEveryone++) {
        Set has = a & ~off;
        for (m = 8; m < PORT_MEMBER_COUNT; m++) {
            has &= portStateSyncBattleMemberOk(m) ? ~0ull : ~BIT(m);
        }
        same("the battle's list, a player without the friend's game in it", battleList(), has);
    }
    same("the wheel's list", wheelList(), a & ~off);
    same("the looks' list", looksList(), a & PM64_PIXLS & ~off);
    same("the Party tab's", partyTab(), a);
    same("an item's targets", itemTargets(), a & (portLookHpShared() ? worn() : ~0ull)); /* (shared HP: a place once) */
    same("the question by its game's number", byGame(), a & FRIENDS & ~off);
    for (m = 1; m < PORT_MEMBER_COUNT; m++) {
        static GlobalWork was;
        static PouchData pouch;
        const int h = portMemberEngine(m), can = (int)((a & ~off) >> m & 1);
        int kind = kUnits[h], host;
        was = sGp;
        pouch = sPouch;
        /* the battle's row of his (one of a list made before, or by the other player) */
        if (m <= 7) {
            kind = PM64_BTL_KIND(kind, PM64_LOOK_TTYD);
        } else if (m < PORT_MEMBER_PIXL_FIRST) {
            kind = PM64_BTL_KIND(kind, portMemberPm64(m));
        } else if (m < PORT_MEMBER_LUIGI_FIRST) {
            int k = 1;
            while (portSpmPixlNthOn(h, k) != portMemberPixl(m)) {
                k++;
            }
            kind = PM64_BTL_KIND(kind, PM64_LOOK_PIXL + k);
        } else {
            kind |= PM64_BTL_LUIGI(portMemberLuigi(m));
        }
        if (m > 7 || can) {
            if (portPm64BattleChangeKind(kind) != kUnits[h]) {
                fail("the battle's pick: another unit", m, 0, 0);
            }
            if ((portMemberWorn(h) == m) != can) {
                fail("the battle's pick", m, portMemberWorn(h) == m, can);
            }
            sAsked++;
            sGp = was;
            sPouch = pouch;
        }
        if (m > 7) {
            /* (picked in another player's game, whose own lesson it isn't: out here as he is there) */
            sShared = 1;
            (void)portPm64BattleChangeKind(kind);
            if ((portMemberWorn(h) == m) != (int)(a >> m & 1)) {
                fail("the pick in a battle shared online", m, portMemberWorn(h) == m, (int)(a >> m & 1));
            }
            sShared = 0;
            sAsked++;
            sGp = was;
            sPouch = pouch;
            host = m >= PORT_MEMBER_LUIGI_FIRST  ? portLuigiPartnerWheelChoice(wheelOf(m), 0)
                   : m >= PORT_MEMBER_PIXL_FIRST ? portSpmPixlWheelChoice(wheelOf(m), 0)
                                                 : portPm64WheelChoice(wheelOf(m), 0);
            if ((host == h && portMemberWorn(h) == m) != can || (!can && (host >= 0 || memcmp(&was, &sGp, sizeof(sGp))))) {
                fail("the wheel's pick", m, host, can);
            }
            /* (mario_party.c PARTY_CAN_COME: or the switch to him does nothing) */
            if (can && !partyChkJoin((PartyId)h) && !portLuigiEngineCarried(h) && !portRandoPoolCarried(h)) {
                fail("the wheel's pick: he can't come out", m, h, 0);
            }
            sAsked++;
            sGp = was;
            sPouch = pouch;
        }
    }
}

/* --- the files --- */
typedef struct {
    GlobalWork g;
    PouchData p;
} File;

static void in(const File* f) {
    portMemberFileLoaded(); /* (and whatever was lent is over) */
    sGp = f->g;
    sPouch = f->p;
}

static void randomRest(Rest* r) {
    int k, i;
    memset(r, 0, sizeof(*r));
    r->join64 = pct(70), r->met64 = pct(15), r->joinPixl = pct(70), r->metPixl = pct(15), r->bosses = pct(85);
    r->on64 = pct(92), r->pixls = pct(92), r->luigi = pct(92), r->replay = pct(3), r->slots = pct(50);
    for (k = 0; k < 3; k++) {
        r->gate[k] = pct(25);
        for (i = 0; i < 14; i++) {
            r->found[k][i] = pct(50);
        }
    }
}

/* a while in the field: whoever joins by now has joined */
static void playOn(void) {
    int i;
    for (i = 0; i < 6; i++) {
        portPm64JoinFrame();
        portSpmPixlsNoticeFrame();
    }
}

/* any file at all: who has joined, who is away, bosses, marks, the story, what is worn, in any mix. settled: its first
   frames of play done, so that whoever joins by it has joined */
static void randomFile(File* f, int settled) {
    int i, m;
    const int met = 10 + upto(80);
    portMemberFileLoaded();
    memset(&sGp, 0, sizeof(sGp));
    memset(&sPouch, 0, sizeof(sPouch));
    sGp.gsw[0] = (u8)(pct(25) ? (const u8[]){7, 11, 33, 137, 172, 206, 222, 240}[upto(8)] : upto(256));
    sGp.gsw[PORT_GSW_MEMBERS_FIRST] = 255; /* (nothing to migrate) */
    if (pct(12)) { /* (chapter 4 while Doopliss has his name: in Twilight, or an open world file elsewhere) */
        sGp.gsw[0] = (u8)(STORY_STG4_10_02_TRADING_PLACES + upto(11));
        strcpy(sGp.currentMapName, (const char*[]){"usu_00", "gra_03", "jin_04", "gor_01"}[upto(4)]);
    }
    swSet(PORT_GSWF_PIXL_JOIN_SEEN_FIRST);
    for (i = 1; i <= 7; i++) {
        PouchPartyData* d = &sPouch.partyData[i];
        d->flags = (u16)((pct(70) ? POUCH_PARTY_FLAG_JOINED : 0) | (pct(8) ? POUCH_PARTY_FLAG_AWAY : 0));
        d->HPLevel = d->attackLevel = d->techLevel = (s16)upto(3);
        d->currentHP = 5;
    }
    for (m = 8; m < PORT_MEMBER_COUNT; m++) {
        if (pct(met)) {
            swSet(m < PORT_MEMBER_LUIGI_FIRST ? PORT_GSWF_MEMBER_JOINED_FIRST + m - 1
                                              : PORT_GSWF_LUIGI_PARTNERS_FIRST + m - PORT_MEMBER_LUIGI_FIRST);
        }
    }
    if (pct(20)) {
        sGp.gsw[PORT_GSW_PM64_FIRST] = (u8)upto(256); /* (the old told bits) */
        sGp.gsw[PORT_GSW_PM64_FIRST + 8] = (u8)upto(2);
        for (i = 1; i < PM64_PARTNER_COUNT && settled; i++) {
            if (portPm64PartnerMet(i)) {
                portPm64PartnerSetMet(i); /* (as the file's migration does before anything else) */
            }
        }
    }
    for (i = PORT_GSW_PM64_BOSSES_FIRST; i <= PORT_GSW_PM64_BOSSES_LAST; i++) {
        sGp.gsw[i] = (u8)(upto(256) & upto(256));
    }
    sGp.gsw[PORT_GSW_SPM_BOSSES_FIRST] = (u8)upto(256);
    if (pct(30)) { /* (the randomizer's: partners as items) */
        swSet(PORT_GSWF_RANDO_FINDS_FIRST + 20);
        if (pct(80)) {
            swSet(PORT_GSWF_RANDO_FINDS_FIRST + 6);
        }
        if (pct(80)) {
            swSet(PORT_GSWF_RANDO_FINDS_FIRST + 7);
        }
    }
    if (!settled && pct(20)) {
        sGp.gsw[PORT_GSW_PM64_FIRST + 8] |= 0x80;
    }
    if (settled) {
        playOn();
    }
    for (i = 1; i <= 7; i++) {
        m = 8 + upto(PORT_MEMBER_COUNT - 8);
        if (portMemberAvailable(m) && !primer(portMemberEngine(m))) {
            portMemberWear(m);
        }
    }
    pouchRevisePartyParam();
    portLookHpSync(0);
    f->g = sGp;
    f->p = sPouch;
}

/* nothing lent: every question's answer is what it was */
static void asBefore(void) {
    int m;
    for (m = 1; m < PORT_MEMBER_COUNT; m++) {
        if (portMemberJoined(m) != (wasJoined(m) != 0)) {
            fail("portMemberJoined isn't as before", m, portMemberJoined(m), wasJoined(m));
        }
        if ((portMemberAvailable(m) != 0) != (wasAvailable(m) != 0)) {
            fail("portMemberAvailable isn't as before", m, portMemberAvailable(m), wasAvailable(m));
        }
        if ((portRandoPoolFree(m) != 0) != (wasFree(m) != 0)) {
            fail("portRandoPoolFree isn't as before", m, portRandoPoolFree(m), wasFree(m));
        }
        sAsked += 3;
    }
    for (m = 1; m < PM64_PARTNER_COUNT; m++) {
        if ((portPm64PartnerMet(m) != 0) != (wasPm64Met(m) != 0)) {
            fail("portPm64PartnerMet isn't as before", portMemberOfPm64(m), portPm64PartnerMet(m), wasPm64Met(m));
        }
        if ((portPm64PartnerAvailable(m) != 0) != (wasPm64Available(m) != 0)) {
            fail("portPm64PartnerAvailable isn't as before", portMemberOfPm64(m), portPm64PartnerAvailable(m),
                 wasPm64Available(m));
        }
        sAsked += 2;
    }
    for (m = 1; m <= PORT_SPM_PIXLS; m++) {
        if ((portSpmPixlMet(m) != 0) != (mark(portMemberOfPixl(m)) != 0)) {
            fail("portSpmPixlMet isn't as before", portMemberOfPixl(m), portSpmPixlMet(m), mark(portMemberOfPixl(m)));
        }
        if ((portSpmPixlAvailable(m) != 0) != (wasPixlAvailable(m) != 0)) {
            fail("portSpmPixlAvailable isn't as before", portMemberOfPixl(m), portSpmPixlAvailable(m), wasPixlAvailable(m));
        }
        sAsked += 2;
    }
}

/* in Twilight while Doopliss has the party: whoever is listed stands on a partner's place that is Mario's */
static void doopliss(void) {
    const Set all = available() | battleList() | wheelList() | looksList() | itemTargets() | byGame();
    int m;
    for (m = 1; m < PORT_MEMBER_COUNT && taken(); m++) {
        if ((all >> m & 1) && !placeIn(portMemberEngine(m))) {
            fail("comes without his place's partner while Doopliss has the party", m, 0, 0);
        }
        sTaken++;
    }
}

/* the Super Block's list: friends of Paper Mario 64's in the party who can grow, by the lend as every other list */
static void rankBlock(void) {
    int out[8], i;
    const int n = portRankBlockEligible(out, 8);
    for (i = 0; i < n; i++) {
        if (!portMemberJoined(out[i])) {
            fail("the Super Block lists one who isn't in the party", out[i], 0, 0);
        }
    }
}

/* one joins while the mode runs: drawn in it, or by the file's own way */
static void joinDuring(int kind) {
    const int m = 8 + upto(PORT_MEMBER_COUNT - 8), h = portMemberEngine(m), drawn = pct(60);
    int want;
    sWhen = drawn ? "one drawn in the run" : "one who joined during the run";
    sPouch.partyData[h].flags = POUCH_PARTY_FLAG_JOINED;
    if (drawn) {
        portMemberLentJoin(m);
    } else {
        portMemberSetJoined(m);
    }
    want = (m >= PORT_MEMBER_LUIGI_FIRST ? sRest.luigi && !sRest.replay
            : m >= PORT_MEMBER_PIXL_FIRST ? pixlsOn()
                                          : sRest.on64) &&
           (drawn || !gateOf(m));
    if (want && !portMemberAvailable(m)) {
        fail("isn't with it", m, kind, drawn);
    }
    agree();
}

/* a mode's run on file a, kept, and continued on file b; then its end, b as it was */
static void continued(const File* a, const File* b, int kind) {
    static PouchData own, run;
    static GlobalWork g;
    PortLentKeep k;
    unsigned char worn[8];
    Set with;
    int i;
    in(a);
    portMembersLend("the run", kind);
    portPm64JoinHold(1);
    own = sPouch;
    if (kind == PORT_LEND_PLACES) {
        for (i = 1; i <= 7; i++) {
            sPouch.partyData[i].flags = pct(50) ? POUCH_PARTY_FLAG_JOINED : 0;
        }
    }
    sWhen = kind == PORT_LEND_OWN ? "a run on a copy of the file" : "a run with a pouch of its own";
    agree();
    for (i = upto(3); i > 0; i--) {
        joinDuring(kind);
    }
    with = available();
    portMemberWornGet(worn);
    portMembersLentKeep(&k);
    run = sPouch;
    sPouch = own;
    portMembersReturn("the run");
    portPm64JoinHold(0);
    /* the other file */
    in(b);
    asBefore();
    portMembersLend("the run", kind);
    portPm64JoinHold(1);
    own = sPouch;
    g = sGp;
    sPouch = run;
    portMembersLentWear(worn, &k);
    sWhen = kind == PORT_LEND_OWN ? "a run on a copy, continued on another file" : "a run continued on another file";
    if (kind == PORT_LEND_OWN) {
        same("who is with it", available(), with);
    }
    agree();
    rankBlock();
    playOn();
    if (kind == PORT_LEND_OWN) {
        same("who is with it, played on", available(), with);
    }
    agree();
    if (pct(50)) {
        joinDuring(kind);
        /* (the file's own joining stays with the file) */
        for (i = 8; i < PORT_MEMBER_COUNT; i++) {
            const int f = i < PORT_MEMBER_LUIGI_FIRST ? PORT_GSWF_MEMBER_JOINED_FIRST + i - 1
                                                      : PORT_GSWF_LUIGI_PARTNERS_FIRST + i - PORT_MEMBER_LUIGI_FIRST;
            if (swGet(f)) {
                g.gswf[f / 32] |= 1u << (f % 32);
            }
        }
    }
    sPouch = own;
    portMembersReturn("the run");
    portPm64JoinHold(0);
    sWhen = "after the run";
    if (memcmp(&g, &sGp, sizeof(g)) != 0) {
        fail("the file isn't as it was", 0, 0, 0);
    }
    asBefore();
    agree();
}

/* another player's mode followed here: his party, whatever this file and its gates have */
static void followed(const File* a, const File* b, int kind) {
    static PouchData pouch, own;
    unsigned char worn[8];
    unsigned told;
    Set with;
    Rest here = sRest;
    int i;
    in(a);
    portMembersLend("the run", kind);
    for (i = upto(3); i > 0; i--) {
        joinDuring(kind);
    }
    with = available();
    told = portMembersLentWith();
    portMemberWornGet(worn);
    pouch = sPouch;
    /* the guest's game: his own file and slot, the same games on */
    for (i = 0; i < 3; i++) {
        here.gate[i] = pct(50);
    }
    here.join64 = pct(50), here.joinPixl = pct(50);
    in(b);
    restIn(&here);
    sGuest = 1;
    portMembersLend("the other player's", kind);
    own = sPouch;
    portMembersLentTake(worn, told);
    portMemberWornSet(worn);
    sPouch = pouch;
    sWhen = kind == PORT_LEND_OWN ? "another player's run on a copy of his file" : "another player's run";
    same("who is with him", available(), with);
    agree();
    rankBlock();
    sPouch = own;
    portMembersReturn("the other player's");
    portMemberWornSet(&b->g.gsw[PORT_GSW_PM64_FIRST + 1]);
    sGuest = 0;
    sWhen = "after the other player's run";
    asBefore();
    playOn(); /* (his settings' own ways of joining) */
    agree();
}

/* online, the host's Paper Mario 64 partners switched on while a player is in the room: what it said to him stays, also
   while his link is gone for a moment (alone, the host said "on" at once and he was turned away coming back) */
static void saidOnline(void) {
    int* const on = portSettingsFind("pm64_partners");
    int i;
    sWhen = "switched on in a room";
    for (i = 0; i < 2; i++) {
        sWordHeld = 0;
        *on = i;
        if ((portPm64OnlineToken()[0] != '\0') != i) {
            fail("a host alone says what its switch is", 0, 0, 0);
        }
        sWordHeld = 1;
        *on = !i;
        if ((portPm64OnlineToken()[0] != '\0') != i || portPm64PartnersActive() != i) {
            fail("the word is another with his place kept", 0, 0, 0);
        }
        sWordHeld = 0;
        if ((portPm64OnlineToken()[0] != '\0') == i || portPm64PartnersActive() == i) {
            fail("the new switch doesn't count once his place is given up", 0, 0, 0);
        }
    }
}

/* Thoreau, found as the randomizer's item, has Koops' place before Koops is with Mario, and Koops joins in the story (as
   evt_pouch_party_join): he is himself in that room and in the next, until the player picks Thoreau again. A Koops only
   back from where a scene had sent him (back) keeps the player's pick */
static void partnerJoins(void) {
    const int m = portMemberOfPixl(2), host = portMemberEngine(m);
    Rest found = {.on64 = 1, .pixls = 1, .luigi = 1};
    int back;
    sWhen = "a partner joins where a Pixl stands";
    found.found[row(PORT_PCAP_PIXL)][2] = 1;
    restIn(&found);
    for (back = 0; back < 2; back++) {
        portMemberFileLoaded();
        memset(&sGp, 0, sizeof(sGp));
        memset(&sPouch, 0, sizeof(sPouch));
        sGp.gsw[PORT_GSW_MEMBERS_FIRST] = 255;
        sGp.gsw[0] = 25;
        strcpy(sGp.currentMapName, "hei_01");
        swSet(PORT_GSWF_PIXL_JOIN_SEEN_FIRST);
        swSet(PORT_GSWF_RANDO_FINDS_FIRST + 20);
        swSet(PORT_GSWF_RANDO_FINDS_FIRST + 7);
        portMemberSetJoined(m);
        portMemberWear(m);
        if (portMemberWorn(host) != m) {
            fail("isn't there without his place's partner", m, portMemberWorn(host), back);
        }
        sGp.gsw[0] = 33;
        portSpmPixlJustJoined(host, back);
        sPouch.partyData[host].flags |= POUCH_PARTY_FLAG_JOINED; /* (partyJoin) */
        portMemberSceneHold(host);
        portLookHpSync(0);
        if (portMemberWorn(host) != host || portSpmPixlAvailable(2)) {
            fail("stands in the room his partner joins in", m, portMemberWorn(host), back);
        }
        sGp.gsw[0] = 40;
        strcpy(sGp.currentMapName, "hei_00");
        if (portMemberWorn(host) != (back ? m : host)) {
            fail(back ? "has lost his place by a scene" : "is back in the next room, nobody picked him", m,
                 portMemberWorn(host), back);
        }
        portMemberWear(m);
        if (portMemberWorn(host) != m) {
            fail("isn't there once picked", m, portMemberWorn(host), back);
        }
        sAsked += 4;
    }
}

int main(int argc, char** argv) {
    static File a, b;
    Rest r;
    const int files = argc > 1 ? atoi(argv[1]) : 1000;
    portSpmPixlDeclare();
    for (sFile = 1; sFile <= files; sFile++) {
        sRng = (unsigned)sFile * 2654435761u;
        randomRest(&r);
        restIn(&r);
        sWhen = "nothing lent, any file";
        for (int i = 0; i < 4; i++) {
            randomFile(&a, 0);
            asBefore();
        }
        randomFile(&a, 1);
        sWhen = "nothing lent";
        asBefore();
        agree();
        doopliss();
        randomFile(&b, 1);
        continued(&a, &b, PORT_LEND_OWN);
        continued(&a, &b, PORT_LEND_PLACES);
        followed(&a, &b, PORT_LEND_PLACES);
        restIn(&r);
        followed(&a, &b, PORT_LEND_OWN);
    }
    saidOnline();
    partnerJoins();
    if (sTaken == 0) {
        sWhen = "no file at all";
        fail("in chapter 4 without his name", 0, 0, 0);
    }
    printf("friends_ask_test: %s (%d files, %lu answers, %d wrong)\n", sBad == 0 ? "ok" : "FAILED", files, sAsked, sBad);
    return sBad != 0;
}
