/* Lakilester's four moves: Spiny Flip, Spiny Surge, Hurricane and Cloud Nine. */

#define LAKI_SPINY_OFF_1 "SOUND_LAKI_SPINY_OFF_1|SFX_AUDIENCE_THROW_OBJECT1"
#define LAKI_SPINY_OFF_2 "SOUND_LAKI_SPINY_OFF_2|SFX_AUDIENCE_THROW_OBJECT1"
#define LAKI_SOUND(name) CALL(evt_snd_sfxon, STRING(name), 0)

/* the audience hears that it didn't go well */
#define LAKI_NOT_WELL CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
/* the audience gives its Star Power */
#define LAKI_STAR_POWER                  \
    CALL(evt_audience_ap_recovery)       \
    CALL(btlevtcmd_InviteApInfoReport)
/* he flies to `ahead` of his home place and 20 above it, 60 frames (uses LW(0) to LW(2)) */
#define LAKI_FLY_OUT(ahead)                                                                               \
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)                                                               \
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))                                        \
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), ahead)                                         \
    ADD(LW(1), 20)                                                                                        \
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 60, 0, 11, 0, -1)
/* and back to his place; a spiny is gone with his new row (uses LW(0) to LW(2)) */
#define LAKI_FLY_HOME                                                                                     \
    PM64_CAM_STAGE                                                                                        \
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)                                                               \
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))                                        \
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, 0, 11, 0, -1)                    \
    CALL(pm64SetAnim, BTL_UNIT_SELF, 2, -1)

/* ---- Spiny Flip ---- */

/* His arms tremble with the weight. Runs until it is ended. */
static USER_FUNC(lakilesterTremble) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    BtlUnit_SetDispOffset(unit, event->userdata[0]++ % 4 < 2 ? 1.0f : -1.0f, 0.0f, 0.0f);
    return EVT_RETURN_BLOCK;
}

/* LW(8) to LW(10): the spiny's place, later where it is thrown; LW(11): 1 if it will hit */
static EVT_BEGIN(sSpinyFlipEvt)
    PM64_BEGIN(PM64_ONE)
    CALL(lakilesterPlain, LW(12), 0)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, -1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    CALL(evt_btl_camera_set_posoffset, 0, 30, 0, 0)
    PM64_FACE_TARGET
    LAKI_FLY_OUT(40)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    CALL(evt_btl_camera_set_mode, 0, 11)
    CALL(evt_btl_camera_set_homing_unitparts, 0, BTL_UNIT_SELF, 1, LW(3), LW(4))
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 400)
    CALL(evt_btl_camera_set_posoffset, 0, 0, 0, 0)
    /* he takes a spiny and lifts it over his head */
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(8), LW(9), LW(10))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(8), 3)
    ADD(LW(9), 10)
    ADD(LW(10), 5)
    CALL(lakilesterSpinyAt, BTL_UNIT_SELF, 20, LW(8), LW(9), LW(10))
    WAIT_FRAMES(2)
    CALL(lakilesterAnim, BTL_UNIT_SELF, 15)
    LOOP(8)
        ADD(LW(9), 3)
        CALL(lakilesterSpinyAt, BTL_UNIT_SELF, 20, LW(8), LW(9), LW(10))
        WAIT_FRAMES(1)
    END_LOOP
    /* he takes aim, and it gets heavy */
    CALL(pm64Fx, 1, BTL_UNIT_SELF, 40)
    CALL(btlevtcmd_CommandGetWeaponActionLv, LW(0))
    CALL(btlevtcmd_AcSetDifficulty, BTL_UNIT_SELF, LW(0))
    CALL(btlevtcmd_AcGetDifficulty, LW(0))
    CALL(btlevtcmd_AcSetParamAll, LW(3), LW(4), PM64_FRAMES(80), LW(0), EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_AcSetFlag, 0)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 8, 1, 0)
    BEGIN_SIBLING_EVENT_GET_ID(LW(13))
        CALL(lakilesterTremble)
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT_GET_ID(LW(14))
        WAIT_FRAMES(60)
        CALL(lakilesterAnim, BTL_UNIT_SELF, 16)
        WAIT_FRAMES(60)
        CALL(lakilesterAnim, BTL_UNIT_SELF, 17)
    END_SIBLING_EVENT
    WAIT_FRAMES(20)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    DELETE_EVENT(LW(13))
    DELETE_EVENT(LW(14))
    CALL(btlevtcmd_GetResultAC, LW(7))
    CALL(btlevtcmd_StopAC)
    CALL(btlevtcmd_SetDispOffset, BTL_UNIT_SELF, 0, 0, 0)
    CALL(lakilesterAnim, BTL_UNIT_SELF, 18)
    WAIT_FRAMES(6)
    /* off it goes, on to the enemy or somewhere near it */
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
    LAKI_SOUND(LAKI_SPINY_OFF_1)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(8), LW(9), LW(10))
    SET_VALUE(LW(11), 0)
    IF_INT_EQUAL(LW(5), 1)
        IF_BITS_SET(LW(7), 2)
            SET_VALUE(LW(11), 1)
        END_IF
    ELSE
        PM64_AVOID
    END_IF
    IF_INT_EQUAL(LW(11), 0)
        CALL(lakilesterMissPos, LW(8), LW(9))
    END_IF
    CALL(lakilesterSpinyFly, BTL_UNIT_SELF, 21, LW(8), LW(9), LW(10), 20, 75, 0)
    BEGIN_SIBLING_EVENT /* it bounces on, over the floor */
        CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(8), 50)
        CALL(lakilesterSpinyFly, BTL_UNIT_SELF, 21, LW(8), 0, LW(10), 15, 42, 1)
    END_SIBLING_EVENT
    IF_INT_EQUAL(LW(11), 1)
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE
    ELSE
        LAKI_NOT_WELL
        LAKI_STAR_POWER
    END_IF
    PM64_STYLISH_ARM(10, 12)
    WAIT_FRAMES(30)
    PM64_STYLISH_GET
    LAKI_FLY_HOME
    PM64_END
