/* The voices the remake's scripts choose for one message: a cook who gets angry, a crew that shivers, the arena's
 * announcer after the story turns. A script names the voice just before it prints (or goes on after a stop mark), and
 * the message takes it.
 *
 * Read from the player's own scripts on their device, once for each copy, on the thread that reads the scripts
 * (port/remake_script_prep.h), and kept in the user folder (ROWS_FILE). Committed here: the names of three calls, as
 * hashes or a beginning, and the prefix every voice has. The log shows labels and keys, never a name.
 *
 * Every module the rooms import is looked at, and the few that hold a voice are read into statements. In each function,
 * in code order: a voice call is remembered; the next print takes it (its label: the first argument that is a message's
 * label), or the next go-on does (the last label, one stop further). A function that only chooses voices counts as a
 * voice call, a row for each part of the story it tells apart; a call that hands both a label and a voice to another
 * function is a row for the NPC it names. What can't be read plainly is left out and counted: the speaker's own voice
 * plays there. */
#include "remake_msg_voice.h"

#include "port/bg_write.h"
#include "port/file_pc.h"
#include "port/practice.h"
#include "../../settings/hd/remake_3d_internal.h"
#include "port/remake_elf.h"
#include "port/remake_music.h"
#include "port/remake_names.h"
#include "port/remake_script.h"
#include "port/remake_script_prep.h"
#include "port/remake_text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ROWS_FILE "remake_msg_voices.txt"
#define ROWS_VERSION 1
#define VOICE_PREFIX "SE_SYS_MSG_"
#define CALL_PRINT "msg::pm2::Print"
#define CALL_VOICE 0x62f2626f40598d1full
#define CALL_GO_ON 0x0c749237de3942dcull
#define TEXT_FOLDER "msg/US_English_Final" /* (labels and stop marks are the same in every language) */

typedef struct Rows {
    RmvRow* r;
    int n, cap;
} Rows;

static Rows sRows;
static int sState; /* 0 not tried, 2 being made, 1 there, -1 none (atomic: the maker's thread ends it) */
static char sFolder[1024];
static Rows sMade; /* (the maker's own, handed over with sState) */

/* ---- The rows ---- */

static char* dup(const char* s, size_t n) {
    char* d = (char*)malloc(n + 1);
    if (d != NULL) {
        memcpy(d, s, n);
        d[n] = '\0';
    }
    return d;
}

static void addRow(Rows* t, const char* label, const char* voice, const char* who, const char* area, const char* file,
                   int stop, int lo, int hi) {
    RmvRow* r;
    int i;
    for (i = 0; i < t->n; i++) {
        r = &t->r[i];
        if (r->stop == stop && r->lo == lo && r->hi == hi && strcmp(r->label, label) == 0 && strcmp(r->who, who) == 0 &&
            strcmp(r->area, area) == 0) {
            return; /* (printed in two places: the same row) */
        }
    }
    if (t->n == t->cap) {
        const int cap = t->cap ? t->cap * 2 : 256;
        RmvRow* next = (RmvRow*)realloc(t->r, sizeof(RmvRow) * (size_t)cap);
        if (next == NULL) {
            return;
        }
        t->r = next;
        t->cap = cap;
    }
    r = &t->r[t->n];
    r->label = dup(label, strlen(label));
    r->voice = dup(voice, strlen(voice));
    r->who = dup(who, strlen(who));
    r->area = dup(area, strlen(area));
    r->file = dup(file, strlen(file));
    r->stop = stop;
    r->lo = lo;
    r->hi = hi;
    if (r->label != NULL && r->voice != NULL && r->who != NULL && r->area != NULL && r->file != NULL) {
        t->n++;
    }
}

static void freeRows(Rows* t) {
    int i;
    for (i = 0; i < t->n; i++) {
        free((void*)t->r[i].label);
        free((void*)t->r[i].voice);
        free((void*)t->r[i].who);
        free((void*)t->r[i].area);
        free((void*)t->r[i].file);
    }
    free(t->r);
    memset(t, 0, sizeof(*t));
}

