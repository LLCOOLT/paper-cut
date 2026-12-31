/* ---- Passing the room on: the host hand-off (0.6.0; included by statesync_pc.c after statesync_modes_pc.inc) ----
 *
 * port/include/port/statesync.h's portStateSyncHandoff*, docs/STATE_SYNC.md "Passing the room on". (Since protocol 5
 * every guest's mirror is the host's world exactly, so a guest can also take over when the host is gone: succession,
 * at the end of this file. The hand-off below, a Lab, moves the host's own save as well.) At a calm moment (the
 * field, no battle, no scene, no menu) the host holds its world still, sends its save as it stands to the guest it
 * chose, and that guest's game loads it and takes the relay's host place.
 *
 * What moves is two identities, never anything the other games must learn:
 * - the host's: its session id and its relay ticket. The new host opens the room with both (as a host's game opened
 *   again after a crash does, online_resume_pc.c), so the relay gives it the host place at once, closing the old
 *   host's connection ("Replaced", 4000: the atomic switch), and every other game sees its host come back, the same
 *   session, its players' places and seats kept (the new host has their session ids by place);
 * - the new host's old place: its session id (and ticket), which the old host takes, joining as a guest.
 * So players 3 and 4 need nothing new (an older version plays on), but the one taking the room must have this:
 * each game says so to the host (HO_CAN) as it links.
 *
 * The steps (M_HANDOFF words, reliable, between the host and a guest only: never passed on, the answer carries a
 * ticket). The host: asked (PENDING) -> a calm moment: world held, HO_OFFER with the save (OFFERED) -> HO_ACCEPT:
 * HO_GO to every guest, its relay connection held (GOING) -> that connection closed (the new host took the place)
 * -> joins the new host as a guest in its old place (GUESTING) -> in: HO_DONE. The taker: HO_OFFER -> calm and
 * able: HO_ACCEPT (ACCEPTED) -> HO_GO: its session left quietly, the save loaded, the room hosted (NEWHOST).
 * Drops: no answer or a refusal -> the host goes on (a refusal says why); no take within a few seconds of the go ->
 * HO_CANCEL, the host goes on, its guests never lost it; the new host gone before the old host is in its room ->
 * after HOLD_GUEST_MS the old host hosts again with its own session and ticket (the others see their host come back:
 * the same session); a late take after a cancel or a revert is followed once (the place is the taker's), never
 * fought over. A phone's app going to the background sends the offer and the go in one (HO_OFFER, auto): it can't
 * wait for answers there. The others wait as for any host's return (the host-wait window, its Leave). */

#define HO_VERSION 1
/* (HO_SUCC, HO_SUCC_GO: succession, below; never behind the hand-off's Lab) */
enum { HO_CAN = 1, HO_OFFER, HO_ACCEPT, HO_REFUSE, HO_GO, HO_CANCEL, HO_DONE, HO_SUCC, HO_SUCC_GO };
/* why a taker said no, or the host called it off */
enum { HO_WHY_NONE, HO_WHY_BUSY, HO_WHY_NOT_PLAYING, HO_WHY_BAD, HO_WHY_TIMEOUT };
enum { HO_IDLE, HO_PENDING, HO_OFFERED, HO_GOING, HO_CANCELLED, HO_GUESTING, HO_REVERTED, HO_ACCEPTED, HO_NEWHOST,
       HO_MOVING };

/* 0.7.1's relay (docs/ONLINE_RELAY.md, "Who hosts a room"): the ticket's place in an offer or a record stays empty */
/* the offer's bytes: kind, version, flags (1 auto: it's its own go; 2 the host leaves), the taker's player number,
   the host's session id, its relay ticket, its players' session ids by place, its room list's name, the seats
   (the player in seats 1-4, the host's numbering; 0x80 a second controller's), the save's length, the save */
#define HO_AT_FLAGS 2
#define HO_AT_TO 3
#define HO_AT_NONCE 4
#define HO_AT_TICKET 12
#define HO_AT_PEERS 60
#define HO_AT_LIST 84
#define HO_AT_SEATS 116
#define HO_AT_LEN 124
#define HO_HEAD 128
#define HO_TICKET 48
#define HO_LIST 32
/* the answer: kind, the taker's place (1 a peer's), its session id, its relay ticket */
#define HO_ACCEPT_LEN (10 + HO_TICKET)

#define HO_CALM_WAIT_MS 60000ull  /* asked: a calm moment within this, or it's dropped */
#define HO_ANSWER_MS 10000ull     /* offered: an answer within this */
#define HO_TAKE_MS 12000ull       /* gone: the new host in the place within this, else called off */
#define HO_LATE_MS 60000ull       /* called off or hosting again: a late take still followed this long */
#define HO_GO_WAIT_MS 15000ull    /* the taker: the go within this after its yes */
#define HO_GO_BUSY_MS 8000ull     /* the taker, busy as the go came: free within this (under HO_TAKE_MS), else no */
#define HO_RETRY_MS 1500ull       /* the host: a busy taker's no, offered again no sooner than this */
#define HO_CONFIRM_MS 30000ull    /* the new host: its place its own for good after this (or the old host in) */
#define HO_REJOIN_MOST 40         /* the tries at a guest's place, 16 s apart at the end: about ten minutes */
#define HO_MOVING_MS 180000ull    /* another guest: the move said on screen at most this long */

int portCardSnapshot(void* image);                  /* cardmgr.c: the running game as a save image */
const char* portCardSnapshotHeld(void);              /* cardmgr.c: why there is none now (NULL: there is) */
int portCardLoadSlotImage(int slot, const void* image); /* cardmgr.c */
int portCardSlotHold(int slot, int keep);           /* cardmgr.c */
void portContinueGame(int slot);                    /* seq_load.c */
#define HO_SLOT 3 /* the card slot the room's save is loaded through, in memory only (kept and put back) */

static struct {
    int phase;
    unsigned long long at; /* the phase's start (ssNetMs) */
    int to;                /* the host: the player taking it; the taker: its own old number; a mover: the new host's */
    int leave, autoGo;
    int can[SS_PLAYERS + 1]; /* the host: that player's game can take a room (HO_CAN's version) */
    int canSent;             /* a guest: its HO_CAN went to this host link */
    int held;                /* the host's world held still (the offer's save is the world) */
    /* the old host: its session as it was (host again), the seats, its room's code and list name */
    SsNetResume mine;
    int seats[5];
    char code[16];
    char list[HO_LIST];
    /* the old host: the taker's old place (it goes there); the taker: its own (it goes back there if it loses) */
    uint64_t placeNonce;
    char placeTicket[HO_TICKET];
    int placePeer;
    /* the taker: the offer */
    uint8_t image[PORT_CARD_SLOT_SIZE];
    uint64_t hostNonce;
    uint64_t peers[SS_PLAYERS - 1];
    /* names as shown (the game's encoding), and the new host's as it came (UTF-8, the wait window's) */
    char toName[SS_NAME * 2], fromName[SS_NAME * 2];
    char toUtf8[SS_NAME];
    char owner[SS_NAME]; /* the adventure's host as it came (UTF-8): the new host's saves are kept under it */
    int confirmed;
    int reverted;  /* the old host: hosting again once already (a second take is followed, never fought) */
    int linkLost;  /* a mover: the host's link went (the move under way) */
    int takeNow;   /* the taker: the go came (or the offer was its own go): the room taken at the frame's step */
    int world;    /* the adventure in memory came with the room: its saves go to the co-op copies */
    int took;     /* the taker, hosting the room it took: its old host back in the place ("Replaced") steps it down */
    unsigned tookReplaced; /* ... ssNetReplaced() as it took it */
    /* (onlhand 12-09) the taker: the go came while it was busy (a menu, a scene, a battle): it takes the room as
       soon as it's free (since goAt, at most HO_GO_BUSY_MS), never a no for a passing moment */
    int goWait;
    unsigned long long goAt;
    /* the host: asked at askedAt (the calm-moment window runs from there across retries); a busy taker's no asks
       again at the next calm moment from retryAt on, retries the times so far */
    unsigned long long askedAt, retryAt;
    int retries;
    unsigned overs; /* tests: the hand-off steps that end one here, moved or not (wait_peer handoff_over) */
    /* the old host into the new host's room (or a new host stepping down into the old one's): tried again, later and
       later, until it's in or the player leaves. Tried once, one relay failure left it out for good (swap_02) */
    int rejoin;                  /* trying to be in the room as a guest */
    int rejoinOff;               /* ... the last try never got on line (the session off because of it, not a Leave) */
    int rejoins;                 /* ... the tries so far */
    unsigned long long rejoinAt; /* ... the next one no sooner than this */
    int placeHow;                /* SS_HOST_WAS: H.placeTicket is this game's from when it hosted; else 0 */
    int mineHow;                 /* how H.mine's ticket is meant (SS_HOST_OWN, SS_HOST_TAKE) */
    int back;                    /* HO_GUESTING after a long absence, into the room a guest hosts on (succReturn) */
} H;

/* (statesync_pc.c's portStateSyncPeerShows "handoff_over": declared there) */
static unsigned hoOvers(void) {
    return H.overs;
}

static const char* const kHoPhase[] = {"idle", "asked", "offered", "going", "called off", "joining as a guest",
                                       "hosting again", "said yes", "the new host", "moving"};

static void hoCrashTest(const char* when);

static void hoPhase(int phase) {
    if (phase != H.phase) {
        ssLog("handoff: %s -> %s", kHoPhase[H.phase], kHoPhase[phase]);
        /* (an end as this game sees it: back to idle, the taker hosting, the old host a guest or hosting again,
           the host's call-off) */
        if (phase == HO_IDLE || phase == HO_NEWHOST || phase == HO_GUESTING || phase == HO_REVERTED ||
            phase == HO_CANCELLED) {
            H.overs++;
        }
    }
    H.phase = phase;
    H.at = ssNetMs();
    if (phase != HO_ACCEPTED) {
        H.goWait = 0;
    }
}

/* nothing of a hand-off under way: idle, or this game's room for good since it took it (that phase stays: a host that
   had taken its room never named who hosts on after it, and its own crash or Leave ended the room) */
static int hoRests(void) {
    return H.phase == HO_IDLE || (H.phase == HO_NEWHOST && H.confirmed);
}

/* Whether that player may be given the room: by the relay's word alone, so never on a relay from before 0.7.1. That one
   takes any game with the host's ticket for the host, and with it a modified game had the room whenever it liked: the
   ticket goes to nobody */
static int mayTake(int p) {
    return ssNetHostN() != 0 && p >= 2 && p <= SS_PLAYERS;
}

static int hoTestOff(void) {
    /* tests: $TTYD_SYNC_HANDOFF_OFF=1 plays a game from before the hand-off (never says it can, never answers) */
    const char* v = getenv("TTYD_SYNC_HANDOFF_OFF");
    /* (and the hand-off a Lab switched off: port/include/port/labs.h) */
    return (v != NULL && *v == '1') || !portLabOn("handoff");
}

static unsigned long long hoEnvMs(const char* name, unsigned long long dflt) {
    const char* v = getenv(name);
    return v != NULL && atoi(v) > 0 ? (unsigned long long)atoi(v) * 1000ull : dflt;
}

/* the old host, in the new host's room: not there within this, it hosts again ($TTYD_SYNC_HANDOFF_REVERT=<s>) */
static unsigned long long hoRevertMs(void) {
    return hoEnvMs("TTYD_SYNC_HANDOFF_REVERT", 20000ull);
}

static void hoPut64(uint8_t* p, uint64_t v) {
    int i;
    for (i = 0; i < 8; i++) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}

static uint64_t hoGet64(const uint8_t* p) {
    uint64_t v = 0;
    int i;
    for (i = 7; i >= 0; i--) {
        v = (v << 8) | p[i];
    }
    return v;
}

static size_t hoLen(const char* s, size_t cap) {
    size_t n = 0;
    while (n < cap && s[n] != '\0') {
        n++;
    }
    return n;
}

static void hoText(uint8_t* at, size_t cap, const char* s) {
    memset(at, 0, cap);
    memcpy(at, s, hoLen(s, cap - 1));
}

