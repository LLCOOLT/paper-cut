/* Which sound a menu's place asks for (port/src/common/remake_menu_sfx_pc.c, remake_ui_sfx_pc.c): with the remake's sounds
 * on, with TTYD_REMAKE_UI_SFX=0, with none linked, with a copy that lacks one, and on the second screen. The player is
 * stubbed: it writes down what it is asked to play. Built with the game's own flags.
 * Run with "off" for TTYD_REMAKE_UI_SFX=0 (it is read once), else without. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/remake_menu_sfx.h"
#include "port/companion_menu.h"
#include "port/remake_names.h"
#include "pmario_sound.h"

int gPortCompanionMenu;
static int sBad, sLinked, sHandles;
static const char* sLacks; /* (a sound the copy hasn't) */
static char sPlayed[512];  /* "own KEY" / "gc 0xN", a ";" after each */

static void note(const char* what) {
    strncat(sPlayed, what, sizeof(sPlayed) - strlen(sPlayed) - 1);
    strncat(sPlayed, ";", sizeof(sPlayed) - strlen(sPlayed) - 1);
}
int psndSFXOn(const char* sfx) {
    char b[80];
    if (SFX_NAME_IS_ID(sfx)) {
        snprintf(b, sizeof(b), "gc 0x%x", (unsigned)SFX_NAME_ID(sfx));
    } else {
        snprintf(b, sizeof(b), "gc %s", sfx);
    }
    note(b);
    return 1;
}
const char* rtNameOf(const char* s) { return s; }
/* (the names are known: no key is left in one) */
int rtNameHasKey(const char* s) { (void)s; return 0; }
int portRemakeSfxActive(void) { return sLinked; }
int portRemakeSfxHas(const char* name) { return sLinked && (sLacks == NULL || strcmp(name, sLacks) != 0); }
int portRemakeSfxOwn(const char* name, const char* plain, int like, int volume) {
    char b[80];
    (void)plain;
    (void)like;
    (void)volume;
    if (!portRemakeSfxHas(name)) {
        return -1;
    }
    snprintf(b, sizeof(b), "own %s", name);
    note(b);
    return ++sHandles;
}
void portRemakeUiSfxStop(int handle) { (void)handle; note("stop"); }
void portLogFlushSoon(void) {}
int gPortLowAddresses; /* (no text in the low addresses here: a number is a sound's) */
int portLowWordIsText(uintptr_t word) { (void)word; return 0; }

static void heard(int line, const char* want) {
    if (strcmp(sPlayed, want) != 0) {
        sBad++;
        printf("FAIL %d: \"%s\", not \"%s\"\n", line, sPlayed, want);
    }
    sPlayed[0] = '\0';
}
#define HEARD(want) heard(__LINE__, want)

/* what every place plays when none of the remake's can: the game's, exactly as its code has it */
static void gameOnly(void) {
    WIN_SFX(SFX_NAME_WORD(0x20012), RMS_CHOSEN);
    HEARD("gc 0x20012;");
    WIN_SFX_ONLY(RMS_PAGE_IN);
    HEARD("");
    WIN_SFX_NAMED("SFX_X", RMS_CHOSEN);
    HEARD("gc SFX_X;");
    portMenuSfxTab(2);
    HEARD("gc 0x20032;gc 0x20031;");
    portMenuSfxSorted(0);
    HEARD("gc 0x20012;");
    portMenuSfxPartner(3, 0x20012);
    HEARD("gc 0x20012;");
    portMenuSfxStar(1);
    HEARD("");
    /* a step that can't go further still sounds in the game, held or not */
    portMenuSfxFrom(0, 0);
    portMenuSfxStep(0x20005, 0, RMS_LIST, RMS_LIST_END);
    HEARD("gc 0x20005;");
    portMenuSfxHelp("text", 6, 0);
    portMenuSfxHelp(NULL, 0, 0);
    HEARD("");
    portMenuSfxPower(100, 200);
    HEARD("");
    if (portMenuSfxPaid(1, 5, 4) != 0) { /* (the caller plays the game's tick) */
        sBad++;
        printf("FAIL: paid without the remake's\n");
    }
    portMenuSfxMousePlay(SFX_NAME_WORD(0x20005), RMS_LIST);
    HEARD("gc 0x20005;");
}

