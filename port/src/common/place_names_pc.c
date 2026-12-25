/* Place names (port/include/port/place_names.h, GitHub #84): the settings, the remake's names for the places it
 * renames, the rooms that are a place of their own, and a place's name as Paper Cut's own text shows it. */
#include "port/labs.h"
#include "port/place_names.h"
#include "port/remake_names.h"
#include "port/remake_text.h"
#include "port/remake_text_lang.h"
#include "port/remake_vivian.h"
#include "port/settings.h"
#include "port/text_language.h"
#include "port/tr.h"
#include "port/translations.h"
#include "driver/msgdrv.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <string.h>

/* The game's own English names of the areas whose names the Journal gives (menu_monosiri_<code>), the GameCube
 * game's words: the remake's English for the same area is compared with them, so the areas it renamed are found
 * when a remake is linked, not listed here. */
typedef struct DiscName {
    const char* code;
    const char* english;
} DiscName;

static const DiscName kDisc[] = {
    {"aji", "X-Naut Fortress"},  {"bom", "Fahr Outpost"},        {"dou", "Pirate's Grotto"},
    {"eki", "Riverside Station"}, {"gon", "Hooktail Castle"},     {"gor", "Rogueport"},
    {"gra", "Twilight Trail"},   {"hei", "Petal Meadows"},       {"hom", "Riverside Station"},
    {"hou", "Flurrie's House"},  {"jin", "Creepy Steeple"},      {"las", "Palace of Shadow"},
    {"moo", "The Moon"},         {"mri", "The Great Tree"},      {"muj", "Keelhaul Key"},
    {"nok", "Petalburg"},        {"pik", "Poshley Heights"},     {"rsh", "Excess Express"},
    {"sin", "Poshley Sanctum"},  {"stn", "Shhwonk Fortress"},    {"tik", "Rogueport Sewers"},
    {"tou", "Glitzville"},       {"usu", "Twilight Town"},       {"win", "Boggly Woods"},
};
#define DISC_NAMES ((int)(sizeof(kDisc) / sizeof(kDisc[0])))

/* "area_banner_every": Off, Banner, Small sign (PORT_PLACE_ENTRY_*), PORT_PLACE_ENTRY_AUTO until the player picks
 * (never written to settings.txt: a file from before 0.7.1, where it was off, reads so too). Off while the
 * Experimental feature place_names is. */
int portAreaBannerChoice(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("area_banner_every", PORT_PLACE_ENTRY_AUTO, PORT_PLACE_ENTRY_AUTO,
                                  PORT_PLACE_ENTRY_SIGN);
    }
    return sOn != NULL && portLabOn("place_names") ? *sOn : PORT_PLACE_ENTRY_OFF;
}

int portAreaBannerEvery(void) {
    return portAreaBannerChoice() == PORT_PLACE_ENTRY_BANNER;
}

int portAreaBannerMore(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("area_banner_more", 1, 0, 1);
    }
    return sOn != NULL && *sOn != 0 && portLabOn("place_names");
}

/* Remake rules > Scenes and text > Remake place names (key remake_place_names, on by default): the places the remake
 * renamed go by its names, in the language played, from the player's own linked remake. Its names are read from its text
 * when asked (portRemakePlaceText), which areas it renamed found by comparing its English with the game's (kDisc).
 * Without the remake linked the game's own names stay, but for the one below. */
int portRemakePlaceNames(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("remake_place_names", 1, 0, 1);
    }
    return sOn != NULL && *sOn != 0;
}

/* The one name kept here, by the project owner's decision (2026-12-24): the sewers are "Rogueport Underground" without
 * a linked remake too, as 0.6.0 and 0.7.0 showed them. No other name of the remake's goes here. Only English says
 * "Sewers": the Japanese and European texts' own names already say underground, and stay (portPlaceNameMsg). */
static const char kSewers[] = "Rogueport Sewers", kUnderground[] = "Rogueport Underground";

/* the language of the game's own text, as portTrLanguage counts: the Japanese release's, the European one's Text
 * language, the US one's (the European disc's where it shows that); the player's own translation: the menu's */