/* a text field of the message (not trusted: at most cap bytes, maybe not ended) */
static void hoTextGet(char* out, size_t size, const uint8_t* at, size_t cap) {
    const size_t n = hoLen((const char*)at, cap);
    snprintf(out, size, "%.*s", (int)(n < size ? n : size - 1), (const char*)at);
}

static void hoWord(int to, int kind, int a) {
    uint8_t m[2];
    m[0] = (uint8_t)kind;
    m[1] = (uint8_t)a;
    ssNetSendRelTo(to, SS_R_HANDOFF_WORD, m, sizeof(m));
}

/* a player's name as shown, for the notices (the game's encoding) */
static void hoName(int p, char* out, size_t size) {
    portStateSyncPlayerNameShown(p, out, size);
    if (out[0] == '\0') {
        snprintf(out, size, "%s", portTrGame(p == 1 ? "The host" : "A player"));
    }
}

/* a notice over the picture with one or two names in it (English format, translated here) */
static void hoNotice(const char* fmt, const char* a, const char* b) {
    static char sLine[4][SS_NAME * 4 + 96];
    static int sAt;
    char* line = sLine[sAt++ % 4]; /* (a notice keeps the pointer: a few in a row each their own) */
    snprintf(line, sizeof(sLine[0]), portTrGame(fmt), a != NULL ? a : "", b != NULL ? b : "");
    portCoopNoticeMade(line); /* (already the player's language, a name filled in: not looked up again) */
    ssLog("handoff: said: %s", line);
}

/* the host's world held still while its save is the offer (the guest playing Mario's Start menu's way) */
static void hoHold(int on) {
    if (on && !H.held && gp != NULL && marioStGetSystemLevel() == 0) {
        marioStSystemLevel(4);
        marioCtrlOff2();
        partyCtrlOff();
        fbatChangeMode(7);
        H.held = 1;
        ssLog("handoff: the host's world held still (its save is the offer)");
    } else if (!on && H.held) {
        if (gp != NULL && marioStGetSystemLevel() == 0xF) {
            fbatChangeMode(1);
            marioCtrlOn2();
            partyCtrlOn();
            marioStSystemLevel(0);
        }
        H.held = 0;
        ssLog("handoff: the world goes on");
    }
}

/* the host: a calm moment (the field, no battle, no scene or talk, no menu, no seat change waiting, nobody's
   battle), else 0 */
static int hoHostCalm(void) {
    int p;
    if (gp == NULL || G.seq != SEQ_GAME || seqCheckSeq() || gp->inBattle || ssBattleHeld() || ssBattleBusy() ||
        !marioChkKey() || !marioChkCtrl() || winCheck() || portStateSyncCoopMarioMenuHeld() || C.pendOn ||
        ssScenePulled() || portOnlineEndUp()) {
        return 0;
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (present(p) && (G.pl[p].info.inBattle || G.pl[p].info.seq != SEQ_GAME)) {
            return 0; /* (a guest loading a room or in a battle of its own: never mid-way) */
        }
    }
    return 1;
}

/* the taker: calm here too, and in the host's world (its save is what it plays from now) */
static int hoTakerCalm(void) {
    return gp != NULL && G.seq == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && !ssBattleHeld() && !ssBattleBusy() &&
           !winCheck() && !ssScenePulled() && !portOnlineEndUp() && portStateSyncCoopGuest() && C.was;
}

int portStateSyncHandoffHeld(void) {
    return H.held;
}

int portStateSyncHandoffBusy(void) {
    return G.on && H.phase != HO_IDLE && H.phase != HO_MOVING && H.phase != HO_CANCELLED &&
           !(H.phase == HO_NEWHOST && H.confirmed);
}

/* why that player can't take the room now (English), NULL it can; anyPhase: this game's own hand-off under way
   isn't a reason (it's the one asked) */
static const char* hoCheck(int player, int anyPhase) {
    const char* no = NULL;
    if (!G.on || !ssNetIsHost() || !ssNetConnected()) {
        no = "You're not hosting a room.";
    } else if (!portLabOn("handoff")) {
        /* (this host's own Lab: before, it fell through to the other player's "older version", which it isn't) */
        no = "Passing the room is in Labs: switch it on there first.";
    } else if (!ssNetRoom()) {
        no = "Only a room on the online service can be passed on: by address, your computer is the room.";
    } else if (!anyPhase && !hoRests()) {
        no = "A hand-off is already under way.";
    } else if (player < 2 || player > SS_PLAYERS || !ssNetLinked(player) || !present(player)) {
        no = "That player isn't in the room.";
    } else if (G.pl[player].info.watch) {
        no = "That player is watching: only a player can take the room.";
    } else if (!coopTogether() || !coopPlayer(player)) {
        no = "Only the adventure together can be passed on, not a party game.";
    } else if (adventureLent()) {
        no = "Not while another mode runs."; /* (the taker would host a run's Mario, or a chapter played again) */
    } else if (ssPlayerAway(player)) {
        no = "That player stepped away.";
    } else if (H.can[player] < 1 || !mayTake(player)) {
        no = "That player has Pass the room turned off in Online options, or is on an older version.";
    }
    return no;
}

int portStateSyncHandoffCan(int player, const char** why) {
    const char* no = hoCheck(player, 0);
    if (why != NULL) {
        *why = no;
    }
    return no == NULL;
}

int portStateSyncHandoff(int player, int thenLeave, const char** why) {
    if (G.on && ssNetIsHost()) {
        (void)portOnlineLabOr("handoff", "passing the room"); /* (off: "labs: handoff off: ..." once; refused below) */
    }
    if (!portStateSyncHandoffCan(player, why)) {
        ssLog("handoff: asked for player %d: no (%s)", player, why != NULL && *why != NULL ? *why : "?");
        return 0;
    }
    H.to = player;
    H.leave = thenLeave != 0;
    H.autoGo = 0;
    H.reverted = 0;
    H.retries = 0;
    H.retryAt = 0;
    H.rejoin = 0;
    hoName(player, H.toName, sizeof(H.toName));
    hoPhase(HO_PENDING);
    H.askedAt = H.at;
    ssLog("handoff: asked: the room to player %d at the next calm moment%s", player, H.leave ? ", then this player leaves" : "");
    return 1;
}

/* the host: an offer's head (and a succession record's): the host's session id, ticket, its players' ids by place,
   its list name, the seats (into H.seats too). 0: not a room's host now */
static int hoHead(uint8_t* m, int kind, int to, int flags) {
    int s;
    if (!ssNetResumeInfo(&H.mine) || !H.mine.room) {
        return 0;
    }
    memset(m, 0, HO_HEAD);
    m[0] = (uint8_t)kind;
    m[1] = HO_VERSION;
    m[HO_AT_FLAGS] = (uint8_t)flags;
    m[HO_AT_TO] = (uint8_t)to;
    hoPut64(m + HO_AT_NONCE, H.mine.nonce);
    memset(m + HO_AT_TICKET, 0, HO_TICKET); /* (the host's ticket until 0.7.1: mayTake) */
    for (s = 0; s < SS_PLAYERS - 1; s++) {
        hoPut64(m + HO_AT_PEERS + 8 * s, H.mine.peers[s]);
    }
    hoText(m + HO_AT_LIST, HO_LIST, ssNetListName());
    for (s = 1; s <= 4; s++) {
        H.seats[s] = holder(s) | (seatSub(s) ? 0x80 : 0);
        m[HO_AT_SEATS + s - 1] = (uint8_t)H.seats[s];
    }
    return 1;
}

/* the host: its save and room to the taker (auto: the go with it) */
static int hoOffer(int autoGo) {
    static uint8_t m[HO_HEAD + PORT_CARD_SLOT_SIZE];
    const int b = H.to;
    uint32_t len = PORT_CARD_SLOT_SIZE;
    if (!hoHead(m, HO_OFFER, b, (autoGo ? 1 : 0) | (H.leave ? 2 : 0)) || !portCardSnapshot(H.image)) {
        ssLog("handoff: no save to offer (not in a file's game)");
        return 0;
    }
    if (autoGo) {
        ssNetHostPass(b);
    }
    portCardImageDropExtra(H.image); /* (this game's own Paper Cut block stays here: the taker's game is its own) */
    m[HO_AT_LEN] = (uint8_t)len;
    m[HO_AT_LEN + 1] = (uint8_t)(len >> 8);
    m[HO_AT_LEN + 2] = (uint8_t)(len >> 16);
    m[HO_AT_LEN + 3] = (uint8_t)(len >> 24);
    memcpy(m + HO_HEAD, H.image, PORT_CARD_SLOT_SIZE);
    snprintf(H.code, sizeof(H.code), "%s", H.mine.where);
    snprintf(H.list, sizeof(H.list), "%s", ssNetListName());
    /* (the taker's place, as this host knows it: its session id; its ticket comes with its yes) */
    H.placeNonce = b >= 2 ? H.mine.peers[b - 2] : 0;
    H.placeTicket[0] = '\0';
    H.placePeer = b >= 3;
    H.autoGo = autoGo;
    ssNetSendRelTo(b, SS_R_HANDOFF_WORD, m, sizeof(m));
    ssLog("handoff: the save and the room offered to player %d (%u bytes)%s; seats 1:%d 2:%d 3:%d 4:%d", b,
          (unsigned)sizeof(m), autoGo ? ", the go with it (the app goes to the background)" : "", H.seats[1],
          H.seats[2], H.seats[3], H.seats[4]);
    return 1;
}

/* the host: every guest told where the room goes (each takes it as the host coming back) */
static void hoGoAll(void) {
    int p;
    ssNetHostPass(H.to); /* (before the go: the taker is quick) */
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (ssNetLinked(p)) {
            hoWord(p, HO_GO, H.to);
        }
    }
    ssNetHandoffHold(1);
    hoPhase(HO_GOING);
}

static void hoCancelAll(int why) {
    int p;
    ssNetHostPass(0);
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (ssNetLinked(p)) {
            hoWord(p, HO_CANCEL, why);
        }
    }
}

/* the session left for the hand-off: no goodbye to anyone, no "where now" window, the world as it is */
static void hoQuietLeave(void) {
    if (G.on && ssNetIsHost()) {
        worldDoneKeep(); /* (hoRevert may host this room again) */
    }
    sHoQuiet = 1;
    portStateSyncLeave();
    sHoQuiet = 0;
}

/* into the room as a guest in the place kept for it (H.place*): the old host into the new host's, a new host
   stepping down into its old one. Watched after (hoRejoinFrame): a try that fails is tried again */
static int hoJoinPlace(void) {
    int ok;
    if (G.on) {
        hoQuietLeave();
    }
    ssNetResumeSet(H.placeNonce, H.placeTicket, H.placePeer, NULL);
    if (H.placeHow != 0) {
        ssNetResumeHost(0, H.placeHow);
    }
    K.welcomed = 1; /* (no "welcome back": this player is new in that place) */
    {
        /* tests: $TTYD_SYNC_HANDOFF_JOIN_FAIL=<n> the first n tries fail as a relay failure would (never on line) */
        static int sFails = -1;
        if (sFails < 0) {
            const char* v = getenv("TTYD_SYNC_HANDOFF_JOIN_FAIL");
            sFails = v != NULL ? atoi(v) : 0;
        }
        if (sFails > 0) {
            sFails--;
            ssLog("test: this try into the guest's place fails (the relay not reached)");
            ok = 0;
        } else {
            ok = portStateSyncJoin(H.code);
        }
    }
    H.rejoin = 1;
    H.rejoinOff = !ok;
    H.rejoinAt = ssNetMs() + (2000ull << (H.rejoins < 3 ? H.rejoins : 3)); /* (2, 4, 8, then 16 s apart) */
    return ok;
}

static void hoRejoinStart(void) {
    H.rejoins = 0;
    (void)hoJoinPlace();
}

/* each frame (on line or off): a guest's place not reached yet tried again until it is. 1: off line because of it
   (the rest of handoffFrame waits) */