int main(int argc, char** argv) {
    int i;
    if (argc > 1 && strcmp(argv[1], "off") == 0) {
        putenv("TTYD_REMAKE_UI_SFX=0");
        sLinked = 1;
        gameOnly();
        printf("remake_menu_sfx_test off: %s\n", sBad ? "FAILED" : "all passed");
        return sBad != 0;
    }
    /* unlinked */
    sLinked = 0;
    gameOnly();

    /* linked, on: each place its own, none of the game's under it */
    sLinked = 1;
    WIN_SFX(SFX_NAME_WORD(0x20012), RMS_CHOSEN);
    HEARD("own " RMS_CHOSEN ";");
    WIN_SFX_ONLY(RMS_PAGE_IN);
    HEARD("own " RMS_PAGE_IN ";");
    WIN_SFX_NAMED("SFX_X", RMS_CHOSEN);
    HEARD("own " RMS_CHOSEN ";");
    portMenuSfxTab(2);
    HEARD("own #h746bbae46c0c56bb;");
    portMenuSfxTab(3);
    HEARD("own #h2c6c11e63e00508f;");
    portMenuSfxSorted(0);
    HEARD("own #hf05beff360031a38;");
    portMenuSfxPartner(1, 0x20012);
    HEARD("own #hc5299044747ce365;own #hc6fa706fd1334169;");
    portMenuSfxPartner(12, 0x20012); /* (another game's) */
    HEARD("own #hc5299044747ce365;");
    portMenuSfxMousePlay(SFX_NAME_WORD(0x20005), RMS_LIST);
    HEARD("own " RMS_LIST ";");
    portMenuSfxMousePlay(SFX_NAME_WORD(0x20005), NULL);
    HEARD("gc 0x20005;");
    /* a list: moved; its end once on a fresh press, never over and over while held */
    portMenuSfxFrom(0, 1);
    portMenuSfxStep(0x20005, 1, RMS_LIST, RMS_LIST_END);
    HEARD("own " RMS_LIST ";");
    portMenuSfxFrom(0, 1);
    portMenuSfxStep(0x20005, 0, RMS_LIST, RMS_LIST_END);
    HEARD("own " RMS_LIST_END ";");
    for (i = 0; i < 9; i++) {
        portMenuSfxFrom(0, 0);
        portMenuSfxStep(0x20005, 0, RMS_LIST, RMS_LIST_END);
    }
    HEARD("");
    /* the help box: a long text comes, a page on and at rest at the last, it goes */
    portMenuSfxHelp("text", 6, 0);
    HEARD("own " RMS_HELP_ON ";");
    portMenuSfxHelpTurn(1);
    for (i = 0; i < 20; i++) {
        portMenuSfxHelp(sPlayed + 511, 6, 4); /* (another text: the turn is dropped) */
    }
    HEARD("own " RMS_HELP_DOWN ";");
    portMenuSfxHelpTurn(1);
    for (i = 0; i < 20; i++) {
        portMenuSfxHelp(sPlayed + 511, 6, 4);
    }
    HEARD("own " RMS_HELP_DOWN ";own " RMS_HELP_LAST ";");
    portMenuSfxHelp(NULL, 0, 0);
    HEARD("own " RMS_HELP_OFF ";");
    /* a sound that goes on: begun once, stopped once */
    portMenuSfxHold(RMS_MAIL_TEXT, 1);
    portMenuSfxHold(RMS_MAIL_TEXT, 1);
    portMenuSfxHold(RMS_MAIL_TEXT, 0);
    portMenuSfxHold(RMS_MAIL_TEXT, 0);
    HEARD("own " RMS_MAIL_TEXT ";stop;");
    /* the bar's lamps: only as one lights or goes out */
    portMenuSfxPower(110, 190);
    HEARD("");
    portMenuSfxPower(190, 200);
    HEARD("own #hd2a6706dc91de5e4;");
    portMenuSfxPower(200, 190);
    HEARD("own #h723d54c2940021f0;");
    if (portMenuSfxPaid(1, 5, 5) != 1 || portMenuSfxPaid(1, 5, 4) != 1) {
        sBad++;
        printf("FAIL: paid with the remake's\n");
    }
    HEARD("own " RMS_PAY_SHINE ";");

    /* a copy without one of them: the game's there */
    sLacks = RMS_CHOSEN;
    WIN_SFX(SFX_NAME_WORD(0x20012), RMS_CHOSEN);
    HEARD("gc 0x20012;");
    sLacks = "#h746bbae46c0c56bb";
    portMenuSfxTab(2);
    HEARD("gc 0x20032;gc 0x20031;");
    sLacks = NULL;

    /* the second screen's menu is silent */
    gPortCompanionMenu = 1;
    WIN_SFX_ONLY(RMS_CHOSEN);
    portRemakeUiSfx(RMS_CHOSEN, 0x20012);
    HEARD("");
    printf("remake_menu_sfx_test: %s\n", sBad ? "FAILED" : "all passed");
    return sBad != 0;
}
