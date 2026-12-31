#ifndef PORT_AURORA_PC_H
#define PORT_AURORA_PC_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pump Aurora events until a new frame can be started (exits on quit). */
void portAuroraBeginFrame(void);
void portAuroraEndFrame(void); /* its end: aurora_end_frame, and known to be so (vi_aurora.c) */
/* Open the user's disc (port/src/aurora/disc_aurora.c): the argument,
 * $TTYD_DISC, or the launcher (the last disc chosen, or the file dialog,
 * with $TTYD_NO_LAUNCHER). 0 if there is none. */
int portAuroraOpenDisc(int argc, char* argv[], const char* userPath);
/* For the launcher (disc_aurora.c): the disc image at path opened as this
 * build's (else FALSE, the reason in why); the version of the image at path
 * (opened and closed; NULL if unreadable or not the game); the system's file
 * dialog (iOS: the document picker), FALSE if cancelled. */
int portAuroraOpenDiscPath(const char* path, char* why, size_t size);
struct PortVersionInfo;
const struct PortVersionInfo* portAuroraProbeDisc(const char* path);
/* The same, and the disc's banner (its opening.bnr, the picture a GameCube's menu shows for it) as
 * 96x32 RGBA8 into banner (96 * 32 * 4 bytes), *hasBanner 1 if it has one. */
const struct PortVersionInfo* portAuroraProbeDiscBanner(const char* path, unsigned char* banner, int* hasBanner);
/* The same; *cut 1 (and NULL) when it is the game's and the image ends before its files do (port/include/port/
 * disc_image.h): a copy that stopped early, which would play until the first file past the cut */
const struct PortVersionInfo* portAuroraProbeDiscWhole(const char* path, unsigned char* banner, int* hasBanner,
                                                       int* cut);
/* 1 if Aurora's disc reader opens the image at path at all (any GameCube disc, opened and closed): Add a game tells
 * a damaged or half-copied image from another game's this way */
int portAuroraDiscOpens(const char* path);
/* A disc image's code files (main.dol, rel/*.rel) against its release's originals (disc_code_aurora.c: the
 * decomp's checksums, hashes only). A modded disc's changed code doesn't run in Paper Cut, which runs its own
 * build of the game: only its other files (text, art, music, maps) do. Returns 0 if it can't be read or isn't a
 * known release; else 1 with *out filled. Opens and closes Aurora's disc: the launcher's, never in a game. */
typedef struct PortDiscCode {
    char id[7];  /* the disc's ID */
    int files;   /* the release's code files (main.dol and its RELs) */
    int differ;  /* how many differ: changed or missing, and RELs the release hasn't */
    int dol;     /* main.dol differs */
    int rels;    /* RELs that differ */
} PortDiscCode;
int portAuroraDiscCode(const char* path, PortDiscCode* out);
int portAuroraPickDisc(char* out, size_t size);
/* Why the last portAuroraPickDisc's dialog didn't open (SDL_GetError's words: no dialog on this
 * system), "" when it opened (and was cancelled) */
const char* portAuroraPickError(void);
#ifdef __ANDROID__
/* Android's Add a game picker without a frame held open (disc_aurora.c): Begin opens it (0 when it can't: offscreen);
 * Poll at later frames: -1 no answer yet, 1 a file picked (into out), 0 cancelled or the dialog failed
 * (portAuroraPickError says why) */
int portAuroraPickDiscBegin(void);
int portAuroraPickDiscPoll(char* out, size_t size);
#endif
/* The disc image opened for the game ("" before one is): Restart now's. */
const char* portAuroraDiscPath(void);
/* The launcher (port/settings/launcher_ui.cpp): shown before the game when no
 * disc was given. Returns TRUE with a disc of this build's version in path to
 * play; starts another version's executable itself (and doesn't return);
 * FALSE if the player quit. finder: a disc image opened with the app (macOS
 * Finder), or "". */
int portLauncherRun(const char* userPath, const char* finder, char* path, size_t size);
/* A disc given at start (the command line, $TTYD_DISC, Finder) that the next portLauncherRun shows chosen
 * instead of playing: "Skip the launcher" off (launcher_ui.cpp) */
void portLauncherPreselect(const char* path);
/* "Skip the launcher" off (settings_aurora.c): a disc given at start then opens the launcher with it chosen */
int portLauncherSkipTurnedOff(void);
/* A disc given at start with "Skip the launcher" on: 1 when it is modded and its notice wasn't answered yet, so the
 * launcher shows once, that disc chosen and its notice asked (launcher_ui.cpp) */
int portLauncherModNoticeDue(const char* path, const char* userPath);
/* A disc given at start under RecompLauncher, "Skip the launcher" on, of another version: that version's build
 * started with it, as the launcher's Play does (never returns then); 0 when it isn't one (launcher_ui.cpp) */
int portLauncherStartOtherVersion(const char* path);
/* --prepare (main_aurora.c) given a disc of another version: that version's build run with --prepare on it, waited
 * for, and this one ends with its status (never returns then); 0 when it isn't one (launcher_ui.cpp) */
