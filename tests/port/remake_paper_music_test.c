/* remake_paper_music.h on sines of our own: nothing done at 0, how much a high tone loses, sides brought together, no step
 * as an amount moves.
 *
 *   clang -Iport/src/common tests/port/remake_paper_music_test.c -o t && ./t */
#include "remake_paper_music.h"

#include <stdio.h>
#include <string.h>

#define RATE 48000.f
#define N 48128 /* (whole blocks of 256) */
static short sIn[N * 2], sOut[N * 2];
static int sBad;
#define CHECK(c, ...) ((c) ? (void)0 : (void)(sBad++, printf("FAIL %d: ", __LINE__), printf(__VA_ARGS__), printf("\n")))

static void sine(float hz, float left, float right) {
    int i;
    for (i = 0; i < N; i++) {
        const float v = sinf(6.2831853f * fmodf(hz * (float)i / RATE, 1.f)) * 12000.f;
        sIn[i * 2] = (short)(v * left);
        sIn[i * 2 + 1] = (short)(v * right);
    }
    memcpy(sOut, sIn, sizeof(sOut));
}

static double rms(const short* s, int side, int from) {
    double e = 0;
    int i;
    for (i = from; i < N; i++) {
        e += (double)s[i * 2 + side] * s[i * 2 + side];
    }
    return sqrt(e / (N - from));
}

static void run(PaperMusic* m, float low, float narrow) {
    int i;
    for (i = 0; i + 256 <= N; i += 256) {
        paperMusicRun(m, sOut + i * 2, 256, RATE, low, narrow);
    }
}

int main(void) {
    PaperMusic m;
    double db;
    int i, step = 0;

    memset(&m, 0, sizeof(m));
    sine(1000.f, 1.f, 0.5f);
    run(&m, 0.f, 0.f);
    CHECK(memcmp(sIn, sOut, sizeof(sIn)) == 0, "at nothing the samples changed");

    memset(&m, 0, sizeof(m));
    sine(8000.f, 1.f, 1.f);
    run(&m, 0.2f, 0.f);
    db = 20.0 * log10(rms(sOut, 0, N / 2) / rms(sIn, 0, N / 2));
    CHECK(db < -3.0 && db > -5.0, "8 kHz lost %.2f dB", db);
    memset(&m, 0, sizeof(m));
    sine(300.f, 1.f, 1.f);
    run(&m, 0.2f, 0.f);
    db = 20.0 * log10(rms(sOut, 0, N / 2) / rms(sIn, 0, N / 2));
    CHECK(db > -0.1, "300 Hz lost %.2f dB", db);

    /* one side only: at 1 it is in both alike */
    memset(&m, 0, sizeof(m));
    sine(500.f, 1.f, 0.f);
    run(&m, 0.f, 1.f);
    CHECK(fabs(rms(sOut, 0, N / 2) - rms(sOut, 1, N / 2)) < 2.0, "the sides differ at full");

    /* on and off again over a second each way: no step bigger than the tone's own, and then untouched */
    memset(&m, 0, sizeof(m));
    sine(200.f, 1.f, 0.6f);
    for (i = 0; i + 256 <= N; i += 256) {
        const float t = (float)i / N, a = t < 0.4f ? t / 0.4f : t < 0.8f ? (0.8f - t) / 0.4f : 0.f;
        paperMusicRun(&m, sOut + i * 2, 256, RATE, 0.2f * a, 0.5f * a);
    }
    for (i = 1; i < N; i++) {
        const int d = sOut[i * 2] - sOut[i * 2 - 2];
        step = d > step ? d : -d > step ? -d : step;
    }
    CHECK(step < 500, "a step of %d", step); /* (the tone's own: 12000 * 2 pi * 200 / 48000 = 314) */
    CHECK(memcmp(sIn + (N - 4800) * 2, sOut + (N - 4800) * 2, 4600 * 2 * sizeof(short)) == 0, "not untouched after");

    printf(sBad ? "%d failed\n" : "remake_paper_music_test: all passed\n", sBad);
    return sBad != 0;
}