static int textLanguage(void) {
    const char* dir;
    if (portTranslationActive() != NULL) {
        return portTrLanguage();
    }
    if (PORT_GAME_ID[3] == 'J') {
        return 5;
    }
    if (PORT_GAME_ID[3] == 'P') {
        return gp != NULL && gp->language >= 1 && gp->language <= 5 ? (int)gp->language - 1 : 0;
    }
    dir = portTextLanguageDir();
    return dir == NULL ? 0 : !strcmp(dir, "DE") ? 1 : !strcmp(dir, "FR") ? 2 : !strcmp(dir, "SP") ? 3
         : !strcmp(dir, "IT") ? 4 : 0;
}

/* a place's name beside Paper Cut's own (the banners, the exit signs: portPlaceGameName): the text's language, unless
 * that is English, then the menu's */
static int shownLanguage(void) {
    const int text = textLanguage();
    return text != 0 ? text : portTrLanguage();
}

/* the remake's language number for one of portTrLanguage's (one the remake has no folder in: English) */
static int remakeLang(int menu, int* exact) {
    static const signed char kMap[12] = {PORT_REMAKE_LANG_EN, PORT_REMAKE_LANG_DE, PORT_REMAKE_LANG_FR,
                                         PORT_REMAKE_LANG_ES, PORT_REMAKE_LANG_IT, PORT_REMAKE_LANG_JA,
                                         -1,                  -1,                  -1,
                                         PORT_REMAKE_LANG_NL, PORT_REMAKE_LANG_ZH_CN, PORT_REMAKE_LANG_KO};
    const int lang = menu >= 0 && menu < 12 ? kMap[menu] : -1;
    *exact = lang >= 0;
    return lang >= 0 ? lang : PORT_REMAKE_LANG_EN;
}

/* the remake's texts can be asked: it is linked and its files' names are read. Right after linking the names are still
 * being made while the folder counts as linked already: a place asked for then has no answer yet, which is not "no
 * name" (it was kept as that, and the map said "Rogueport Sewers" for the rest of the session) */
static int remakeAnswers(void) {
    return portRemakeVivianLinked() && rtNamesReady();
}

/* does the remake rename this area? (its English name differs from the game's, and is not an area the remake made of
 * the game's name: Glitzville stays the town where it split the Glitz Pit off). 1 yes, 0 no; looked at again when the
 * link changes or its names are read again */
static int renamedIn(int i) {
    static signed char sState[DISC_NAMES]; /* 0 not looked, 1 renamed, 2 not */
    static int sLinked = -1;
    char en[96], other[96], label[40];
    const int linked = remakeAnswers();
    if (linked != sLinked) {
        memset(sState, 0, sizeof(sState));
        sLinked = linked;
    }
    if (!linked) {
        return 0;
    }
    if (sState[i] == 0) {
        sState[i] = 2;
        snprintf(label, sizeof(label), "menu_monosiri_%s", kDisc[i].code);
        if (portRemakePlaceText(label, PORT_REMAKE_LANG_EN, en, sizeof(en)) > 0 && strcmp(en, kDisc[i].english) != 0) {
            PortRemakeMsbt* m = portRemakeMsbtLoad(PORT_REMAKE_LANG_EN, "global");
            int n, k, split = 0;
            for (k = 0, n = m != NULL ? portRemakeMsbtCount(m) : 0; k < n && !split; k++) {
                char name[64];
                if (portRemakeMsbtLabelOf(m, k, name, sizeof(name)) > 0 && strncmp(name, "menu_monosiri_", 14) == 0 &&
                    strcmp(name, label) != 0 && portRemakeMsbtText(m, k, PORT_REMAKE_TAGS_DROP, other, sizeof(other)) > 0) {
                    split = strcmp(other, kDisc[i].english) == 0;
                }
            }
            portRemakeMsbtFree(m);
            if (!split) {
                sState[i] = 1;
            }
        }
    }
    return sState[i] == 1;
}

