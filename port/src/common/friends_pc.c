/* Friends: port/include/port/friends.h. The core (friends_core_pc.c) joined to the link, the menus and the rest. */
#include "port/friends.h"
#include "port/field_ask.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/friends_core.h"
#include "port/hub.h"
#include "port/labs.h"
#include "port/letters.h"
#include "port/online.h"
#include "port/online_direct.h"
#include "port/online_fail.h"
#include "port/online_social.h"
#include "port/online_switch.h"
#include "port/settings.h"
#include "port/tr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

WIRE_SIZE(FriendMsg, 40);
_Static_assert((int)FRIEND_ASK == FC_ASK && (int)FRIEND_YES == FC_YES && (int)FRIEND_DONE == FC_DONE &&
                   (int)FRIEND_PROOF == FC_PROOF,
               "the core's steps");

void portCoopNotice(const char* english);   /* second_player_pc.c: a notice over the picture ... */
void portCoopNoticeMade(const char* shown); /* ... and one in the game's encoding (it keeps the pointer) */

#define MAIL (PORT_LETTERS_ADDRESS + 1)
#define SECOND 60 /* frames */
#define SENDS_A_FRAME 4
#define ASK_AGAIN 3 /* an ask whose line dropped goes again by itself this often */

static FcCore C;
static int sOpened;

/* one link's meeting (FC_LINKS: the host's guests by player number, a guest's host the first) */
static struct {
    int open;
    uint64_t session;
    uint8_t binding[FC_BINDING];
    uint32_t tag;        /* FriendMsg.id */
    uint64_t askSession; /* this player pressed Add for that session, not friends yet */
    uint32_t askReplaces;
    int askTimes;
    int wants;           /* this player said yes to them here: tell when it's done */
} K[FC_LINKS];

static struct {
    uint64_t own;          /* this game's session, 0 in no room */
    char code[FC_CODE + 1];
    uint64_t trusted[8];   /* the sessions this game may follow in its pair's room: proved ones, and its own as the host
                              (a room passed on keeps its host's session) */
    int trustedAt;
    unsigned frame;
    int notThem;           /* a host who couldn't prove to be the friend was just left */
    struct {
        int on;
        unsigned epoch;
    } muted[SS_PLAYERS + 1]; /* players with no link of this game's (a guest's fellow guests), for this room */
} R;

/* the letters address of each friend (key: a name for the friendship made from its secret), and addresses nothing is
   taken from: friends removed. <user>/friends_private/mail.txt */
static struct {
    int loaded;
    struct {
        char key[FC_CODE + 1], mail[MAIL];
    } pal[FC_MAX];
    int pals;
    char out[FC_MAX][MAIL]; /* nothing more from these */
    int outs;
    char drop[FC_MAX][FC_CODE + 1]; /* friends removed while the list couldn't be read */
    int drops;
    char run[FC_SESSIONS][MAIL]; /* muted players who aren't friends, for this run */
    int runs;
} M;

int portFriendsOn(void) {
    return portOnl(PORT_ONL_FRIEND) && portLabOn("friends") && portSettingsUserPath() != NULL;
}

/* tests, screenshots: $TTYD_FRIENDS_TEST=<n>: n made-up friends (never saved) */
static void testList(void) {
    static const char* const kNames[] = {"Kylie", "Toad", "Marten van der Berg", "WWWWWWWWWWWWWWWWWWWWWWWW", "Zess T.", "Flavio"};
    const char* v = getenv("TTYD_FRIENDS_TEST");
    int i, n = v != NULL ? atoi(v) : 0;
    if (n <= 0) {
        return;
    }
    n = n > FC_MAX ? FC_MAX : n;
    C.file = FC_FILE_NEWER; /* (its list is never written over) */
    memset(C.row, 0, sizeof(C.row));
    for (i = 0; i < n; i++) {
        FcRow* r = &C.row[i];
        r->id = C.nextId = (uint32_t)i + 1;
        r->state = i == 4 ? FC_PENDING : FC_FRIEND;
        r->muted = i == 2;
        r->seq = (uint32_t)(n - i);
        r->last = (int64_t)time(NULL) - (int64_t)i * 86400;
        r->mine[0] = (uint8_t)i;
        r->theirs[0] = (uint8_t)(i + 1);
        if (i < 6) {
            snprintf(r->name, sizeof(r->name), "%s", kNames[i]);
        } else {
            snprintf(r->name, sizeof(r->name), "Player no. %d", i + 1);
        }
    }
    C.nextId++;
    C.rows = n;
    C.gen++;
}

static int ready(void) {
    if (!portFriendsOn()) {
        return 0;
    }
    if (!sOpened) {
        const int file = portFcOpen(&C, portSettingsUserPath());
        sOpened = 1;
        printf("[friends] the list: %d entries (file %d)\n", C.rows, file);
        fflush(stdout);
        testList();
    }
    return 1;
}

/* ---- codes ---- */

/* a code without its dash: 1 it's a whole one */
static int plainCode(const char* code, char out[FC_CODE + 1]) {
    int n = 0;
    for (; code != NULL && *code != '\0'; code++) {
        if (*code == '-' || *code == ' ') {
            continue;
        }
        if (n == FC_CODE) {
            return 0;
        }
        out[n++] = (char)(*code >= 'a' && *code <= 'z' ? *code - 32 : *code);
    }
    out[n] = '\0';
    return n == FC_CODE;
}

