/* The remake's sound tables at run time (remake_sound_tables.h), read from the player's own remake files and cached
 * in the user folder so later starts skip the reading.
 *
 * The files are zstd-compressed relocatable AArch64 ELFs: a table is a symbol, and its pointers (names, lists) are
 * relocations to strings or to other symbols. What we take from them, as the data files themselves lay it out:
 * - sound/data/data_sndSystem.elf: the room-effect preset table, 24-byte rows whose first word points to the
 *   preset's name and whose second to its (non-empty) list. Only the names are used: remake_reverb_pc.c turns a
 *   preset's name into one of our own spaces. Its named-values table too (rsDefine).
 * - the room table file: 0x120-byte room rows: the room's name (+0x00) and the name of the preset it
 *   plays (+0x38).
 * - sound/data/voice/data_sound_<file>.elf: the voice rows (0x200 bytes: their name at +0x08, the sound they play
 *   at +0x38) and the list voices' rows (0x228 bytes: a voice row at +0x18, the list at +0x218), for rsVoiceSound.
 * A word that reads as a reasonable float (1e-4 < |f| < 1e7) is one, any other an int; values are kept to six
 * significant digits. */
#include "remake_sound_tables.h"
#include "remake_sound_play.h"
#include "port/bg_write.h" /* (portLogFlushSoon: the log's lines out at most every 50 ms) */

#include "port/file_pc.h" /* (portFopen, portCloseWritten) */
#include "port/nx_sound_archive.h"
#include "port/practice.h"
#include "port/remake_elf.h"
#include "port/remake_music.h"
#include "port/remake_names.h"
#include "port/remake_text.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define strcasecmp _stricmp
#else
#include <pthread.h>
#include <strings.h>
#endif

#define CACHE_VERSION 14 /* (14: every named value; the voices, sequences, groups, events and zones in VOICES_NAME. 13: the voices' filters. 12: the voices' pitch. 11: the presets' effects and parameters, the sounds' sends, the music's environment flags; (8: presets by name only, no sends; 9: never cached without the music's stems;
                             10: Fahr Outpost's pair the right way round (A given B). 0.6.0
                            wrote tables before the remake's names were made: rooms and presets, but the music's
                            voice file (named by a key) unread, so no stems; 0.7.0 read that cache back and
                            Rogueport's street played its lead line alone, "instruments missing") */
#define CACHE_NAME "remake_sound_tables.txt"
#define VOICES_NAME "remake_sound_voices.bin" /* (remake_sound_play.h's tables, beside it) */

typedef struct Preset {
    char* name;
    int fxCount;
    RvFx fx[RV_PRESET_FX];
} Preset;

typedef struct Room {
    char* room;
    int preset;
} Room;

static Preset* sPresets;
static int sPresetCount, sPresetCap;
static Room* sRooms;
static int sRoomCount, sRoomCap;
static int sLoaded; /* 0 not tried, 1 tables, -1 none, 2 being read */

/* the voice files (sound/data/voice/data_sound_<tag>.elf), in name order */
static const char* const kVoiceFiles[] = {
    "BGM", "Cutscene", "#ha7efb722ebaf154f", "#h7db071278caba146", "#h9cc2b530f02b0a11", "#h9ca3d530f0108fe2", "#ha747fa30f6a7468e", "#h71a9f830d7d1c108",
    "#h7be42530de0de943", "#h7bf52630de1c5e29", "#h8df57c30e87fb474", "#h8df56030e87f84e0", "#h8e3d4f30e8bd1da0", "#hda37cc3113360ede", "#hda59cc311352f544", "#hec5721311db41405",
    "#hec5d21311db87fb3", "#hf39b4731216c0f12", "#hb9523e310112d2c8", "#hc1077331052ba209", "#hc0e25131050c4c06", "#hc0f34e31051aba20", "#hc7e998310890d108", "#h0bfa1a309edcf19c",
    "#h1a9e6730a6656421", "#he7d74e3089f92840", "#he7eb68308a09fd78", "#hef4881308dd8274f", "#h0196ec30987dc29a", "#h580c7130c96a3429", "#h7f95c412d3e90ca3", "#he6ef669e70934042",
    "#hdb13a1561f2746fd", "#he919db4e91291161", "#h2150666e5ca500a0", "#h5e422fb262f24e23", "#h5e422eb262f24c70", "#h5e4231b262f25189", "#h5e4230b262f24fd6",
    "#h5e4233b262f254ef", "#h5e4232b262f2533c", "#h5e4235b262f25855", "#h5e4234b262f256a2", "#h5e4237b262f25bbb", "#h8a45334e5b936f29", "#hf5b309219b3d4c80",
    "#h80af092eb188873a", "#h5ef884e1a9bf5af5", "#h2199baf715e2de57", "#h0251100175a0c0ae", "#h73199e7b9c3e9b96", "#hdfd0325dd20df6cf",
    "#h40355e7a4fec2918", "#he6223ef27ce8bd64", "Voice", "#h889b6b13663b7180"};
#define VOICE_FILES ((int)(sizeof(kVoiceFiles) / sizeof(kVoiceFiles[0])))

static char* dupStr(const char* s) {
    const size_t n = strlen(s) + 1;
    char* d = (char*)malloc(n);
    if (d != NULL) {
        memcpy(d, s, n);
    }
    return d;
}

static void* grow(void* p, int* cap, int need, size_t size) {
    void* next;
    int nextCap;
    if (need <= *cap) {
        return p;
    }
    nextCap = need < 64 ? 64 : need * 2;
    next = realloc(p, (size_t)nextCap * size);
    if (next == NULL) {
        return NULL;
    }
    *cap = nextCap;
    return next;
}

/* (to six significant digits: "%g") */
static float six(double v) {
    char b[32];
    snprintf(b, sizeof(b), "%g", v);
    return (float)strtod(b, NULL);
}

static uint32_t wordInt(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

/* a word as the tables read it: 0, a float when it reads as a reasonable one, else an int */
static float wordValue(const uint8_t* p) {
    uint32_t u;
    int32_t i;
    float f;
    memcpy(&u, p, 4);
    memcpy(&f, p, 4);
    memcpy(&i, p, 4);
    if (u == 0) {
        return 0.f;
    }
    if (fabsf(f) > 1e-4f && fabsf(f) < 1e7f) {
        return six(f);
    }
    return (float)i;
}

/* ---- Files ---- */

static FILE* openRemake(const char* rel) {
    char path[1200];
    return portRemakeFolderFile(rel, path, sizeof(path)) ? portRemakeOpenRead(path) : NULL;
}

/* ---- The ELF (port/remake_elf.h, the readers' shared one) ----
   The readers here walk a table by its section's addresses (a record at the symbol's value plus its offset); a view
   of the whole section lets them keep doing so through rtElfData, rtElfStr and rtElfPtr. */

static RtSym sectionView(int sec) {
    RtSym v;
    v.name = "";
    v.sec = sec;
    v.value = 0;
    v.size = (uint64_t)1 << 62;
    return v;
}

/* n bytes at address a of section sec; NULL outside it */
static const uint8_t* at(const RtElf* e, int sec, uint64_t a, uint64_t n) {
    const RtSym v = sectionView(sec);
    return rtElfData(e, &v, a, n);
}

/* the string the pointer at (sec, a) points to, "" none */
static const char* strTarget(const RtElf* e, int sec, uint64_t a) {
    const RtSym v = sectionView(sec);
    const char* str = rtElfStr(e, &v, a);
    return str != NULL ? str : "";
}

/* the symbol the pointer at (sec, a) points into, NULL none */
static const RtSym* symTarget(const RtElf* e, int sec, uint64_t a) {
    const RtSym v = sectionView(sec);
    return rtElfPtr(e, &v, a, NULL);
}

static uint32_t rd32(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

/* a defined, named symbol (the tables' own) */
static int defined(const RtSym* y) {
    return y != NULL && y->sec > 0 && y->sec < 0xff00 && y->name != NULL;
}

/* ---- The tables from the files ---- */

static int ascii(const char* s);

static int addPreset(const char* name) {
    Preset* next = (Preset*)grow(sPresets, &sPresetCap, sPresetCount + 1, sizeof(Preset));
    if (next == NULL) {
        return -1;
    }
    sPresets = next;
    memset(&sPresets[sPresetCount], 0, sizeof(Preset));
    sPresets[sPresetCount].name = dupStr(name);
    return sPresetCount++;
}

/* the sound's named values the port asks for (rsDefine): data_sndSystem.elf's snd::data::s_defineData, 16-byte
   rows {char* name, f32 value, u32}. the first two: how long (ms) a battle's command menu is up
   before its music turns to its Think layer; the third: that turn's crossfade (ms) */
static const char* const kDefines[] = {"#he1700617f139338a", "#h9c39c3aa899afbce", "#h8073edfb4c468fd3",
                                       /* the environment silences (remake_snd_env_pc.c): the talk's music, ambience
                                          and sound volumes and its fade; the house's three and its fade; the pause
                                          menu's music volume and its way back's fade */
                                       "#h510e75617043b8b7", "#h58127d6173c59cd5", "#h9160fcb1f3b45a33",
                                       "#hc6e453d1d36ee6b6", "#h29d0ca6e4f7543ad",
                                       "#h0fb99a6e40a6ee67", "#h0e993cfcb8c81201", "#hdad43bb16d6c7d58",
                                       "#h4060a6cdf61c648a", "#hacf97828ee3fd318",
                                       /* the cinema's three volumes and its fade */
                                       "#h4168f7d38f45e79e", "#h38bef7d38a5d06f4", "#had6dc03d1a0de1a8",
                                       "#h81e8c75f30bd6cd7",
                                       /* the roll mode's fades in and out (its music volume) */
                                       "#hf780f53dfdc93f8e", "#h49d86e5634ad5a4f"};
#define DEFINES ((int)(sizeof(kDefines) / sizeof(kDefines[0])))
static float sDefine[DEFINES];
static int sDefineHave[DEFINES];

static int defineIndex(const char* name) {
    int i;
    for (i = 0; name != NULL && i < DEFINES; i++) {
        if (rtNameEq(kDefines[i], name)) {
            return i;
        }
    }
    return -1;
}

/* (every named value, for the rest: rsDefineKey) */
typedef struct Define {
    char* name;
    float value;
} Define;
static Define* sAllDefines;
static int sAllDefineCount, sAllDefineCap;

static void addDefine(const char* name, float value) {
    Define* next = (Define*)grow(sAllDefines, &sAllDefineCap, sAllDefineCount + 1, sizeof(Define));
    if (next != NULL) {
        sAllDefines = next;
        sAllDefines[sAllDefineCount].name = dupStr(name);
        sAllDefines[sAllDefineCount++].value = value;
    }
}

static void readDefines(const RtElf* e) {
    const RtSym* t = rtElfSym(e, "#hbb83ba18fec2953b");
    uint64_t o;
    for (o = t != NULL ? t->value : 0; t != NULL && o + 16 <= t->value + t->size; o += 16) {
        const int i = defineIndex(strTarget(e, t->sec, o));
        const uint8_t* v = at(e, t->sec, o + 8, 4);
        const char* name = strTarget(e, t->sec, o);
        if (i >= 0 && v != NULL) {
            sDefine[i] = wordValue(v);
            sDefineHave[i] = 1;
        } else if (v != NULL && name[0] != '\0' && ascii(name) && strlen(name) < 200) {
            addDefine(name, wordValue(v));
        }
    }
}

/* a preset's effect list (the row's +0x08 list of 0x28-byte entries, +0x10 its count): each entry's aux bus (+0x04),
   gain (+0x08) and rate (+0x0c), kind (+0x18) and parameter block (the pointer at +0x20) */
static void readPresetFx(const RtElf* e, const RtSym* t, uint64_t row, Preset* p) {
    uint64_t into = 0;
    const RtSym v = sectionView(t->sec);
    const RtSym* list = rtElfPtr(e, &v, row + 8, &into);
    const uint8_t* cnt = at(e, t->sec, row + 16, 4);
    int k, n = cnt != NULL ? (int)rd32(cnt) : 0;
    for (k = 0; list != NULL && k < n && p->fxCount < RV_PRESET_FX; k++) {
        const uint64_t off = into + (uint64_t)k * 0x28;
        const uint8_t* en = rtElfData(e, list, off, 0x28);
        uint64_t pin = 0, avail;
        const RtSym* par;
        RvFx* fx = &p->fx[p->fxCount];
        float gain, rate;
        if (en == NULL) {
            break;
        }
        memset(fx, 0, sizeof(*fx));
        fx->aux = (int)rd32(en + 4);
        memcpy(&gain, en + 8, 4);
        memcpy(&rate, en + 12, 4);
        fx->level = gain * rate;
        fx->type = (int)rd32(en + 0x18);
        par = rtElfPtr(e, list, off + 0x20, &pin);
        if (par != NULL && pin < par->size) {
            const uint8_t* pd;
            avail = par->size - pin;
            avail = avail > sizeof(fx->word) ? sizeof(fx->word) : avail;
            if ((pd = rtElfData(e, par, pin, avail)) != NULL) {
                memcpy(fx->word, pd, (size_t)avail);
            }
        }
        p->fxCount++;
    }
}

static int readEffects(void) {
    RtElf* e = rtElfLoad("sound/data/data_sndSystem.elf.zst");
    const RtSym* t;
    uint64_t o;
    if (e == NULL || (t = rtElfSym(e, "#h49796bda5e90cb15")) == NULL) {
        rtElfFree(e);
        return 0;
    }
    for (o = t->value; o + 24 <= t->value + t->size; o += 24) {
        const char* name = strTarget(e, t->sec, o);
        const RtSym* es = symTarget(e, t->sec, o + 8);
        /* (a preset with nothing in its list is no effect at all: its rooms stay dry) */
        int p;
        if (es == NULL || es->size == 0 || name[0] == '\0' || !ascii(name) || rvDataPresetNamed(name) >= 0) {
            continue;
        }
        if ((p = addPreset(name)) < 0) {
            break;
        }
        readPresetFx(e, t, o, &sPresets[p]);
    }
    readDefines(e);
    rtElfFree(e);
    return sPresetCount > 0;
}

float rsDefine(const char* name, float fallback) {
    const int i = defineIndex(name);
    return i < 0 ? rsDefineKey(name, fallback) : sDefineHave[i] ? sDefine[i] : fallback;
}

float rsDefineKey(const char* key, float fallback) {
    int i;
    for (i = 0; key != NULL && i < DEFINES; i++) {
        if (strcmp(kDefines[i], key) == 0) {
            return sDefineHave[i] && __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) == 1 ? sDefine[i] : fallback;
        }
    }
    for (i = 0; key != NULL && __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) == 1 && i < sAllDefineCount; i++) {
        if (rtNameEq(key, sAllDefines[i].name)) {
            return sAllDefines[i].value;
        }
    }
    return fallback;
}