/* ---- Reading them from the scripts (the scripts' thread) ---- */

/* the modules still to look at, each once */
typedef struct Names {
    char** s;
    int n, cap;
} Names;

static void addName(Names* t, const char* s, size_t n) {
    int i;
    for (i = 0; i < t->n; i++) {
        if (strlen(t->s[i]) == n && memcmp(t->s[i], s, n) == 0) {
            return;
        }
    }
    if (t->n == t->cap) {
        const int cap = t->cap ? t->cap * 2 : 512;
        char** next = (char**)realloc(t->s, sizeof(char*) * (size_t)cap);
        if (next == NULL) {
            return;
        }
        t->s = next;
        t->cap = cap;
    }
    if ((t->s[t->n] = dup(s, n)) != NULL) {
        t->n++;
    }
}

static void freeNames(Names* t) {
    int i;
    for (i = 0; i < t->n; i++) {
        free(t->s[i]);
    }
    free(t->s);
    memset(t, 0, sizeof(*t));
}

/* the text files, for what is a label */
typedef struct Texts {
    PortRemakeMsbt* m[64];
    const char* file[64];
    int n;
} Texts;

static void openTexts(Texts* t) {
    int count = 0, i;
    const char* const* files = portRemakeTextFiles(&count);
    t->n = 0;
    for (i = 0; i < count && t->n < 64; i++) {
        char rel[160];
        size_t size = 0;
        void* d;
        snprintf(rel, sizeof(rel), TEXT_FOLDER "/%s.msbt", rtNameOf(files[i]));
        if ((d = rtRemakeReadFile(rel, &size)) != NULL) {
            t->file[t->n] = files[i];
            t->m[t->n] = portRemakeMsbtParse(d, size);
            t->n += t->m[t->n] != NULL;
            free(d);
        }
    }
}

/* the text file this label is in (a text in numbered parts: its first part), NULL not a label */
static const char* textOf(const Texts* t, const char* label) {
    static const char* const kPart[] = {"", "_00", "_01"};
    char part[160];
    int i, k;
    for (k = 0; k < 3; k++) {
        snprintf(part, sizeof(part), "%s%s", label, kPart[k]);
        for (i = 0; i < t->n; i++) {
            if (portRemakeMsbtFind(t->m[i], part) >= 0) {
                return t->file[i];
            }
        }
    }
    return NULL;
}

/* an argument that is one quoted string whole: its text into out */
static int quoted(const char* arg, char* out, size_t size) {
    const size_t n = arg != NULL ? strlen(arg) : 0;
    if (n < 3 || n - 2 >= size || arg[0] != '"' || arg[n - 1] != '"' || memchr(arg + 1, '"', n - 2) != NULL) {
        return 0;
    }
    memcpy(out, arg + 1, n - 2);
    out[n - 2] = '\0';
    return 1;
}

static unsigned long long hashOf(const char* s) {
    char key[20];
    return strtoull(rtNameKey(s, key) + 2, NULL, 16);
}

/* a voice waiting to be taken: one, or one for each part of the story */
typedef struct Waiting {
    int n;
    struct {
        char voice[72];
        int lo, hi;
    } v[6];
    char condition[400];
} Waiting;

/* functions that only choose voices */
typedef struct Chooser {
    char name[128];
    Waiting w;
} Chooser;
static Chooser sChooser[32];
static int sChoosers;
static int sLeftOut, sOther; /* (run-time or conditional ones; other words than a voice) */

/* the story steps of a statement's guard, and whether that is all of the guard */
static int storyOnly(const RtStmt* s, int* lo, int* hi) {
    *lo = 0;
    *hi = 9999;
    if (s->nTerms != 1) {
        return 0;
    }
    *lo = s->terms[0].gcLo;
    *hi = s->terms[0].gcHi;
    return s->terms[0].nLits == 0;
}