/* the friend whose own room that is, 0 none (kept for the last code asked: made anew only as the list changes) */
static uint32_t pairOf(const char* code) {
    static char sCode[FC_CODE + 1];
    static uint32_t sGen, sId;
    static int sKnown;
    char plain[FC_CODE + 1], own[FC_CODE + 1];
    int i, alt;
    if (!ready() || !plainCode(code, plain)) {
        return 0;
    }
    if (sKnown && sGen == C.gen && strcmp(sCode, plain) == 0) {
        return sId;
    }
    sKnown = 1;
    sGen = C.gen;
    sId = 0;
    snprintf(sCode, sizeof(sCode), "%s", plain);
    for (i = 0; i < C.rows && sId == 0; i++) {
        for (alt = 0; alt < 2; alt++) {
            if (portFcRoomCode(&C, C.row[i].id, alt, own) && strcmp(own, plain) == 0) {
                sId = C.row[i].id;
            }
        }
    }
    return sId;
}

int portFriendsNeverList(const char* code) {
    return pairOf(code) != 0;
}

int portFriendsRoomName(const char* code, char* out, size_t size) {
    const uint32_t id = pairOf(code);
    char own[2][FC_CODE + 1];
    uint64_t h = 14695981039346656037ull;
    int i;
    if (id == 0 || !portFcRoomCode(&C, id, 0, own[0]) || !portFcRoomCode(&C, id, 1, own[1])) {
        return 0;
    }
    /* (both codes together, 80 bits, folded into 40: nobody gets a code back from it) */
    for (i = 0; i < 2 * FC_CODE; i++) {
        h = (h ^ (uint8_t)own[i / FC_CODE][i % FC_CODE]) * 1099511628211ull;
    }
    snprintf(out, size, "friend-%010llx", (unsigned long long)((h ^ (h >> 40)) & 0xFFFFFFFFFFull));
    return 1;
}

/* ---- the letters' addresses ---- */

static int mailOk(const char* a) {
    return a != NULL && strlen(a) == PORT_LETTERS_ADDRESS && strspn(a, PORT_ONLINE_CODE_CHARS) == PORT_LETTERS_ADDRESS;
}

static void mailPath(char* out, size_t size) {
    snprintf(out, size, "%s/%s/mail.txt", portSettingsUserPath(), FC_DIR);
}

static void mailSave(void);
static void mailDrop(const char* key);

/* that address isn't muted any more */
static void mailHear(const char* mail) {
    int i;
    for (i = M.outs - 1; i >= 0; i--) {
        if (strcmp(M.out[i], mail) == 0) {
            memmove(M.out[i], M.out[i + 1], (size_t)(M.outs - i - 1) * MAIL);
            M.outs--;
        }
    }
}

/* (one that is there and can't be read now, another program holds it, is asked for again, and nothing goes over it; what
 * came meanwhile stays) */
static void mailLoad(void) {
    char path[FC_PATH], line[64], a[16], b[16];
    FILE* f;
    const int met = M.pals; /* (friends' addresses that came meanwhile: newer than what it says) */
    int again, i;
    if (M.loaded) {
        return;
    }
    mailPath(path, sizeof(path));
    again = portKeptHeld(path);
    f = portKeptOpen(path, "r", &M.loaded);
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (sscanf(line, "%15s %15s", a, b) != 2 || !mailOk(b)) {
            continue;
        }
        if (strcmp(a, "-") == 0 && M.outs < FC_MAX) {
            for (i = 0; i < M.outs && strcmp(M.out[i], b) != 0; i++) {
            }
            if (i == M.outs) {
                snprintf(M.out[M.outs++], MAIL, "%s", b);
            }
        } else if (strlen(a) == FC_CODE && M.pals < FC_MAX) {
            for (i = 0; i < M.pals && strcmp(M.pal[i].key, a) != 0; i++) {
            }
            if (i == M.pals) {
                snprintf(M.pal[M.pals].key, sizeof(M.pal[0].key), "%s", a);
                snprintf(M.pal[M.pals++].mail, MAIL, "%s", b);
            }
        }
    }
    fclose(f);
    for (i = 0; i < M.drops; i++) {
        mailDrop(M.drop[i]);
    }
    M.drops = 0;
    for (i = 0; i < met; i++) {
        mailHear(M.pal[i].mail); /* (removed once, friends again before it could be read) */
    }
    if (again) {
        mailSave();
    }
}

static void mailSave(void) {
    char path[FC_PATH], dir[FC_PATH + 8];
    FILE* f;
    int i;
    mailPath(path, sizeof(path));
    snprintf(dir, sizeof(dir), "%s/%s", portSettingsUserPath(), FC_DIR);
    portMkdir(dir);
    f = portFileWriteOpen(path, "w"); /* (to .tmp, renamed over it once whole) */
    if (f == NULL) {
        return;
    }
    for (i = 0; i < M.pals; i++) {
        fprintf(f, "%s %s\n", M.pal[i].key, M.pal[i].mail);
    }
    for (i = 0; i < M.outs; i++) {
        fprintf(f, "- %s\n", M.out[i]);
    }
    portFileWriteClose(f, path);
}

static int mailAt(const char* key) {
    int i;
    for (i = 0; i < M.pals; i++) {
        if (strcmp(M.pal[i].key, key) == 0) {
            return i;
        }
    }
    return -1;
}

/* a friend removed has this device's letters address: nothing more from theirs */
static void mailDrop(const char* key) {
    int at;
    mailLoad();
    at = mailAt(key);
    if (at < 0) {
        if (!M.loaded && M.drops < FC_MAX) {
            snprintf(M.drop[M.drops++], sizeof(M.drop[0]), "%s", key); /* (once the list can be read) */
        }
        return;
    }
    if (M.outs == FC_MAX) {
        M.outs--;
        memmove(M.out[0], M.out[1], (size_t)M.outs * MAIL);
    }
    snprintf(M.out[M.outs++], MAIL, "%s", M.pal[at].mail);
    M.pals--;
    memmove(&M.pal[at], &M.pal[at + 1], sizeof(M.pal[0]) * (size_t)(M.pals - at));
    mailSave();
}

static int palMailAt(uint32_t id) {
    char key[FC_CODE + 1];
    mailLoad();
    return portFcRoomCode(&C, id, 1, key) ? mailAt(key) : -1;
}

