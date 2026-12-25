/* When a townsperson shows his back, in the game (port/remake_npc_backs.h): the table the remake's scripts give (read
 * once on the scripts' prep thread, kept in <userDir>/remake_npc_backs.tsv), and which of its moments run now in this
 * room. A scene's moment runs while the player has no control, from one message to another where the scripts name
 * them; a placed one from the room's load, at its story steps. */
#include "port/remake_npc_backs.h"

#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/practice.h"
#include "port/remake_3d.h"
#include "port/remake_charmove.h"
#include "port/remake_elf.h"
#include "port/remake_models.h"
#include "port/remake_names.h"
#include "port/remake_script.h"
#include "port/remake_script_prep.h"
#include "port/tr.h"

#include "driver/npcdrv.h"
#include "driver/swdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CACHE_NAME "remake_npc_backs.tsv"
#define CACHE_HEAD "remake_npc_backs 1"
#define HERE_MAX 32

/* the table: made on the prep thread, handed over whole (an old one is left: a reader may still hold it) */
typedef struct Table {
    RtNpcBack* v;
    int n;
} Table;
static Table* sTable;

/* this room's */
typedef struct Here {
    const RtNpcBack* row;
    char who[48];   /* Shift-JIS, as the GameCube's NPC names */
    char back[128]; /* his back model, "" none */
    int from, live, closing, ended, shown;
} Here;
static Here sHere[HERE_MAX];
static int sHereN;
static char sRoom[16];
static const Table* sRoomTable;

static int on(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("TTYD_REMAKE_NPC_BACKS");
        v = e == NULL ? 1 : atoi(e); /* (2, tests: every moment of a room runs all the time) */
    }
    return v;
}

/* ---- the prep thread */

/* the sizes of the files the rows come from */
static void filesKey(char* out, size_t size) {
    const int rooms = rtScriptRoomCount();
    const char** rel = (const char**)calloc((size_t)rooms * 2 + 3, sizeof(char*));
    char (*buf)[96] = (char(*)[96])calloc((size_t)rooms * 2 + 1, 96);
    int i, n = 0;
    out[0] = '\0';
    if (rel != NULL && buf != NULL) {
        rel[n++] = "data/map/MapId.elf.zst";
        rel[n++] = "data/event/EventFlg.elf.zst";
        rel[n++] = rtNameOf("data/character/#h4a85e600fba8e0bd.elf.zst");
        for (i = 0; i < rooms; i++) {
            const char* room = rtScriptRoomName(i);
            snprintf(buf[2 * i], 96, "script/wld/fld/map/%.3s/%s.bin.zst", room, room);
            snprintf(buf[2 * i + 1], 96, "data/map/%s/%s.elf.zst", room, rtNameOf("#h0c66a7c19822db89"));
            rel[n++] = buf[2 * i];
            rel[n++] = buf[2 * i + 1];
        }
        rtRemakeFilesKey(rel, n, out, size);
    }
    free((void*)rel);
    free(buf);
}

/* one tab-separated field into out; the rest */
static const char* field(const char* p, char* out, size_t size) {
    const char* e = p + strcspn(p, "\t\r\n");
    snprintf(out, size, "%.*s", (int)(e - p), p);
    return *e == '\t' ? e + 1 : e;
}

static int cacheRead(const char* path, const char* key, Table* t) {
    char line[640], head[160];
    FILE* f = portFopen(path, "rb");
    int cap = 0;
    if (f == NULL) {
        return 0;
    }
    snprintf(head, sizeof(head), "%s\t%s\n", CACHE_HEAD, key);
    if (fgets(line, sizeof(line), f) == NULL || strcmp(line, head) != 0) {
        fclose(f);
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        RtNpcBack r;
        char num[16];
        const char* p = line;
        int i;
        memset(&r, 0, sizeof(r));
        p = field(p, r.place, sizeof(r.place));
        p = field(p, r.who, sizeof(r.who));
        p = field(p, r.from, sizeof(r.from));
        p = field(p, r.to, sizeof(r.to));
        p = field(p, r.model, sizeof(r.model));
        p = field(p, r.func, sizeof(r.func));
        p = field(p, num, sizeof(num));
        r.placed = atoi(num);
        p = field(p, num, sizeof(num));
        r.off = atoi(num);
        p = field(p, num, sizeof(num));
        r.nSeq = atoi(num);
        if (r.nSeq < 0 || r.nSeq > 4 || r.place[0] == '\0' || r.who[0] == '\0') {
            continue;
        }
        for (i = 0; i < r.nSeq * 2; i++) {
            p = field(p, num, sizeof(num));
            r.seq[i / 2][i % 2] = (short)atoi(num);
        }
        if (t->n == cap) {
            RtNpcBack* v = (RtNpcBack*)realloc(t->v, (size_t)(cap + 64) * sizeof(RtNpcBack));
            if (v == NULL) {
                break;
            }
            t->v = v;
            cap += 64;
        }
        t->v[t->n++] = r;
    }
    fclose(f);
    return 1;
}