EVT_END()

/* ---- Spiny Surge ---- */

/* Did the gauge rise since the last look? (its fill now, in percent; what it was, kept by the script; out: 1 yes) */
static USER_FUNC(lakilesterGaugeRose) {
    const s32 now = evtGetValue(event, event->args[0]);
    const s32 before = evtGetValue(event, event->args[1]);
    (void)isFirstCall;
    evtSetValue(event, event->args[1], now);
    evtSetValue(event, event->args[2], now > before);
    return EVT_RETURN_DONE;
}

/* While he throws: LW(6) the stick is held left, LW(7) the gauge rose or he lets go, LW(8) a spiny is in his hands,
 * LW(9) the gauge a frame ago, LW(10) which of the two sounds is next; LW(11), LW(13), LW(14): his hands.
 * After it: LW(7) the gauge's fill. */
static EVT_BEGIN(sSpinySurgeEvt)
    PM64_BEGIN(PM64_ALL)
    LAKI_AC_MASH(7, PM64_FRAMES(57), 23, 21, 20, 18, 16, 14, 13)
    CALL(pm64WeaponRank, LW(12), LW(7))
    SWITCH(LW(7))
        CASE_LESS_OR_EQUAL(0)
            CALL(btlevtcmd_AcSetGaugeParam, 100, 100, 100, 100)
        CASE_EQUAL(1)
            CALL(btlevtcmd_AcSetGaugeParam, 70, 100, 100, 100)
        CASE_DEFAULT
            CALL(btlevtcmd_AcSetGaugeParam, 40, 70, 100, 100)
    END_SWITCH
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)
    CALL(pm64AcMeter, 57, 1250)
    PM64_CAM_STAGE
    PM64_FACE_TARGET
    LAKI_FLY_OUT(60)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(11), LW(13), LW(14))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(11), 3)
    ADD(LW(13), 34)
    ADD(LW(14), 5)
    SET_VALUE(LW(8), 0)
    SET_VALUE(LW(9), 0)
    SET_VALUE(LW(10), 0)
    WAIT_FRAMES(20)
    /* one spiny after the other, as the player's stick goes */
    CALL(btlevtcmd_StartAC, 1)
    LOOP(120)
        CALL(lakilesterStickLeft, LW(6))
        CALL(btlevtcmd_AcGetOutputParam, 1, LW(0))
        CALL(lakilesterGaugeRose, LW(0), LW(9), LW(7))
        IF_INT_EQUAL(LW(6), 0)
            SET_VALUE(LW(7), 1)
        END_IF
        IF_INT_EQUAL(LW(8), 0)
            IF_INT_EQUAL(LW(6), 1)
                SET_VALUE(LW(8), 1)
                CALL(lakilesterAnim, BTL_UNIT_SELF, 15)
                CALL(lakilesterSpinyAt, BTL_UNIT_SELF, 20, LW(11), LW(13), LW(14))
            END_IF
        ELSE
            IF_INT_EQUAL(LW(7), 1)
                SET_VALUE(LW(8), 0)
                CALL(lakilesterAnim, BTL_UNIT_SELF, 19)
                CALL(lakilesterSpinyToss, BTL_UNIT_SELF)
                IF_INT_EQUAL(LW(10), 0)
                    LAKI_SOUND(LAKI_SPINY_OFF_1)
                    SET_VALUE(LW(10), 1)
                ELSE
                    LAKI_SOUND(LAKI_SPINY_OFF_2)
                    SET_VALUE(LW(10), 0)
                END_IF
            END_IF
        END_IF
        WAIT_FRAMES(1)
    END_LOOP
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(7))
    CALL(btlevtcmd_StopAC)
    CALL(lakilesterAnim, BTL_UNIT_SELF, 1)
    WAIT_FRAMES(50)
    CALL(lakilesterSpinyAt, BTL_UNIT_SELF, -1, 0, 0, 0)
    IF_INT_EQUAL(LW(7), 0)
        WAIT_FRAMES(30)
        LAKI_NOT_WELL
    ELSE
        /* they come down on one enemy after the other */
        CALL(lakilesterSurgeDamage, LW(12), LW(7))
        CALL(lakilesterPlain, LW(12), 0)
        SET_VALUE(LW(11), 6)
        SET_VALUE(LW(13), -1)
        SET_VALUE(LW(14), 0)
        CALL_CHILD(sHitAllEvt)
        PM64_STYLISH_ARM(16, 12)
        WAIT_FRAMES(60)
        PM64_STYLISH_GET
    END_IF
    LAKI_STAR_POWER
    LAKI_FLY_HOME
    PM64_END