int rvDataPresetNamed(const char* name) {
    int i;
    for (i = 0; name != NULL && i < sPresetCount; i++) {
        if (strcmp(sPresets[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static int ascii(const char* s) {
    for (; *s != '\0'; s++) {
        if ((unsigned char)*s >= 0x80) {
            return 0;
        }
    }
    return 1;
}

static void readRooms(void) {
    RtElf* e = rtElfLoad("sound/data/#h07d5f4a9c3d125df.elf.zst");
    const RtSym* t;
    uint64_t o;
    if (e == NULL) {
        return;
    }
    if ((t = rtElfSym(e, "#h2e6a8bd9671199b8")) != NULL) {
        for (o = t->value; o + 0x120 <= t->value + t->size; o += 0x120) {
            const char* room = strTarget(e, t->sec, o);
            const int preset = rvDataPresetNamed(strTarget(e, t->sec, o + 0x38));
            int i;
            if (room[0] == '\0' || preset < 0 || !ascii(room)) {
                continue;
            }
            for (i = 0; i < sRoomCount && strcmp(sRooms[i].room, room) != 0; i++) {
            }
            if (i < sRoomCount) { /* (twice: the earlier preset) */
                sRooms[i].preset = preset < sRooms[i].preset ? preset : sRooms[i].preset;
                continue;
            }
            sRooms = (Room*)grow(sRooms, &sRoomCap, sRoomCount + 1, sizeof(Room));
            if (sRooms == NULL) {
                break;
            }
            sRooms[sRoomCount].room = dupStr(room);
            sRooms[sRoomCount++].preset = preset;
        }
    }
    rtElfFree(e);
}

/* voice names that play a sound filed under another name: a voice's (name +0x08, sound +0x38) where they differ,
   and a list voice's (s_seqVoiceData: its name at +0x20, the body's) first member that isn't a rumble (VIB_) or a
   force-feedback signal (FF_), its sound. A plain voice wins over a list of the same name; the first file's wins. */
typedef struct Alias {
    char* name;
    char* sound;
    int rank; /* (0 a voice, 1 a list; then the order read) */
} Alias;

static Alias* sAliases; /* (sorted by name once read) */
static int sAliasCount, sAliasCap;

static void addAlias(const char* name, const char* sound, int list) {
    if (name[0] == '\0' || sound[0] == '\0' || strcmp(name, sound) == 0 || !ascii(name) || !ascii(sound) ||
        strlen(name) > 200 || strlen(sound) > 200) {
        return;
    }
    sAliases = (Alias*)grow(sAliases, &sAliasCap, sAliasCount + 1, sizeof(Alias));
    if (sAliases == NULL) {
        sAliasCount = sAliasCap = 0;
        return;
    }
    sAliases[sAliasCount].name = dupStr(name);
    sAliases[sAliasCount].sound = dupStr(sound);
    sAliases[sAliasCount].rank = (list ? 1 << 30 : 0) + sAliasCount;
    sAliasCount++;
}

/* a list voice's: its first member's sound */
static void listAlias(const RtElf* e, const char* name, const RtSym* list, uint64_t into) {
    uint64_t r;
    for (r = list->value + into; r + 0x200 <= list->value + list->size; r += 0x200) {
        const char* member = strTarget(e, list->sec, r + 8);
        const char* sound = strTarget(e, list->sec, r + 0x38);
        if (member[0] == '\0' || sound[0] == '\0' || strncmp(member, "VIB_", 4) == 0 ||
            strncmp(member, "FF_", 3) == 0) {
            continue;
        }
        addAlias(name, sound, 1);
        return;
    }
}

static int aliasCmp(const void* a, const void* b) {
    const Alias *x = (const Alias*)a, *y = (const Alias*)b;
    const int c = strcmp(x->name, y->name);
    return c != 0 ? c : (x->rank > y->rank) - (x->rank < y->rank);
}

/* sorted by name, one per name (the best ranked) */
static void settleAliases(void) {
    int i, j;
    qsort(sAliases, (size_t)sAliasCount, sizeof(Alias), aliasCmp);
    for (i = 0, j = 0; i < sAliasCount; i++) {
        if (j > 0 && strcmp(sAliases[j - 1].name, sAliases[i].name) == 0) {
            free(sAliases[i].name);
            free(sAliases[i].sound);
            continue;
        }
        sAliases[j++] = sAliases[i];
    }
    sAliasCount = j;
}

/* each sound's own sends to the room effect's two aux buses (the voices that play it: +0x13c aux A, +0x140 aux B).
   A voice that leaves a bus to its slot (the remake's -10000) or voices that disagree leave that bus unsettled (-1):
   remake_reverb_pc.c keeps its own share for it */
typedef struct SoundSend {
    char* sound;
    float a, b;
} SoundSend;

static SoundSend* sVoiceAux; /* (sorted by sound once read) */
static int sVoiceAuxCount, sVoiceAuxCap;

static void addSend(const char* sound, float a, float b) {
    if (sound[0] == '\0' || !ascii(sound) || strlen(sound) > 200) {
        return;
    }
    sVoiceAux = (SoundSend*)grow(sVoiceAux, &sVoiceAuxCap, sVoiceAuxCount + 1, sizeof(SoundSend));
    if (sVoiceAux == NULL) {
        sVoiceAuxCount = sVoiceAuxCap = 0;
        return;
    }
    sVoiceAux[sVoiceAuxCount].sound = dupStr(sound);
    sVoiceAux[sVoiceAuxCount].a = a;
    sVoiceAux[sVoiceAuxCount].b = b;
    sVoiceAuxCount++;
}

/* a voice row's send: its value, or -1 when it leaves it to its slot (any negative: the remake's -10000) */
static float sendOf(const uint8_t* p) {
    float f;
    memcpy(&f, p, 4);
    return f >= 0.f && f <= 4.f ? six(f) : -1.f;
}

static int voiceAuxCmp(const void* a, const void* b) {
    return strcmp(((const SoundSend*)a)->sound, ((const SoundSend*)b)->sound);
}

/* sorted, one per sound: a bus the voices disagree on is unsettled */
static void voiceAuxSettle(void) {
    int i, j;
    qsort(sVoiceAux, (size_t)sVoiceAuxCount, sizeof(SoundSend), voiceAuxCmp);
    for (i = 0, j = 0; i < sVoiceAuxCount; i++) {
        if (j > 0 && strcmp(sVoiceAux[j - 1].sound, sVoiceAux[i].sound) == 0) {
            if (sVoiceAux[j - 1].a != sVoiceAux[i].a) {
                sVoiceAux[j - 1].a = -1.f;
            }
            if (sVoiceAux[j - 1].b != sVoiceAux[i].b) {
                sVoiceAux[j - 1].b = -1.f;
            }
            free(sVoiceAux[i].sound);
            continue;
        }
        sVoiceAux[j++] = sVoiceAux[i];
    }
    sVoiceAuxCount = j;
}

void rsSoundSends(const char* sound, float* sendA, float* sendB) {
    SoundSend key;
    const SoundSend* r;
    *sendA = *sendB = -1.f;
    if (sound == NULL || __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return;
    }
    key.sound = (char*)sound;
    r = (const SoundSend*)bsearch(&key, sVoiceAux, (size_t)sVoiceAuxCount, sizeof(SoundSend), voiceAuxCmp);
    if (r != NULL) {
        *sendA = r->a;
        *sendB = r->b;
    }
}

/* each voice's pitch in octaves (its own, +0xa4; a random part between two bounds drawn each time it plays, +0xdc
   and +0xe0), with its sequence's added when it plays in one. A name can be a voice of its own, a sequence (then what
   its first member plays at, the one whose sound rsVoiceSound gives) or only a member of sequences: the first of
   these it is counts. Its filters likewise: the low-pass amount (+0x12c, a sequence's added), and one of two others by
   the type at +0x130 (2 a high-pass, 3 a wide band-pass), their amount at +0x134 (a sequence's added, its
   type over the member's). What its rows of that kind disagree on, or leave to their slot (the remake's -10000), is 0 */
typedef struct VoicePitch {
    char* name;
    int rank; /* 0 its own, 1 a sequence, 2 a member */
    float v[6]; /* base, low, high; low-pass, high-pass, band-pass */
    int split;  /* (while settling) a bit per value its rows disagree on */
} VoicePitch;

static VoicePitch* sPitch; /* (sorted by name once read) */
static int sPitchCount, sPitchCap;

static float octaves(const uint8_t* p) {
    float f = 0.f;
    if (p != NULL) {
        memcpy(&f, p, 4);
    }
    return f > -8.f && f < 8.f ? six(f) : 0.f;
}

static void addPitch(const char* name, int rank, const float v[6]) {
    VoicePitch* p;
    if (name[0] == '\0' || !ascii(name) || strlen(name) > 200) {
        return;
    }
    sPitch = (VoicePitch*)grow(sPitch, &sPitchCap, sPitchCount + 1, sizeof(VoicePitch));
    if (sPitch == NULL) {
        sPitchCount = sPitchCap = 0;
        return;
    }
    p = &sPitch[sPitchCount++];
    memset(p, 0, sizeof(*p));
    p->name = dupStr(name);
    p->rank = rank;
    memcpy(p->v, v, sizeof(p->v));
}

/* the voice row at r's pitch, on top of its sequence's (over, NULL none) */
static void rowPitch(const RtElf* e, int sec, uint64_t r, const float* over, float out[8]) {
    static const int kAt[3] = {0xa4, 0xdc, 0xe0};
    int i;
    for (i = 0; i < 3; i++) {
        out[i] = octaves(at(e, sec, r + (uint64_t)kAt[i], 4)) + (over != NULL ? over[i] : 0.f);
    }
    {
        const uint8_t* kind = at(e, sec, r + 0x130, 4);
        /* (the kind a sequence has set stands over its member's; -10000 unset. The amounts add) */
        const float type = over != NULL && over[6] >= 0.f ? over[6]
                           : kind != NULL                  ? (float)(int32_t)wordInt(kind)
                                                           : -1.f;
        const float muffle = octaves(at(e, sec, r + 0x12c, 4)), own = octaves(at(e, sec, r + 0x134, 4));
        float band = (own > 0.f ? own : 0.f) + (over != NULL ? over[7] : 0.f);
        band = band > 1.f ? 1.f : band;
        out[3] = (muffle > 0.f ? muffle : 0.f) + (over != NULL ? over[3] : 0.f);
        out[3] = out[3] > 1.f ? 1.f : out[3];
        out[4] = type == 2.f ? band : 0.f;
        out[5] = type == 3.f ? band : 0.f;
        out[6] = type;
        out[7] = band;
    }
}

static int pitchCmp(const void* a, const void* b) {
    const VoicePitch *x = (const VoicePitch*)a, *y = (const VoicePitch*)b;
    const int c = strcmp(x->name, y->name);
    return c != 0 ? c : x->rank - y->rank;
}

static int pitchKeyCmp(const void* key, const void* row) {
    return strcmp((const char*)key, ((const VoicePitch*)row)->name);
}

static void pitchSettle(void) {
    int i, j, k, n;
    qsort(sPitch, (size_t)sPitchCount, sizeof(VoicePitch), pitchCmp);
    for (i = 0, j = 0; i < sPitchCount; i++) {
        VoicePitch* last = j > 0 ? &sPitch[j - 1] : NULL;
        if (last != NULL && strcmp(last->name, sPitch[i].name) == 0) {
            for (k = 0; k < 6 && sPitch[i].rank == last->rank; k++) {
                last->split |= sPitch[i].v[k] != last->v[k] ? 1 << k : 0;
            }
            free(sPitch[i].name);
            continue;
        }
        sPitch[j++] = sPitch[i];
    }
    for (i = 0, n = 0; i < j; i++) {
        VoicePitch* p = &sPitch[i];
        if (p->split & 1) {
            p->v[0] = 0.f;
        }
        if ((p->split & 6) || p->v[1] > p->v[2]) {
            p->v[1] = p->v[2] = 0.f;
        }
        for (k = 3; k < 6; k++) {
            p->v[k] = (p->split & 1 << k) ? 0.f : p->v[k];
        }
        p->split = 0;
        for (k = 0; k < 6 && p->v[k] == 0.f; k++) {
        }
        if (k == 6) {
            free(p->name); /* (as its wave is: nothing to keep) */
            continue;
        }
        sPitch[n++] = *p;
    }
    sPitchCount = n;
}

int rsVoiceOf(const char* name, RsVoice* out) {
    const VoicePitch* p;
    memset(out, 0, sizeof(*out));
    if (name == NULL || sPitchCount == 0 || __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return 0;
    }
    p = (const VoicePitch*)bsearch(name, sPitch, (size_t)sPitchCount, sizeof(VoicePitch), pitchKeyCmp);
    if (p == NULL) {
        return 0;
    }
    out->base = p->v[0];
    out->low = p->v[1];
    out->high = p->v[2];
    out->muffle = p->v[3];
    out->highPass = p->v[4];
    out->bandPass = p->v[5];
    return 1;
}

/* a sequence's row at r (its own voice row 0x18 in) and its members' */
static void listPitch(const RtElf* e, int sec, uint64_t r, const RtSym* list, uint64_t into) {
    float own[8], v[8];
    uint64_t m;
    int first = 1;
    rowPitch(e, sec, r + 0x18, NULL, own);
    for (m = list->value + into; m + 0x200 <= list->value + list->size; m += 0x200) {
        const char* member = strTarget(e, list->sec, m + 8);
        if (member[0] == '\0' || strTarget(e, list->sec, m + 0x38)[0] == '\0' || strncmp(member, "VIB_", 4) == 0 ||
            strncmp(member, "FF_", 3) == 0) {
            continue;
        }
        rowPitch(e, list->sec, m, own, v);
        addPitch(member, 2, v);
        if (first) {
            addPitch(strTarget(e, sec, r + 0x18 + 8), 1, v);
        }
        first = 0;
    }
}

/* the music files' environment flags (rsMusicEnvFlags), from the music voice file's voices */
typedef struct MusicEnv {
    char* file;
    unsigned flags;
} MusicEnv;

static MusicEnv* sMusicEnv;
static int sMusicEnvCount, sMusicEnvCap;

static void addMusicEnv(const char* file, unsigned flags) {
    sMusicEnv = (MusicEnv*)grow(sMusicEnv, &sMusicEnvCap, sMusicEnvCount + 1, sizeof(MusicEnv));
    if (sMusicEnv == NULL) {
        sMusicEnvCount = sMusicEnvCap = 0;
        return;
    }
    sMusicEnv[sMusicEnvCount].file = dupStr(file);
    sMusicEnv[sMusicEnvCount++].flags = flags;
}

int rsTablesReady(void) {
    return __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) == 1;
}

unsigned rsMusicEnvFlags(const char* file) {
    int i;
    if (file == NULL || __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return 0;
    }
    for (i = 0; i < sMusicEnvCount; i++) {
        if (strcasecmp(sMusicEnv[i].file, file) == 0) {
            return sMusicEnv[i].flags;
        }
    }
    return 0;
}

/* every music voice (s_voiceData rows: slot +0x18, file +0x38, option 12 at +0x1e0) by the file it plays: bit 0 when
   every one of its voices outside the special music slot opts in to the silences, bit 1 when any is outside it
   (the pause lowers every music voice but the special slot's), bit 2 when one plays through the music slot itself
   (the slot the paper modes turn down) */
static void readMusicEnv(const RtElf* e, const RtSym* t) {
    uint64_t r;
    int i;
    for (r = t->value; r + 0x200 <= t->value + t->size; r += 0x200) {
        const char* file = strTarget(e, t->sec, r + 0x38);
        const int special = rtNameEq("#h9e5cc6b5301ad761", strTarget(e, t->sec, r + 0x18));
        const uint8_t* op = at(e, t->sec, r + 0x1e0, 4);
        const int opt = op != NULL && (int32_t)rd32(op) > 0;
        const unsigned slot = rtNameEq("#h15ce5b19b08f6dd1", strTarget(e, t->sec, r + 0x18)) ? 4u : 0u;
        if (file[0] == '\0' || !ascii(file) || special) {
            continue;
        }
        for (i = 0; i < sMusicEnvCount && strcmp(sMusicEnv[i].file, file) != 0; i++) {
        }
        if (i == sMusicEnvCount) {
            addMusicEnv(file, (opt ? 1u : 0u) | 2u | slot);
        } else {
            sMusicEnv[i].flags = (sMusicEnv[i].flags & (opt ? ~0u : ~1u)) | slot;
        }
    }
}

/* ---- The voices and sequences whole, with their groups, events and zones (remake_sound_play.h) ---- */

/* a voice row's fields as remake_sound_play.h lists them: their places in the row; kInt the ones kept as ints */
static const short kRowAt[RSF_COUNT] = {
    [RSF_VOLUME] = 0x50,       [RSF_FIELD] = 0x54,         [RSF_BATTLE] = 0x58,      [RSF_SCALE] = 0x138,
    [RSF_RVOL_LO] = 0xd4,      [RSF_RVOL_HI] = 0xd8,       [RSF_PITCH] = 0xa4,       [RSF_RPITCH_LO] = 0xdc,
    [RSF_RPITCH_HI] = 0xe0,    [RSF_PAN] = 0xa8,           [RSF_RPAN_LO] = 0xe4,     [RSF_RPAN_HI] = 0xe8,
    [RSF_DELAY] = 0xb0,        [RSF_RDELAY_LO] = 0xf4,     [RSF_RDELAY_HI] = 0xf8,   [RSF_SWVOL] = 0xfc,
    [RSF_SWVOL + 1] = 0x100,   [RSF_SWVOL + 2] = 0x104,    [RSF_SWVOL + 3] = 0x108,  [RSF_SWPITCH] = 0x10c,
    [RSF_SWPITCH + 1] = 0x110, [RSF_SWPITCH + 2] = 0x114,  [RSF_SWPITCH + 3] = 0x118, [RSF_LOWPASS] = 0x12c,
    [RSF_FILTER] = 0x130,      [RSF_FILTER_AMOUNT] = 0x134, [RSF_SEND_A] = 0x13c,    [RSF_SEND_B] = 0x140,
    [RSF_START] = 0xb4,        [RSF_RSTART] = 0xb8,        [RSF_LONGEST] = 0xbc,     [RSF_ATTACK] = 0xc0,
    [RSF_HOLD] = 0xc4,         [RSF_DECAY] = 0xc8,         [RSF_SUSTAIN] = 0xcc,     [RSF_RELEASE] = 0xd0,
    [RSF_LOOKUP] = 0x98,       [RSF_REPEAT] = 0x44,        [RSF_SILENT] = 0x48,      [RSF_LOOP] = 0x4c,
    [RSF_LIMIT] = 0x6c,        [RSF_PRIORITY] = 0x7c,      [RSF_KEEP_OLDEST] = 0x80, [RSF_SOFT_END] = 0x84,
    [RSF_THIN_MS] = 0x88,      [RSF_THIN_RANGE] = 0x8c,    [RSF_THIN_VOLUME] = 0x90, [RSF_THIN_LOWPASS] = 0x94,
    [RSF_ENV_OPTION] = 0x1e0,
};

static int rowInt(int f) {
    return f == RSF_FILTER || f == RSF_LOOKUP || f == RSF_REPEAT || f == RSF_SILENT || f == RSF_LOOP || f == RSF_LIMIT ||
           f == RSF_PRIORITY || f == RSF_KEEP_OLDEST || f == RSF_SOFT_END || f == RSF_ENV_OPTION;
}

/* the voice row at (sec, r): 1 read. A value outside any sane range is left to the row it names, as an unset one */
static int rowFields(const RtElf* e, int sec, uint64_t r, float f[RSF_COUNT]) {
    const uint8_t* p = at(e, sec, r, 0x200);
    int i;
    if (p == NULL) {
        return 0;
    }
    for (i = 0; i < RSF_COUNT; i++) {
        if (rowInt(i)) {
            int32_t v;
            memcpy(&v, p + kRowAt[i], 4);
            f[i] = v > -10000 && v < 1000000 ? (float)v : RSP_UNSET;
        } else {
            float v;
            memcpy(&v, p + kRowAt[i], 4);
            f[i] = v > -9999.f && v < 1e7f ? v : RSP_UNSET;
        }
    }
    return 1;
}

static void readRow(const RtElf* e, int sec, uint64_t r, int type) {
    float f[RSF_COUNT];
    const char *name = strTarget(e, sec, r + 8), *snd = strTarget(e, sec, r + 0x38);
    if (name[0] != '\0' && ascii(name) && ascii(snd) && strlen(name) < 200 && strlen(snd) < 200 &&
        rowFields(e, sec, r, f)) {
        rspAddTop(type, name, snd, strTarget(e, sec, r + 0x18), strTarget(e, sec, r + 0x180), f);
    }
}

/* a sequence (its row's start at r) and its members */
static void readSequence(const RtElf* e, int sec, uint64_t r, const RtSym* list, uint64_t into) {
    const uint8_t *type = at(e, sec, r + 0x14, 4), *count = at(e, sec, r + 0x220, 4);
    const uint32_t n = count != NULL ? rd32(count) : 0;
    const char* name = strTarget(e, sec, r + 0x18 + 8);
    const int ours = type != NULL && n < 256 && rd32(type) != 9; /* (9: the music's stems, readMusic's) */
    uint32_t i;
    if (!ours || name[0] == '\0' || !ascii(name) || strlen(name) >= 200) {
        return;
    }
    readRow(e, sec, r + 0x18, (int)rd32(type));
    for (i = 0; i < n; i++) {
        const uint64_t m = list->value + into + (uint64_t)i * 0x200;
        const char* snd = strTarget(e, list->sec, m + 0x38);
        float f[RSF_COUNT];
        if (snd[0] != '\0' && ascii(snd) && strlen(snd) < 200 && rowFields(e, list->sec, m, f)) {
            rspAddMember(snd, strTarget(e, list->sec, m + 0x18), strTarget(e, list->sec, m + 0x180), f);
        }
    }
}

/* the groups (their file's 0x68-byte rows: name, parent +0x08, most voices +0x10, volume +0x14, low-pass +0x18, action
   sets +0x48) and what a sound's triggers do to them (the ducking file's triggers, actions and sets) */
static void readGroups(void) {
    RtElf* e = rtElfLoad("sound/data/#hf31423c189fb3f3d.elf.zst");
    const RtSym* t = e != NULL ? rtElfSymSuffix(e, "10s_slotDataE") : NULL;
    uint64_t o;
    int k;
    for (o = t != NULL ? t->value : 0; t != NULL && o + 0x68 <= t->value + t->size; o += 0x68) {
        const uint8_t* p = at(e, t->sec, o, 0x68);
        const char* sets[4];
        float volume, low;
        for (k = 0; k < 4; k++) {
            sets[k] = strTarget(e, t->sec, o + 0x48 + (uint64_t)k * 8);
        }
        if (p == NULL) {
            break;
        }
        memcpy(&volume, p + 0x14, 4);
        memcpy(&low, p + 0x18, 4);
        rspAddGroup(strTarget(e, t->sec, o), strTarget(e, t->sec, o + 8), (int)rd32(p + 0x10),
                    volume >= 0.f && volume <= 4.f ? volume : 1.f, low > 0.f && low <= 1.f ? low : 0.f, sets);
    }
    rtElfFree(e);
    if ((e = rtElfLoad("sound/data/#hbe572fc5e8b86d77.elf.zst")) == NULL) {
        return;
    }
    if ((t = rtElfSym(e, "#h04e7c1a7555e9588")) != NULL) { /* (actions: volume +0x30, low-pass +0x40) */
        for (o = t->value; o + 0x80 <= t->value + t->size; o += 0x80) {
            const uint8_t* p = at(e, t->sec, o, 0x80);
            float v[4];
            if (p == NULL) {
                break;
            }
            memcpy(&v[0], p + 0x38, 4);
            memcpy(&v[1], p + 0x3c, 4);
            memcpy(&v[2], p + 0x48, 4);
            memcpy(&v[3], p + 0x4c, 4);
            /* (values out of their range: that part of it does nothing) */
            rspAddAction(strTarget(e, t->sec, o), rd32(p + 0x30) == 1 && v[0] >= 0.f && v[0] <= 4.f && v[1] >= 0.f, v[0],
                         v[1], rd32(p + 0x40) == 1 && v[2] >= 0.f && v[2] <= 1.f && v[3] >= 0.f, v[2], v[3]);
        }
    }
    if ((t = rtElfSym(e, "#hac70b1d6b4eb03af")) != NULL) { /* (triggers) */
        for (o = t->value; o + 0xc8 <= t->value + t->size; o += 0xc8) {
            const uint8_t* p = at(e, t->sec, o, 0xc8);
            float ms;
            if (p == NULL) {
                break;
            }
            /* (by where Mario stands, +0x2c, +0x50 and +0x70: no sound fires those) */
            if (rd32(p + 0x2c) != 0 || rd32(p + 0x50) != 0 || rd32(p + 0x70) != 0) {
                continue;
            }
            memcpy(&ms, p + 0x24, 4);
            rspAddTrigger(strTarget(e, t->sec, o), rd32(p + 0x28) == 1, rd32(p + 0x20) == 1 && ms > 0.f ? ms : 0.f,
                          strTarget(e, t->sec, o + 0x98));
        }
    }
    for (k = 0; k < 2; k++) { /* (their sets: 0xa8 with names from +0x08; 0xb0 with names from +0x10) */
        const uint64_t size = k ? 0xb0 : 0xa8, from = k ? 0x10 : 0x08;
        if ((t = rtElfSym(e, k ? "#h53de29cfa4ea7997" : "#h0380ae2cd203bb02")) == NULL) {
            continue;
        }
        for (o = t->value; o + size <= t->value + t->size; o += size) {
            const char* names[10];
            int i;
            for (i = 0; i < 10; i++) {
                names[i] = strTarget(e, t->sec, o + from + (uint64_t)i * 0x10);
            }
            (k ? rspAddActionSet : rspAddTriggerSet)(strTarget(e, t->sec, o), names, 10);
        }
    }
    rtElfFree(e);
}

/* the zones that change a room's music (the room file's sets, 0x18-byte rows: name, zones, count; a zone 0x3b0). A bad
   zone is left out */
static void readZones(void) {
    RtElf* e = rtElfLoad("sound/data/#h07d5f4a9c3d125df.elf.zst");
    const RtSym* t = e != NULL ? rtElfSymSuffix(e, "12s_envBgmDataE") : NULL;
    uint64_t o;
    for (o = t != NULL ? t->value : 0; t != NULL && o + 0x18 <= t->value + t->size; o += 0x18) {
        const RtSym v = sectionView(t->sec);
        uint64_t into = 0;
        const RtSym* z = rtElfPtr(e, &v, o + 8, &into);
        const uint8_t* cnt = at(e, t->sec, o + 16, 4);
        const uint32_t n = cnt != NULL ? rd32(cnt) : 0;
        const char* set = strTarget(e, t->sec, o);
        uint32_t i;
        if (set[0] == '\0' || !ascii(set) || z == NULL || n > 64) {
            continue;
        }
        rspAddZoneSet(set);
        for (i = 0; i < n; i++) {
            const uint64_t zo = z->value + into + (uint64_t)i * 0x3b0;
            const uint8_t* p = at(e, z->sec, zo, 0x3b0);
            const char* name = strTarget(e, z->sec, zo);
            RspPlace place[RSP_PLACES];
            float fade, level;
            int k, c, good = 1, places = 0;
            if (p == NULL || name[0] == '\0' || !ascii(name)) {
                continue;
            }
            memcpy(&fade, p + 0x1c, 4);
            memcpy(&level, p + 0x20, 4);
            good = fade >= 0.f && fade <= 10000.f && level >= 0.f && level <= 2.f;
            for (k = 0; k < RSP_PLACES; k++) {
                const uint8_t* q = p + 0x30 + k * 0x1c;
                RspPlace* pl = &place[places];
                pl->shape = (int)rd32(q);
                if (pl->shape == 0) {
                    continue;
                }
                memcpy(pl->a, q + 4, 12);
                memcpy(pl->b, q + 16, 12);
                good &= pl->shape >= 1 && pl->shape <= 5;
                for (c = 0; c < 3; c++) {
                    good &= fabsf(pl->a[c]) < 1e6f && fabsf(pl->b[c]) < 1e6f;
                }
                places++;
            }
            if (good) {
                rspAddZone(name, (int)rd32(p + 0x10), fade, level, rd32(p + 0x24), rd32(p + 0x28), place, places);
            } else {
                printf("[remake sound] a music zone of %s left out: its values can't be right\n", set);
            }
        }
    }
    rtElfFree(e);
}

static void readVoices(const char* tag) {
    char rel[96];
    RtElf* e;
    int i;
    snprintf(rel, sizeof(rel), "sound/data/voice/data_sound_%s.elf.zst", tag);
    if ((e = rtElfLoad(rel)) == NULL) {
        return;
    }
    /* the list voices (0x228-byte rows: a voice row at +0x18, the list at +0x218) */
    for (i = 0; i < rtElfSymCount(e); i++) {
        const RtSym* y = rtElfSymAt(e, i);
        uint64_t r;
        if (!defined(y) || strstr(y->name, "seqVoiceData") == NULL || strstr(y->name, "List") != NULL ||
            y->size % 0x228 != 0) {
            continue;
        }
        for (r = y->value; r + 0x228 <= y->value + y->size; r += 0x228) {
            const RtSym* list = symTarget(e, y->sec, r + 0x218);
            if (list != NULL) {
                uint64_t into = 0;
                const RtSym v = sectionView(y->sec);
                if (rtElfPtr(e, &v, r + 0x218, &into) == list) {
                    listAlias(e, strTarget(e, y->sec, r + 0x18 + 8), list, into);
                    listPitch(e, y->sec, r, list, into);
                    readSequence(e, y->sec, r, list, into);
                }
            }
        }
    }
    /* the plain voices (0x200-byte rows), after the lists so a plain voice of the same name wins (rank) */
    for (i = 0; i < rtElfSymCount(e); i++) {
        const RtSym* y = rtElfSymAt(e, i);
        uint64_t r;
        if (!defined(y) || strstr(y->name, "s_voiceData") == NULL || strstr(y->name, "List") != NULL ||
            strstr(y->name, "seqVoice") != NULL || y->size == 0 || y->size % 0x200 != 0) {
            continue;
        }
        for (r = y->value; r + 0x200 <= y->value + y->size; r += 0x200) {
            const uint8_t* sp = at(e, y->sec, r + 0x13c, 8);
            if (strstr(y->name, "11s_voiceDataE") != NULL) { /* (not a sequence's own list: listPitch) */
                float v[8];
                rowPitch(e, y->sec, r, NULL, v);
                addPitch(strTarget(e, y->sec, r + 8), 0, v);
                readRow(e, y->sec, r, RSP_VOICE);
            }
            addAlias(strTarget(e, y->sec, r + 8), strTarget(e, y->sec, r + 0x38), 0);
            if (sp != NULL) {
                addSend(strTarget(e, y->sec, r + 0x38), sendOf(sp), sendOf(sp + 4));
            }
        }
    }
    rtElfFree(e);
}

/* ---- The music's tables (remake_music_pc.c) ----
 *
 * - Stems: the music voice file's group lists. A group is music the remake starts as several Opus
 *   streams at once, in step, each member (its name at +0x08) at its own volume (f32 at +0x50). A group named after
 *   one of its members is that member whenever the game asks for it: the others play with it, each at its volume
 *   over that member's. Intro members are left out (music_pc.c lays a battle's intro over its music itself).
 * - Volumes: each piece's own volume (the music voice file's voices: the voice named after its file and playing
 *   it, f32 at +0x50; a group named after a member gives that member its group volume), over 0.24, the one most of
 *   the remake's music has.
 * - Ducking: the ducking file's rules. A piece of music names an action set (its voice's +0x190): its duck (an
 *   action whose volume, +0x38, is under 1; actions with +0x30 = 1 set a volume) and its way back (one at 1 or more).
 *   A sound names a trigger set (its voice's +0x180) whose triggers (+0x98) fire actions: while one plays that fires
 *   a piece's duck, the piece ducks. */

typedef struct Stem {
    char* file;
    char* member;
    float volume;
} Stem;

typedef struct Volume {
    char* file;
    float volume;
} Volume;

typedef struct DuckMusic {
    char* file;
    int kind;
    float volume, fadeMs, backMs;
} DuckMusic;

typedef struct DuckSound {
    char* sound;
    unsigned kinds;
} DuckSound;

static Stem* sStems;
static int sStemCount, sStemCap;
static Volume* sVolumes;
static int sVolumeCount, sVolumeCap;
static DuckMusic* sDuckMusic;
static int sDuckMusicCount, sDuckMusicCap;
static DuckSound* sDuckSounds;
static int sDuckSoundCount, sDuckSoundCap;
static int sDuckKinds = 1;

#define MUSIC_REF 0.24f /* (the volume most of the remake's music has) */
#define DUCK_KINDS_MAX 32

/* a half word as the remake's tables print it: a float when its exponent is in range, else an int */
static float halfValue(uint32_t x) {
    float f;
    memcpy(&f, &x, 4);
    if (x != 0 && (x & 0x7fffffffu) > 0x3a000000u && (x & 0x7fffffffu) < 0x4b000000u) {
        return six(f);
    }
    return (float)(int32_t)x;
}

static float roundTo(float v, const char* fmt) {
    char b[32];
    snprintf(b, sizeof(b), fmt, v);
    return (float)strtod(b, NULL);
}

static void addStem(const char* file, const char* member, float volume) {
    Stem* next = (Stem*)grow(sStems, &sStemCap, sStemCount + 1, sizeof(Stem));
    if (next != NULL) {
        sStems = next;
        sStems[sStemCount].file = dupStr(file);
        sStems[sStemCount].member = dupStr(member);
        sStems[sStemCount++].volume = volume;
    }
}

static void addVolume(const char* file, float volume) {
    Volume* next = (Volume*)grow(sVolumes, &sVolumeCap, sVolumeCount + 1, sizeof(Volume));
    if (next != NULL) {
        sVolumes = next;
        sVolumes[sVolumeCount].file = dupStr(file);
        sVolumes[sVolumeCount++].volume = volume;
    }
}

static void addDuckMusic(const char* file, int kind, float volume, float fadeMs, float backMs) {
    DuckMusic* next = (DuckMusic*)grow(sDuckMusic, &sDuckMusicCap, sDuckMusicCount + 1, sizeof(DuckMusic));
    if (next != NULL) {
        sDuckMusic = next;
        sDuckMusic[sDuckMusicCount].file = dupStr(file);
        sDuckMusic[sDuckMusicCount].kind = kind;
        sDuckMusic[sDuckMusicCount].volume = volume;
        sDuckMusic[sDuckMusicCount].fadeMs = fadeMs;
        sDuckMusic[sDuckMusicCount++].backMs = backMs;
    }
}

static void addDuckSound(const char* sound, unsigned kinds) {
    int i;
    DuckSound* next;
    for (i = 0; i < sDuckSoundCount; i++) {
        if (strcmp(sDuckSounds[i].sound, sound) == 0) {
            sDuckSounds[i].kinds |= kinds;
            return;
        }
    }
    next = (DuckSound*)grow(sDuckSounds, &sDuckSoundCap, sDuckSoundCount + 1, sizeof(DuckSound));
    if (next != NULL) {
        sDuckSounds = next;
        sDuckSounds[sDuckSoundCount].sound = dupStr(sound);
        sDuckSounds[sDuckSoundCount++].kinds = kinds;
    }
}

static int isIntro(const char* name) {
    char low[128];
    size_t i, n = strlen(name);
    if (n >= sizeof(low)) {
        return 0;
    }
    for (i = 0; i <= n; i++) {
        low[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] - 'A' + 'a' : name[i]);
    }
    return (n >= 6 && strcmp(low + n - 6, "_intro") == 0) || strstr(low, "_intro_") != NULL;
}

static FILE* openRel(const char* rel, void* user) {
    (void)user;
    return openRemake(rel);
}

/* the piece of music a voice plays: its stream sound's file in the archive ("stream/<X>_opus.opus" -> X; the
   voice's own name's sound when the archive has no sound by the stream sound's name); "" none */
static void streamOf(NxSar* sar, const char* sound, const char* name, char* out, size_t size) {
    int index = sar != NULL ? portNxSarFind(sar, sound) : -1;
    const char* path;
    size_t n;
    out[0] = '\0';
    if (index < 0 && sar != NULL) {
        index = portNxSarFind(sar, name);
    }
    path = index >= 0 ? portNxSarFilePath(sar, index) : NULL;
    if (path == NULL || strncmp(path, "stream/", 7) != 0) {
        return;
    }
    path += 7;
    n = strlen(path);
    if (n > 10 && strcmp(path + n - 10, "_opus.opus") == 0 && n - 10 < size) {
        memcpy(out, path, n - 10);
        out[n - 10] = '\0';
    }
}

/* a record of the ducking file: its name (+0), up to four strings, and for an action its volume setting */
typedef struct Named {
    const char* name;
    const char* a[4];
    float v[2]; /* (volume, fade ms) */
    int set;    /* (it sets a volume: +0x30 is 1 and +0x38 holds one) */
} Named;

/* (by name, the later one winning, as the remake's tables are read into a map) */
static const Named* namedFind(const Named* t, int n, const char* name) {
    int i;
    for (i = n - 1; i >= 0; i--) {
        if (strcmp(t[i].name, name) == 0) {
            return &t[i];
        }
    }
    return NULL;
}

static int readNamed(const RtElf* e, const char* sym, unsigned size, const unsigned* strs, int nstrs, int action,
                     Named** out) {
    const RtSym* t = rtElfSym(e, sym);
    Named* tab;
    int n = 0, k;
    uint64_t o;
    *out = NULL;
    if (t == NULL || (tab = (Named*)calloc((size_t)(t->size / size + 1), sizeof(Named))) == NULL) {
        return 0;
    }
    for (o = t->value; o + size <= t->value + t->size; o += size) {
        const uint8_t* p = at(e, t->sec, o, size);
        Named* r = &tab[n++];
        r->name = strTarget(e, t->sec, o);
        for (k = 0; k < nstrs; k++) {
            r->a[k] = strTarget(e, t->sec, o + strs[k]);
        }
        if (action && p != NULL) {
            const uint32_t v = rd32(p + 0x38), ms = rd32(p + 0x3c);
            r->set = rd32(p + 0x30) == 1 && (v != 0 || ms != 0);
            r->v[0] = halfValue(v);
            r->v[1] = halfValue(ms);
        }
    }
    *out = tab;
    return n;
}

/* the ducking rules (bgm: the music voice file): which music ducks and how, and which sounds make it */
static void readDucking(const RtElf* bgm, NxSar* sar) {
    static const unsigned kSetStrs[2] = {0x10, 0x20}, kTrigStrs[1] = {0x98}, kTSetStrs[4] = {0x08, 0x18, 0x28, 0x38};
    RtElf* e = rtElfLoad("sound/data/#hbe572fc5e8b86d77.elf.zst");
    Named *act = NULL, *sets = NULL, *trig = NULL, *tsets = NULL;
    int nact, nsets, ntrig, ntsets, i, k, t;
    const char* duckIds[DUCK_KINDS_MAX];
    int nduck = 0;
    const RtSym* v;
    uint64_t r;
    char file[128];
    if (e == NULL) {
        return;
    }
    nact = readNamed(e, "#h04e7c1a7555e9588", 0x80, NULL, 0, 1, &act);
    nsets = readNamed(e, "#h53de29cfa4ea7997", 0xb0, kSetStrs, 2, 0, &sets);
    ntrig = readNamed(e, "#hac70b1d6b4eb03af", 0xc8, kTrigStrs, 1, 0, &trig);
    ntsets = readNamed(e, "#h0380ae2cd203bb02", 0xa8, kTSetStrs, 4, 0, &tsets);
    /* the music (s_voiceData, in order): the voice named after its file, with an action set */
    v = rtElfSym(bgm, "#h26d53108fd8f11df");
    for (r = v != NULL ? v->value : 0; v != NULL && r + 0x200 <= v->value + v->size; r += 0x200) {
        const char* name = strTarget(bgm, v->sec, r + 8);
        const char* aset = strTarget(bgm, v->sec, r + 0x190);
        const char* members[2];
        const Named *s, *duck = NULL, *back = NULL;
        int nm = 0, id;
        if (aset[0] == 0) {
            continue;
        }
        streamOf(sar, strTarget(bgm, v->sec, r + 0x38), name, file, sizeof(file));
        if (file[0] == 0 || strcmp(name, file) != 0) {
            continue; /* (aliases: the file's own voice decides) */
        }
        if ((s = namedFind(sets, nsets, aset)) != NULL) {
            for (k = 0; k < 2; k++) {
                if (s->a[k][0] != 0) {
                    members[nm++] = s->a[k];
                }
            }
        } else {
            members[nm++] = aset;
        }
        for (k = 0; k < nm; k++) {
            const Named* a = NULL;
            int q;
            for (q = nact - 1; q >= 0 && a == NULL; q--) {
                a = act[q].set && strcmp(act[q].name, members[k]) == 0 ? &act[q] : NULL;
            }
            if (a == NULL) {
                continue;
            }
            if (duck == NULL && a->v[0] < 1.f) {
                duck = a;
            } else if (back == NULL && a->v[0] >= 1.f) {
                back = a;
            }
        }
        if (duck == NULL) {
            continue;
        }
        for (id = 0; id < nduck && strcmp(duckIds[id], duck->name) != 0; id++) {
        }
        if (id == nduck) {
            if (nduck == DUCK_KINDS_MAX) {
                continue;
            }
            duckIds[nduck++] = duck->name;
        }
        for (k = 0; k < sDuckMusicCount && strcmp(sDuckMusic[k].file, file) != 0; k++) {
        }
        if (k == sDuckMusicCount) {
            addDuckMusic(file, 0, 0.f, 0.f, 0.f);
        }
        if (k < sDuckMusicCount) {
            sDuckMusic[k].kind = id;
            sDuckMusic[k].volume = roundTo(duck->v[0], "%.3f");
            sDuckMusic[k].fadeMs = roundTo(duck->v[1], "%.1f");
            sDuckMusic[k].backMs = roundTo(back != NULL ? back->v[1] : duck->v[1], "%.1f");
        }
    }
    sDuckKinds = nduck > 0 ? nduck : 1;
    /* the sounds (every voice file but the music's): a voice's trigger set, its triggers, the duck they fire */
    for (t = 1; nduck > 0 && t < VOICE_FILES; t++) {
        char rel[96];
        RtElf* ve;
        snprintf(rel, sizeof(rel), "sound/data/voice/data_sound_%s.elf.zst", kVoiceFiles[t]);
        if ((ve = rtElfLoad(rel)) != NULL) {
            for (i = 0; i < rtElfSymCount(ve); i++) {
                const RtSym* y = rtElfSymAt(ve, i);
                if (!defined(y) || y->size == 0 || strstr(y->name, "voiceData") == NULL ||
                    strstr(y->name, "List") != NULL || strstr(y->name, "seqVoice") != NULL) {
                    continue;
                }
                for (r = y->value; r + 0x200 <= y->value + y->size; r += 0x200) {
                    const char* sound = strTarget(ve, y->sec, r + 0x38);
                    const char* tset = strTarget(ve, y->sec, r + 0x180);
                    const char* tr[4];
                    const Named* ts;
                    unsigned kinds = 0;
                    int ntr = 0, id;
                    if (strTarget(ve, y->sec, r + 8)[0] == 0 || sound[0] == 0 || tset[0] == 0) {
                        continue;
                    }
                    if ((ts = namedFind(tsets, ntsets, tset)) != NULL) {
                        for (k = 0; k < 4; k++) {
                            if (ts->a[k][0] != 0) {
                                tr[ntr++] = ts->a[k];
                            }
                        }
                    } else {
                        tr[ntr++] = tset;
                    }
                    for (k = 0; k < ntr; k++) {
                        const Named* g = namedFind(trig, ntrig, tr[k]);
                        for (id = 0; g != NULL && id < nduck; id++) {
                            if (strcmp(duckIds[id], g->a[0]) == 0) {
                                kinds |= 1u << id;
                            }
                        }
                    }
                    if (kinds != 0) {
                        addDuckSound(sound, kinds);
                    }
                }
            }
        }
        rtElfFree(ve);
    }
    free(act);
    free(sets);
    free(trig);
    free(tsets);
    rtElfFree(e);
}

/* the port's partners where the remake has no group for the file: groups named after none of their members
   (SG_..._A2) are voices the game's tracks never name, and these files are silent for bars or have no bass without
   the partner the remake gives them (heard and measured offline). Each pair runs the way its gallery group does: the
   file the game's track plays gets the group's other file. The Waltz's parts are synced by the remake's ctrl_bgm,
   not a group */
static const struct {
    const char* file;
    const char* member;
} kExtraStems[] = {
    {"#h359ecae709c16466", "#h359ecde709c1697f"},
    {"#h359ecae709c16466", "#h359ecce709c167cc"},
    {"#h359ecae709c16466", "#h359ecbe709c16619"},
    {"#h359ec9e709c162b3", "#h359ecde709c1697f"},
    {"#h359ec9e709c162b3", "#h359ecce709c167cc"},
    {"#h359ec9e709c162b3", "#h359ecbe709c16619"},
    {"#ha55c41c7734df06b", "#ha55c42c7734df21e"},
    {"#h1c884575bb707220", "#h1c884875bb707739"},
    /* (Fahr Outpost: the track plays the village's A, and its gallery group plays A with B. This row had them the other
       way round (B given A), so A, the file the game plays, played alone; tools/port/remake_music_audit.py now fails
       a pair that runs against its group) */
    {"#h852cc2e35702c15a", "#h852cc1e35702bfa7"},
};

/* the music's tables: 1 read, 0 its voice file (in sound/data/voice, named by a key) couldn't be
   opened (the names not made, or the file not there): no stems, no piece volumes, no ducking */
static int readMusic(void) {
    RtElf* e = rtElfLoad("sound/data/voice/#h638a2baca91c3f24.elf.zst");
    NxSar* sar;
    char why[128], file[128];
    int i, j, fromGroups;
    uint64_t r;
    const RtSym* t;
    if (e == NULL) {
        return 0;
    }
    sar = portNxSarOpen(openRel, NULL, why, sizeof(why));
    /* the groups (SG_), in the file's order */
    for (i = 0; i < rtElfSymCount(e); i++) {
        const RtSym* y = rtElfSymAt(e, i);
        const char* g = strstr(y->name, "voiceData_SG_");
        char group[128];
        size_t gn;
        float own = -1.f;
        if (!defined(y) || g == NULL || y->size == 0) {
            continue;
        }
        g += strlen("voiceData_SG_");
        gn = strlen(g);
        if (gn < 2 || gn >= sizeof(group)) {
            continue;
        }
        memcpy(group, g, gn - 1); /* (without the mangled name's closing E) */
        group[gn - 1] = '\0';
        for (r = y->value; r + 0x200 <= y->value + y->size; r += 0x200) {
            const uint8_t* p = at(e, y->sec, r + 0x50, 4);
            if (p != NULL && strcmp(strTarget(e, y->sec, r + 8), group) == 0) {
                own = halfValue(rd32(p));
            }
        }
        if (own < 0.f) {
            continue; /* (named after none of its members) */
        }
        if (strncmp(group, "BGM_O_", 6) != 0) {
            for (r = y->value; r + 0x200 <= y->value + y->size; r += 0x200) {
                const char* m = strTarget(e, y->sec, r + 8);
                const uint8_t* p = at(e, y->sec, r + 0x50, 4);
                if (m[0] != '\0' && p != NULL && strcmp(m, group) != 0 && !isIntro(m)) {
                    addStem(group, m, own > 0.f ? roundTo(halfValue(rd32(p)) / own, "%.3f") : 1.f);
                }
            }
        }
        /* (the member named after its group plays at the group's volume) */
        for (j = 0; j < sVolumeCount && strcmp(sVolumes[j].file, group) != 0; j++) {
        }
        if (j == sVolumeCount) {
            addVolume(group, own);
        } else {
            sVolumes[j].volume = own;
        }
    }
    fromGroups = sStemCount;
    for (i = 0; i < (int)(sizeof(kExtraStems) / sizeof(kExtraStems[0])); i++) {
        int has = 0;
        for (j = 0; j < fromGroups; j++) {
            has |= rtNameEq(kExtraStems[i].file, sStems[j].file);
        }
        if (!has) {
            addStem(rtNameOf(kExtraStems[i].file), rtNameOf(kExtraStems[i].member), 1.f);
        }
    }
    /* (by file; a file's members in their group's order) */
    for (i = 1; i < sStemCount; i++) {
        const Stem s = sStems[i];
        for (j = i; j > 0 && strcmp(sStems[j - 1].file, s.file) > 0; j--) {
            sStems[j] = sStems[j - 1];
        }
        sStems[j] = s;
    }
    /* the pieces' own volumes (s_voiceData: the voice named after its file and playing it; a group's wins) */
    t = rtElfSym(e, "#h26d53108fd8f11df");
    if (t != NULL) {
        readMusicEnv(e, t);
    }
    for (r = t != NULL ? t->value : 0; t != NULL && r + 0x200 <= t->value + t->size; r += 0x200) {
        const char* name = strTarget(e, t->sec, r + 8);
        const char* ss = strTarget(e, t->sec, r + 0x38);
        const uint8_t* p = at(e, t->sec, r + 0x50, 8);
        if (name[0] == '\0' || p == NULL || (rd32(p) == 0 && rd32(p + 4) == 0)) {
            continue;
        }
        streamOf(sar, ss, name, file, sizeof(file));
        if (strcmp(name, file) != 0 || strcmp(ss, file) != 0) {
            continue;
        }
        for (j = 0; j < sVolumeCount && strcmp(sVolumes[j].file, file) != 0; j++) {
        }
        if (j == sVolumeCount) {
            addVolume(file, halfValue(rd32(p)));
        }
    }
    /* (over the reference; the ones at it go. A piece at the voice's full 1.0 has no level of its own in the mix:
       the reference too. Only one piece is: at 1.0 / 0.24 it played 12.6 dB over the median music,
       peaking over full scale; the remake's prologue plays it at the Play call's 1.0 like the rest, so nothing
       else turns it down (a playtest report: "the music at Mario's house is incredibly loud")) */
    for (i = 0, j = 0; i < sVolumeCount; i++) {
        const float v = sVolumes[i].volume >= 0.9995f ? 1.f : sVolumes[i].volume / MUSIC_REF;
        if (fabsf(v - 1.f) > 0.0005f) {
            sVolumes[j].file = sVolumes[i].file;
            sVolumes[j++].volume = roundTo(v, "%.3f");
        } else {
            free(sVolumes[i].file);
        }
    }
    sVolumeCount = j;
    readDucking(e, sar);
    portNxSarClose(sar);
    rtElfFree(e);
    return 1;
}

int rsStemCount(void) {
    return __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) == 1 ? sStemCount : 0;
}

const char* rsStem(int i, const char** member, float* volume) {
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1 || i < 0 || i >= sStemCount) {
        return NULL;
    }
    *member = sStems[i].member;
    *volume = sStems[i].volume;
    return sStems[i].file;
}

float rsFileVolume(const char* file) {
    int i;
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return 1.f;
    }
    for (i = 0; file != NULL && i < sVolumeCount; i++) {
        if (strcasecmp(sVolumes[i].file, file) == 0) {
            return sVolumes[i].volume;
        }
    }
    return 1.f;
}