static void palMailSet(uint32_t id, const char* mail) {
    int at = palMailAt(id);
    if (!mailOk(mail) || (at >= 0 && strcmp(M.pal[at].mail, mail) == 0)) {
        return;
    }
    if (at < 0) {
        char key[FC_CODE + 1];
        if (!portFcRoomCode(&C, id, 1, key)) {
            return;
        }
        if (M.pals == FC_MAX) {
            M.pals--; /* (one whose friend is long gone) */
            memmove(&M.pal[0], &M.pal[1], sizeof(M.pal[0]) * (size_t)M.pals);
        }
        at = M.pals++;
        snprintf(M.pal[at].key, sizeof(M.pal[at].key), "%s", key);
    }
    snprintf(M.pal[at].mail, MAIL, "%s", mail);
    mailHear(mail); /* (removed once, friends again now) */
    mailSave();
}

int portPalMail(uint32_t id, char* out, size_t size) {
    const int at = ready() ? palMailAt(id) : -1;
    if (at < 0) {
        return 0;
    }
    snprintf(out, size, "%s", M.pal[at].mail);
    return 1;
}

int portFriendsLetterMuted(const char* address) {
    int i;
    if (!mailOk(address) || !ready()) {
        return 0;
    }
    mailLoad();
    for (i = 0; i < M.outs; i++) {
        if (strcmp(M.out[i], address) == 0) {
            return 1;
        }
    }
    for (i = 0; i < M.runs; i++) {
        if (strcmp(M.run[i], address) == 0) {
            return 1;
        }
    }
    for (i = 0; i < C.rows; i++) {
        const int at = C.row[i].muted ? palMailAt(C.row[i].id) : -1;
        if (at >= 0 && strcmp(M.pal[at].mail, address) == 0) {
            return 1;
        }
    }
    return 0;
}

/* ---- the links ---- */

static int linkOf(int player) {
    if (ssNetIsHost()) {
        return player >= 2 && player <= SS_PLAYERS ? player - 2 : -1;
    }
    return player == 1 ? 0 : -1;
}

static int playerOf(int link) {
    return ssNetIsHost() ? link + 2 : 1;
}

static void linkClose(int l) {
    if (K[l].open) {
        portFcLinkClose(&C, l);
        K[l].open = 0;
        K[l].session = 0;
        memset(K[l].binding, 0, sizeof(K[l].binding));
    }
}

static int trusted(uint64_t session) {
    int i;
    for (i = 0; i < (int)(sizeof(R.trusted) / sizeof(R.trusted[0])); i++) {
        if (session != 0 && R.trusted[i] == session) {
            return 1;
        }
    }
    return 0;
}

static void trust(uint64_t session) {
    if (session != 0 && !trusted(session)) {
        R.trusted[R.trustedAt++ % (int)(sizeof(R.trusted) / sizeof(R.trusted[0]))] = session;
    }
}

/* this game's own session: another one is another room, or this one entered again */
static void roomSync(void) {
    const uint64_t own = ssNetSessionOwn();
    char code[FC_CODE + 1];
    int i;
    if (own == R.own) {
        return;
    }
    R.own = own;
    for (i = 0; i < FC_LINKS; i++) {
        linkClose(i);
        memset(&K[i], 0, sizeof(K[i]));
    }
    memset(R.muted, 0, sizeof(R.muted));
    if (own == 0) {
        return;
    }
    if (!ssNetRoom() || !plainCode(ssNetCode(), code)) {
        code[0] = '\0';
    }
    if (strcmp(code, R.code) != 0) {
        snprintf(R.code, sizeof(R.code), "%s", code);
        memset(R.trusted, 0, sizeof(R.trusted));
    }
    if (ssNetIsHost()) {
        portFcDoorNew(&C);
        trust(own);
    }
}

static uint32_t tagOf(const uint8_t* binding) {
    uint32_t h = 2166136261u;
    int i;
    for (i = 0; i < FC_BINDING; i++) {
        h = (h ^ binding[i]) * 16777619u;
    }
    return h;
}

/* the meeting with that player's game as its session and its link's key are now */
static void linkOpen(int player, uint64_t session) {
    const int l = linkOf(player);
    uint8_t binding[FC_BINDING];
    FcLinkInfo info;
    if (l < 0 || session == 0) {
        return;
    }
    memset(binding, 0, sizeof(binding));
    if (!ssNetBinding(player, binding)) {
        memset(binding, 0, sizeof(binding));
    }
    if (K[l].open && K[l].session == session && memcmp(K[l].binding, binding, sizeof(binding)) == 0) {
        return;
    }
    if (K[l].askSession != session) {
        K[l].askSession = 0;
        K[l].askTimes = K[l].wants = 0;
    }
    memset(&info, 0, sizeof(info));
    info.host = ssNetIsHost();
    info.able = (ssNetAbil(player) & SS_ABIL_FRIEND) != 0;
    info.session = session;
    info.room = R.code;
    info.binding = binding;
    /* (the friend's own room: who hosts it must be them, or a session this game followed before) */
    info.pair = !info.host && !trusted(session) ? pairOf(R.code) : 0;
    info.name = portStateSyncPlayerName(player);
    portFcLinkOpen(&C, l, &info);
    K[l].open = 1;
    K[l].session = session;
    memcpy(K[l].binding, binding, sizeof(binding));
    K[l].tag = tagOf(binding);
}

static int linkHere(int l) {
    return l >= 0 && K[l].open && ssNetSessionOf(playerOf(l)) == K[l].session;
}

/* ---- the link layer's questions ---- */

