/* Playing together (co-op): what Mario's player needs whoever plays him (docs/STATE_SYNC.md "The party's numbers",
 * "Lists"). Included by statesync_pc.c after the world's and the resync's parts.
 *
 * - The party's numbers: the host's current HP, FP and Star Power, its partners' HP and Luigi's, to every co-op guest
 *   as they change in the field (C_VITALS), and the badges the host's Mario wears (C_WEAR). A guest's game keeps its
 *   own at them, as it keeps the progress at the host's (worldPin).
 * - Lists: an item, badge, partner or stat list the host's game opens for a guest (the one playing Mario, or the one
 *   whose character began the talk) opens on that guest's screen too, and what they choose there is the choice
 *   (C_LIST). A list that can't be shown there is worked by the host's own controller, and the guest is told.
 *
 * All are new kinds of the co-op message (CoopMsg): a game that doesn't know them ignores them (0.7.0's), and plays
 * on as it did, the host's own controller working the lists. */
#include "manager/winmgr.h"
#include "statuswindow.h"
#include "port/resume.h"
#include "port/practice.h"
#include "port/replay.h"
#include "port/special_places.h"
#include "port/menu_buttons.h"
#ifdef TTYD_BACKEND_AURORA
#include "port/launcher_back.h"
#include "port/mode_lending.h"
#endif
#include "pmario_sound.h"

int portCoopTalkSeat(void);     /* second_player_pc.c: the seat (2-4) whose character's talk is up, 0 none */
void portShopPrizeCopy(int open); /* evt_shop.c: a shop's prize list, this guest's copy of it */
/* winmgr.c: a list whose rows another game can draw; that game's copy of it (its own rows are these) */
int portWinMgrSelectShareable(const WinMgrSelect* sel);
WinMgrSelect* portWinMgrSelectCopy(int type, int newItem, int cancelable, const WinMgrSelectItem* rows, int count, int cursor);

/* ---- the party's numbers ---- */

typedef struct Vitals {
    int hp, fp, sp;
    int part[9]; /* the partners' HP (1-7: [0..6]), then Brothers mode's Luigi's HP and FP */
} Vitals;

#define WEAR_MAX 200
typedef struct WearList {
    int n;
    uint16_t id[WEAR_MAX]; /* a badge and how many of it are worn */
    uint8_t count[WEAR_MAX];
} WearList;

static struct {
    /* the host */
    Vitals out;
    int outHave[SS_PLAYERS + 1]; /* that guest has out */
    unsigned outAt;
    WearList wear;
    int wearHave[SS_PLAYERS + 1];
    uint16_t wearEcho[SS_PLAYERS + 1]; /* that guest's newest badge change taken (or refused) here */
    CoopMsg badgeQ[16];                /* badge changes come while this game wasn't in its field */
    int badgeFrom[16], badgeN;
    /* a guest */
    Vitals in;
    int known, inBattle;
    int luigiSet; /* the word's HP and FP of Luigi taken here */
    WearList wearIn, wearNew; /* (New: its parts still coming) */
    int wearKnown, wearPart;
    uint16_t wearSeq, wearSeen;    /* its own badge changes: the newest sent, the newest the host answered */
    unsigned long long wearSentAt; /* ms */
    int wearAsked;                 /* the last change put a badge on (a refusal says why) */
} V;

static int vitalClamp(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static void vitalsRead(Vitals* v) {
    const PouchData* pd = pouchGetPtr();
    int i;
    memset(v, 0, sizeof(*v));
    v->hp = pd->currentHP;
    v->fp = pd->currentFP;
    v->sp = pd->currentSP;
    for (i = 1; i < 8; i++) {
        v->part[i - 1] = vitalClamp(pd->partyData[i].currentHP, 0, 1023);
    }
    if (portBrothersOn()) {
        int hp = 0, fp = 0;
        portBrothersGetStats(&hp, &fp);
        v->part[7] = vitalClamp(hp, 0, 1023);
        v->part[8] = vitalClamp(fp, 0, 1023);
    }
}

static void vitalsSend(int to) {
    CoopMsg m;
    int i;
    memset(&m, 0, sizeof(m));
    m.kind = C_VITALS;
    m.v[0] = V.out.hp;
    m.v[1] = V.out.fp;
    m.v[2] = V.out.sp;
    for (i = 0; i < 9; i++) {
        m.v[3 + i / 3] |= (int32_t)((unsigned)V.out.part[i] << (10 * (i % 3)));
    }
    coopSend(to, &m);
    V.outHave[to] = 1;
}

static void wearRead(WearList* w) {
    static uint8_t sCount[IDS];
    const PouchData* pd = pouchGetPtr();
    int i;
    memset(sCount, 0, sizeof(sCount));
    memset(w, 0, sizeof(*w));
    for (i = 0; i < MAX_BADGES; i++) {
        const int id = pd->equippedBadges[i];
        if (id > 0 && id < IDS && itemOk(L_BADGE, id) && sCount[id] < 31) { /* (a combined badge: that game's own) */
            sCount[id]++;
        }
    }
    for (i = 0; i < IDS && w->n < WEAR_MAX; i++) {
        if (sCount[i] != 0) {
            w->id[w->n] = (uint16_t)i;
            w->count[w->n++] = sCount[i];
        }
    }
}

#define WEAR_PER 10 /* badges in one message */
static void wearSend(int to) {
    const int parts = V.wear.n == 0 ? 1 : (V.wear.n + WEAR_PER - 1) / WEAR_PER;
    int part, k;
    for (part = 0; part < parts; part++) {
        CoopMsg m;
        memset(&m, 0, sizeof(m));
        m.kind = C_WEAR;
        m.v[0] = (int32_t)((uint32_t)part | (uint32_t)parts << 8 | (uint32_t)V.wearEcho[to] << 16);
        for (k = 0; k < WEAR_PER && part * WEAR_PER + k < V.wear.n; k++) {
            const int i = part * WEAR_PER + k;
            m.v[1 + k / 2] |= (int32_t)((uint32_t)(V.wear.id[i] | V.wear.count[i] << 11) << (16 * (k % 2)));
        }
        coopSend(to, &m);
    }
    V.wearHave[to] = 1;
}

/* the host's numbers are the field's own now (a shared battle's, a mode's lent loadout: not the party's yet) */
static int vitalsHostReady(void) {
    return portStateSyncCoopHost() && G.baseline && gp != NULL && G.seq == SEQ_GAME && !gp->inBattle &&
           !ssBattleBusy() && !modeHold();
}

/* the host: its numbers to that guest now (before the answer to what it did, so its screen never shows the old ones
   again for a moment) */
static void vitalsNow(int to) {
    int p;
    Vitals now;
    vitalsRead(&now);
    if (memcmp(&now, &V.out, sizeof(now)) != 0) {
        for (p = 0; p <= SS_PLAYERS; p++) {
            V.outHave[p] = 0;
        }
        V.out = now;
    }
    vitalsSend(to);
}

static void badgeQueue(int from, const CoopMsg* m) {
    if (V.badgeN == (int)(sizeof(V.badgeQ) / sizeof(V.badgeQ[0]))) {
        return; /* (full: this one stays unanswered here, and the host's list, sent next, takes it back there) */
    }
    V.badgeQ[V.badgeN] = *m;
    V.badgeFrom[V.badgeN++] = from;
}

static void partyHostFrame(void) {
    Vitals now;
    WearList wear;
    int p;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (!coopPlayer(p)) {
            V.outHave[p] = V.wearHave[p] = 0; /* (a new one, or one back: told again) */
        }
    }
    if (!vitalsHostReady()) {
        if (gp->inBattle || ssBattleBusy()) {
            memset(V.outHave, 0, sizeof(V.outHave)); /* (a guest forgets them in a battle: said again after it) */
        }
        return;
    }
    if (V.badgeN > 0 && !seqCheckSeq()) {
        const int n = V.badgeN;
        int i;
        V.badgeN = 0;
        for (i = 0; i < n; i++) {
            gotUse(V.badgeFrom[i], &V.badgeQ[i]);
        }
    }
    vitalsRead(&now);
    if (memcmp(&now, &V.out, sizeof(now)) != 0 && G.frame - V.outAt >= 6) { /* (a bar that fills: a few words) */
        V.out = now;
        V.outAt = G.frame;
        memset(V.outHave, 0, sizeof(V.outHave));
        ssLog("co-op: the party now HP %d, FP %d, star power %d: to the guests", now.hp, now.fp, now.sp);
    }
    wearRead(&wear);
    if (memcmp(&wear, &V.wear, sizeof(wear)) != 0) {
        V.wear = wear;
        memset(V.wearHave, 0, sizeof(V.wearHave));
        ssLog("co-op: Mario's worn badges (%d kinds): to the guests", wear.n);
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (!coopPlayer(p)) {
            continue;
        }
        if (!V.outHave[p]) {
            vitalsSend(p);
        }
        if (!V.wearHave[p]) {
            wearSend(p);
        }
    }
}