int rsDuckMusic(const char* file, int* kind, float* volume, float* fadeMs, float* backMs) {
    int i;
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return 0;
    }
    for (i = 0; file != NULL && i < sDuckMusicCount; i++) {
        if (strcasecmp(sDuckMusic[i].file, file) == 0) {
            *kind = sDuckMusic[i].kind;
            *volume = sDuckMusic[i].volume;
            *fadeMs = sDuckMusic[i].fadeMs;
            *backMs = sDuckMusic[i].backMs;
            return 1;
        }
    }
    return 0;
}

unsigned rsDuckKindsFor(const char* sound) {
    int i;
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return 0;
    }
    for (i = 0; sound != NULL && i < sDuckSoundCount; i++) {
        if (strcmp(sDuckSounds[i].sound, sound) == 0) {
            return sDuckSounds[i].kinds;
        }
    }
    return 0;
}

int rsDuckKinds(void) {
    return __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) == 1 ? sDuckKinds : 0;
}

/* ---- Whose voice text has ---- */

typedef struct Speaker {
    int kind;
    char* name;
    char* voice;
} Speaker;
static Speaker* sSpeakers;
static int sSpeakerCount, sSpeakerCap;

static void addSpeaker(int kind, const char* name, const char* voice) {
    Speaker* next;
    if (name == NULL || name[0] == '\0' || strlen(name) > 150 || strpbrk(name, "\t\r\n") != NULL || voice == NULL ||
        strlen(voice) > 90 || strpbrk(voice, " \t\r\n") != NULL ||
        (next = (Speaker*)grow(sSpeakers, &sSpeakerCap, sSpeakerCount + 1, sizeof(Speaker))) == NULL) {
        return;
    }
    sSpeakers = next;
    sSpeakers[sSpeakerCount].kind = kind;
    sSpeakers[sSpeakerCount].name = dupStr(name);
    sSpeakers[sSpeakerCount++].voice = dupStr(voice);
}

