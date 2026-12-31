/* remake_sound_play_pc.c on tables and numbers of our own: the draws of each kind of sequence, how rows join, the limits, the
 * events, and the file the tables are kept in.
 *
 *   clang -Iport/include -Iport/src/common tests/port/remake_sound_play_test.c port/src/common/remake_sound_play_pc.c
 *   port/src/common/file_pc.c */
#include "remake_sound_play.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int sBad;
#define CHECK(c, ...)                    \
    do {                                 \
        if (!(c)) {                      \
            sBad++;                      \
            printf("FAIL %d: ", __LINE__); \
            printf(__VA_ARGS__);         \
            printf("\n");                \
        }                                \
    } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-4f)

static float sF[RSF_COUNT];

static void unset(void) {
    int i;
    for (i = 0; i < RSF_COUNT; i++) {
        sF[i] = RSP_UNSET;
    }
}

/* a complete row: a wave of its own */
static void whole(float volume) {
    int i;
    for (i = 0; i < RSF_COUNT; i++) {
        sF[i] = 0.f;
    }
    sF[RSF_VOLUME] = volume;
    sF[RSF_FIELD] = sF[RSF_BATTLE] = sF[RSF_SCALE] = sF[RSF_SUSTAIN] = 1.f;
    sF[RSF_PRIORITY] = 64;
    sF[RSF_FILTER] = sF[RSF_START] = sF[RSF_RSTART] = RSP_UNSET;
}

static void call(void) { /* (a row that names another) */
    unset();
    sF[RSF_LOOKUP] = 1.f;
}

static void member(const char* s) {
    rspAddMember(s, "", "", sF);
}

static void varied(int type, const char* name, int n) {
    char m[64];
    int i;
    whole(1.f);
    rspAddTop(type, name, "", "", "", sF);
    for (i = 0; i < n; i++) {
        snprintf(m, sizeof(m), "%s_%d", name, i + 1);
        whole(1.f);
        member(m);
    }
}

static void tables(void) {
    const char *none[4] = {"", "", "", ""}, *low[4] = {"set", "", "", ""};
    const char *trig[2] = {"down", "up"}, *acts[2] = {"lower", "to1"};
    int i;
    rspClear();
    varied(RSP_RANDOM, "ran", 4);
    varied(RSP_RANDOM, "two", 2);
    varied(RSP_SHUFFLE, "shu", 5);
    varied(RSP_CYCLE, "cyc", 3);
    /* layers with their own delays; one that hums on, one that only rumbles, one that makes no sound */
    whole(0.5f);
    sF[RSF_PITCH] = 0.25f;
    sF[RSF_DELAY] = 10.f;
    sF[RSF_RELEASE] = RSP_UNSET;
    rspAddTop(RSP_PARALLEL, "par", "", "", "", sF);
    for (i = 0; i < 3; i++) {
        whole(0.2f * (float)(i + 1));
        sF[RSF_DELAY] = 100.f * (float)i;
        sF[RSF_PITCH] = -0.5f;
        sF[RSF_RELEASE] = 30.f * (float)i;
        member(i == 0 ? "a" : i == 1 ? "b" : "c");
    }
    whole(1.f);
    member("VIB_x");
    sF[RSF_SILENT] = 1.f;
    member("d");
    /* 0.5 * (0.4 in place of 0.7) * 0.6 */
    whole(0.7f);
    rspAddTop(RSP_PARALLEL, "inner", "", "", "", sF);
    whole(0.6f);
    member("w");
    whole(0.5f);
    rspAddTop(RSP_PARALLEL, "outer", "", "", "", sF);
    call();
    sF[RSF_VOLUME] = 0.4f;
    member("inner");
    whole(0.5f);
    rspAddTop(RSP_PARALLEL, "outer2", "", "", "", sF);
    call();
    member("inner");
    /* a member of the sequence's own name: the wave (lookup 0), and one that would go round for ever (lookup 1) */
    whole(1.f);
    rspAddTop(RSP_PARALLEL, "self", "", "", "", sF);
    whole(1.f);
    member("self");
    whole(1.f);
    rspAddTop(RSP_PARALLEL, "ring", "", "", "", sF);
    call();
    member("ring");
    /* a chain of rows too deep */
    for (i = 0; i < 20; i++) {
        char n[16], s[16];
        snprintf(n, sizeof(n), "deep%d", i);
        snprintf(s, sizeof(s), "deep%d", i + 1);
        call();
        rspAddTop(RSP_VOICE, n, s, "", "", sF);
    }
    /* one after another; a voice that names a voice */
    whole(1.f);
    rspAddTop(RSP_AFTER, "aft", "", "", "", sF);
    member("x");
    member("y");
    whole(0.6f);
    sF[RSF_BATTLE] = 1.5f;
    sF[RSF_ATTACK] = 20.f;
    rspAddTop(RSP_VOICE, "base", "wave", "grp", "", sF);
    call();
    sF[RSF_VOLUME] = 0.45f;
    sF[RSF_SUSTAIN] = 0.5f;
    rspAddTop(RSP_VOICE, "mini", "base", "", "", sF);
    /* the limits */
    whole(1.f);
    sF[RSF_THIN_MS] = 75.f;
    rspAddTop(RSP_VOICE, "thin", "wave", "", "", sF);
    whole(1.f);
    sF[RSF_THIN_RANGE] = 240.f;
    sF[RSF_THIN_VOLUME] = 0.4f;
    rspAddTop(RSP_VOICE, "soft", "wave", "", "", sF);
    whole(1.f);
    sF[RSF_LIMIT] = 2.f;
    rspAddTop(RSP_VOICE, "lim", "wave", "", "", sF);
    sF[RSF_KEEP_OLDEST] = 1.f;
    rspAddTop(RSP_VOICE, "keep", "wave", "", "", sF);
    whole(1.f);
    rspAddTop(RSP_VOICE, "crowd", "wave", "grp", "", sF);
    sF[RSF_PRIORITY] = 90.f;
    rspAddTop(RSP_VOICE, "first", "wave", "grp", "", sF);
    whole(1.f);
    rspAddTop(RSP_VOICE, "duck", "wave", "", "ts", sF);
    rspAddGroup("top", "", 0, 0.5f, 0.f, none);
    rspAddGroup("grp", "top", 5, 1.f, 0.f, low);
    rspAddAction("lower", 1, 0.7f, 80.f, 1, 0.3f, 0.f);
    rspAddAction("to1", 1, 1.f, 160.f, 0, 0.f, 0.f);
    rspAddTrigger("down", 0, 0.f, "lower");
    rspAddTrigger("up", 1, 0.f, "to1");
    rspAddTriggerSet("ts", trig, 2);
    rspAddActionSet("set", acts, 2);
    CHECK(rspSettle(), "settle");
}