static int choose(const RtStmt* s, Waiting* w) {
    char voice[72];
    int lo, hi;
    if (hashOf(s->action) != CALL_VOICE) {
        return 0;
    }
    if (s->nArgs < 1 || !quoted(s->args[0], voice, sizeof(voice))) {
        sLeftOut++;
        w->n = 0; /* (chosen at run time) */
        return 1;
    }
    if (strncmp(voice, VOICE_PREFIX, sizeof(VOICE_PREFIX) - 1) != 0) {
        sOther++;
        w->n = 0;
        return 1;
    }
    storyOnly(s, &lo, &hi);
    w->n = 1; /* (the later one wins) */
    snprintf(w->v[0].voice, sizeof(w->v[0].voice), "%s", voice);
    w->v[0].lo = lo;
    w->v[0].hi = hi;
    snprintf(w->condition, sizeof(w->condition), "%s", storyOnly(s, &lo, &hi) ? "" : s->condition);
    return 1;
}

static void findChoosers(RtScript* m) {
    int f, k;
    for (f = 0; f < rtScriptFuncCount(m) && sChoosers < 32; f++) {
        const RtStmt* s;
        const int n = rtScriptFuncStmts(m, f, &s);
        Waiting all;
        int only = n > 0;
        memset(&all, 0, sizeof(all));
        for (k = 0; k < n && only; k++) {
            Waiting one;
            memset(&one, 0, sizeof(one));
            only = hashOf(s[k].action) == CALL_VOICE && choose(&s[k], &one) && one.n == 1 && one.condition[0] == '\0' &&
                   all.n < 6;
            if (only) {
                all.v[all.n++] = one.v[0];
            }
        }
        if (only) {
            snprintf(sChooser[sChoosers].name, sizeof(sChooser[0].name), "%s", rtScriptFuncQualName(m, f));
            sChooser[sChoosers++].w = all;
        }
    }
}

/* the voice waiting goes to this label (its message's own guard: s) */
static void take(Rows* out, const Texts* texts, Waiting* w, const char* label, int stop, const RtStmt* s,
                 const char* area) {
    int i;
    if (w->n > 0 && w->condition[0] != '\0' && strstr(s->condition, w->condition) == NULL) {
        sLeftOut++; /* (chosen under a condition the message hasn't) */
    } else if (w->n > 0 && label[0] == '\0') {
        sLeftOut++;
    } else {
        for (i = 0; i < w->n; i++) {
            const char* file = stop > 0 ? textOf(texts, label) : NULL;
            addRow(out, label, w->v[i].voice, "", area, file != NULL ? file : "", stop, w->v[i].lo, w->v[i].hi);
        }
    }
    w->n = 0;
}

