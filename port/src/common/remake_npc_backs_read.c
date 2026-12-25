/* The moments a townsperson shows his back, read from the remake's scripts (port/remake_npc_backs.h). Every map module
 * the rooms reach is read once; a function's statements in code order hold the calls that give an NPC his back or take
 * it away, and the message labels round them. No name of the remake's is in here: keys (port/remake_names.h). */
#include "port/remake_npc_backs.h"
#include "port/remake_elf.h"
#include "port/remake_names.h"
#include "port/remake_script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAP_DIR "script/wld/fld/map/"
#define ROW_SIZE 0x180
#define TRIBE_SIZE 0x108

enum { CALL_NONE, CALL_ON, CALL_OFF };

typedef struct Names {
    char** v;
    int n, cap;
} Names;

typedef struct Out {
    RtNpcBack* v;
    int n, cap, skipped;
} Out;

static int namesPut(Names* l, const char* s) {
    if (l->n == l->cap) {
        const int cap = l->cap != 0 ? l->cap * 2 : 1024;
        char** v = (char**)realloc(l->v, (size_t)cap * sizeof(char*));
        if (v == NULL) {
            return 0;
        }
        l->v = v;
        l->cap = cap;
    }
    if ((l->v[l->n] = (char*)malloc(strlen(s) + 1)) == NULL) {
        return 0;
    }
    strcpy(l->v[l->n++], s);
    return 1;
}

static int namesHas(const Names* l, const char* s) {
    int i;
    for (i = 0; i < l->n; i++) {
        if (strcmp(l->v[i], s) == 0) {
            return 1;
        }
    }
    return 0;
}

static void namesFree(Names* l) {
    int i;
    for (i = 0; i < l->n; i++) {
        free(l->v[i]);
    }
    free(l->v);
    memset(l, 0, sizeof(*l));
}

/* what a statement does to somebody's back */
static int callOf(const RtStmt* s) {
    if (rtNameEq("#hd0350bdd2bd508c9", s->action)) {
        return CALL_ON;
    }
    if (rtNameEq("#h6140a16ed13a597e", s->action)) {
        return CALL_OFF;
    }
    if (rtNameEq("#h3722e60caa00cf42", s->action) && s->nArgs > 0) {
        const char* a = s->args[s->nArgs - 1];
        const char* last = strrchr(a, ':');
        return rtNameEq("#hebbd6939057cf8c2", last != NULL ? last + 1 : a) ? CALL_ON : CALL_OFF;
    }
    return CALL_NONE;
}

/* whose: the quoted name of an NPC's handle, "@player", "@party"; 0 when it can't be told */
static int whoOf(const char* arg, char* out, size_t size) {
    const char *a, *b;
    out[0] = '\0';
    if (strncmp(arg, "player::", 8) == 0) {
        snprintf(out, size, "@player");
        return 1;
    }
    if (strncmp(arg, "party::", 7) == 0) {
        snprintf(out, size, "@party");
        return 1;
    }
    a = strchr(arg, '"');
    b = a != NULL ? strchr(a + 1, '"') : NULL;
    if (a == NULL || b == NULL || b == a + 1 || strcmp(b, "\")") != 0 || (size_t)(b - a) > size || a[-1] != '(' ||
        (size_t)(a - arg) >= 64) {
        return 0;
    }
    {
        char call[64];
        memcpy(call, arg, (size_t)(a - arg) - 1);
        call[a - arg - 1] = '\0';
        if (!rtNameEq("#h70fd5e319b44bd6e", call)) {
            return 0;
        }
    }
    memcpy(out, a + 1, (size_t)(b - a - 1));
    out[b - a - 1] = '\0';
    return 1;
}

/* a message's label: three letters, maybe a digit, "_", then small letters, digits and "_", two digits or more */
static int isLabel(const char* s, size_t n) {
    size_t i;
    int digits = 0;
    if (n < 6 || n >= sizeof(((RtNpcBack*)0)->from)) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        const char c = s[i];
        if (c >= '0' && c <= '9') {
            digits++;
        } else if (!((c >= 'a' && c <= 'z') || c == '_')) {
            return 0;
        }
    }
    return digits >= 2 && (s[3] == '_' || (s[4] == '_' && s[3] >= '0' && s[3] <= '9')) && s[0] >= 'a' && s[1] >= 'a' &&
           s[2] >= 'a';
}

