/* Unit test for standalone members (members.h): id/engine mapping, thermometer rank bits,
 * migration on synthetic GSW arrays, availability/join helpers, and who goes while Doopliss has Mario's party. */
#undef NDEBUG /* (the checks are asserts, which the build's flags leave out) */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include "port/members.h"
#include "port/save_words.h"
#include "port/superluigi.h"

/* Minimal game-state stubs for linking port/src/common/members_pc.c standalone. */
static GlobalWork s_gp;
GlobalWork* gp = &s_gp;
static PouchData s_pouch;
static unsigned char s_sw_bits[1024];
s16 _party_max_hp_table[9][4] = {
    {0, 0, 0, 0},   {10, 20, 30, 0}, {15, 25, 35, 0}, {20, 30, 40, 0},
    {10, 20, 30, 0}, {15, 25, 35, 0}, {15, 25, 35, 0}, {15, 25, 35, 0}, {0, 0, 0, 0},
};
static int s_pm64_active = 1;
static int s_pixl_active = 1;

void swSet(s32 no) {
    if (no >= 0 && (size_t)(no >> 3) < sizeof(s_sw_bits)) s_sw_bits[no >> 3] |= (unsigned char)(1u << (no & 7));
}
void swClear(s32 no) {
    if (no >= 0 && (size_t)(no >> 3) < sizeof(s_sw_bits)) s_sw_bits[no >> 3] &= (unsigned char)~(1u << (no & 7));
}
BOOL swGet(s32 no) {
    if (no >= 0 && (size_t)(no >> 3) < sizeof(s_sw_bits)) return ((s_sw_bits[no >> 3] >> (no & 7)) & 1u) != 0;
    return 0;
}
void swByteSet(s32 no, s32 val) {
    if (no >= 0 && no < (s32)sizeof(s_gp.gsw)) s_gp.gsw[no] = (u8)val;
}
s32 swByteGet(s32 no) {
    if (no >= 0 && no < (s32)sizeof(s_gp.gsw)) return s_gp.gsw[no];
    return 0;
}

PouchData* pouchGetPtr(void) { return &s_pouch; }
void pouchRevisePartyParam(void) {}
s32 pouchEquipCheckBadge(s32 id) { (void)id; return 0; }
s32 marioChkCtrl(void) { return 1; }
s32 marioGetPartyId(void) { return 0; }
PartyEntry* partyGetPtr(s32 id) { (void)id; return NULL; }
void partyChgPaper(PartyEntry* party, const char* paper) { (void)party; (void)paper; }
static s32 s_seq, s_story, s_out, s_found; /* the sequence, the story, the partner out, one found as an item */
s32 seqGetSeq(void) { return s_seq; }
const char* msgSearch(const char* key) { return key; }