static const char* one(int top) {
    RspPlay p;
    rspPlay(top, 0, &p);
    return p.layers == 1 ? p.layer[0].wave : "";
}

static void draws(void) {
    int i, n[8] = {0}, last = -1, runs = 0;
    int top = rspFind("ran");
    for (i = 0; i < 1000; i++) {
        const int k = one(top)[4] - '1';
        CHECK(k >= 0 && k < 4 && k != last, "random %d after %d", k, last);
        n[k & 7]++;
        last = k;
    }
    for (i = 0; i < 4; i++) {
        CHECK(n[i] > 180 && n[i] < 320, "random member %d drawn %d of 1000", i, n[i]);
    }
    top = rspFind("two"); /* (two members may repeat) */
    for (i = 0, last = -1; i < 1000; i++) {
        const int k = one(top)[4] - '1';
        runs += k == last;
        last = k;
    }
    CHECK(runs > 400 && runs < 600, "two members: %d repeats", runs);
    top = rspFind("shu");
    for (i = 0, last = -1; i < 200; i++) {
        int seen = 0, k;
        for (k = 0; k < 5; k++) {
            const int m = one(top)[4] - '1';
            CHECK(m != last, "shuffle repeats %d", m);
            seen |= 1 << m;
            last = m;
        }
        CHECK(seen == 31, "shuffle round %d: %x", i, seen);
    }
    top = rspFind("cyc");
    for (i = 0; i < 1000; i++) {
        CHECK(one(top)[4] - '1' == i % 3, "cycle at %d", i);
    }
    CHECK(rspVariedOf("shu_3") == rspFind("shu") && rspVariedOf("shu_9") == -1 && rspVariedOf("a") == -1 &&
              rspVariedOf("par_1") == -1,
          "members of");
}

static void joins(void) {
    RspPlay p;
    int i;
    rspPlay(rspFind("par"), 0, &p);
    CHECK(p.layers == 3, "parallel layers %d", p.layers);
    for (i = 0; i < 3; i++) {
        const RspLayer* l = &p.layer[i];
        CHECK(NEAR(l->delay, 10.f + 100.f * (float)i) && NEAR(l->volume, 0.1f * (float)(i + 1)) && NEAR(l->pitch, -0.25f) &&
                  NEAR(l->release, 30.f * (float)i),
              "layer %d: delay %g volume %g pitch %g release %g", i, l->delay, l->volume, l->pitch, l->release);
    }
    rspPlay(rspFind("outer"), 0, &p);
    CHECK(p.layers == 1 && NEAR(p.layer[0].volume, 0.12f), "outer %g", p.layer[0].volume);
    rspPlay(rspFind("outer2"), 0, &p);
    CHECK(p.layers == 1 && NEAR(p.layer[0].volume, 0.21f), "outer2 %g", p.layer[0].volume);
    rspPlay(rspFind("self"), 0, &p);
    CHECK(p.layers == 1 && !p.deep && strcmp(p.layer[0].wave, "self") == 0, "self");
    rspPlay(rspFind("ring"), 0, &p);
    CHECK(p.layers == 1 && p.deep, "ring");
    rspPlay(rspFind("deep0"), 0, &p);
    CHECK(p.layers == 1 && p.deep, "deep");
    rspPlay(rspFind("aft"), 0, &p);
    CHECK(p.layers == 2 && p.layer[0].stage == 0 && p.layer[1].stage == 1, "after");
    rspPlay(rspFind("mini"), 0, &p);
    CHECK(p.layers == 1 && strcmp(p.layer[0].wave, "wave") == 0 && NEAR(p.layer[0].volume, 0.45f) &&
              NEAR(p.layer[0].mode[0], 1.f) && NEAR(p.layer[0].mode[1], 1.5f) && p.layer[0].envelopes == 1 &&
              NEAR(p.layer[0].envelope[0].attack, 20.f) && NEAR(p.layer[0].envelope[0].sustain, 0.5f) &&
              strcmp(rspGroupName(p.layer[0].group), "grp") == 0,
          "mini");
}

