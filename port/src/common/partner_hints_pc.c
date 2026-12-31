/* The partner's hints that know the place: the rows, the boxes and the words from the player's linked remake
 * (port/include/port/partner_hints.h). Read as they are asked for, on the game's thread; nothing is written */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/partner_hints.h"
#include "version.h"
#include "port/ap_native.h"
#include "port/luigi.h"
#include "port/open_world.h"
#include "port/practice.h"
#include "port/remake_bridge.h"
#include "port/remake_elf.h"
#include "port/remake_names.h"
#include "port/remake_text_lang.h"
#include "port/remake_vivian.h"
#include "port/shown_text.h"
#include "driver/swdrv.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include <dolphin/vi.h>

extern const char* language_dir[]; /* msgdrv.c */

#define ROW_SIZE 80 /* the table's record, and a box's */
#define MAX_BOXES 64
#define MAX_FLAGS 512

/* the partners as the table names them, by the game's number (keys: port/remake_names.h) */
static const char* const kPartners[8] = {NULL,
                                         "#h191d45e63a446de6", /* Goombella */
                                         "#ha6a1354d13a12c01", /* Koops */
                                         "#h456ce146de876dac", /* Bobbery */
                                         "#h9dc658ee1c2b11c8", /* the Yoshi */
                                         "#h3c25c4d5204440ab", /* Flurrie */
                                         "#h67505b92da05923f", /* Vivian */
                                         "#h85ba5de5d34cfec9"}; /* Ms. Mowz */

/* lines that can be behind the story here: a row left out (it asks what the GameCube game doesn't note) would have
   taken their place once what they say is done. Today's line then */
static const char* const kStale[] = {
    "#h3f8827cad03f1ad7", "#h6a6922bf872ae002", "#h6a659cbf8727c679", "#h6a76a3bf87364591",
    "#h3cbca0b9245aa747", "#h3cca14b92465f6bf", "#h91f1ebaf153d045d", "#h65f1eba8b3d91e5a",
    "#h65f1e9a8b3d91af4", "#h65eae3a8b3d2f214", "#h0e4925a1175cd7ee", "#h0e2a92a11742e096"};

typedef struct Box {
    const char* name;
    float at[3], turn[3], size[3];
    unsigned kind;
} Box;

static struct {
    RtElf* elf; /* (the rows' and boxes' texts live in their files) */
    PhRow* rows;
    int n, failed;
    RtElf* boxElf;
    char boxRoom[16];
    Box box[MAX_BOXES];
    int boxes;
    float feet[3]; /* Mario's, in the remake's room */
    int placed;    /* feet is known */
    struct {
        const char* name;
        int id;
    } flag[MAX_FLAGS];
    int flags;
} sPh;

static const char* str(const RtElf* e, const RtSym* s, uint64_t off) {
    const char* t = rtElfStr(e, s, off);
    return t != NULL ? t : "";
}

static int partnerNamed(const char* name) {
    int i;
    for (i = 1; i < 8; i++) {
        if (rtNameEq(kPartners[i], name)) {
            return i;
        }
    }
    return 0; /* (none, or no partner's name alone: any) */
}

/* a story step's name: the GameCube's number, -1 none */
static int stepNamed(const char* name) {
    PortRemakeBridgeHit h;
    if (name[0] == '\0' || portRemakeBridgeFindRemake(PORT_RB_GSW, name, &h) == PORT_RB_NONE || h.key == NULL ||
        h.scope == NULL || strcmp(h.scope, "#sequence") != 0) {
        return -1;
    }
    return atoi(h.key);
}

static int rowsRead(void) {
    const RtSym* s;
    int i, lost = 0;
    if (sPh.rows != NULL || sPh.failed) {
        return sPh.rows != NULL;
    }
    sPh.failed = 1;
    sPh.elf = rtElfLoad(rtNameOf("data/param/#hd8f4182fe567912d.elf.zst"));
    s = sPh.elf != NULL ? rtElfSymSuffix(sPh.elf, "s_dataE") : NULL;
    if (s == NULL || s->size == 0 || s->size % ROW_SIZE != 0) {
        printf("[partner hint] no table of them in the linked remake\n");
        rtElfFree(sPh.elf);
        sPh.elf = NULL;
        return 0;
    }
    sPh.n = (int)(s->size / ROW_SIZE);
    sPh.rows = (PhRow*)calloc((size_t)sPh.n, sizeof(PhRow));
    if (sPh.rows == NULL) {
        return 0;
    }
    for (i = 0; i < sPh.n; i++) {
        const uint64_t at = (uint64_t)i * ROW_SIZE;
        PhRow* r = &sPh.rows[i];
        const char* to = str(sPh.elf, s, at + 8);
        r->from = stepNamed(str(sPh.elf, s, at));
        r->to = to[0] != '\0' ? stepNamed(to) : r->from;
        if (r->to < 0) {
            r->from = -1; /* (a step with no pair of ours: the row is left out) */
        }
        r->places = str(sPh.elf, s, at + 0x10);
        r->boxes = str(sPh.elf, s, at + 0x18);
        r->out = partnerNamed(str(sPh.elf, s, at + 0x20));
        r->kind = (int)rtElfU32(sPh.elf, s, at + 0x28);
        r->flags = str(sPh.elf, s, at + 0x30);
        r->priority = (int)rtElfU32(sPh.elf, s, at + 0x38);
        r->have = partnerNamed(str(sPh.elf, s, at + 0x40));
        r->label = str(sPh.elf, s, at + 0x48);
        lost += r->from < 0;
    }
    sPh.failed = 0;
    printf("[partner hint] %d hints in the linked remake, %d with no story step of ours\n", sPh.n, lost);
    return 1;
}