/* the remake's name for area i in language (portTrLanguage's numbers; UTF-8), or NULL; *exact 0 when it is the
 * English one (a language the remake has no folder in) */
static const char* remakeNameAt(int i, int language, int* exact) {
    static char sName[DISC_NAMES][3][96]; /* English, the text's language, another (the menu's) */
    static signed char sLang[DISC_NAMES][3];
    static signed char sGot[DISC_NAMES][3]; /* 0 not looked, 1 found, 2 none */
    static int sLinked = -1;
    int lang, slot, ok;
    const int linked = remakeAnswers();
    if (linked != sLinked) {
        memset(sGot, 0, sizeof(sGot));
        sLinked = linked;
    }
    if (!portRemakePlaceNames() || !renamedIn(i)) {
        return NULL;
    }
    lang = remakeLang(language, &ok);
    *exact = ok;
    slot = lang == PORT_REMAKE_LANG_EN ? 0 : language == textLanguage() ? 1 : 2;
    if (sGot[i][slot] == 0 || sLang[i][slot] != lang) {
        char label[40];
        snprintf(label, sizeof(label), "menu_monosiri_%s", kDisc[i].code);
        sGot[i][slot] = portRemakePlaceText(label, lang, sName[i][slot], sizeof(sName[i][slot])) > 0 ? 1 : 2;
        sLang[i][slot] = (signed char)lang;
    }
    return sGot[i][slot] == 1 ? sName[i][slot] : NULL;
}

static int discIndex(const char* area) {
    int i;
    for (i = 0; area != NULL && i < DISC_NAMES; i++) {
        if (strncmp(area, kDisc[i].code, 3) == 0 && (area[3] == '\0' || area[3] == '_')) {
            return i;
        }
    }
    return -1;
}

const char* portPlaceNameRemakeArea(const char* area) {
    int exact = 1, i = discIndex(area);
    const char* name = i >= 0 ? remakeNameAt(i, textLanguage(), &exact) : NULL;
    return name != NULL && !exact ? portTr(name) : name;
}

/* name (UTF-8) in the game's encoding; a menu language the remake has no folder in: its English, in the menu's
 * translation where Paper Cut has one */
static const char* gameForm(const char* name, int exact) {
    static char sBuf[4][128];
    static int sNext;
    char* out = sBuf[sNext++ & 3];
    if (!exact) {
        const char* tr = portTrGame(name);
        if (tr != NULL && strcmp(tr, name) != 0) {
            return tr;
        }
    }
    portTextForGame(name, out, sizeof(sBuf[0]));
    return out;
}

static const char* remakeGame(const char* area, int language) {
    int exact = 1, i = discIndex(area);
    const char* name = i >= 0 ? remakeNameAt(i, language, &exact) : NULL;
    return name != NULL ? gameForm(name, exact) : NULL;
}

const char* portPlaceNameRemakeGame(const char* area) {
    return remakeGame(area, textLanguage());
}

const char* portPlaceNameRemakeShown(const char* area) {
    return remakeGame(area, shownLanguage());
}

const char* portPlaceNameMsg(const char* tag) {
    static int sLooking; /* (the text's own name asked for, below) */
    const char* name;
    if (sLooking || tag == NULL || strncmp(tag, "menu_monosiri_", 14) != 0 || strlen(tag) != 17) {
        return NULL;
    }
    name = portPlaceNameRemakeGame(tag + 14);
    if (name == NULL && strcmp(tag + 14, "tik") == 0 && portRemakePlaceNames()) {
        /* (a mod's name for it, or another language's, stays) */
        sLooking = 1;
        if (portMsgHas(tag) && strcmp(msgSearch(tag), kSewers) == 0) {
            name = kUnderground; /* (English, as the text's other names) */
        }
        sLooking = 0;
    }
    return name;
}