int rsSpeakerRow(int i, const char** name, const char** voice) {
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1 || i < 0 || i >= sSpeakerCount) {
        return 0;
    }
    *name = sSpeakers[i].name;
    *voice = sSpeakers[i].voice;
    return sSpeakers[i].kind;
}

const char* rsSpeakerVoice(int kind, const char* name) {
    int i;
    for (i = 0; name != NULL && __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) == 1 && i < sSpeakerCount; i++) {
        if (sSpeakers[i].kind == kind && strcmp(sSpeakers[i].name, name) == 0) {
            return sSpeakers[i].voice;
        }
    }
    return NULL;
}

/* the character tables (a row's size, where its voice stands) */
static const struct {
    const char* rel;
    const char* sym;
    int kind;
    uint32_t size, at;
} kSpeakerFiles[] = {
    {"data/character/#h4a85e600fba8e0bd.elf.zst", "9s_npcDataE", RS_SPEAKER_NPC, 0x108, 0xa0},
    {"data/character/#h37f42af3a4bfcc9e.elf.zst", "11s_partyDataE", RS_SPEAKER_PARTY, 0xb8, 0x68},
    {"data/battle/unit/data_BattleUnit_enemy.elf.zst", "10s_unitDataE", RS_SPEAKER_UNIT, 0x200, 0x168},
    {"data/battle/unit/data_BattleUnit_mapobj.elf.zst", "10s_unitDataE", RS_SPEAKER_UNIT, 0x200, 0x168},
    {"data/battle/unit/data_BattleUnit_mario.elf.zst", "10s_unitDataE", RS_SPEAKER_UNIT, 0x200, 0x168},
    {"data/battle/unit/data_BattleUnit_npc.elf.zst", "10s_unitDataE", RS_SPEAKER_UNIT, 0x200, 0x168},
    {"data/battle/unit/data_BattleUnit_party.elf.zst", "10s_unitDataE", RS_SPEAKER_UNIT, 0x200, 0x168},
};
#define SPEAKER_FILES ((int)(sizeof(kSpeakerFiles) / sizeof(kSpeakerFiles[0])))
#define TEXT_FOLDER "msg/US_English_Final"
#define TEXT_PROJECT TEXT_FOLDER "/msg.msbp" /* (who a text belongs to is the same in every language) */