EVT_END()

/* ---- Hurricane ---- */

static EVT_BEGIN(sHurricaneEvt)
    PM64_BEGIN(PM64_ALL)
    LAKI_AC_MASH(11, PM64_FRAMES(147), 14, 13, 12, 11, 10, 9, 9)
    CALL(btlevtcmd_AcSetGaugeParam, 100, 100, 100, 100)
    CALL(btlevtcmd_SetupAC, BTL_UNIT_SELF, 6, 1, 0)
    CALL(pm64AcMeter, 147, 650)
    PM64_CAM_SELF
    PM64_FACE_TARGET
    LAKI_FLY_OUT(40)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    WAIT_FRAMES(30)
    /* he blows up a storm */
    CALL(btlevtcmd_StartAC, 1)
    PM64_CAM_STAGE
    LAKI_SOUND("SOUND_LAKI_WIND|SFX_BTL_CLAUD_BREATH1")
    BEGIN_SIBLING_EVENT
        CALL(lakilesterHurricane, BTL_UNIT_SELF)
    END_SIBLING_EVENT
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(7))
    CALL(btlevtcmd_StopAC)
    WAIT_FRAMES(30)
    /* and who can't hold on is blown away: the fuller the gauge, the likelier */
    CALL(pm64StatusWeapon, LW(12), 2, LW(7))
    CALL(lakilesterPlain, LW(12), 1)
    SET_VALUE(LW(11), 0)
    SET_VALUE(LW(13), -1)
    SET_VALUE(LW(14), 0)
    CALL_CHILD(sHitAllEvt)
    LAKI_STAR_POWER
    PM64_STYLISH_ARM(20, 12)
    WAIT_FRAMES(68)
    PM64_STYLISH_GET
    LAKI_FLY_HOME
    PM64_END
EVT_END()

/* ---- Cloud Nine ---- */

/* He turns about the upright axis, 20 frames. (1: round to Mario, 0: back) */
static USER_FUNC(lakilesterTurn) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const s32 away = evtGetValue(event, event->args[0]);
    s32 degrees;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    degrees = ++event->userdata[0] * 9;
    BtlUnit_SetRotate(unit, 0.0f, (f32)(away ? degrees : 180 - degrees), 0.0f);
    return degrees < 180 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}