static void vitalsGot(int from, const CoopMsg* m) {
    int i;
    if (from != 1 || ssNetIsHost()) {
        return;
    }
    V.luigiSet = 0;
    V.in.hp = m->v[0];
    V.in.fp = m->v[1];
    V.in.sp = m->v[2];
    for (i = 0; i < 9; i++) {
        V.in.part[i] = (int)(((uint32_t)m->v[3 + i / 3] >> (10 * (i % 3))) & 1023u);
    }
    V.known = 1;
}

static void wearGot(int from, const CoopMsg* m) {
    const int part = m->v[0] & 0xFF, parts = (m->v[0] >> 8) & 0xFF;
    int k;
    if (from != 1 || ssNetIsHost()) {
        return;
    }
    if (parts < 1 || parts > WEAR_MAX / WEAR_PER || part >= parts || (part != 0 && part != V.wearPart)) {
        static int sSaid;
        if (!sSaid) {
            sSaid = 1;
            ssLog("co-op: a list of worn badges out of order (part %d of %d): dropped", part, parts);
        }
        V.wearPart = 0;
        return;
    }
    if (part == 0) {
        memset(&V.wearNew, 0, sizeof(V.wearNew));
    }
    for (k = 0; k < WEAR_PER; k++) {
        const uint32_t e = ((uint32_t)m->v[1 + k / 2] >> (16 * (k % 2))) & 0xFFFFu;
        const int id = (int)(e & 0x7FFu), count = (int)(e >> 11);
        if (count > 0 && id < IDS && itemOk(L_BADGE, id) && V.wearNew.n < WEAR_MAX) {
            V.wearNew.id[V.wearNew.n] = (uint16_t)id;
            V.wearNew.count[V.wearNew.n++] = (uint8_t)count;
        }
    }
    V.wearPart = part + 1;
    if (V.wearPart == parts) {
        V.wearIn = V.wearNew;
        V.wearPart = 0;
        V.wearKnown = 1;
        V.wearSeen = (uint16_t)((uint32_t)m->v[0] >> 16);
    }
}

/* a guest playing Mario wore a badge or took one off (portStateSyncCoopBadgeWorn): its number, for the host's list to
   say it is counted in */
static uint32_t wearChanged(int on) {
    if (++V.wearSeq == 0) {
        V.wearSeq = 1;
    }
    V.wearSentAt = ssNetMs();
    V.wearAsked = on;
    return V.wearSeq;
}

/* the host's word on a badge change: its number, and the list as it is here, whatever came of it */
static void wearAnswer(int from, uint32_t seq) {
    if (from >= 2 && from <= SS_PLAYERS) {
        V.wearEcho[from] = (uint16_t)seq;
        V.wearHave[from] = 0;
    }
}

#define WEAR_WAIT_MS 4000 /* this guest's own change shown this long without the host's word */