/* n plays of name, one each step ms: how many voices are left (starts: how many began) */
static int crowd(const char* name, int n, float step, int* starts, float* volume) {
    static RspLive live[64];
    unsigned char stop[64];
    int i, k, left = 0;
    memset(live, 0, sizeof(live));
    *starts = 0;
    for (i = 0; i < n; i++) {
        RspPlay p;
        float low;
        memset(stop, 0, sizeof(stop));
        rspPlay(rspFind(name), 0, &p);
        if (rspAdmit(&p, (unsigned)i + 1, 1000.f + step * (float)i, live, 64, stop, volume, &low) == RSP_OK) {
            ++*starts;
            for (k = 0; live[k].used != 0; k++) {
            }
            live[k].used = 1;
            live[k].play = (unsigned)i + 1;
            live[k].start = 1000.f + step * (float)i;
            live[k].group = p.layer[0].group;
            live[k].priority = p.layer[0].priority;
            memcpy(live[k].path, p.layer[0].path, sizeof(live[k].path));
        }
    }
    for (k = 0; k < 64; k++) {
        left += live[k].used == 1;
    }
    return left;
}

static void limits(void) {
    int starts, left;
    float v;
    left = crowd("thin", 6, 20.f, &starts, &v);
    CHECK(starts == 2 && left == 2, "thinned: %d started", starts); /* (0 and 80 of 0..100 ms) */
    left = crowd("lim", 10, 20.f, &starts, &v);
    CHECK(starts == 10 && left == 2, "limit: %d started, %d left", starts, left);
    left = crowd("keep", 10, 20.f, &starts, &v);
    CHECK(starts == 2 && left == 2, "keep the oldest: %d started, %d left", starts, left);
    left = crowd("crowd", 10, 20.f, &starts, &v);
    CHECK(starts == 10 && left == 5, "group: %d started, %d left", starts, left);
    crowd("soft", 3, 20.f, &starts, &v);
    CHECK(starts == 3 && v < 0.72f && v > 0.65f, "turned down: %g", v);
}

static void events(void) {
    RspPlay p;
    const int g = 1;
    rspEventReset();
    rspEventStep(16.f);
    CHECK(NEAR(rspGroupVolume(g), 0.5f), "at rest %g", rspGroupVolume(g));
    rspPlay(rspFind("duck"), 0, &p);
    CHECK(p.triggerCount == 1, "triggers %d", p.triggerCount);
    rspEventStart(&p, 7);
    rspEventStep(40.f);
    CHECK(NEAR(rspGroupVolume(g), 0.5f * 0.85f) && NEAR(rspGroupMuffle(g), 0.3f), "half way down %g", rspGroupVolume(g));
    rspEventStep(500.f);
    CHECK(NEAR(rspGroupVolume(g), 0.5f * 0.7f), "down %g", rspGroupVolume(g));
    rspEventEnd(6); /* (another sound's end) */
    rspEventStep(500.f);
    CHECK(NEAR(rspGroupVolume(g), 0.5f * 0.7f), "still down %g", rspGroupVolume(g));
    rspEventEnd(7);
    rspEventStep(80.f);
    CHECK(NEAR(rspGroupVolume(g), 0.5f * 0.85f), "half way up %g", rspGroupVolume(g));
    rspEventStep(500.f); /* (the volume by its own way back; the low-pass, with none, to neutral) */
    CHECK(NEAR(rspGroupVolume(g), 0.5f) && NEAR(rspGroupMuffle(g), 0.f), "back %g %g", rspGroupVolume(g),
          rspGroupMuffle(g));
}

int main(void) {
    const char* file = "remake_sound_play_test.bin";
    int round;
    tables();
    for (round = 0; round < 2; round++) { /* (as made, then as read back) */
        draws();
        joins();
        limits();
        events();
        if (round == 0) {
            const int n = rspTopCount();
            CHECK(rspWrite(file, "key 1"), "write");
            CHECK(!rspRead(file, "key 2") && !rspReady(), "another key");
            CHECK(rspRead(file, "key 1") && rspTopCount() == n, "read");
        }
    }
    remove(file);
    printf("remake_sound_play_test: %s\n", sBad ? "FAILED" : "ok");
    return sBad != 0;
}