static int hoRejoinFrame(void) {
    const unsigned long long now = ssNetMs();
    if (!H.rejoin) {
        return 0;
    }
    if (G.on && ssNetLinked(1) && ssNetMe() >= 2) {
        if (H.rejoins > 0) {
            ssLog("handoff: in the room as a guest after %d more tries", H.rejoins);
        }
        H.rejoin = 0;
        return 0;
    }
    if (G.on == H.rejoinOff) {
        H.rejoin = 0; /* (the player left, or hosted or joined another room meanwhile: no more tries) */
        return 0;
    }
    if (G.on && ssNetFailed() && strstr(portStateSyncNote(), "removed") != NULL) {
        ssLog("handoff: the host removed this game from the room: no more tries to join it");
        H.rejoin = 0;
        return 0;
    }
    if ((!G.on || ssNetFailed()) && H.rejoins >= HO_REJOIN_MOST) {
        ssLog("handoff: not in the room after %d tries: no more", H.rejoins);
        H.rejoin = 0; /* (handoffFrame says so) */
        return 0;
    }
    if ((!G.on || ssNetFailed()) && now >= H.rejoinAt) {
        const char* why = G.on ? portStateSyncNote() : "never on line";
        int ok;
        H.rejoins++;
        ssLog("handoff: not in the room as a guest (%s): try %d", why != NULL && why[0] != '\0' ? why : "?",
              H.rejoins + 1);
        ok = hoJoinPlace();
        ssLog("handoff: into the room again as a guest: %s (the next try in %llu s if it fails)",
              ok ? "on" : portStateSyncNote(), (H.rejoinAt - ssNetMs()) / 1000ull);
    }
    return !G.on;
}

/* the old host: the new host has the place; into its room as a guest in the taker's old place (or gone: Leave) */
static void hoBecomeGuest(void) {
    int ok;
    H.back = 0;
    /* (the taker's old ticket is the new host's past: this game's own, from when it hosted, lets it in) */
    snprintf(H.placeTicket, sizeof(H.placeTicket), "%s", H.mine.ticket);
    H.placeHow = SS_HOST_WAS;
    hoHold(0);
    hoQuietLeave();
    if (H.leave) {
        hoNotice("You passed the room to %s.", H.toName, NULL);
        if (sHostWorld) {
            portOnlineEnd(PORT_END_LEFT, NULL, K.ownSlot); /* (the room was taken over: their own game, coopLeave's) */
        }
        hoPhase(HO_IDLE);
        return;
    }
    hoRejoinStart();
    ok = !H.rejoinOff;
    ssLog("handoff: into player %d's old place as a guest (%s): %s", H.to, H.placePeer ? "a peer's" : "the guest's",
          ok ? "on" : portStateSyncNote());
    if (!ok) {
        hoNotice("Couldn't rejoin the room as a guest (%s): trying again.", portStateSyncNote(), NULL);
    } else {
        hoNotice("%s takes the room: you're a guest now.", H.toName, NULL);
    }
    hoPhase(HO_GUESTING);
}

/* the old host: the new host never came; the room hosted again with this game's own session and ticket (the
   others see their host come back), every seat as it was */
static void hoRevert(void) {
    int p, s, ok;
    /* (a dead connection in the place goes only for the ticket) */
    const int ask = H.back && H.mine.hostN == 0 && ssNetHostSilentMs() == 0;
    H.rejoin = 0; /* (hosting it again instead) */
    hoQuietLeave();
    memset(K.lastSeat, 0, sizeof(K.lastSeat));
    K.hostSeat = 0;
    for (s = 1; s <= 4; s++) {
        p = H.seats[s] & 0x7F;
        if (p == 1 && s >= 2) {
            K.hostSeat = s;
        } else if (p >= 2 && p <= SS_PLAYERS && !(H.seats[s] & 0x80) && K.lastSeat[p] == 0) {
            K.lastSeat[p] = s;
        }
    }
    ssNetResumeSet(H.mine.nonce, H.mine.ticket, 0, H.mine.peers);
    if (H.mine.hostN != 0) {
        ssNetResumeHost(H.mine.hostN, H.mineHow != 0 ? H.mineHow : SS_HOST_OWN);
    }
    if (ask) {
        ssNetResumeAsk(); /* (a guest may have taken the room this moment: then it's that guest's) */
    }
    portStateSyncListAs(H.list[0] != '\0' ? H.list : NULL);
    snprintf(sHostCode, sizeof(sHostCode), "%s", H.code);
    ok = portStateSyncHost(0, 0);
    sHostCode[0] = '\0';
    if (ok) {
        worldDoneBack();
    }
    if (H.back) {
        ssLog("succession: no one hosts the room after all: this game hosts it again (%s)",
              ok ? "on" : portStateSyncNote());
    } else {
        ssLog("handoff: player %d's game never hosted the room: this game hosts it again (%s)", H.to,
              ok ? "on" : portStateSyncNote());
    }
    if (!ok) {
        hoNotice("Couldn't host the room again (%s).", portStateSyncNote(), NULL);
        hoPhase(HO_IDLE);
        return;
    }
    ssNetHandoffHold(1); /* (a late take by the new host is followed, not fought: HO_REVERTED) */
    H.reverted = 1;
    if (!H.back) {
        hoNotice("%s didn't come: you host the room again.", H.toName, NULL);
    }
    H.back = 0;
    hoPhase(HO_REVERTED);
}

static void fileSay(const char* what); /* (these three: below, with the succession) */
static void fileTest(void);
static void fileClockFrame(void);

/* the taker: the room's save loaded, the room hosted with the old host's session */
static void hoTake(void) {
    SsNetResume own;
    int s, p, ok;
    const int b = H.to;
    if (ssNetHostN() == 0) {
        /* (the host counted on the relay's word, and this game's relay connection never heard of it) */
        ssLog("handoff: no way to take the room: this relay doesn't number the hosts");
        hoWord(1, HO_REFUSE, HO_WHY_BAD);
        hoPhase(HO_IDLE);
        return;
    }
    if (!ssNetResumeInfo(&own) || !portCardSlotHold(HO_SLOT, 1)) {
        hoWord(1, HO_REFUSE, HO_WHY_BAD);
        hoPhase(HO_IDLE);
        return;
    }
    portCardImageDropExtra(H.image); /* (the host's own block, an older host's: never taken for this game's) */
    if (!portCardLoadSlotImage(HO_SLOT, H.image)) {
        portCardSlotHold(HO_SLOT, 0);
        ssLog("handoff: the host's save didn't load: said no");
        hoWord(1, HO_REFUSE, HO_WHY_BAD);
        hoPhase(HO_IDLE);
        return;
    }
    /* (this game's own place, for if the old host takes the room back: back there as a guest) */
    H.placeNonce = own.nonce;
    snprintf(H.placeTicket, sizeof(H.placeTicket), "%s", own.ticket);
    H.placePeer = own.asPeer;
    H.placeHow = 0;
    snprintf(H.code, sizeof(H.code), "%s", own.where);
    snprintf(H.owner, sizeof(H.owner), "%s", portStateSyncPlayerName(1));
    worldCarryTake(); /* (the mirror: the world this game hosts from, at the old host's revision) */
    hoQuietLeave();
    /* the seats in the new numbering: the host and this game swap numbers (1 <-> b), and so their seats: this game,
       the room's host now, takes the old host's seat (Mario's, as a host has) and the old host this game's, a guest
       like any other. Players 3 and 4 keep theirs. (Before, each seat stayed with its player: the new host walked
       the partner while Mario was the old host's, now a guest following it, so nobody led: the swap rows' new host
       never moved, its run ended and the old host was left on the title, online_story_swap_10/_50. A host whose
       own seat wasn't Mario's (K.hostSeat) hands that seat on the same way) */
    memset(K.lastSeat, 0, sizeof(K.lastSeat));
    memset(K.awayUntil, 0, sizeof(K.awayUntil));
    K.hostSeat = 0;
    for (s = 1; s <= 4; s++) {
        /* (the old numbering's 1 is the new host's seat now and b the old host's: the numbers aren't swapped here) */
        p = H.seats[s] & 0x7F;
        if (p == 1 && s >= 2 && !(H.seats[s] & 0x80)) {
            K.hostSeat = s; /* (this game's own seat: back to it once the old host comes back to Mario's) */
        } else if (p >= 2 && p <= SS_PLAYERS && !(H.seats[s] & 0x80) && K.lastSeat[p] == 0 && !(H.leave && p == b)) {
            K.lastSeat[p] = s;
        }
    }
    portContinueGame(HO_SLOT); /* (cardCopy2Main takes the slot into the game at once; the room loads after) */
    portCardSlotHold(HO_SLOT, 0);
    ssLog("handoff: the room's save taken into the game (card slot %d is the player's own again)", HO_SLOT + 1);
    fileSay("the file hosted from");
    sHostWorld = 1; /* (the room's adventure: never saved over this player's own file) */
    H.world = 1;
    /* (the relay numbers the hosts: this game's own ticket, for the place after host own.hostN's) */
    ssNetResumeSet(H.hostNonce, own.ticket, 0, H.peers);
    ssNetResumeHost(own.hostN, SS_HOST_TAKE);
    portStateSyncListAs(H.list[0] != '\0' ? H.list : NULL);
    snprintf(sHostCode, sizeof(sHostCode), "%s", H.code);
    ok = portStateSyncHost(0, 0);
    sHostCode[0] = '\0';
    if (!ok) {
        H.confirmed = 0;
        H.took = 0;
        ssLog("handoff: couldn't host the room (%s)", portStateSyncNote());
        hoNotice("Couldn't host the room (%s).", portStateSyncNote(), NULL);
        hoPhase(HO_IDLE);
        return;
    }
    worldCarryPut();
    ssNetHandoffHold(1); /* (until the room is surely this game's: a take back by the old host is followed) */
    H.confirmed = 0;
    H.took = 1;
    H.tookReplaced = ssNetReplaced();
    ssLog("handoff: the room's save loaded and the room hosted with the host's session (the old host's seat "
          "this game's, players 2-4 to "
          "seats %d %d %d, this game's %d): on",
          K.lastSeat[2], K.lastSeat[3], K.lastSeat[4], K.hostSeat ? K.hostSeat : 1);
    hoNotice("You host the room now.", NULL, NULL);
    hoPhase(HO_NEWHOST);
}

/* the new host: the old host took the room back (its ticket): back to this game's old place as a guest */
static void hoStepDown(void) {
    SsNetResume mine;
    int ok;
    if (ssNetResumeInfo(&mine) && mine.host && mine.hostN != 0) {
        /* (its player's ticket went for the host's: that one lets it in now) */
        snprintf(H.placeTicket, sizeof(H.placeTicket), "%s", mine.ticket);
        H.placeHow = SS_HOST_WAS;
    }
    handoffKeep("the old host takes the room back"); /* (what was played here since: never only in memory) */
    portCoopCopyApart(); /* (that host's adventure is from before it: the copy made just now goes aside for its save) */
    hoQuietLeave(); /* (H.world stays until that host's world comes: worldTheirs) */
    hoRejoinStart(); /* (a failed try tried again: hoRejoinFrame) */
    ok = !H.rejoinOff;
    ssLog("handoff: the old host hosts the room again: this game back in its place as a guest: %s",
          ok ? "on" : portStateSyncNote());
    if (!ok) {
        hoNotice("Couldn't rejoin the room (%s): trying again.", portStateSyncNote(), NULL);
        hoPhase(HO_IDLE);
        return;
    }
    hoNotice("%s hosts the room again: you're a guest.", H.fromName, NULL);
    hoPhase(HO_IDLE);
}

