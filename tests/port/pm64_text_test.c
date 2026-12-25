/* The Paper Mario 64 partners' names and words (port/pm64_text.h) for every partner and move, on every release, in every text
 * and menu language, with every kind of linked ROM: the ROM's where it has the game's language, else Paper Cut's own
 * translated; never a TTYD partner's (Parakarry's moves read as Yoshi's on the European release in Spanish with a US
 * ROM), never a bare message tag; names, words and the ROM's other lines in one language. The badges and the food by
 * the same rule (pm64_badges_pc.c and pm64_food_pc.c themselves, everything they need besides stubbed in
 * pm64_text_stubs.c), with no ROM too: their English names, which records and the randomizer hold, the same all the
 * while; and portPm64WordsKey another whenever any text is. A Tattle's HP and attack numbers told by what they are, for
 * the shape of every Tattle in the ROM. An enemy version's texts in a fight: whole, in the language on screen, its
 * numbers as they are there, and again as any of it changes. Then the battle's facing (port/pm64_front.h): a partner's near side
 * towards the camera, his face to the enemies, whichever way his unit's matrix turns him. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "mario/mariost.h"
#include "port/battlex.h"
#include "port/pm64.h"
#include "port/enemy_variant.h"
#include "port/pm64_enemy.h"
#include "port/pm64_foes.h"
#include "port/pm64_front.h"
#include "port/pm64_media.h"
#include "port/pm64_text.h"
#include "port/tr.h"
#include "port/versions.h"

static GlobalWork s_gp;
GlobalWork* gp = &s_gp;

static int s_fail;
#define CHECK(ok, ...)                      \
    do {                                    \
        if (!(ok)) {                        \
            s_fail++;                       \
            if (s_fail <= 40) {             \
                printf("FAIL: " __VA_ARGS__); \
                printf("\n");               \
            }                               \
        }                                   \
    } while (0)

/* --- the release, the ROM */
static PortVersionInfo s_version;
static int s_rom; /* PM64_US ... */
static int s_menu; /* portTrLanguage */
static const char* s_dir; /* the US release's text from the European disc: its folder */
static const char* s_translation; /* the player's own translation's language */
static const char* s_say; /* what the ROM says whatever is asked, NULL its number */

const PortVersionInfo* portVersionSelf(void) { return &s_version; }
unsigned portPm64Generation(void) { return 1u + (unsigned)s_rom; }
int portTrLanguage(void) { return s_menu; }
const char* portTextLanguageDir(void) { return s_dir; }
const char* portTranslationMenuLanguage(void) { return s_translation; }
int portPm64TextSjis(void) { return s_rom == PM64_JP && s_version.id[3] == 'J'; }
const uint8_t* portPm64Segment(uint32_t tag, size_t* size) {
    static const uint8_t kAny = 0;
    (void)size;
    if (tag == PM64_SEG_MESSAGES) {
        return s_rom != PM64_NONE ? &kAny : NULL;
    }
    return s_rom == PM64_PAL ? &kAny : NULL;
}
/* (pm64_pc.c decode: a Japanese ROM's text on the Japanese release only, an iQue ROM's never) */
int portPm64MessageTextButton(uint32_t id, int lang, char* out, size_t size, const char* button) {
    out[0] = '\0';
    if (s_rom == PM64_NONE || s_rom == PM64_IQUE || (s_rom == PM64_JP && s_version.id[3] != 'J') || lang < 0) {
        return -1;
    }
    if (s_say != NULL) {
        return snprintf(out, size, "%s", s_say);
    }
    return snprintf(out, size, "ROM %d %08X\n%s.", s_rom == PM64_PAL ? lang : 0, (unsigned)id,
                    button != NULL ? button : "");
}
void portTextForGame(const char* utf8, char* out, size_t size) { snprintf(out, size, "%s", utf8); }
static const char* s_tattle[4]; /* a Tattle, by the ROM's language */
/* (section 0x1D, the names: Goombario .. Bow from 0x07, then Goombaria, Twink, Peach, Mario; each says the
 * language it was read in) */
int portPm64MessageText(uint32_t id, int lang, char* out, size_t size) {
    const int at = (int)(id & 0xFFFF);
    if (id >> 16 == 0x1C && lang >= 0 && lang < 4 && s_tattle[lang] != NULL) {
        return s_rom == PM64_NONE ? -1 : snprintf(out, size, "%s", s_tattle[lang]);
    }
    if (id >> 16 != 0x1D) {
        return portPm64MessageTextButton(id, lang, out, size, NULL);
    }
    out[0] = '\0';
    if (s_rom == PM64_IQUE || (s_rom == PM64_JP && s_version.id[3] != 'J') || lang < 0) {
        return -1;
    }
    if (at == 0x07 + 11 || at == 0x07 + 12) {
        return snprintf(out, size, "%s", at == 0x07 + 11 ? "Peach" : "Mario");
    }
    return snprintf(out, size, "N%d %02X", s_rom == PM64_PAL ? lang : 0, at);
}