static void cacheWrite(const char* path, const char* key, const Table* t) {
    FILE* f = portFileWriteOpen(path, "wb");
    int i, k;
    if (f == NULL) {
        return;
    }
    fprintf(f, "%s\t%s\n", CACHE_HEAD, key);
    for (i = 0; i < t->n; i++) {
        const RtNpcBack* r = &t->v[i];
        fprintf(f, "%s\t%s\t%s\t%s\t%s\t%s\t%d\t%d\t%d", r->place, r->who, r->from, r->to, r->model, r->func, r->placed,
                r->off, r->nSeq);
        for (k = 0; k < r->nSeq * 2; k++) {
            fprintf(f, "\t%d", r->seq[k / 2][k % 2]);
        }
        fputc('\n', f);
    }
    portFileWriteClose(f, path);
}

static void backsHook(void) {
    Table* t = (Table*)calloc(1, sizeof(Table));
    const char* dir = portPracticeUserDir();
    char path[600], key[64];
    int skipped = 0;
    if (t == NULL) {
        return;
    }
    filesKey(key, sizeof(key));
    snprintf(path, sizeof(path), "%s/%s", dir != NULL ? dir : "", CACHE_NAME);
    if (dir == NULL || dir[0] == '\0' || !cacheRead(path, key, t)) {
        t->n = rtNpcBacksRead(&t->v, &skipped, portRemakeScriptYield);
        if (t->n < 0) {
            free(t);
            return;
        }
        if (dir != NULL && dir[0] != '\0') {
            cacheWrite(path, key, t);
        }
    }
    printf("[remakebacks] %d moments read from the remake's scripts (%d calls whose NPC can't be told)\n", t->n, skipped);
    __atomic_store_n(&sTable, t, __ATOMIC_RELEASE);
}

/* ---- the game thread */

/* his kind's back model, with its folder: the model tables' own */
static void backPath(const char* model, char* out, size_t size) {
    const RtModelEntry* en = model[0] != '\0' ? rtModelFind("npc", model) : NULL;
    const char *f, *d;
    size_t want;
    out[0] = '\0';
    if (en == NULL || en->back == NULL || en->back[0] == '\0' || en->files == NULL || en->dirs == NULL) {
        return;
    }
    want = strcspn(en->back, " ");
    for (f = en->files, d = en->dirs; *f != '\0' && *d != '\0';) {
        const size_t fn = strcspn(f, " "), dn = strcspn(d, " ");
        if (fn == want && strncmp(f, en->back, fn) == 0) {
            snprintf(out, size, "%.*s/%.*s", (int)dn, d, (int)fn, f);
            return;
        }
        f += fn + (f[fn] == ' ');
        d += dn + (d[dn] == ' ');
    }
}

static void roomEnd(void) {
    int i;
    for (i = 0; i < sHereN; i++) {
        if (sHere[i].live && !sHere[i].shown && !sHere[i].row->off) {
            printf("[remakebacks] %s %s: his moment came, no back shown (the scene here never turned him away)\n", sRoom,
                   sHere[i].row->who);
        }
    }
    sHereN = 0;
}

