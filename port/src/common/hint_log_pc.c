/* Merluvlee's hint log (port/include/port/hint_log.h): the Star Piece and Shine Sprite hints she told on the file
 * being played, the save block's "hints=" line, the remake's rule that she never tells one twice, and the hints'
 * own data for the Journal's book, read from the disc's Rogueport Sewers text (tik_00) in the game's language. */
#include "port/hint_log.h"
#include "port/rules.h"
#include "port/settings.h"
#include "driver/msgdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "manager/dvdmgr.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "system.h"
#include "version.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WORDS (PORT_HINT_MAX / 32)

static const char* const kPrefix[PORT_HINT_KINDS] = {"un_starpiece", "un_supercoin"};
static const char* const kKindName[PORT_HINT_KINDS] = {"star piece", "shine sprite"};
/* the flag names her messages give ("<!story,GSWF_STARPIECE_NN>") and the saved flag of number 0: the hints'
   tables (evt_uranaisi.c's uranai_table_starpiece / _supercoin) count up from these, one flag a number */
static const char* const kFlagName[PORT_HINT_KINDS] = {"GSWF_STARPIECE_", "GSWF_SHINE_"};
static const int kFlagBase[PORT_HINT_KINDS] = {GSWF_GOR00_STAR_PIECE, GSWF_GOR02_SHINE_SPRITE_1};
static const int kFlagCount[PORT_HINT_KINDS] = {100, 42};

/* the file being played: the hints told (a bit per message number), and its save file's id ("" a new game) */
static struct {
    unsigned told[PORT_HINT_KINDS][WORDS];
    char id[40];
} sLog;