/* --- the translations, read from the language files that hold them */
static const char* const kLang[] = {"", "de", "fr", "es", "it", "ja", "pt-br", "ru", "pl", "nl", "zh-hans", "ko", "ja_game"};
#define LANGS ((int)(sizeof(kLang) / sizeof(kLang[0])))
static const char* const kFile[] = {"pm64-moves-071", "battle-extras", "dungeon-master", "postgame-extra", "i18n-sweep-060",
                                    "pm64-items-071", "directors-cut", "pm64-recipes", "pm64-media", "pm64-attack-fx"};
#define FILES ((int)(sizeof(kFile) / sizeof(kFile[0])))
typedef struct Row {
    char* en;
    char* to;
} Row;
static Row* s_row[LANGS];
static int s_rows[LANGS];

static char* keep(const char* s) {
    char* p = malloc(strlen(s) + 1);
    strcpy(p, s);
    return p;
}

static void readLang(int l) {
    int f;
    s_row[l] = calloc(4096, sizeof(Row));
    for (f = 0; f < FILES; f++) {
        char path[512], line[4096], en[4096] = "";
        FILE* in;
        snprintf(path, sizeof(path), "%s/%s/%s.txt", PM64_TEXT_LANG_DIR, kLang[l], kFile[f]);
        in = fopen(path, "rb");
        while (in != NULL && fgets(line, sizeof(line), in) != NULL) {
            line[strcspn(line, "\r\n")] = '\0';
            if (line[0] == '\0') {
                en[0] = '\0';
            } else if (en[0] == '\0') {
                if (line[0] != '#') {
                    strcpy(en, line);
                }
            } else if (s_rows[l] < 4096) {
                s_row[l][s_rows[l]].en = keep(en);
                s_row[l][s_rows[l]++].to = keep(line);
                strcpy(en, " "); /* (its translation is read: the rest up to the blank line) */
            }
        }
        if (in != NULL) {
            fclose(in);
        }
    }
}

static int s_untranslated;
const char* portTrMessage(const char* english) {
    const int l = s_version.id[3] == 'J' && s_menu == 5 ? LANGS - 1 : s_menu;
    int i;
    if (l == 0) {
        return english;
    }
    for (i = 0; i < s_rows[l]; i++) {
        if (strcmp(s_row[l][i].en, english) == 0) {
            return s_row[l][i].to;
        }
    }
    if (l == LANGS - 1) { /* (written in the disc's own letters only where Japanese isn't) */
        for (i = 0; i < s_rows[5]; i++) {
            if (strcmp(s_row[5][i].en, english) == 0) {
                return s_row[5][i].to;
            }
        }
    }
    s_untranslated++;
    CHECK(0, "%s: no translation of \"%s\"", kLang[l], english);
    return english;
}

/* --- every partner and move, as the game stands now */
static const char* const kWho[] = {"", "Goombario", "Kooper", "Bombette", "Parakarry", "Watt", "Sushie", "Lakilester", "Bow"};
static const char* const kRom[] = {"none", "US", "Japanese", "European", "iQue"};

/* (romLang: the ROM's language the names are read in, the words' too where it has the game's) */
static void items(int romHasText);
static void all(int romHasText, int romLang) {
    static const int kNameAt[] = {0, 0x07, 0x08, 0x09, 0x0A, 0x0C, 0x0D, 0x0E, 0x0F};
    char where[96];
    int p, k, q;
    items(romHasText);
    if (s_rom == PM64_NONE) {
        return; /* (no partners) */
    }
    snprintf(where, sizeof(where), "%s, text %d, menus %s, %s ROM", s_version.version, (int)gp->language,
             s_dir != NULL ? s_dir : s_menu ? kLang[s_menu] : "en",
             s_rom == PM64_US ? kRom[1] : s_rom == PM64_JP ? kRom[2] : s_rom == PM64_PAL ? kRom[3] : kRom[4]);
    CHECK((portPm64TextLanguage() >= 0) >= romHasText, "%s: the ROM's text not found", where);
    CHECK(portPm64GameLanguage() == romLang, "%s: the ROM read in language %d, not %d", where,
          portPm64GameLanguage(), romLang);
    CHECK(!romHasText || portPm64TextLanguage() == romLang, "%s: names and words in two languages", where);
    for (p = 1; p <= 8; p++) {
        char want[32];
        if (s_version.id[3] == 'J') {
            CHECK((unsigned char)portPm64PartnerName(p)[0] >= 0x80, "%s: %s: name \"%s\"", where, kWho[p],
                  portPm64PartnerName(p));
            continue;
        }
        if (s_rom == PM64_US || s_rom == PM64_PAL) {
            snprintf(want, sizeof(want), "N%d %02X", romLang, kNameAt[p]);
        } else {
            snprintf(want, sizeof(want), "%s", kWho[p]);
        }
        CHECK(strcmp(portPm64PartnerName(p), want) == 0, "%s: %s: name \"%s\", not \"%s\"", where, kWho[p],
              portPm64PartnerName(p), want);
    }
    for (p = 1; p <= 8; p++) {
        char name[4][96], desc[4][400], words[800], shown[96];
        for (k = 0; k < 4; k++) {
            const int whose = portPm64MoveWordsText(p, k, name[k], sizeof(name[k]), desc[k], sizeof(desc[k]));
            const int tattle = p == PM64_PARTNER_GOOMBARIO && k == 1;
            CHECK(whose == (romHasText ? PM64_WORDS_ROM : tattle ? PM64_WORDS_HOST : PM64_WORDS_OWN),
                  "%s: %s move %d: %s", where, kWho[p], k,
                  whose == PM64_WORDS_HOST ? "the TTYD partner's name and explanation stay" : "whose words?");
            CHECK(portPm64MoveWords(p, k) == whose, "%s: %s move %d: kept answer out of date", where, kWho[p], k);
            portPm64MoveNameShown(p, k, shown, sizeof(shown));
            CHECK(strcmp(shown, name[k]) == 0, "%s: %s move %d: the menu shows \"%s\"", where, kWho[p], k, shown);
            if (whose == PM64_WORDS_HOST) {
                continue;
            }
            CHECK(name[k][0] != '\0' && strncmp(name[k], "pm64_", 5) != 0, "%s: %s move %d: no name", where, kWho[p], k);
            CHECK(desc[k][0] != '\0' && strncmp(desc[k], "pm64_", 5) != 0, "%s: %s move %d: no explanation", where,
                  kWho[p], k);
            CHECK((strncmp(name[k], "ROM ", 4) == 0) == romHasText, "%s: %s move %d: \"%s\"", where, kWho[p], k, name[k]);
            for (q = 0; q < k; q++) {
                CHECK(name[q][0] == '\0' || strcmp(name[q], name[k]) != 0, "%s: %s: two moves named %s", where, kWho[p],
                      name[k]);
            }
        }
        q = portPm64PartnerWords(p, words, sizeof(words));
        CHECK(q == (romHasText ? PM64_WORDS_ROM : PM64_WORDS_OWN), "%s: %s: the Party tab's text is the TTYD partner's",
              where, kWho[p]);
        CHECK(words[0] != '\0' && strstr(words, "{X}") != NULL, "%s: %s: Party tab \"%s\"", where, kWho[p], words);
    }
}

