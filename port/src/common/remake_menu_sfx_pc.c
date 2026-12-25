/* Remake sound effects: the menus' own sounds (port/include/port/remake_menu_sfx.h). Drawing's side only: nothing here
 * is written to the game's state, and nothing of the game's random numbers is used. */
#include <stdio.h>
#include <string.h>

#include "port/companion_menu.h"
#include "port/remake_menu_sfx.h"
#include "pmario_sound.h"

/* the tabs: Mario, Party, Items, Badges, Journal, Settings (and Paper Cut's own tabs) */
static const char* const kTab[6] = {
    "#ha9622b418398c6a8",
    "#h89b6ac10a09550c8",
    "#h746bbae46c0c56bb",
    "#h2c6c11e63e00508f",
    "#hda8e09d269acf6f1",
    "#h16d48df5a8c625cd"};
/* the sort window's kinds: items, Important Things, badges, badges worn, the badge, recipe and Tattle logs, letters */
static const char* const kSorted[8] = {
    "#hf05beff360031a38",
    "#h6a1ee0ae02196603",
    "#hec0a8119bc38a18c",
    "#hec0a8119bc38a18c",
    "#h9f9dfb8ac3e56204",
    "#h85987df9521dce49",
    "#h67580512b5807ba9",
    "#hff5bceccd26c612e"};
/* the partners as the game numbers them, and the sound with every one of them */
static const char* const kPartner[7] = {
    "#hc6fa706fd1334169",
    "#hc8021b88e6218446",
    "#he3cb35acdbc65ade",
    "#h5d3c2806120c5c43",
    "#h1341a3b2adbfcfb6",
    "#hb31e44238073ab25",
    "#he2dc1c63d6d500c2"};
#define PARTNER_ANY "#hc5299044747ce365"
/* the Crystal Stars by chapter */
static const char* const kStar[7] = {
    "#ha08d2af67597e8e2",
    "#h9f13a37613b8f862",
    "#hbd86e7aeae721ed8",
    "#hcbd19ee7fd77741a",
    "#h27d788c73e4a673c",
    "#h7a667d9e51d6b717",
    "#h054941a27d07ba0c"};
/* the Star Power bar's lamps, 1 to 8 */
static const char* const kLampOn[8] = {
    "#hd2a6736dc91deafd",
    "#hd2a6706dc91de5e4",
    "#hd2a6716dc91de797",
    "#hd2a66e6dc91de27e",
    "#hd2a66f6dc91de431",
    "#hd2a66c6dc91ddf18",
    "#hd2a66d6dc91de0cb",
    "#hd2a66a6dc91ddbb2"};
static const char* const kLampOff[8] = {
    "#h723d57c294002709",
    "#h723d54c2940021f0",
    "#h723d55c2940023a3",
    "#h723d5ac294002c22",
    "#h723d5bc294002dd5",
    "#h723d58c2940028bc",
    "#h723d59c294002a6f",
    "#h723d5ec2940032ee"};
#define HELP_REST 8 /* frames after a page of the help is turned (ours: ours turns at once) */

static struct {
    int from, fresh;
    const char* mouse;
} sStep;

void portMenuSfxFrom(int now, int fresh) {
    sStep.from = now;
    sStep.fresh = fresh;
}

void portMenuSfxStep(int gcSound, int now, const char* key, const char* end) {
    const int from = sStep.from;
    sStep.from = now;
    if (from != now || !portRemakeUiSfxHas(end)) {
        portRemakeUiSfx(key, gcSound);
    } else if (sStep.fresh) {
        portRemakeUiSfx(end, gcSound);
    }
}

void portMenuSfxMouse(const char* key) { sStep.mouse = key; }

const char* portMenuSfxMouseTake(void) {
    const char* key = sStep.mouse;
    sStep.mouse = NULL;
    return key;
}

void portMenuSfxMousePlay(const char* sfx, const char* key) {
    if (sfx == NULL) {
        return;
    }
    if (key != NULL && SFX_NAME_IS_ID(sfx)) {
        portRemakeUiSfx(key, (int)SFX_NAME_ID(sfx));
    } else {
        psndSFXOn(sfx);
    }
}

void portMenuSfxTab(int id) { portRemakeUiSfxBoth(kTab[id >= 0 && id < 5 ? id : 5], 0x20032, 0x20031); }

void portMenuSfxSorted(int kind) {
    if (kind < 0 || kind > 7) {
        psndSFXOn(SFX_NAME_WORD(0x20012));
        return;
    }
    portRemakeUiSfx(kSorted[kind], 0x20012);
}

void portMenuSfxPartner(int id, int gcSound) {
    portRemakeUiSfx(PARTNER_ANY, gcSound);
    if (id >= 1 && id <= 7) {
        portRemakeUiSfx(kPartner[id - 1], 0);
    }
}

void portMenuSfxStar(int chapter) {
    portRemakeUiSfx(RMS_STAR, 0);
    if (chapter >= 1 && chapter <= 7) {
        portRemakeUiSfx(kStar[chapter - 1], 0);
    }
}

static struct {
    const void* text;
    int isLong, rest, down;
} sHelp;

void portMenuSfxHelpTurn(int down) {
    portRemakeUiSfx(down ? RMS_HELP_DOWN : RMS_HELP_UP, 0x20006);
    sHelp.rest = HELP_REST;
    sHelp.down = down;
}

void portMenuSfxHelp(const void* text, int lines, int line) {
    const int isLong = text != NULL && lines > 2; /* (two lines to a page) */
    if (gPortCompanionMenu) {
        return;
    }
    if (text != sHelp.text) {
        if (isLong != sHelp.isLong) {
            portRemakeUiSfx(isLong ? RMS_HELP_ON : RMS_HELP_OFF, 0);
        }
        sHelp.text = text;
        sHelp.isLong = isLong;
        sHelp.rest = 0;
        return;
    }
    sHelp.isLong = isLong;
    if (sHelp.rest > 0 && --sHelp.rest == 0) {
        portRemakeUiSfx(line <= 0                             ? RMS_HELP_FIRST
                        : line / 2 >= (lines + 1) / 2 - 1     ? RMS_HELP_LAST
                        : sHelp.down                             ? RMS_HELP_REST_DOWN
                                                              : RMS_HELP_REST_UP,
                        0);
    }
}

void portMenuSfxHold(const char* key, int on) {
    static int sHandle;
    if (on && sHandle <= 0) {
        sHandle = portRemakeUiSfx(key, 0);
    } else if (!on && sHandle > 0) {
        portRemakeUiSfxStop(sHandle);
        sHandle = 0;
    }
}

void portMenuSfxPower(int was, int now) {
    const int a = was < 0 ? 0 : was / 100 > 8 ? 8 : was / 100;
    const int b = now < 0 ? 0 : now / 100 > 8 ? 8 : now / 100;
    if (b != a) {
        portRemakeUiSfx(b > a ? kLampOn[b - 1] : kLampOff[a - 1], 0);
    }
}

void portMenuSfxNamed(const char* gcName, const char* key) {
    if (portRemakeUiSfxHas(key)) {
        portRemakeUiSfx(key, 0);
    } else {
        psndSFXOn(gcName);
    }
}

int portMenuSfxPaid(int shine, int was, int now) {
    const char* key = shine ? RMS_PAY_SHINE : RMS_PAY_PIECE;
    if (now > was || !portRemakeUiSfxHas(key)) {
        return 0;
    }
    if (now < was) {
        portRemakeUiSfx(key, 0);
    }
    return 1;
}
