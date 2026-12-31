/* Sushie's four moves: Belly Flop, Squirt, Water Block and Tidal Wave. The scripts say when, the functions below draw
 * what changes from frame to frame: her size, her turns and the water. */

#define SUSHIE_MOUTH_AHEAD 10.0f /* where the water comes from: ahead of her and above her feet */
#define SUSHIE_MOUTH_UP 11.0f
#define SUSHIE_CHEST 12         /* above her feet: the point she somersaults and swells about */
#define SUSHIE_WAVE_BUTTONS 13  /* the most Tidal Wave's command shows */
#define SUSHIE_EASE 0.1835f     /* of the way to a new size, on every frame */

/* the audience hears that it didn't go well */
#define SUSHIE_NOT_WELL CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
/* the audience gives its Star Power */
#define SUSHIE_STAR_POWER                \
    CALL(evt_audience_ap_recovery)       \
    CALL(btlevtcmd_InviteApInfoReport)

/* Wider and higher; her depth stays. */
static void sushieSwell(BattleUnit* unit, f32 size) {
    BtlUnit_SetScale(unit, size, size, 1.0f);
}

/* ---- Belly Flop ---- */

/* The leap's turn and swelling, 35 frames. (went well: bit 2, rank) */
static USER_FUNC(sushieLeapLook) {
    /* her size from the leap's 26th frame on, every two frames */
    static const f32 sizes[3][5] = {
        {1.1f, 1.1f, 1.2f, 1.2f, 1.3f},
        {1.15f, 1.2f, 1.35f, 1.4f, 1.55f},
        {1.2f, 1.3f, 1.5f, 1.6f, 1.8f},
    };
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const s32 well = evtGetValue(event, event->args[0]) & 2;
    s32 rank = evtGetValue(event, event->args[1]);
    s32 frame;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    frame = event->userdata[0]++;
    /* one somersault while she rises, then she falls tilted a little */
    BtlUnit_SetRotate(unit, 0.0f, 0.0f, frame < 20 ? 18.0f * (f32)(frame + 1) : 20.0f);
    if (well && frame >= 26) {
        rank = rank < 0 ? 0 : rank > 2 ? 2 : rank;
        sushieSwell(unit, sizes[rank][(frame - 26) / 2]);
    }
    return frame < 34 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}

static EVT_BEGIN(sBellyFlopEvt)
    PM64_BEGIN(PM64_ONE)
    /* she swims up to it */
    PM64_CAM_SELF
    PM64_FACE_TARGET
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 40)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(4.0f))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)
    /* tensed until the player lets go */
    CALL(pm64SetAnim, BTL_UNIT_SELF, 4, -1)
    PM64_AC_HOLD_LEFT
    WAIT_FRAMES(1)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_GetResultAC, LW(7))
    CALL(pm64WeaponRank, LW(12), LW(8))
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
    /* the leap; a good one goes higher */
    PM64_CAM_TARGET
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SOUND_SUSHIE_LEAP_OUT|SFX_PARTY_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    IF_BITS_SET(LW(7), 2)
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.6f))
    ELSE
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.0f))
    END_IF
    CALL(btlevtcmd_SetRotateOffset, BTL_UNIT_SELF, 0, SUSHIE_CHEST, 0)
    BEGIN_SIBLING_EVENT
        CALL(sushieLeapLook, LW(7), LW(8))
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        CALL(pm64SetAnim, BTL_UNIT_SELF, 5, -1)
        WAIT_FRAMES(20)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 6, -1)
    END_SIBLING_EVENT
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, -1)
    /* flat on the enemy, or where it was */
    CALL(pm64SetAnim, BTL_UNIT_SELF, 7, -1)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    CALL(btlevtcmd_SetRotateOffset, BTL_UNIT_SELF, 0, 0, 0)
    IF_INT_EQUAL(LW(5), 1)
        BEGIN_SIBLING_EVENT
            WAIT_FRAMES(6)
            CALL(btlevtcmd_SetScale, BTL_UNIT_SELF, FLOAT(1.0f), FLOAT(1.0f), FLOAT(1.0f))
        END_SIBLING_EVENT
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE
        /* she bounces off it, further after a good one; the Stylish is the last landing */
        IF_BITS_SET(LW(7), 2)
            PM64_STYLISH_ARM(64, 12)
            PM64_BOUNCE(6, 60, 20)
            PM64_BOUNCE(6, 30, 8)
            PM64_BOUNCE(6, 20, 6)
            PM64_BOUNCE(6, 10, 4)
        ELSE
            PM64_STYLISH_ARM(12, 12)
            PM64_BOUNCE(6, 15, 8)
            PM64_BOUNCE(6, 5, 4)
        END_IF
        CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
        WAIT_FRAMES(30)
        PM64_STYLISH_GET
    ELSE
        /* dodged: she slides past it on her belly */
        CALL(btlevtcmd_SetScale, BTL_UNIT_SELF, FLOAT(1.0f), FLOAT(1.0f), FLOAT(1.0f))
        CALL(btlevtcmd_StopAC)
        PM64_AVOID
        SUSHIE_NOT_WELL
        CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, EVT_NULLPTR, LW(1), EVT_NULLPTR)
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), EVT_NULLPTR, LW(2))
        CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 15)
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, -1)
        CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 10)
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 20, -1)
        WAIT_FRAMES(20)
    END_IF
    PM64_HOME(3, 6.0f)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    PM64_END