/* --- the badges and the food, as the game stands now: pm64_badges_pc.c's and pm64_food_pc.c's own functions */
int portPm64Linked(void) { return s_rom; }
/* (the ROM's move table: the spin badges' moves have no name there, 109 106 107) */
int portPm64Move(int index, Pm64Move* out) {
    memset(out, 0, sizeof(*out));
    if (s_rom == PM64_NONE) {
        return 0;
    }
    out->nameMsg = index == 109 || index == 106 || index == 107 ? 0 : PM64_MSG(0x26, index);
    out->fullDescMsg = PM64_MSG(0x25, index);
    out->shortDescMsg = PM64_MSG(0x24, index);
    return 1;
}
int portPm64Item(int index, Pm64Item* out) {
    memset(out, 0, sizeof(*out));
    if (s_rom == PM64_NONE) {
        return 0;
    }
    out->nameMsg = PM64_MSG(0x23, index);
    out->fullDescMsg = PM64_MSG(0x25, 0x1000 + index);
    out->potencyA = 3;
    out->potencyB = 4;
    return 1;
}

typedef struct Seen { /* the texts read at one key */
    unsigned key;
    char release; /* (never another in one game) */
    char* texts;
} Seen;
static Seen s_seen[4096];
static int s_seenCount;

static void items(int romHasText) {
    static char* sEnglish[64];
    static char all[65536];
    char where[96], rom[16], name[96], desc[640];
    int i, k, at = 0, n = 0;
    snprintf(where, sizeof(where), "%s, text %d, menus %s, ROM %d", s_version.version, (int)gp->language,
             s_dir != NULL ? s_dir : s_menu ? kLang[s_menu] : "en", s_rom);
    snprintf(rom, sizeof(rom), "ROM %d ", s_rom == PM64_PAL ? portPm64TextLanguage() : 0);
    for (k = 0; k < 2; k++) {
        for (i = 0; i < (k == 0 ? portPm64BadgeCount() : portPm64FoodCount()); i++, n++) {
            const int id = k == 0 ? portPm64BadgeId(i) : PORT_PM64_FOOD_MIN + i;
            const char* english = k == 0 ? portPm64BadgeEnglish(id) : portPm64FoodEnglish(id);
            const int whose = k == 0 ? portPm64BadgeText(id, name, sizeof(name), desc, sizeof(desc))
                                     : portPm64FoodText(id, name, sizeof(name), desc, sizeof(desc));
            const int fx = k == 0 && i < 5; /* (Attack FX A-E: what each sounds like, always ours) */
            if (sEnglish[n] == NULL) {
                sEnglish[n] = keep(english);
            }
            CHECK(strcmp(sEnglish[n], english) == 0, "%s: item %X's English name is now \"%s\"", where, id, english);
            CHECK(whose == (romHasText ? PM64_WORDS_ROM : PM64_WORDS_OWN), "%s: %s: whose name?", where, english);
            CHECK(desc[0] != '\0', "%s: %s: no description", where, english);
            CHECK(strchr(desc, '%') == NULL, "%s: %s: \"%s\"", where, english, desc);
            if (romHasText) {
                CHECK(strncmp(name, rom, strlen(rom)) == 0, "%s: %s: name \"%s\"", where, english, name);
                CHECK(fx || strncmp(desc, rom, strlen(rom)) == 0, "%s: %s: \"%s\"", where, english, desc);
            } else {
                CHECK(strcmp(name, portTrMessage(english)) == 0, "%s: %s: name \"%s\"", where, english, name);
                CHECK(strncmp(desc, "ROM ", 4) != 0, "%s: %s: \"%s\"", where, english, desc);
            }
            at += snprintf(all + at, sizeof(all) - (size_t)at, "%s|%s|", name, desc);
        }
    }
    portPm64DizzyStompText(name, sizeof(name), desc, sizeof(desc));
    CHECK(strncmp(desc, rom, romHasText ? strlen(rom) : 0) == 0 && desc[0] != '\0', "%s: Dizzy Stomp's help", where);
    at += snprintf(all + at, sizeof(all) - (size_t)at, "%s|%s|", name, desc);
    CHECK(at < (int)sizeof(all) && n <= 64, "the test's own room");
    /* what the items' messages are set again by */
    for (i = 0; i < s_seenCount; i++) {
        if (s_seen[i].release != s_version.id[3]) {
            continue;
        }
        CHECK(s_seen[i].key != portPm64WordsKey() || strcmp(s_seen[i].texts, all) == 0,
              "%s: other texts, the same key: the old ones stay", where);
        if (s_seen[i].key == portPm64WordsKey()) {
            return;
        }
    }
    s_seen[s_seenCount].release = s_version.id[3];
    s_seen[s_seenCount].key = portPm64WordsKey();
    s_seen[s_seenCount++].texts = keep(all);
}

