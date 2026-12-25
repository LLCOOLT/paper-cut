/* A small question over an online game, its card (port/include/port/field_ask.h): small, under the HUD, the game going on
 * under it. */
#include "port/ask_card.h"
#include "port/button_markup.h"
#include "port/field_ask.h"
#include "port/menu_buttons.h"
#include "port/menu_tap.h"
#include "port/online_status.h"
#include "port/platform.h"
#include "port/text_scale.h"
#include "port/tr.h"
#include "port/ui_boxes.h"
#include "port/ui_kit.h"
#include "driver/camdrv.h"
#include "driver/dispdrv.h"
#include <dolphin/pad.h>
#include <stdio.h>
#include <string.h>

#define SG portUiGameScaleK(0.8f, 1.0f)
#define CARD_W 440.0f
#define CARD_X (-CARD_W / 2.0f)
#define MARGIN 24.0f
#define TEXT_S (0.72f * SG)
#define KEY_H (32.0f * SG)
#define KEY_GAP 14.0f
#define STILL_FRAMES 60      /* the player stands still this long before it comes up */
#define READ_FRAMES 45       /* its buttons count from here on */
#define STOOD_FRAMES 20      /* ... and once the player has stood still this long with it up */
#define AGAIN_FRAMES (8 * 60) /* put away: not again for so long */

static struct {
    int up, age, still, stood, wait;
    unsigned swallow; /* the answer's button, until it's let go: never the field's */
    float y, h;       /* as drawn */
    PortUiOpen ui;
    PortFieldAsk ask; /* kept while the card fades */
} K;

static float cardH(void) {
    const int lines = portUiTextLines(TEXT_S, CARD_W - 2.0f * MARGIN, K.ask.text);
    return 26.0f * SG + (float)(lines > 0 ? lines : 1) * 24.0f * TEXT_S + 12.0f * SG + KEY_H + 16.0f * SG;
}

static float cardTop(void) {
    const float top = portUiTopClear(26.0f);
    return top < 68.0f ? top : 68.0f;
}

static void keyBox(int i, float* x, float* y, float* w) {
    *w = (CARD_W - 2.0f * MARGIN - KEY_GAP) / 2.0f;
    *x = CARD_X + MARGIN + (float)i * (*w + KEY_GAP);
    *y = K.y - K.h + 16.0f * SG + KEY_H;
}

static void disp(CameraId cam, void* param) {
    const u32 seed = portRandState();
    float a;
    int i;
    (void)cam;
    (void)param;
    if (K.up) {
        K.h = cardH();
        K.y = cardTop();
    }
    a = portUiDialogFade(&K.ui, K.up, CARD_X, K.y, CARD_W, K.h, 0);
    if (a > 0.0f) {
        const unsigned char al = (unsigned char)(255.0f * a);
        const char* title = portUiGameText(K.ask.title);
        const float tw = portUiTextWidth(title, 0.8f) + 48.0f;
        portUiTitleTab(0.0f, K.y + 14.0f, tw > CARD_W - 60.0f ? CARD_W - 60.0f : tw, title, al);
        portUiText(CARD_X + MARGIN, K.y - 24.0f * SG, TEXT_S, portUiFade(PORT_UI_INK, a), PORT_UI_LEFT,
                   CARD_W - 2.0f * MARGIN, K.ask.text);
        for (i = 0; i < 2; i++) {
            float x, y, w;
            char line[96];
            const float iconWas = portButtonsGameIconScale(PORT_UI_KEY_ICON);
            snprintf(line, sizeof(line), "%s %s", i == 0 ? "{A}" : "{B}", portUiGameText(i == 0 ? K.ask.yes : K.ask.no));
            keyBox(i, &x, &y, &w);
            portUiKey(x, y, w, KEY_H, 0, al);
            if (portUiBoxOn()) {
                portUiBox(i == 0 ? "fieldask:yes" : "fieldask:no", x, y - KEY_H, x + w, y);
            }
            portUiText(x + w / 2.0f, y - 6.0f * SG, 0.7f * SG, portUiFade(PORT_UI_INK, a),
                       PORT_UI_CENTRE | PORT_UI_SQUEEZE, w - 16.0f, line);
            portButtonsGameIconScale(iconWas);
        }
    }
    portRandSetState(seed);
}