int portFriendsAdmit(int player, uint64_t session, int known) {
    const char* v = getenv("TTYD_SYNC_ADMIT_TEST"); /* (tests: 0 turns every newcomer away) */
    (void)player;
    if (v != NULL && v[0] == '0') {
        return known;
    }
    if (!ready()) {
        return 1;
    }
    roomSync();
    return portFcDoorAdmit(&C, session) == FC_DOOR_OPEN;
}

/* tests: $TTYD_SYNC_PROVE_TEST=<ms>: the session may begin that long after it was first asked about; -1 never */
static int proveTest(int player, uint64_t session, int* may) {
    static uint64_t sFor[SS_PLAYERS + 1];
    static unsigned long long sAt[SS_PLAYERS + 1];
    const char* v = getenv("TTYD_SYNC_PROVE_TEST");
    if (v == NULL || *v == '\0') {
        return 0;
    }
    if (atoi(v) < 0) {
        *may = -1;
        return 1;
    }
    if (sFor[player] != session) {
        sFor[player] = session;
        sAt[player] = ssNetMs();
    }
    *may = ssNetMs() - sAt[player] >= (unsigned long long)atoi(v);
    return 1;
}

int portFriendsProve(int player, uint64_t session) {
    int may, l;
    if (player < 1 || player > SS_PLAYERS || proveTest(player, session, &may)) {
        return player < 1 || player > SS_PLAYERS ? 1 : may;
    }
    if (!ready()) {
        return 1;
    }
    roomSync();
    linkOpen(player, session);
    l = linkOf(player);
    may = l < 0 || ssNetIsHost() ? 1 : portFcMayFollow(&C, l);
    if (may > 0) {
        trust(session);
    } else if (may < 0) {
        R.notThem = 1;
    }
    return may;
}

void portFriendsRel(int from, const FriendMsg* m) {
    const int l = linkOf(from);
    FcMsg f;
    if (!ready() || l < 0 || !K[l].open || m->id != K[l].tag) {
        return; /* (of the meeting before the line dropped) */
    }
    memset(&f, 0, sizeof(f));
    f.step = m->step;
    memcpy(f.a, m->a, sizeof(f.a));
    memcpy(f.b, m->b, sizeof(f.b));
    portFcHear(&C, l, &f);
}

void portFriendsLinkFrame(void) {
}

void portFriendsSession(int player, int fresh) {
    if (!ready()) {
        return;
    }
    (void)fresh;
    roomSync();
    linkOpen(player, ssNetSessionOf(player)); /* (a line that came back has another key: another meeting) */
    if (ssNetIsHost()) {
        portFcDoorLetIn(&C, ssNetSessionOf(player));
    }
}

/* ---- the list ---- */

static int listed(const FcRow* r) {
    return r != NULL && r->state >= FC_PENDING; /* (an ask nobody answered isn't anyone to show) */
}

static int playerIs(uint32_t id) {
    int l;
    for (l = 0; l < FC_LINKS; l++) {
        if (linkHere(l) && portFcWho(&C, l) == id) {
            return playerOf(l);
        }
    }
    return 0;
}

static void palOf(const FcRow* r, PortPal* out) {
    memset(out, 0, sizeof(*out));
    out->id = r->id;
    snprintf(out->name, sizeof(out->name), "%s", r->name);
    out->friendly = r->state == FC_FRIEND;
    out->muted = r->muted;
    out->last = (long long)r->last;
    out->player = playerIs(r->id);
}

int portPalCount(void) {
    int i, n = 0;
    if (!ready()) {
        return 0;
    }
    for (i = 0; i < C.rows; i++) {
        n += listed(&C.row[i]);
    }
    return n;
}

int portPalAt(int i, PortPal* out) {
    const FcRow* r;
    int k;
    if (!ready() || i < 0) {
        return 0;
    }
    for (k = 0; (r = portFcAt(&C, k)) != NULL; k++) {
        if (listed(r) && i-- == 0) {
            palOf(r, out);
            return 1;
        }
    }
    return 0;
}

int portPalGet(uint32_t id, PortPal* out) {
    const FcRow* r = ready() ? portFcGet(&C, id) : NULL;
    if (!listed(r)) {
        return 0;
    }
    palOf(r, out);
    return 1;
}

int portFriendsRoomPal(const char* code, PortPal* out) {
    const uint32_t id = pairOf(code);
    return id != 0 && portPalGet(id, out);
}

void portPalRemove(uint32_t id) {
    char key[FC_CODE + 1];
    if (!ready() || portFcGet(&C, id) == NULL) {
        return;
    }
    if (portFcRoomCode(&C, id, 1, key)) {
        mailDrop(key);
    }
    portFcRemove(&C, id);
}

void portPalMute(uint32_t id, int on) {
    FcRow* r = ready() ? (FcRow*)portFcGet(&C, id) : NULL;
    const int p = r != NULL ? playerIs(id) : 0;
    if (r == NULL) {
        return;
    }
    if (p != 0) {
        portFriendsMutePlayer(p, on);
    } else if (r->muted != (on != 0)) {
        r->muted = on != 0;
        C.dirty = 1;
        C.saveAge = 0x7FFFFFFFu; /* (now, at the next frame) */
        printf("[friends] entry %u %s\n", (unsigned)id, on ? "muted" : "heard again");
        fflush(stdout);
    }
}

/* ---- a player in the room ---- */

int portFriendsPlayerIs(int player, PortPal* out) {
    const int l = ready() ? linkOf(player) : -1;
    const FcRow* r = linkHere(l) ? portFcGet(&C, portFcWho(&C, l)) : NULL;
    if (!listed(r)) {
        return 0;
    }
    if (out != NULL) {
        palOf(r, out);
    }
    return 1;
}

/* the room is one strangers may be in: listed, shown on a network, found in a list, or not known yet */
static int strangersMayBe(void) {
    return ssNetRoom() && portDirectStrangers() != 0;
}