/* --- the Tattles' numbers */

/* The shape of every one of Paper Mario 64's Tattles (section 0x1C, 0x00 to 0x95), nothing of its words or its values:
 * its numbers in turn. In the row ("word: number"): H max HP, A attack, D defense, P a move's own power, ? told as "?";
 * in a sentence: h max HP, a attack power, d defense power, x another. HP may be replaced at H or h; the attack at A,
 * or with no A at a; never another. */
static const char* const kShape[150] = {
    "HAD", "HAD", "HAD", "HAD", "HAD", "HAD", "", "HADx", "HAD", "HAD", /* 00 */
    "HAD", "HAD", "HAD", "HAD", "HAD", "HAD", "HAD", "HAD", "???", "HAD", /* 0A */
    "HAD", "HAD", "HAD", "xHAD", "HAD", "HADx", "HAD", "HADx", "HADa", "HAD", /* 14 */
    "HAD", "HAD", "HAD", "HADx", "HADx", "HADxx", "HAD", "HA?P", "HADx", "HADx", /* 1E */
    "HAD", "HADx", "HAD", "HAD", "HAD", "HAD", "HAD", "HADa", "HADx", "HADxx", /* 28 */
    "HAD", "HADx", "HAD", "HAD", "HAD", "HAD", "HAD", "HADx", "HADx", "HAD", /* 32 */
    "HAD", "HAD", "HDa", "HD", "HAD", "HAD", "HAD", "HADx", "HAD", "HAD", /* 3C */
    "HAD", "HAD", "HAD", "HAD", "HAD", "HAD", "HAD", "HADxx", "", "HD", /* 46 */
    "HAD", "HAD", "HAD", "H", "H", "H", "H", "H", "H", "H", /* 50 */
    "H", "HAD", "HAD", "HADxx", "HAD", "hd", "HADx", "HAD", "HADa", "HAD", /* 5A */
    "HAD", "HAD", "HAD", "HADx", "HAD", "HAD", "HD", "HAD", "HDPP", "HDPP", /* 64 */
    "HDPP", "HADx", "HAD", "HADx", "HAD", "HAD", "HAD", "HAD", "HAD", "HAD", /* 6E */
    "HAD", "HAD", "HAD", "HAD", "HADd", "HAD", "HAD", "HAD", "HAD", "HAD", /* 78 */
    "HAD", "HAD", "HAD", "HAD", "HADxx", "HADxx", "HAD", "HAD", "h", "h", /* 82 */
    "h", "h", "h", "h", "h", "h", "", "", "", "", /* 8C */
};

/* a text of that shape in made-up words: say 0 English as the ROM's words are, 1 another language in the same order,
 * 2 one whose sentences come first, 3 one with its sentences' other numbers as words */