/* LW(8): 1 if Mario can move; LW(7): the lights caught */
static EVT_BEGIN(sCloudNineEvt)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(btlevtcmd_CheckActStatus, LW(3), LW(8))
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, -1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 300)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    PM64_AC_THREE_LIGHTS(97)
    WAIT_FRAMES(20)
    IF_INT_EQUAL(LW(8), 1)
        /* he rises and turns round, and Mario hops on */
        BEGIN_SIBLING_EVENT
            WAIT_FRAMES(30)
            CALL(lakilesterTurn, 1)
        END_SIBLING_EVENT
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        ADD(LW(1), 40)
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 60, 0, 11, 0, -1)
        WAIT_FRAMES(10)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 5, -1)
        WAIT_FRAMES(10)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 4, -1)
        WAIT_FRAMES(30)
        CALL(btlevtcmd_AnimeChangePose, LW(3), 1, STRING("M_J_1B"))
        CALL(btlevtcmd_SetFallAccel, LW(3), PM64_ACCEL(1.0f))
        CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 12)
        ADD(LW(1), 13)
        SUBTRACT(LW(2), 5)
        CALL(btlevtcmd_JumpPosition, LW(3), LW(0), LW(1), LW(2), 36, -1)
        CALL(btlevtcmd_AnimeChangePoseType, LW(3), 1, BTL_POSE_STAY)
        WAIT_FRAMES(6)
    ELSE
        /* he slips under Mario and lifts him */
        BEGIN_SIBLING_EVENT
            CALL(lakilesterTurn, 1)
        END_SIBLING_EVENT
        WAIT_FRAMES(40)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 5, -1)
        WAIT_FRAMES(40)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 4, -1)
        CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 12)
        SUBTRACT(LW(1), 7)
        ADD(LW(2), 5)
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, -10, 11, 0, -1)
        BEGIN_SIBLING_EVENT
            CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
            ADD(LW(1), 40)
            CALL(btlevtcmd_DivePosition, LW(3), LW(0), LW(1), LW(2), 40, 0, 11, 0, -1)
        END_SIBLING_EVENT
        ADD(LW(1), 40)
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, 0, 11, 0, -1)
    END_IF
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(7))
    CALL(btlevtcmd_StopAC)
    WAIT_FRAMES(6)
    /* he lets cloud out: it hides Mario for a turn and one more for each light */
    CALL(pm64SetAnim, BTL_UNIT_SELF, 6, -1)
    LAKI_SOUND("SFX_BTL_CLAUD_HIDE2")
    CALL(pm64Fx, 3, LW(3), 0)
    CALL(pm64Fx, 3, LW(3), 20)
    BEGIN_SIBLING_EVENT
        LOOP(10)
            CALL(lakilesterPuff, LW(3), 15)
            WAIT_FRAMES(2)
        END_LOOP
    END_SIBLING_EVENT
    SET_VALUE(LW(9), LW(7))
    ADD(LW(9), 1)
    CALL(lakilesterCloudNine, LW(12), LW(9))
    IF_INT_GREATER(LW(7), 0)
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
        SUBTRACT(LW(7), 1)
        CALL(btlevtcmd_GetResultPrizeLv, BTL_UNIT_SELF, LW(7), LW(9))
        IF_INT_NOT_EQUAL(LW(9), -1)
            CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
            CALL(btlevtcmd_ACSuccessEffect, LW(9), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(9))
        END_IF
    ELSE
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
        LAKI_NOT_WELL
    END_IF
    /* and Mario drops to the ground */
    CALL(btlevtcmd_GetPos, LW(3), LW(0), EVT_NULLPTR, LW(2))
    CALL(btlevtcmd_GetHomePos, LW(3), EVT_NULLPTR, LW(1), EVT_NULLPTR)
    CALL(btlevtcmd_DivePosition, LW(3), LW(0), LW(1), LW(2), 20, 0, 13, 0, -1)
    CALL(btlevtcmd_AnimeChangePoseType, LW(3), 1, BTL_POSE_STAY)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 2, -1)
    WAIT_FRAMES(14)
    /* both go home */
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    IF_INT_EQUAL(LW(8), 1)
        BEGIN_SIBLING_EVENT
            CALL(btlevtcmd_AnimeChangePoseType, LW(3), 1, BTL_POSE_RUN)
            CALL(btlevtcmd_SetMoveSpeed, LW(3), PM64_SPEED(8.0f))
            CALL(btlevtcmd_GetHomePos, LW(3), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_MovePosition, LW(3), LW(0), LW(1), LW(2), 0, -1, 0)
            CALL(btlevtcmd_AnimeChangePoseType, LW(3), 1, BTL_POSE_STAY)
        END_SIBLING_EVENT
        BEGIN_SIBLING_EVENT
            WAIT_FRAMES(30)
            CALL(lakilesterTurn, 0)
        END_SIBLING_EVENT
        BEGIN_SIBLING_EVENT
            WAIT_FRAMES(50)
            CALL(evt_btl_camera_set_mode, 0, 0)
            CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
        END_SIBLING_EVENT
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 60, 0, 11, 0, -1)
        WAIT_FRAMES(10)
    ELSE
        BEGIN_SIBLING_EVENT
            CALL(lakilesterTurn, 0)
        END_SIBLING_EVENT
        BEGIN_SIBLING_EVENT
            WAIT_FRAMES(20)
            CALL(evt_btl_camera_set_mode, 0, 0)
            CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
        END_SIBLING_EVENT
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, 0, 11, 0, -1)
    END_IF
    LAKI_STAR_POWER
    PM64_END
EVT_END()
