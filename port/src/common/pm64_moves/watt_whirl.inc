/* Watt whirls round Mario in an upright circle, faster and faster, while the lights of Turbo Charge run. */

#define WHIRL_FRAMES 193
#define WHIRL_FASTEST_FROM 181   /* from this frame on she keeps her speed */
#define WHIRL_FASTEST 25.0f      /* degrees a frame */

static struct {
    f32 x, y;       /* the middle of her circle, over Mario's feet */
    f32 radius;
} sWattCircle PORT_STATE_DATA;

/* How far round she is, in degrees: 0 at the right, then up and over his head. */
static f32 wattCircleAngle(s32 frame) {
    const s32 gathering = frame < WHIRL_FASTEST_FROM ? frame : WHIRL_FASTEST_FROM;

    return (f32)(gathering - 1) * (2.5f + (f32)gathering / 16.0f) + WHIRL_FASTEST * (f32)(frame - gathering);
}

/* (Mario spins, 0 or 1): the whole whirl; the frame she is on is in event->userdata[0]. */
static USER_FUNC(wattOrbit) {
    BattleUnit* watt = evtUnit(event, BTL_UNIT_SELF);
    BattleUnit* mario = evtUnit(event, (EvtWord)BTL_UNIT_MARIO);
    s32 frame;
    f32 angle, side;

    if (watt == NULL || mario == NULL) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        const f32 dx = watt->position.x - mario->position.x;
        const f32 dy = watt->position.y - mario->position.y;

        sWattCircle.x = mario->position.x;
        sWattCircle.y = mario->position.y + 36.0f;
        sWattCircle.radius = sqrtf(dx * dx + dy * dy);
        event->userdata[0] = 0;
    }
    frame = (s32)++event->userdata[0];
    if (frame >= WHIRL_FRAMES) {
        watt->faceDirection = 1;
        mario->rotation.y = 0.0f;
        return EVT_RETURN_DONE;
    }

    angle = fmodf(wattCircleAngle(frame), 360.0f) * (3.14159265f / 180.0f);
    side = cosf(angle);
    BtlUnit_SetPos(watt, sWattCircle.x + sWattCircle.radius * side, sWattCircle.y + sWattCircle.radius * sinf(angle),
                   watt->position.z);
    watt->faceDirection = side > 0.0f ? -1 : 1; /* she looks at him */

    if (evtGetValue(event, event->args[0]) != 0) {
        mario->rotation.y += 5.0f + 0.25f * (f32)(frame - 1); /* he is spun round, faster and faster */
    }
    return EVT_RETURN_BLOCK;
}

#undef WHIRL_FRAMES
#undef WHIRL_FASTEST_FROM
#undef WHIRL_FASTEST
