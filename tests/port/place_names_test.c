/* place_names_test: the remake's place names right after its folder is linked (port/src/common/place_names_pc.c). The
 * folder counts as linked while its files' names are still being read: a place asked for then has the game's name, and
 * the remake's as soon as the names are there (both answers were kept as "none" for the session). Run by CTest. */
#include "../../port/src/common/place_names_pc.c"

static int sLinked, sReady, sLang, sAsked, sBad;
static int sOn = 1;
static const char* sTextDir; /* the US release's Text language (the European disc's folder), NULL English */
static GlobalWork sWork;
GlobalWork* gp = &sWork; /* (the European release's: gp->language) */

/* the game's own text: German, or English */
static void textGerman(int on) {
    sTextDir = on ? "DE" : NULL;
    sWork.language = on ? 2 : 1;
}

int portRemakeVivianLinked(void) { return sLinked; }
int rtNamesReady(void) { return sReady; }
int portTrLanguage(void) { return sLang; }
const char* portTextLanguageDir(void) { return sTextDir; }
const PortTranslationInfo* portTranslationActive(void) { return NULL; }
const char* portTr(const char* english) { return english; }
int portLabOn(const char* key) { (void)key; return 1; }
int* portSettingsDeclare(const char* key, int def, int min, int max) {
    (void)key; (void)def; (void)min; (void)max;
    return &sOn;
}
int portRemakePlaceText(const char* label, int lang, char* out, size_t size) {
    sAsked++;
    if (!sLinked || !sReady || strcmp(label, "menu_monosiri_tik") != 0) {
        return 0; /* (as remake_text_lang.cpp: nothing before the names are ready) */
    }
    return snprintf(out, size, "%s", lang == PORT_REMAKE_LANG_EN ? "New name" : lang == PORT_REMAKE_LANG_DE ? "Neuer Name" : "Nombre nuevo");
}
PortRemakeMsbt* portRemakeMsbtLoad(int lang, const char* file) { (void)lang; (void)file; return NULL; }
void portRemakeMsbtFree(PortRemakeMsbt* m) { (void)m; }
int portRemakeMsbtCount(const PortRemakeMsbt* m) { (void)m; return 0; }
int portRemakeMsbtLabelOf(const PortRemakeMsbt* m, int i, char* out, size_t size) {
    (void)m; (void)i; (void)out; (void)size;
    return 0;
}
int portRemakeMsbtText(const PortRemakeMsbt* m, int i, int mode, char* out, size_t size) {
    (void)m; (void)i; (void)mode; (void)out; (void)size;
    return 0;
}
const char* portTrGame(const char* english) {
    return sLang == 3 && strcmp(english, "Rogueport Underground") == 0 ? "Subsuelo" : english;
}
void portTextForGame(const char* utf8, char* out, size_t size) { snprintf(out, size, "%s", utf8); }
static const char* sText = "Rogueport Sewers"; /* the text's own name for the sewers */
int portMsgHas(const char* tag) { return strcmp(tag, "menu_monosiri_tik") == 0; }
/* (as msgdrv.c's: the hook first, so the text's own name is only seen while the hook asks for it) */
const char* msgSearch(const char* tag) {
    const char* name = portPlaceNameMsg(tag);
    return name != NULL ? name : portMsgHas(tag) ? sText : tag;
}

static void check(int ok, const char* what) {
    if (!ok) {
        sBad++;
    }
    printf("%s: %s\n", ok ? "ok" : "FAILED", what);
}

static int is(const char* want) {
    const char* name = portPlaceNameRemakeGame("tik");
    return want == NULL ? name == NULL : name != NULL && strcmp(name, want) == 0;
}

static int shown(const char* want) {
    const char* name = portPlaceNameRemakeShown("tik");
    return want == NULL ? name == NULL : name != NULL && strcmp(name, want) == 0;
}
static int banner(const char* want) { return strcmp(portPlaceGameName("tik", "Rogueport Sewers"), want) == 0; }

static int said(const char* want) { return strcmp(msgSearch("menu_monosiri_tik"), want) == 0; }

int main(void) {
    int asked, kept;
    if (PORT_GAME_ID[3] == 'J') {
        printf("place_names_test: skipped (the Japanese release has one text)\n");
        return 0;
    }
    textGerman(0);
    check(said("Rogueport Underground") && strcmp(portPlaceNameEnglish("Rogueport Sewers"), "Rogueport Underground") == 0,
          "nothing linked: the sewers are Rogueport Underground");
    check(strcmp(portPlaceNameEnglish("Rogueport"), "Rogueport") == 0 && portPlaceNameMsg("menu_monosiri_gor") == NULL,
          "and no other place is renamed");
    sLang = 3;
    check(said("Rogueport Underground"), "Spanish menus over an English text: the text's language");
    check(banner("Subsuelo"), "and Paper Cut's own banner in the menus' language, as every other place there");
    sLang = 0;
    sText = "Katakomben";
    check(said("Katakomben"), "a text whose own name isn't the English one keeps it");
    sText = "Rogueport Sewers";
    sOn = 0;
    check(said("Rogueport Sewers") && strcmp(portPlaceNameEnglish("Rogueport Sewers"), "Rogueport Sewers") == 0,
          "turned off: the game's name");
    sOn = 1;
    check(is(NULL), "nothing linked: the game's name");
    sLinked = 1;
    check(is(NULL) && is(NULL), "linked, the names still being read: the game's name");
    sReady = 1;
    check(is("New name"), "the names read: the remake's name in the same session");
    check(strcmp(portPlaceNameEnglish("Rogueport Sewers"), "New name") == 0, "Paper Cut's own text too");
    check(said("New name"), "the linked remake's own text goes first");
    asked = sAsked;
    check(is("New name") && sAsked == asked, "found once, then kept");
    kept = portPlaceNameRemakeGame("gor") == NULL;
    asked = sAsked;
    kept = kept && portPlaceNameRemakeGame("gor") == NULL && sAsked == asked;
    check(kept, "a place not renamed is kept as that once the names are read");
    sReady = 0; /* (another folder: its names are read again) */
    check(is(NULL), "the names being read again: the game's name");
    sLang = 3;
    sReady = 1;
    check(is("New name") && said("New name"), "and the remake's again after: English beside an English text, Spanish menus or not");
    check(shown("Nombre nuevo") && banner("Nombre nuevo"), "the banner in the menus' language");
    textGerman(1);
    check(is("Neuer Name") && said("Neuer Name") && shown("Neuer Name"), "a German text: German in both");
    textGerman(0);
    sLinked = 0;
    check(is(NULL), "unlinked: the game's name");
    printf("place_names_test: %d failed\n", sBad);
    return sBad != 0;
}