int portFriendsAddState(int player) {
    const int l = ready() ? linkOf(player) : -1;
    PortPal pal;
    if (!portFriendsOn() || player < 1 || player > SS_PLAYERS || player == ssNetMe() || !portStateSyncLinked()) {
        return PORT_ADD_NONE;
    }
    if (l < 0) {
        return ssPeerOf(player)->valid ? PORT_ADD_GUESTS : PORT_ADD_NONE;
    }
    if (!linkHere(l)) {
        return PORT_ADD_NONE;
    }
    if (!C.link[l].able) {
        return PORT_ADD_OLD;
    }
    if (!C.link[l].sealed) {
        return PORT_ADD_ADDRESS;
    }
    if (portFcQuestion(&C, l)) {
        return PORT_ADD_THEY;
    }
    if (portFriendsPlayerIs(player, &pal) && pal.friendly) {
        return PORT_ADD_FRIENDS;
    }
    return K[l].askSession == K[l].session ? PORT_ADD_ASKED : PORT_ADD_CAN;
}

uint32_t portFriendsSameName(int player) {
    const int l = ready() ? linkOf(player) : -1;
    const char* name = linkHere(l) ? portStateSyncPlayerName(player) : "";
    char clean[FC_NAME];
    uint32_t id;
    if (name[0] == '\0' || portFcWho(&C, l) != 0) {
        return 0;
    }
    portFcCleanName(name, clean, sizeof(clean));
    id = portFcSameName(&C, clean, 0);
    return id;
}

static const char* whyNot(int e) {
    switch (e) {
        case FC_E_OLD:
            return "They need Paper Cut 0.7.1 to be friends.";
        case FC_E_ALREADY:
            return "You're friends already.";
        case FC_E_FULL:
            return "Your friends list is full: remove someone first.";
        case FC_E_FILE:
            return "It can't be saved on this device now.";
        case FC_E_CRYPTO:
        case FC_E_LINK:
            return "Not on this connection: play in a room with a code.";
        default:
            return "That player isn't here any more.";
    }
}

int portFriendsAdd(int player, uint32_t replaces, const char** why) {
    const int l = ready() ? linkOf(player) : -1;
    int e;
    if (!linkHere(l)) {
        *why = whyNot(FC_E_NONE);
        return 0;
    }
    e = portFcQuestion(&C, l) ? portFcAnswer(&C, l, 1, replaces) : portFcAsk(&C, l, replaces);
    if (e != FC_OK) {
        *why = whyNot(e);
        return 0;
    }
    if (K[l].askSession != K[l].session) {
        K[l].askTimes = 0;
    }
    K[l].askSession = K[l].session;
    K[l].askReplaces = replaces;
    K[l].wants = 1;
    return 1;
}

int portFriendsMuted(int player) {
    const int l = ready() ? linkOf(player) : -1;
    if (!portFriendsOn() || player < 1 || player > SS_PLAYERS || player == ssNetMe()) {
        return 0;
    }
    if (l >= 0) {
        return linkHere(l) && portFcMuted(&C, l, K[l].session);
    }
    return R.muted[player].on && R.muted[player].epoch == ssPlayerEpoch(player);
}

void portFriendsMutePlayer(int player, int on) {
    const int l = ready() ? linkOf(player) : -1;
    const char* mail = portLettersOf(player);
    int i;
    if (!portFriendsOn() || player < 1 || player > SS_PLAYERS || player == ssNetMe()) {
        return;
    }
    if (linkHere(l)) {
        portFcMute(&C, l, K[l].session, on);
    } else if (l < 0) {
        R.muted[player].on = on != 0;
        R.muted[player].epoch = ssPlayerEpoch(player);
    }
    if (mail != NULL && mailOk(mail) && !portFriendsPlayerIs(player, NULL)) {
        for (i = 0; i < M.runs && strcmp(M.run[i], mail) != 0; i++) {
        }
        if (on && i == M.runs && M.runs < FC_SESSIONS) {
            snprintf(M.run[M.runs++], MAIL, "%s", mail);
        } else if (!on && i < M.runs) {
            M.runs--;
            memmove(M.run[i], M.run[i + 1], (size_t)(M.runs - i) * MAIL);
        }
    }
    printf("[friends] player %d %s\n", player, on ? "muted" : "heard again");
    fflush(stdout);
}

void portFriendsMailHeard(int player, const char* address) {
    PortPal pal;
    if (portFriendsPlayerIs(player, &pal) && pal.friendly) {
        palMailSet(pal.id, address);
    }
}

/* ---- the host's door ---- */

int portFriendsDoorShut(void) {
    return ready() && ssNetIsHost() && C.doorShut;
}

void portFriendsDoorSet(int shut) {
    if (ready() && ssNetIsHost()) {
        roomSync();
        portFcDoorShut(&C, shut);
        printf("[friends] the room is %s\n", shut ? "closed to new players" : "open to new players");
        fflush(stdout);
    }
}

int portFriendsRemoveClose(int player) {
    if (!ready() || !ssNetIsHost() || player < 2) {
        return 0;
    }
    roomSync();
    portFcDoorRemove(&C, ssNetSessionOf(player), 1);
    printf("[friends] player %d removed, the room closed to new players\n", player);
    fflush(stdout);
    return portStateSyncRemove(player);
}

/* ---- "Play with <friend>" ---- */

static struct {
    int on;
    FcJoin j;
    uint32_t id;
    int alt;      /* which of the pair's two codes */
    int begun;    /* a try was started for the present state */
    int silent;   /* the net's count of unanswered key rounds, as last seen */
    char why[256];
} P;

static int playCode(char* out) {
    return portFcRoomCode(&C, P.id, P.alt, out);
}

static void playBegin(void) {
    char code[FC_CODE + 1], was[FC_CODE + 1];
    const int back = playCode(code) && portStateSyncResumeRoom(was, sizeof(was)) && strcmp(code, was) == 0;
    P.begun = 0;
    portFcJoinBegin(&P.j, back, ssNetMs());
}