/* the first label a statement's arguments hold */
static int labelOf(const RtStmt* s, char* out, size_t size) {
    int i;
    if (strcmp(s->action, "=") == 0) {
        return 0;
    }
    for (i = 0; i < s->nArgs; i++) {
        const char* p = s->args[i];
        while ((p = strchr(p, '"')) != NULL) {
            const char* q = strchr(p + 1, '"');
            if (q == NULL) {
                break;
            }
            if (isLabel(p + 1, (size_t)(q - p - 1)) && (size_t)(q - p) <= size) {
                memcpy(out, p + 1, (size_t)(q - p - 1));
                out[q - p - 1] = '\0';
                return 1;
            }
            p = q + 1;
        }
    }
    return 0;
}

/* a room's NPC table: fn: the NPC whose own init or talk function this is (his name in who); else who's record: his
 * tribe. 1 found */
static int npcRecord(const char* room, const char* fn, char* who, size_t whoSize, char* tribe, size_t tribeSize) {
    char rel[96];
    RtElf* e;
    const RtSym* s;
    long i;
    int found = 0;
    snprintf(rel, sizeof(rel), "data/map/%s/%s.elf.zst", room, rtNameOf("#h0c66a7c19822db89"));
    if ((e = rtElfLoad(rel)) == NULL) {
        return 0;
    }
    s = rtElfSymSuffix(e, "s_disposNpcE");
    for (i = 0; s != NULL && s->size % ROW_SIZE == 0 && (uint64_t)(i + 1) * ROW_SIZE <= s->size && !found; i++) {
        const uint64_t at = (uint64_t)i * ROW_SIZE;
        const char* name = rtElfStr(e, s, at + 8);
        const char* kind = rtElfStr(e, s, at + 0x10);
        if (name == NULL) {
            continue;
        }
        if (fn != NULL) {
            const char* init = rtElfStr(e, s, at + 0x128);
            const char* talk = rtElfStr(e, s, at + 0x140);
            found = (init != NULL && strcmp(init, fn) == 0) || (talk != NULL && strcmp(talk, fn) == 0);
            if (found) {
                snprintf(who, whoSize, "%s", name);
            }
        } else {
            found = strcmp(name, who) == 0;
        }
        if (found && kind != NULL) {
            snprintf(tribe, tribeSize, "%s", kind);
        }
    }
    rtElfFree(e);
    return found;
}

/* the same over the rooms of a place (a room, or an area's) */
static int npcOfPlace(const char* place, const char* fn, char* who, size_t whoSize, char* tribe, size_t tribeSize) {
    int i;
    if (strlen(place) > 3) {
        return npcRecord(place, fn, who, whoSize, tribe, tribeSize);
    }
    for (i = 0; i < rtScriptRoomCount(); i++) {
        const char* room = rtScriptRoomName(i);
        if (strncmp(room, place, 3) == 0 && npcRecord(room, fn, who, whoSize, tribe, tribeSize)) {
            return 1;
        }
    }
    return 0;
}

/* a kind of NPC (its Japanese name) -> its entry in the model tables */
static void kindModel(const char* tribe, char* out, size_t size) {
    static const char kTable[] = "data/character/#h4a85e600fba8e0bd.elf.zst";
    RtElf* e = rtElfLoad(rtNameOf(kTable));
    const RtSym* s = e != NULL ? rtElfSymSuffix(e, "9s_npcDataE") : NULL;
    long i;
    out[0] = '\0';
    for (i = 0; s != NULL && s->size % TRIBE_SIZE == 0 && (uint64_t)(i + 1) * TRIBE_SIZE <= s->size; i++) {
        const char* jp = rtElfStr(e, s, (uint64_t)i * TRIBE_SIZE);
        const char* key = rtElfStr(e, s, (uint64_t)i * TRIBE_SIZE + 8);
        if (jp != NULL && key != NULL && strcmp(jp, tribe) == 0) {
            snprintf(out, size, "%s", key);
            break;
        }
    }
    rtElfFree(e);
}