/* a guest, with the world's pin: the party's numbers and the worn badges as the host's (worldPinFrame) */
static void partyPin(void) {
    PouchData* pd = pouchGetPtr();
    int i, holds = 0;
    if (gp == NULL || gp->inBattle || !portStateSyncCoopGuest()) {
        return;
    }
    if (V.wearKnown && (V.wearSeen == V.wearSeq || ssNetMs() - V.wearSentAt > WEAR_WAIT_MS)) {
        static uint8_t sWant[IDS];
        int changed = 0, off = 0;
        memset(sWant, 0, sizeof(sWant));
        for (i = 0; i < V.wearIn.n; i++) {
            sWant[V.wearIn.id[i]] = V.wearIn.count[i];
        }
        for (i = 0; i < MAX_BADGES; i++) {
            const int id = pd->equippedBadges[i];
            if (id == 0) {
                continue;
            }
            if (id > 0 && id < IDS && sWant[id] > 0 && pd->badges[i] == id) {
                sWant[id]--;
            } else if (!(id > 0 && portBadgeComboIs(id) >= 0)) {
                pd->equippedBadges[i] = 0;
                changed++;
                off++;
            }
        }
        for (i = 0; i < MAX_BADGES; i++) {
            const int id = pd->badges[i];
            if (id > 0 && id < IDS && sWant[id] > 0 && pd->equippedBadges[i] == 0) {
                pd->equippedBadges[i] = (s16)id;
                sWant[id]--;
                changed++;
            }
        }
        if (changed > 0) {
            pouchReviseMarioParam();
            pouchRevisePartyParam();
            ssLog("co-op: %d worn badges here as the host's Mario wears them (BP left %d)", changed, pd->availableBP);
            if (off > 0 && V.wearAsked && ssNetMs() - V.wearSentAt < WEAR_WAIT_MS) {
                portCoopNotice("Not enough BP to wear it."); /* (this player's own, refused there) */
            }
        }
        V.wearAsked = V.wearAsked && V.wearSeen != V.wearSeq;
    }
    for (i = 0; i < ACT_PENDING; i++) {
        holds |= FA.pend[i].id != 0 && FA.pend[i].kind == PORT_COOP_ACT_ITEM; /* (this game's own item on its way) */
    }
    if (V.known && !holds) {
        const int hp = vitalClamp(V.in.hp, 1, pd->maximumHP), fp = vitalClamp(V.in.fp, 0, pd->maximumFP),
                  sp = vitalClamp(V.in.sp, 0, pd->maximumSP);
        if (pd->currentHP != hp || pd->currentFP != fp || pd->currentSP != sp) {
            ssLog("co-op: the party here HP %d, FP %d, star power %d, as the host's (were %d, %d, %d)", hp, fp, sp,
                  pd->currentHP, pd->currentFP, pd->currentSP);
            pd->currentHP = (s16)hp;
            pd->currentFP = (s16)fp;
            pd->currentSP = (s16)sp;
        }
        for (i = 1; i < 8; i++) {
            PouchPartyData* d = &pd->partyData[i];
            if (d->flags & POUCH_PARTY_FLAG_JOINED) {
                d->currentHP = (s16)vitalClamp(V.in.part[i - 1], 0, d->maximumHP);
            }
        }
        if (portBrothersOn()) {
            int bHp = 0, bFp = 0;
            portBrothersGetStats(&bHp, &bFp);
            if ((V.in.part[7] != 0 || V.in.part[8] != 0) && (bHp != V.in.part[7] || bFp != V.in.part[8])) {
                if (!V.luigiSet) { /* (once a word: a maximum that differs here never fights it) */
                    V.luigiSet = 1;
                    portBrothersSetStats(V.in.part[7], V.in.part[8]);
                }
            }
        }
    }
}

/* ---- lists: an item, badge, partner or stat list open in the host's game, chosen from by a guest ---- */

/* C_LIST: v[0] the list's number (low 16 bits) and the word (high): the host's OPEN (v[1] its type, v[2] the new item,
   v[3] its rows, v[4] 1: B backs out, v[5] the cursor), ROWS (v[1] the first, v[2..5] four rows: flags << 16 | id),
   CLOSE, HERE (it can't be shown there: the host chooses) and PRIZES (a shop's prize list, v[1] open); the guest's SHOWN (it's up there), AT (v[1] the
   cursor), PICK (v[1] the row, v[2] its id) and BACK. A page (portStateSyncPage; its number in place of the list's): the
   host's PAGE (v[1..5] its numbers) and PAGE_OFF, the guest's PAGE_SHOWN */
enum { L_W_OPEN = 1, L_W_ROWS, L_W_CLOSE, L_W_HERE, L_W_SHOWN, L_W_AT, L_W_PICK, L_W_BACK, L_W_PRIZES, L_W_PAGE, L_W_PAGE_OFF,
       L_W_PAGE_SHOWN };
#define LIST_ROWS 220 /* (a full badge case, 200, and a new one) */
#define LIST_WAIT_FRAMES 90 /* the guest's screen has it by then, or the host's own controller works it */
#define IDLE_MS 12000       /* Mario's player pressed nothing this long in a scene: the host's own controller counts too */

static struct {
    /* the host */
    WinMgrSelect* sel;
    int id, to;     /* the list open now, and the guest it's open for (0 none) */
    int here;       /* the host's own controller works it */
    int shown;      /* it's up on that guest's screen */
    int answer;     /* 1 picked (row), 2 backed out */
    int row;
    unsigned at;
    unsigned long long heard; /* ms: that guest's hand last moved on it */
    int idle;                 /* said: it hasn't for a while */
    unsigned long long moved; /* ms: Mario's player last pressed something, or walked free (hostWorksMario) */
    int handUntil; /* G.frame: the host's own controller is Mario's this long (coopApplyPad) */
    /* the guest */
    WinMgrSelect* mine;
    int mineId, sent, at_;
    int got, newItem, type, rows, cancel; /* the one coming (got: rows had so far + 1; 0 none) */
    WinMgrSelectItem row_[LIST_ROWS];
} LS;

static void listSay(int to, int id, int word, int a, int b) {
    CoopMsg m;
    memset(&m, 0, sizeof(m));
    m.kind = C_LIST;
    m.v[0] = (int32_t)((uint32_t)id | (uint32_t)word << 16);
    m.v[1] = a;
    m.v[2] = b;
    coopSend(to, &m);
}

/* the guest a list open in the host's game now is for: the one whose character's talk is up, else Mario's player; 0:
   the host's own (its controller, as ever) */
static int listReader(void) {
    const int talk = portCoopTalkSeat();
    const int s = talk >= 2 && talk <= 4 ? talk : 1;
    const int p = holder(s);
    if (!portStateSyncCoopHost() || gp == NULL || gp->inBattle || p < 2 || !coopPlayer(p) || seatSub(s) ||
        ssPlayerAway(p)) {
        return 0;
    }
    return p;
}

