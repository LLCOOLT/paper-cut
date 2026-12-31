/* Native test: what the others in an online room are told while a player's game asks about a file it can't read
 * (disc_error_aurora.c, the real code; the clock, the room and the window's drawing are the test's). Without a word they
 * lost the player after 8 seconds; and a phone's app put away meanwhile and opened again (the card put back) said "is
 * back" with the question still up, after which they lost it just the same. */
#include "../../port/src/aurora/disc_error_aurora.c"

static Uint64 sNow = 1000;
static int sUp, sOn = 1, sLinked = 1, sMe = 2, sFollowed, sBad;
static char sSaid[64]; /* what the others heard: a away, b back, in order */

Uint64 SDL_GetTicks(void) { return sNow; }
const char* portAuroraDiscPath(void) { return "D:/games/disc.iso"; }
int portDiscErrorUp(void) { return sUp; }
const char* portDiscErrorFile(void) { return "m/nok_00/d"; }
void portDiscErrorAgain(void) { sUp = 0; }
int portStateSyncOn(void) { return sOn; }
int portStateSyncLinked(void) { return sOn && sLinked; }
int portStateSyncMe(void) { return sMe; }
int portStateSyncSuccessionCan(int player) { return player == 0 && sFollowed; }
void portStateSyncBackground(int state) {
    const size_t n = strlen(sSaid);
    if (n + 1 < sizeof(sSaid)) {
        sSaid[n] = state == PORT_SYNC_APP_BACK ? 'b' : 'a';
        sSaid[n + 1] = '\0';
    }
}

/* nothing is drawn, nothing pressed but the test's own A */
static u16 sPress;
u32 PADRead(PADStatus* st) {
    memset(st, 0, sizeof(PADStatus) * PAD_MAX_CONTROLLERS);
    st[0].button = sPress;
    return 0;
}
void portInputApplyPresses(PADStatus* st) { (void)st; }
int portInputVirtualAt(int port) { return (void)port, 0; }
int portMenuTapPeek(float* x, float* y) { return (void)x, (void)y, 0; }
void portMenuTapTake(void) {}
int portUiLoaded(void) { return 1; }
void portUiAddHeldPoster(void (*poster)(void)) { (void)poster; }

const char* portUiGameText(const char* english) { return english; }
const char* portUiGameTextMade(const char* shown) { return shown; }
const char* portTr(const char* english) { return english; }
float portUiHalfWidth(void) { return 304.0f; }
void portUiPostFlat(const char* id, float x, float y, float w, float h, unsigned colour, float slant) {
    (void)id, (void)x, (void)y, (void)w, (void)h, (void)colour, (void)slant;
}
void portUiPostWindowKind(const char* id, int kind, float x, float y, float w, float h, unsigned tint) {
    (void)id, (void)kind, (void)x, (void)y, (void)w, (void)h, (void)tint;
}
void portUiPostTitle(const char* id, float x, float y, float w, const char* text) {
    (void)id, (void)x, (void)y, (void)w, (void)text;
}
void portUiPostText(const char* id, float x, float y, float scale, unsigned colour, int flags, float w, const char* text) {
    (void)id, (void)x, (void)y, (void)scale, (void)colour, (void)flags, (void)w, (void)text;
}
/* (never got to here) */
void portShotRequest(const char* name) { (void)name; }
void portQuitNow(const char* why) { (void)why; }
int portOffscreen(void) { return 1; }
SDL_Window* aurora_get_window(void) { return NULL; }
bool SDL_ShowMessageBox(const SDL_MessageBoxData* data, int* button) { return (void)data, (void)button, false; }
void portFreezeWatchHold(int on) { (void)on; }
int portCrashBootStage(int stage) { return stage; }

static void frames(int ms) {
    const Uint64 until = sNow + (Uint64)ms;
    while (sNow < until) {
        sNow += 16;
        portDiscErrorWait();
    }
}
static void ask(void) {
    sSaid[0] = '\0';
    sUp = 1;
}
static void answerA(void) {
    sPress = PAD_BUTTON_A;
    frames(50);
    sPress = 0;
    frames(50);
    if (sUp) {
        printf("FAILED: A doesn't answer the question\n");
        sBad++;
        sUp = 0;
    }
}
static void check(const char* what, const char* said) {
    if (strcmp(sSaid, said) != 0) {
        printf("FAILED %s: the others heard '%s', should be '%s'\n", what, sSaid, said);
        sBad++;
    } else {
        printf("well: %s\n", what);
    }
}
/* a phone's app put away for ms, the game's thread held, and in front again (android_pc.c, ios_app.m) */
static void appAway(int ms) {
    portStateSyncBackground(PORT_SYNC_APP_AWAY);
    sNow += (Uint64)ms;
    if (!portDiscErrorStaysAway()) {
        portStateSyncBackground(PORT_SYNC_APP_BACK);
    }
}

int main(void) {
    ask();
    frames(2500);
    check("up for a moment: not a word", "");
    answerA();
    check("... nor after its answer", "");

    ask();
    frames(20000);
    check("up for 20 s: away, said once", "a");
    answerA();
    check("... and back once it's answered", "ab");
    portDiscErrorWait();
    check("... once", "ab");

    ask();
    frames(5000);
    appAway(30000);
    frames(20000);
    check("the app put away and opened again: not back, the question still stands", "aa");
    answerA();
    check("... but once it's answered", "aab");

    ask();
    frames(1000);
    appAway(30000);
    check("put away before the question said a word: not back either", "a");
    answerA();
    check("... but once it's answered", "ab");

    appAway(5000);
    check("no question: back as the app is", "abab");

    sMe = 1;
    ask();
    frames(20000);
    check("a host with nobody to go on with: away", "a");
    answerA();
    check("... and back", "ab");
    sFollowed = 1;
    ask();
    frames(20000);
    check("a host a guest can follow: not a word, the room goes on with that guest", "");
    appAway(5000);
    check("... and the app put away and opened says so as ever", "ab");
    answerA();
    check("... once", "ab");

    sMe = 2, sFollowed = sOn = 0;
    ask();
    frames(20000);
    answerA();
    check("alone: nobody to tell", "");
    if (sBad == 0) {
        printf("disc_away_test: ok\n");
    }
    return sBad != 0;
}