static RtNpcBack* rowPut(Out* o, const RtNpcBack* r) {
    int i;
    for (i = 0; i < o->n; i++) {
        const RtNpcBack* q = &o->v[i];
        if (strcmp(q->place, r->place) == 0 && strcmp(q->who, r->who) == 0 && strcmp(q->from, r->from) == 0 &&
            strcmp(q->to, r->to) == 0 && strcmp(q->func, r->func) == 0 && q->placed == r->placed && q->off == r->off &&
            q->nSeq == r->nSeq && memcmp(q->seq, r->seq, sizeof(q->seq)) == 0) {
            return NULL;
        }
    }
    if (o->n == o->cap) {
        const int cap = o->cap != 0 ? o->cap * 2 : 128;
        RtNpcBack* v = (RtNpcBack*)realloc(o->v, (size_t)cap * sizeof(RtNpcBack));
        if (v == NULL) {
            return NULL;
        }
        o->v = v;
        o->cap = cap;
    }
    o->v[o->n] = *r;
    return &o->v[o->n++];
}

/* what the rooms run as they load: the NPCs placed with their backs to us, and at which story steps */
static void readPlaced(Out* o, Names* placed, const char* room) {
    const RtStmt* st = NULL;
    const int n = rtScriptRoom(room, &st);
    int i, t;
    for (i = 0; i < n; i++) {
        RtNpcBack r;
        const char* fn = st[i].func != NULL ? st[i].func : "";
        if (callOf(&st[i]) != CALL_ON || strncmp(st[i].target, "npc:", 4) != 0 || st[i].target[4] == '\0') {
            continue;
        }
        memset(&r, 0, sizeof(r));
        snprintf(r.place, sizeof(r.place), "%s", room);
        snprintf(r.who, sizeof(r.who), "%s", st[i].target + 4);
        snprintf(r.func, sizeof(r.func), "%s", fn);
        r.placed = 1;
        for (t = 0; t < st[i].nTerms && t < 4; t++) {
            const RtTerm* w = &st[i].terms[t];
            r.seq[r.nSeq][0] = (short)w->gcLo;
            r.seq[r.nSeq++][1] = (short)w->gcHi;
        }
        if (st[i].nTerms > 4) {
            r.nSeq = 0; /* (many ways in: any time) */
        }
        rowPut(o, &r);
        if (!namesHas(placed, fn)) {
            namesPut(placed, fn);
        }
    }
}

/* the functions of the module that call this one */
static int callsIt(RtScript* s, int i, const char* qual) {
    const RtStmt* st = NULL;
    const int n = rtScriptFuncStmts(s, i, &st);
    int j, a;
    for (j = 0; j < n; j++) {
        if (strcmp(st[j].action, qual) == 0) {
            return 1;
        }
        for (a = 0; a < st[j].nArgs; a++) {
            if (strstr(st[j].args[a], qual) != NULL) {
                return 1;
            }
        }
    }
    return 0;
}

static void readFunc(Out* o, const Names* placed, RtScript* s, int fi, const char* area) {
    const RtStmt* st = NULL;
    const char* qual = rtScriptFuncQualName(s, fi);
    const char* ns = rtScriptFuncNamespace(s, fi);
    const int n = rtScriptFuncStmts(s, fi, &st);
    int i, j, isRoom = 0;
    for (i = 0; i < n; i++) {
        const int call = callOf(&st[i]);
        RtNpcBack r;
        char tribe[64] = "";
        int k;
        if (call == CALL_NONE || st[i].nArgs == 0) {
            continue;
        }
        memset(&r, 0, sizeof(r));
        if (!whoOf(st[i].args[0], r.who, sizeof(r.who))) {
            o->skipped += call == CALL_ON;
            continue;
        }
        r.off = r.who[0] == '@';
        if (call != (r.off ? CALL_OFF : CALL_ON)) {
            continue;
        }
        if (namesHas(placed, qual)) {
            continue; /* (read with the rooms' loads) */
        }
        for (k = 0; k < rtScriptRoomCount() && !isRoom; k++) {
            isRoom = strcmp(rtScriptRoomName(k), ns) == 0;
        }
        snprintf(r.place, sizeof(r.place), "%s", isRoom ? ns : area);
        snprintf(r.func, sizeof(r.func), "%s", qual);
        for (j = i - 1; j >= 0 && !labelOf(&st[j], r.from, sizeof(r.from)); j--) {
        }
        for (j = i + 1; j < n; j++) {
            char who[64];
            if (callOf(&st[j]) == (r.off ? CALL_ON : CALL_OFF) && st[j].nArgs > 0 &&
                whoOf(st[j].args[0], who, sizeof(who)) && strcmp(who, r.who) == 0) {
                for (k = j + 1; k < n && !labelOf(&st[k], r.to, sizeof(r.to)); k++) {
                }
                for (k = j - 1; k > i && r.to[0] == '\0'; k--) {
                    if (labelOf(&st[k], r.to + 1, sizeof(r.to) - 1)) {
                        r.to[0] = '.'; /* (once this one has closed) */
                    }
                }
                break;
            }
        }
        if (strcmp(r.who, "me") == 0) {
            int found = npcOfPlace(r.place, qual, r.who, sizeof(r.who), tribe, sizeof(tribe));
            for (j = 0; j < rtScriptFuncCount(s) && !found; j++) {
                if (j != fi && callsIt(s, j, qual)) {
                    found = npcOfPlace(r.place, rtScriptFuncQualName(s, j), r.who, sizeof(r.who), tribe, sizeof(tribe));
                }
            }
            if (!found) {
                o->skipped++;
                continue;
            }
        }
        rowPut(o, &r);
    }
}