static void listOpenSend(const WinMgrSelect* sel) {
    CoopMsg m;
    int i, k;
    memset(&m, 0, sizeof(m));
    m.kind = C_LIST;
    m.v[0] = (int32_t)((uint32_t)LS.id | (uint32_t)L_W_OPEN << 16);
    m.v[1] = sel->type;
    m.v[2] = sel->newItem;
    m.v[3] = sel->numItems;
    m.v[4] = (sel->flags & WINMGR_SELECT_CANCELABLE) != 0;
    m.v[5] = sel->cursor;
    coopSend(LS.to, &m);
    for (i = 0; i < sel->numItems; i += 4) {
        memset(&m, 0, sizeof(m));
        m.kind = C_LIST;
        m.v[0] = (int32_t)((uint32_t)LS.id | (uint32_t)L_W_ROWS << 16);
        m.v[1] = i;
        for (k = 0; k < 4 && i + k < sel->numItems; k++) {
            m.v[2 + k] = (int32_t)((uint32_t)sel->items[i + k].flags << 16 | sel->items[i + k].id);
        }
        coopSend(LS.to, &m);
    }
}

/* the host's own controller works this page (a list its guest can't see, the name's letters): Mario's meanwhile */
static void handToHost(void) {
    LS.handUntil = (int)G.frame + 2;
}

static int hostHasHand(void) {
    return LS.handUntil != 0 && (int)G.frame <= LS.handUntil;
}

int portStateSyncListFrame(WinMgrSelect* sel) {
    const int to = listReader();
    if (!G.on || !ssNetIsHost()) {
        return 1; /* (this game's own, a guest's copy too: chosen from here) */
    }
    if (LS.sel != sel) {
        if (LS.sel != NULL && LS.to != 0) {
            listSay(LS.to, LS.id, L_W_CLOSE, 0, 0);
        }
        LS.sel = sel;
        LS.to = 0;
        LS.answer = 0;
    }
    if (LS.to != to) {
        /* (new, or Mario's player went or came meanwhile) */
        if (LS.to != 0) {
            listSay(LS.to, LS.id, L_W_CLOSE, 0, 0);
            ssLog("list %d: player %d no longer chooses", LS.id, LS.to);
        }
        LS.to = to;
        LS.answer = 0;
        LS.shown = 0;
        LS.at = G.frame;
        if (to == 0) {
            return 1;
        }
        LS.id = LS.id >= 0xFFFF ? 1 : LS.id + 1;
        LS.here = sel->numItems < 1 || sel->numItems > LIST_ROWS || !portWinMgrSelectShareable(sel);
        if (LS.here) {
            listSay(to, LS.id, L_W_HERE, 0, 0);
        } else {
            listOpenSend(sel);
        }
        ssLog("list %d: type %d, %d rows, for player %d (%s)", LS.id, (int)sel->type, (int)sel->numItems, to,
              LS.here ? "can't be shown there: the host's own controller" : "shown there");
    }
    if (to == 0) {
        return 1;
    }
    if (LS.answer != 0) {
        if (LS.answer == 1) {
            sel->cursor = LS.row;
        } else {
            sel->flags |= WINMGR_SELECT_CANCELED;
        }
        LS.answer = 0;
        LS.sel = NULL;
        LS.to = 0;
        return 2; /* (chosen there: closes) */
    }
    if (!LS.here && !LS.shown && G.frame - LS.at > LIST_WAIT_FRAMES) {
        LS.here = 1;
        listSay(to, LS.id, L_W_HERE, 0, 0);
        ssLog("list %d: not up on player %d's screen: the host's own controller works it", LS.id, to);
    }
    if (LS.here || (LS.shown && ssNetMs() - LS.heard > IDLE_MS)) {
        /* (a list never chosen from there: whoever is first, the guest's own choice still counts) */
        if (!LS.here && !LS.idle) {
            LS.idle = 1;
            ssLog("list %d: player %d hasn't moved in it for a while: the host's own controller works it too", LS.id, to);
        }
        handToHost();
        return 1;
    }
    if (LS.shown && LS.row >= 0 && LS.row < sel->numItems && LS.row != sel->cursor) {
        sel->cursor = LS.row; /* (their hand, here too) */
        if (sel->cursor < sel->scrollTop) {
            sel->scrollTop = sel->cursor;
        } else if (sel->cursor > sel->scrollTop + 7) {
            sel->scrollTop = sel->cursor - 7;
        }
    }
    return 0;
}

/* a list freed in the host's game (winMgrSelectDelete), chosen from or not; or this guest's own copy */
void portStateSyncListGone(const WinMgrSelect* sel) {
    if (LS.sel == sel) {
        if (LS.to != 0 && G.on && ssNetIsHost()) {
            listSay(LS.to, LS.id, L_W_CLOSE, 0, 0);
        }
        LS.sel = NULL;
        LS.to = 0;
    }
    if (LS.mine == sel) {
        LS.mine = NULL;
    }
}

void portStateSyncPrizeList(int open) {
    static int sTo;
    if (!G.on || !ssNetIsHost()) {
        sTo = 0;
        return;
    }
    if (open) {
        sTo = listReader();
    }
    if (sTo != 0) {
        listSay(sTo, 0, L_W_PRIZES, open, 0);
        ssLog("co-op: the shop's prize list %s player %d's screen", open ? "on" : "off", sTo);
    }
    if (!open) {
        sTo = 0;
    }
}

static int listGuestUp(void) {
    return LS.mine != NULL;
}

/* the guest: its copy closed (the host's gone, or this game can't show it any more); at once: with no closing */
static void listGuestClose(int now) {
    WinMgrSelect* sel = LS.mine;
    int i;
    LS.got = 0;
    if (sel == NULL) {
        return;
    }
    LS.sent = 1;
    if (!now && sel->state == 1) {
        sel->state = 2; /* (closes as one chosen from does, then listGuestFrame frees it) */
        return;
    }
    if (!now && sel->state > 1) {
        return;
    }
    if (sel->state == 1) {
        statusWinForceOff();
    }
    if (sel->state < 4) {
        for (i = 0; i < sel->numDescriptors; i++) {
            winMgrDelete(sel->descriptorId[i]);
        }
    }
    LS.mine = NULL;
    winMgrSelectDelete(sel);
    portJohoyaCopy(0);
}