int portPalPlay(uint32_t id, const char** why) {
    const FcRow* r = ready() ? portFcGet(&C, id) : NULL;
    if (r == NULL) {
        *why = "That friend isn't in the list any more.";
        return 0;
    }
    if (r->state != FC_FRIEND) {
        *why = "Not finished yet: play together once by code.";
        return 0;
    }
    if (portStateSyncOn()) {
        *why = "Leave the room you're in first.";
        return 0;
    }
    if (portStateSyncSoloOnly() != NULL) {
        *why = portStateSyncSoloOnly();
        return 0;
    }
    if (portHubState() != PORT_HUB_OFF) {
        portHubLeave(); /* (a room and a hub never at once) */
    }
    memset(&P, 0, sizeof(P));
    P.on = 1;
    P.id = id;
    playBegin();
    printf("[friends] play with entry %u%s\n", (unsigned)id, P.j.state == FC_JOIN_RESUME ? ": back into its room" : "");
    fflush(stdout);
    return 1;
}

int portPalPlayState(PortPal* who, int* seconds) {
    if (!P.on || !ready()) {
        return PORT_PLAY_IDLE;
    }
    if (who != NULL && !portPalGet(P.id, who)) {
        memset(who, 0, sizeof(*who));
    }
    if (seconds != NULL) {
        *seconds = P.j.age < FC_WAIT_MS ? (int)((FC_WAIT_MS - P.j.age + 999) / 1000) : 0;
    }
    switch (P.j.state) {
        case FC_JOIN_NOBODY:
            return PORT_PLAY_NOBODY;
        case FC_JOIN_WAIT:
            return PORT_PLAY_WAIT;
        case FC_JOIN_STRANGER:
            return PORT_PLAY_STRANGER;
        case FC_JOIN_IDLE:
            return PORT_PLAY_IDLE;
        default:
            return PORT_PLAY_TRYING;
    }
}

const char* portPalPlayWhy(void) {
    return P.on ? P.why : "";
}

static void playPress(int ev) {
    if (P.on) {
        P.why[0] = '\0';
        portFcJoinEvent(&P.j, ev);
    }
}

void portPalPlayOpen(void) {
    playPress(FC_EV_PRESS_OPEN);
}

void portPalPlayWait(void) {
    playPress(FC_EV_PRESS_WAIT);
}

void portPalPlayStop(void) {
    playPress(FC_EV_PRESS_CANCEL);
}

int portPalPlayHeld(void) {
    return P.on && strcmp(P.why, PORT_ROOM_HELD) == 0;
}

void portPalPlayDrop(void) {
    P.on = 0;
}

static void playFailed(void) {
    const char* note = portStateSyncNote();
    snprintf(P.why, sizeof(P.why), "%s", note != NULL ? note : "");
    portFcJoinEvent(&P.j, FC_EV_FAILED);
}

/* what happened since the last frame, for the machine */
static void playWatch(void) {
    const int trying = P.j.state == FC_JOIN_RESUME || P.j.state == FC_JOIN_GUEST || P.j.state == FC_JOIN_HOST;
    SsTry t;
    if (!P.begun || (!trying && P.j.state != FC_JOIN_PROOF)) {
        R.notThem = 0;
        return;
    }
    if (!portStateSyncOn()) {
        /* (left by hand, from a window or the page) */
        portFcJoinEvent(&P.j, FC_EV_PRESS_CANCEL);
        return;
    }
    ssNetTry(&t);
    if (P.j.state == FC_JOIN_PROOF) {
        if (R.notThem) {
            portFcJoinEvent(&P.j, FC_EV_NOT_THEM);
        } else if (t.failed) {
            playFailed();
        } else if (portStateSyncLinked() && !ssNetWaits(1)) {
            portFcJoinEvent(&P.j, FC_EV_PROVED);
        }
        return;
    }
    if (ssNetIsHost()) {
        if (t.in) {
            portFcJoinEvent(&P.j, FC_EV_OPENED);
        } else if (t.taken) {
            P.why[0] = 0;
            portFcJoinEvent(&P.j, FC_EV_TAKEN);
        } else if (t.failed) {
            playFailed();
        } else if (ssNetRoomBack()) {
            snprintf(P.why, sizeof(P.why), "%s", PORT_ROOM_HELD); /* (said if this try ends so) */
        }
        return;
    }
    if (R.notThem) {
        portFcJoinEvent(&P.j, FC_EV_LINKED);
    } else if (t.wrongCode && P.alt == 0) {
        /* (a stranger's room has this code's first half: the pair's second code) */
        P.alt = 1;
        printf("[friends] another room has that half: the second code\n");
        fflush(stdout);
        portStateSyncLeave();
        playBegin();
    } else if (t.failed) {
        playFailed();
    } else if (t.noHost) {
        portFcJoinEvent(&P.j, FC_EV_NO_HOST);
    } else if (portStateSyncLinked() || ssNetWaits(1)) {
        portFcJoinEvent(&P.j, FC_EV_LINKED);
    } else if (t.silent > P.silent) {
        P.silent = t.silent;
        portFcJoinEvent(&P.j, FC_EV_KEY_SILENT);
    }
}

