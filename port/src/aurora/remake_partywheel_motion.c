/* The remake's partner ring: its motion as it is let go and the black behind it, frame by frame from the player's own
 * layouts (port/include/port/remake_partywheel.h). None of its lengths, sizes or strengths is here. Checked by
 * tests/port/remake_partywheel_motion_test.c */
#include "port/remake_layout.h"
#include "port/remake_partywheel.h"

#include <stddef.h>

#define L_RING "ui/cmn/#he9169a606135390e.bfres.zst"
#define L_ICON "ui/cmn/#haca2b18a983cd582.bfres.zst"
#define L_FADE "ui/cmn/#h19b53a85180aefd3.bfres.zst"
/* the ring's closing, its picture's material; the icon's coming, going and chosen, its material; the thin black's coming, its
   material */
#define A_OUT "#h83d564c9a0650f35"
#define A_IN "#hdfb5d1bfba5032d0"
#define M_RING "#hd7d11560966baa37"
#define A_ICON_IN "#h6ddc3fdc7c0cb9ec"
#define A_ICON_OUT "#h843d1ba6aaaf2a99"
#define A_ICON_DECIDE "#hd37d4f7d906eda2f"
#define B_ICON_MOVE "#hf999c0199ff43231"
#define B_ICON_EFFECT "#h493aa7407897a667"
#define M_EFFECT "#heedd3c6c8ee9084b"
#define M_ICON "#h0a62c602a841010c"
#define A_BLACK "#h24cdaea30e083553"
#define M_BLACK "#h739a32fb79ab8607"

static float clamp01(float v) {
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

int portRemakePartyWheelCloseFrames(void) {
    const PortRemakeLayout* l = portRemakeLayout(L_RING);
    const int n = l != NULL ? portRemakeLayoutAnimFrames(l, A_OUT) : -1;
    return n > 0 && n < 60 ? n : 0;
}

float portRemakePartyWheelClose(float frame) {
    const PortRemakeLayout* l = portRemakeLayout(L_RING);
    float sy = 1.0f;
    if (l == NULL || !portRemakeLayoutAnim(l, A_OUT, "Ring", 1, frame, &sy)) {
        return 1.0f;
    }
    return clamp01(sy);
}

float portRemakePartyWheelAlpha(int face, int out, float frame) {
    const PortRemakeLayout* l = portRemakeLayout(face ? L_ICON : L_RING);
    const char* anim = face ? (out ? A_ICON_OUT : A_ICON_IN) : (out ? A_OUT : A_IN);
    const int n = l != NULL ? portRemakeLayoutMatAnimFrames(l, anim) : -1;
    float o = 1.0f;
    if (n < 0) {
        return 1.0f;
    }
    if (frame >= (float)n) {
        frame = (float)n;
    }
    portRemakeLayoutMatAnim(l, anim, face ? M_ICON : M_RING, "opacity", 0, frame, &o);
    return clamp01(o);
}

int portRemakePartyWheelDecideFrames(void) {
    const PortRemakeLayout* l = portRemakeLayout(L_ICON);
    const int n = l != NULL ? portRemakeLayoutAnimFrames(l, A_ICON_DECIDE) : -1;
    return n > 0 && n < 120 ? n : 0;
}

void portRemakePartyWheelDecide(float frame, float* x, float* y, float* sx, float* sy) {
    const PortRemakeLayout* l = portRemakeLayout(L_ICON);
    float v[4] = {0.0f, 0.0f, 1.0f, 1.0f}, rest = 0.0f;
    if (l != NULL) {
        /* (its place from where it rests as it starts) */
        portRemakeLayoutAnim(l, A_ICON_DECIDE, B_ICON_MOVE, 7, frame, &v[0]);
        portRemakeLayoutAnim(l, A_ICON_DECIDE, B_ICON_MOVE, 7, 0.0f, &rest);
        v[0] -= rest;
        rest = 0.0f;
        portRemakeLayoutAnim(l, A_ICON_DECIDE, B_ICON_MOVE, 8, frame, &v[1]);
        portRemakeLayoutAnim(l, A_ICON_DECIDE, B_ICON_MOVE, 8, 0.0f, &rest);
        v[1] -= rest;
        portRemakeLayoutAnim(l, A_ICON_DECIDE, B_ICON_MOVE, 0, frame, &v[2]);
        portRemakeLayoutAnim(l, A_ICON_DECIDE, B_ICON_MOVE, 1, frame, &v[3]);
    }
    *x = v[0];
    *y = v[1];
    *sx = v[2];
    *sy = v[3];
}

int portRemakePartyWheelEffectAt(float frame, float* size, float* y, float* alpha) {
    const PortRemakeLayout* l = portRemakeLayout(L_ICON);
    float box[4], s = 0.0f, at = 0.0f, o = 0.0f;
    if (l == NULL || !portRemakeLayoutBox(l, B_ICON_EFFECT, &box[0], &box[1], &box[2], &box[3]) ||
        !portRemakeLayoutAnim(l, A_ICON_DECIDE, B_ICON_EFFECT, 0, frame, &s)) {
        return 0;
    }
    portRemakeLayoutAnim(l, A_ICON_DECIDE, B_ICON_EFFECT, 8, frame, &at);
    portRemakeLayoutMatAnim(l, A_ICON_DECIDE, M_EFFECT, "opacity", 0, frame, &o);
    *size = (box[2] - box[0]) * s;
    *y = at;
    *alpha = clamp01(o);
    return *size > 0.0f && *alpha > 0.0f;
}

float portRemakePartyWheelBlack(float frame) {
    const PortRemakeLayout* l = portRemakeLayout(L_FADE);
    const int n = l != NULL ? portRemakeLayoutMatAnimFrames(l, A_BLACK) : -1;
    float o = 0.0f;
    if (n <= 0 || !portRemakeLayoutMatAnim(l, A_BLACK, M_BLACK, "opacity", 0, frame > (float)n ? (float)n : frame, &o)) {
        return 0.0f;
    }
    return clamp01(o);
}
