/* gpu_lost_next_test's settings.txt: port/src/aurora/settings_aurora.c, the file itself, its declared settings alone read
 * and written (the fixed fields' reading asks half the game) */
#include "port/settings.h"
int gApplied; /* (portSettingsApply's first step: nothing is applied here, no game is there, only counted) */
#define portSettingsSyncChoicesOf() \
    do { \
        gApplied++; \
        return; \
    } while (0)
#include "../../port/src/aurora/settings_aurora.c"

void testSettingsAt(const char* folder) {
    snprintf(sUserPath, sizeof(sUserPath), "%s", folder);
    snprintf(sPath, sizeof(sPath), "%s/settings.txt", folder);
}
/* what loadWhole and readLines do with a line of a declared setting */
void testSettingsRead(void) {
    char* text = (char*)SDL_LoadFile(sPath, NULL);
    char *line, *rest = text;
    while (text != NULL && (line = SDL_strtok_r(rest, "\r\n", &rest)) != NULL) {
        char* eq = strchr(line, '=');
        if (eq != NULL) {
            *eq = '\0';
            if (portSettingsFind(line) != NULL) {
                *portSettingsFind(line) = atoi(eq + 1);
            }
        }
    }
    SDL_free(text);
    SDL_free(sWritten);
    sWritten = composeText();
}
void testSettingsForget(void) {
    static const char* const kKeys[] = {"gpu_lost", "gpu_lost_at", "gpu_lost_say", "safe_graphics", "test_music",
                                        "hd_lost",  "hd_lost_ask"};
    size_t i;
    for (i = 0; i < sizeof(kKeys) / sizeof(kKeys[0]); i++) {
        *portSettingsFind(kKeys[i]) = 0;
    }
}
/* what portSettingsSave tells the rest of the program */
void portTrSettingsSync(void) {}
unsigned long long portGameWaitBegin(void) {
    return 0;
}
void portGameWaitEnd(unsigned long long begun, int kind, const char* what) {
    (void)begun, (void)kind, (void)what;
}
void portSaveFilesSettingsWritten(void) {}
void portSettingsChangesNote(const char* before, const char* now) {
    (void)before, (void)now;
}