/* rows a list of this type can hold, from another player: ids this game's tables have */
static int listRowOk(int type, int id) {
    if (type >= 6 && type <= 8) {
        return id >= 0 && id < 7;
    }
    if (type == 9 || type == 10) {
        return id >= 0 && id < 3;
    }
    if (type == 17 || type == 18) {
        return id >= 0 && id < 13 * 8; /* (a tale: its place in the list; portJohoyaCopy has as many) */
    }
    if (type == 0) {
        return id > 0 && id < IDS && (itemOk(L_KEY, id) || itemOk(L_HELD, id));
    }
    return id > 0 && id < IDS && (itemOk(L_KEY, id) || itemOk(L_HELD, id) || itemOk(L_BADGE, id));
}

/* ---- pages: drawn on a guest's screen from the host's few numbers ---- */

#define PAGE_WAIT_FRAMES 90  /* the guest's screen has it by then, or the host's own controller works it */
#define PAGE_AGAIN_FRAMES 60 /* said again this often, changed or not */
#define PAGE_LOST_FRAMES 240 /* not heard of this long: gone */

static struct {
    /* the host */
    int v[SS_PAGES][5];
    int up[SS_PAGES], to[SS_PAGES]; /* up here; the guest it's for (0 all of them) */
    int shown[SS_PAGES];            /* up on that guest's screen */
    unsigned at[SS_PAGES], sent[SS_PAGES], opened[SS_PAGES];
    /* a guest */
    int in[SS_PAGES][5];
    int have[SS_PAGES], said[SS_PAGES];
    unsigned heard[SS_PAGES];
} PG;

static const char* pageName(int page) {
    static const char* const kName[] = {"", "the Trouble Center's board", "a name to enter", "the slot machines",
                                        "the ranking board", "the ranking board (2)", "the ranking board (3)",
                                        "the count of Piantas", "the count of coins", "an item got",
                                        "a scene's fade"};
    return page > 0 && page < SS_PAGES ? kName[page] : "a page";
}

static void pageSay(int page, int word, const int* v) {
    CoopMsg m;
    int p;
    memset(&m, 0, sizeof(m));
    m.kind = C_LIST;
    m.v[0] = (int32_t)((uint32_t)page | (uint32_t)word << 16);
    if (v != NULL) {
        memcpy(&m.v[1], v, 5 * sizeof(int));
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (coopPlayer(p) && (PG.to[page] == 0 || PG.to[page] == p)) {
            coopSend(p, &m);
        }
    }
}

static void pageOff(int page) {
    if (PG.up[page]) {
        pageSay(page, L_W_PAGE_OFF, NULL);
        PG.up[page] = PG.shown[page] = 0;
        ssLog("page: %s gone here", pageName(page));
    }
}

void portStateSyncPage(int page, const int v[5]) {
    int to = 0;
    if (page <= 0 || page >= SS_PAGES || !portStateSyncCoopHost()) {
        return;
    }
    if (page == SS_PAGE_BOARD || page == SS_PAGE_NAME) {
        to = listReader();
        if (to == 0) {
            pageOff(page);
            return; /* (the host's own) */
        }
    }
    if (PG.up[page] && PG.to[page] != to) {
        pageOff(page);
    }
    if (!PG.up[page]) {
        PG.up[page] = 1;
        PG.to[page] = to;
        PG.shown[page] = 0;
        PG.opened[page] = G.frame;
        PG.sent[page] = 0;
        ssLog("page: %s here: on %s too", pageName(page), to != 0 ? "that guest's screen" : "every screen");
    }
    PG.at[page] = G.frame;
    if (PG.sent[page] == 0 || v[0] != PG.v[page][0] || G.frame - PG.sent[page] >= PAGE_AGAIN_FRAMES ||
        (memcmp(v, PG.v[page], sizeof(PG.v[page])) != 0 && G.frame - PG.sent[page] >= 4)) {
        memcpy(PG.v[page], v, sizeof(PG.v[page]));
        PG.sent[page] = G.frame;
        pageSay(page, L_W_PAGE, v);
    }
    if (to != 0 && !PG.shown[page] && G.frame - PG.opened[page] > PAGE_WAIT_FRAMES) {
        portStateSyncHostPage(pageName(page)); /* (an older game, or one that can't show it) */
    }
}

static void pageGot(int from, int page, int word, const CoopMsg* m) {
    if (page <= 0 || page >= SS_PAGES) {
        return;
    }
    if (ssNetIsHost()) {
        if (word == L_W_PAGE_SHOWN && PG.up[page] && PG.to[page] == from && !PG.shown[page]) {
            PG.shown[page] = 1;
            ssLog("page: %s up on player %d's screen", pageName(page), from);
        }
        return;
    }
    if (from != 1) {
        return;
    }
    if (word == L_W_PAGE) {
        memcpy(PG.in[page], &m->v[1], sizeof(PG.in[page]));
        PG.have[page] = 1;
        PG.heard[page] = G.frame;
    } else if (word == L_W_PAGE_OFF) {
        PG.have[page] = 0;
    }
}

