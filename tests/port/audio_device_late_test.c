/* audio_device_late_test: a game started with no sound device has sound once there is one (libs/musyx/src/musyx/runtime/
 * hw_pc.c built as Aurora's, on SDL's dummy driver, its first tries failing: $TTYD_AUDIO_OPEN_FAILS); paused meanwhile it
 * stays so, a changed setting tries at once, and with $TTYD_FAST no device is ever opened. The mixer is the test's own:
 * silence, counted. */
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int salInitAi(void (*callback)(void), unsigned unk, unsigned* outFreq);
int salStartAi(void);
int salExitAi(void);
void salPcAuroraPump(double seconds);
void salPcSetPaused(int paused);

/* what hw_pc.c asks of MusyX and the port */
unsigned char synthInfo[1 << 16];
unsigned synthFlags;
unsigned short* dspCmdList;
const int* salPcRear(int which) {
    static const int kSilence[512];
    (void)which;
    return kSilence;
}
static int sSetting[2] = {0, 1}; /* speakers, audio_48k */
static SDL_AtomicInt sQuanta;    /* mixed on the device's thread */
static SDL_ThreadID sGame;
void salPcQuantumTick(void) {
    if (SDL_GetCurrentThreadID() != sGame) {
        SDL_AddAtomicInt(&sQuanta, 1);
    }
}
void salPcRunCommandList(unsigned short* list) { (void)list; }
void salBuildCommandList(short* dest, unsigned delay) { (void)dest, (void)delay; }
void salPcSetDiscreteRear(int on) { (void)on; }
void portAIRunDMACallback(void) {}
void portAISetDMABuffer(void* p) { (void)p; }
void portAudioMixExtra(short* pcm, unsigned frames) { (void)pcm, (void)frames; }
void portAudioMixUpdate(void) {}
void portHrtfProcess(short* s, const int* a, const int* b, const int* c, unsigned n) { (void)s, (void)a, (void)b, (void)c, (void)n; }
int portLockstep(void) { return 0; }
unsigned VIGetRetraceCount(void) { return 0; }
double ttyd_sin(double x) { return sin(x); }
int* portSettingsDeclare(const char* key, int def, int lo, int hi) {
    (void)def, (void)lo, (void)hi;
    return &sSetting[strcmp(key, "speakers") != 0];
}

static void mixed(void) {}
static int sBad;
static void check(int is, const char* what) {
    printf("%s: %s\n", is ? "ok" : "FAILED", what);
    sBad += !is;
}
/* ms of the game's frames; the quanta the device asked for meanwhile */
static int play(int ms) {
    const Uint64 end = SDL_GetTicks() + (Uint64)ms;
    SDL_SetAtomicInt(&sQuanta, 0);
    while (SDL_GetTicks() < end) {
        salPcAuroraPump(1.0 / 60.0);
        SDL_Delay(16);
    }
    return SDL_GetAtomicInt(&sQuanta);
}

int main(int argc, char** argv) {
    unsigned rate;
    const int fast = argc > 1 && strcmp(argv[1], "fast") == 0;
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    sGame = SDL_GetCurrentThreadID();
#ifdef _WIN32
    _putenv(fast ? "TTYD_FAST=1" : "TTYD_AUDIO_OPEN_FAILS=2");
#else
    setenv(fast ? "TTYD_FAST" : "TTYD_AUDIO_OPEN_FAILS", fast ? "1" : "2", 1);
#endif
    salInitAi(mixed, 0, &rate);
    salStartAi();
    if (fast) {
        play(100);
        sSetting[1] = 0;
        check(play(2500) == 0 && !SDL_WasInit(SDL_INIT_AUDIO), "a test's run opens no device, a setting changed or not");
    } else {
        check(play(1000) == 0, "started with no device: silent");
        check(play(1500) == 0, "the second try finds none either");
        check(play(2500) > 10, "the third one does: the device plays");
        salPcSetPaused(1);
        SDL_Delay(200);
        check(play(300) == 0, "paused, it is still");
        sSetting[1] = 0;
        check(play(300) == 0, "another rate, paused: still");
        salPcSetPaused(0);
        check(play(500) > 10, "played on: heard");
    }
    salExitAi();
    printf(sBad ? "%d wrong\n" : "audio_device_late_test: all well\n", sBad);
    return sBad != 0;
}