/* plain: the labels printed with no voice (the ones that also have one keep to their area) */
static void readFunction(RtScript* m, int f, const char* area, const Texts* texts, Rows* out, Names* plain) {
    const RtStmt* s;
    const int n = rtScriptFuncStmts(m, f, &s);
    Waiting w;
    char last[160] = "", arg[160];
    int k, i, stops = 0;
    memset(&w, 0, sizeof(w));
    for (i = 0; i < sChoosers; i++) {
        if (strcmp(sChooser[i].name, rtScriptFuncQualName(m, f)) == 0) {
            return;
        }
    }
    for (k = 0; k < n; k++) {
        const char *label = NULL, *voice = NULL;
        char lb[160], vc[72], who[96] = "";
        if (choose(&s[k], &w)) {
            continue;
        }
        for (i = 0; i < sChoosers && strcmp(sChooser[i].name, s[k].action) != 0; i++) {
        }
        if (i < sChoosers) {
            w = sChooser[i].w;
            continue;
        }
        if (hashOf(s[k].action) == CALL_GO_ON) {
            stops++;
            take(out, texts, &w, last, stops, &s[k], area);
            continue;
        }
        for (i = 0; i < s[k].nArgs; i++) {
            const char* q;
            if (quoted(s[k].args[i], arg, sizeof(arg))) {
                if (strncmp(arg, VOICE_PREFIX, sizeof(VOICE_PREFIX) - 1) == 0) {
                    if (voice == NULL && strlen(arg) < sizeof(vc)) {
                        voice = strcpy(vc, arg);
                    }
                } else if (label == NULL && (unsigned char)arg[0] < 0x80 && textOf(texts, arg) != NULL) {
                    label = strcpy(lb, arg);
                }
            } else if (who[0] == '\0' && (q = strchr(s[k].args[i], '"')) != NULL && (unsigned char)q[1] >= 0x80) {
                snprintf(who, sizeof(who), "%.*s", (int)strcspn(q + 1, "\""), q + 1); /* (an NPC's handle) */
            }
        }
        if (strncmp(s[k].action, CALL_PRINT, sizeof(CALL_PRINT) - 1) == 0) {
            snprintf(last, sizeof(last), "%s", label != NULL ? label : "");
            stops = 0;
            if (label != NULL && w.n == 0) {
                addName(plain, label, strlen(label));
            }
            take(out, texts, &w, last, 0, &s[k], area);
        } else if (label != NULL && voice != NULL) {
            int lo, hi;
            storyOnly(&s[k], &lo, &hi);
            addRow(out, label, voice, who, area, "", 0, lo, hi);
        } else if (label != NULL && w.n > 0) {
            snprintf(last, sizeof(last), "%s", label);
            stops = 0;
            take(out, texts, &w, label, 0, &s[k], area);
        }
    }
}

static int holds(const Names* t, const char* s) {
    int i;
    for (i = 0; i < t->n; i++) {
        if (strcmp(t->s[i], s) == 0) {
            return 1;
        }
    }
    return 0;
}

/* a row is for everywhere, unless its message is printed with no voice, or with another one, in another place */
static void widen(Rows* t, const Names* plain) {
    Rows out;
    int i, k;
    memset(&out, 0, sizeof(out));
    for (i = 0; i < t->n; i++) {
        const RmvRow* r = &t->r[i];
        int own = r->stop == 0 && r->who[0] == '\0' && holds(plain, r->label);
        for (k = 0; k < t->n && !own; k++) {
            const RmvRow* o = &t->r[k];
            own = o->stop == r->stop && o->lo == r->lo && o->hi == r->hi && strcmp(o->label, r->label) == 0 &&
                  strcmp(o->who, r->who) == 0 && strcmp(o->voice, r->voice) != 0;
        }
        addRow(&out, r->label, r->voice, r->who, own ? r->area : "", r->file, r->stop, r->lo, r->hi);
    }
    freeRows(t);
    *t = out;
}

static void cachePath(char* out, size_t size) {
    snprintf(out, size, "%s/%s", portPracticeUserDir(), ROWS_FILE);
}

/* the copy the rows were read from: its release's own files' sizes */
static void copyKey(char* out, size_t size) {
    static const char* const kFiles[] = {"data/event/EventFlg.elf.zst", TEXT_FOLDER "/msg.msbp", "sound/sound.bfsar",
                                         "script/wld/fld/evt/evt_shop.bin.zst", "script/wld/fld/map/gor/gor_01.bin.zst",
                                         TEXT_FOLDER "/gor.msbt"};
    rtRemakeFilesKey(kFiles, (int)(sizeof(kFiles) / sizeof(kFiles[0])), out, size);
}