static void hoOfferIn(const uint8_t* p, size_t n) {
    uint32_t len;
    int s, why = HO_WHY_NONE;
    const char* test = getenv("TTYD_SYNC_HANDOFF_REFUSE");
    if (n < HO_HEAD) {
        return;
    }
    len = (uint32_t)p[HO_AT_LEN] | (uint32_t)p[HO_AT_LEN + 1] << 8 | (uint32_t)p[HO_AT_LEN + 2] << 16 |
          (uint32_t)p[HO_AT_LEN + 3] << 24;
    if (len != PORT_CARD_SLOT_SIZE || n < HO_HEAD + (size_t)len || p[HO_AT_TO] != ssNetMe()) {
        why = HO_WHY_BAD;
    } else if (G.watch || !portStateSyncCoopGuest()) {
        why = HO_WHY_NOT_PLAYING;
    } else if (!hoTakerCalm() || (H.phase != HO_IDLE && H.phase != HO_MOVING) || (test != NULL && *test == '1')) {
        why = HO_WHY_BUSY;
    }
    if (why != HO_WHY_NONE) {
        ssLog("handoff: the host offers this game the room: no (%s)",
              why == HO_WHY_BAD ? "not an offer this game reads" : why == HO_WHY_NOT_PLAYING ? "not playing the adventure"
                                                                 : "not a calm moment here");
        hoWord(1, HO_REFUSE, why);
        return;
    }
    H.to = ssNetMe();
    H.autoGo = (p[HO_AT_FLAGS] & 1) != 0;
    H.leave = (p[HO_AT_FLAGS] & 2) != 0;
    H.hostNonce = hoGet64(p + HO_AT_NONCE);
    for (s = 0; s < SS_PLAYERS - 1; s++) {
        H.peers[s] = hoGet64(p + HO_AT_PEERS + 8 * s);
    }
    hoTextGet(H.list, sizeof(H.list), p + HO_AT_LIST, HO_LIST);
    for (s = 1; s <= 4; s++) {
        H.seats[s] = p[HO_AT_SEATS + s - 1];
    }
    memcpy(H.image, p + HO_HEAD, PORT_CARD_SLOT_SIZE);
    hoName(1, H.fromName, sizeof(H.fromName));
    {
        /* yes: this game's place (the old host goes there), its session id and ticket */
        SsNetResume own;
        uint8_t m[HO_ACCEPT_LEN];
        memset(m, 0, sizeof(m));
        ssNetResumeInfo(&own);
        m[0] = HO_ACCEPT;
        m[1] = (uint8_t)own.asPeer;
        hoPut64(m + 2, own.nonce);
        hoText(m + 10, HO_TICKET, own.ticket);
        ssNetSendRelTo(1, SS_R_HANDOFF_WORD, m, sizeof(m));
    }
    ssLog("handoff: the host offers this game the room (%s): yes", H.autoGo ? "its app going to the background: now"
                                                                            : "waiting for the go");
    hoPhase(HO_ACCEPTED);
    if (H.autoGo) {
        H.takeNow = 1; /* (at the frame's hand-off step, never inside the pump: the yes goes out with the leave) */
    }
}

static void succRel(int from, const uint8_t* p, size_t n);

static void handoffRel(int from, const uint8_t* p, size_t n) {
    if (n >= 1 && (p[0] == HO_SUCC || p[0] == HO_SUCC_GO)) {
        succRel(from, p, n); /* (succession: the supported game's, never behind the hand-off's Lab) */
        return;
    }
    if (n < 1 || hoTestOff()) {
        if (n >= 1) {
            ssLog("modes: player %d's message %d (%u bytes): not known here", from, SS_R_HANDOFF_WORD, (unsigned)n);
        }
        return;
    }
    switch (p[0]) {
        case HO_CAN:
            if (ssNetIsHost() && from >= 2 && from <= SS_PLAYERS && n >= 2) {
                if (H.can[from] != p[1]) {
                    ssLog("handoff: player %d's game can take the room (version %d)", from, p[1]);
                }
                H.can[from] = p[1];
            }
            break;
        case HO_OFFER:
            if (!ssNetIsHost() && from == 1) {
                hoOfferIn(p, n);
            }
            break;
        case HO_ACCEPT:
            if (!ssNetIsHost() || from != H.to || n < HO_ACCEPT_LEN || (H.phase != HO_OFFERED && H.phase != HO_GOING)) {
                break;
            }
            H.placePeer = p[1] != 0;
            H.placeNonce = hoGet64(p + 2) != 0 ? hoGet64(p + 2) : H.placeNonce;
            hoTextGet(H.placeTicket, sizeof(H.placeTicket), p + 10, HO_TICKET);
            ssLog("handoff: player %d says yes", from);
            if (H.phase == HO_OFFERED) {
                hoGoAll();
                hoNotice("Passing the room to %s...", H.toName, NULL);
            }
            break;
        case HO_REFUSE:
            if (!ssNetIsHost() || from != H.to || (H.phase != HO_OFFERED && H.phase != HO_GOING)) {
                break;
            }
            ssLog("handoff: player %d says no (%d)", from, n >= 2 ? p[1] : 0);
            ssNetHostPass(0);
            if (H.phase == HO_GOING) {
                hoCancelAll(HO_WHY_BUSY);
                ssNetHandoffHold(0);
            }
            hoHold(0);
            if (n >= 2 && p[1] == HO_WHY_BUSY && !H.autoGo && ssNetMs() - H.askedAt < HO_CALM_WAIT_MS) {
                /* (onlhand 12-09) busy for now (a menu, a scene, a battle): asked again at the next calm moment
                   from a little later on, within the ask's own window, never dropped for a passing moment */
                ssLog("handoff: player %d is busy: offered again in a moment (try %d)", from, H.retries + 1);
                if (H.retries++ == 0) {
                    hoNotice("%s is busy (a menu, a scene or a battle): the room passes once they're free.",
                             H.toName, NULL);
                }
                hoPhase(HO_PENDING);
                H.retryAt = ssNetMs() + HO_RETRY_MS;
                break;
            }
            hoNotice(n >= 2 && p[1] == HO_WHY_BUSY
                         ? "%s can't take the room now (a menu, a scene or a battle): try again in a moment."
                         : "%s didn't take the room: you're still the host.",
                     H.toName, NULL);
            hoPhase(HO_IDLE);
            break;
        case HO_GO:
            if (ssNetIsHost() || from != 1 || n < 2) {
                break;
            }
            if (p[1] == ssNetMe()) {
                if (H.phase == HO_ACCEPTED) {
                    ssLog("handoff: the go: this game takes the room");
                    hoCrashTest("go"); /* (tests: gone after its yes, before it takes the place) */
                    if (!hoTakerCalm()) {
                        /* (onlhand 12-09) a menu, a scene or a battle came meanwhile: the yes stands, the room
                           taken once this game is free (handoffFrame), a no only if it stays busy. Before, a
                           passing moment said no at once and the host gave the hand-off up */
                        ssLog("handoff: the go came while this game is busy: it takes the room once free");
                        H.goWait = 1;
                        H.goAt = ssNetMs();
                    } else {
                        H.takeNow = 1; /* (at the frame's hand-off step: the session is left there, not in its pump) */
                    }
                }
                break;
            }
            H.to = p[1];
            H.linkLost = 0;
            hoName(1, H.fromName, sizeof(H.fromName));
            hoName(H.to, H.toName, sizeof(H.toName));
            snprintf(H.toUtf8, sizeof(H.toUtf8), "%s", portStateSyncPlayerName(H.to));
            hoPhase(HO_MOVING);
            hoNotice("%s passes the room to %s...", H.fromName, H.toName);
            break;
        case HO_CANCEL:
            if (ssNetIsHost() || from != 1) {
                break;
            }
            if (H.phase == HO_ACCEPTED) {
                ssLog("handoff: the host called it off");
                hoPhase(HO_IDLE);
            } else if (H.phase == HO_MOVING) {
                hoNotice("The room stays with %s.", H.fromName, NULL);
                hoPhase(HO_IDLE);
            }
            break;
        case HO_DONE:
            if (ssNetIsHost() && H.phase == HO_NEWHOST && from == H.to && !H.confirmed) {
                H.confirmed = 1;
                ssNetHandoffHold(0);
                ssLog("handoff: the old host is in this room as player %d: the room is this game's", from);
            }
            break;
        default:
            break;
    }
}

/* tests: $TTYD_SYNC_HANDOFF_AT=<frame>:<player>[:leave] the host asks then (as the Multiplayer page's Pass the
   room); $TTYD_SYNC_HANDOFF_CRASH=go|taken the taker's game ends at once there (a drop mid-hand-off): go, as the
   go comes (after its yes, before it takes the place); taken, as soon as the relay has it in the host place
   (before the old host is in its room) */
static void hoTests(void) {
    static int sAt = -1, sWho, sLeave;
    if (sAt < 0) {
        const char* v = getenv("TTYD_SYNC_HANDOFF_AT");
        const char* c = v != NULL ? strchr(v, ':') : NULL;
        sAt = c != NULL ? (int)strtol(v, NULL, 10) : 0;
        sWho = c != NULL ? (int)strtol(c + 1, NULL, 10) : 0;
        sLeave = c != NULL && strstr(c + 1, "leave") != NULL;
    }
    if (sAt > 0 && G.frame >= (unsigned)sAt && ssNetIsHost() && ssNetConnected()) {
        const char* why = NULL;
        sAt = 0;
        ssLog("test: the Multiplayer page's Pass the room to player %d%s: %s", sWho, sLeave ? " (Leave)" : "",
              portStateSyncHandoff(sWho, sLeave, &why) ? "asked" : why);
    }
}

static void hoCrashTest(const char* when) {
    const char* v = getenv("TTYD_SYNC_HANDOFF_CRASH");
    if (v != NULL && !strcmp(v, when)) {
        ssLog("test: the game ends at once mid-hand-off (%s: no word, no Leave)", when);
        fflush(stdout);
        _Exit(0);
    }
}

static void takeTest(void);
static unsigned long long succQuietMs(void);
static void worldTheirs(void);
static void succFrame(void);
static void titleJoinFrame(void);
static int keepCopy(const char* owner, const char* why, int played);
static int succNobody(void);
static void handoffKeepFrame(void);
static void succFile(void);

/* a host out of its room long enough for a guest to host it on: back into it as a player like any other, never with
   its ticket (that put the new host out, and everyone back into this game's world from before it went). mine and
   seats (H.seats' way): its session as it was, hosted again should no one be hosting after all */
static int succReturn(const SsNetResume* mine, int taking) {
    H.mine = *mine;
    snprintf(H.code, sizeof(H.code), "%s", mine->where);
    snprintf(H.list, sizeof(H.list), "%s", ssNetListName());
    if (!taking) {
        H.placeNonce = 0; /* (a new player: whatever place is free) */
        H.placeTicket[0] = '\0';
        H.placePeer = 0;
        H.placeHow = 0;
        if (mine->hostN != 0) {
            /* (the relay lets an earlier host in by its old ticket, whatever its day) */
            snprintf(H.placeTicket, sizeof(H.placeTicket), "%s", mine->ticket);
            H.placeHow = SS_HOST_WAS;
        }
    } /* (else back to its own place, which it had left to take the room: hoTake) */
    H.mineHow = taking ? SS_HOST_TAKE : SS_HOST_OWN;
    H.to = 0;
    H.toName[0] = '\0';
    H.leave = H.autoGo = H.reverted = H.took = 0;
    H.back = 1;
    hoRejoinStart();
    hoPhase(HO_GUESTING);
    return !H.rejoinOff;
}

static void succPassed(void) {
    SsNetResume mine;
    const int taking = ssNetTaking();
    int s, p;
    hoHold(0);
    if (!ssNetResumeInfo(&mine)) {
        return;
    }
    if (H.world) {
        handoffKeep("a guest hosts the room on");
    } else {
        snprintf(H.code, sizeof(H.code), "%s", mine.where);
        (void)keepCopy(portStateSyncPlayerName(1), "a guest hosts the room on: this game's own as it was", 0);
    }
    for (s = 1; s <= 4; s++) {
        H.seats[s] = holder(s) | (seatSub(s) ? 0x80 : 0);
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (K.lastSeat[p] >= 1 && K.lastSeat[p] <= 4 && H.seats[K.lastSeat[p]] == 0) {
            H.seats[K.lastSeat[p]] = p; /* (a game just opened again: its players weren't back yet) */
        }
    }
    ssLog("succession: a guest hosts the room now: this game joins it as a player");
    (void)succReturn(&mine, taking);
}