static void playFrame(void) {
    static int sSaid;
    char code[FC_CODE + 1];
    int todo, ok = 1;
    if (!P.on) {
        sSaid = 0;
        return;
    }
    playWatch();
    todo = portFcJoinTick(&P.j, ssNetMs());
    if (todo != FC_DO_NOTHING) {
        P.begun = P.silent = R.notThem = 0;
    }
    if (todo == FC_DO_LEAVE) {
        portStateSyncLeave();
    } else if (todo != FC_DO_NOTHING) {
        portStateSyncWatchNext(0);
        ok = todo == FC_DO_RESUME ? portStateSyncResume()
             : !playCode(code)   ? 0
             : todo == FC_DO_JOIN ? portStateSyncJoin(code)
                                  : portStateSyncHostCode(code);
        P.begun = 1;
        if (!ok) {
            playFailed();
        }
    }
    if (P.j.state != sSaid) {
        static const char* const kStates[] = {"over",  "back into the room", "as a guest", "opens the room",       "the proof",
                                              "in it", "nobody there",       "waits",      "someone else's room"};
        sSaid = P.j.state;
        printf("[friends] play: %s\n", kStates[P.j.state]);
        fflush(stdout);
    }
    if ((P.j.state == FC_JOIN_IDLE || P.j.state == FC_JOIN_IN) && P.j.todo == FC_DO_NOTHING && P.j.next == FC_DO_NOTHING) {
        P.on = 0;
        sSaid = 0;
    }
}

/* ---- the question ---- */

static struct {
    int player; /* the one asked about, 0 none */
    uint64_t session;
    uint32_t same;
    int second; /* "the same one?" is up */
} Q;

static void askSame(void);

static void askDone(int answer) {
    const int p = Q.player, l = linkOf(p);
    const char* why = NULL;
    if (answer < 0 || !linkHere(l) || K[l].session != Q.session) {
        Q.player = 0;
        return;
    }
    if (!Q.second && !answer) {
        portFcAnswer(&C, l, 0, 0);
        Q.player = 0;
        return;
    }
    if (!Q.second && (Q.same = portFriendsSameName(p)) != 0) {
        askSame();
        return;
    }
    if (!portFriendsAdd(p, Q.second && answer ? Q.same : 0, &why)) {
        portCoopNotice(why);
    }
    Q.player = 0;
}

static void askUp(const char* title, const char* form, const char* yes, const char* no) {
    PortFieldAsk a;
    char name[64];
    memset(&a, 0, sizeof(a));
    portStateSyncPlayerNameShown(Q.player, name, sizeof(name));
    a.id = "friend";
    a.title = title;
    a.yes = yes;
    a.no = no;
    snprintf(a.text, sizeof(a.text), portTrGame(form), name);
    a.done = askDone;
    if (!portFieldAsk(&a)) {
        Q.player = 0;
    }
}

static void askSame(void) {
    Q.second = 1;
    askUp("Friends", "Is this the same %s as in your friends list?", "Yes", "Someone else");
}

static void questionFrame(void) {
    int l;
    if (Q.player != 0) {
        l = linkOf(Q.player);
        if (!linkHere(l) || K[l].session != Q.session || !portFcQuestion(&C, l)) {
            portFieldAskDrop("friend"); /* (they left, or it was answered on the page) */
            Q.player = 0;
        }
        return;
    }
    /* (in a room strangers may be in nobody's ask comes up by itself: this player adds them on the page, or not) */
    if (portFieldAskBusy() || strangersMayBe()) {
        return;
    }
    for (l = 0; l < FC_LINKS; l++) {
        if (linkHere(l) && portFcQuestion(&C, l) && portStateSyncPlayerName(playerOf(l))[0] != '\0') {
            Q.player = playerOf(l);
            Q.session = K[l].session;
            Q.second = 0;
            askUp("Friends", "Be friends with %s? You can then play together without a code.", "Yes", "Not now");
            return;
        }
    }
}

/* ---- each frame ---- */

static char sTestCode[FC_CODE + 1];

/* $TTYD_FRIEND_MEET=<this game's file>|<the other's>: the two games' rounds in step ("meet"): each writes how many
   meetings it came to, and goes on once the other came to as many. Without it the first to leave a room was back in it,
   opened by the pair's own code, while the other still counted its while in there: one's rounds ran ahead */
static int testMet(void) {
    static int sMine, sThere;
    static char sPaths[2][260];
    int theirs = 0;
    FILE* f;
    if (!sPaths[0][0]) {
        const char* v = getenv("TTYD_FRIEND_MEET");
        const char* bar = v != NULL ? strchr(v, '|') : NULL;
        if (bar == NULL) {
            return 1;
        }
        snprintf(sPaths[0], sizeof(sPaths[0]), "%.*s", (int)(bar - v), v);
        snprintf(sPaths[1], sizeof(sPaths[1]), "%s", bar + 1);
    }
    if (!sThere) {
        if ((f = fopen(sPaths[0], "w")) == NULL) {
            return 0;
        }
        fprintf(f, "%d\n", ++sMine);
        sThere = fclose(f) == 0;
    }
    if (R.frame % 4 == 0 && (f = fopen(sPaths[1], "r")) != NULL) {
        if (fscanf(f, "%d", &theirs) != 1) {
            theirs = 0;
        }
        fclose(f);
    }
    if (theirs < sMine) {
        return 0;
    }
    sThere = 0;
    return 1;
}

/* a step waits until it can be done */
static int testDue(const char* verb, int n) {
    static unsigned sSince;
    const int play = portPalPlayState(NULL, NULL);
    PortPal pal;
    int i, friends = 0;
    if (strcmp(verb, "add") == 0) {
        const int s = portFriendsAddState(n);
        return s == PORT_ADD_CAN || s == PORT_ADD_THEY;
    }
    if (strcmp(verb, "until") == 0) { /* n friends, and a while for the last words to cross */
        for (i = 0; portPalAt(i, &pal); i++) {
            friends += pal.friendly;
        }
        if (friends < n) {
            sSince = 0;
            return 0;
        }
        sSince = sSince == 0 ? R.frame : sSince;
        if (R.frame - sSince < 300) {
            return 0;
        }
        sSince = 0; /* (the next one waits its own while) */
        return 1;
    }
    if (strcmp(verb, "meet") == 0) {
        return testMet();
    }
    if (strcmp(verb, "out") == 0) {
        return !portStateSyncOn();
    }
    if (strcmp(verb, "play") == 0 || strcmp(verb, "strange") == 0) {
        return !portStateSyncOn() && play == PORT_PLAY_IDLE;
    }
    if (strcmp(verb, "host") == 0 || strcmp(verb, "wait") == 0) {
        return play == PORT_PLAY_NOBODY || (play == PORT_PLAY_IDLE && portStateSyncOn());
    }
    if (strcmp(verb, "joined") == 0) {
        return portStateSyncLinked() && play == PORT_PLAY_IDLE;
    }
    return 1;
}