int portLauncherPrepareOtherVersion(const char* path);
/* The launcher's and settings page's fonts (port/settings/launcher_style.cpp), once Aurora is up. */
void portUiInit(void);
/* The keyboard's default keys for controller 1, before PADInit, and the
 * keyboard on after it (port/settings/settings_ui.cpp). */
void portKeyboardDefaults(void);
void portKeyboardActivate(void);
/* Before the game starts: waits, on a "Preparing graphics" screen, until Aurora
 * has built every pipeline it knows of (port/settings/features/warmup.cpp). */
void portPipelineWarmupWait(void);
/* The "Preparing graphics" stage drawn into the open frame (warmup.cpp; remake_first.cpp's wait): line under the
 * heading (NULL none), a bar percent full (< 0: a spinner), the note that any button starts the game; and whether
 * any key, click, tap or button was pressed this frame */
void portPreparingStageDraw(float seconds, const char* line, int percent);
int portPreparingSkipPressed(void);
/* The same stage over work that stays on the game's thread, before its first frame (the pictures made from the disc,
 * art_recipes_aurora.c): called before each of total steps (done: 0 first) and once more with done == total. It draws a
 * frame once the work has taken a quarter of a second, ten a second at most, so the window says what it is at and
 * answers. Nothing in scripted runs, unless $TTYD_WARMUP=1. */
void portPreparingWork(int done, int total);
/* A wait inside a game frame (its Aurora frame open), on the same "Preparing graphics" stage: ready(ms) waits up
 * to ms and returns nonzero once done (its value is returned: 1 ready, < 0 failed). Nothing is shown when it is
 * done within showAfterMs; after that the stage is presented frame by frame (the window keeps drawing and
 * answering events) until ready, limitMs in all (returns 0), or any key, click, tap or button (returns 2).
 * Leaves an Aurora frame open for the game. out (or NULL): what the wait was. */
typedef struct PortPreparingWaitStats {
    int result;       /* as returned */
    int waitedMs;     /* the whole wait */
    int frames;       /* stage frames presented (0: done before showAfterMs) */
    int firstMs;      /* from showing to the first present */
    int longestGapMs; /* the longest time between two presents after it */
} PortPreparingWaitStats;
int portPreparingGraphicsWait(int (*ready)(int ms), int limitMs, int showAfterMs, PortPreparingWaitStats* out);

/* Frame interpolation (interp_aurora.c): on (a frame rate above the game's),
 * the frames a second shown (the game's own when off), the count of frames
 * shown for this game frame by the replay path (1 when off; 2 or 3 in turn at
 * 144 Hz), set at each game frame's retrace by portInterpFieldBegin. */
int portInterpActive(void);
int portInterpRate(void);
int portInterpFrames(void);
void portInterpFieldBegin(int drawn);
/* The redraw path's, set there too: the game frame's in-between frames (0 when off), where in-between frame k
 * (1 .. that) falls in it (0..1, at the display's even pace: not k / frames), and whether the next game frame
 * starts between two of the display's frames (a rate not a multiple of the game's: it runs undrawn,
 * battery_aurora.c, and the in-between frames around it take its place). */
int portInterpBetween(void);
float portInterpBetweenT(int k);
int portInterpOffGrid(void);
/* a draw callback the game's own frame must draw the first time it comes (interp_aurora.c) */
int portInterpNeedsOwnFrame(void* callback);
/* $TTYD_INTERP_SMOOTH_FIX (interp_aurora.c): the real clock's fixes; off, every new draw forces its frame drawn */
int portInterpSmoothFix(void);
int portInterpGridForceAll(void);
/* interp_map_aurora.c: the map's animations and moving parts in in-between frames */
void portInterpMapSnapshot(void);
void portInterpMapBlend(float t);
void portInterpMapForget(void);
/* $TTYD_SMOOTH_LOG (tests, smooth_log_aurora.c): each frame shown's time and what it drew */
int portSmoothLogOn(void);
void portSmoothSample(void);
void portInterpSmoothSampleShown(void);
void portSmoothSampleMap(void); /* interp_aurora.c: the game's own frame's (the snapshot) */
void portSmoothShown(unsigned retrace, int kind, float t, long long dueNs, long long presentNs, long long slackUs);
/* The frame rate setting (settings_aurora.c); "display" read again on a display change (vi_aurora.c). */
void portInterpSetRate(const char* rate);
void portInterpDisplayChanged(void);
/* The settings page (port/settings/settings_ui.cpp): an SDL event (F1, F11,
 * a controller's Back, a three-finger tap, the focus), and its draw, over
 * each presented frame. */
void portSettingsEvent(const void* sdlEvent);
void portSettingsDraw(void);
/* There is a frame to blend toward (not a map or battle change). */
int portInterpReady(void);
/* Draws the scene t (0..1) of the way from the frame shown to the next one,
 * leaving the game's state as it was. FALSE if there is nothing to blend. */
int portInterpDraw(float t);
/* Frame advance: this frame drawn again (FALSE if there is no scene). */
int portInterpRedraw(void);
/* The retrace's in-between frames are done: keep this frame's state. */
void portInterpFrameDone(void);

#ifdef __cplusplus
}
#endif

#endif