/* who each text belongs to, in the text files (the attribute's place and its names from the project file) */
static void readTextOwners(void) {
    static char names[64][32];
    int count = 0, i, k, n, at = 0;
    size_t size = 0;
    void* d = rtRemakeReadFile(TEXT_PROJECT, &size);
    const int owners = d != NULL ? portRemakeMsbpList(d, size, "holder", &at, names[0], sizeof(names[0]), 64) : 0;
    const char* const* files = portRemakeTextFiles(&count);
    free(d);
    for (i = 0; owners > 0 && i < count; i++) {
        char rel[160];
        PortRemakeMsbt* m;
        snprintf(rel, sizeof(rel), TEXT_FOLDER "/%s.msbt", rtNameOf(files[i]));
        if ((d = rtRemakeReadFile(rel, &size)) == NULL) {
            continue;
        }
        m = portRemakeMsbtParse(d, size);
        free(d);
        for (k = 0, n = portRemakeMsbtCount(m); k < n; k++) {
            size_t each = 0;
            const unsigned char* a = portRemakeMsbtAttr(m, k, &each);
            char label[160];
            if (a == NULL || at < 0 || (size_t)at >= each || a[at] >= owners || a[at] <= 2) {
                continue; /* (the first three: nobody's, the system's, a choice's) */
            }
            if (portRemakeMsbtLabelOf(m, k, label, sizeof(label))) {
                addSpeaker(RS_SPEAKER_TEXT, label, names[a[at]]);
            }
        }
        portRemakeMsbtFree(m);
    }
}