void portLookHpSync(void) {}
void portPm64UnitsInit(void) {}
void portPixlUnitsInit(void) {}
const char* portPm64PartnerName(int p) { (void)p; return "PM64"; }
int portPm64JoinHeld(void) { return 0; }
int portPm64PartnersActive(void) { return s_pm64_active; }
int portPm64HasRom(void) { return s_pm64_active; }
const char* portPm64BossOf(int p) { (void)p; return NULL; }
int portPm64GameJoined(int p) { (void)p; return 0; }
int portSpmPixlPartyOn(void) { return s_pixl_active; }
int portSpmPixlLinked(void) { return s_pixl_active; }
const char* portSpmPixlName(int which) { (void)which; return "Pixl"; }
int portSpmPixlUnlockChapter(int which) { (void)which; return 1; }
void portSpmPixlOnHost(int which, int eng) { (void)which; (void)eng; }
int portReplayActive(void) { return 0; }
int portSpmBossIsDefeated(int idx) { (void)idx; return 0; }
int portGamePlusActive(void) { return 0; }
int portApNativeActive(void) { return 0; }
int portRandoActive(void) { return 0; }
int portPlayerGet(void) { return 0; }
int portSettingGet(const char* name) { (void)name; return 0; }
int portPcApLocked(int id) { (void)id; return 0; }
const char* portPm64PartnerNameGame(int p) { (void)p; return "PM64"; }
const char* portSpmPixlMenuNameByIndex(int i) { (void)i; return "Pixl"; }
const int* portSettingsFind(const char* name) { (void)name; return NULL; }
int swStoryPeek(void) { return s_story; }
int portPartySwapPartner(int id) { (void)id; return 0; }
int marioGetParty(void) { return s_out; }
void marioPartyKill(void) { s_out = 0; }
int portPm64JoinByBoss(void) { return 0; }
int portPm64BossBeaten(int p) { (void)p; return 0; }
int portSpmPixlJoinByBoss(void) { return 0; }
int portSpmPixlBoss(int i) { (void)i; return 0; }
int portSpmBossBeaten(int b) { (void)b; return 0; }
int portRandoPoolFree(int m) { return m != 0 && m == s_found; }
int portLuigiPartnersSetting(void) { return 0; }
int portLookHpPouchMember(int host) { (void)host; return 0; }
void portLookHpTopUp(int m, int maxHp) { (void)m; (void)maxHp; }
u32 marioStGetSystemLevel(void) { return 0; }
BOOL marioCheckMenuDisable(void) { return 0; }
static MarioWork s_mario;
MarioWork* marioGetPtr(void) { return &s_mario; }
BOOL marioBgmodeChk(void) { return 0; }
int portStateSyncCoopHostWorn(int party, int* p) { (void)party; (void)p; return 0; }
void portPm64SlotLook(int slot, int pm64Partner) { (void)slot; (void)pm64Partner; }
void portSpmPixlSlotLook(int slot, int which) { (void)slot; (void)which; }
void portLuigiSlotLook(int slot, int friendId) { (void)slot; (void)friendId; }
void portSlSetMessage(const char* tag, const char* text) { (void)tag; (void)text; }
void portModsSetMessage(const char* tag, const char* text) { (void)tag; (void)text; }
char* pouchGetYoshiName(void) { static char s_name[] = "Yoshi"; return s_name; }
#include "port/walkers.h" /* (their own test: walkers_test.c) */
void portWalkersKeep(PortWalkers* w) { (void)w; }
void portWalkersPut(const PortWalkers* w, const char* who) { (void)w, (void)who; }
int portMsgHas(const char* tag) { (void)tag; return 1; }
const char* portTrGameNoPlayAs(const char* english) { return english; }
int portStateSyncOn(void) { return 0; }
int portStateSyncCoopHost(void) { return 0; }
int portStateSyncCoopGuest(void) { return 0; }
void portMemberHp(int m, int* hp, int* maxHp) { (void)m; *hp = *maxHp = 10; }
int portSettingsExtraRaw(const char* key, int* value) { (void)key; (void)value; return 0; }
int portGameplus(const char* key) { (void)key; return 0; }
int portLookHpSeed(int m) { (void)m; return 0; }
int portSettingsExtraWasSet(const char* key) { (void)key; return 0; }
int portSpmPixlNthOn(int host, int k) { (void)host; (void)k; return 0; }
void portMemberMendFrame(void) {}
int portPm64WattTime(void) { return 0; }
void portSpmPixlStandInJoin(int which) { (void)which; }
int portStoryReached(int story) { (void)story; return 0; }

/* member m out on his place at this step of the story, in this room, his place's own partner with Mario or not: who is
 * out after a frame of play */
static int outAfter(int m, int story, const char* map, int joined) {
    const int h = portMemberEngine(m);
    memset(&s_gp, 0, sizeof(s_gp));
    memset(&s_pouch, 0, sizeof(s_pouch));
    memset(s_sw_bits, 0, sizeof(s_sw_bits));
    swByteSet(PORT_GSW_MEMBERS_FIRST, 255); /* (nothing to migrate) */
    strcpy(s_gp.currentMapName, map);
    s_pouch.partyData[h].flags = joined ? POUCH_PARTY_FLAG_JOINED : 0;
    portMemberSetJoined(m);
    swByteSet(PORT_GSW_PM64_FIRST + h, m >= PORT_MEMBER_LUIGI_FIRST  ? PORT_SL_WORN_CODE(portMemberLuigi(m))
                                       : m >= PORT_MEMBER_PIXL_FIRST ? 8 + portMemberPixl(m)
                                                                     : portMemberPm64(m));
    s_story = story;
    s_out = h;
    portMemberFrame();
    return s_out;
}

