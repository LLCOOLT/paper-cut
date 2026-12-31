/* Native test: a battle's invitation between two games that differ in what they have linked. Player 1's game makes it
 * (statesync_battle_pc.c invite, the real one, with members_pc.c's friends in the places); the other game answers whether
 * it can build that battle or watches it from the field, and in which words (manifestBad, kSitOutNotice). And a follower
 * that stood still in an added partner's move, healed (stoodStill), and one whose move only goes on, let be
 * (moveGoesOn). And a player whose game is started again in the battle, let in again (startedAgain). */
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
static int sPm64, sSpm, sPixls = 1, sPartners64 = 1, sTtydMoves, sCompanion[2];
static Invite sSent;
static int sSentN;
static Small sSmall[8]; /* the short ones sent */
static unsigned sSmallTo[8];
static int sSmallN, sStepAt; /* sStepAt: sSmallN as the step went out, -1 none did */
static BattleWork sWork;
BattleWork* _battleWorkPointer = &sWork;
static SsPeer sPeer;
static int sIsHost = 1;
static FieldBattleData sField;
static NpcEntry sEnemy;
static BattleGroupSetup sGroup;
s16 _party_max_hp_table[9][4];

BOOL swGet(s32 no) { return (sGp.gswf[no / 32] >> (no % 32)) & 1; }
void swSet(s32 no) { sGp.gswf[no / 32] |= 1u << (no % 32); }
PouchData* pouchGetPtr(void) { return &sPouch; }
FieldBattleData* fbatGetPointer(void) { return &sField; }
PartyId marioGetParty(void) { return 0; }
PartyId marioGetExtraPartyId(void) { return -1; }
PartyEntry* partyGetPtr(s32 id) { (void)id; return NULL; }
AreaData* areaDataPtr(const char* a) { (void)a; return NULL; }
s32 seqGetSeq(void) { return SEQ_GAME; }
BOOL seqCheckSeq(void) { return 0; }
s32 winCheck(void) { return 0; }
s32 marioChkKey(void) { return 1; }
NpcEntry* npcNameToPtr_NoAssert(const char* n) { return strcmp(n, sEnemy.description) == 0 ? &sEnemy : NULL; }
int portPm64Linked(void) { return sPm64; }
int portSpmLinked(void) { return sSpm; }
int portSpmPixlPartyOn(void) { return sPixls && sSpm; }
int portPm64PartnersActive(void) { return sPartners64 && sPm64; }
int pixlOwnMoves(void) { return !sTtydMoves; }
int portStateSyncCoopGuest(void) { return 1; }
int portStateSyncCoopHost(void) { return 0; }
int portStateSyncSeatSub(int seat) { (void)seat; return 0; }
int portLuigiPartnersSetting(void) { return 1; }
int portReplayActive(void) { return 0; }
int portReplayRecording(void) { return 0; }
int portReplayApart(void) { return 0; }
void portLockstepEnd(void) {} /* (its clock given back: game_clock_test) */
int portRandoPoolFree(int m) { (void)m; return 0; }
int portPcApLocked(int k, int i) { (void)k, (void)i; return 0; }
void portPm64WornGet(unsigned char out[8]) { portMemberWornGet(out); }
unsigned portRandState(void) { return 7; }
void portCoopNotice(const char* t) { (void)t; }
void portLookHpSync(int f) { (void)f; }
void pouchRevisePartyParam(void) {}
int portStateSyncWatcher(void) { return 0; }
void portPm64WornSet(const unsigned char in[8]) { portMemberWornSet(in); }
void portBrothersSetStats(int hp, int fp) { (void)hp, (void)fp; }
void marioFBattlePrepare(void) {}
s32 marioCtrlOff(void) { return 0; }
PartyId marioGetPartyId(void) { return 0; }
void BattleInformationSetResult(FieldBattleInfo* i, u32 r) { (void)i, (void)r; }
void seqSetSeq(SequenceType a, const char* b, const char* c) { (void)a, (void)b, (void)c; }
int portLookHpPouchMember(int h) { return h; }
int portPlayAs(void) { return 0; }
void portBrothersGetStats(int* hp, int* fp) { *hp = *fp = 0; }
int portCoopExtrasOn(void) { return 1; }
int portCoopFieldCompanion(int player) { return sCompanion[player - 3]; }
s32 BattleTransPartyIdToUnitKind(PartyId id) { return 0xDC + id; }
int ssNetMe(void) { return 1; }
int ssNetIsHost(void) { return sIsHost; }
int ssPlayerHere(int p) { (void)p; return 0; }
int ssFloorOf(int p) { (void)p; return 0; } /* (no Pit here: its floors are online_floors_test's) */
int ssFloorApart(int floor) { (void)floor; return 0; }
int ssNetLinked(int p) { (void)p; return sPeer.valid; }
int ssBattleRoomHeld(void) { return 1; }
void ssNetRelayNote(const char* word) { (void)word; }
void portCoopBattleCompanions(int players, const int* forms) { (void)players, (void)forms; }
void ssProgressRebase(void) {}
const SsPeer* ssPeerOf(int p) { (void)p; return &sPeer; }
/* the guest's Pixls by the host's word (statesync_net_pc.c; its own test: pixls_join_test) */
void ssNetAdoptPixls(int ownMoves) {
    if (sSpm) {
        sPixls = 1;
        sTtydMoves = ownMoves < 0 ? sTtydMoves : !ownMoves;
    }
}
int ssCorruptDue(const char* kind, unsigned when, char* arg, size_t cap) {
    (void)kind, (void)when, (void)arg, (void)cap;
    return 0;
}
static unsigned long long sNowMs = 1000;
unsigned long long ssNetMs(void) { return sNowMs; }
void ssLog(const char* f, ...) { (void)f; }
void ssBattleSendTo(unsigned mask, int type, const void* p, size_t n) {
    (void)type;
    if (n == sizeof(sSent)) {
        memcpy(&sSent, p, n);
        sSentN++;
    } else if (n == sizeof(Small) && sSmallN < 8) {
        memcpy(&sSmall[sSmallN], p, n);
        sSmallTo[sSmallN++] = mask;
    } else if (((const uint8_t*)p)[0] == B_STEP) {
        sStepAt = sSmallN;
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

/* a friend picked during a battle (Change Partner): the real words of both games. have, guests: each game's links; the
 * guests' Pixls on or off, with moves of their own or their partner's; each game's list is player 1's word, so what is
 * listed must be what every one of them can bring out, and all of it. late: the last guest joins under way; used: the
 * friend who stood in a place by then; picked: the one chosen as it asks, in his place by the next step */
typedef struct {
    Has has;
    int pixls, ttyd, older; /* older: 0.7.1's game, which says nothing */
} Side;

static void side(const Side* s) {
    sPm64 = s->has.pm64, sSpm = s->has.spm, sPixls = s->pixls, sTtydMoves = s->ttyd;
}

/* friend m in his place in player 1's game (0 nobody), or his place the partner's again */
static void wear(int m, int on) {
    if (m != 0) {
        const int code = portMemberPixl(m) != 0 ? 8 + portMemberPixl(m) : portMemberPm64(m);
        sGp.gsw[PORT_GSW_PM64_FIRST + portMemberEngine(m)] = (u8)(on ? code : 0);
    }
}

static void changeRow(const char* name, const Side* g, int n, int late, int used, int picked) {
    Small s;
    int i, m, spm = 1, pm64 = 1;
    storeClear();
    memset(&B, 0, sizeof(B));
    memset(&s, 0, sizeof(s));
    memset(&sGp, 0, sizeof(sGp));
    memset(&sPouch, 0, sizeof(sPouch));
    for (m = 1; m <= 7; m++) {
        sPouch.partyData[m].flags = POUCH_PARTY_FLAG_JOINED;
    }
    for (m = 8; m < PORT_MEMBER_COUNT; m++) {
        portMemberSetJoined(m);
    }
    B.id = s.id = 9;
    B.iAmA = 1;
    B.state = ST_INVITED_WAIT;
    for (i = 1; i < n; i++) {
        spm &= !g[i].older && g[i].has.spm && g[i].pixls && g[i].ttyd == g[0].ttyd;
        pm64 &= g[i].older || g[i].has.pm64;
        if (i == n - 1 && late) {
            break;
        }
        side(&g[i]);
        B.invited |= bitOf(i + 1);
        s.kind = B_READY;
        s.data[1] = g[i].older ? 0 : (uint8_t)gamesHere();
        ssBattleRel(i + 1, SS_R_BATTLE, (const uint8_t*)&s, sizeof(s));
    }
    side(&g[0]);
    spm &= g[0].has.spm && g[0].pixls;
    pm64 &= g[0].has.pm64;
    if (B.readyMask != B.invited) {
        printf("FAILED %s: the yes of %x, not of %x\n", name, B.readyMask, B.invited);
        sBad++;
        return;
    }
    B.goMsg.games = goGames(B.readyMask);
    B.state = ST_SHARED;
    B.parts = n - late;
    for (i = 0; i < B.parts; i++) {
        B.slotPlayer[i] = i + 1;
    }
    /* (the ones in it could bring those two out: else neither was there to be seen, or picked) */
    used = (portMembersGameOf(used) & ~B.goMsg.games) != 0 ? 0 : used;
    picked = !late || (portMembersGameOf(picked) & ~B.goMsg.games) != 0 ? 0 : picked;
    if (late) {
        const unsigned before = B.goMsg.games;
        const int seen = portMembersGameOf(used) | portMembersGameOf(picked);
        int lacks, sit, own;
        NpcBattleInfo here;
        if (used != 0) {
            wear(used, 1);
            B.gamesUsed |= portMembersGamesWorn();
            wear(used, 0); /* (changed again since) */
        }
        side(&g[n - 1]);
        s.kind = B_LATE;
        s.data[1] = g[n - 1].older ? 0 : (uint8_t)gamesHere();
        own = portSpmLinked();
        /* (a Pixl who was there, with the disc here but the Pixls off or moves of the other kind: it takes the host's as
           the invitation comes, and plays) */
        lacks = ((seen & PORT_MEMBERS_SPM) && !own) || ((seen & PORT_MEMBERS_PM64) && !portPm64Linked());
        side(&g[0]);
        sSentN = sSmallN = 0;
        sStepAt = -1;
        ssBattleRel(n, SS_R_BATTLE, (const uint8_t*)&s, sizeof(s));
        if (B.goMsg.games != before) {
            /* (a list may stand open in one of the games now, or the one picked be on his way in) */
            printf("FAILED %s: the list shorter between two steps\n", name);
            sBad++;
        }
        wear(picked, 1);
        if (sSentN == 0) {
            sPeer.valid = 1;
            memcpy(sPeer.map, sGp.currentMapName, sizeof(sPeer.map));
            (void)portStateSyncBattleStep(&sWork, 1, 0);
            if (sStepAt < 0 || sSmallN != sStepAt ||
                (B.parts > 1 && (sStepAt < 1 || sSmall[sStepAt - 1].kind != B_WATCHERS ||
                                 sSmall[sStepAt - 1].data[1] != B.goMsg.games))) { /* (one alone: nobody to tell) */
                printf("FAILED %s: at the step: %d words, %d before it\n", name, sSmallN, sStepAt);
                sBad++;
            }
            sPeer.valid = 0;
        }
        wear(picked, 0);
        side(&g[n - 1]);
        memset(&here, 0, sizeof(here));
        sit = manifestBad(&sSent, &here);
        side(&g[0]);
        if (sSentN != 1 || lacks != (sit != SIT_NONE)) {
            printf("FAILED %s: joining under way: %d invitations, sits out %d\n", name, sSentN, sit);
            sBad++;
        }
        if (seen != 0 && ((seen & PORT_MEMBERS_SPM) ? !spm : !pm64)) {
            /* (it watches from the field, or takes the host's switch: nothing changes for those in it) */
            if (B.goMsg.games != before) {
                printf("FAILED %s: the list changed for one who isn't in the battle\n", name);
                sBad++;
            }
            return;
        }
    }
    for (m = 1; m < PORT_MEMBER_COUNT; m++) {
        const int game = portMembersGameOf(m);
        const int want = game == PORT_MEMBERS_SPM ? spm : game == PORT_MEMBERS_PM64 ? pm64 : 1;
        if (portStateSyncBattleMemberOk(m) != want) {
            printf("FAILED %s: member %d %s\n", name, m, want ? "not listed" : "listed, not in every game");
            sBad++;
            return;
        }
    }
    B.state = ST_NONE;
    for (m = 1; m < PORT_MEMBER_COUNT; m++) {
        if (!portStateSyncBattleMemberOk(m)) {
            printf("FAILED %s: member %d left out with no shared battle\n", name, m);
            sBad++;
            return;
        }
    }
}

static void changes(void) {
    static const int kUsed[] = {0, PORT_MEMBER_PM64_FIRST + 2, PORT_MEMBER_PIXL_FIRST + 5};
    Side g[3];
    int a, b, c, late, u, k;
    char name[160];
#define SIDE(k) ((Side){{(k) & 1, (k) >> 1 & 1}, (k) >> 2 & 1, (k) >> 3 & 1, (k) >> 4 & 1})
    for (a = 0; a < 16; a++) {
        for (b = 0; b < 32; b++) {
            for (c = -1; c < 32; c++) {
                g[0] = SIDE(a);
                g[1] = SIDE(b);
                g[2] = SIDE(c < 0 ? 0 : c);
                for (u = 1; u < 3; u++) { /* (0.7.1's: Paper Mario 64's partners are agreed as it joins the room) */
                    g[u].has.pm64 = g[u].older ? g[0].has.pm64 : g[u].has.pm64;
                }
                for (late = 0; late < 2; late++) {
                    for (k = 0; k < (late ? 5 : 1); k++) {
                        static const char* const kSeen[] = {"", ", Kooper seen", ", a Pixl seen", ", Kooper picked", ", a Pixl picked"};
                        u = k < 3 ? k : 0;
                        snprintf(name, sizeof(name), "Change Partner, games %x %x %x%s%s", a, b, (unsigned)c & 0xFF,
                                 late ? ", the last joining under way" : "", kSeen[k]);
                        changeRow(name, g, c < 0 ? 2 : 3, late, kUsed[u], k > 2 ? kUsed[k - 2] : 0);
                        if (sBad > 20) {
                            return;
                        }
                    }
                }
            }
        }
    }
}

/* a guest with Super Paper Mario linked, its Pixls on or off and their moves this way or that, invited to a battle with a
 * Pixl of player 1's in a place: it plays, on player 1's switch and moves (0.7.1 says nothing of the moves: its own stay);
 * without the disc it watches, and takes nothing. The invitation is player 1's own, as it comes */
static void takesRow(int disc, int on, int ttyd, int hostTtyd, int older) {
    static Invite v;
    static struct BattleStageData* sStage; /* (an address, never read) */
    char name[120];
    Small s;
    snprintf(name, sizeof(name), "a guest (disc %d, Pixls %d, TTYD moves %d), a host%s with TTYD moves %d", disc, on, ttyd,
             older ? " of 0.7.1" : "", hostTtyd);
    memset(&sGp, 0, sizeof(sGp));
    memset(&sPouch, 0, sizeof(sPouch));
    memset(&B, 0, sizeof(B));
    memset(&sEnemy, 0, sizeof(sEnemy));
    sPouch.level = 1;
    sPouch.partyData[1].flags = POUCH_PARTY_FLAG_JOINED;
    portMemberSetJoined(portMemberOfPixl(1));
    snprintf(sGp.currentMapName, sizeof(sGp.currentMapName), "hei_03");
    snprintf(sEnemy.description, sizeof(sEnemy.description), "enemy");
    sEnemy.flags = NPC_FLAG_ACTIVE;
    sEnemy.battleInfo.stageData = (struct BattleStageData*)&sStage;
    sEnemy.battleInfo.groupSetup = &sGroup;
    sField.target = &sEnemy;
    sField.mode = 1;
    wear(portMemberOfPixl(1), 1);
    side(&(Side){{0, 1}, 1, hostTtyd, 0});
    sSentN = 0;
    invite(2);
    v = sSent;
    if (older) {
        v.games &= (uint8_t)~(GAMES_PIXL_TOLD | GAMES_PIXL_TTYD);
    }
    /* the guest's game */
    memset(&B, 0, sizeof(B));
    wear(portMemberOfPixl(1), 0);
    side(&(Side){{0, disc}, on, ttyd, 0});
    sIsHost = 0;
    sPeer.valid = 1;
    sSmallN = 0;
    ssBattleRel(1, SS_R_BATTLE, (const uint8_t*)&v, sizeof(v));
    if (!disc) {
        if (B.state != ST_NONE || B.sitOutId != v.id || sPixls != on || sTtydMoves != ttyd) {
            printf("FAILED %s: state %d, sits out %u; its Pixls %d, moves %d\n", name, B.state, B.sitOutId, sPixls, sTtydMoves);
            sBad++;
        }
    } else if (B.state != ST_TRIGGERED || !sPixls || sTtydMoves != (older ? ttyd : hostTtyd)) {
        printf("FAILED %s: state %d; its Pixls %d, TTYD moves %d\n", name, B.state, sPixls, sTtydMoves);
        sBad++;
    } else {
        readyNow(); /* (and its yes says so: player 1 lists the Pixls) */
        s = sSmall[sSmallN > 0 ? sSmallN - 1 : 0];
        if (s.kind != B_READY || !(s.data[1] & PORT_MEMBERS_SPM) || (!older && !!(s.data[1] & GAMES_PIXL_TTYD) != hostTtyd)) {
            printf("FAILED %s: its yes says %x\n", name, s.data[1]);
            sBad++;
        }
    }
    sIsHost = 1;
    sPeer.valid = 0;
    memset(&B, 0, sizeof(B));
}

/* a player already in the battle, not player 1: the friends another who joined can't bring out are off its list too, by
 * player 1's word alone */
static void listShorter(void) {
    static const unsigned kGames = PORT_MEMBERS_PM64 | PORT_MEMBERS_SPM;
    unsigned mine, theirs;
    int from, m;
    for (mine = 0; mine <= kGames; mine++) {
        for (theirs = 0; theirs <= kGames; theirs++) {
            for (from = 1; from <= 3; from += 2) {
                Small s;
                memset(&s, 0, sizeof(s));
                memset(&B, 0, sizeof(B));
                B.id = s.id = 9;
                B.state = ST_SHARED;
                B.parts = 3;
                B.mySlot = 1;
                for (m = 0; m < 3; m++) {
                    B.slotPlayer[m] = m + 1;
                }
                B.goMsg.games = (uint8_t)(PORT_MEMBERS_TOLD | mine);
                s.kind = B_WATCHERS;
                s.data[0] = 1 << 3;
                s.data[1] = (uint8_t)(PORT_MEMBERS_TOLD | theirs);
                sIsHost = 0;
                ssBattleRel(from, SS_R_BATTLE, (const uint8_t*)&s, sizeof(s));
                for (m = 1; m < PORT_MEMBER_COUNT; m++) {
                    const unsigned game = (unsigned)portMembersGameOf(m);
                    const int want = game == 0 || (game & (from == 1 ? mine & theirs : mine)) != 0;
                    if (portStateSyncBattleMemberOk(m) != want) {
                        printf("FAILED player 2's list, %x, then player %d says %x: member %d %s\n", mine, from, theirs, m,
                               want ? "not listed" : "listed");
                        sBad++;
                        break;
                    }
                }
            }
        }
    }
    sIsHost = 1;
    memset(&B, 0, sizeof(B));
}

/* a follower's own game stands still in an added partner's move (its script never ends here) while player 1's goes on: the
 * move ended by the heal leaves the partner upright, whole and in his place, and the foe he had turned over as it stood,
 * with the unit's own clean-up (partner_move_cut_pc.c, the real one) */
static int sLive[8]; /* the events running */
s32 BattleGetSeq(BattleWork* wp, BattleSequence seq) { return (void)wp, (void)seq, 0x6000007; }
BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 id) { return id >= 0 && id < BATTLE_UNIT_MAX ? wp->units[id] : NULL; }
s32 BattleTransPartyId(BattleUnitType kind) { return kind == UNIT_GOOMBELLA ? 1 : 0; }
BOOL evtCheckID(s32 id) { return id > 0 && id < 8 && sLive[id]; }
void evtDeleteID(s32 id) { sLive[id] = 0; }
EventWork* evtGetWork(void) { return NULL; }
void portPm64UnitsInit(void) {}
void portPixlUnitsInit(void) {}
void portPm64MoveCut(BattleUnit* unit) { (void)unit; }
void pixlBtlMoveCut(BattleUnit* unit) { (void)unit; }
void BtlUnit_SetDispOffset(BattleUnit* u, f32 x, f32 y, f32 z) { u->displayOffset = (Vec){x, y, z}; }
void BtlUnit_SetRotate(BattleUnit* u, f32 x, f32 y, f32 z) { u->rotation = (Vec){x, y, z}; }
void BtlUnit_SetRotateOffset(BattleUnit* u, f32 x, f32 y, f32 z) { u->rotationOffset = (Vec){x, y, z}; }
void BtlUnit_SetScale(BattleUnit* u, f32 x, f32 y, f32 z) { u->scale = (Vec){x, y, z}; }
static BattleUnitPart sPart;
BattleUnitPart* BtlUnit_GetPartsPtr(BattleUnit* u, s32 n) { return (void)u, (void)n, &sPart; }

static void stoodStill(int worn) {
    static BattleUnit partner, foe;
    memset(&B, 0, sizeof(B));
    memset(&sWork, 0, sizeof(sWork));
    memset(&partner, 0, sizeof(partner));
    memset(&foe, 0, sizeof(foe));
    sGp.inBattle = 1;
    sGp.gsw[PORT_GSW_PM64_FIRST + 1] = (u8)worn;
    sPm64 = sPartners64 = 1;
    sPouch.partyData[1].flags = POUCH_PARTY_FLAG_JOINED;
    portMemberSetJoined(portMemberOfPm64(1));
    partner.unitId = 1;
    partner.currentKind = UNIT_GOOMBELLA;
    partner.scale = foe.scale = (Vec){1.0f, 1.0f, 1.0f};
    foe.unitId = 2;
    foe.currentKind = UNIT_GOOMBELLA + 100;
    sWork.units[1] = &partner;
    sWork.units[2] = &foe;
    portPartnerMoveBegin(&partner);
    /* (in the middle of it: he is up, swollen, tipped and half faded, his foe on its head) */
    partner.attackEventId = 3;
    sLive[3] = 1;
    partner.rotation.z = 70.0f;
    partner.scale = (Vec){1.5f, 1.5f, 1.5f};
    partner.displayOffset.y = 20.0f;
    sPart.color.a = 90;
    foe.rotation.z = 180.0f;
    B.id = 9;
    B.state = ST_SHARED;
    B.parts = 2;
    B.mySlot = 1;
    B.step = 4;
    B.topStep = 8;
    sPeer.valid = sPeer.inBattle = 1;
    sPeer.battleId = 9;
    followStillFrame(&sPeer);
    B.frame += FOLLOW_STILL_LONG_FRAMES + 1;
    followStillFrame(&sPeer);
    if (sLive[3] || partner.attackEventId != 0 || B.stillHeals != 1) {
        printf("FAILED a follower stood still: the move's script runs on\n");
        sBad++;
    }
    if (worn == 0) { /* (the game's own partner: as the game leaves her) */
        if (partner.rotation.z != 70.0f || foe.rotation.z != 180.0f) {
            printf("FAILED a follower stood still: the game's own partner touched\n");
            sBad++;
        }
    } else if (partner.rotation.z != 0.0f || partner.scale.x != 1.0f || partner.displayOffset.y != 0.0f ||
               sPart.color.a != 255 || foe.rotation.z != 0.0f) {
        printf("FAILED a follower stood still: tipped %g, size %g, up %g, alpha %d; the foe turned %g\n",
               (double)partner.rotation.z, (double)partner.scale.x, (double)partner.displayOffset.y, sPart.color.a,
               (double)foe.rotation.z);
        sBad++;
    }
    sGp.inBattle = 0;
    memset(&B, 0, sizeof(B));
    memset(&sWork, 0, sizeof(sWork));
}

/* a follower two steps and more behind plays a plain Jump, 390 frames in 6.5 s: its scripts are let be, though player 1's
   later steps are here. The same with player 1's game out of the battle is ended after 240 frames and 3 s: this game's
   battle ends as run away 8 s after that */
static void moveGoesOn(int out) {
    static BattleUnit mario;
    memset(&B, 0, sizeof(B));
    memset(&sWork, 0, sizeof(sWork));
    memset(&mario, 0, sizeof(mario));
    sGp.inBattle = 1;
    mario.currentKind = UNIT_MARIO;
    mario.attackEventId = 3;
    sLive[3] = 1;
    sWork.units[0] = &mario;
    B.id = 9;
    B.state = ST_SHARED;
    B.parts = 2;
    B.mySlot = 1;
    B.step = 23;
    B.topStep = 26;
    sPeer.valid = 1;
    sPeer.inBattle = !out;
    sPeer.seq = out ? SEQ_GAME : SEQ_BATTLE;
    sPeer.battleId = out ? 0 : 9;
    followStillFrame(&sPeer);
    B.frame += 390;
    sNowMs += 6500;
    followStillFrame(&sPeer);
    if (sLive[3] != !out || (int)B.stillHeals != out) {
        printf("FAILED a move that goes on, player 1 %s: its script %s\n", out ? "out of the battle" : "steps ahead",
               sLive[3] ? "runs" : "cut");
        sBad++;
    }
    sLive[3] = 0;
    sPeer.seq = 0;
    sGp.inBattle = 0;
    memset(&B, 0, sizeof(B));
    memset(&sWork, 0, sizeof(sWork));
}

/* player 2's game closed in the host's battle and opened again, a new session: the battle stays shared, players 1 and 2
   alone in it too, and their game, back in the room, is let into it under way. Not a versus fight: it ends there */
static void startedAgain(int parts, int versus) {
    Small s;
    int i;
    memset(&B, 0, sizeof(B));
    memset(&s, 0, sizeof(s));
    B.id = s.id = 9;
    B.state = ST_SHARED;
    B.iAmA = 1;
    B.versus = versus;
    B.parts = parts;
    for (i = 0; i < parts; i++) {
        B.slotPlayer[i] = i + 1;
    }
    sIsHost = 1;
    ssBattleSession(2, 1);
    sSentN = 0;
    s.kind = B_LATE;
    ssBattleRel(2, SS_R_BATTLE, (const uint8_t*)&s, sizeof(s));
    if (B.state != (versus ? ST_NONE : ST_SHARED) || (!versus && (!(B.leftMask & 2) || !(B.watchers & 2))) ||
        sSentN != !versus) {
        printf("FAILED player 2 of %d's game started again in a %s: state %d, left %x, watching %x, %d invitations\n", parts,
               versus ? "versus fight" : "shared battle", B.state, B.leftMask, B.watchers, sSentN);
        sBad++;
    }
    memset(&B, 0, sizeof(B));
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
    changes();
    for (i = 0; i < 32; i++) {
        takesRow(i & 1, i >> 1 & 1, i >> 2 & 1, i >> 3 & 1, i >> 4 & 1);
    }
    listShorter();
    stoodStill(1);
    stoodStill(0);
    moveGoesOn(0);
    moveGoesOn(1);
    startedAgain(2, 0);
    startedAgain(3, 0);
    startedAgain(2, 1);
    printf("battle_watch_test: %s (%d wrong)\n", sBad == 0 ? "ok" : "FAILED", sBad);
    return sBad != 0;
}
