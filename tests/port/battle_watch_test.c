/* Native test: a battle's invitation between two games that differ in what they have linked. Player 1's game makes it
 * (statesync_battle_pc.c invite, the real one, with members_pc.c's friends in the places); the other game answers whether
 * it can build that battle or watches it from the field, and in which words (manifestBad, kSitOutNotice). */
#include "../../port/src/common/statesync_battle_pc.c"

#include "port/ap_native.h"
#include "port/look_hp.h"
#include "port/rando_pool.h"
#include "port/save_words.h"
#include "port/spm.h"
#include "port/superluigi.h"

/* --- the two games: each its file's words, what it has linked and its settings --- */
static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
static int sPm64, sSpm, sPixls = 1, sPartners64 = 1, sCompanion[2];
static Invite sSent;
static int sSentN;
static FieldBattleData sField;
static NpcEntry sEnemy;
s16 _party_max_hp_table[9][4];

BOOL swGet(s32 no) { return (sGp.gswf[no / 32] >> (no % 32)) & 1; }
void swSet(s32 no) { sGp.gswf[no / 32] |= 1u << (no % 32); }
PouchData* pouchGetPtr(void) { return &sPouch; }
FieldBattleData* fbatGetPointer(void) { return &sField; }
PartyId marioGetParty(void) { return 0; }
PartyId marioGetExtraPartyId(void) { return -1; }
PartyEntry* partyGetPtr(s32 id) { (void)id; return NULL; }
AreaData* areaDataPtr(const char* a) { (void)a; return NULL; }
int portPm64Linked(void) { return sPm64; }
int portSpmLinked(void) { return sSpm; }
int portSpmPixlPartyOn(void) { return sPixls && sSpm; }
int portPm64PartnersActive(void) { return sPartners64 && sPm64; }
int portLuigiPartnersSetting(void) { return 1; }
int portReplayActive(void) { return 0; }
int portRandoPoolFree(int m) { (void)m; return 0; }
int portPcApLocked(int k, int i) { (void)k, (void)i; return 0; }
void portPm64WornGet(unsigned char out[8]) { portMemberWornGet(out); }
int portLookHpPouchMember(int h) { return h; }
int portPlayAs(void) { return 0; }
void portBrothersGetStats(int* hp, int* fp) { *hp = *fp = 0; }
int portCoopExtrasOn(void) { return 1; }
int portCoopFieldCompanion(int player) { return sCompanion[player - 3]; }
s32 BattleTransPartyIdToUnitKind(PartyId id) { return 0xDC + id; }
int ssNetMe(void) { return 1; }
int ssNetIsHost(void) { return 1; }
int ssPlayerHere(int p) { (void)p; return 0; }
int ssNetLinked(int p) { (void)p; return 0; }
int ssCorruptDue(const char* kind, unsigned when, char* arg, size_t cap) {
    (void)kind, (void)when, (void)arg, (void)cap;
    return 0;
}
unsigned long long ssNetMs(void) { return 1000; }
void ssLog(const char* f, ...) { (void)f; }
void ssBattleSendTo(unsigned mask, int type, const void* p, size_t n) {
    (void)mask, (void)type;
    if (n == sizeof(sSent)) {
        memcpy(&sSent, p, n);
        sSentN++;
    }
}

static int sBad;

typedef struct {
    int pm64, spm;
} Has;

/* host: his friend `code` worn on place h (0 none), player 3 out as `companion` ; what guest does with his battle */
static void row(const char* name, Has host, int pixlsOn, int h, int code, int companion, Has guest, const char* want) {
    const char* got;
    int m, sit;
    NpcBattleInfo here;
    memset(&sGp, 0, sizeof(sGp));
    memset(&sPouch, 0, sizeof(sPouch));
    for (m = 1; m <= 7; m++) {
        sPouch.partyData[m].flags = POUCH_PARTY_FLAG_JOINED;
    }
    for (m = 8; m < PORT_MEMBER_COUNT; m++) {
        portMemberSetJoined(m);
    }
    snprintf(sGp.currentMapName, sizeof(sGp.currentMapName), "hei_03");
    if (h > 0) {
        sGp.gsw[PORT_GSW_PM64_FIRST + h] = (u8)code;
    }
    sPm64 = host.pm64, sSpm = host.spm, sPixls = pixlsOn;
    sCompanion[0] = companion;
    snprintf(sEnemy.description, sizeof(sEnemy.description), "enemy");
    sField.target = &sEnemy;
    sSentN = 0;
    invite(2);
    if (sSentN != 1) {
        printf("FAILED %s: %d invitations\n", name, sSentN);
        sBad++;
        return;
    }
    /* the other game: its own links, none of player 1's words */
    memset(&sGp, 0, sizeof(sGp));
    sPm64 = guest.pm64, sSpm = guest.spm;
    memset(&here, 0, sizeof(here));
    sit = manifestBad(&sSent, &here);
    got = sit == SIT_NONE ? "plays" : kSitOutNotice[sit];
    if (strstr(got, want) == NULL || (want[0] == 'P' && strstr(got, "Super") != NULL)) {
        printf("FAILED %s: \"%s\", not \"%s\"\n", name, got, want);
        sBad++;
    }
}