static void say(const char* fmt, ...) {
    va_list ap;
    printf("[hints] ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
}

static int count(int kind) {
    int i, n = 0;
    for (i = 0; i < PORT_HINT_MAX; i++) {
        n += (sLog.told[kind][i / 32] >> (i % 32)) & 1;
    }
    return n;
}

/* tests: $TTYD_HINT_LOG ("sp:0,3;sh:1", message numbers) as hints told, once a game is played */
static void testPreset(void) {
    static int sDone;
    const char* v;
    if (sDone || pouchGetPtr() == NULL) {
        return;
    }
    sDone = 1;
    v = getenv("TTYD_HINT_LOG");
    while (v != NULL && *v != '\0') {
        const int kind = strncmp(v, "sh:", 3) == 0 ? PORT_HINT_SHINE_SPRITE : strncmp(v, "sp:", 3) == 0 ? PORT_HINT_STAR_PIECE : -1;
        if (kind < 0) {
            break;
        }
        v += 3;
        while (*v >= '0' && *v <= '9') {
            const int idx = (int)strtol(v, (char**)&v, 10);
            if (idx >= 0 && idx < PORT_HINT_MAX) {
                sLog.told[kind][idx / 32] |= 1u << (idx % 32);
            }
            v += *v == ',';
        }
        v += *v == ';';
    }
    if (getenv("TTYD_HINT_LOG") != NULL) {
        say("test preset: %d star piece, %d shine sprite hints", count(PORT_HINT_STAR_PIECE),
            count(PORT_HINT_SHINE_SPRITE));
    }
}

int portHintLogKnown(int kind, int idx) {
    testPreset();
    if (kind < 0 || kind >= PORT_HINT_KINDS || idx < 0 || idx >= PORT_HINT_MAX) {
        return 0;
    }
    return (sLog.told[kind][idx / 32] >> (idx % 32)) & 1;
}

void portHintLogTold(int kind, int idx) {
    if (kind < 0 || kind >= PORT_HINT_KINDS || idx < 0 || idx >= PORT_HINT_MAX) {
        return;
    }
    testPreset();
    if (!portHintLogKnown(kind, idx)) {
        sLog.told[kind][idx / 32] |= 1u << (idx % 32);
        say("told: %s hint %d (%d on this file)", kKindName[kind], idx, count(kind));
    } else {
        say("told again: %s hint %d", kKindName[kind], idx);
    }
}

int portHintLogMayTell(int kind, int idx) {
    static int* sOnce;
    const int* once = sOnce != NULL ? sOnce : (sOnce = portSettingsDeclare("rules_hints_once", 0, 0, 1)); /* (hint_log.cpp's) */
    const int on = once != NULL && *once != 0;
    const int known = portHintLogKnown(kind, idx);
    if (known) {
        portRuleTrace("rules_hints_once", on, "Merluvlee's %s hint %d told before: %s", kKindName[kind], idx,
                      on ? "not told again" : "she may tell it again");
    }
    return !(on && known);
}

/* --- the save block --- */

void portHintLogNewFile(void) {
    memset(&sLog, 0, sizeof(sLog));
    say("a new file: no hints");
}

int portHintLogBlockLine(const char* line) {
    return line != NULL && strncmp(line, "hints=", 6) == 0;
}

/* "hints=<star pieces>,<shine sprites>", each WORDS words of 8 hex digits, bit i message number i */
static void parse(const char* line, unsigned told[PORT_HINT_KINDS][WORDS]) {
    const char* v = line;
    int k, w;
    memset(told, 0, sizeof(unsigned) * PORT_HINT_KINDS * WORDS);
    for (k = 0; k < PORT_HINT_KINDS; k++) {
        for (w = 0; w < WORDS; w++) {
            char word[9];
            int n = 0;
            while (n < 8 && ((v[n] >= '0' && v[n] <= '9') || (v[n] >= 'a' && v[n] <= 'f') || (v[n] >= 'A' && v[n] <= 'F'))) {
                n++;
            }
            if (n != 8) {
                return; /* (cut short or hand-edited: what was read so far stays) */
            }
            memcpy(word, v, 8);
            word[8] = '\0';
            told[k][w] = (unsigned)strtoul(word, NULL, 16);
            v += 8;
        }
        if (*v != ',') {
            return;
        }
        v++;
    }
}

void portHintLogFileLoaded(int slot, const char* block) {
    unsigned told[PORT_HINT_KINDS][WORDS];
    char id[40];
    const char* at = block != NULL ? strstr(block, "\nhints=") : NULL;
    const char* idLine = block != NULL ? strstr(block, "\nid=") : NULL;
    int k, w, kept = 0, inBlock[PORT_HINT_KINDS] = {0, 0};
    id[0] = '\0';
    if (idLine != NULL) {
        snprintf(id, sizeof(id), "%.*s", (int)strcspn(idLine + 4, "\r\n"), idLine + 4);
    }
    memset(told, 0, sizeof(told));
    if (at != NULL) {
        parse(at + 7, told);
    }
    for (k = 0; k < PORT_HINT_KINDS; k++) {
        for (w = 0; w < WORDS; w++) {
            unsigned bits = told[k][w];
            for (; bits != 0; bits &= bits - 1) {
                inBlock[k]++;
            }
        }
    }
    /* the same file loaded again (a quick resume's Continue, a warp, a reload after a Game Over): the hints heard
       since its last save stay heard; another file: its own */
    if (id[0] != '\0' && strcmp(id, sLog.id) == 0) {
        for (k = 0; k < PORT_HINT_KINDS; k++) {
            for (w = 0; w < WORDS; w++) {
                kept += told[k][w] != sLog.told[k][w];
                told[k][w] |= sLog.told[k][w];
            }
        }
    }
    memcpy(sLog.told, told, sizeof(told));
    snprintf(sLog.id, sizeof(sLog.id), "%s", id);
    say("file %d loaded: its save has %d star piece, %d shine sprite hints%s", slot + 1, inBlock[0], inBlock[1],
        kept ? " (and the ones heard since that save)" : "");
}

int portHintLogSaveLines(const char* fileId, char* out, int cap) {
    int k, w, n;
    if (out == NULL || cap <= 0) {
        return 0;
    }
    out[0] = '\0';
    testPreset();
    if (fileId != NULL) {
        snprintf(sLog.id, sizeof(sLog.id), "%s", fileId); /* (a new file's first save gives it its id) */
    }
    if (count(PORT_HINT_STAR_PIECE) + count(PORT_HINT_SHINE_SPRITE) == 0) {
        return 0;
    }
    n = snprintf(out, (size_t)cap, "hints=");
    for (k = 0; k < PORT_HINT_KINDS && n < cap; k++) {
        for (w = 0; w < WORDS && n < cap; w++) {
            n += snprintf(out + n, (size_t)(cap - n), "%08x", sLog.told[k][w]);
        }
        if (n < cap) {
            n += snprintf(out + n, (size_t)(cap - n), k + 1 < PORT_HINT_KINDS ? "," : "\n");
        }
    }
    if (n >= cap) {
        out[0] = '\0'; /* (whole lines only) */
        return 0;
    }
    say("saved: %d star piece, %d shine sprite hints", count(PORT_HINT_STAR_PIECE), count(PORT_HINT_SHINE_SPRITE));
    return n;
}

/* --- the hints' own text: the Rogueport Sewers' message file, as the disc has it --- */

extern const char* language_dir[]; /* msgdrv.c */

/* tik_00's messages (tag, text pairs) in the language being played, read once a language */
static const char* sewersText(int* length) {
    static char* sText;
    static int sLength, sLanguage = -1;
    char path[160];
    DVDEntry* dvd;
    if (gp == NULL) {
        *length = 0;
        return NULL;
    }
    if (sLanguage != gp->language) {
        free(sText);
        sText = NULL;
        sLength = 0;
        sLanguage = gp->language;
        snprintf(path, sizeof(path), "%s/./%s/%s.txt", getMarioStDvdRoot(), language_dir[gp->language], "tik_00");
        dvd = DVDMgrOpen(path, 2, 0);
        if (dvd != NULL) {
            const int len = (int)DVDMgrGetLength(dvd);
            const int rounded = (len + 31) & ~31;
            sText = (char*)calloc(1, (size_t)rounded + 2);
            if (sText != NULL) {
                DVDMgrRead(dvd, sText, rounded, 0);
                sLength = len;
            }
            DVDMgrClose(dvd);
        }
        if (sText == NULL) {
            say("no Rogueport Sewers text (tik_00) on the disc for language %d", gp->language);
        }
    }
    *length = sLength;
    return sText;
}

/* message tag's text, as it is (its control tags in), or NULL */
static const char* rawMessage(const char* tag) {
    int length;
    const char* text = sewersText(&length);
    const char* p;
    if (text == NULL) {
        return NULL;
    }
    for (p = text; p < text + length && *p != '\0';) {
        const char* msg = p + strlen(p) + 1;
        if (msg >= text + length) {
            break;
        }
        if (strcmp(p, tag) == 0) {
            return msg;
        }
        p = msg + strlen(msg) + 1;
    }
    return NULL;
}

/* the hints of each kind: each message number's collectible flag (-1 none), read once a language */
static struct {
    int language;
    int count[PORT_HINT_KINDS]; /* message numbers before "enddata" (or the first missing) */
    short flag[PORT_HINT_KINDS][PORT_HINT_MAX];
} sData = {-1};

static void dataRead(void) {
    int k, i;
    if (gp == NULL || sData.language == gp->language) {
        return;
    }
    sData.language = gp->language;
    for (k = 0; k < PORT_HINT_KINDS; k++) {
        sData.count[k] = 0;
        for (i = 0; i < PORT_HINT_MAX; i++) {
            char tag[32], story[48], name[48];
            const char* m;
            int s = 0, f = 0;
            sData.flag[k][i] = -1;
            snprintf(tag, sizeof(tag), "%s_%04d", kPrefix[k], i);
            m = rawMessage(tag);
            if (m == NULL || m[0] != '<' || m[1] != '!') {
                break;
            }
            /* "<!story,FLAG>": the story point it needs, then the flag of what it tells of */
            m += 2;
            while (*m != '\0' && *m != ',' && *m != '>' && s + 1 < (int)sizeof(story)) {
                story[s++] = *m++;
            }
            story[s] = '\0';
            if (strcmp(story, "enddata") == 0) {
                break;
            }
            if (*m == ',') {
                m++;
                while (*m != '\0' && *m != ',' && *m != '>' && f + 1 < (int)sizeof(name)) {
                    name[f++] = *m++;
                }
            }
            name[f] = '\0';
            if (strncmp(name, kFlagName[k], strlen(kFlagName[k])) == 0) {
                const int nn = atoi(name + strlen(kFlagName[k]));
                if (nn >= 0 && nn < kFlagCount[k]) {
                    sData.flag[k][i] = (short)(kFlagBase[k] + nn);
                }
            }
            sData.count[k] = i + 1;
        }
    }
    say("the disc's hints: %d star piece, %d shine sprite", sData.count[0], sData.count[1]);
}

/* a game is being played (its pouch and flags are the file's) */
static int playing(void) {
    const s32 seq = (s32)seqGetSeq();
    return gp != NULL && pouchGetPtr() != NULL && (seq == SEQ_GAME || seq == SEQ_BATTLE || seq == SEQ_MAP_CHANGE);
}

int portHintLogCount(int kind) {
    if (kind < 0 || kind >= PORT_HINT_KINDS || !playing()) {
        return -1;
    }
    testPreset();
    return count(kind);
}

int portHintLogEntry(int kind, int n, int* idx, int* flag, int* found, const char** map) {
    int i, at = 0;
    if (kind < 0 || kind >= PORT_HINT_KINDS || n < 0 || !playing()) {
        return 0;
    }
    testPreset();
    dataRead();
    for (i = 0; i < PORT_HINT_MAX; i++) {
        if (!portHintLogKnown(kind, i)) {
            continue;
        }
        if (at++ != n) {
            continue;
        }
        {
            const int f = i < sData.count[kind] ? sData.flag[kind][i] : -1;
            const char* m = "";
            if (f >= 0 && !portCollectibleMapOf(f, &m)) {
                m = "";
            }
            if (idx != NULL) {
                *idx = i;
            }
            if (flag != NULL) {
                *flag = f;
            }
            if (found != NULL) {
                *found = f >= 0 && swGet(f);
            }
            if (map != NULL) {
                *map = m;
            }
        }
        return 1;
    }
    return 0;
}

void portHintLogTotals(int kind, int* told, int* found) {
    int n = 0, f = 0, got;
    while (portHintLogEntry(kind, n, NULL, NULL, &got, NULL)) {
        n++;
        f += got;
    }
    *told = n;
    *found = f;
}

int portHintLogText(int kind, int idx, char* out, int size) {
    char tag[32];
    const char* m;
    int o = 0;
    if (size <= 0) {
        return 0;
    }
    out[0] = '\0';
    if (kind < 0 || kind >= PORT_HINT_KINDS || idx < 0 || idx >= PORT_HINT_MAX) {
        return 0;
    }
    snprintf(tag, sizeof(tag), "%s_%04d", kPrefix[kind], idx);
    m = rawMessage(tag);
    if (m == NULL) {
        return 0;
    }
    /* control tags out; a new box (<k>, <p>) a line break; a line break inside a box (made for her speech
       balloon's width) a space (none in Japanese, written without them) */
    while (*m != '\0' && o + 1 < size) {
        if (*m == '<') {
            const int brk = strncmp(m, "<k>", 3) == 0 || strncmp(m, "<p>", 3) == 0;
            while (*m != '\0' && *m != '>') {
                m++;
            }
            m += *m == '>';
            if (brk) {
                while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\t')) {
                    o--;
                }
                if (o > 0 && out[o - 1] != '\n') {
                    out[o++] = '\n';
                }
            }
            continue;
        }
        if (*m == '\n' || *m == '\r') {
            m++;
#if VERSION != VERSION_JP
            if (o > 0 && out[o - 1] != '\n' && out[o - 1] != ' ') {
                out[o++] = ' ';
            }
#else
            /* (Japanese: her own line breaks kept, a tab, as the game lays her words out) */
            if (o > 0 && out[o - 1] != '\n' && out[o - 1] != '\t') {
                out[o++] = '\t';
            }
#endif
            continue;
        }
        if (*m == ' ' && (o == 0 || out[o - 1] == '\n' || out[o - 1] == ' ')) {
            m++;
            continue;
        }
        out[o++] = *m++;
    }
    while (o > 0 && (out[o - 1] == '\n' || out[o - 1] == ' ' || out[o - 1] == '\t')) {
        o--;
    }
    out[o] = '\0';
    return o;
}