const char* portPlaceNameEnglish(const char* english) {
    int i, exact;
    for (i = 0; english != NULL && i < DISC_NAMES; i++) {
        if (strcmp(english, kDisc[i].english) == 0) {
            const char* name = remakeNameAt(i, portTrLanguage(), &exact);
            if (name != NULL) {
                return name;
            }
        }
    }
    if (english != NULL && strcmp(english, kSewers) == 0 && portRemakePlaceNames()) {
        return kUnderground;
    }
    return english;
}

const char* portPlaceNameGame(const char* english) {
    int i, exact = 1;
    for (i = 0; english != NULL && i < DISC_NAMES; i++) {
        if (strcmp(english, kDisc[i].english) == 0) {
            const char* name = remakeNameAt(i, portTrLanguage(), &exact);
            if (name != NULL) {
                return gameForm(name, exact);
            }
        }
    }
    /* (portPlaceNameEnglish: never the remake's here) */
    return portTrGame(portPlaceNameEnglish(english));
}

typedef struct RoomPlace {
    const char* map;     /* one room */
    const char* code;    /* the place it is (menu_monosiri_<code> where the game names it) */
    const char* english; /* its English name, as the US release's text has it (Paper Cut's for Bowser's Castle) */
} RoomPlace;

/* the rooms that are a place of their own inside an area (port/src/aurora/place_names_aurora.c's banner rows for
 * them, and explore_aids_pc.c's exit signs, go by these) */
static const RoomPlace kRoomPlaces[] = {
    {"hei_07", "stn", "Shhwonk Fortress"}, {"hei_08", "stn", "Shhwonk Fortress"},
    {"hei_09", "stn", "Shhwonk Fortress"}, {"hei_10", "stn", "Shhwonk Fortress"},
    {"hei_11", "stn", "Shhwonk Fortress"}, {"hei_12", "stn", "Shhwonk Fortress"},
    {"win_04", "hou", "Flurrie's House"},  {"win_05", "hou", "Flurrie's House"},
    {"pik_02", "sin", "Poshley Sanctum"},  {"pik_03", "sin", "Poshley Sanctum"},
    {"kpa_00", "kpa", "Bowser's Castle"},  {"kpa_01", "kpa", "Bowser's Castle"},
};
#define ROOM_PLACES ((int)(sizeof(kRoomPlaces) / sizeof(kRoomPlaces[0])))

const char* portPlaceRoomPlace(const char* map, const char** english) {
    int i;
    for (i = 0; map != NULL && i < ROOM_PLACES; i++) {
        if (strncmp(map, kRoomPlaces[i].map, 6) == 0 && (map[6] == '\0' || map[6] == '_')) {
            if (english != NULL) {
                *english = kRoomPlaces[i].english;
            }
            return kRoomPlaces[i].code;
        }
    }
    return NULL;
}

const char* portPlaceGameName(const char* code, const char* english) {
    char tag[32];
    if (code != NULL && strlen(code) == 3) {
        snprintf(tag, sizeof(tag), "menu_monosiri_%s", code);
        if (portMsgHas(tag)) {
            const char* own = msgSearch(tag);
            const int renamed = textLanguage() == 0 && portPlaceNameMsg(tag) != NULL; /* (an English new name) */
            /* (the game's own name, as its text has it, unless that text is the English: then Paper Cut's, which is
             * the menu language's; a Japanese, European or translated text's name is that language's own) */
            if (english == NULL || (strcmp(own, english) != 0 && !renamed)) {
                return own;
            }
        }
    }
    return english != NULL ? portPlaceNameGame(english) : NULL;
}

/* Paper Cut's own rooms stand on sewer maps ("tik_..."): their own names, never the area's */
const char* portPlaceNameOwnRoom(const char* map) {
    static const char* const kOwn[][2] = {
        {"tik_hv", "Star Haven"}, {"tik_t0", "Trophy room"}, {"tik_t1", "Screening room"}};
    int i;
    for (i = 0; map != NULL && i < (int)(sizeof(kOwn) / sizeof(kOwn[0])); i++) {
        if (strcmp(map, kOwn[i][0]) == 0) {
            return kOwn[i][1];
        }
    }
    return NULL;
}