static void readSpeakers(void) {
    int f;
    for (f = 0; f < SPEAKER_FILES; f++) {
        RtElf* e = rtElfLoad(rtNameOf(kSpeakerFiles[f].rel));
        const RtSym* t = e != NULL ? rtElfSymSuffix(e, kSpeakerFiles[f].sym) : NULL;
        uint64_t o;
        if (t != NULL && t->size % kSpeakerFiles[f].size == 0) {
            for (o = t->value; o + kSpeakerFiles[f].size <= t->value + t->size; o += kSpeakerFiles[f].size) {
                addSpeaker(kSpeakerFiles[f].kind, strTarget(e, t->sec, o), strTarget(e, t->sec, o + kSpeakerFiles[f].at));
            }
        }
        rtElfFree(e);
    }
    readTextOwners();
}

/* ---- The cache (the user folder's remake_sound_tables.txt) ---- */

/* what the cache was read from: the files' sizes (rtRemakeFilesKey) */
static void sourceKey(char* out, size_t size) {
    static char rels[VOICE_FILES + SPEAKER_FILES + 6][96];
    const char* list[VOICE_FILES + SPEAKER_FILES + 6];
    int i, n = 0;
    snprintf(rels[n++], sizeof(rels[0]), "%s", "sound/data/data_sndSystem.elf.zst");
    snprintf(rels[n++], sizeof(rels[0]), "%s", "sound/data/#h07d5f4a9c3d125df.elf.zst");
    snprintf(rels[n++], sizeof(rels[0]), "%s", "sound/data/#hbe572fc5e8b86d77.elf.zst");
    snprintf(rels[n++], sizeof(rels[0]), "%s", "sound/sound.bfsar");
    snprintf(rels[n++], sizeof(rels[0]), "%s", "sound/data/#hf31423c189fb3f3d.elf.zst");
    snprintf(rels[n++], sizeof(rels[0]), "%s", TEXT_PROJECT);
    for (i = 0; i < SPEAKER_FILES; i++) {
        snprintf(rels[n++], sizeof(rels[0]), "%s", kSpeakerFiles[i].rel);
    }
    for (i = 0; i < VOICE_FILES; i++) {
        snprintf(rels[n++], sizeof(rels[0]), "sound/data/voice/data_sound_%s.elf.zst", kVoiceFiles[i]);
    }
    for (i = 0; i < n; i++) {
        list[i] = rels[i];
    }
    rtRemakeFilesKey(list, n, out, size);
}

