/* Remake menus and windows: the bingo banner in the remake's own motion (port/include/port/remake_fx_break.h): the
 * port's half of src/effect/eff_break.c. Paper Cut keeps none of the remake's numbers: the drop is the layout's BINGO
 * bone in its animations against its rest place, read at run time. */
#include <stdio.h>
#include <stdlib.h>

#include "port/remake_fx_break.h"
#include "port/remake_icons.h"
#include "port/remake_layout.h"
#include "port/remake_names.h"

#define L_BINGO rtNameOf("ui/battle/#he8a911dbd44909ec.bfres.zst")
#define L_HELP rtNameOf("ui/battle/#h0233db853f7fc89e.bfres.zst")
#define A_HELP_IN rtNameOf("#h0ac879735d0d8e20")
#define A_HELP_OUT rtNameOf("#h6eea0b07259fd125")
#define B_HELP rtNameOf("#h3356ec6e2be3c4fc")
#define M_HELP rtNameOf("#h0c0ce98302eb79de")
#define A_IN rtNameOf("#h5005769f1afebbd8")
#define A_OUT rtNameOf("#he71eb4632f585743")
/* (2D units a remake unit: the screen's height against the remake's; the banner is drawn at the game's 2x, so the
   drop is its share of that) */
#define K_2D (480.0f / 1080.0f)

static int gcLook(const char* env) {
    const char* e = getenv(env);
    return e != NULL && e[0] != 0 && !(e[0] == '0' && e[1] == 0);
}

void portRemakeFxBreakTick(int i, int state, int* mark) {
    /* (state 1 the letter drops in, 4 it goes out) */
    const int phase = state >= 4 ? 2 : state >= 1 ? 1 : 0;
    (void)i;
    if (phase != (*mark >> 16)) {
        *mark = phase << 16;
    } else if ((*mark & 0xFFFF) < 0xFFFF) {
        (*mark)++;
    }
}

/* the frame of the drop on which the letter first reaches its place */
static int landFrame(const PortRemakeLayout* l, int frames, float rest) {
    int i;
    for (i = 0; i <= frames; i++) {
        float y = rest;
        portRemakeLayoutAnim(l, A_IN, "BINGO", 8, (float)i, &y);
        if (y <= rest) {
            return i;
        }
    }
    return 0;
}
#define LETTER_LANDS 15 /* (eff_break.c's ty_data: 0 at this frame, with the star dust) */

int portRemakeHelpPop(int out, int frame, float* scale, float* text) {
    const PortRemakeLayout* l;
    const char* anim = out ? A_HELP_OUT : A_HELP_IN;
    int frames;
    if (!portRemakeUiChosen() || (l = portRemakeLayout(L_HELP)) == NULL ||
        (frames = portRemakeLayoutAnimFrames(l, anim)) <= 0 || frame > frames) {
        return 0;
    }
    *scale = *text = 1.0f;
    portRemakeLayoutAnim(l, anim, B_HELP, 0, (float)frame, scale);
    portRemakeLayoutMatAnim(l, anim, M_HELP, "opacity", 0, (float)frame, text);
    return 1;
}

int portRemakeFxBreakLetter(int mark, float scale, float* offsetY, float* dy) {
    static int sLogged;
    const PortRemakeLayout* l;
    const int phase = mark >> 16;
    float f = (float)(mark & 0xFFFF), ty = 0.0f, rest = 0.0f;
    const char* anim;
    int frames;
    if (gcLook("TTYD_REMAKE_GC_BINGO") || !portRemakeUiChosen() || (l = portRemakeLayout(L_BINGO)) == NULL ||
        portRemakeLayoutAnimFrames(l, A_IN) <= 0 || !portRemakeLayoutBone(l, "BINGO", &ty, &rest)) {
        return 0;
    }
    if (!sLogged) {
        printf("[remake fx] bingo: the banner in the remake's motion\n");
        fflush(stdout);
        sLogged = 1;
    }
    if (phase == 0) {
        *offsetY = 3.0f; /* (not in yet: its picture out of its box, as the game's start) */
        *dy = 0.0f;
        return 1;
    }
    anim = phase == 1 ? A_IN : A_OUT;
    frames = portRemakeLayoutAnimFrames(l, anim);
    if (f > (float)frames) {
        f = (float)frames;
    }
    if (phase == 1) {
        /* (the drop waits above the picture first: begun late enough to land as the game's letter does, on its dust) */
        const int land = landFrame(l, frames, rest);
        if (land > LETTER_LANDS && (f += (float)(land - LETTER_LANDS)) > (float)frames) {
            f = (float)frames;
        }
    }
    ty = rest;
    portRemakeLayoutAnim(l, anim, "BINGO", 8, f, &ty);
    *offsetY = 0.0f;
    /* (the drop in 2D units: the banner's own 2x scale divides it out, the draw scales the letter's place by it) */
    *dy = scale > 0.0f ? (ty - rest) * K_2D / scale : 0.0f;
    if (phase == 2 && (mark & 0xFFFF) > frames) {
        *offsetY = 3.0f; /* (gone up off the screen: hidden) */
    }
    return 1;
}