static void shaped(const char* shape, int say, const int* value, char* out, size_t size) {
    static const char* const kSay[4][9] = {
        /* H, A, D, P, h, a, d, x, between */
        {"Max HP: %d,", "Attack Power: %d,", "Defense Power: %d\n", "Lamp Attack: %d", "His Max HP is %d.",
         "Its\nattack power is %d.", "the defense power is %d.", "up to %d of them.", "\n"},
        {"Max. KP: %d,", "Angriff:\n%d,", "Abwehr: %d\n", "Lampe: %d", "Es hat %d KP.", "Mit %d greift es an.",
         "Die Abwehr ist %d.", "bis zu %d davon.", " "},
        {"PC max\xC2\xA0: %d,", "Attaque\xC2\xA0:\n%d,", "D\xC3\xA9" "fense\xC2\xA0: %d\n", "Lampe\xC2\xA0: %d",
         "Il a %d PC.", "Il frappe \xC3\xA0 %d.", "Sa d\xC3\xA9" "fense est %d.", "jusqu'\xC3\xA0 %d.", " "},
        {"PV m\xC3\xA1x.: %d,", "Ataque: %d,", "Defensa: %d\n", "Farol: %d", "Tiene %d PV.", "Pega con %d.",
         "Su defensa es %d.", "unos cuantos.", "\n\n"},
    };
    static const char kKind[] = "HADPhadx";
    size_t o = (size_t)snprintf(out, size, "This is a Lamp: hello%s", kSay[say][8]);
    int turn, i;
    for (turn = 0; turn < 2; turn++) {
        for (i = 0; shape[i] != '\0'; i++) {
            const char* k = strchr(kKind, shape[i]);
            const int sentence = k != NULL && k - kKind >= 4;
            if (say == 2 ? turn != !sentence : turn != 0) {
                continue;
            }
            if (k == NULL) {
                o += (size_t)snprintf(out + o, size - o, "Attack Power: ?,%s", kSay[say][8]);
            } else {
                o += (size_t)snprintf(out + o, size - o, kSay[say][k - kKind], value[i]);
                o += (size_t)snprintf(out + o, size - o, "%s", kSay[say][8]);
            }
        }
    }
}

static int hpAt(const char* shape) {
    const char* p = strpbrk(shape, "Hh");
    return p != NULL ? (int)(p - shape) : -1;
}
static int attackAt(const char* shape) {
    const char* p = strchr(shape, 'A');
    p = p != NULL ? p : strchr(shape, 'a');
    return p != NULL ? (int)(p - shape) : -1;
}

static void tattles(void) {
    int t, say, same, i;
    for (t = 0; t < 150; t++) {
        const int h = hpAt(kShape[t]), a = attackAt(kShape[t]);
        for (say = 0; say < 4; say++) {
            for (same = 0; same < 2; same++) {
                char english[1024], text[1024], want[1024];
                int value[16];
                for (i = 0; i < 16; i++) {
                    value[i] = same ? (i == h ? 8 : 0) : 21 + i; /* (many a Tattle has the same number twice) */
                }
                shaped(kShape[t], 0, value, english, sizeof(english));
                shaped(kShape[t], say, value, text, sizeof(text));
                if (h >= 0) {
                    value[h] = 105;
                }
                if (a >= 0 && !(say == 2 && same && kShape[t][a] == 'a')) {
                    value[a] = 7;
                }
                shaped(kShape[t], say, value, want, sizeof(want));
                portPm64TattleNumbers(text, sizeof(text), english, 105, 7);
                /* (a number that can't be told is left; never another written over) */
                CHECK(strcmp(text, want) == 0, "Tattle %02X (%s), way %d.%d: \"%s\", not \"%s\"", t, kShape[t], say, same,
                      text, want);
            }
        }
    }
}

/* the player's own US ROM ($PAPERCUT_PM64_ROM), where there is one: each Tattle has the shape above, and only the
 * numbers it says change */
static int romTattles(void) {
    const char* path = getenv("PAPERCUT_PM64_ROM");
    FILE* f = path != NULL ? fopen(path, "rb") : NULL;
    enum { AT = 0x1B83000, SIZE = 0x101D30 };
    static unsigned char m[SIZE];
    unsigned section, t;
    int read = 0;
    if (f == NULL) {
        return 0;
    }
    if (fseek(f, AT, SEEK_SET) == 0 && fread(m, 1, SIZE, f) == SIZE) {
#define BE32(o) ((unsigned)m[o] << 24 | (unsigned)m[(o) + 1] << 16 | (unsigned)m[(o) + 2] << 8 | m[(o) + 3])
        section = BE32(0x1C * 4);
        for (t = 0; t < 150 && section + t * 4 + 4 < SIZE; t++) {
            char text[1024], was[1024];
            size_t n = 0;
            unsigned at = BE32(section + t * 4);
            const char *p, *q;
            int k = 0;
            for (; at < SIZE && m[at] != 0xFD && n + 1 < sizeof(text); at++) {
                const unsigned char c = m[at];
                if (c >= 0x01 && c <= 0x5E) {
                    text[n++] = (char)(c + 0x20);
                } else if (c == 0xF7 || c == 0xF8) {
                    text[n++] = ' ';
                } else if (c == 0xF0 || c == 0xFB) {
                    text[n++] = '\n';
                } else if (c == 0xF2 || c == 0xFC) {
                    at += c == 0xFC && (m[at + 1] == 0x05 || m[at + 1] == 0x0C) ? 5 : 1;
                } else if (c == 0xFF) { /* (a command and what it takes: pm64_pc.c ffArgs, those Tattles have) */
                    const unsigned char k0 = m[at + 1];
                    at += k0 == 0x00 || k0 == 0x05 || k0 == 0x2E || k0 == 0x2F || k0 == 0x26 ? 2 : 1;
                }
            }
            text[n] = '\0';
            strcpy(was, text);
            portPm64TattleNumbers(text, sizeof(text), was, 10001, 10002);
            read++;
            for (p = text, q = was; *q != '\0';) {
                if (*q < '0' || *q > '9') {
                    CHECK(*p == *q, "the ROM's Tattle %02X: more than its numbers changed", t);
                    p++, q++;
                    continue;
                }
                while (kShape[t][k] == '?') {
                    k++;
                }
                CHECK(kShape[t][k] != '\0', "the ROM's Tattle %02X has more numbers than %s", t, kShape[t]);
                {
                    const int now = atoi(p), before = atoi(q);
                    const int want = k == hpAt(kShape[t]) ? 10001 : k == attackAt(kShape[t]) ? 10002 : before;
                    CHECK(now == want, "the ROM's Tattle %02X (%s): its number %d reads %d", t, kShape[t], k, now);
                }
                p += strspn(p, "0123456789");
                q += strspn(q, "0123456789");
                k += kShape[t][k] != '\0';
            }
            CHECK(kShape[t][strspn(kShape[t], "?")] == '\0' || kShape[t][k] == '\0', "the ROM's Tattle %02X has fewer numbers",
                  t);
        }
    }
    fclose(f);
    return read;
}

