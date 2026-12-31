/* Native test: the reminder before an iPhone's sideloaded install runs out (ios_expiry_aurora.c, the real code), in a
 * game that is never closed: iOS keeps it suspended for days, and it plays on. The clock is the test's. Before, the time
 * left was read once a start: a game begun with days to spare never said a word. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static time_t sNow;
static time_t testTime(time_t* out) {
    if (out != NULL) {
        *out = sNow;
    }
    return sNow;
}
#define time(at) testTime(at)
#include "../../port/src/aurora/ios_expiry_aurora.c"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static int sSettings[2], sSaved, sTold, sQuietSeq = SEQ_GAME, sBad;
static char sSaid[256];

int* portSettingsDeclare(const char* key, int def, int lo, int hi) {
    int* at = &sSettings[strcmp(key, "install_expiry_told") == 0];
    (void)lo, (void)hi;
    *at = def;
    return at;
}
void portSettingsSave(void) { sSaved++; }
const char* portTr(const char* english) { return english; }
const char* portTrf(const char* english, ...) {
    static char out[512];
    va_list a;
    va_start(a, english);
    vsnprintf(out, sizeof(out), english, a);
    va_end(a);
    return out;
}
SequenceType seqGetSeq(void) { return sQuietSeq; }
BOOL marioChkKey(void) { return TRUE; }
void portSaveStateNoticeMade(const char* text, const char* english) {
    (void)english;
    sTold++;
    snprintf(sSaid, sizeof(sSaid), "%s", text);
}

/* played on for a minute, with the install running out at ends (then 0: ios_app.m's portIosInstallSecondsLeft) */
static void play(time_t ends) {
    char left[32];
    int i;
    snprintf(left, sizeof(left), "%lld", (long long)(ends > sNow ? ends - sNow : 0));
#ifdef _WIN32
    _putenv_s("TTYD_INSTALL_EXPIRES_IN", left);
#else
    setenv("TTYD_INSTALL_EXPIRES_IN", left, 1);
#endif
    for (i = 0; i < 3600; i++) {
        portInstallExpiryFrame();
    }
}

static void check(const char* what, int told, const char* words) {
    if (sTold != told || (words != NULL && strstr(sSaid, words) == NULL)) {
        printf("FAILED %s: told %d times (should be %d), the last: '%s' (should have '%s')\n", what, sTold, told, sSaid,
               words != NULL ? words : "");
        sBad++;
    } else {
        printf("well: %s\n", what);
    }
}

int main(void) {
    struct tm noon = {0};
    time_t ends;
    noon.tm_year = 126, noon.tm_mon = 5, noon.tm_mday = 10, noon.tm_hour = 12, noon.tm_isdst = -1;
    sNow = mktime(&noon);
    ends = sNow + 5 * 86400 + 3600; /* (five days and an hour on) */

    play(ends);
    check("five days left: no word", 0, NULL);
    sNow += 3 * 86400;
    play(ends);
    check("the same game three days on: the reminder", 1, "in 2 days");
    play(ends);
    check("... once that day", 1, NULL);
    sNow += 86400;
    sQuietSeq = SEQ_BATTLE;
    play(ends);
    check("the next day, in a battle: not now", 1, NULL);
    sQuietSeq = SEQ_GAME;
    play(ends);
    check("... after it: again", 2, "in 1 day:");
    sNow += 86400;
    play(ends);
    check("its last day", 3, "today");
    sSettings[0] = 0;
    sNow += 86400;
    play(ends);
    check("switched off: nothing", 3, NULL);
    sSettings[0] = 1;
    play(ends);
    check("on again, and run out", 4, "has run out");
    check("each kept in the settings", 4, NULL);
    if (sSaved != 4) {
        printf("FAILED: the settings written %d times\n", sSaved);
        sBad++;
    }
    printf("ios_expiry_test: %s\n", sBad ? "FAILED" : "ok");
    return sBad != 0;
}
