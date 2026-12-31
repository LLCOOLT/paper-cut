/* Goombario's leap onto an enemy's head, the bounces after it, the fall when there was nothing to land on, and
 * the length of the hop home. The scripts around these do the sounds, the camera, the button and the damage. */

/* One leap. Where he is on any frame follows from these values alone, so a state loaded in mid-air goes on the same. */
static struct {
    Vec from;       /* where he left the ground, or the head he bounced off */
    Vec to;         /* the spot on the enemy he comes down on */
    s32 length;     /* frames in the air */
    s32 frame;      /* frames flown so far */
    BOOL bounce;    /* straight off a head again, with a turn head over heels */
    Vec leftover;   /* his last step of the leap; a fall goes on with it */
} sLeapFlight PORT_STATE_DATA;

#define LEAP_DEGREES(angle) ((angle) * (3.14159265f / 180.0f))
#define LEAP_LANDING_FRAMES 5     /* so long before the end he no longer dips below the spot he lands on */
#define LEAP_TURN_FIRST 9         /* a bounce's head-over-heels turn: its first and last frame */
#define LEAP_TURN_LAST 20
#define LEAP_TURN_STEP 15.0f
#define LEAP_FALL_PULL 0.45f      /* how much faster he falls with each frame */
#define LEAP_GROUND 10.0f         /* the height at which a fall ends */

/* How far along the arc he is, in degrees: 0 as he leaves, 90 at the top, about 180 as he lands.
 * He shoots up, hangs at the top for a moment and comes down fast. */
static f32 leapArcAngle(s32 frame) {
    const s32 slowFrames = sLeapFlight.length / 2;
    const f32 wave = (f32)(360 / slowFrames) * 0.5f;
    const f32 unevenness = sLeapFlight.bounce ? 0.8f : 0.53f;
    f32 extra = 0.0f;
    s32 i;

    for (i = 1; i <= frame; i++) {
        extra += cosf(LEAP_DEGREES(wave * (f32)(i > 2 ? i - 2 : 0)));
    }
    return 180.0f / (f32)sLeapFlight.length * ((f32)frame + unevenness * extra);
}

/* His place on a frame of the leap; frame 0 is where he started. */
static Vec leapPlace(s32 frame) {
    const Vec* from = &sLeapFlight.from;
    const Vec* to = &sLeapFlight.to;
    const f32 dx = to->x - from->x;
    const f32 dz = to->z - from->z;
    const f32 part = (f32)frame / (f32)sLeapFlight.length;
    const f32 top = 47.0f + (sqrtf(dx * dx + dz * dz) - 20.0f) / 6.0f; /* a longer leap goes higher */
    Vec place;

    place.x = from->x + dx * part;
    place.y = from->y + (to->y - from->y) * part + top * sinf(LEAP_DEGREES(leapArcAngle(frame)));
    place.z = from->z + dz * part;
    if (frame > sLeapFlight.length - LEAP_LANDING_FRAMES && place.y < to->y) {
        place.y = to->y;
    }
    return place;
}

/* The turn of his sprite on this frame: his head points where he is going. */
static f32 leapTurn(const BattleUnit* unit, const Vec* step) {
    const f32 facing = unit->faceDirection < 0 ? -1.0f : 1.0f;
    f32 angle;

    if (sLeapFlight.bounce && sLeapFlight.frame >= LEAP_TURN_FIRST && sLeapFlight.frame <= LEAP_TURN_LAST) {
        angle = LEAP_TURN_STEP * (f32)(sLeapFlight.frame - LEAP_TURN_FIRST + 1);
    } else {
        angle = atan2f(step->x * facing, step->y) / LEAP_DEGREES(1.0f);
    }
    return -angle * facing;
}

