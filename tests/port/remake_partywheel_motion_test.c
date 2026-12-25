/* The partner ring's motion as it is let go (port/src/aurora/remake_partywheel_motion.c) on layouts of our own: which clip,
 * bone and material each moment asks for, its lengths, and what a copy without them gives.
 *
 *   clang -Iport/include tests/port/remake_partywheel_motion_test.c port/src/aurora/remake_partywheel_motion.c */
#include "port/remake_layout.h"
#include "port/remake_partywheel.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

struct PortRemakeLayout {
    const char* rel;
};
static const PortRemakeLayout kFiles[3] = {{"ui/cmn/#he9169a606135390e.bfres.zst"},  /* the ring */
                                           {"ui/cmn/#haca2b18a983cd582.bfres.zst"},  /* a face */
                                           {"ui/cmn/#h19b53a85180aefd3.bfres.zst"}}; /* the black */
static int sBad, sGone; /* (the copy has none of it) */
static int sOdd;        /* (a clip of a length no menu's has) */

const PortRemakeLayout* portRemakeLayout(const char* rel) {
    int i;
    for (i = 0; i < 3 && !sGone; i++) {
        if (strcmp(kFiles[i].rel, rel) == 0) {
            return &kFiles[i];
        }
    }
    return NULL;
}
/* each clip: its file, its key, its frames, and a value going from a to b along it */
typedef struct Clip {
    int file;
    const char *anim, *on;
    int value; /* (a bone's value; -1 a material's strength) */
    int frames;
    float a, b;
} Clip;
static const Clip kClips[] = {{0, "#h83d564c9a0650f35", "Ring", 1, 8, 1.f, 0.f},
                              {0, "#h83d564c9a0650f35", "#hd7d11560966baa37", -1, 8, 1.f, 0.f},
                              {0, "#hdfb5d1bfba5032d0", "#hd7d11560966baa37", -1, 10, 0.f, 1.f},
                              {1, "#h6ddc3fdc7c0cb9ec", "#h0a62c602a841010c", -1, 10, 0.f, 1.f},
                              {1, "#h843d1ba6aaaf2a99", "#h0a62c602a841010c", -1, 6, 1.f, 0.f},
                              {1, "#hd37d4f7d906eda2f", "#hf999c0199ff43231", 0, 20, 1.f, 2.f},
                              {1, "#hd37d4f7d906eda2f", "#hf999c0199ff43231", 1, 20, 1.f, 3.f},
                              {1, "#hd37d4f7d906eda2f", "#hf999c0199ff43231", 7, 20, 100.f, 110.f},
                              {1, "#hd37d4f7d906eda2f", "#hf999c0199ff43231", 8, 20, 50.f, 90.f},
                              {1, "#hd37d4f7d906eda2f", "#h493aa7407897a667", 0, 20, 1.f, 2.f},
                              {1, "#hd37d4f7d906eda2f", "#h493aa7407897a667", 8, 20, -7.f, -7.f},
                              {1, "#hd37d4f7d906eda2f", "#heedd3c6c8ee9084b", -1, 20, 1.f, 0.f},
                              {2, "#h24cdaea30e083553", "#h739a32fb79ab8607", -1, 16, 0.f, 0.5f}};
#define CLIPS (int)(sizeof(kClips) / sizeof(kClips[0]))

static int find(const PortRemakeLayout* l, const char* anim, const char* on, int value, float frame, float* out) {
    int i;
    for (i = 0; i < CLIPS; i++) {
        const Clip* c = &kClips[i];
        if (&kFiles[c->file] == l && strcmp(c->anim, anim) == 0 && strcmp(c->on, on) == 0 && c->value == value) {
            const float t = frame <= 0.f ? 0.f : frame >= (float)c->frames ? 1.f : frame / (float)c->frames;
            *out = c->a + (c->b - c->a) * t;
            return 1;
        }
    }
    return 0;
}
static int frames(const PortRemakeLayout* l, const char* anim, int material) {
    int i;
    for (i = 0; i < CLIPS; i++) {
        if (&kFiles[kClips[i].file] == l && strcmp(kClips[i].anim, anim) == 0 && (kClips[i].value < 0) == material) {
            return sOdd ? 5000 : kClips[i].frames;
        }
    }
    return -1;
}
int portRemakeLayoutAnim(const PortRemakeLayout* l, const char* anim, const char* bone, int value, float f, float* out) {
    return find(l, anim, bone, value, f, out);
}
int portRemakeLayoutMatAnim(const PortRemakeLayout* l, const char* anim, const char* material, const char* param,
                            int component, float f, float* out) {
    return strcmp(param, "opacity") == 0 && component == 0 && find(l, anim, material, -1, f, out);
}
int portRemakeLayoutAnimFrames(const PortRemakeLayout* l, const char* anim) { return frames(l, anim, 0); }
int portRemakeLayoutMatAnimFrames(const PortRemakeLayout* l, const char* anim) { return frames(l, anim, 1); }
int portRemakeLayoutBox(const PortRemakeLayout* l, const char* bone, float* x0, float* y0, float* x1, float* y1) {
    if (l != &kFiles[1] || strcmp(bone, "#h493aa7407897a667") != 0) {
        return 0;
    }
    *x0 = *y0 = -30.f;
    *x1 = *y1 = 30.f;
    return 1;
}

