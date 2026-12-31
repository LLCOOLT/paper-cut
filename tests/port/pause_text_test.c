/* The Start menu's text page (port/src/aurora/pause_pages_aurora.c, as it is): a copied code pasted over the text the page
 * opened with takes its place, by the pad and by the pointer; once that text was changed, a paste goes on after it. The
 * page's own frame is played, with its buttons and pointer from here and the rest of the menu a stub each
 * (stub_undefined.py). */
#include PAUSE_PAGES_C

#include <stdlib.h>

static int sFailures, sChecks;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        sChecks++;                                                                                                     \
        if (!(c)) {                                                                                                    \
            sFailures++;                                                                                               \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                               \
        }                                                                                                              \
    } while (0)

/* --- the menu around the page --- */

const char* gFakeClip;
char* fakeClipCopy(void) {
    return gFakeClip != NULL ? strcpy((char*)malloc(strlen(gFakeClip) + 1), gFakeClip) : NULL;
}

static const PortPausePage* sPageUp;
void portPauseOpenPage(const PortPausePage* page, int arg) {
    (void)arg;
    sPageUp = page;
}
void portPauseResumePage(const PortPausePage* page) {
    sPageUp = page;
}
const PortPausePage* portPausePage(void) {
    return sPageUp;
}
void portPauseHandScale(float scale) {
    (void)scale;
}
s32 psndSFXOn(const char* id) {
    (void)id;
    return 0;
}
void portMenuTextEntry(unsigned pads) {
    (void)pads;
}
void portMenuKeyZone(float x0, float y0, float x1, float y1) {
    (void)x0, (void)y0, (void)x1, (void)y1;
}
void portMenuTypingFrame(void) {
}
static const char* sTyped = "";
int portMenuTyped(char* out, int size) {
    const int n = (int)strlen(sTyped);
    memcpy(out, sTyped, (size_t)(n < size ? n : size));
    sTyped = "";
    return n;
}
static int sPoint; /* portMenuPoint's: 1 a click at (sX, sY) */
static float sX, sY;
int portMenuPoint(float* gx, float* gy) {
    *gx = sX;
    *gy = sY;
    return sPoint;
}

/* --- the player's hand --- */

static WindowWork sWin;

static void frame(u32 buttons, u32 dirs) {
    sWin.buttonTrg = buttons;
    sWin.dirRep = dirs;
    if (portPausePage() == &kTextPage && kTextPage.main(&sWin) == -1) {
        sPageUp = NULL;
    }
    sWin.buttonTrg = sWin.dirRep = 0;
}

static int handOn(const char* key) {
    const int ch = sKeys[sKeyAt].ch;
    return ch < 0 ? strcmp(key, keyName(ch)) == 0 : key[1] == '\0' && ch == (unsigned char)key[0];
}

/* a key clicked: the first click takes the hand there, the second types it */
static void click(const char* key) {
    CHECK(portPauseTextKeyAt(key, &sX, &sY));
    sPoint = 1;
    if (!handOn(key)) {
        frame(0, 0);
    }
    frame(0, 0);
    sPoint = 0;
}

/* the same by the pad: down to the bottom row, along it, A */
static void padTo(const char* key) {
    int i;
    for (i = 0; i < 40 && !handOn(key); i++) {
        frame(0, sKeys[sKeyAt].ch < 0 ? DEMO_STICK_RIGHT : DEMO_STICK_DOWN);
    }
    CHECK(i < 40);
    frame(PAD_BUTTON_A, 0);
}

static char sGot[MAX_TEXT + 1];
static int sDones;
static void gotText(const char* t) {
    snprintf(sGot, sizeof(sGot), "%s", t);
    sDones++;
}

static void open(const char* start, int max) {
    sPageUp = NULL;
    sGot[0] = '\0';
    portPauseTextOpen("Test", start, max, PORT_PAUSE_CHARS_NAME, gotText);
}
static int done(const char* want) {
    const int before = sDones;
    click("Done");
    if (strcmp(sGot, want) != 0) {
        printf("got '%s', not '%s'\n", sGot, want);
    }
    return sDones == before + 1 && sPageUp == NULL && strcmp(sGot, want) == 0;
}

int main(void) {
    static const char kLink[] = "PC3-0004021-KOOPSKOOPSKOOPS2", kTrouble[] = "PCTROUBLE1:AbCdEfGhIjKlMnOpQrStUvWxYz0";
    char longClip[400];
    int byPad;
    for (byPad = 0; byPad < 2; byPad++) {
        void (*const press)(const char*) = byPad ? padTo : click;
        /* the pages that open with a code, or its first part: the player's own permalink, a Trouble code's prefix, and the
         * Remix code, as long as its page takes */
        gFakeClip = kLink;
        open("PC3-0004021-GOOMBELLAGOOMBE1", 90);
        press("Paste");
        CHECK(done(kLink));
        gFakeClip = kTrouble;
        open("PCTROUBLE1:", 64);
        press("Paste");
        CHECK(done(kTrouble));
        gFakeClip = "RX1-ABCDEFG";
        open("RX1-1234567", 11);
        press("Paste");
        CHECK(done("RX1-ABCDEFG"));
        /* pasted twice: the second after the first, as text the player put there */
        gFakeClip = "one";
        open("name", 16);
        press("Paste");
        press("Paste");
        CHECK(done("oneone"));
    }
    /* the text changed first: a paste goes on after it, as ever */
    gFakeClip = "D";
    open("AB", 16);
    click("C");
    click("Paste");
    CHECK(done("ABCD"));
    open("ABC", 16);
    frame(PAD_BUTTON_B, 0); /* (a letter rubbed out) */
    click("Paste");
    CHECK(done("ABD"));
    open("ABC", 16);
    frame(PAD_BUTTON_X, 0);
    click("Paste");
    CHECK(done("ABD"));
    open("AB", 16);
    sTyped = "c"; /* (the keyboard) */
    frame(0, 0);
    click("Paste");
    CHECK(done("ABcD"));
    /* nothing to paste: the text stays, says why, and the next paste still takes its place */
    open("keep", 16);
    gFakeClip = NULL;
    click("Paste");
    CHECK(strcmp(sText, "keep") == 0 && sPasteSaid != NULL);
    gFakeClip = "\xE3\x81\x82";
    click("Paste");
    CHECK(strcmp(sText, "keep") == 0 && sPasteSaid != NULL);
    gFakeClip = "new\r\n";
    click("Paste");
    CHECK(done("new"));
    /* left as it is: the text it opened with */
    open("keep", 16);
    CHECK(done("keep"));
    /* longer than the page takes: its first part, never past the end */
    memset(longClip, 'x', sizeof(longClip) - 1);
    longClip[sizeof(longClip) - 1] = '\0';
    gFakeClip = longClip;
    open("RX1-1234567", 11);
    click("Paste");
    CHECK(done("xxxxxxxxxxx"));
    open("", MAX_TEXT + 50);
    click("Paste");
    CHECK(strlen(sText) == MAX_TEXT);
    printf("pause_text_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