static void cachePath(char* out, size_t size) {
    snprintf(out, size, "%s/%s", portPracticeUserDir(), CACHE_NAME);
}

static void voicesPath(char* out, size_t size) {
    snprintf(out, size, "%s/%s", portPracticeUserDir(), VOICES_NAME);
}

/* (their file's own key: the text cache's and its version) */
static const char* voicesKey(const char* key) {
    static char out[80];
    snprintf(out, sizeof(out), "%d %s", CACHE_VERSION, key);
    return out;
}

static int readCache(const char* key) {
    char path[1200], line[600], name[256], tag[64], sound[256];
    FILE* f;
    int version, ok = 0;
    cachePath(path, sizeof(path));
    if ((f = portFopen(path, "r")) == NULL) {
        return 0;
    }
    if (fgets(line, sizeof(line), f) == NULL || sscanf(line, "rvcache %d %63s", &version, tag) != 2 ||
        version != CACHE_VERSION || strcmp(tag, key) != 0) {
        fclose(f);
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        float v, w, x;
        int kinds;
        unsigned bits;
        if (line[0] == 'P' && sscanf(line, "P %255s", name) == 1) {
            if (addPreset(name) < 0) {
                break;
            }
        } else if (line[0] == 'R' && sscanf(line, "R %255s %63s", name, tag) == 2) {
            const int p = rvDataPresetNamed(tag);
            sRooms = (Room*)grow(sRooms, &sRoomCap, sRoomCount + 1, sizeof(Room));
            if (sRooms == NULL || p < 0) {
                break;
            }
            sRooms[sRoomCount].room = dupStr(name);
            sRooms[sRoomCount++].preset = p;
        } else if (line[0] == 'T' && sscanf(line, "T %255s %63s %f", name, tag, &v) == 3) {
            addStem(name, tag, v);
        } else if (line[0] == 'V' && sscanf(line, "V %255s %f", name, &v) == 2) {
            addVolume(name, v);
        } else if (line[0] == 'K' && sscanf(line, "K %d", &kinds) == 1) {
            sDuckKinds = kinds;
        } else if (line[0] == 'M' && sscanf(line, "M %255s %d %f %f %f", name, &kinds, &v, &w, &x) == 5) {
            addDuckMusic(name, kinds, v, w, x);
        } else if (line[0] == 'U' && sscanf(line, "U %255s %x", name, &bits) == 2) {
            addDuckSound(name, bits);
        } else if (line[0] == 'N' && sscanf(line, "N %255s %f", name, &v) == 2) {
            const int d = defineIndex(name);
            if (d >= 0) {
                sDefine[d] = v;
                sDefineHave[d] = 1;
            }
        } else if (line[0] == 'W' && line[1] == '\t') { /* "W<tab>kind<tab>name<tab>voice" */
            char* voice = strrchr(line, '\t');
            if (line[2] != '\0' && line[3] == '\t' && voice > line + 3) {
                *voice++ = '\0';
                voice[strcspn(voice, "\r\n")] = '\0';
                addSpeaker(line[2], line + 4, voice);
            }
        } else if (line[0] == 'D' && sscanf(line, "D %255s %f", name, &v) == 2) {
            addDefine(name, v);
        } else if (line[0] == 'A' && sscanf(line, "A %255s %255s", name, sound) == 2) {
            addAlias(name, sound, 0);
        } else if (line[0] == 'F') {
            int pi, ty, ax, k, got;
            unsigned w[12];
            got = sscanf(line, "F %d %d %d %f %x %x %x %x %x %x %x %x %x %x %x %x", &pi, &ty, &ax, &v, &w[0], &w[1],
                         &w[2], &w[3], &w[4], &w[5], &w[6], &w[7], &w[8], &w[9], &w[10], &w[11]);
            if (got == 16 && pi >= 0 && pi < sPresetCount && sPresets[pi].fxCount < RV_PRESET_FX) {
                RvFx* fx = &sPresets[pi].fx[sPresets[pi].fxCount++];
                fx->type = ty;
                fx->aux = ax;
                fx->level = v;
                for (k = 0; k < 12; k++) {
                    fx->word[k] = w[k];
                }
            }
        } else if (line[0] == 'S' && sscanf(line, "S %255s %f %f", name, &v, &w) == 3) {
            addSend(name, v, w);
        } else if (line[0] == 'O') {
            float o[6];
            if (sscanf(line, "O %255s %f %f %f %f %f %f", name, &o[0], &o[1], &o[2], &o[3], &o[4], &o[5]) == 7) {
                addPitch(name, 0, o);
            }
        } else if (line[0] == 'E' && sscanf(line, "E %255s %x", name, &bits) == 2) {
            addMusicEnv(name, bits);
        } else if (strncmp(line, "end", 3) == 0) {
            ok = 1;
            break;
        }
    }
    fclose(f);
    if (ok) {
        voicesPath(path, sizeof(path));
        ok = rspRead(path, voicesKey(key));
    }
    if (ok) {
        settleAliases();
        voiceAuxSettle();
        pitchSettle();
    }
    return ok && sPresetCount > 0;
}

static void writeCache(const char* key) {
    char path[1200], tmp[1210];
    FILE* f;
    int i;
    voicesPath(path, sizeof(path));
    portRemove(path);
    if (!rspWrite(path, voicesKey(key))) {
        return; /* (no cache: made again at the next start) */
    }
    cachePath(path, sizeof(path));
    snprintf(tmp, sizeof(tmp), "%s.new", path);
    if ((f = portFopen(tmp, "w")) == NULL) {
        return;
    }
    fprintf(f, "rvcache %d %s\n", CACHE_VERSION, key);
    for (i = 0; i < sPresetCount; i++) {
        fprintf(f, "P %s\n", sPresets[i].name);
    }
    for (i = 0; i < sPresetCount; i++) {
        int k;
        for (k = 0; k < sPresets[i].fxCount; k++) {
            const RvFx* fx = &sPresets[i].fx[k];
            fprintf(f, "F %d %d %d %.9g %x %x %x %x %x %x %x %x %x %x %x %x\n", i, fx->type, fx->aux, fx->level,
                    fx->word[0], fx->word[1], fx->word[2], fx->word[3], fx->word[4], fx->word[5], fx->word[6],
                    fx->word[7], fx->word[8], fx->word[9], fx->word[10], fx->word[11]);
        }
    }
    for (i = 0; i < sRoomCount; i++) {
        fprintf(f, "R %s %s\n", sRooms[i].room, sPresets[sRooms[i].preset].name);
    }
    for (i = 0; i < sVoiceAuxCount; i++) {
        fprintf(f, "S %s %.9g %.9g\n", sVoiceAux[i].sound, sVoiceAux[i].a, sVoiceAux[i].b);
    }
    for (i = 0; i < sPitchCount; i++) {
        const float* o = sPitch[i].v;
        fprintf(f, "O %s %.9g %.9g %.9g %.9g %.9g %.9g\n", sPitch[i].name, o[0], o[1], o[2], o[3], o[4], o[5]);
    }
    for (i = 0; i < sMusicEnvCount; i++) {
        fprintf(f, "E %s %x\n", sMusicEnv[i].file, sMusicEnv[i].flags);
    }
    for (i = 0; i < sStemCount; i++) {
        fprintf(f, "T %s %s %.9g\n", sStems[i].file, sStems[i].member, sStems[i].volume);
    }
    for (i = 0; i < sVolumeCount; i++) {
        fprintf(f, "V %s %.9g\n", sVolumes[i].file, sVolumes[i].volume);
    }
    fprintf(f, "K %d\n", sDuckKinds);
    for (i = 0; i < sDuckMusicCount; i++) {
        fprintf(f, "M %s %d %.9g %.9g %.9g\n", sDuckMusic[i].file, sDuckMusic[i].kind, sDuckMusic[i].volume,
                sDuckMusic[i].fadeMs, sDuckMusic[i].backMs);
    }
    for (i = 0; i < sDuckSoundCount; i++) {
        fprintf(f, "U %s %x\n", sDuckSounds[i].sound, sDuckSounds[i].kinds);
    }
    for (i = 0; i < sAliasCount; i++) {
        fprintf(f, "A %s %s\n", sAliases[i].name, sAliases[i].sound);
    }
    for (i = 0; i < DEFINES; i++) {
        if (sDefineHave[i]) {
            fprintf(f, "N %s %.9g\n", kDefines[i], sDefine[i]);
        }
    }
    for (i = 0; i < sSpeakerCount; i++) {
        fprintf(f, "W\t%c\t%s\t%s\n", sSpeakers[i].kind, sSpeakers[i].name, sSpeakers[i].voice);
    }
    for (i = 0; i < sAllDefineCount; i++) {
        fprintf(f, "D %s %.9g\n", sAllDefines[i].name, sAllDefines[i].value);
    }
    fputs("end\n", f);
    if (portCloseWritten(f)) {
        portRemove(path);
        portRename(tmp, path);
    } else {
        portRemove(tmp); /* (a full disk: the tables written before stay) */
    }
}