/* --- an enemy's version (port/enemy_variant.h, its own sources) */
const Pm64EnemyInfo* portPm64EnemyInfo(int i) {
    static Pm64EnemyInfo e;
    e.english = "Ember";
    e.host = UNIT_EMBER;
    e.hp = 8;
    e.nameMsg = 0x59;
    e.tattleMsg = 0x60;
    return i == 0 ? &e : NULL;
}
int portPm64EnemyHp(int pm64) { return pm64 == 1 && s_rom != PM64_NONE ? 8 : -1; }
int portPm64EnemyVariant(int i, PortEnemyVariant* out) {
    portEnemyVariantInit(out, UNIT_EMBER);
    out->pm64 = i + 1;
    strcpy(out->name, "Ember");
    return 1;
}
const char* portPm64EnemyName(int i, char* out, int size) {
    snprintf(out, (size_t)size, "Glut %d in %d", i, portPm64GameLanguage());
    return out;
}

static BattleWork s_battle;
BattleWork* _battleWorkPointer = &s_battle;
static BattleUnit s_unit;
static BattleUnitKind s_kind;
BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 index) { return wp != NULL && index == 0 ? &s_unit : NULL; }
void portPm64EnemySpawned(BattleUnit* unit, const PortEnemyVariant* v) { (void)unit, (void)v; }
void portRegistryFull(const char* what, int max) { (void)what, (void)max; }
static int s_harder; /* the difficulty */
int portEnemyDamage(int damage) { return damage * (s_harder ? 2 : 1); }
int portLevelSyncDamage(int damage, int level) { (void)level; return damage; }
static char s_shownName[64], s_shown[PORT_PM64_TATTLE_MAX];
static int s_sets;
void portBattlexVariantTexts(int kind, const char* name, const char* tattle) {
    (void)kind;
    s_sets++;
    snprintf(s_shownName, sizeof(s_shownName), "%s", name != NULL ? name : "");
    snprintf(s_shown, sizeof(s_shown), "%s", tattle != NULL ? tattle : "");
}

/* what a fight shows of v */
static void fight(const PortEnemyVariant* v) {
    memset(&s_unit, 0, sizeof(s_unit));
    s_unit.alliance = 1;
    s_unit.currentKind = UNIT_EMBER;
    s_unit.kindParams = &s_kind;
    s_shownName[0] = s_shown[0] = '\0';
    portEnemyVariantArm(v, 1);
    portEnemyVariantFormationEntry(1);
    s_unit.maxHp = s_unit.baseMaxHp = s_unit.currentHp = (s16)portEnemyVariantEntryHp(UNIT_EMBER, 5);
    portEnemyVariantFormationEntry(0);
    portEnemyVariantSpawn(&s_unit);
}