/* a guest, each frame: the pages up in the host's game drawn here (ok 0: this game is leaving its field) */
static void pagesGuestFrame(int ok) {
    const int here = ok && present(1) && !strcmp(G.pl[1].info.map, gp->currentMapName);
    int page, shown[SS_PAGES];
    for (page = 1; page < SS_PAGES; page++) {
        if (!here || G.frame - PG.heard[page] > PAGE_LOST_FRAMES) {
            PG.have[page] = 0;
        }
        shown[page] = PG.have[page];
    }
    shown[SS_PAGE_BOARD] = rel_gor__portIraiCopy(PG.have[SS_PAGE_BOARD] ? PG.in[SS_PAGE_BOARD] : NULL);
    shown[SS_PAGE_NAME] = portNameEntryCopy(PG.have[SS_PAGE_NAME] ? PG.in[SS_PAGE_NAME] : NULL);
    shown[SS_PAGE_SLOTS] = rel_gor__portSlotsCopy(PG.have[SS_PAGE_SLOTS] ? PG.in[SS_PAGE_SLOTS] : NULL);
    shown[SS_PAGE_RANK] = rel_gor__portRankCopy(PG.have[SS_PAGE_RANK] && PG.have[SS_PAGE_RANK1] && PG.have[SS_PAGE_RANK2]
                                           ? (const int(*)[5]) & PG.in[SS_PAGE_RANK]
                                           : NULL);
    shown[SS_PAGE_RANK1] = shown[SS_PAGE_RANK2] = 0; /* (parts of the first) */
    shown[SS_PAGE_GOT] = portItemGotCopy(PG.have[SS_PAGE_GOT] ? PG.in[SS_PAGE_GOT] : NULL);
    shown[SS_PAGE_FADE] =
        portFadeShareCopy(PG.have[SS_PAGE_FADE] && ssScenePulled() && ok ? PG.in[SS_PAGE_FADE] : NULL);
    shown[SS_PAGE_COINS] = portCoinWinCopy(PG.have[SS_PAGE_COINS] ? PG.in[SS_PAGE_COINS] : NULL);
    shown[SS_PAGE_TOKENS] = portTokensCopy(PG.have[SS_PAGE_TOKENS] ? PG.in[SS_PAGE_TOKENS] : NULL);
    if (shown[SS_PAGE_BOARD] || shown[SS_PAGE_NAME]) {
        portMenuMark(1); /* (B backs out on every controller) */
    }
    for (page = 1; page < SS_PAGES; page++) {
        if (shown[page] && !PG.said[page]) {
            listSay(1, page, L_W_PAGE_SHOWN, 0, 0);
            ssLog("page: %s here as the host's game has it", pageName(page));
        } else if (!shown[page] && PG.said[page]) {
            ssLog("page: %s gone", pageName(page));
        }
        PG.said[page] = shown[page];
    }
}

static void listGot(int from, const CoopMsg* m) {
    const int id = m->v[0] & 0xFFFF, word = (m->v[0] >> 16) & 0xFF;
    int k;
    if (word >= L_W_PAGE && word <= L_W_PAGE_SHOWN) {
        pageGot(from, id, word, m);
        return;
    }
    if (ssNetIsHost()) {
        const WinMgrSelect* sel = LS.sel;
        if (sel == NULL || LS.to != from || id != LS.id || from < 2) {
            return; /* (one closed meanwhile) */
        }
        switch (word) {
            case L_W_SHOWN:
                LS.shown = 1;
                LS.here = LS.idle = 0;
                LS.heard = ssNetMs();
                if (from == holder(1) && LS.moved != 0 && LS.heard - LS.moved > IDLE_MS) {
                    LS.heard -= IDLE_MS - 3000; /* (idle already before it opened: three seconds more) */
                }
                LS.row = sel->cursor;
                ssLog("list %d: up on player %d's screen", id, from);
                break;
            case L_W_AT:
                if (m->v[1] >= 0 && m->v[1] < sel->numItems) {
                    LS.row = m->v[1];
                    LS.heard = LS.moved = ssNetMs();
                }
                break;
            case L_W_PICK:
                if (m->v[1] < 0 || m->v[1] >= sel->numItems || sel->items[m->v[1]].id != (m->v[2] & 0xFFFF) ||
                    (sel->items[m->v[1]].flags & WINMGR_ITEM_DISABLED) || sel->state != 1) {
                    ssLog("list %d: player %d chose row %d: not one to choose here: asked again", id, from,
                          (int)m->v[1]);
                    LS.to = 0; /* (opened there again, as it is here) */
                    break;
                }
                LS.answer = 1;
                LS.row = m->v[1];
                ssLog("list %d: player %d chose row %d (%d)", id, from, LS.row, (int)sel->items[LS.row].id);
                break;
            case L_W_BACK:
                if (sel->flags & WINMGR_SELECT_CANCELABLE) {
                    LS.answer = 2;
                    ssLog("list %d: player %d backed out", id, from);
                }
                break;
            default:
                break;
        }
        return;
    }
    if (from != 1) {
        return;
    }
    switch (word) {
        case L_W_HERE:
            listGuestClose(0);
            portCoopNotice("The host makes this choice.");
            ssLog("list %d: the host chooses from it there", id);
            break;
        case L_W_PRIZES:
            if (m->v[1] == 0 || (portStateSyncCoopGuest() && gp != NULL && G.seq == SEQ_GAME && !seqCheckSeq())) {
                portShopPrizeCopy(m->v[1] != 0);
            }
            break;
        case L_W_CLOSE:
            if (id == LS.mineId) {
                listGuestClose(0);
            }
            break;
        case L_W_OPEN:
            listGuestClose(1);
            if (m->v[1] < -1 || m->v[1] > 18 || m->v[3] < 1 || m->v[3] > LIST_ROWS || m->v[2] < 0 || m->v[2] >= IDS ||
                (m->v[2] != 0 && !listRowOk(1, m->v[2]))) {
                ssLog("list %d: not one this game can show (type %d, %d rows): dropped", id, (int)m->v[1],
                      (int)m->v[3]);
                break;
            }
            LS.mineId = id;
            LS.type = m->v[1];
            LS.newItem = m->v[2];
            LS.rows = m->v[3];
            LS.cancel = m->v[4] != 0;
            LS.at_ = m->v[5] >= 0 && m->v[5] < LS.rows ? m->v[5] : 0;
            LS.got = 1;
            break;
        case L_W_ROWS:
            if (LS.got == 0 || id != LS.mineId || m->v[1] != LS.got - 1) {
                break;
            }
            for (k = 0; k < 4 && LS.got <= LS.rows; k++) {
                const int item = m->v[2 + k] & 0xFFFF;
                if (!listRowOk(LS.type, item)) {
                    ssLog("list %d: row %d (%d) isn't one of this game's: dropped", id, LS.got - 1, item);
                    LS.got = 0;
                    return;
                }
                LS.row_[LS.got - 1].id = (u16)item;
                LS.row_[LS.got - 1].flags = (u16)(((uint32_t)m->v[2 + k] >> 16) &
                                                  (WINMGR_ITEM_GRAY | WINMGR_ITEM_DISABLED | WINMGR_ITEM_EQUIPPED |
                                                   WINMGR_ITEM_OVER_CAP));
                LS.got++;
            }
            break;
        default:
            break;
    }
}