/* the bytes of a module hold one of the calls' names at all (most hold none: their statements aren't worked out) */
static int moduleHas(const char* rel) {
    size_t size = 0, i, n = 0;
    char path[320];
    char* b;
    int has = 0;
    snprintf(path, sizeof(path), "%s.zst", rel);
    if ((b = (char*)rtRemakeReadFile(path, &size)) == NULL && (b = (char*)rtRemakeReadFile(rel, &size)) == NULL) {
        return 0;
    }
    for (i = 0; i <= size && !has; i++) {
        const char c = i < size ? b[i] : '\0';
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') {
            n++;
            continue;
        }
        if (n >= 8 && n < 48) {
            /* (the names' own part: a length byte before it may read as a letter) */
            int k;
            for (k = 0; k < 2 && !has; k++) {
                char name[56];
                snprintf(name, sizeof(name), "chr::%.*s", (int)(n - (size_t)k), b + i - n + k);
                has = rtNameEq("#h3722e60caa00cf42", name) || rtNameEq("#hd0350bdd2bd508c9", name) ||
                      rtNameEq("#h6140a16ed13a597e", name);
            }
        }
        n = 0;
    }
    free(b);
    return has;
}

int rtNpcBacksRead(RtNpcBack** out, int* skipped, void (*yield)(void)) {
    Out o = {0};
    Names todo = {0}, placed = {0};
    int i, at;
    const int rooms = rtScriptRoomCount();
    *out = NULL;
    if (rooms <= 0) {
        return -1;
    }
    for (i = 0; i < rooms; i++) {
        const char* room = rtScriptRoomName(i);
        char rel[256];
        if (room == NULL || strlen(room) < 3) {
            continue;
        }
        readPlaced(&o, &placed, room);
        snprintf(rel, sizeof(rel), MAP_DIR "%.3s/%s.bin", room, room);
        if (!namesHas(&todo, rel)) {
            namesPut(&todo, rel);
        }
    }
    for (at = 0; at < todo.n; at++) {
        RtScript* s;
        char area[8];
        if (yield != NULL) {
            yield();
        }
        if ((s = rtScriptLoad(todo.v[at])) == NULL) {
            continue;
        }
        for (i = 0; i < rtScriptDepCount(s); i++) {
            const char* d = rtScriptDep(s, i);
            if (d != NULL && strncmp(d, MAP_DIR, strlen(MAP_DIR)) == 0 && !namesHas(&todo, d)) {
                namesPut(&todo, d);
            }
        }
        snprintf(area, sizeof(area), "%.3s", todo.v[at] + strlen(MAP_DIR));
        if (moduleHas(todo.v[at])) {
            for (i = 0; i < rtScriptFuncCount(s); i++) {
                readFunc(&o, &placed, s, i, area);
            }
        }
        rtScriptFree(s);
    }
    /* each NPC's kind, for his back model */
    for (i = 0; i < o.n; i++) {
        char tribe[64] = "";
        if (o.v[i].who[0] != '@' &&
            npcOfPlace(o.v[i].place, NULL, o.v[i].who, sizeof(o.v[i].who), tribe, sizeof(tribe)) && tribe[0] != '\0') {
            kindModel(tribe, o.v[i].model, sizeof(o.v[i].model));
        }
    }
    namesFree(&todo);
    namesFree(&placed);
    if (skipped != NULL) {
        *skipped = o.skipped;
    }
    *out = o.v;
    return o.n;
}