static void testFrame(void) {
    static const char* sAt;
    static int sRead;
    const char* why = "";
    char verb[16];
    unsigned at;
    int n = 0, ok = 1;
    PortPal pal;
    if (!sRead) {
        sRead = 1;
        sAt = getenv("TTYD_FRIEND_AT");
    }
    if (sAt == NULL || sscanf(sAt, "%u:%15[a-z]:%d", &at, verb, &n) < 2 || R.frame < at) {
        return;
    }
    if (!testDue(verb, n)) {
        return;
    }
    sAt = strchr(sAt, ',');
    sAt = sAt != NULL ? sAt + 1 : NULL;
    if (strcmp(verb, "add") == 0) {
        ok = portFriendsAdd(n, 0, &why);
    } else if (strcmp(verb, "mute") == 0 || strcmp(verb, "unmute") == 0) {
        portFriendsMutePlayer(n, verb[0] == 'm');
    } else if (strcmp(verb, "remove") == 0) {
        ok = portStateSyncRemove(n);
    } else if (strcmp(verb, "close") == 0) {
        ok = portFriendsRemoveClose(n);
    } else if (strcmp(verb, "open") == 0) {
        portFriendsDoorSet(0);
    } else if (strcmp(verb, "play") == 0) {
        ok = portPalAt(n, &pal) && portPalPlay(pal.id, &why);
    } else if (strcmp(verb, "host") == 0) {
        portPalPlayOpen();
    } else if (strcmp(verb, "wait") == 0) {
        portPalPlayWait();
    } else if (strcmp(verb, "stop") == 0) {
        portPalPlayStop();
    } else if (strcmp(verb, "leave") == 0) {
        portStateSyncLeave();
    } else if (strcmp(verb, "keep") == 0) { /* (the room of the list's n-th, for strange:) */
        ok = portPalAt(n, &pal) && portFcRoomCode(&C, pal.id, 0, sTestCode);
    } else if (strcmp(verb, "strange") == 0) { /* that room opened by someone who only knows its code */
        ok = portStateSyncHostCode(sTestCode);
    } else if (strcmp(verb, "forget") == 0) {
        ok = portPalAt(n, &pal);
        if (ok) {
            portPalRemove(pal.id);
        }
    } else if (strcmp(verb, "list") == 0) {
        for (n = 0; portPalAt(n, &pal); n++) {
            printf("[friends] test: entry %d: %s%s%s\n", n, pal.friendly ? "friend" : "not finished", pal.muted ? ", muted" : "",
                   pal.player ? ", here" : "");
        }
        printf("[friends] test: %d in the list\n", n);
    }
    printf("[friends] test: %s: %s\n", verb, ok ? "done" : why[0] ? why : "not done");
    fflush(stdout);
}

/* once a second: names, "last played", letters addresses, an ask that a dropped line cut */
static void slowFrame(void) {
    int l;
    for (l = 0; l < FC_LINKS; l++) {
        const int p = playerOf(l);
        const char* name = linkHere(l) ? portStateSyncPlayerName(p) : "";
        const char* why;
        PortPal pal;
        if (name[0] == '\0') {
            continue;
        }
        portFcCleanName(name, C.link[l].name, sizeof(C.link[l].name)); /* (the hello comes before the name) */
        if (portFriendsPlayerIs(p, &pal) && pal.friendly) {
            portFcPlayed(&C, l, name, (int64_t)time(NULL));
            if (portLettersOf(p) != NULL) {
                palMailSet(pal.id, portLettersOf(p));
            }
            if (K[l].wants) {
                static char line[160];
                char shown[64];
                portStateSyncPlayerNameShown(p, shown, sizeof(shown));
                snprintf(line, sizeof(line), portTrGame("You and %s are friends now."), shown);
                portCoopNoticeMade(line);
            }
            K[l].wants = 0;
            K[l].askSession = 0;
        } else if (K[l].askSession == K[l].session && C.link[l].met && C.link[l].askId == 0 && C.link[l].yesId == 0 &&
                   C.link[l].proved == 0 && K[l].askTimes < ASK_AGAIN) {
            K[l].askTimes++;
            portFriendsAdd(p, K[l].askReplaces, &why);
        }
    }
}

void portFriendsTick(void) {
    int l, n;
    R.frame++;
    portFieldAskFrame(); /* (a call's too) */
    if (!ready()) {
        return;
    }
    roomSync();
    for (l = 0; l < FC_LINKS; l++) {
        if (K[l].open && !linkHere(l)) {
            linkClose(l);
        }
    }
    portFcTick(&C, ssNetMs());
    if (R.frame % SECOND == 0) {
        slowFrame();
    }
    for (l = 0; l < FC_LINKS; l++) {
        const int p = playerOf(l);
        FcMsg f;
        FriendMsg m;
        for (n = 0; n < SENDS_A_FRAME && linkHere(l) && ssNetLinked(p) && portFcNext(&C, l, &f); n++) {
            memset(&m, 0, sizeof(m));
            m.step = f.step;
            m.id = K[l].tag;
            memcpy(m.a, f.a, sizeof(m.a));
            memcpy(m.b, f.b, sizeof(m.b));
            ssNetSendRelTo(p, SS_R_FRIEND, &m, sizeof(m));
        }
    }
    questionFrame();
    playFrame();
    testFrame();
}
