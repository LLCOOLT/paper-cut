/* shown_text_test: the text on the screen may be in another language than the release's own number says (the US release
 * with the European disc's text: port/src/common/shown_text_pc.c). Doopliss's name as that text teaches it is right on
 * the name-entry screen, with the release's own (restorations_pc.c portEvtNameAnswer), and a text pack's alone; the
 * text's own item and count markers are filled in (src/event/evt_msg.c evtMsgFmtStr, evtMsgFmtInt). Run by CTest.
 * What evt_msg.c and restorations_pc.c name beside that is in shown_text_stubs.c. */
#ifndef PORT_STATE_DATA /* (port_prefix.h's, which this test is built without) */
#define PORT_STATE_DATA
#endif
#ifndef __fabsf
#define __fabsf(x) fabsf(x)
#endif
#include <math.h>
#include "../../port/src/common/shown_text_pc.c"
#define PORT_MODS 1 /* (a text pack's messages) */
#include "../../port/src/common/restorations_pc.c"
#undef PORT_MODS
#include "../../src/event/evt_msg.c"

static GlobalWork sWork;
GlobalWork* gp = &sWork;
const char* language_dir[8] = {"JP", "US", "DE", "FR", "SP", "IT", "UK", "US"};
static const char* sTextDir; /* the US release's Text language (the European disc's folder), NULL English */
static const char* sPack;    /* a text pack's pc_doopliss_name */
static const char* sName;    /* btl_un_rampell in the shown text */
static EvtWord sOut;
static int sBad;

const char* portTextLanguageDir(void) { return sTextDir; }
const char* portModMsgSearch(const char* tag, const char* dir) {
    (void)dir;
    return strcmp(tag, "pc_doopliss_name") == 0 ? sPack : NULL;
}
const char* msgSearch(const char* tag) { return strcmp(tag, "btl_un_rampell") == 0 ? sName : tag; }
void portTextCopied(const char* to, const char* from, const char* from2) { (void)to; (void)from; (void)from2; }
EvtWord evtGetValue(EventEntry* event, EvtWord index) { (void)event; return index; }
EvtWord evtSetValue(EventEntry* event, EvtWord index, EvtWord value) {
    (void)event;
    (void)index;
    return sOut = value;
}

static void check(int ok, const char* what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    sBad += !ok;
}

/* the script's own test: IF_STR_EQUAL(LW(0), LW(2)) after portEvtNameAnswer */
static int right(const char* typed, const char* own) {
    static EventEntry ev;
    static EvtWord args[3];
    args[0] = (EvtWord)typed;
    args[1] = (EvtWord)own;
    ev.args = args;
    portEvtNameAnswer(&ev, 1);
    return strcmp(typed, (const char*)sOut) == 0;
}

#if VERSION >= VERSION_US
static void fillStr(const char* text, const char* name, const char* want) {
    char buf[0xA00];
    snprintf(buf, sizeof(buf), "%s", text);
    evtMsgFmtStr(buf, name);
    printf("%s: %s + %s = %s\n", strcmp(buf, want) == 0 ? "ok" : "FAIL", text, name, buf);
    sBad += strcmp(buf, want) != 0;
}

static void fillInt(const char* text, int count, const char* want) {
    char buf[0xA00];
    snprintf(buf, sizeof(buf), "%s", text);
    evtMsgFmtInt(buf, count);
    printf("%s: %s + %d = %s\n", strcmp(buf, want) == 0 ? "ok" : "FAIL", text, count, buf);
    sBad += strcmp(buf, want) != 0;
}

#endif

/* the shown text in a language: the European disc's on the US release, the European release's own there */
static void shown(int language) {
    static const char* const kDir[6] = {NULL, NULL, "DE", "FR", "SP", "IT"};
    static const char* const kName[6] = {NULL, "Doopliss", "Rumpel", "Rumpel", "Rumpel", "Rampel"};
    const int eu = PORT_GAME_ID[3] == 'P';
    sTextDir = eu ? NULL : kDir[language];
    sWork.language = eu ? language : 1;
    sName = kName[language];
}

int main(void) {
#if VERSION < VERSION_US /* (the Japanese release: one language, its own rules in the scripts) */
    sWork.language = 0;
    sName = "Name";
    check(portShownLanguage("<AN_ITEM>") == 0, "Japanese");
    check(right("Name", "Name") && !right("Mario", "Name"), "the release's answer alone");
    (void)shown;
    return sBad != 0;
#else
    static const char* const kLang[6] = {"", "English", "German", "French", "Spanish", "Italian"};
    const int eu = PORT_GAME_ID[3] == 'P';
    char what[128];
    int i;
    for (i = 1; i <= 5; i++) {
        const char* own;
        shown(i);
        own = !eu ? "Doopliss" : sName;
        snprintf(what, sizeof(what), "%s text: its language is %d", kLang[i], i);
        check(portShownLanguage(NULL) == i, what);
        snprintf(what, sizeof(what), "%s text: %s is the answer", kLang[i], sName);
        check(right(sName, own), what);
        snprintf(what, sizeof(what), "%s text: the release's own %s too", kLang[i], own);
        check(right(own, own), what);
        snprintf(what, sizeof(what), "%s text: a wrong name isn't", kLang[i]);
        check(!right("Mario", own), what);
    }
    shown(1);
    check(!right("Rumpel", "Doopliss"), "English text: another language's name isn't, as in the original");
    sPack = "Newname";
    check(right("Newname", "Doopliss") && !right("Doopliss", "Doopliss"), "a text pack's name alone");
    sPack = "";
    check(right("Doopliss", "Doopliss"), "a pack with an empty one: the release's");
    sPack = NULL;

    shown(1);
    fillStr("You want <AN_ITEM>?", "Ice Storm", "You want an Ice Storm?");
    fillInt("<NUM> coin<S>", 2, "2 coins");
    shown(2);
    fillStr("<einen_ITEM>?", "<M>Pilz", "einen <M>Pilz?");
    fillStr("<Ein_ITEM>!", "<F>Blume", "Eine <F>Blume!");
    fillStr("mit <einem_ITEM>", "<F>Blume", "mit einer <F>Blume");
    fillStr("<ein_ITEM>", "<PL>Chips", "<PL>Chips"); /* (the European release's seventh form: no article) */
    fillStr("<Einen> <ITEM>", "<N>Ei", "Ein  <N>Ei");
    fillInt("<NUM> <COIN>", 1, "1 M\xFCnze");
    fillInt("<NUM> <COIN>", 5, "5 M\xFCnzen");
    fillInt("<NUM> <POINT>", 5, "5 Punkte");
    fillStr("<AN_ITEM>", "Ice Storm", "an Ice Storm"); /* (an English line in the German text) */
    shown(3);
    fillStr("<Un_ITEM>", "<F>Fleur", "Une <F>Fleur");
    fillStr("<un_ITEM>", "<PLdes>Chips", "des <PLdes>Chips");
    fillInt("<NUM> pi\xE8" "ce<S>", 5, "5 pi\xE8" "ces");
    shown(4);
    fillStr("<un_ITEM>", "<PLunas>Setas", "unas <PLunas>Setas");
    shown(5);
    fillStr("<ITEM>", "Fungo", "Fungo");
    fillInt("<NUM> <COIN>", 5, "5 monete");
    printf("shown_text_test: %d failed\n", sBad);
    return sBad != 0;
#endif
}
