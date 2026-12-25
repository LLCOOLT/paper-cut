/* Remake sound effects: which sound a menu's place plays, the remake's own by its key or the game's (port/remake_sfx.h).
 * The playing is remake_sfx_pc.c's. Checked by tests/port/remake_menu_sfx_test.c */
#include <stdio.h>
#include <stdlib.h>

#include "port/bg_write.h"
#include "port/companion_menu.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "pmario_sound.h"
#include "sfx_name_word.h"

/* tests: TTYD_REMAKE_UI_SFX=0 the game's sounds in every menu */
static int uiOn(void) {
    static int s = -1;
    if (s < 0) {
        const char* e = getenv("TTYD_REMAKE_UI_SFX");
        s = e == NULL || e[0] != '0';
    }
    return s;
}

static int logOn(void) {
    static int s = -1;
    if (s < 0) {
        const char* e = getenv("TTYD_REMAKE_SFX_LOG");
        s = e != NULL && e[0] == '1';
    }
    return s;
}

int portRemakeUiSfx(const char* key, int gcSound) {
    const char* name = rtNameOf(key);
    if (gPortCompanionMenu) {
        return 0; /* (the second screen's menu is silent: port/companion_menu.h) */
    }
    /* (one the game has no sound for: as loud as its OK) */
    const int handle = !uiOn() || rtNameHasKey(name) ? -1 : portRemakeSfxOwn(name, NULL, gcSound != 0 ? gcSound : 0x20012, 127);
    if (logOn() && handle < 0) {
        printf("[remake sfx] menu: %s: the game's 0x%x\n", key, (unsigned)gcSound);
        portLogFlushSoon();
    }
    return handle >= 0 ? handle : gcSound != 0 ? psndSFXOn(SFX_NAME_WORD(gcSound)) : 0;
}

int portRemakeUiSfxHas(const char* key) {
    return uiOn() && portRemakeSfxActive() && portRemakeSfxHas(rtNameOf(key));
}

int portRemakeUiSfxBoth(const char* key, int gcSound, int gcSecond) {
    const int handle = portRemakeUiSfx(key, 0);
    if (handle > 0 || portRemakeUiSfxHas(key)) {
        return handle; /* (its limits may keep it out: silent, not the game's two) */
    }
    if (gcSound != 0) {
        psndSFXOn(SFX_NAME_WORD(gcSound));
    }
    return psndSFXOn(SFX_NAME_WORD(gcSecond));
}