/* (target, part, slow frames or 0: by the distance, bounce 0/1): he leaps, or bounces, onto the target. */
static USER_FUNC(goombarioLeap) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    Vec before, now;

    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        const s32 targetId = BattleTransID(event, (s32)evtGetValue(event, event->args[0]));
        BattleUnit* target = BattleGetUnitPtr(_battleWorkPointer, targetId);
        BattleUnitPart* part;
        s32 slowFrames = (s32)evtGetValue(event, event->args[2]);

        /* no enemy, no leap: a fall after that goes straight down */
        sLeapFlight.leftover.x = sLeapFlight.leftover.y = sLeapFlight.leftover.z = 0.0f;
        if (target == NULL) {
            return EVT_RETURN_DONE;
        }
        part = BattleGetUnitPartsPtr(targetId, (s32)evtGetValue(event, event->args[1]));
        if (part == NULL) {
            return EVT_RETURN_DONE;
        }
        sLeapFlight.from = unit->position;
        BtlUnit_GetHitPos(target, part, &sLeapFlight.to.x, &sLeapFlight.to.y, &sLeapFlight.to.z);
        sLeapFlight.to.z += 5.0f; /* he is drawn in front of the enemy */
        if (slowFrames <= 0) {
            slowFrames = (s32)(15.0f + (fabsf(sLeapFlight.to.x - sLeapFlight.from.x) - 20.0f) / 10.588f);
        }
        sLeapFlight.length = PM64_FRAMES(slowFrames);
        sLeapFlight.bounce = evtGetValue(event, event->args[3]) != 0;
        sLeapFlight.frame = 0;
    }

    before = leapPlace(sLeapFlight.frame);
    sLeapFlight.frame++;
    now = leapPlace(sLeapFlight.frame);
    sLeapFlight.leftover.x = (sLeapFlight.to.x - sLeapFlight.from.x) / (f32)sLeapFlight.length;
    sLeapFlight.leftover.y = now.y - before.y;
    sLeapFlight.leftover.z = (sLeapFlight.to.z - sLeapFlight.from.z) / (f32)sLeapFlight.length;
    unit->rotation.z = leapTurn(unit, &sLeapFlight.leftover);

    if (sLeapFlight.frame >= sLeapFlight.length) {
        BtlUnit_SetPos(unit, sLeapFlight.to.x, sLeapFlight.to.y, sLeapFlight.to.z);
        return EVT_RETURN_DONE;
    }
    BtlUnit_SetPos(unit, now.x, now.y, now.z);
    return EVT_RETURN_BLOCK;
}

/* (): nothing was there to land on: he falls on past it, faster and faster, down to the ground. */
static USER_FUNC(goombarioFall) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    Vec place;

    (void)isFirstCall; /* he goes on with the leap's last step */
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    place = unit->position;
    place.x += sLeapFlight.leftover.x;
    place.y += sLeapFlight.leftover.y;
    place.z += sLeapFlight.leftover.z;
    sLeapFlight.leftover.y -= LEAP_FALL_PULL;
    if (place.y < LEAP_GROUND) {
        BtlUnit_SetPos(unit, place.x, LEAP_GROUND, place.z);
        return EVT_RETURN_DONE;
    }
    BtlUnit_SetPos(unit, place.x, place.y, place.z);
    return EVT_RETURN_BLOCK;
}

/* (x, y, z, out): how many slow frames his hop to that point takes: longer from further away, within limits. */
static USER_FUNC(goombarioReturnFrames) {
    const BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    s32 slowFrames = 10;

    (void)isFirstCall;
    if (unit != NULL) {
        const f32 dx = (f32)evtGetValue(event, event->args[0]) - unit->position.x;
        const f32 dy = (f32)evtGetValue(event, event->args[1]) - unit->position.y;
        const f32 dz = (f32)evtGetValue(event, event->args[2]) - unit->position.z;

        slowFrames = (s32)(sqrtf(dx * dx + dy * dy + dz * dz) * 15.0f / 100.0f);
        if (slowFrames < 10) {
            slowFrames = 10;
        } else if (slowFrames > 20) {
            slowFrames = 20;
        }
    }
    evtSetValue(event, event->args[3], slowFrames);
    return EVT_RETURN_DONE;
}

#undef LEAP_DEGREES
#undef LEAP_LANDING_FRAMES
#undef LEAP_TURN_FIRST
#undef LEAP_TURN_LAST
#undef LEAP_TURN_STEP
#undef LEAP_FALL_PULL
#undef LEAP_GROUND