/* the guest each frame: the host's list opened here once it's all come, its choice sent, closed */
static void listGuestFrame(void) {
    const int ok = portStateSyncCoopGuest() && gp != NULL && G.seq == SEQ_GAME && !seqCheckSeq() && !gp->inBattle;
    if (!ok) {
        listGuestClose(1);
        portShopPrizeCopy(0);
        pagesGuestFrame(0);
        return;
    }
    pagesGuestFrame(1);
    if (LS.mine == NULL && LS.got == LS.rows + 1 && LS.got > 1 && !winCheck()) {
        LS.got = 0;
        if (LS.type >= 17 && portJohoyaCopy(LS.type) != LS.rows) {
            ssLog("list %d: not the tales this game has (%d there): the host's", LS.mineId, LS.rows);
            portJohoyaCopy(0);
            return;
        }
        LS.mine = portWinMgrSelectCopy(LS.type, LS.newItem, LS.cancel, LS.row_, LS.rows, LS.at_);
        LS.sent = 0;
        listSay(1, LS.mineId, L_W_SHOWN, 0, 0);
        ssLog("list %d: the host's list here: type %d, %d rows%s", LS.mineId, LS.type, LS.rows,
              LS.newItem ? ", a new item" : "");
    }
    if (LS.mine == NULL) {
        return;
    }
    {
        /* tests: $TTYD_SYNC_LIST_PICK=<row>[,<row>...] (b: back) chosen a second after each list is up here */
        static const char* sNext;
        static int sRead, sFor, sWait;
        if (!sRead) {
            sRead = 1;
            sNext = getenv("TTYD_SYNC_LIST_PICK");
        }
        if (sNext != NULL && *sNext != '\0' && LS.mine->state == 1 && !LS.sent) {
            sWait = sFor == LS.mineId ? sWait + 1 : 0;
            sFor = LS.mineId;
            if (sWait == 60) {
                if (*sNext == 'b') {
                    LS.mine->flags |= WINMGR_SELECT_CANCELED;
                } else {
                    LS.mine->cursor = vitalClamp(atoi(sNext), 0, LS.mine->numItems - 1);
                }
                LS.mine->state = 2;
                sNext = strchr(sNext, ',') != NULL ? strchr(sNext, ',') + 1 : "";
            }
        }
    }
    if (!LS.sent && LS.mine->state >= 2) {
        LS.sent = 1;
        if (LS.mine->flags & WINMGR_SELECT_CANCELED) {
            listSay(1, LS.mineId, L_W_BACK, 0, 0);
        } else {
            listSay(1, LS.mineId, L_W_PICK, LS.mine->cursor, LS.mine->items[LS.mine->cursor].id);
        }
        ssLog("list %d: chosen here: %s %d", LS.mineId,
              (LS.mine->flags & WINMGR_SELECT_CANCELED) ? "back, from row" : "row", (int)LS.mine->cursor);
    } else if (!LS.sent && LS.at_ != LS.mine->cursor) {
        LS.at_ = LS.mine->cursor;
        listSay(1, LS.mineId, L_W_AT, LS.at_, 0);
    }
    if (LS.mine->flags & WINMGR_SELECT_DONE) {
        WinMgrSelect* sel = LS.mine;
        LS.mine = NULL;
        winMgrSelectDelete(sel);
        portJohoyaCopy(0);
    }
}

void portStateSyncHostPage(const char* what) {
    static unsigned sAt;
    static int sTo;
    const int to = G.on && ssNetIsHost() ? listReader() : 0;
    if (to != 0) {
        handToHost();
        if (sTo != to || G.frame - sAt > 30) {
            listSay(to, 0, L_W_HERE, 0, 0);
            ssLog("co-op: %s: the host's own controller works it (player %d told)", what, to);
        }
        sAt = G.frame;
    }
    sTo = to;
}

/* the host each frame: the name's letters (evt_win_nameent_on), and the pages closed since */
static void pagesHostFrame(void) {
    int v[5], page;
    if (portNameEntryState(v)) {
        portStateSyncPage(SS_PAGE_NAME, v);
    }
    if (portItemGotState(v)) {
        portStateSyncPage(SS_PAGE_GOT, v);
    }
    if (ssSceneOn() && portFadeShareState(v)) {
        portStateSyncPage(SS_PAGE_FADE, v);
    }
    if (portCoinWinState(v)) {
        portStateSyncPage(SS_PAGE_COINS, v);
    }
    if (portTokensState(v)) {
        portStateSyncPage(SS_PAGE_TOKENS, v);
    }
    for (page = 1; page < SS_PAGES; page++) {
        if (PG.up[page] && G.frame - PG.at[page] > 2) {
            pageOff(page);
        }
    }
}

/* the host, as the controllers are read: 1 when its own controller counts as Mario's too though a guest plays him: a
   page only the host's screen has (alone: *only), or a scene or talk whose player has pressed nothing for a while (a
   guest who put the pad down never holds the host in a text box) */
static int hostWorksMario(int* only) {
    static int sWho, sSaid;
    const int p = holder(1);
    const unsigned long long now = ssNetMs();
    *only = 0;
    if (p < 2) {
        sWho = 0;
        return 0;
    }
    if (hostHasHand()) {
        *only = 1;
        return 1;
    }
    if (sWho != p || marioChkKey() || C.in[p].cur.button != 0 || abs(C.in[p].cur.sx) > 30 || abs(C.in[p].cur.sy) > 30) {
        sWho = p; /* (counted from the scene's start; a stick's own drift is no press) */
        LS.moved = now;
        sSaid = 0;
    }
    if (now - LS.moved < IDLE_MS || LS.to != 0) {
        return 0;
    }
    if (!sSaid) {
        sSaid = 1;
        ssLog("co-op: player %d (Mario) has pressed nothing for %d s in a scene: the host's controller counts too", p,
              IDLE_MS / 1000);
    }
    return 1;
}

/* the seat whose talk the host works now (handToHost): its player's presses don't count meanwhile (coopApplyPad) */
static int handTalkSeat(void) {
    const int s = hostHasHand() ? portCoopTalkSeat() : 0;
    return s >= 2 && s <= 4 && holder(s) != 1 ? s : 0;
}

/* ---- this player's own game, kept as it was when the host's world came ---- */