/* The relay's day is over and it closed the room (ssNetDayOver): no host comes back today, so a guest doesn't wait two
   minutes for one. Its game has the shared adventure as of a moment ago, the host's last save can be three minutes
   old: its co-op copy is made from the game first, then the room's end says when online play is back */
static void dayOverFrame(void) {
    static int sDone;
    if (!ssNetDayOver() || ssNetIsHost()) {
        sDone = 0;
        return;
    }
    if (sDone || !C.was || G.watch || K.bye || K.kicked) {
        return;
    }
    sDone = 1;
    if (W.have && G.baseline && G.seq == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && !ssBattleBusy() &&
        !succNobody()) {
        worldPin();
        succFile();
        snprintf(H.code, sizeof(H.code), "%s", ssNetCode());
        (void)keepCopy(portStateSyncPlayerName(1), "the relay's day is over", 0);
    }
    ssLog("net: the relay's day is over: the room ends for this guest now");
    K.lostAt = 1; /* (waited for long enough: coopPeopleFrame ends it, with the relay's words) */
}

/* Whose adventure is in memory: the room's this game hosts on (H.world, kept under H.owner and H.code) until another
   host's whole world is taken here. Then it's that host's, and never kept under the last room's name */
static void worldTheirs(void) {
    if (H.world && G.on && !ssNetIsHost() && C.took) {
        H.world = 0;
        ssLog("handoff: another host's adventure is in memory now: the last room's co-op copy stays as it is");
    }
}

/* each frame, on or off line (the room's save loading, a switch's next step) */
static void handoffFrame(void) {
    const unsigned long long now = ssNetMs();
    const unsigned long long since = now > H.at ? now - H.at : 0;
    int p;
    worldTheirs();
    handoffKeepFrame();
    fileTest();
    fileClockFrame();
    dayOverFrame();
    succFrame();
    titleJoinFrame();
    takeTest();
    if (hoRejoinFrame()) {
        return; /* (off line between tries: the guest's place tried again) */
    }
    if (!G.on) {
        H.reverted = H.back = 0;
        if (H.phase != HO_IDLE) {
            hoHold(0);
            hoPhase(HO_IDLE); /* (left meanwhile: nothing to finish) */
        }
        return;
    }
    hoTests();
    if (ssNetRoomPassed()) {
        succPassed();
        return;
    }
    if (H.took && (!ssNetIsHost() || H.phase == HO_PENDING || H.phase == HO_OFFERED || H.phase == HO_GOING)) {
        H.took = 0; /* (a guest again, or passing the room on itself: what comes next is that's own) */
    } else if (H.took && ssNetReplaced() != H.tookReplaced) {
        /* the room taken (succession, a hand-off) and confirmed this game's, then its old host came back to the
           place with its ticket (a blip longer than succession's wait: its link back): the relay put it in, and
           this game in again would put it out, the two in turns for good (online_host_gone_back's succession).
           The old host's room it is: this game back in its own place as a guest */
        H.took = 0;
        ssLog("succession: the old host is back in its place: this game steps down to its own as a guest");
        hoStepDown();
        return;
    }
    if (H.takeNow) {
        H.takeNow = 0;
        if (H.phase == HO_ACCEPTED) {
            hoTake();
            return;
        }
    }
    /* every player's word that its game can take a room: a guest's, to the host, as it links */
    if (ssNetIsHost()) {
        for (p = 2; p <= SS_PLAYERS; p++) {
            if (!ssNetLinked(p)) {
                H.can[p] = 0;
            }
        }
    } else if (ssNetLinked(1) && ssNetMe() >= 2) {
        if (!H.canSent && !G.watch && !hoTestOff()) {
            hoWord(1, HO_CAN, HO_VERSION);
            H.canSent = 1;
        }
    } else {
        H.canSent = 0;
    }
    switch (H.phase) {
        case HO_PENDING: {
            const char* why = hoCheck(H.to, 1);
            if (why != NULL) {
                ssLog("handoff: dropped before its calm moment (%s)", why);
                portCoopNotice(why);
                hoPhase(HO_IDLE);
            } else if (now - H.askedAt > HO_CALM_WAIT_MS) {
                hoNotice(H.retries > 0 ? "The room wasn't passed on: %s stayed busy (a battle, a scene or a menu)."
                                       : "The room wasn't passed on: no calm moment came (a battle, a scene or a menu).",
                         H.toName, NULL);
                hoPhase(HO_IDLE);
            } else if (now >= H.retryAt && hoHostCalm()) {
                hoHold(1);
                if (hoOffer(0)) {
                    hoPhase(HO_OFFERED);
                } else {
                    hoHold(0);
                    hoPhase(HO_IDLE);
                }
            }
            break;
        }
        case HO_OFFERED:
            if (!ssNetLinked(H.to) || since > HO_ANSWER_MS) {
                ssLog("handoff: player %d %s: called off", H.to, ssNetLinked(H.to) ? "didn't answer" : "is gone");
                hoWord(H.to, HO_CANCEL, HO_WHY_TIMEOUT);
                hoHold(0);
                hoNotice("%s didn't take the room: you're still the host.", H.toName, NULL);
                hoPhase(HO_IDLE);
            }
            break;
        case HO_GOING:
            if (ssNetHandoffClosed()) {
                ssLog("handoff: this game's host place is %s: the room is player %d's", ssNetHandoffClosed() == 2 ?
                      "taken (the relay: another game took it)" : "gone (its connection closed)", H.to);
                hoBecomeGuest();
            } else if (since > hoEnvMs("TTYD_SYNC_HANDOFF_TAKE", HO_TAKE_MS)) { /* (tests: <seconds>) */
                ssLog("handoff: player %d never took the host place: called off, this game hosts on", H.to);
                hoCancelAll(HO_WHY_TIMEOUT);
                hoHold(0);
                hoNotice("%s didn't take the room: you're still the host.", H.toName, NULL);
                hoPhase(HO_CANCELLED);
            }
            break;
        case HO_CANCELLED:
            if (ssNetHandoffClosed() == 2) {
                ssLog("handoff: player %d took the host place after all: followed", H.to);
                hoBecomeGuest();
            } else if (ssNetHandoffClosed() == 1 || since > HO_LATE_MS) {
                ssNetHandoffHold(0);
                hoPhase(HO_IDLE);
            }
            break;
        case HO_GUESTING:
            if (ssNetLinked(1) && ssNetMe() >= 2) {
                hoWord(1, HO_DONE, 0);
                ssLog("handoff: in the new host's room as player %d: done", ssNetMe());
                if (H.back) {
                    char host[SS_NAME * 2];
                    H.back = 0;
                    hoName(1, host, sizeof(host));
                    hoNotice("%s hosts the room now.", host, NULL);
                }
                hoPhase(HO_IDLE);
            } else if (H.back && G.on && strstr(portStateSyncNote(), "hosting") != NULL) {
                hoRevert(); /* (the relay: no one hosts it; the room is this game's as it was) */
            } else if (H.back) {
                /* (no timer: a full room, or this game's own internet, says nothing of who hosts. Only a host's place
                   held and silent as long as any guest waits for a silent host) */
                if (H.mine.hostN == 0 && ssNetHostSilentMs() > succQuietMs()) {
                    ssLog("succession: the host's place is held but nothing came from it: a dead connection");
                    hoRevert();
                }
            } else if (since > hoRevertMs() && (H.reverted || ssNetHostSilentMs() != 0 ||
                                                strstr(portStateSyncNote(), "hosting") != NULL)) {
                if (!H.reverted) {
                    hoRevert();
                } else if (!H.rejoin) { /* (tries go on while hoRejoinFrame has them: not given up) */
                    hoNotice("The room didn't move: couldn't rejoin.", NULL, NULL);
                    hoPhase(HO_IDLE);
                }
            }
            break;
        case HO_REVERTED:
            if (ssNetHandoffClosed() == 2) {
                ssLog("handoff: player %d took the host place after all: followed (once)", H.to);
                hoBecomeGuest();
            } else if (ssNetHandoffClosed() == 1 || since > HO_LATE_MS) {
                ssNetHandoffHold(0);
                hoPhase(HO_IDLE);
            }
            break;
        case HO_ACCEPTED:
            if (H.goWait) {
                const unsigned long long busy = now > H.goAt ? now - H.goAt : 0;
                if (!ssNetLinked(1)) {
                    ssLog("handoff: the host is gone while this game waited to be free: the offer let go");
                    hoPhase(HO_IDLE);
                } else if (hoTakerCalm()) {
                    ssLog("handoff: free again after %llu ms: this game takes the room", busy);
                    H.goWait = 0;
                    hoTake();
                    return;
                } else if (busy > HO_GO_BUSY_MS) {
                    ssLog("handoff: still busy %llu ms after the go: no", busy);
                    hoWord(1, HO_REFUSE, HO_WHY_BUSY); /* (the host calls it off, and asks again if it can) */
                    hoPhase(HO_IDLE);
                }
                break;
            }
            if (since > HO_GO_WAIT_MS || !ssNetLinked(1)) {
                ssLog("handoff: no go from the host: the offer let go");
                hoPhase(HO_IDLE);
            }
            break;
        case HO_NEWHOST:
            if (!H.confirmed) {
                if (!ssNetSelfDown()) {
                    hoCrashTest("taken"); /* (tests: in the host place, the old host not in yet) */
                }
                if (ssNetHandoffClosed() == 2) {
                    hoStepDown();
                } else if (ssNetHandoffClosed() == 1) {
                    ssNetHandoffHold(0); /* (a drop of its own: in again with the ticket, as any host) */
                } else if (ssNetLinked(H.to) || since > HO_CONFIRM_MS) {
                    H.confirmed = 1;
                    ssNetHandoffHold(0);
                    ssLog("handoff: the room is this game's (%s)", ssNetLinked(H.to) ? "the old host is in it"
                                                                                     : "nobody took it back");
                }
            }
            break;
        case HO_MOVING:
            K.welcomed = 1; /* (the host's link back is the new host, no "welcome back") */
            if (!ssNetLinked(1)) {
                H.linkLost = 1;
            } else if (H.linkLost) {
                hoNotice("%s hosts the room now.", H.toName, NULL);
                hoPhase(HO_IDLE);
            }
            if (since > HO_MOVING_MS) {
                hoPhase(HO_IDLE);
            }
            break;
        default:
            break;
    }
}

/* statesync_coop_pc.inc's host wait: the room moving to its new host (its name, UTF-8), NULL not */
static const char* handoffWaitName(void) {
    return H.phase == HO_MOVING && H.toUtf8[0] != '\0' ? H.toUtf8 : NULL;
}

/* the room's code as the co-op copies are named by it (ssNetCode's way, 7K3Q-RXYM): H.code has no dash, and the copy
   made after hosting on was a second one of the same adventure */
static const char* copyCode(void) {
    static char sCode[sizeof(H.code) + 1];
    if (strlen(H.code) == 8 && strchr(H.code, '-') == NULL) {
        snprintf(sCode, sizeof(sCode), "%.4s-%s", H.code, H.code + 4);
    } else {
        snprintf(sCode, sizeof(sCode), "%s", H.code);
    }
    return sCode;
}

static struct {
    unsigned frame, at; /* the frames this game has hosted (or held) the room's adventure; the last copy's */
    char map[16];
    int played;                    /* that adventure isn't what it was when this game took it */
    unsigned long long hash;       /* ...by its progress as its room was up (0: not yet) */
} sKeep;

/* has the adventure hosted on here changed since this game took the room? (coop_save_pc.c: such a copy has play in it
   that no other file has) */
static int keepPlayed(void) {
    static Progress sP;
    if (!sKeep.played && sKeep.hash != 0) {
        readProgress(&sP);
        sKeep.played = worldHash(&sP) != sKeep.hash;
    }
    return sKeep.played;
}

/* the new host's save (cardWrite, statesync_coop_pc.inc's portStateSyncSaveHeld): the adventure came with the
   room, so it's kept as this player's co-op copy of it, never over their own file (asked: they saved it themselves).
   1: done so */
