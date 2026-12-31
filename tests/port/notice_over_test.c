/* Native test: a notice at the top against a window drawn over the kit (the card duel's, the quizzes', What's new's:
 * party.h portPartyWindowOpen, in the 2D camera's list at order 904), by the real kit (ui_kit_pc.c), the real windows
 * (party_aurora.c) and the game's own list of what is drawn when (dispdrv.c). One that comes up while the window is there
 * lies over it, also in the frames in which it closes (a refused save state said why under the card duel); one from
 * before the window, and a low one, stay under it; each is drawn once a frame. */
#include "port/party.h"
#include "port/layout.h"
#include "port/toggles.h"
#include "port/ui_kit.h"
#include "driver/camdrv.h"
#include "driver/dispdrv.h"
#include "driver/seqdrv.h"
#include "driver/windowdrv.h"
#include "manager/fontmgr.h"
#include "mario/mariost.h"
#include "memory.h"
#include "system.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GlobalWork sGame;
GlobalWork* gp = &sGame;
extern DispEntry** pSortWork;
extern s32 entry_n;

#define EARLY "an area's own line"
#define REFUSED "why the state isn't loaded"
#define LOW "a low line"
#define WINDOW "(the window)"
static struct {
    char what[40];
} sDrawn[64]; /* what this frame drew, first to last */
static int sDrawnCount;
static void drew(const char* what) {
    if (sDrawnCount < 64) {
        snprintf(sDrawn[sDrawnCount++].what, sizeof(sDrawn[0].what), "%s", what);
    }
}

/* the game's: its font, its windows' picture, its sort */
#define WIDE 600.0f
void windowDispGX_Waku_col(u16 map, GXColor c, f32 x, f32 y, f32 w, f32 h, f32 curve) {
    (void)map, (void)c, (void)x, (void)y, (void)h, (void)curve;
    if (w == WIDE) {
        drew(WINDOW);
    }
}
void windowDispGX2_Waku_col(Mtx m, u16 map, GXColor c, f32 x, f32 y, f32 w, f32 h, f32 curve) { /* (opening, closing) */
    (void)m;
    windowDispGX_Waku_col(map, c, x, y, w, h, curve);
}
void C_MTXRotRad(Mtx m, char axis, f32 rad) { (void)m, (void)axis, (void)rad; }
#undef FontDrawMessageMtx
void FontDrawMessageMtx(Mtx m, const char* text) { (void)m; drew(text); }
u16 FontGetMessageWidth(const char* text) { return (u16)(10 * strlen(text)); }
void qqsort(void* base, u32 n, u32 size, s32 (*compare)(const void*, const void*)) { qsort(base, n, size, (int (*)(const void*, const void*))compare); }
void* __memAlloc(HEAP_TYPE heap, u32 size) { (void)heap; return malloc(size); }
f32 intplGetValue(IntplMode mode, f32 from, f32 to, s32 step, s32 steps) { (void)mode; return from + (to - from) * (f32)step / (f32)steps; }
SequenceType seqGetSeq(void) { return SEQ_GAME; }
unsigned portDrawnCount(void) { return (unsigned)gp->retraceCount; }
int portPlayerMenuStartMenuUp(void) { return 0; }
int gPortRemakeFxNoDisp;

/* and what else a notice asks: nothing in its way, no phone, no large text */
CameraEntry* camGetPtr(CameraId id) { (void)id; return NULL; }
float portModeHudLowTop(void) { return -1000.0f; }
float portModeHudBottom(void) { return 0.0f; }
float portModeHudBottomOver(float x0, float x1) { (void)x0, (void)x1; return 0.0f; }
float portHudStatusRowsBottom(void) { return 0.0f; }
int portHudMenuHints(float* right, float* top) { (void)right, (void)top; return 0; }
int portTelopRect(float out[4]) { (void)out; return 0; }
int portAcHelpRect(float out[4]) { (void)out; return 0; }
int portAudienceWinRect(float out[4]) { (void)out; return 0; }
int portBattleRingRect(float out[4]) { (void)out; return 0; }
int portBattleSwapRect(float out[4]) { (void)out; return 0; }
int portLayoutGet(PortLayout* out) { (void)out; return 0; }
void portLayoutSafeInsets(float out[4]) { memset(out, 0, 4 * sizeof(out[0])); }
float portLayoutPointsPerMm(void) { return 0.0f; }
float portLargeTextScale(void) { return 1.0f; }
float gPortWidescreenEdgeScale = 1.0f;
int portSettingsIsOpen(void) { return 0; }
int portSplitScreenShown(void) { return 0; }
float portSceneSkipShade(void) { return 0.0f; }
int portTrLanguage(void) { return 0; }
u32 portRandState(void) { return 0; }
void portRandSetState(u32 state) { (void)state; }
void portTextBegin(void) {}
void portTextEnd(void) {}
size_t portTextCharLen(const char* p) { (void)p; return 1; }
int portTextCharWide(const char* p) { (void)p; return 0; }
int portTextNoLineStart(const char* p) { (void)p; return 0; }
int portTextLead(unsigned c) { (void)c; return 0; }
void portTextFit(const char* where, const char* text, float w, float room, int shrunk) { (void)where, (void)text, (void)w, (void)room, (void)shrunk; }
float portButtonsGameTextScale(float scale) { return scale; }
void FontDrawStart_alpha(u8 a) { (void)a; }
void FontDrawColor(GXColor c) { (void)c; }
void FontDrawEdge(void) {}
void FontDrawEdgeOff(void) {}
void C_MTXTrans(Mtx m, f32 x, f32 y, f32 z) { (void)m, (void)x, (void)y, (void)z; }
void C_MTXScale(Mtx m, f32 x, f32 y, f32 z) { (void)m, (void)x, (void)y, (void)z; }
void C_MTXConcat(const Mtx a, const Mtx b, Mtx ab) { (void)a, (void)b, (void)ab; }

