/* A partner races about the whole stage and is thrown back at its edges like a ball off a cushion (Parakarry's Air Raid). */

#define ZOOM_SPEED 24.0f
#define ZOOM_SIDE 190.0f     /* the edges: this far ahead of the middle of the stage and behind it */
#define ZOOM_TOP 160.0f
#define ZOOM_BOTTOM (-30.0f)
#define ZOOM_LAST_FROM 181   /* from this frame on the next edge is the last one that is heard */
#define ZOOM_AFTER_LAST 10   /* frames the race goes on after it */

static struct {
    s32 frame;
    s32 left;       /* frames left after the last edge; 0: not there yet */
    f32 heading;    /* degrees, seen in the unit's own direction: 0 ahead, 90 up, 180 back, 270 down */
    f32 bend;       /* what the heading turns by on each frame */
} sZoom PORT_STATE_DATA;

/* (unit): the race, from where the unit is to wherever it ends after about three seconds. */
static USER_FUNC(pm64Zoom) {
    BattleUnit* unit = evtUnit(event, event->args[0]);
    f32 facing, angle, stepAhead, stepUp, ahead, y;
    BOOL turned = 0;

    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        sZoom.frame = 0;
        sZoom.left = 0;
        sZoom.heading = (f32)(330 - irand(10));
        sZoom.bend = 0.0f;
    }
    sZoom.frame++;
    facing = unit->faceDirection < 0 ? -1.0f : 1.0f;
    angle = sZoom.heading * (3.14159265f / 180.0f);
    stepAhead = ZOOM_SPEED * cosf(angle);
    stepUp = ZOOM_SPEED * sinf(angle);
    ahead = unit->position.x * facing + stepAhead;
    y = unit->position.y + stepUp;
    sZoom.heading = fmodf(sZoom.heading + sZoom.bend + 360.0f, 360.0f); /* for the next step */

    if ((ahead > ZOOM_SIDE && stepAhead > 0.0f) || (ahead < -ZOOM_SIDE && stepAhead < 0.0f)) {
        if (ahead < 0.0f) {
            sZoom.bend = (f32)(irand(5) - 2) / 4.0f; /* from behind it comes back on another way each time */
        }
        ahead = ahead < 0.0f ? -ZOOM_SIDE : ZOOM_SIDE;
        sZoom.heading = 180.0f - sZoom.heading;
        turned = 1;
    }
    if ((y > ZOOM_TOP && stepUp > 0.0f) || (y < ZOOM_BOTTOM && stepUp < 0.0f)) {
        y = y > ZOOM_TOP ? ZOOM_TOP : ZOOM_BOTTOM;
        sZoom.heading = -sZoom.heading;
        turned = 1;
    }
    BtlUnit_SetPos(unit, ahead * facing, y, unit->position.z);

    if (sZoom.left > 0) {
        return --sZoom.left == 0 ? EVT_RETURN_DONE : EVT_RETURN_BLOCK;
    }
    if (turned) {
        psndSFXOn("SFX_PARTY_BATTLE_JUMP1");
        if (sZoom.frame >= ZOOM_LAST_FROM) {
            sZoom.left = ZOOM_AFTER_LAST;
        }
    }
    return EVT_RETURN_BLOCK;
}

#undef ZOOM_SPEED
#undef ZOOM_SIDE
#undef ZOOM_TOP
#undef ZOOM_BOTTOM
#undef ZOOM_LAST_FROM
#undef ZOOM_AFTER_LAST
