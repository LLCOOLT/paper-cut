/* Merluvlee's box for her card ritual, never a stall (port/include/port/uranai_box.h) */
#include "port/uranai_box.h"
#include "driver/offscreendrv.h"
#include "evt/evt_cmd.h"
#include "manager/evtmgr_cmd.h"
#include <stdio.h>

/* her box at her table as the game measures it (US, tik_00, Mario at the table: left 444, top 210, 74x82,
 * hint_log_buy): the fallback's values.
 * The ritual uses the box's left as its capture size (the GameCube's uranai_bbox), so a box at the screen's
 * edge (left 0..63) would make an empty capture: such a box takes these values too */
#define BOX_LEFT 444
#define BOX_TOP 210
#define BOX_W 74
#define BOX_H 82
#define BOX_MIN_LEFT 64

int portEvtUranaiBox(struct EventEntry* event, int isFirstCall) {
    EventEntry* ev = (EventEntry*)event;
    EvtWord* args = ev->args;
    const char* name = (const char*)evtGetValue(ev, args[0]);
    u16 left = 0, top = 0, right = 0, bottom = 0;
    const BOOL valid = offscreenGetBoundingBox_BeforeFrame(offscreenNameToId(name), &left, &top, &right, &bottom);
    int useFallback = 0;

    if (isFirstCall) {
        ev->userdata[0] = PORT_URANAI_BOX_WAIT;
    }
    if (!valid) {
        if (--ev->userdata[0] > 0) {
            return EVT_RETURN_BLOCK;
        }
        useFallback = 1;
    } else if (left < BOX_MIN_LEFT) {
        useFallback = 2;
    }
    if (useFallback) {
        printf("[uranai] her box: %s, as at her table (left %d)\n",
               useFallback == 1 ? "she was not drawn" : "at the screen's edge", BOX_LEFT);
        left = BOX_LEFT;
        top = BOX_TOP;
        right = BOX_LEFT + BOX_W;
        bottom = BOX_TOP + BOX_H;
    } else {
        printf("[uranai] her box: left %d, top %d, %dx%d\n", left, top, right - left, bottom - top);
    }
    fflush(stdout);
    evtSetValue(ev, args[1], left);
    evtSetValue(ev, args[2], top);
    evtSetValue(ev, args[3], right - left);
    evtSetValue(ev, args[4], bottom - top);
    return EVT_RETURN_DONE;
}