static int handoffSaveHere(int asked) {
    static uint8_t sImage[PORT_CARD_SLOT_SIZE];
    if (!H.world || !sHostWorld) {
        return 0;
    }
    if (portGameLent()) {
        if (asked) {
            portCoopNotice("A mode is on: nothing is saved, and the file stays as it was.");
        }
        return 1; /* (the copy made before the mode stays) */
    }
    if (portCardLiveImage(sImage) && portCoopCopyWriteAs(H.owner, copyCode(), sImage, sizeof(sImage), ssNetSessionOwn(),
                                                         1, asked || keepPlayed())) {
        portCoopNotice("Saved to your copy of the room's adventure (Save files, Co-op copies).");
        ssLog("handoff: a save: kept as this player's co-op copy of the room's adventure");
    } else {
        portCoopNotice("This is the host's adventure: load your own file to save.");
    }
    return 1;
}

static void handoffWorldGone(void) {
    H.world = 0;
}

/* The adventure as it stands in this game, kept as a co-op copy without a word on screen: the room's, hosted on here
   (as a save of it is, handoffSaveHere), or this host's own as it joins the room a guest hosts on now (under its own
   name). 1 kept (the writer thread has it) */
static int keepCopy(const char* owner, const char* why, int played) {
    static uint8_t sImage[PORT_CARD_SLOT_SIZE];
    const int seq = gp != NULL ? seqGetSeq() : -1;
    if ((seq != SEQ_GAME && seq != SEQ_BATTLE) || seqCheckSeq() || (G.on && (!G.baseline || modeHold()))) {
        return 0; /* (no adventure in memory whole: a room loading, the title, a mode's lent pouch) */
    }
    if (!portCardLiveImage(sImage) ||
        !portCoopCopyWriteAs(owner, copyCode(), sImage, sizeof(sImage),
                             ssNetIsHost() ? ssNetSessionOwn() : ssNetSessionOf(1), 1, played)) {
        return 0;
    }
    ssLog("handoff: this player's co-op copy of %s's adventure kept (%s; %s)", owner[0] != '\0' ? owner : "the host", why,
          gp->currentMapName);
    return 1;
}

int portStateSyncCopyKept(void) {
    return H.world && sHostWorld && (!G.on || ssNetIsHost());
}

static int handoffKeep(const char* why) {
    worldTheirs();
    if (!portStateSyncCopyKept() || !keepCopy(H.owner, why, keepPlayed())) {
        return 0;
    }
    sKeep.at = sKeep.frame;
    snprintf(sKeep.map, sizeof(sKeep.map), "%s", gp->currentMapName);
    return 1;
}

/* each frame, on line or off: the room's adventure hosted on here has no autosave or quick resume of its own (it's no
   file of this player's), and a crash took everything since the last Save Block. Its copy at the guests' pace
   (coopSaveFrame): a new room, at most every 30 seconds, else every 3 minutes, in the field */
static void handoffKeepFrame(void) {
    if (!portStateSyncCopyKept()) {
        memset(&sKeep, 0, sizeof(sKeep));
        return;
    }
    sKeep.frame++;
    if (sKeep.hash == 0 && gp != NULL && seqGetSeq() == SEQ_GAME && !seqCheckSeq() && (!G.on || G.baseline)) {
        static Progress sP;
        readProgress(&sP);
        sKeep.hash = worldHash(&sP);
    }
    if (gp == NULL || gp->inBattle || seqGetSeq() != SEQ_GAME ||
        !(sKeep.frame - sKeep.at >= SAVE_EVERY_FRAMES ||
          (sKeep.frame - sKeep.at >= SAVE_ROOM_FRAMES && strcmp(sKeep.map, gp->currentMapName) != 0))) {
        return;
    }
    if (!handoffKeep(strcmp(sKeep.map, gp->currentMapName) != 0 ? "a new room" : "every few minutes")) {
        sKeep.at += 60; /* (a second on) */
    }
}

/* a phone's app going to the background (portStateSyncBackground) as a room's host: the room to the guest with the
   best link, the offer its own go (no answer can come back while the app is held). 1: handed on */
static int handoffAway(void) {
    int p, best = 0, bestRtt = 0;
    const char* v = getenv("TTYD_SYNC_HANDOFF_AWAY");
    const int phone = coopPlatformSelf() == PORT_SYNC_OS_IOS || coopPlatformSelf() == PORT_SYNC_OS_ANDROID;
    if (!(phone || (v != NULL && *v == '1')) || !G.on || !ssNetIsHost() || !hoRests() || !hoHostCalm()) {
        return 0;
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        const int rtt = ssNetRttMs(p);
        if (portStateSyncHandoffCan(p, NULL) && (best == 0 || (rtt >= 0 && (bestRtt < 0 || rtt < bestRtt)))) {
            best = p;
            bestRtt = rtt;
        }
    }
    if (best == 0) {
        return 0;
    }
    H.to = best;
    H.leave = 0;
    hoName(best, H.toName, sizeof(H.toName));
    hoHold(1);
    if (!hoOffer(1)) {
        hoHold(0);
        return 0;
    }
    hoGoAll();
    ssLog("handoff: the app goes to the background: the room to player %d", best);
    return 1;
}

/* back in front (portStateSyncBackground): the hand-off it began goes on from now (its wait counts from here) */
static int handoffBack(void) {
    if (H.phase == HO_GOING && H.autoGo) {
        H.at = ssNetMs();
        ssLog("handoff: back in front: is the host place the new host's?");
        return 1;
    }
    return 0;
}

/* ---- Succession (protocol 5; docs/STATE_SYNC.md "When the host leaves") ----
 *
 * Playing together in a relay room, every guest's mirror is the host's world at its revision, and every guest's
 * game follows the host's room: any of them can host on from there. So the host keeps each guest told (HO_SUCC,
 * on any change and every 10 seconds) of what taking its place needs (its session id and relay ticket, its
 * players' ids by place, its list name, the seats) and of the order its guests come in (by player number). The
 * host's Leave says who goes first (HO_SUCC_GO, then it leaves without a goodbye): that guest takes the room at
 * once. A host gone without a word: once the relay says its place is empty (its connection closed) the first guest
 * in the order whose own connection is up takes it after SUCC_MS, the next SUCC_NEXT_MS later if the room is still
 * without a host; with no word from the relay (the host's link silent, its connection not closed) only after
 * SUCC_QUIET_MS. Taking it: this game's own state as a save (the world pinned to the mirror, the host's room),
 * loaded and hosted with the old host's session and ticket (as a hand-off's taker does, hoTake), its world
 * carried on at the old host's revision (worldCarryPut): the others' games see their host come back, the same
 * session, and their mirrors are in step with it at once. A take that loses to another (the relay's "Replaced")
 * goes back to its own place as a guest (HO_NEWHOST's step down). */

#define SUCC_MS 15000ull       /* the relay said the host's place is empty: the first in the order takes it then */
#define SUCC_NEXT_MS 10000ull  /* each next in the order this much later */
#define SUCC_QUIET_MS 45000ull /* the host only silent (no word from the relay): this long first */
#define SUCC_EVERY 600u        /* the host: its record again at least every this many frames */
#define SUCC_LEN (HO_HEAD + SS_PLAYERS - 1) /* the record: an offer's head, then the order (player numbers, 0 ends) */

/* the host's last save as it came (titleJoinImage), and its room */
static uint8_t sTitleImage[PORT_CARD_SLOT_SIZE];
static char sTitleImageRoom[16];
static int sTitleImageOk;
/* the game's own clocks (play time, and the ones its timers read) since that save came, on this game's clocks: a guest
   that hosts the room on adds them to the save's (succFile) */
#define FILE_CLOCKS 7
static OSTime sFileRan[FILE_CLOCKS];
static OSTime sFileLast[FILE_CLOCKS];

static OSTime* fileClock(GlobalWork* g, int i) {
    switch (i) {
        case 0:
            return &g->renderTime;
        case 1:
            return &g->renderFieldTime;
        case 2:
            return &g->systemLv0Time;
        case 3:
            return &g->systemLv1Time;
        case 4:
            return &g->systemLv2Time;
        case 5:
            return &g->retraceLocalTime; /* (the file's play time as shown, and what the contact lens, the Troubles' mail
                                            and the shops' double points wait by) */
        default:
            return &g->systemLv3Time;
    }
}

/* each frame: what each clock ran (a jump is another file loaded, not time played) */
static void fileClockFrame(void) {
    int i;
    for (i = 0; gp != NULL && i < FILE_CLOCKS; i++) {
        const OSTime now = *fileClock(gp, i);
        const OSTime ran = now - sFileLast[i];
        if (ran > 0 && ran < (OSTime)OS_TIMER_CLOCK * 10) {
            sFileRan[i] += ran;
        }
        sFileLast[i] = now;
    }
}

static struct {
    /* the host: what each player was last told, and when */
    uint8_t sent[SS_PLAYERS + 1][SUCC_LEN];
    unsigned sentAt[SS_PLAYERS + 1];
    int sentOk[SS_PLAYERS + 1];
    int nobody[SS_PLAYERS + 1]; /* ... that nobody comes after it now (succWithdraw) */
    int leaveTo; /* LeavePass's pick (0: the first in the order) */
    /* a guest: the host's last record */
    int have;
    uint8_t rec[SUCC_LEN];
    int go;                    /* the host left on purpose: the player it named (0 none) */
    unsigned long long lostAt; /* the host's link gone since (0 linked) */
    int waitSaid;
    unsigned long long settleAt; /* a guest whose turn it is: since when it settles (succSettled; 0 not) */
    int named; /* the host: a guest who may host on was in the room, as of its own last moment in it */
} SC;

/* a host that says nothing this long is gone, for its guests and for an old host back in the room alike */
static unsigned long long succQuietMs(void) {
    return hoEnvMs("TTYD_SYNC_SUCCESSION_WAIT", SUCC_QUIET_MS);
}

static int succOff(void) {
    /* tests: $TTYD_SYNC_SUCCESSION_OFF=1 plays a game from before succession */
    const char* v = getenv("TTYD_SYNC_SUCCESSION_OFF");
    return v != NULL && *v == '1';
}

/* the host: its room goes on without it (the Lab "succession"; off: the host's Leave ends the room, as before).
   The host's own switch decides for its room: a guest follows the host's record whatever its own says */
static int succHostOff(void) {
    return succOff() || !portLabOn("succession");
}

/* the host: that player could take the room (a co-op player, linked, not watching, not stepped away) */
static int succCan(int p) {
    return p >= 2 && p <= SS_PLAYERS && ssNetLinked(p) && present(p) && !G.pl[p].info.watch && coopPlayer(p) &&
           !ssPlayerAway(p) && mayTake(p);
}

/* the host: its record (go: HO_SUCC_GO naming that player), its length, 0 none (not a relay room playing
   together, nobody to take it) */
static int succRecord(uint8_t* m, int go) {
    const SsNetResume mine = H.mine;
    int seats[5];
    int p, n = 0, ok;
    if (succHostOff() || !G.on || !ssNetIsHost() || !ssNetRoom() || !ssNetConnected() || !coopTogether() ||
        modeHold() || adventureLent()) {
        return 0;
    }
    memcpy(seats, H.seats, sizeof(seats)); /* (a hand-off under way keeps its own: hoHead writes both) */
    ok = hoHead(m, go ? HO_SUCC_GO : HO_SUCC, go, 0);
    H.mine = mine;
    memcpy(H.seats, seats, sizeof(seats));
    if (!ok) {
        return 0;
    }
    memset(m + HO_HEAD, 0, SS_PLAYERS - 1);
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (succCan(p)) {
            m[HO_HEAD + n++] = (uint8_t)p;
        }
    }
    return n > 0 ? SUCC_LEN : 0;
}

/* what a save has of the file and the shared world hasn't (succFile), as one number: the shops, the parlor, the shop
   points, the mail, the lottery ... Without the clocks */
