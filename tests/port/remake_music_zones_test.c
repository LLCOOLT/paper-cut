/* remake_music_zones_pc.c on zones of our own: each shape's distance, the first frame in a room, how a mark takes over,
 * the masks, a circle and a placed voice.
 *
 *   clang -Iport/include -Iport/src/common tests/port/remake_music_zones_test.c \
 *       port/src/common/remake_music_zones_pc.c port/src/common/remake_sound_play_pc.c port/src/common/file_pc.c */
#include "port/remake_music_zones.h"
#include "remake_sound_play.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int sBad;
#define NEAR(a, b)                                                                  \
    do {                                                                            \
        const float x_ = (a), y_ = (b);                                             \
        if (fabsf(x_ - y_) > 1e-3f) {                                               \
            sBad++;                                                                 \
            printf("FAIL %d: %s is %g, not %g\n", __LINE__, #a, (double)x_, (double)y_); \
        }                                                                           \
    } while (0)

static const RspPlace kLine = {3, {0, 0, 0}, {10, 5, 0}};
static const RspPlace kBox = {4, {30, 0, 5}, {20, 5, -5}}; /* (its corners either way round) */
static const RspPlace kRound = {5, {50, 0, 0}, {50, 5, 4}};
static const RspPlace kAll = {1, {0, 0, 0}, {0, 0, 0}};

static float off(const RspPlace* p, float x, float y, float z) {
    const float at[3] = {x, y, z};
    return rmzDistance(p, at, 0);
}

static int step(RmZones* z, float x, float ms) {
    const float at[3] = {x, 1, 0};
    return rmzStep(z, at, ms);
}

int main(void) {
    RmZones z;
    const RspZone* set;
    int n = 0;
    NEAR(off(&kLine, 5, 2, 0), 0);
    NEAR(off(&kLine, 5, 2, 3), 3);
    NEAR(off(&kLine, 13, 2, 4), 5);
    NEAR(off(&kLine, 5, 8, 4), 5);
    NEAR(off(&kBox, 25, 2, 0), 0);
    NEAR(off(&kBox, 33, 9, 5), 5);
    NEAR(off(&kRound, 50, 2, 4), 0);
    NEAR(off(&kRound, 50, 2, 10), 6);
    NEAR(off(&kAll, 999, 999, 999), 0);

    rspClear();
    rspAddZoneSet("room");
    rspAddZone("a", 6, 1000, 0.5f, 1, 2, &kLine, 1);
    rspAddZone("b", 6, 0, 0.25f, 0, 3, &kBox, 1);
    rspAddZone("c", 6, 500, 1.5f, 4, 0, &kBox, 1); /* (where b is: the first of the two holds) */
    rspAddZone("d", 12, 2, 0.8f, 8, 1, &kRound, 1);
    rspAddZone("e", 1, 0, 1, 0, 1, &kLine, 1);
    { /* (the tables answer once there is a sound in them) */
        float f[RSF_COUNT];
        int i;
        for (i = 0; i < RSF_COUNT; i++) {
            f[i] = 0.f;
        }
        rspAddTop(RSP_VOICE, "s", "s", "", "", f);
    }
    rspSettle();
    set = rspZoneSet("room", &n);
    if (set == NULL || n != 5) {
        printf("FAIL: the set isn't there (%d)\n", n);
        return 1;
    }

    /* the way in: the nearest at any distance, at once, its first tracks alone */
    rmzReset(&z);
    rmzSet(&z, set, n, 1);
    step(&z, -20, 16);
    NEAR((float)z.current, 0);
    NEAR(z.level[0], 0.5f);
    NEAR(z.level[1], 1);
    /* a piece begun with the way in takes it, a later one doesn't */
    rmzNewMusic(&z, 1);
    NEAR(z.level[0], 0.5f);
    rmzNewMusic(&z, 0);
    NEAR(z.level[0], 1);
    /* not over yet at 1.1 units, over at 0.9: both masks, a fade of 0 at once */
    NEAR((float)step(&z, 18.9f, 16), 0);
    NEAR((float)step(&z, 19.1f, 16), 1);
    NEAR((float)z.current, 1);
    NEAR(z.level[0], 0.25f);
    NEAR(z.level[1], 0.25f);
    NEAR(z.level[2], 1);
    /* away from it: it stays */
    step(&z, 15, 16);
    NEAR(z.level[0], 0.25f);
    /* back to the first: straight up over its fade */
    step(&z, 10, 250);
    NEAR(z.level[0], 0.3125f);
    step(&z, 10, 250);
    NEAR(z.level[1], 0.375f);
    step(&z, 10, 5000);
    NEAR(z.level[0], 0.5f);
    /* the circle: whole inside its inner radius, half between, none at the rim and beyond; its first tracks alone */
    step(&z, 50, 16);
    NEAR(z.level[3], 0.8f);
    step(&z, 53, 16);
    NEAR(z.level[3], 0.4f);
    step(&z, 54, 16);
    NEAR(z.level[3], 0);
    NEAR(z.level[0], 0.5f);

    /* another set while he is in the room: nothing moves until he reaches a mark */
    rmzSet(&z, set, n, 0);
    NEAR((float)step(&z, 14, 16), 0);
    NEAR(z.level[0], 0.5f);
    NEAR((float)step(&z, 20, 16), 1);
    NEAR(z.level[0], 0.25f);
    /* a room joined wrongly: every track stays whole */
    rmzReset(&z);
    rmzSet(&z, set, n, 1);
    step(&z, 5000, 16);
    NEAR((float)z.far, 1);
    NEAR(z.level[0], 1);
    {
        const float in[3] = {5, 1, 0}, gone[3] = {5, 1, 400};
        NEAR(rmzVoice(&set[4], in), 1);
        NEAR(rmzVoice(&set[4], gone), 0);
    }
    printf("remake_music_zones_test: %s\n", sBad ? "FAILED" : "all passed");
    return sBad != 0;
}