#define NEAR(a, b)                                                                       \
    do {                                                                                 \
        const float x_ = (float)(a), y_ = (float)(b);                                    \
        if (fabsf(x_ - y_) > 1e-3f) {                                                    \
            sBad++;                                                                      \
            printf("FAIL %d: %s is %g, not %g\n", __LINE__, #a, (double)x_, (double)y_); \
        }                                                                                \
    } while (0)

int main(void) {
    float x, y, sx, sy, size, a;
    /* the closing: the ring's own way out, whole at its start and gone at its end */
    NEAR(portRemakePartyWheelCloseFrames(), 8);
    NEAR(portRemakePartyWheelClose(0), 1);
    NEAR(portRemakePartyWheelClose(4), 0.5f);
    NEAR(portRemakePartyWheelClose(99), 0);
    NEAR(portRemakePartyWheelAlpha(0, 1, 2), 0.75f);
    NEAR(portRemakePartyWheelAlpha(1, 1, 3), 0.5f);
    NEAR(portRemakePartyWheelAlpha(1, 1, 99), 0);
    NEAR(portRemakePartyWheelAlpha(0, 0, 5), 0.5f);
    NEAR(portRemakePartyWheelAlpha(1, 0, 99), 1);
    /* the chosen face's moment: from where it rests, whatever place that is in the copy */
    NEAR(portRemakePartyWheelDecideFrames(), 20);
    portRemakePartyWheelDecide(0, &x, &y, &sx, &sy);
    NEAR(x, 0);
    NEAR(y, 0);
    NEAR(sx, 1);
    NEAR(sy, 1);
    portRemakePartyWheelDecide(10, &x, &y, &sx, &sy);
    NEAR(x, 5);
    NEAR(y, 20);
    NEAR(sx, 1.5f);
    NEAR(sy, 2);
    /* its effect: the box at its size, gone with its strength */
    NEAR(portRemakePartyWheelEffectAt(10, &size, &y, &a), 1);
    NEAR(size, 90);
    NEAR(y, -7);
    NEAR(a, 0.5f);
    NEAR(portRemakePartyWheelEffectAt(20, &size, &y, &a), 0);
    /* the black, up to its own strength and no further */
    NEAR(portRemakePartyWheelBlack(0), 0);
    NEAR(portRemakePartyWheelBlack(8), 0.25f);
    NEAR(portRemakePartyWheelBlack(500), 0.5f);
    /* a clip of an absurd length: no closing, no moment (the ring goes at once, as before) */
    sOdd = 1;
    NEAR(portRemakePartyWheelCloseFrames(), 0);
    NEAR(portRemakePartyWheelDecideFrames(), 0);
    sOdd = 0;
    /* a copy without them */
    sGone = 1;
    NEAR(portRemakePartyWheelCloseFrames(), 0);
    NEAR(portRemakePartyWheelDecideFrames(), 0);
    NEAR(portRemakePartyWheelClose(3), 1);
    NEAR(portRemakePartyWheelAlpha(1, 1, 3), 1);
    NEAR(portRemakePartyWheelBlack(9), 0);
    NEAR(portRemakePartyWheelEffectAt(10, &size, &y, &a), 0);
    portRemakePartyWheelDecide(10, &x, &y, &sx, &sy);
    NEAR(x + y, 0);
    NEAR(sx + sy, 2);
    printf("remake_partywheel_motion_test: %s\n", sBad ? "FAILED" : "all passed");
    return sBad != 0;
}