static void clearAll(void) {
    int i;
    for (i = 0; i < sPresetCount; i++) {
        free(sPresets[i].name);
    }
    for (i = 0; i < sRoomCount; i++) {
        free(sRooms[i].room);
    }
    free(sPresets);
    free(sRooms);
    sPresets = NULL;
    sRooms = NULL;
    sPresetCount = sPresetCap = sRoomCount = sRoomCap = 0;
    rspClear();
    for (i = 0; i < sAllDefineCount; i++) {
        free(sAllDefines[i].name);
    }
    free(sAllDefines);
    for (i = 0; i < sSpeakerCount; i++) {
        free(sSpeakers[i].name);
        free(sSpeakers[i].voice);
    }
    free(sSpeakers);
    sSpeakers = NULL;
    sSpeakerCount = sSpeakerCap = 0;
    sAllDefines = NULL;
    sAllDefineCount = sAllDefineCap = 0;
    for (i = 0; i < sStemCount; i++) {
        free(sStems[i].file);
        free(sStems[i].member);
    }
    for (i = 0; i < sVolumeCount; i++) {
        free(sVolumes[i].file);
    }
    for (i = 0; i < sDuckMusicCount; i++) {
        free(sDuckMusic[i].file);
    }
    for (i = 0; i < sDuckSoundCount; i++) {
        free(sDuckSounds[i].sound);
    }
    for (i = 0; i < sAliasCount; i++) {
        free(sAliases[i].name);
        free(sAliases[i].sound);
    }
    free(sAliases);
    sAliases = NULL;
    sAliasCount = sAliasCap = 0;
    for (i = 0; i < sVoiceAuxCount; i++) {
        free(sVoiceAux[i].sound);
    }
    free(sVoiceAux);
    sVoiceAux = NULL;
    sVoiceAuxCount = sVoiceAuxCap = 0;
    for (i = 0; i < sPitchCount; i++) {
        free(sPitch[i].name);
    }
    free(sPitch);
    sPitch = NULL;
    sPitchCount = sPitchCap = 0;
    for (i = 0; i < sMusicEnvCount; i++) {
        free(sMusicEnv[i].file);
    }
    free(sMusicEnv);
    sMusicEnv = NULL;
    sMusicEnvCount = sMusicEnvCap = 0;
    free(sStems);
    free(sVolumes);
    free(sDuckMusic);
    free(sDuckSounds);
    sStems = NULL;
    sVolumes = NULL;
    sDuckMusic = NULL;
    sDuckSounds = NULL;
    sStemCount = sStemCap = sVolumeCount = sVolumeCap = sDuckMusicCount = sDuckMusicCap = 0;
    sDuckSoundCount = sDuckSoundCap = 0;
    sDuckKinds = 1;
    memset(sDefineHave, 0, sizeof(sDefineHave));
}

static char sBuildKey[64]; /* (the files' key the tables are made for: the cache is written under it) */

/* the tables from the cache when it is current: 1 read, 0 they must be made (sBuildKey their key), -1 none */
static int cachedTables(void) {
    int cached;
    if (!rtRemakeSoundReadable()) {
        printf("[remake sound] no tables: %s\n", rtRemakeVersionMessage());
        portLogFlushSoon();
        return -1;
    }
    sourceKey(sBuildKey, sizeof(sBuildKey));
    cached = readCache(sBuildKey);
    if (cached && sStemCount == 0) {
        /* (a cache with no stems: written before the music's file could be read (as 0.6.0's could be, under the
           version this one had). Made again from the files) */
        clearAll();
        printf("[remake sound] tables cache has no music stems: made again from the remake's files\n");
        portLogFlushSoon();
        return 0;
    }
    if (cached) {
        printf("[remake sound] tables from the cache: %d presets, %d rooms; %d stems, %d volumes, %d ducks; "
               "%d voice names; %d voices and sequences, %d groups\n",
               sPresetCount, sRoomCount, sStemCount, sVolumeCount, sDuckMusicCount, sAliasCount, rspTopCount(),
               rspGroupCount());
        portLogFlushSoon();
        return 1;
    }
    return 0;
}

/* the tables made from the remake's files (cachedTables found none) */
static int loadTables(void) {
    const char* key = sBuildKey;
    int i;
    clearAll();
    rtMark("remake tables: the sound tables being made");
    if (!readEffects()) {
        clearAll();
        printf("[remake sound] no tables (the remake's sound/data/data_sndSystem.elf can't be read: no such file, "
               "or a build without Zstandard)\n");
        portLogFlushSoon();
        return 0;
    }
    readRooms();
    for (i = 1; i < VOICE_FILES; i++) { /* (the music's file aside) */
        readVoices(kVoiceFiles[i]);
    }
    settleAliases();
    voiceAuxSettle();
    pitchSettle();
    readGroups();
    readZones();
    readSpeakers();
    if (!rspSettle()) {
        printf("[remake sound] no voices to play from (each sound plays its one wave)\n");
    }
    if (readMusic() && sStemCount > 0) {
        writeCache(key);
    } else {
        /* (tables without the music's: kept for this run, never cached, so the next launch reads them again once
           the file can be read; the music's stems that need no table (Rogueport's street) still play) */
        printf("[remake sound] music tables: the remake's music voice file can't be read yet (no stems, piece "
               "volumes or ducking this run); not cached\n");
    }
    rtMark("remake tables: the sound tables made");
    printf("[remake sound] tables from the remake's files: %d presets, %d rooms; %d stems, %d volumes, %d ducks "
           "(%d kinds) for %d sounds; %d voice names; %d voices and sequences, %d groups\n",
           sPresetCount, sRoomCount, sStemCount, sVolumeCount, sDuckMusicCount, sDuckKinds, sDuckSoundCount,
           sAliasCount, rspTopCount(), rspGroupCount());
    portLogFlushSoon();
    return 1;
}

#ifdef _WIN32
static DWORD WINAPI tablesMain(LPVOID arg) {
    (void)arg;
    __atomic_store_n(&sLoaded, loadTables() ? 1 : -1, __ATOMIC_RELEASE);
    return 0;
}
#else
static void* tablesMain(void* arg) {
    (void)arg;
    __atomic_store_n(&sLoaded, loadTables() ? 1 : -1, __ATOMIC_RELEASE);
    return NULL;
}
#endif

/* loadTables on a thread of its own; 0 when none could be started */
static int loadTablesAsync(void) {
#ifdef _WIN32
    HANDLE h = CreateThread(NULL, 0, tablesMain, NULL, 0, NULL);
    if (h == NULL) {
        return 0;
    }
    CloseHandle(h);
    return 1;
#else
    pthread_t t;
    if (pthread_create(&t, NULL, tablesMain, NULL) != 0) {
        return 0;
    }
    pthread_detach(t);
    return 1;
#endif
}

int rvDataBusy(void) {
    const int st = __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE);
    return st == 2 || (st == 0 && rtNamesBusy());
}

/* (once, by whichever thread asks first; the others go on without tables until it's done) */
int rvDataLoad(void) {
    int st = __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE), zero = 0;
    static int sNamesAsked;
    if (st != 0) {
        return st == 1;
    }
    /* the tables' files are named by keys (sound/data/#h...: port/remake_names.h), known only once the player's
       names are: made before that, every keyed file was "not there", so the music had no stems, no volumes, no
       ducks and no rooms (0 of each, with only the remake's soundtrack on nothing ever made the names) and the
       empty tables stayed for the run. They wait for the names: asked for once, made on their own thread; until
       then nothing is read (the music plays as before, the next track has them). Without the files to make them
       from (the scan finds no remake: it ends, no names) the tables are made as far as they go. */
    if (!rtNamesReady()) {
        if (__atomic_exchange_n(&sNamesAsked, 1, __ATOMIC_ACQ_REL) == 0) {
            if (!rtNamesLoad(portPracticeUserDir())) {
                rtNamesBuildAsync(portPracticeUserDir());
            }
        }
        if (!rtNamesReady() && rtNamesBusy()) {
            return 0;
        }
    }
    if (!__atomic_compare_exchange_n(&sLoaded, &zero, 2, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        return __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) == 1;
    }
    st = cachedTables();
    if (st != 0) {
        __atomic_store_n(&sLoaded, st, __ATOMIC_RELEASE);
        return st == 1;
    }
    /* (no cache: the first launch with the remake linked. They are made from the remake's files on a thread of
       their own, off the game's frame (the asker was the game thread's music each frame); the others go on without
       them until they are, as while the names were made) */
    if (loadTablesAsync()) {
        return 0;
    }
    st = loadTables() ? 1 : -1;
    __atomic_store_n(&sLoaded, st, __ATOMIC_RELEASE);
    return st == 1;
}

int rvDataFailed(void) {
    return __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) == -1;
}

int rvDataRoomPreset(const char* room) {
    int i;
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return -1;
    }
    for (i = 0; room != NULL && i < sRoomCount; i++) {
        if (strcmp(sRooms[i].room, room) == 0) {
            return sRooms[i].preset;
        }
    }
    return -1;
}

const char* rvDataPresetName(int preset) {
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return "";
    }
    return preset >= 0 && preset < sPresetCount ? sPresets[preset].name : "";
}

int rvDataPresetFxCount(int preset) {
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1 || preset < 0 || preset >= sPresetCount) {
        return 0;
    }
    return sPresets[preset].fxCount;
}

const RvFx* rvDataPresetFx(int preset, int i) {
    if (rvDataPresetFxCount(preset) <= i || i < 0) {
        return NULL;
    }
    return &sPresets[preset].fx[i];
}

int rvDataPresetKeyed(const char* key) {
    int i;
    if (__atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return -1;
    }
    for (i = 0; key != NULL && i < sPresetCount; i++) {
        if (rtNameEq(key, sPresets[i].name)) {
            return i;
        }
    }
    return -1;
}

static int aliasKeyCmp(const void* key, const void* row) {
    return strcmp((const char*)key, ((const Alias*)row)->name);
}

const char* rsVoiceSound(const char* name) {
    const Alias* r;
    if (name == NULL || __atomic_load_n(&sLoaded, __ATOMIC_ACQUIRE) != 1) {
        return NULL;
    }
    r = (const Alias*)bsearch(name, sAliases, (size_t)sAliasCount, sizeof(Alias), aliasKeyCmp);
    return r != NULL ? r->sound : NULL;
}