EVT_END()

/* ---- Squirt ---- */

/* She leans back to aim at an enemy above her mouth: the more of the way to it goes upwards, the further, up to 20
 * degrees for one right overhead. For one on a level with her or lower she stays upright. (its hit place: x, y) */
static USER_FUNC(sushieLean) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    f32 ahead, up;
    (void)isFirstCall;
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    ahead = ((f32)evtGetValue(event, event->args[0]) - unit->position.x) * (f32)unit->faceDirection - SUSHIE_MOUTH_AHEAD;
    up = (f32)evtGetValue(event, event->args[1]) - unit->position.y - SUSHIE_MOUTH_UP;
    if (ahead >= 0.0f && up > 0.0f) {
        BtlUnit_SetRotate(unit, 0.0f, 0.0f, 20.0f * up / (ahead + up) * (f32)unit->faceDirection);
    }
    return EVT_RETURN_DONE;
}

/* She fills up with the gauge, and shrinks back while it is empty. Runs until it is ended. */
static USER_FUNC(sushieFillUp) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const f32 fill = _battleWorkPointer->actionCommands.disp.gaugeRatio;
    (void)isFirstCall;
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    sushieSwell(unit, fill > 0.0f ? 1.0f + fill : unit->scale.x + (1.0f - unit->scale.x) * 0.134f);
    return EVT_RETURN_BLOCK;
}

/* Full at first, she empties into the jet: her own size again on the 14th frame. */
static USER_FUNC(sushieEmpty) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    f32 size;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    if (event->userdata[0]++ == 13) {
        sushieSwell(unit, 1.0f);
        return EVT_RETURN_DONE;
    }
    size = isFirstCall ? 2.0f : unit->scale.x;
    sushieSwell(unit, size + (1.0f - size) * SUSHIE_EASE);
    return EVT_RETURN_BLOCK;
}