static void writeRows(const Rows* t) {
    char path[1200], tmp[1210], key[64];
    FILE* f;
    int i;
    cachePath(path, sizeof(path));
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    copyKey(key, sizeof(key));
    if ((f = portFopen(tmp, "wb")) == NULL) {
        return;
    }
    fprintf(f, "%d %s %d\n", ROWS_VERSION, key, t->n);
    for (i = 0; i < t->n; i++) {
        const RmvRow* r = &t->r[i];
        fprintf(f, "%s\t%d\t%d\t%d\t%s\t%s\t%s\t%s\n", r->label, r->stop, r->lo, r->hi, r->voice, r->who, r->area,
                r->file);
    }
    if (portCloseWritten(f)) {
        portRename(tmp, path);
    } else {
        portRemove(tmp);
    }
}

static int readRows(Rows* t) {
    char path[1200], line[700], key[64], was[64];
    FILE* f;
    int version = 0, count = 0;
    cachePath(path, sizeof(path));
    if ((f = portFopen(path, "rb")) == NULL) {
        return 0;
    }
    copyKey(key, sizeof(key));
    if (fgets(line, sizeof(line), f) == NULL || sscanf(line, "%d %63s %d", &version, was, &count) != 3 ||
        version != ROWS_VERSION || strcmp(was, key) != 0) {
        fclose(f);
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char* p[8];
        char* at = line;
        int i;
        line[strcspn(line, "\r\n")] = '\0';
        for (i = 0; i < 8 && at != NULL; i++) {
            p[i] = at;
            if ((at = strchr(at, '\t')) != NULL) {
                *at++ = '\0';
            }
        }
        if (i == 8) {
            addRow(t, p[0], p[4], p[5], p[6], p[7], atoi(p[1]), atoi(p[2]), atoi(p[3]));
        }
    }
    fclose(f);
    if (t->n != count) { /* (cut short: made again) */
        freeRows(t);
        return 0;
    }
    return 1;
}

/* (under the scripts' lock) */
static void readScripts(void) {
    Names modules, plain;
    Names spoken; /* (the modules that hold a voice) */
    Texts texts;
    const clock_t start = clock();
    int i, f, k, rooms = rtScriptRoomCount();
    memset(&modules, 0, sizeof(modules));
    memset(&plain, 0, sizeof(plain));
    memset(&spoken, 0, sizeof(spoken));
    sChoosers = sLeftOut = sOther = 0;
    for (i = 0; i < rooms; i++) {
        char rel[160];
        const char* room = rtScriptRoomName(i);
        const int n = snprintf(rel, sizeof(rel), "script/wld/fld/map/%.3s/%s.bin", room, room);
        addName(&modules, rel, (size_t)n);
    }
    for (i = 0; i < modules.n; i++) {
        /* (a module's file has the paths it imports and its strings as they are) */
        static const char kPath[] = "script/wld/";
        char rel[200];
        size_t size = 0, p;
        char* d;
        int voice = 0;
        snprintf(rel, sizeof(rel), "%s.zst", modules.s[i]);
        if ((d = (char*)rtRemakeReadFile(rel, &size)) == NULL) {
            continue;
        }
        for (p = 0; p + sizeof(VOICE_PREFIX) < size; p++) {
            if (d[p] == 's' && memcmp(d + p, kPath, sizeof(kPath) - 1) == 0) {
                const char* e = (const char*)memchr(d + p, '\0', size - p < 120 ? size - p : 120);
                if (e != NULL && e - (d + p) > 4 && memcmp(e - 4, ".bin", 4) == 0 &&
                    strncmp(d + p, "script/wld/fld/", 15) == 0) {
                    addName(&modules, d + p, (size_t)(e - (d + p)));
                }
            } else if (d[p] == 'S' && memcmp(d + p, VOICE_PREFIX, sizeof(VOICE_PREFIX) - 1) == 0) {
                voice = 1;
            }
        }
        free(d);
        if (voice) {
            addName(&spoken, modules.s[i], strlen(modules.s[i]));
        }
        portRemakeScriptYield(); /* (a room that loads meanwhile gets its turn) */
    }
    openTexts(&texts);
    for (k = 0; k < 2; k++) { /* (first the functions that only choose, which other modules call) */
        for (i = 0; i < spoken.n; i++) {
            RtScript* m = rtScriptLoad(spoken.s[i]);
            if (m == NULL) {
                continue;
            }
            if (k == 0) {
                findChoosers(m);
            } else {
                static const char kMap[] = "script/wld/fld/map/";
                char area[4] = "";
                if (strncmp(spoken.s[i], kMap, sizeof(kMap) - 1) == 0) {
                    snprintf(area, sizeof(area), "%.3s", spoken.s[i] + sizeof(kMap) - 1);
                }
                for (f = 0; f < rtScriptFuncCount(m); f++) {
                    readFunction(m, f, area, &texts, &sMade, &plain);
                }
            }
            rtScriptFree(m);
            portRemakeScriptYield();
        }
        if (k == 0) {
            sLeftOut = sOther = 0;
        }
    }
    widen(&sMade, &plain);
    for (i = 0; i < texts.n; i++) {
        portRemakeMsbtFree(texts.m[i]);
    }
    printf("[remake talk] the scripts' voices: %d messages, %d left to their speaker, from %d of %d modules (%.1f s)\n",
           sMade.n, sLeftOut, spoken.n, modules.n, (double)(clock() - start) / CLOCKS_PER_SEC);
    portLogFlushSoon();
    freeNames(&modules);
    freeNames(&plain);
    freeNames(&spoken);
    if (sMade.n > 0) {
        writeRows(&sMade);
    }
}