static void variants(void) {
    static char en[1200], de[1300], want[1300];
    PortEnemyVariant v, back;
    char name[64], tattle[PORT_PM64_TATTLE_MAX], code[2048];
    int hp, attack, i;
    /* (longer than a version's own field, as the ROM's longest are) */
    const int row = snprintf(en, sizeof(en), "It's a flame.\nMax HP: 8, Attack Power: 4,\nDefense Power: 0\n");
    snprintf(de, sizeof(de), "Eine Flamme: hei\xC3\x9F.\nMax. KP: 8, Angriff: 4,\nAbwehr: 0\n");
    memset(en + row, 'a', 700);
    memset(de + strlen(de), 'b', 800);
    s_tattle[0] = en;
    s_tattle[1] = de;
    s_rom = PM64_PAL;
    strcpy(s_version.id, "G8MP01");
    s_menu = 0;
    gp->language = 1;
    snprintf(tattle, 20, "Max HP: 8, x: 3");
    portPm64TattleNumbers(tattle, 16, "Max HP: 8, Attack Power: 3", 12, 1000);
    CHECK(strlen(tattle) < 16, "Tattle's numbers past the room: \"%s\"", tattle);

    /* every way one is made: its HP and its hit, whichever fields it was given them by */
    portPm64EnemyVariant(0, &v);
    portPm64VariantNumbers(&v, &hp, &attack);
    CHECK(hp == 8 && attack == 5, "the plain one: HP %d, attack %d", hp, attack); /* (its host's hit) */
    v.hpAdd = 4;
    v.hpPercent = 50;
    v.attack = 3;
    portPm64VariantNumbers(&v, &hp, &attack);
    CHECK(hp == 8 && attack == 8, "the maker's: HP %d, attack %d", hp, attack);
    for (i = 0; i <= 8; i++) {
        portPm64EnemyVariantAt(0, UNIT_EMBER, i, &v);
        portPm64VariantNumbers(&v, &hp, &attack);
        CHECK(hp == portPm64FoeHp(0, i) && attack == portPm64FoeAttack(0, i), "in chapter %d: HP %d, attack %d", i, hp,
              attack);
        portPm64EnemyVariant(0, &v);
        portPm64EnemyDepthAdjust(&v, i);
        portPm64VariantNumbers(&v, &hp, &attack);
        CHECK(hp == portPm64FoeHp(0, i) && attack == portPm64FoeAttack(0, i), "the maker's in chapter %d: %d, %d", i, hp,
              attack);
    }

    /* in a fight: whole, in the language on screen, its numbers there; and set again as those change */
    portPm64EnemyVariant(0, &v);
    v.hpAdd = 4;
    fight(&v);
    CHECK(strcmp(s_shownName, "Glut 0 in 0") == 0, "in a fight: \"%s\"", s_shownName);
    snprintf(want, sizeof(want), "It's a flame.\nMax HP: 12, Attack Power: 5,\nDefense Power: 0\n%s", en + row);
    CHECK(strcmp(s_shown, want) == 0, "in a fight: \"%.90s\", %d of %d", s_shown, (int)strlen(s_shown), (int)strlen(want));
    i = s_sets;
    portEnemyVariantFrame();
    CHECK(s_sets == i, "set again for nothing");
    gp->language = 2;
    portEnemyVariantFrame();
    CHECK(strcmp(s_shownName, "Glut 0 in 1") == 0 && strstr(s_shown, "Max. KP: 12, Angriff: 5,\nAbwehr: 0") != NULL,
          "another language in the fight: %s, \"%.90s\"", s_shownName, s_shown);
    s_harder = 1;
    s_unit.maxHp = 30;
    portEnemyVariantUnitMore(&s_unit, 2);
    portEnemyVariantFrame();
    CHECK(strstr(s_shown, "Max. KP: 30, Angriff: 14,\nAbwehr: 0") != NULL, "a mode's rules: \"%.90s\"", s_shown);
    s_harder = 0;
    portEnemyVariantBattleEnd();
    CHECK(s_shownName[0] == '\0' && s_shown[0] == '\0', "the fight's end");
    i = s_sets;
    portEnemyVariantFrame();
    CHECK(s_sets == i, "set after the fight");

    /* both fields emptied: the ROM's */
    v.name[0] = '\0';
    fight(&v);
    CHECK(strcmp(s_shownName, "Glut 0 in 1") == 0 && strstr(s_shown, "Angriff: 5") != NULL, "emptied: %s, \"%.90s\"",
          s_shownName, s_shown);
    portEnemyVariantBattleEnd();

    /* an older Paper Cut's code: the ROM's English Tattle in it, cut at the field's end */
    portPm64EnemyVariant(0, &v);
    snprintf(v.tattle, sizeof(v.tattle), "%s", en);
    CHECK(portEnemyVariantCode(&v, code, sizeof(code)) > 0 && portEnemyVariantParse(code, &back), "its code");
    CHECK(back.tattle[0] != '\0' && !portPm64VariantOwnTattle(&back), "an older code's Tattle taken as the player's own");
    portPm64VariantTexts(&back, 0, 0, name, sizeof(name), tattle, sizeof(tattle));
    CHECK(strncmp(tattle, "Eine Flamme", 11) == 0 && strlen(tattle) > 800, "an older code's Tattle: \"%.90s\"", tattle);
    s_tattle[0] = "Short: so it was kept whole.";
    strcpy(v.tattle, "Short: so it was kept whole.");
    CHECK(!portPm64VariantOwnTattle(&v), "a short one kept whole");
    strcpy(v.tattle, "Short: so");
    CHECK(portPm64VariantOwnTattle(&v), "the player's own that begins as the ROM's");
    strcpy(v.tattle, "\x83\x57\x83\x83");
    CHECK(!portPm64VariantOwnTattle(&v), "a Japanese ROM's letters");
    s_tattle[0] = en;

    strcpy(v.name, "Mine");
    strcpy(v.tattle, "My own. Max HP: 8");
    portPm64VariantTexts(&v, 12, 10, name, sizeof(name), tattle, sizeof(tattle));
    CHECK(strcmp(name, "Mine") == 0 && strcmp(tattle, "My own. Max HP: 8") == 0, "a version's own texts: %s, %s", name,
          tattle);
    v.pm64 = 0;
    v.tattle[0] = v.name[0] = '\0';
    portPm64VariantTexts(&v, 0, 0, name, sizeof(name), tattle, sizeof(tattle));
    CHECK(name[0] == '\0' && tattle[0] == '\0', "a version with no texts got some");
    s_tattle[0] = s_tattle[1] = NULL;
}