/* The jet from her mouth to the enemy, or past one that dodges. (its hit place: x, y, z; went well: bit 2; 1: it hits) */
static USER_FUNC(sushieJet) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const s32 well = evtGetValue(event, event->args[3]) & 2;
    const s32 hits = evtGetValue(event, event->args[4]) == 1;
    Vec from, way;
    (void)isFirstCall;
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    from.x = unit->position.x + SUSHIE_MOUTH_AHEAD * (f32)unit->faceDirection;
    from.y = unit->position.y + SUSHIE_MOUTH_UP;
    from.z = unit->position.z + 5.0f;
    way.x = (f32)evtGetValue(event, event->args[0]) - from.x;
    way.y = (f32)evtGetValue(event, event->args[1]) - from.y;
    way.z = (f32)evtGetValue(event, event->args[2]) + 5.0f - from.z;
    if (!hits) {
        const f32 length = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z);
        const f32 longer = length > 0.0f ? 300.0f / length : 0.0f;
        way.x *= longer;
        way.y *= longer;
        way.z *= longer;
    }
    effOpukuWgunN64Entry(0, 20, from.x, from.y, from.z, from.x + way.x, from.y + way.y, from.z + way.z,
                         hits && well ? 2.0f : 1.0f);
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(sSquirtEvt)
    PM64_BEGIN(PM64_ONE)
    /* a hop on the spot */
    PM64_CAM_SELF
    PM64_FACE_TARGET
    BEGIN_SIBLING_EVENT
        CALL(pm64SetAnim, BTL_UNIT_SELF, 5, -1)
        WAIT_FRAMES(10)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 6, -1)
    END_SIBLING_EVENT
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.0f))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 20, -1)
    /* she draws water in, as much as the player gives her */
    CALL(pm64SetAnim, BTL_UNIT_SELF, 9, -1)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(sushieLean, LW(0), LW(1))
    SUSHIE_AC_FILL
    WAIT_FRAMES(1)
    CALL(btlevtcmd_StartAC, 1)
    BEGIN_SIBLING_EVENT_GET_ID(LW(9))
        CALL(sushieFillUp)
    END_SIBLING_EVENT
    CALL(btlevtcmd_ResultAC)
    DELETE_EVENT(LW(9))
    CALL(btlevtcmd_GetResultAC, LW(7))
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(8))
    CALL(btlevtcmd_StopAC)
    CALL(sushieSquirtDamage, LW(12), LW(8))
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
    /* and out with it */
    PM64_CAM_STAGE
    CALL(pm64SetAnim, BTL_UNIT_SELF, 10, -1)
    CALL(evt_snd_sfxon, STRING("SOUND_SUSHIE_JET|" PM64_WATER_SFX), 0)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
    CALL(sushieJet, LW(0), LW(1), LW(2), LW(7), LW(5))
    CALL(btlevtcmd_SetScale, BTL_UNIT_SELF, FLOAT(1.0f), FLOAT(1.0f), FLOAT(1.0f))
    IF_INT_EQUAL(LW(5), 1)
        IF_BITS_SET(LW(7), 2)
            BEGIN_SIBLING_EVENT
                CALL(sushieEmpty)
            END_SIBLING_EVENT
        END_IF
        WAIT_FRAMES(20)
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE
        PM64_STYLISH_ARM(48, 12) /* as she is back */
    ELSE
        PM64_AVOID
        SUSHIE_NOT_WELL
        WAIT_FRAMES(40)
    END_IF
    /* she swims to her place */
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 60, 0, 11, 0, -1)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    PM64_STYLISH_GET
    PM64_END
EVT_END()

/* ---- Water Block ---- */

/* She turns round to Mario, in 8 frames. */
static USER_FUNC(sushieTurnRound) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    event->userdata[0]++;
    BtlUnit_SetRotate(unit, 0.0f, 22.5f * (f32)event->userdata[0], 0.0f);
    return event->userdata[0] < 8 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}

/* An arc of water from her on to Mario. No two are quite alike: mostly of a middling width, seldom thin or thick, and
 * they come down a little before or behind the middle of him. (his x, y, z) */
static USER_FUNC(sushieArc) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const f32 width = 1.2f + 0.05f * (f32)(irand(6) + irand(6));
    const f32 aside = (f32)(irand(7) - 3);
    (void)isFirstCall;
    if (unit != NULL) {
        effOpukuWgunN64Entry(1, 60, unit->position.x - 5.5f * (f32)unit->faceDirection, unit->position.y + 15.5f,
                             unit->position.z + 5.0f, (f32)evtGetValue(event, event->args[0]) + aside,
                             (f32)evtGetValue(event, event->args[1]), (f32)evtGetValue(event, event->args[2]), width);
    }
    return EVT_RETURN_DONE;
}

/* What the water does at Mario: it falls on him, sparkles sink down him from the 40th frame on, and with the last of
 * them the block stands round him. (his x, y, z) */