/* the boxes of the remake's room */
static void boxesRead(const char* room) {
    char rel[64];
    const RtSym* s;
    uint64_t i;
    if (strcmp(sPh.boxRoom, room) == 0) {
        return;
    }
    rtElfFree(sPh.boxElf);
    sPh.boxes = 0;
    snprintf(sPh.boxRoom, sizeof(sPh.boxRoom), "%s", room);
    snprintf(rel, sizeof(rel), "data/map/%s/data_Bshape.elf.zst", room);
    sPh.boxElf = rtRemakeFileExists(rel) ? rtElfLoad(rel) : NULL;
    s = sPh.boxElf != NULL ? rtElfSymSuffix(sPh.boxElf, "s_dataE") : NULL;
    for (i = 0; s != NULL && (i + 1) * ROW_SIZE <= s->size && sPh.boxes < MAX_BOXES; i++) {
        Box* b = &sPh.box[sPh.boxes++];
        int k;
        b->name = str(sPh.boxElf, s, i * ROW_SIZE + 8);
        b->kind = rtElfU32(sPh.boxElf, s, i * ROW_SIZE + 0x28);
        for (k = 0; k < 3; k++) {
            b->at[k] = rtElfF32(sPh.boxElf, s, i * ROW_SIZE + 0x10 + 4u * (unsigned)k);
            b->turn[k] = rtElfF32(sPh.boxElf, s, i * ROW_SIZE + 0x1C + 4u * (unsigned)k);
            b->size[k] = rtElfF32(sPh.boxElf, s, i * ROW_SIZE + 0x2C + 4u * (unsigned)k);
        }
    }
}

static int inBox(void* user, const char* name) {
    int i;
    (void)user;
    for (i = 0; sPh.placed && i < sPh.boxes; i++) {
        const Box* b = &sPh.box[i];
        if (b->kind == 0 && strcmp(b->name, name) == 0) {
            /* (its turn about y; none is tilted) */
            const float a = -b->turn[1] * 3.14159265f / 180.0f;
            const float dx = sPh.feet[0] - b->at[0], dz = sPh.feet[2] - b->at[2];
            const float x = cosf(a) * dx + sinf(a) * dz, z = cosf(a) * dz - sinf(a) * dx;
            return fabsf(x) <= b->size[0] * 0.5f && fabsf(sPh.feet[1] - b->at[1]) <= b->size[1] * 0.5f &&
                   fabsf(z) <= b->size[2] * 0.5f;
        }
    }
    return 0;
}

static int flagNow(void* user, const char* name) {
    int i, id = -1;
    (void)user;
    for (i = 0; i < sPh.flags; i++) {
        if (strcmp(sPh.flag[i].name, name) == 0) {
            return sPh.flag[i].id < 0 ? -1 : swGet(sPh.flag[i].id) != 0;
        }
    }
    {
        PortRemakeBridgeHit h;
        if (portRemakeBridgeFindRemake(PORT_RB_FLAG, name, &h) > PORT_RB_NOEQUIV && h.key != NULL) {
            for (i = 0; i < portGswfNamesCount; i++) {
                if (strcmp(portGswfNames[i].name, h.key) == 0) {
                    id = portGswfNames[i].value;
                }
            }
        }
    }
    if (sPh.flags < MAX_FLAGS) {
        char* kept = strdup(name);
        if (kept != NULL) {
            sPh.flag[sPh.flags].name = kept;
            sPh.flag[sPh.flags++].id = id;
        }
    }
    return id < 0 ? -1 : swGet(id) != 0;
}

static int stale(void* user, const char* label) {
    size_t i;
    (void)user;
    for (i = 0; i < sizeof(kStale) / sizeof(kStale[0]); i++) {
        if (rtNameEq(kStale[i], label)) {
            return 1;
        }
    }
    return 0;
}

static unsigned partnersHere(void) {
    unsigned have = 0;
    int i;
    for (i = 1; i < 8; i++) {
        const u32 flags = pouchGetPtr()->partyData[i].flags;
        if ((flags & POUCH_PARTY_FLAG_JOINED) && !(flags & POUCH_PARTY_FLAG_AWAY)) {
            have |= 1u << i;
        }
    }
    return have;
}

/* tests: $TTYD_PARTNER_HINT_SWEEP=1, before the first hint: every step in every room the rows name with every partner
 * out: nothing chosen where a plain row of that step fits, or one of a partner who hasn't joined, is wrong */