/* the disc's gender mark: on the ROM's name too where it is our own word */
static void gender(void) {
    char name[96], desc[64];
    const char* ours;
    s_rom = PM64_PAL;
    s_menu = 1;
    strcpy(s_version.id, "G8MP01");
    gp->language = 2;
    ours = portTrMessage("Apple Pie");
    CHECK(ours[0] == '<' && strchr(ours, '>') != NULL, "no gender mark: %s", ours);
    s_say = ours[0] == '<' ? strchr(ours, '>') + 1 : "";
    portPm64ItemWords("Apple Pie", 1, NULL, 0, name, sizeof(name), desc, sizeof(desc));
    CHECK(strcmp(name, ours) == 0, "the ROM's \"%s\" stays \"%s\"", s_say, name);
    s_say = "Something";
    portPm64ItemWords("Apple Pie", 1, NULL, 0, name, sizeof(name), desc, sizeof(desc));
    CHECK(strcmp(name, "Something") == 0, "the ROM's name became \"%s\"", name);
    s_say = NULL;
    CHECK(portPm64Utf8("Gr\xC3\xBC\xC3\x9F" "e") && !portPm64Utf8("\x83\x57\x83\x83") && !portPm64Utf8("Gr\xFC\xDF" "e"),
          "which text is UTF-8");
}

/* --- facing: the matrix as m, a turn about y by half a turn, a mirror of x, one of z */
static void front(void) {
    static const float kTurn[4][2] = {{1, 1}, {-1, -1}, {-1, 1}, {1, -1}};
    int i, face;
    for (i = 0; i < 4; i++) {
        for (face = -1; face <= 1; face += 2) {
            float m[3][4] = {{0}}, sx = 0, sz = 0;
            m[0][0] = kTurn[i][0];
            m[1][1] = 1.0f;
            m[2][2] = kTurn[i][1];
            portPm64BattleFront((const float(*)[4])m, (float)face, &sx, &sz);
            /* the sprite's face is at -x, its nearer parts at +z; the camera is at +z */
            CHECK(-m[0][0] * sx * (float)face > 0, "matrix %d, facing %d: he looks away from where his unit does", i, face);
            CHECK(m[2][2] * sz > 0, "matrix %d, facing %d: his far parts are drawn in front", i, face);
        }
    }
}

int main(void) {
    static const int kRoms[] = {PM64_US, PM64_JP, PM64_PAL, PM64_IQUE, PM64_NONE};
    int r, l, t, cases = 0, rom;
    for (l = 1; l < LANGS; l++) {
        readLang(l);
    }
    for (r = 0; r < 5; r++) {
        s_rom = kRoms[r];
        for (s_menu = 0; s_menu < LANGS - 1; s_menu++) {
            s_version.version = "US";
            strcpy(s_version.id, "G8ME01");
            gp->language = 1;
            all(s_rom == PM64_US || s_rom == PM64_PAL, 0);
            for (t = 0; t < 4; t++) {
                static const char* const kDir[] = {"DE", "FR", "SP", "IT"};
                s_dir = kDir[t];
                all(s_rom == PM64_PAL && t < 3, s_rom == PM64_PAL && t < 3 ? t + 1 : 0);
            }
            s_dir = NULL;
            s_version.version = "JP";
            strcpy(s_version.id, "G8MJ01");
            gp->language = 0;
            all(s_rom == PM64_JP, 0);
            s_version.version = "EU";
            strcpy(s_version.id, "G8MP01");
            for (t = 1; t <= 5; t++) { /* English, German, French, Spanish, Italian */
                gp->language = t;
                all(s_rom == PM64_PAL ? t <= 4 : s_rom == PM64_US && t == 1, s_rom == PM64_PAL && t <= 4 ? t - 1 : 0);
            }
            gp->language = 4;
            s_translation = "pt-br"; /* (in Spanish's place) */
            all(0, 0);
            s_translation = NULL;
            cases += 12;
        }
    }
    tattles();
    rom = romTattles();
    variants();
    gender();
    front();
    if (s_fail) {
        printf("pm64_text_test: %d failures\n", s_fail);
        return 1;
    }
    printf("pm64_text_test: OK (%d releases, languages and ROMs x 8 partners x 4 moves, %d badges, %d foods, 150 Tattles' shapes, %d of a "
           "ROM's Tattles)\n",
           cases, portPm64BadgeCount(), portPm64FoodCount(), rom);
    return 0;
}