/* A guest's game holds the host's world from its first whole progress on, and "Back to your own adventure" loaded the
   card's file: everything since its last save was gone, without a word. So the game as it stands is kept (a snapshot,
   as autosave's) while it's still the player's own, and that is what they go back to (coop_save_pc.c, warp_pc.c) */
static void ownKeepTry(int last) {
    const int slot = coopOwnFile();
    const int inside = portTripIndoors(); /* (a house shown on walking in, a cabin of the Excess Express) */
    int unsaved = 1;
    if (sHostWorld || slot < 0 || gp == NULL || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle || modeHold() ||
        portSpecialLending() || portPracticeTainted() || portReplayActive() ||
        !((marioChkKey() && marioChkCtrl()) || winCheck())) {
        if (last && !sHostWorld && slot >= 0 && !portCoopOwnKept(slot)) {
            ssLog("co-op: this player's own game can't be kept as it is now: the card's file is what they go back to");
        }
        return;
    }
#ifdef TTYD_BACKEND_AURORA
    if (portModeLending()) {
        return;
    }
    unsaved = portLauncherBackUnsaved();
#endif
    if (portCoopOwnKeep(slot, unsaved, inside ? gp->beroEnterName : NULL) && last) {
        ssLog("co-op: this player's own game kept as it was (file %d, %s, coins %d%s)", slot + 1, gp->currentMapName,
              pouchGetPtr()->coins, inside ? ", inside a house: back at its entrance" : "");
    }
}

static void ownKeepFrame(void) {
    if (ssNetIsHost() || sHostWorld || C.took) {
        return; /* (a party game each player plays in their own file: still kept, their own game goes on) */
    }
#ifdef TTYD_BACKEND_AURORA
    {
        static unsigned sFlushed; /* (quick resume's save too, on the disk: the launcher's Continue after a crash) */
        if (!ssNetConnected() && sFlushed != G.frame && (sFlushed == 0 || G.frame < sFlushed)) {
            portResumeFlush();
        }
        sFlushed = G.frame != 0 ? G.frame : 1;
    }
#endif
    if (G.frame % 30 == 1) {
        ownKeepTry(0);
    }
}

/* ---- Mario's keys ---- */

/* A party game picked as a guest was arriving in a room left them without controls for good: the sync gave back a
   key-off that the arrival had taken, the arrival gave it back too, and the count at -1 reads as keys off */
static int sKeysHeld; /* one of the count's is the sync's own */

int ssKeysHeld(void) {
    return sKeysHeld;
}

void ssKeysHold(void) {
    if (marioChkKey()) {
        marioKeyOff();
        sKeysHeld = 1;
    }
}

void ssKeysGive(void) {
    if (sKeysHeld) {
        sKeysHeld = 0;
        if (marioGetPtr()->keyOffCount > 0) {
            marioKeyOn();
        }
    }
}

void ssKeysFrame(void) {
    static int sBelow;
    MarioWork* m = marioGetPtr();
    if (gp == NULL || m == NULL) {
        return;
    }
    if (seqGetSeq() != SEQ_GAME && seqGetSeq() != SEQ_BATTLE) {
        sKeysHeld = 0; /* (a room change makes Mario anew: nothing held) */
        return;
    }
    /* below zero it never comes back by itself, whoever took one too many */
    sBelow = m->keyOffCount < 0 && seqGetSeq() == SEQ_GAME ? sBelow + 1 : 0;
    if (sBelow >= 60) {
        ssLog("Mario's keys given back once too often (%d): on again", (int)m->keyOffCount);
        m->keyOffCount = 0;
        m->flags &= ~MARIO_FLAG_KEY_OFF;
        sBelow = 0;
    }
}

/* tests: $TTYD_SYNC_PICK_ARRIVING=1: a party game's pick reaches this guest in the frames its room's arrival holds
   Mario's keys */
static CoopMsg sPickKept;
static int sPickNow;

static int pickHeldForTest(const CoopMsg* m) {
    if (sPickNow || getenv("TTYD_SYNC_PICK_ARRIVING") == NULL || pickTogether(m->v[0])) {
        return 0;
    }
    sPickKept = *m;
    ssLog("test: the pick waits for this game's next arrival");
    return 1;
}

static void pickTestFrame(void) {
    const MarioWork* m = marioGetPtr();
    if (sPickKept.kind == C_PICK && G.seq == SEQ_GAME && !sKeysHeld && m != NULL && m->keyOffCount > 0) {
        ssLog("test: the pick comes as this room's arrival holds the keys (%d)", (int)m->keyOffCount);
        sPickNow = 1;
        coopRel(1, (const uint8_t*)&sPickKept, sizeof(sPickKept));
        sPickNow = 0;
        sPickKept.kind = 0;
    }
}

/* ---- the frame ---- */

static void partyMsg(int from, const CoopMsg* m) {
    if (m->kind == C_VITALS) {
        vitalsGot(from, m);
    } else if (m->kind == C_WEAR) {
        wearGot(from, m);
    } else if (m->kind == C_LIST) {
        listGot(from, m);
    }
}

static void partyFrame(void) {
    if (gp == NULL) {
        return;
    }
    ownKeepFrame();
    if (ssNetIsHost()) {
        partyHostFrame();
        pagesHostFrame();
        return;
    }
    if (gp->inBattle && !V.inBattle) {
        V.known = 0; /* (the numbers from before it: the host says them again after) */
    }
    V.inBattle = gp->inBattle != 0;
    pickTestFrame();
    listGuestFrame();
}

/* a session's end (coopLeave) */
static void partyReset(void) {
    listGuestClose(1);
    portShopPrizeCopy(0);
    if (!ssNetIsHost()) {
        pagesGuestFrame(0);
        portFadeShareEnd();
    }
    memset(&PG, 0, sizeof(PG));
    memset(&V, 0, sizeof(V));
    LS.sel = NULL;
    LS.to = LS.got = LS.handUntil = 0;
}

/* a new session with that player: told everything again */
static void partySession(int player, int fresh) {
    if (player >= 1 && player <= SS_PLAYERS) {
        V.outHave[player] = V.wearHave[player] = 0;
        V.wearEcho[player] = fresh ? 0 : V.wearEcho[player];
    }
    if (fresh && player == 1 && !ssNetIsHost()) {
        V.wearSeq = V.wearSeen = 0;
        V.wearPart = 0;
    }
}