static unsigned long long fileHash(void) {
    const PouchData* pd = pouchGetPtr();
    unsigned long long h = 0xCBF29CE484222325ull;
    h = fnv(bdsw, sizeof(BadgeShopWork), h);
    h = fnv(&yuwp->keptTokens, sizeof(yuwp->keptTokens), h);
    h = fnv(&yuwp->tokens, sizeof(yuwp->tokens), h);
    h = fnv(yuwp->recordOn, sizeof(yuwp->recordOn), h);
    h = fnv(yuwp->recordScore, sizeof(yuwp->recordScore), h);
    h = fnv(&_jdt.readFlags, sizeof(_jdt.readFlags), h);
    h = fnv(&gp->lotteryInfo, sizeof(gp->lotteryInfo), h);
    h = fnv(pd->emailIds, sizeof(pd->emailIds), h);
    h = fnv(pd->emailReceivedFlags, sizeof(pd->emailReceivedFlags), h);
    h = fnv(pd->emailReadFlags, sizeof(pd->emailReadFlags), h);
    h = fnv(&pd->shopPoints, sizeof(pd->shopPoints), h);
    h = fnv(&pd->shopPointRewardFlags, sizeof(pd->shopPointRewardFlags), h);
    h = fnv(&pd->merleeCurseUsesRemaining, 3, h); /* (the uses, the turns, the kind) */
    return h;
}

/* the host with a successor named: bought, mailed or drawn something: its save to the guests soon (else at the next
   room or 3 minutes on), or the one hosting on would have the badge in the shop again */
static void succFileFrame(void) {
    static unsigned long long sHash;
    static unsigned sChangedAt;
    unsigned long long h;
    if (!SC.named || G.frame % 30 != 0 || G.seq != SEQ_GAME || seqCheckSeq() || !G.baseline || gp == NULL ||
        bdsw == NULL || yuwp == NULL) {
        return;
    }
    h = fileHash();
    if (h != sHash) {
        sChangedAt = sHash != 0 ? G.frame | 1 : 0;
        sHash = h;
    } else if (sChangedAt != 0 && G.frame - sChangedAt >= 120 && G.frame - sSaveOut.lastAt >= 600) {
        sChangedAt = 0;
        sSaveOut.lastAt = 0; /* (coopSaveFrame: at once) */
    }
}

/* the host in a mode (or a chapter played again): each guest told that nobody comes after it for now. Its game follows
   this one's room, and a host gone from there without a word left it hosting a run's Mario on a floor with no way out.
   (An empty order: a 0.7.1 guest reads it so too.) One who came while the mode was on, or was back from a blip in it, is
   told too, and all of them now and then, as with a record: never told, he kept the run as his copy of the adventure
   when the relay's day ended (dayOverFrame) */
static void succWithdraw(void) {
    static uint8_t m[SUCC_LEN];
    const int lent = !succOff() && ssNetRoom() && coopTogether() && adventureLent();
    int p;
    memset(m, 0, sizeof(m));
    m[0] = HO_SUCC;
    m[1] = HO_VERSION;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (!ssNetLinked(p) ||
            (!SC.sentOk[p] && (!lent || (SC.nobody[p] && G.frame - SC.sentAt[p] < SUCC_EVERY)))) {
            continue;
        }
        ssNetSendRelTo(p, SS_R_HANDOFF_WORD, m, sizeof(m));
        if (!SC.nobody[p]) {
            ssLog("succession: player %d told that nobody comes after this host for now (a mode is on)", p);
        }
        SC.sentAt[p] = G.frame;
        SC.sentOk[p] = 0;
        SC.nobody[p] = 1;
    }
}

/* the host each frame: each guest told of a change, and again now and then (a guest back from a blip has it) */
static void succHostFrame(void) {
    static uint8_t m[SUCC_LEN];
    int p, n;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (!ssNetLinked(p)) {
            SC.sentOk[p] = SC.nobody[p] = 0;
        }
    }
    if (!ssNetSelfDown()) { /* (its own link down says nothing of theirs: they are still there, and take the room) */
        SC.named = 0;
        for (p = 2; p <= SS_PLAYERS; p++) {
            SC.named |= SC.sentOk[p];
        }
        {
            /* (under the soonest a guest takes the room its own ticket is safe; past the longest, a taken place is a
               guest's) */
            const unsigned long long test = hoEnvMs("TTYD_SYNC_SUCCESSION_WAIT", 0);
            ssNetSuccessor(SC.named, (int)((test != 0 ? test : SUCC_MS - 1000ull) / 1000ull),
                           (int)(succQuietMs() / 1000ull));
        }
    }
    succFileFrame();
    if (G.frame % 30 != 0 || !hoRests()) {
        return;
    }
    n = succRecord(m, 0);
    if (n != 0) {
        ssNetHostSucc(m + HO_HEAD, SS_PLAYERS - 1);
    } else if (succHostOff() || !coopTogether() || modeHold() || adventureLent()) {
        ssNetHostSucc(NULL, 0); /* (not a moment without players: their names are for just such a one) */
        succWithdraw();
    }
    if (n == 0) {
        return;
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (!ssNetLinked(p) ||
            (SC.sentOk[p] && !memcmp(SC.sent[p], m, (size_t)n) && G.frame - SC.sentAt[p] < SUCC_EVERY)) {
            continue;
        }
        if (!SC.sentOk[p] || memcmp(SC.sent[p] + HO_HEAD, m + HO_HEAD, SS_PLAYERS - 1) != 0) {
            ssLog("succession: player %d told who comes after this host: players %d %d %d", p, m[HO_HEAD],
                  m[HO_HEAD + 1], m[HO_HEAD + 2]);
        }
        ssNetSendRelTo(p, SS_R_HANDOFF_WORD, m, (size_t)n);
        memcpy(SC.sent[p], m, (size_t)n);
        SC.sentAt[p] = G.frame;
        SC.sentOk[p] = 1;
        SC.nobody[p] = 0;
    }
}

int portStateSyncSuccessionCan(int player) {
    static uint8_t m[SUCC_LEN];
    int i;
    if (succRecord(m, 0) == 0) {
        return 0;
    }
    for (i = 0; i < SS_PLAYERS - 1; i++) {
        if (m[HO_HEAD + i] != 0 && (player == 0 || m[HO_HEAD + i] == player)) {
            return 1;
        }
    }
    return 0;
}

/* coopLeave (the host's Leave, not LeaveEnd): the room passed on at once; 1 done (no goodbye then) */
static int succLeave(void) {
    static uint8_t m[SUCC_LEN];
    char name[SS_NAME * 2];
    int p, to;
    if (succRecord(m, 0) == 0 || !hoRests()) {
        return 0;
    }
    to = SC.leaveTo >= 2 && succCan(SC.leaveTo) ? SC.leaveTo : m[HO_HEAD];
    SC.leaveTo = 0;
    m[0] = HO_SUCC_GO;
    m[HO_AT_TO] = (uint8_t)to;
    ssNetHostPass(to);
    sLeftPassed = 1;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (ssNetLinked(p)) {
            ssNetSendRelTo(p, SS_R_HANDOFF_WORD, m, SUCC_LEN);
        }
    }
    hoName(to, name, sizeof(name));
    ssLog("succession: the host leaves: the room passes to player %d (the others follow it)", to);
    hoNotice("You passed the room to %s.", name, NULL);
    return 1;
}

int portStateSyncLeavePass(int player) {
    if (!portStateSyncSuccessionCan(player)) {
        return 0;
    }
    SC.leaveTo = player;
    portStateSyncLeave();
    return 1;
}

void portStateSyncLeaveEnd(void) {
    sLeaveEnd = 1;
    portStateSyncLeave();
    sLeaveEnd = 0;
}

/* a guest: the host said that nobody comes after it now (succWithdraw: what it plays isn't the adventure as a save has
   it) */
static int succNobody(void) {
    return SC.have && SC.rec[HO_HEAD] == 0;
}

/* a guest: the host's record, or its Leave's word */
static void succRel(int from, const uint8_t* p, size_t n) {
    if (ssNetIsHost() || from != 1 || n < SUCC_LEN || succOff() || G.watch) {
        return;
    }
    if (!SC.have || memcmp(SC.rec + HO_HEAD, p + HO_HEAD, SS_PLAYERS - 1) != 0) {
        ssLog("succession: after the host: players %d %d %d (this game player %d)", p[HO_HEAD], p[HO_HEAD + 1],
              p[HO_HEAD + 2], ssNetMe());
    }
    memcpy(SC.rec, p, SUCC_LEN);
    SC.have = 1;
    if (p[0] == HO_SUCC_GO) {
        SC.go = p[HO_AT_TO];
        ssLog("succession: the host leaves: player %d takes the room%s", SC.go,
              SC.go == ssNetMe() ? " (this game)" : "");
        if (SC.go != ssNetMe() && H.phase == HO_IDLE) {
            /* (the others: the room's move said, as a hand-off's; they wait for its new host as for any host's
               return) */
            H.to = SC.go;
            H.linkLost = 0;
            hoName(1, H.fromName, sizeof(H.fromName));
            hoName(H.to, H.toName, sizeof(H.toName));
            snprintf(H.toUtf8, sizeof(H.toUtf8), "%s", portStateSyncPlayerName(H.to));
            hoPhase(HO_MOVING);
            hoNotice("%s passes the room to %s...", H.fromName, H.toName);
        }
    }
}

/* a guest: calm enough to take the room (its own game as the save: the field, no battle, no room loading) */
static int succCalm(void) {
    if (getenv("TTYD_SYNC_TEST_BUSY") != NULL) {
        return 0; /* (tests: a player in a battle or a menu for as long as it takes) */
    }
    return gp != NULL && G.seq == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && !portOnlineEndUp() && G.baseline &&
           !portGameLent() && /* (the host's run, or the ring of its boss rush: no adventure to host on) */
           portCardSnapshotHeld() == NULL; /* (Mario in the air: no save of it yet, and the room was given up) */
}

/* A guest about to take the room: the host's world whole in its hands first. Held in the host's scene (or on its way
   into one, or a battle's invitation), everything the host sent since waited for that scene's end, and leaving the
   room threw it away: what the scene had given everyone was gone. So the scene is let go, and what waited is taken.
   1: nothing left to wait for (at most 10 s of a flight from a battle) */
#define SUCC_SETTLE_MS 10000ull
static int succSettled(void) {
    const unsigned long long now = ssNetMs();
    if (SC.settleAt == 0) {
        SC.settleAt = now | 1;
        if (ssBattleHeld()) {
            ssLog("succession: held in the old host's scene as it goes: let go, what it sent meanwhile taken first");
            ssBattleStop();
        }
    }
    if (msSince(SC.settleAt, now) >= SUCC_SETTLE_MS) {
        return 1;
    }
    if (ssBattleBusy()) {
        return 0;
    }
    flushDeferred();
    return !ssNewsWaiting();
}

/* The old host's save as it last sent it (coopSaveRel, for this player's copy): everything a save has and the shared
   world hasn't, the clocks with what was played since. This game's own are its player's file's: its play time (the
   timers in the shared words count on the host's: a 3 minute wait took hours, or none), its shops' stock (a badge the
   host had bought for sale again), its shop points, mail and lottery */