static void doopliss(void) {
    const int from = STORY_STG4_10_02_TRADING_PLACES, to = STORY_STG4_15_02_BACK_TO_NORMAL;
    int k;
    s_seq = SEQ_GAME;
    for (k = 0; k < 3; k++) {
        /* one of Luigi's, a Paper Mario 64 partner and a Pixl a randomizer's player found: they come alone */
        const int m = k == 0 ? portMemberOfLuigi(1) : k == 1 ? portMemberOfPm64(1) : portMemberOfPixl(1);
        const int h = portMemberEngine(m);
        s_found = k == 0 ? 0 : m;
        assert(outAfter(m, from, "usu_00", 0) == 0);
        assert(outAfter(m, to - 1, "jin_04", 0) == 0);
        assert(outAfter(m, from, "gra_03", 0) == 0);
        assert(outAfter(m, from - 1, "jin_04", 0) == h); /* (before Doopliss has the name) */
        assert(outAfter(m, to, "jin_04", 0) == h);       /* (and after) */
        assert(outAfter(m, from, "gor_01", 0) == h);     /* (an open world file, out of Twilight) */
        assert(outAfter(m, from, "usu_00", 1) == h);     /* (on a place whose partner is Mario's: Vivian's) */
        s_mario.enableKeyMask = 1;                       /* (a scene has him: not in the middle of it) */
        assert(outAfter(m, from, "usu_00", 0) == h);
        s_mario.enableKeyMask = 0;
    }
    s_found = 0;
}

int main(void) {
    int p, i;
    memset(&s_gp, 0, sizeof(s_gp));
    memset(&s_pouch, 0, sizeof(s_pouch));
    memset(s_sw_bits, 0, sizeof(s_sw_bits));

    /* 1. Member id <-> PM64 / Pixl / Engine maps */
    for (p = 1; p <= 8; p++) {
        int m = portMemberOfPm64(p);
        assert(m == PORT_MEMBER_PM64_FIRST + p - 1);
        assert(portMemberPm64(m) == p);
        assert(portMemberPixl(m) == 0);
        assert(portMemberEngine(m) >= 1 && portMemberEngine(m) <= 7);
    }
    for (i = 1; i <= 13; i++) {
        int m = portMemberOfPixl(i);
        assert(m == PORT_MEMBER_PIXL_FIRST + i - 1);
        assert(portMemberPixl(m) == i);
        assert(portMemberPm64(m) == 0);
        assert(portMemberEngine(m) >= 1 && portMemberEngine(m) <= 7);
    }
    assert(portMemberOfPm64(0) == 0);
    assert(portMemberOfPm64(9) == 0);
    assert(portMemberOfPixl(0) == 0);
    assert(portMemberOfPixl(14) == 0);
    assert(portMemberEngine(1) == 1);
    assert(portMemberEngine(7) == 7);
    assert(portMemberEngine(portMemberOfPm64(5)) == 7); /* Watt -> Mowz */
    assert(portMemberEngine(portMemberOfPixl(9)) == 7); /* Dottie -> Mowz */

    /* 2. Thermometer rank bits: monotonic 0 -> 1 -> 2 */
    int goombario = portMemberOfPm64(1);
    assert(portMemberRank(goombario) == 0);
    portMemberSetRank(goombario, 1);
    assert(portMemberRank(goombario) == 1);
    portMemberSetRank(goombario, 2);
    assert(portMemberRank(goombario) == 2);
    portMemberSetRank(goombario, 0);
    assert(portMemberRank(goombario) == 0);

    /* 3. Join & availability */
    assert(portMemberJoined(goombario) == 0);
    portMemberSetJoined(goombario);
    assert(portMemberJoined(goombario) == 1);
    assert(portMemberAvailable(goombario) == 0); /* (his place's own partner isn't with Mario) */
    s_pouch.partyData[1].flags = POUCH_PARTY_FLAG_JOINED;
    assert(portMemberAvailable(goombario) == 1);

    /* 4. Legacy migration on synthetic GSW array */
    memset(&s_gp, 0, sizeof(s_gp));
    memset(&s_pouch, 0, sizeof(s_pouch));
    memset(s_sw_bits, 0, sizeof(s_sw_bits));
    swByteSet(PORT_GSW_PM64_FIRST + 1, 1); /* legacy Goombario worn on engine 1 */
    swByteSet(PORT_GSW_PM64_FIRST + 8, 0x80); /* legacy stand-in bit */
    s_pouch.partyData[1].flags |= POUCH_PARTY_FLAG_JOINED;
    s_pouch.partyData[7].flags |= 1; /* engine 7 (Ms. Mowz) slot */
    portMemberMigrate();
    assert(portMemberJoined(goombario) == 1);
    assert(portMemberWorn(1) == goombario);

    /* 5. Doopliss has Mario's name and party: one out without his place's partner goes in Twilight, there alone */
    doopliss();

    printf("members_test: OK\n");
    return 0;
}