/* the room's moments, once it and the table are there; 0 none */
static int roomTake(void) {
    static int hooked;
    static char late[16]; /* the room the table was still missing in: no change in the middle of its scene */
    const Table* t;
    int i;
    if (!hooked) {
        /* (only behind the scripts' own reading: the rooms that wait for that never wait for this) */
        if (portRemakeScriptReady() != 1) {
            return 0;
        }
        hooked = 1;
        portRemakeScriptAddHook(backsHook);
    }
    t = __atomic_load_n(&sTable, __ATOMIC_ACQUIRE);
    if (t == NULL) {
        snprintf(late, sizeof(late), "%s", gp->currentMapName);
        return 0;
    }
    if (strncmp(sRoom, gp->currentMapName, sizeof(sRoom) - 1) == 0 && sRoomTable == t) {
        return sHereN;
    }
    if (rtModelEntryCount() <= 0 || (marioKeyOffChk() && strncmp(late, gp->currentMapName, sizeof(late) - 1) == 0)) {
        return 0;
    }
    late[0] = '\0';
    roomEnd();
    snprintf(sRoom, sizeof(sRoom), "%s", gp->currentMapName);
    sRoomTable = t;
    for (i = 0; i < t->n && sHereN < HERE_MAX; i++) {
        const RtNpcBack* r = &t->v[i];
        Here* h = &sHere[sHereN];
        if (strcmp(r->place, sRoom) != 0 && !(strlen(r->place) == 3 && strncmp(r->place, sRoom, 3) == 0)) {
            continue;
        }
        memset(h, 0, sizeof(*h));
        h->row = r;
        if (!r->off) {
            portTextSjis(r->who, h->who, sizeof(h->who));
            backPath(r->model, h->back, sizeof(h->back));
            if (h->who[0] == '\0' || h->back[0] == '\0') {
                continue;
            }
            portRemake3dCharAhead(h->back);
        }
        h->from = r->from[0] == '\0';
        sHereN++;
    }
    return sHereN;
}

static void step(Here* h) {
    const RtNpcBack* r = h->row;
    int i;
    if (on() == 2) {
        h->live = !r->off;
        return;
    }
    if (h->ended) {
        return;
    }
    if (h->closing && !marioKeyOffChk()) {
        h->ended = 1;
        h->live = 0;
        return;
    }
    if (h->live) {
        return;
    }
    if (r->placed) {
        const int seq = (int)swByteGet(0);
        h->live = r->nSeq == 0;
        for (i = 0; i < r->nSeq; i++) {
            h->live |= seq >= r->seq[i][0] && seq <= r->seq[i][1];
        }
    } else {
        h->live = h->from && marioKeyOffChk() != 0;
    }
}

void portRemakeNpcBacksMsg(const char* label) {
    int i;
    if (sHereN == 0 || label == NULL || label[0] == '\0') {
        return;
    }
    for (i = 0; i < sHereN; i++) {
        Here* h = &sHere[i];
        const char* to = h->row->to;
        step(h); /* (a moment without a message before it runs from the scene's start, drawn or not) */
        if (!h->live && !h->from) {
            h->from = strcmp(label, h->row->from) == 0;
        } else if (h->closing || (to[0] != '\0' && to[0] != '.' && strcmp(label, to) == 0)) {
            h->ended = 1;
            h->live = 0;
        } else if (to[0] == '.' && strcmp(label, to + 1) == 0) {
            h->closing = 1; /* (until it has closed: the next one, or the player free again) */
        }
    }
}

const char* portRemakeNpcBackFor(const struct NpcEntry* npc, int* live) {
    const char* back = NULL;
    int i;
    *live = 0;
    if (!on() || roomTake() == 0) {
        return NULL;
    }
    for (i = 0; i < sHereN; i++) {
        Here* h = &sHere[i];
        if (!h->row->off && strcmp(h->who, npc->description) == 0) {
            step(h);
            back = h->back;
            *live |= h->live;
        }
    }
    return back;
}

int portRemakeNpcBacksOff(int party) {
    int i, off = 0;
    if (!on() || roomTake() == 0) {
        return 0;
    }
    for (i = 0; i < sHereN; i++) {
        if (sHere[i].row->off && strcmp(sHere[i].row->who, party ? "@party" : "@player") == 0) {
            step(&sHere[i]);
            /* (given back with the control, if not before) */
            off |= sHere[i].live && marioKeyOffChk() != 0;
        }
    }
    return off;
}

void portRemakeNpcBackShown(const struct NpcEntry* npc) {
    int i;
    for (i = 0; i < sHereN; i++) {
        if (sHere[i].live && !sHere[i].row->off && strcmp(sHere[i].who, npc->description) == 0) {
            if (!sHere[i].shown) {
                printf("[remakebacks] %s %s: his back is shown\n", sRoom, sHere[i].row->who);
            }
            sHere[i].shown = 1;
        }
    }
}