static USER_FUNC(sushieShelter) {
    const f32 x = (f32)evtGetValue(event, event->args[0]);
    const f32 y = (f32)evtGetValue(event, event->args[1]);
    const f32 z = (f32)evtGetValue(event, event->args[2]);
    s32 frame;
    if (isFirstCall) {
        event->userdata[0] = 0;
        effOpukuWcurtainN64Entry(0, 100, x, y + 83.0f, z, 1.0f);
    }
    frame = event->userdata[0]++;
    if (frame >= 40 && frame % 10 == 0) {
        effStardustN64Entry(4, x, y + 100.0f - 2.0f * (f32)(frame - 40), z, 50.0f);
    }
    if (frame < 80) {
        return EVT_RETURN_BLOCK;
    }
    effOpukuWprotectN64Entry(0, 180, x, y, z, 1.5f);
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(sWaterBlockEvt)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, -1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    WAIT_FRAMES(20)
    /* a hop forward, then she turns round to Mario */
    CALL(pm64SetAnim, BTL_UNIT_SELF, 9, -1)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.0f))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 30)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 20, -1)
    PM64_AC_THREE_LIGHTS(100)
    BEGIN_SIBLING_EVENT
        CALL(sushieTurnRound)
    END_SIBLING_EVENT
    WAIT_FRAMES(16)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 11, -1)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(7))
    CALL(btlevtcmd_StopAC)
    /* the water goes up from her ... */
    CALL(pm64SetAnim, BTL_UNIT_SELF, 12, -1)
    CALL(evt_btl_camera_set_zoom, 0, 220)
    CALL(evt_snd_sfxon, STRING("SOUND_SUSHIE_SPOUT|" PM64_WATER_SFX), 0)
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(sushieArc, LW(0), LW(1), LW(2))
    WAIT_FRAMES(90)
    /* ... and comes down on him */
    CALL(evt_snd_sfxon, STRING("SOUND_SUSHIE_WATER_SHELTER|" PM64_WATER_SFX), 0)
    BEGIN_SIBLING_EVENT
        CALL(sushieShelter, LW(0), LW(1), LW(2))
    END_SIBLING_EVENT
    WAIT_FRAMES(40)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 17, -1)
    WAIT_FRAMES(100)
    /* his defence goes up, for a turn and one more for each light */
    SET_VALUE(LW(8), LW(7))
    ADD(LW(8), 1)
    CALL(sushieWaterBlockWeapon, LW(12), LW(8))
    CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
    IF_INT_GREATER(LW(7), 0)
        SUBTRACT(LW(7), 1)
        CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(7), LW(8))
        IF_INT_NOT_EQUAL(LW(8), -1)
            ADD(LW(1), 35)
            CALL(btlevtcmd_ACSuccessEffect, LW(8), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(8))
        END_IF
    ELSE
        SUSHIE_NOT_WELL
    END_IF
    WAIT_FRAMES(8)
    PM64_CAM_STAGE
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 20, -1)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    SUSHIE_STAR_POWER
    PM64_END
EVT_END()

/* ---- Tidal Wave ---- */

static f32 sushieWaveSize(s32 buttons) {
    return 1.0f + 3.0f * (f32)buttons / (f32)SUSHIE_WAVE_BUTTONS;
}

/* She swells with every button pressed right, and trembles if it takes long. Runs until it is ended. */
static USER_FUNC(sushieHoldWater) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const f32 goal = sushieWaveSize((s32)_battleWorkPointer->actionCommands.outputParams[0]);
    f32 size;
    s32 frame;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    size = unit->scale.x + (goal - unit->scale.x) * SUSHIE_EASE;
    BtlUnit_SetScale(unit, size, size, size);
    frame = ++event->userdata[0];
    if (frame >= 108) {
        BtlUnit_SetDispOffset(unit, (frame - 108) % 4 < 2 ? 1.0f : -1.0f, 0.0f, 0.0f);
    }
    return EVT_RETURN_BLOCK;
}

/* The size the command left her with; she is still. (buttons) */
static USER_FUNC(sushieFullOfWater) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const f32 size = sushieWaveSize(evtGetValue(event, event->args[0]));
    (void)isFirstCall;
    if (unit != NULL) {
        BtlUnit_SetScale(unit, size, size, size);
        BtlUnit_SetDispOffset(unit, 0.0f, 0.0f, 0.0f);
    }
    return EVT_RETURN_DONE;
}

/* How long the command lasts: the harder, the shorter. (difficulty, out: frames) */
static USER_FUNC(sushieWaveTime) {
    static const s16 frames[7] = {290, 260, 230, 200, 185, 170, 155};
    const s32 difficulty = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    evtSetValue(event, event->args[1], frames[difficulty < 0 ? 0 : difficulty > 6 ? 6 : difficulty]);
    return EVT_RETURN_DONE;
}