/* tests (flows_pc.c): the middle of its first or second key, once they count */
int portFieldAskKeyAt(int no, float* gx, float* gy) {
    float w;
    if (!K.up || K.age < READ_FRAMES) {
        return 0;
    }
    keyBox(no, gx, gy, &w);
    *gx += w / 2.0f;
    *gy -= KEY_H / 2.0f;
    return 1;
}

static int noticeThere(void) {
    const float top = K.up ? K.y : cardTop();
    return portUiNoticeCovers(CARD_X, top - (K.up ? K.h : cardH()), CARD_X + CARD_W, top + 14.0f, NULL);
}

static void shut(int again) {
    K.up = 0;
    K.wait = again;
    K.still = 0;
}

static void answer(int yes, const char* how) {
    K.up = 0;
    portUiSfx(yes ? PORT_UI_SFX_OK : PORT_UI_SFX_BACK);
    portFieldAskAnswer(yes, how);
}

void portFieldAskCard(const PortFieldAsk* ask, int calm) {
    if (ask == NULL) {
        K.up = K.wait = 0;
    } else {
        if (!K.up) {
            K.ask = *ask;
        }
        calm = calm && portAskCardState() == 0 && !portOnlineNoticeUp() && !portMenuLayerOn(0);
        if (K.wait > 0) {
            K.wait--;
        }
        if (K.up && !calm) {
            shut(ask->stays ? 0 : AGAIN_FRAMES);
        } else if (K.up && noticeThere()) {
            shut(ask->stays ? 0 : 120);
        }
        if (!K.up && calm && K.wait == 0 && !noticeThere() && (ask->stays || K.still >= STILL_FRAMES)) {
            K.up = 1;
            K.age = K.stood = 0;
            K.ui.sound = 1;
        }
        portFieldAskUpSet(K.up);
    }
    if (K.up) {
        float gx, gy;
        K.age++;
        if (portMenuPoint(&gx, &gy) == 1 && K.age > 8) {
            int i;
            for (i = 0; i < 2 && K.up; i++) {
                float x, y, w;
                keyBox(i, &x, &y, &w);
                if (gx >= x && gx <= x + w && gy <= y && gy >= y - KEY_H) {
                    answer(i == 0, "a click or tap");
                }
            }
        }
    }
    if (K.up || K.ui.live || K.ui.closing) {
        dispEntry(CAMERA_2D, 899.0f, 2, disp, NULL);
    }
}

void portFieldAskPad(PADStatus* pads) {
    static unsigned sWas = 0xFFFF;
    PADStatus* p = &pads[0];
    unsigned now, pressed;
    int moved, stood;
    if (p->err != PAD_ERR_NONE) {
        return;
    }
    now = p->button;
    if (K.swallow != 0) {
        K.swallow &= now;
        p->button &= (u16)~K.swallow;
        now = p->button;
    }
    moved = p->stickX > 24 || p->stickX < -24 || p->stickY > 24 || p->stickY < -24;
    pressed = now & ~sWas;
    sWas = now;
    stood = K.stood;
    K.still = now != 0 || moved ? 0 : K.still + 1;
    K.stood = !K.up || now != 0 || moved ? 0 : K.stood + 1;
    if (!K.up) {
        return;
    }
    if (K.age >= READ_FRAMES && stood >= STOOD_FRAMES && !moved && (pressed & (PAD_BUTTON_A | PAD_BUTTON_B))) {
        K.swallow = now & (PAD_BUTTON_A | PAD_BUTTON_B);
        p->button &= (u16)~K.swallow;
        answer((pressed & PAD_BUTTON_A) != 0, (pressed & PAD_BUTTON_A) ? "A" : "B");
    } else if (!K.ask.stays && (moved || pressed != 0)) {
        shut(AGAIN_FRAMES);
        portFieldAskUpSet(0);
    }
}
