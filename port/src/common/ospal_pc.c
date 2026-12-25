/* The GameCube SRAM settings the European release reads at start
 * (marioStInit, seq_logo): the console's language, which picks the game's
 * text (msg/<language>), and the EURGB60 flag, which preselects 60 Hz in its
 * 50/60 Hz prompt. The language is $TTYD_LANGUAGE (en de fr es it), else the
 * settings page's (Aurora, from the next start), else the computer's. */
#include <dolphin/os.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include "mario/mariost.h"
#include "port/platform.h"
#include "port/translations.h"
#ifdef TTYD_BACKEND_AURORA
#include "port/settings.h"
#include "port/tr.h"
/* a phone's or a Mac app's language is in no variable: asked of the system. Windows and Linux keep their own ways
 * (Linux's variables in their order: LC_MESSAGES goes before LANG, and SDL doesn't read it) */
#if !defined(PORT_LANGUAGE_FROM_DEVICE) && (defined(__ANDROID__) || defined(__APPLE__))
#define PORT_LANGUAGE_FROM_DEVICE
#endif
#endif

/* OS_LANG_* for a language code ("de", "de_DE.UTF-8"); -1 if not one */
static int langFromCode(const char* code) {
    static const struct {
        const char* code;
        int lang;
    } kLangs[] = {{"en", OS_LANG_ENGLISH}, {"de", OS_LANG_GERMAN},  {"fr", OS_LANG_FRENCH},
                  {"es", OS_LANG_SPANISH}, {"it", OS_LANG_ITALIAN}, {"nl", OS_LANG_DUTCH}};
    size_t i;
    if (code == NULL) {
        return -1;
    }
    for (i = 0; i < sizeof(kLangs) / sizeof(kLangs[0]); i++) {
        if (strncmp(code, kLangs[i].code, 2) == 0) {
            return kLangs[i].lang;
        }
    }
    return -1;
}

static int hostLanguage(void) {
#ifdef PORT_LANGUAGE_FROM_DEVICE
    /* the device's languages, as Menu language's Auto reads them (the game's text was English there under menus in
       the player's language) */
    static const char* const kCodes[] = {"en", "de", "fr", "es", "it", "nl"};
    const int found = portTrDeviceLanguage(kCodes, (int)(sizeof(kCodes) / sizeof(kCodes[0])));
    if (found >= 0) {
        return langFromCode(kCodes[found]);
    }
#endif
#ifdef _WIN32
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
        case LANG_GERMAN:
            return OS_LANG_GERMAN;
        case LANG_FRENCH:
            return OS_LANG_FRENCH;
        case LANG_SPANISH:
            return OS_LANG_SPANISH;
        case LANG_ITALIAN:
            return OS_LANG_ITALIAN;
        case LANG_DUTCH:
            return OS_LANG_DUTCH;
        default:
            return OS_LANG_ENGLISH;
    }
#else
    const char* vars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    size_t i;
    for (i = 0; i < sizeof(vars) / sizeof(vars[0]); i++) {
        int lang = langFromCode(getenv(vars[i]));
        if (lang >= 0) {
            return lang;
        }
    }
    return OS_LANG_ENGLISH;
#endif
}

static int consoleLanguage(void) {
    int lang = langFromCode(getenv("TTYD_LANGUAGE"));
    if (lang >= 0) {
        return lang;
    }
    /* the player's translation in a language's place (the European pt-BR in Spanish's): that language
       (port/include/port/translations.h) */
    lang = portTranslationSlot();
    if (lang >= 0) {
        return lang;
    }
#ifdef TTYD_BACKEND_AURORA
    /* the settings page: 0 the computer's, 1-5 English German French Spanish Italian */
    if (portSettings()->language > 0) {
        return portSettings()->language - 1;
    }
#endif
    lang = hostLanguage();
    printf("[language] the game's text: the device's language, %d\n", lang); /* (OS_LANG_*: 0 English .. 5 Dutch) */
    return lang;
}

u8 OSGetLanguage(void) {
    return (u8)consoleLanguage();
}

int portPal50Hz(void) {
    const char* v = getenv("TTYD_50HZ");
    if (v != NULL) {
        return atoi(v) != 0;
    }
#ifdef TTYD_BACKEND_AURORA
    return portSettings()->pal50Hz;
#else
    return 0;
#endif
}

/* The video field rate the game runs at: 50 when the European release was
 * answered 50 Hz in its prompt (gp->framerate), else 60. The frame pacing,
 * the audio rendered per frame and the fast-run clock follow it. */
int portFieldRate(void) {
    return gp != NULL && gp->framerate == 50 ? 50 : 60;
}

int portGame50Hz(void) {
    if (PORT_GAME_ID[3] != 'P') {
        return 0;
    }
    /* (the setting counts from the next start: once the game has answered its question, its own rate) */
    return gp != NULL && (gp->flags & GLOBAL_FLAG_VIDEO_MODE_SET) ? gp->framerate == 50 : portPal50Hz() != 0;
}

/* On: 60 Hz (EURGB60), which the prompt then preselects. The game sets it
 * from the player's answer; the PC keeps it for the run. */
static u32 sEuRgb60 = 1;

u32 OSGetEuRgb60Mode(void) {
    return sEuRgb60;
}

void OSSetEuRgb60Mode(u32 on) {
    sEuRgb60 = on;
}