static int sFailed, sChecks;
static void want(const char* when, const char* what, int got, int wanted) {
    sChecks++;
    if (got != wanted) {
        printf("notice_over_test: FAILED: %s: %s: %d, not %d\n", when, what, got, wanted);
        sFailed++;
    }
}
/* where in the frame it was drawn (1 the first), 0 not at all, -1 twice */
static int at(const char* what) {
    int i, found = 0;
    for (i = 0; i < sDrawnCount; i++) {
        if (strcmp(sDrawn[i].what, what) == 0) {
            if (found != 0 && strcmp(what, WINDOW) != 0) {
                return -1;
            }
            found = i + 1;
        }
    }
    return found;
}

static PortUiOpen sUi;
static void windowDisp(CameraId cam, void* param) {
    (void)cam, (void)param;
    portPartyWindowOpen(&sUi, -WIDE * 0.5f, 212.0f, WIDE, 424.0f);
}
static int sEarly, sRefused, sLow, sWindow;
static void frame(void) {
    int i;
    gp->retraceCount++;
    sDrawnCount = 0;
    dispReInit();
    portPartyWindowsTick();
    if (sWindow) { /* (as cards_aurora.c, quiz_aurora.c, quiz_show_aurora.c and whats_new_aurora.c do) */
        dispEntry(CAMERA_2D, 904.0f, 1, windowDisp, NULL);
        portUiTopNoticesOver();
    }
    if (sEarly) {
        portUiPostNotice("early", PORT_UI_AT_TOP, 0, EARLY);
    }
    if (sRefused) {
        portUiPostNotice("refused", PORT_UI_AT_TOP, 0, REFUSED);
    }
    if (sLow) {
        portUiPostNotice("low", PORT_UI_AT_BOTTOM, 0, LOW);
    }
    portUiKitFrame();
    dispSort();
    for (i = 0; i < entry_n; i++) {
        pSortWork[i]->callback(CAMERA_2D, pSortWork[i]->param);
    }
}
static void frames(int n) {
    while (n-- > 0) {
        frame();
    }
}

int main(void) {
    int i, closing = 0;
    dispInit();
    frames(5);
    sEarly = 1;
    frames(30);
    want("no window", "the notice, once", at(EARLY) > 0, 1);
    sWindow = 1;
    frames(30);
    want("the window up", "it", at(WINDOW) > 0, 1);
    want("the window up", "a notice from before it, under it", at(EARLY) > 0 && at(EARLY) < at(WINDOW), 1);
    sRefused = sLow = 1;
    frames(30);
    want("a press refused", "the notice, over the window", at(REFUSED) > at(WINDOW), 1);
    want("a press refused", "the one from before, still under it", at(EARLY) > 0 && at(EARLY) < at(WINDOW), 1);
    want("a press refused", "a low one, under it", at(LOW) > 0 && at(LOW) < at(WINDOW), 1);
    sWindow = 0;
    for (i = 0; i < 30; i++) {
        frame();
        want("the window closing", "the notice, once", at(REFUSED) > 0, 1);
        if (at(WINDOW) > 0) {
            closing++;
            want("the window closing", "the notice, over it", at(REFUSED) > at(WINDOW), 1);
        }
    }
    want("the window closing", "frames of it", closing > 2, 1);
    want("the window gone", "each notice, once", at(EARLY) > 0 && at(REFUSED) > 0 && at(LOW) > 0 && at(WINDOW) == 0, 1);
    printf("notice_over_test: %s (%d checks, %d failed)\n", sFailed ? "FAILED" : "ok", sChecks, sFailed);
    return sFailed != 0;
}