/* What the buttons are worth. (buttons, out: the damage, out: which prize the hits ask for, -1 none) */
static USER_FUNC(sushieWaveWorth) {
    const s32 buttons = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    evtSetValue(event, event->args[1], buttons > 1 ? buttons : 1);
    evtSetValue(event, event->args[2], buttons >= 12 ? 2 : buttons >= 9 ? 1 : buttons >= 6 ? 0 : -1);
    return EVT_RETURN_DONE;
}

/* First part: up over the stage she fills herself with water. Gives back LW(7), the buttons pressed right. */
static EVT_BEGIN(sTidalFillEvt)
    /* the command */
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    CALL(sushieWaveTime, LW(0), LW(1))
    CALL(btlevtcmd_AcSetParamAll, LW(1), 1, SUSHIE_WAVE_BUTTONS, -3, 1, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 7)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 10, 1, 0)
    CALL(pm64AcTime, 0)
    /* her picture: swimming, then with full cheeks, swelling */
    BEGIN_SIBLING_EVENT
        CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
        WAIT_FRAMES(40)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 11, -1)
        CALL(btlevtcmd_SetRotateOffset, BTL_UNIT_SELF, 0, SUSHIE_CHEST, 0)
        CALL(sushieHoldWater) /* (to the end of this script) */
    END_SIBLING_EVENT
    /* her way: a tiny hop, then up, where she stays */
    BEGIN_SIBLING_EVENT
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(0.5f))
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 10, -1)
        CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 30)
        ADD(LW(1), 40)
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.0f))
        CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, -1)
    END_SIBLING_EVENT
    /* the player's part begins as she is up */
    WAIT_FRAMES(40)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(7))
    CALL(btlevtcmd_StopAC)
    RETURN
EVT_END()

/* Third part, from the wave's end on: it strikes one enemy after the other. In: LW(7), the buttons. */
static EVT_BEGIN(sTidalStrikeEvt)
    CALL(sushieWaveWorth, LW(7), LW(8), LW(9))
    CALL(pm64GaugeDamage, LW(12), LW(8), 0, 1)
    SET_VALUE(LW(10), 0) /* 1: the audience has heard that it went well */
    WAIT_FRAMES(30)
    LABEL(1)
        CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
        IF_INT_EQUAL(LW(5), 1)
            CALL(pm64Fx, 13, LW(3), 10)
            IF_INT_EQUAL(LW(9), -1)
                CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
            ELSE
                CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
                CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
                CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(9), LW(6))
                IF_INT_NOT_EQUAL(LW(6), -1)
                    CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
                    CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
                    SET_VALUE(LW(10), 1)
                END_IF
            END_IF
            WAIT_FRAMES(10)
        ELSE
            PM64_AVOID
        END_IF
        CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
        IF_INT_NOT_EQUAL(LW(3), -1)
            GOTO(1)
        END_IF
    IF_INT_EQUAL(LW(10), 0)
        SUSHIE_NOT_WELL
    END_IF
    RETURN
EVT_END()

/* Last part: she drops in from above and hops twice more; the Stylish is her first landing. */
static EVT_BEGIN(sTidalLandEvt)
    PM64_STYLISH_ARM(70, 12)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    CALL(btlevtcmd_SetRotateOffset, BTL_UNIT_SELF, 0, 0, 0)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    SET_VALUE(LW(3), LW(1))
    ADD(LW(3), 150)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(3), LW(2))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 80, -1)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(0.7f))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, -1)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 20, -1)
    PM64_STYLISH_GET
    RETURN
EVT_END()

static EVT_BEGIN(sTidalWaveEvt)
    PM64_BEGIN(PM64_ALL)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, -1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 4)
    CALL(evt_btl_camera_set_zoom, 0, 400)
    CALL(evt_btl_camera_set_posoffset, 0, 20, 0, 0)
    CALL_CHILD(sTidalFillEvt)
    /* second part: she lets it all go and is the wave herself; after it she waits out of sight */
    CALL(sushieFullOfWater, LW(7))
    PM64_CAM_STAGE
    WAIT_FRAMES(20)
    CALL(sushieTidalWave)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, -260, LW(1), LW(2))
    CALL(btlevtcmd_SetScale, BTL_UNIT_SELF, FLOAT(1.0f), FLOAT(1.0f), FLOAT(1.0f))
    CALL_CHILD(sTidalStrikeEvt)
    CALL_CHILD(sTidalLandEvt)
    SUSHIE_STAR_POWER
    PM64_END
EVT_END()
