/* text_language_auto_test: the European release's Text language on "The computer's" follows the device's languages,
 * as Menu language's Auto does, where no variable names one (a phone, a Mac app): port/src/common/ospal_pc.c. Run by
 * CTest. */
#define PORT_LANGUAGE_FROM_DEVICE /* (as on Android and Apple's systems) */
#include "../../port/src/common/ospal_pc.c"

#include <stdio.h>

static const char* sDevice[3]; /* the device's languages, the player's first one first */
static PortSettings sSettings;
static int sSlot = -1, sBad;
GlobalWork* gp;

PortSettings* portSettings(void) { return &sSettings; }
int portTranslationSlot(void) { return sSlot; }
int portTrDeviceLanguage(const char* const* codes, int count) {
    int i, k;
    for (i = 0; i < 3 && sDevice[i] != NULL; i++) {
        for (k = 0; k < count; k++) {
            if (strcmp(sDevice[i], codes[k]) == 0) {
                return k;
            }
        }
    }
    return -1;
}

static void check(int want, const char* what) {
    const int got = OSGetLanguage();
    if (got != want) {
        sBad++;
    }
    printf("%s: %s (%d)\n", got == want ? "ok" : "FAILED", what, got);
}

int main(void) {
    sDevice[0] = "es";
    check(OS_LANG_SPANISH, "a Spanish device: Spanish text");
    sDevice[0] = "pt";
    sDevice[1] = "fr";
    check(OS_LANG_FRENCH, "a language the disc hasn't, then French: French");
    sDevice[0] = "en";
    check(OS_LANG_ENGLISH, "English first: English");
    sDevice[0] = "es";
    sSettings.language = 1;
    check(OS_LANG_ENGLISH, "English picked on a Spanish device: English");
    sSettings.language = 5;
    check(OS_LANG_ITALIAN, "Italian picked: Italian");
    sSlot = OS_LANG_SPANISH;
    check(OS_LANG_SPANISH, "a translation in Spanish's place: that place");
    printf("text_language_auto_test: %d failed\n", sBad);
    return sBad != 0;
}