int main(void) {
    static const char kSpm[] = "Super Paper Mario isn't linked on this device.";
    static const char k64[] = "Paper Mario 64 isn't linked on this device.";
    const Has none = {0, 0}, only64 = {1, 0}, onlySpm = {0, 1}, both = {1, 1};
    int f, h, i, p;
    char name[96];
    for (i = 1; i <= PORT_SPM_PIXLS; i++) {
        h = portMemberEngine(portMemberOfPixl(i));
        snprintf(name, sizeof(name), "Pixl %d worn, a guest with neither game", i);
        row(name, both, 1, h, 8 + i, 0, none, kSpm);
        snprintf(name, sizeof(name), "Pixl %d worn, a guest with Paper Mario 64 alone", i);
        row(name, onlySpm, 1, h, 8 + i, 0, only64, kSpm);
        snprintf(name, sizeof(name), "Pixl %d worn, a guest with Super Paper Mario alone", i);
        row(name, both, 1, h, 8 + i, 0, onlySpm, "plays");
        snprintf(name, sizeof(name), "Pixl %d in the file, his game not linked at player 1's", i);
        row(name, none, 1, h, 8 + i, 0, none, "plays");
        snprintf(name, sizeof(name), "Pixl %d in the file, the Pixls off", i);
        row(name, onlySpm, 0, h, 8 + i, 0, none, "plays");
        snprintf(name, sizeof(name), "Pixl %d on player 3's own fighter", i);
        row(name, onlySpm, 1, h, 8 + i, h, none, kSpm);
    }
    for (p = 1; p < PM64_PARTNER_COUNT; p++) {
        h = portMemberEngine(portMemberOfPm64(p));
        snprintf(name, sizeof(name), "Paper Mario 64's %d worn, a guest with neither game", p);
        row(name, both, 1, h, p, 0, none, k64);
        snprintf(name, sizeof(name), "Paper Mario 64's %d worn, a guest with the ROM", p);
        row(name, both, 1, h, p, 0, only64, "plays");
        snprintf(name, sizeof(name), "Paper Mario 64's %d in the file, not linked at player 1's", p);
        row(name, none, 1, h, p, 0, none, "plays");
    }
    for (f = 1; f < PORT_SL_FRIENDS; f++) {
        h = portMemberEngine(portMemberOfLuigi(f));
        snprintf(name, sizeof(name), "Luigi's %d worn", f);
        row(name, both, 1, h, PORT_SL_WORN_CODE(f), h, none, "plays");
    }
    row("nobody worn", both, 1, 0, 0, 1, none, "plays");
    /* players 3 and 4's fighters say it by themselves too, and an older game's invitation by its codes */
    memset(&sSent, 0, sizeof(sSent));
    for (i = 0; i < 6; i++) {
        static const struct {
            int code, extra;
            Has has;
            int want;
        } k[] = {{9, 0, {1, 0}, SIT_SPM}, {21, 0, {0, 0}, SIT_SPM}, {3, 0, {0, 1}, SIT_PM64},
                 {22, 0, {0, 0}, SIT_NONE}, {0, 16, {1, 0}, SIT_SPM}, {0, 8, {0, 1}, SIT_PM64}};
        NpcBattleInfo here;
        int sit;
        memset(&here, 0, sizeof(here));
        sSent.pm64[3] = (uint8_t)k[i].code;
        sSent.extraKind[1] = (int16_t)(0xDD | k[i].extra << 8);
        sPm64 = k[i].has.pm64, sSpm = k[i].has.spm;
        sit = manifestBad(&sSent, &here);
        if (sit != k[i].want) {
            printf("FAILED an older game's code %d, fighter %d: %d, not %d\n", k[i].code, k[i].extra, sit, k[i].want);
            sBad++;
        }
    }
    printf("battle_watch_test: %s (%d wrong)\n", sBad == 0 ? "ok" : "FAILED", sBad);
    return sBad != 0;
}