/* (the hook runs after every load of the scripts: only when rows are wanted) */
static void make(void) {
    if (__atomic_load_n(&sState, __ATOMIC_ACQUIRE) == 2) {
        readScripts();
        __atomic_store_n(&sState, sMade.n > 0 ? 3 : -1, __ATOMIC_RELEASE);
    }
}

int rmvMakeNow(void) {
    freeRows(&sMade);
    readScripts();
    freeRows(&sRows);
    sRows = sMade;
    memset(&sMade, 0, sizeof(sMade));
    sState = sRows.n > 0 ? 1 : -1;
    return sRows.n > 0 ? sRows.n : -1;
}

/* ---- Asking (game thread) ---- */

int rmvReady(void) {
    static int on = -1;
    const int state = __atomic_load_n(&sState, __ATOMIC_ACQUIRE);
    if (on < 0) {
        const char* e = getenv("TTYD_REMAKE_MSG_VOICES");
        on = e == NULL || e[0] != '0';
    }
    if (!on) {
        return 0;
    }
    if (state == 2) {
        portRemakeScriptPrepStart(); /* (cheap; the remake's rooms may have started it already) */
        return 0;
    }
    if (state == 3) {
        sRows = sMade;
        memset(&sMade, 0, sizeof(sMade));
        sState = 1;
    }
    if (state != 0 && strcmp(sFolder, portRemakeMusicFolder()) != 0) { /* (another copy picked) */
        freeRows(&sRows);
        sState = 0;
        return 0;
    }
    if (state == 0) {
        snprintf(sFolder, sizeof(sFolder), "%s", portRemakeMusicFolder());
        if (readRows(&sRows)) {
            sState = 1;
        } else {
            __atomic_store_n(&sState, 2, __ATOMIC_RELEASE);
            if (portRemake3dRootDir() != NULL && portRemake3dRootDir()[0] != '\0') {
                portRemakeScriptSetRoot(portRemake3dRootDir()); /* (the folder the rooms' readers use) */
            }
            portRemakeScriptAddHook(make);
        }
    }
    return sState == 1;
}

const RmvRow* rmvRow(const char* label, int i) {
    int k;
    for (k = 0; sState == 1 && k < sRows.n; k++) {
        if (strcmp(sRows.r[k].label, label) == 0 && i-- == 0) {
            return &sRows.r[k];
        }
    }
    return NULL;
}