static void sweep(void) {
    static int sDone;
    static char room[256][16];
    int step, r, out, i, all, rooms = 0, picks = 0, none = 0, wrong = 0, unsureN = 0;
    const char* e = getenv("TTYD_PARTNER_HINT_SWEEP");
    if (sDone || e == NULL || e[0] != '1') {
        return;
    }
    sDone = 1;
    for (i = 0; i < sPh.n; i++) {
        const char* p = sPh.rows[i].places;
        while (*p != '\0') {
            char name[16];
            size_t n;
            p += strspn(p, ",- ");
            n = strcspn(p, ",");
            snprintf(name, sizeof(name), "%.*s", (int)n, p);
            p += n;
            for (r = 0; r < rooms && strcmp(room[r], name) != 0; r++) {
            }
            if (r == rooms && rooms < 256 && name[0] != '\0') {
                snprintf(room[rooms++], sizeof(room[0]), "%s", name);
            }
        }
    }
    for (step = 0; step < 512; step++) {
        for (r = 0; r < rooms; r++) {
            for (out = 1; out < 8; out++) {
                for (all = 0; all < 2; all++) {
                    const PhNow now = {step, room[r], out, all ? 0xFEu : 1u << out, 0, NULL, flagNow, stale, NULL};
                    int unsure;
                    const int at = phPick(sPh.rows, sPh.n, &now, &unsure);
                    picks += at >= 0;
                    none += at < 0;
                    unsureN += unsure >= 0;
                    if (at >= 0) {
                        wrong += sPh.rows[at].have != 0 && !(now.have >> sPh.rows[at].have & 1);
                    }
                    for (i = 0; at < 0 && i < sPh.n; i++) {
                        const PhRow* q = &sPh.rows[i];
                        wrong += q->from >= 0 && step >= q->from && step <= q->to && q->places[0] == '\0' &&
                                 q->boxes[0] == '\0' && q->kind == PH_NONE && q->out == 0 &&
                                 (q->have == 0 || (now.have >> q->have & 1)) && !stale(NULL, q->label);
                    }
                }
            }
        }
    }
    printf("[partner hint] sweep: %d places, %d chosen, %d none, %d with a better one left out, %d wrong\n", rooms, picks,
           none, unsureN, wrong);
    fflush(stdout);
}

/* (Aurora's: port/settings/features/remake_text_lang.cpp; the headless build lays nothing out) */
__attribute__((weak)) int portRemakeTextHint(const char* label, const char* langDir, int lang, char* out, unsigned size) {
    (void)label;
    (void)langDir;
    (void)lang;
    (void)out;
    (void)size;
    return 0;
}

int portPartnerHintHere(char* out, unsigned size) {
    static int sOn = -1;
    const MarioWork* mario = marioGetPtr();
    const char* room = NULL;
    const int partner = marioGetParty();
    float feet[3];
    char key[20];
    int at = -1, unsure = -1, held;
    if (sOn < 0) {
        const char* e = getenv("TTYD_REMAKE_HINTS"); /* (tests: 0 today's line) */
        sOn = e == NULL || e[0] != '0';
    }
    if (!sOn || !portRemakeVivianLinked() || !rtNamesReady() || !portRemakeBridgeReady() || partner < 1 || partner > 7 ||
        portOpenOn() || portApNativeOn() || portApSessionOn()) {
        return 0;
    }
    held = rtRemakeHoldLinkedRoot(1);
    if (rowsRead()) {
        feet[0] = mario->position.x;
        feet[1] = mario->position.y;
        feet[2] = mario->position.z;
        sPh.placed = portRemakeBridgeRoomToRemake(gp->currentMapName, feet, sPh.feet, &room);
        if (room == NULL || room[0] == '\0') {
            room = gp->currentMapName;
        }
        boxesRead(room);
        sweep();
        {
            const PhNow now = {swStoryPeek(), room, partner, partnersHere(), VIGetRetraceCount(), inBox, flagNow, stale,
                               NULL};
            at = phPick(sPh.rows, sPh.n, &now, &unsure);
            printf("[partner hint] step %d, %s, partner %d: %s%s\n", now.step, room, partner,
                   at >= 0 ? rtNameKey(sPh.rows[at].label, key) : "none",
                   unsure >= 0 ? " (a better one asks what this game doesn't note)" : "");
            fflush(stdout);
        }
    }
    if (held) {
        rtRemakeHoldLinkedRoot(0);
    }
    if (at < 0 || !portRemakeTextHint(sPh.rows[at].label, language_dir[portShownLanguage(NULL)],
                                       VERSION <= VERSION_JP ? 0 : portShownLanguage(NULL), out, size)) {
        return 0;
    }
    {
        const char* named = portLuigiTextTag(sPh.rows[at].label, out); /* (Play as's names, as in the game's own lines) */
        if (named != NULL && named != out) {
            snprintf(out, size, "%s", named);
        }
    }
    return 1;
}