static void succFile(void) {
    static CardSaveSlot sSlot;
    PouchData* pd = pouchGetPtr();
    const PouchData* hp = &sSlot.data.pouch;
    GlobalWork* hg = &sSlot.data.global;
    int i;
    if (!sTitleImageOk || strcmp(sTitleImageRoom, ssNetCode()) != 0 || bdsw == NULL || yuwp == NULL ||
        !portCardSlotFromImage(sTitleImage, &sSlot) ||
        (sSlot.data.flags & (CARD_SAVE_FLAG_EMPTY | CARD_SAVE_FLAG_CORRUPT))) {
        ssLog("succession: no save of the old host's here: the play time, the shops and the mail as this game has them");
        return;
    }
    memcpy(bdsw, &sSlot.data.badgeShop, sizeof(BadgeShopWork));
    memcpy(yuwp, &sSlot.data.parlor, sizeof(PiantaParlorWork));
    memcpy(&_jdt.readFlags, &sSlot.data.informant, sizeof(_jdt.readFlags));
    for (i = 0; i < FILE_CLOCKS; i++) {
        const OSTime saved = *fileClock(hg, i);
        *fileClock(gp, i) = (saved > 0 ? saved : 0) + sFileRan[i];
    }
    gp->lotteryInfo = hg->lotteryInfo;
    memcpy(gp->playerName, hg->playerName, sizeof(gp->playerName));
    gp->playerName[sizeof(gp->playerName) - 1] = 0;
    gp->saveCount = hg->saveCount;
    memcpy(pd->emailIds, hp->emailIds, sizeof(pd->emailIds));
    memcpy(pd->emailReceivedFlags, hp->emailReceivedFlags, sizeof(pd->emailReceivedFlags));
    memcpy(pd->emailReadFlags, hp->emailReadFlags, sizeof(pd->emailReadFlags));
    pd->shopPoints = hp->shopPoints;
    pd->shopPointRewardFlags = hp->shopPointRewardFlags;
    pd->merleeCurseUsesRemaining = hp->merleeCurseUsesRemaining;
    pd->turnsUntilMerleeActivation = hp->turnsUntilMerleeActivation;
    pd->merleeNextCurseType = hp->merleeNextCurseType;
    pd->superBowserCoins = hp->superBowserCoins;
    pd->superBowserScore = hp->superBowserScore;
    pd->powerBounceRecord = hp->powerBounceRecord;
    memcpy(pd->yoshiName, hp->yoshiName, sizeof(pd->yoshiName));
    pd->yoshiName[sizeof(pd->yoshiName) - 1] = '\0';
    ssLog("succession: the badge shops and the Pianta Parlor from the old host's last save, and its play time, shop "
          "points, mail and lottery");
}

/* the file's own part as this game has it now, for the log: hours played, shop points, badges in stock */
static void fileSay(const char* what) {
    int i, stock = 0;
    for (i = 0; bdsw != NULL && i < (int)sizeof(bdsw->special_table); i++) {
        stock += bdsw->special_table[i];
    }
    ssLog("succession: %s: %d hours played, %d shop points, badge stock %d", what,
          (int)(gp->retraceLocalTime / ((OSTime)OS_TIMER_CLOCK * 3600)), pouchGetPtr()->shopPoints, stock);
}

/* tests: $TTYD_SYNC_TEST_FILE=<hours>:<shop points>:<badge stock>, this game's file as one played that long with that
   many points and that much in stock, once the game is in the field */
static void fileTest(void) {
    static int sDone = -1;
    int hours = 0, points = 0, stock = 0, i;
    const char* v;
    if (sDone == 1 || (sDone < 0 && (v = getenv("TTYD_SYNC_TEST_FILE")) == NULL && (sDone = 1) == 1) || gp == NULL ||
        bdsw == NULL || seqGetSeq() != SEQ_GAME || seqCheckSeq()) {
        return;
    }
    sDone = 1;
    (void)sscanf(getenv("TTYD_SYNC_TEST_FILE"), "%d:%d:%d", &hours, &points, &stock);
    for (i = 0; i < FILE_CLOCKS; i++) {
        *fileClock(gp, i) = (OSTime)OS_TIMER_CLOCK * 3600 * hours + OS_TIMER_CLOCK * 60;
    }
    pouchGetPtr()->shopPoints = (s16)points;
    memset(bdsw->special_table, 0, sizeof(bdsw->special_table));
    bdsw->special_table[0] = (u8)stock;
    fileSay("this game's own file (a test's)");
}

/* a guest: this game takes the room from the host's record */
static void succTake(const char* why) {
    int s;
    if (ssNetHostN() == 0) {
        ssLog("succession: no way to take the room here: this relay doesn't number the hosts");
        SC.have = 0;
        return;
    }
    if (W.have) {
        worldPin(); /* (its link gone, nothing held this game's memory to the host's world: whatever its own copy of
                       the room's scripts wrote since would have become everyone's story) */
    }
    succFile();
    fileSay("the room's file");
    if (!portCardSnapshot(H.image)) {
        ssLog("succession: no save of this game to host from (not in a file's game): not taken");
        SC.have = 0;
        return;
    }
    H.hostNonce = hoGet64(SC.rec + HO_AT_NONCE);
    for (s = 0; s < SS_PLAYERS - 1; s++) {
        H.peers[s] = hoGet64(SC.rec + HO_AT_PEERS + 8 * s);
    }
    hoTextGet(H.list, sizeof(H.list), SC.rec + HO_AT_LIST, HO_LIST);
    for (s = 1; s <= 4; s++) {
        H.seats[s] = SC.rec[HO_AT_SEATS + s - 1];
    }
    H.to = ssNetMe();
    H.leave = 1; /* (the old host's seat isn't kept for it: it's gone) */
    H.autoGo = 0;
    hoName(1, H.fromName, sizeof(H.fromName));
    ssLog("succession: %s: this game takes the room (player %d, the host's session and ticket; world rev %u)", why,
          ssNetMe(), W.rev);
    SC.have = 0;
    SC.go = 0;
    SC.lostAt = 0;
    hoPhase(HO_ACCEPTED); /* (as a hand-off's taker after its yes) */
    hoTake();
}

/* a guest each frame: the host gone, its successor's turn */
static void succGuestFrame(void) {
    const unsigned long long now = ssNetMs();
    unsigned long long wait, test;
    int i, rank = -1;
    const int me = ssNetMe();
    if (!SC.have || G.watch) {
        SC.lostAt = 0;
        return;
    }
    if (ssNetLinked(1)) {
        if (SC.lostAt != 0) {
            /* (the host back, or a new one: its own record comes; this one's stale) */
            SC.have = 0;
            SC.go = 0;
        }
        SC.lostAt = 0;
        SC.waitSaid = 0;
        SC.settleAt = 0;
        return;
    }
    if (!C.was || !ssNetRoom() || K.bye || K.kicked || (H.phase != HO_IDLE && H.phase != HO_MOVING)) {
        return;
    }
    if (SC.lostAt == 0) {
        SC.lostAt = now | 1;
    }
    for (i = 0; i < SS_PLAYERS - 1; i++) {
        if (SC.rec[HO_HEAD + i] == me) {
            rank = i;
        }
    }
    if (rank < 0) {
        return;
    }
    test = hoEnvMs("TTYD_SYNC_SUCCESSION_WAIT", 0); /* (tests: <seconds> in place of 15 and 45) */
    wait = (test != 0 ? test : ssNetHostGoneWord() ? SUCC_MS : SUCC_QUIET_MS) + SUCC_NEXT_MS * (unsigned long long)rank;
    if (SC.go == me) {
        wait = 0; /* (named by the host's Leave: at once) */
    }
    if (msSince(SC.lostAt, now) < wait || ssNetSelfDown()) {
        return;
    }
    if (!succCalm()) {
        if (!SC.waitSaid) {
            SC.waitSaid = 1;
            ssLog("succession: this game's turn to take the room: waiting for the field (a battle, a room loading)");
        }
        return;
    }
    if (!succSettled()) {
        return;
    }
    SC.settleAt = 0;
    succTake(SC.go == me              ? "the host left and named this game"
             : ssNetHostGoneWord()    ? "the host's place is empty"
                                      : "the host is silent");
}

/* tests: $TTYD_SYNC_TEST_TAKE=<frame>|removed: a modified guest that asks the relay for the host's place out of turn, with
   the host's ticket if the host sent it (0.7.0's did), else its own. At that frame, the host still
   there; or once the host has removed it */
static void takeTest(void) {
    static SsNetResume own;
    static char ticket[HO_TICKET];
    static uint64_t nonce;
    static int sDone;
    const char* v = getenv("TTYD_SYNC_TEST_TAKE");
    const int removed = v != NULL && strcmp(v, "removed") == 0;
    if (v == NULL || sDone || strcmp(v, "old") == 0) {
        return;
    }
    if (G.on && !ssNetIsHost() && ssNetLinked(1) && ssNetMe() >= 2 && SC.have) {
        ssNetResumeInfo(&own);
        nonce = hoGet64(SC.rec + HO_AT_NONCE);
        hoTextGet(ticket, sizeof(ticket), SC.rec + HO_AT_TICKET, HO_TICKET);
    }
    if (own.where[0] == '\0' || (removed ? G.on && !K.kicked && !ssNetFailed() : G.frame < (unsigned)atoi(v))) {
        return;
    }
    sDone = 1;
    ssLog("test: a modified game asks for the host's place (%s, with %s ticket)", removed ? "removed" : "the host there",
          ticket[0] != '\0' ? "the host's" : "its own");
    if (G.on) {
        hoQuietLeave();
    }
    ssNetResumeSet(nonce, ticket[0] != '\0' ? ticket : own.ticket, 0, NULL);
    if (own.hostN != 0) {
        ssNetResumeHost(own.hostN, SS_HOST_TAKE);
    }
    snprintf(sHostCode, sizeof(sHostCode), "%s", own.where);
    (void)portStateSyncHost(0, 0);
    sHostCode[0] = '\0';
}

static int successionNamed(void) {
    return SC.named;
}

/* portStateSyncResume: a host whose game closed, back too late to take its room as its host */
static int resumeAsPlayer(const SsResumeFile* r) {
    int p, ok;
    memset(H.seats, 0, sizeof(H.seats));
    H.seats[r->hostSeat >= 2 && r->hostSeat <= 4 ? r->hostSeat : 1] = 1;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (r->lastSeat[p] >= 1 && r->lastSeat[p] <= 4) {
            H.seats[r->lastSeat[p]] = p;
        }
    }
    ok = succReturn(&r->net, 0);
    return ok;
}

static void succFrame(void) {
    if (!G.on) {
        memset(&SC, 0, sizeof(SC));
        return;
    }
    if (ssNetIsHost()) {
        succHostFrame();
    } else {
        succGuestFrame();
    }
}

/* ---- a guest that joined on the title, playing together (headless builds) ----
 * Aurora's title follows the host's pick into a game (together_aurora.c guestGo: the title's file for the modes),
 * and the host's room brings that game along. A build without that title (headless) has nothing to start a game
 * with but its attract demo: a guest joined there waited on the title until the demo began (c60-005/051/056).
 * Here it does what Aurora's does, with the host's save that came for its co-op copy: loaded through the hand-off's
 * slot (in memory only, the player's own card kept), into a game the host's room then brings along. */
static void titleJoinImage(const uint8_t* p, size_t n) {
    if (p != NULL && n == PORT_CARD_SLOT_SIZE) {
        memcpy(sTitleImage, p, n);
        snprintf(sTitleImageRoom, sizeof(sTitleImageRoom), "%s", ssNetCode());
        sTitleImageOk = 1;
        memset(sFileRan, 0, sizeof(sFileRan));
    }
}

static void titleJoinFrame(void) {
#ifndef TTYD_BACKEND_AURORA
    int step;
    if (!G.on || ssNetIsHost() || G.watch || !sTitleImageOk) {
        return; /* (the image kept across a Leave: a guest back on the title rejoins before the host's next save) */
    }
    static unsigned long long sAt;
    step = ssJoinWorldStep();
    if (seqGetSeq() != SEQ_TITLE || seqCheckSeq() || (step != 2 && step != 3) ||
        (sAt != 0 && ssNetMs() - sAt < 10000ull)) {
        return;
    }
    sAt = ssNetMs(); /* (once: the game starting takes a few frames on the title) */
    if (!portCardSlotHold(HO_SLOT, 1)) {
        return;
    }
    portCardImageDropExtra(sTitleImage); /* (the host's own block: never taken for this game's) */
    if (portCardLoadSlotImage(HO_SLOT, sTitleImage)) {
        portContinueGame(HO_SLOT);
        sHostWorld = 1; /* (the room's adventure: never saved over this player's own file) */
        snprintf(sWorldRoom, sizeof(sWorldRoom), "%s", ssNetCode());
        K.ownSlot = -1; /* (the slot it came by isn't this player's file) */
        ssLog("co-op: joined on the title: into a game from the host's save (the host's room brings it along)");
    } else {
        ssLog("co-op: joined on the title: the host's save didn't load here");
    }
    portCardSlotHold(HO_SLOT, 0);
#endif
}
