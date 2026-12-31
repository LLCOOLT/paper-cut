/* Parakarry's four moves: a dive on one enemy (Sky Dive), a shot at one from inside his shell (Shell Shot), a flight about the
 * whole stage that hits everyone (Air Raid), and carrying an enemy off (Air Lift). */

/* His picture rows. */
#define PARAKARRY_STILL 0
#define PARAKARRY_HOVERS 1
#define PARAKARRY_FLIES 3
#define PARAKARRY_DRAWS_BACK 4
#define PARAKARRY_DIVES 5
#define PARAKARRY_HAS_DIVED 6
#define PARAKARRY_INTO_SHELL 7
#define PARAKARRY_IN_SHELL 8
#define PARAKARRY_IN_SHELL_FAST 10
#define PARAKARRY_FLIES_FAST 20
#define PARAKARRY_HOLDS 21
#define PARAKARRY_PUZZLED 23

/* How far above the start he is on a frame of carrying: he gains 15 in 60 frames, and with every beat of his wings, three in
 * two seconds, he gets a little lift and sinks again. */
static f32 parakarryCarryHeight(s32 frame) {
    return 15.0f * (f32)frame / 60.0f + 4.0f * sinf(2.0f * 3.14159265f * (f32)(frame % 40) / 40.0f);
}

/* (enemy): he flies off ahead with the enemy hanging from him, until both are out of the picture. */
static USER_FUNC(parakarryCarryOff) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    BattleUnit* enemy = evtUnit(event, event->args[0]);
    f32 ahead, up;
    s32 frame;

    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    frame = (s32)++event->userdata[0];
    ahead = unit->faceDirection < 0 ? -1.0f : 1.0f;
    up = parakarryCarryHeight(frame) - parakarryCarryHeight(frame - 1);
    BtlUnit_SetPos(unit, unit->position.x + ahead, unit->position.y + up, unit->position.z);
    if (enemy != NULL) {
        BtlUnit_SetPos(enemy, enemy->position.x + ahead, enemy->position.y + up, enemy->position.z);
    }
    return unit->position.x * ahead > 240.0f ? EVT_RETURN_DONE : EVT_RETURN_BLOCK;
}

/* What the variables hold in these scripts, beside those of the shared blocks:
 * LW(7), LW(10), LW(11) the place on the enemy where a hit lands, LW(8) a picture row, LW(9) how the command went. */

#define PARAKARRY_ROW(row) CALL(pm64SetAnim, BTL_UNIT_SELF, row, -1)
#define PARAKARRY_SOUND(name) CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING(name), EVT_NULLPTR, 0, EVT_NULLPTR)

/* A flight to LW(0), LW(1), LW(2): in so many frames, or 0: at the speed set. */
#define PARAKARRY_FLY(frames, bend, curve)                                                                          \
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), frames, bend, curve, 0, -1)

#define PARAKARRY_FIND_HIT_PLACE CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(7), LW(10), LW(11))

/* LW(0) to LW(2) become the place where a hit lands, so far before it (or past it) and so far above it. */
#define PARAKARRY_BEFORE_HIT_PLACE(distance, up)                                                                    \
    SET_VALUE(LW(0), LW(7))                                                                                         \
    SET_VALUE(LW(1), LW(10))                                                                                        \
    SET_VALUE(LW(2), LW(11))                                                                                        \
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), distance)                                                \
    ADD(LW(1), up)

#define PARAKARRY_PAST_HIT_PLACE(distance, up)                                                                      \
    SET_VALUE(LW(0), LW(7))                                                                                         \
    SET_VALUE(LW(1), LW(10))                                                                                        \
    SET_VALUE(LW(2), LW(11))                                                                                        \
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), distance)                                                \
    ADD(LW(1), up)

#define PARAKARRY_FLY_HOME(speed, bend)                                                                             \
    PM64_CAM_STAGE                                                                                                  \
    PARAKARRY_ROW(PARAKARRY_FLIES)                                                                                  \
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(speed))                                                  \
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))                                                  \
    PARAKARRY_FLY(0, bend, 0)

#define PARAKARRY_NOT_WELL CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)

#define PARAKARRY_STAR_POWER                                                                                        \
    CALL(evt_audience_ap_recovery)                                                                                  \
    CALL(btlevtcmd_InviteApInfoReport)

/* As he is home: the moment for the Stylish begins at once, and he waits for it. */
#define PARAKARRY_STYLISH_AT_HOME                                                                                   \
    PM64_STYLISH_ARM(0, 12)                                                                                         \
    WAIT_FRAMES(1)                                                                                                  \
    PM64_STYLISH_GET

/* Will it hit? LW(5) 1: yes. */
#define PARAKARRY_LOOK_IF_IT_HITS                                                                                   \
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))

/* After the dive or the shot: two hops backwards in the air, in picture row LW(8), and home. LW(9) 1: it went well, big hops
 * with a Stylish; 0: small ones, puzzled. */
static EVT_BEGIN(sParakarryHopsBackEvt)
    PM64_CAM_STAGE
    PARAKARRY_ROW(LW(8))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    IF_INT_NOT_EQUAL(LW(9), 0)
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.4f))
        CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 50)
        PM64_STYLISH_ARM(20, 12)
    ELSE
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.0f))
        CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 30)
    END_IF
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, -1)
    PARAKARRY_ROW(PARAKARRY_STILL)
    IF_INT_NOT_EQUAL(LW(9), 0)
        CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 30)
    ELSE
        CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 20)
    END_IF
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(8)
        PARAKARRY_ROW(PARAKARRY_FLIES)
    END_SIBLING_EVENT
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 10, -1)
    PARAKARRY_ROW(PARAKARRY_HOVERS)
    WAIT_FRAMES(4)
    IF_INT_NOT_EQUAL(LW(9), 0)
        PM64_STYLISH_GET
    END_IF
    PARAKARRY_FLY_HOME(8.0f, -5)
    RETURN
EVT_END()

/* Sky Dive: he takes a swing in the air before the enemy and dives on it. */
static EVT_BEGIN(sSkyDiveEvt)
    PM64_BEGIN(PM64_ONE)
    PM64_CAM_TARGET
    PM64_FACE_TARGET
    PM64_AC_TIMED
    PARAKARRY_LOOK_IF_IT_HITS
    PARAKARRY_FIND_HIT_PLACE
    PARAKARRY_ROW(PARAKARRY_FLIES)
    PARAKARRY_BEFORE_HIT_PLACE(20, 0)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(5.0f))
    PARAKARRY_FLY(0, -10, 11)
    PARAKARRY_ROW(PARAKARRY_STILL)
    WAIT_FRAMES(6)

    /* a flick upwards, then he draws back */
    CALL(btlevtcmd_StartAC, 1)
    PARAKARRY_SOUND("SOUND_PARAKARRY_READY|SFX_PARTY_BATTLE_JUMP1")
    PARAKARRY_ROW(PARAKARRY_FLIES_FAST)
    PARAKARRY_BEFORE_HIT_PLACE(20, 10)
    PARAKARRY_FLY(10, 0, 0)
    WAIT_FRAMES(4)
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(6)
        PARAKARRY_ROW(PARAKARRY_DRAWS_BACK)
    END_SIBLING_EVENT
    PARAKARRY_BEFORE_HIT_PLACE(46, 35)
    PARAKARRY_FLY(40, -20, 6)

    PARAKARRY_ROW(PARAKARRY_DIVES)
    PARAKARRY_BEFORE_HIT_PLACE(10, 0)
    PARAKARRY_FLY(10, 0, 0)
    IF_INT_EQUAL(LW(5), 1)
        PARAKARRY_ROW(PARAKARRY_HAS_DIVED)
        PM64_AC_TIMED_WINDOW
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE
        SET_VALUE(LW(9), LW(15))
        SET_VALUE(LW(8), PARAKARRY_DIVES)
        IF_INT_EQUAL(LW(9), 0)
            SET_VALUE(LW(8), PARAKARRY_PUZZLED)
        END_IF
        CALL_CHILD(sParakarryHopsBackEvt)
    ELSE
        /* the enemy dodges and he shoots past it */
        PM64_AVOID
        CALL(btlevtcmd_StopAC)
        PARAKARRY_NOT_WELL
        BEGIN_SIBLING_EVENT
            WAIT_FRAMES(10)
            PARAKARRY_ROW(PARAKARRY_HOVERS)
        END_SIBLING_EVENT
        PARAKARRY_PAST_HIT_PLACE(40, 10)
        PARAKARRY_FLY(20, -20, 4)
        WAIT_FRAMES(40)
        PARAKARRY_FLY_HOME(8.0f, -5)
    END_IF
    PM64_END
EVT_END()

/* Shell Shot: he goes into his shell, the player aims, and he shoots off: at the enemy, or over it or under it. */
static EVT_BEGIN(sShellShotEvt)
    PM64_BEGIN(PM64_ONE)
    PM64_CAM_SELF
    PM64_FACE_TARGET
    PARAKARRY_LOOK_IF_IT_HITS
    PARAKARRY_ROW(PARAKARRY_INTO_SHELL)
    PARAKARRY_SOUND("SOUND_SIGHT_MOVES|SFX_BTL_NOKO_ATTACK2")
    WAIT_FRAMES(30)
    PARAKARRY_ROW(PARAKARRY_IN_SHELL)
    PM64_AC_HOLD_LEFT
    WAIT_FRAMES(1)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)

    PM64_CAM_TARGET
    PARAKARRY_SOUND("SOUND_PARAKARRY_SHELL_OFF|SFX_BTL_NOKO_ATTACK2")
    PARAKARRY_ROW(PARAKARRY_IN_SHELL_FAST)
    PARAKARRY_FIND_HIT_PLACE
    CALL(btlevtcmd_GetResultAC, LW(0))
    SET_VALUE(LW(9), 0) /* 1: aimed well */
    IF_BITS_SET(LW(0), 2)
        SET_VALUE(LW(9), 1)
    END_IF
    IF_INT_NOT_EQUAL(LW(5), 1)
        PM64_AVOID
        PARAKARRY_PAST_HIT_PLACE(40, 0)
        SET_VALUE(LW(9), 0)
    ELSE
        IF_INT_EQUAL(LW(9), 1)
            PARAKARRY_PAST_HIT_PLACE(0, 0)
        ELSE
            CALL(btlevtcmd_AcGetOutputParam, 2, LW(6))
            IF_INT_EQUAL(LW(6), 2)
                /* held too long: under the enemy, down to the ground at most */
                PARAKARRY_PAST_HIT_PLACE(50, -50)
                IF_INT_LESS(LW(1), 0)
                    SET_VALUE(LW(1), 0)
                END_IF
            ELSE
                PARAKARRY_PAST_HIT_PLACE(50, 50)
            END_IF
        END_IF
    END_IF

    IF_INT_EQUAL(LW(9), 1)
        PARAKARRY_FLY(14, 0, 0)
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE
        SET_VALUE(LW(8), PARAKARRY_IN_SHELL)
    ELSE
        CALL(btlevtcmd_StopAC)
        PARAKARRY_NOT_WELL
        PARAKARRY_FLY(14, 0, 0)
        SET_VALUE(LW(8), PARAKARRY_PUZZLED)
    END_IF
    CALL_CHILD(sParakarryHopsBackEvt)
    PM64_END
EVT_END()

/* Air Raid: he whirls about the whole stage and out of the picture, and every enemy is hit by the gust. */
static EVT_BEGIN(sAirRaidEvt)
    PM64_BEGIN(PM64_ALL)
    PM64_CAM_SELF
    PM64_AC_MASH_LEFT
    CALL(pm64AcMeter, 90, 850)
    PARAKARRY_ROW(PARAKARRY_FLIES)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 70)
    PARAKARRY_FLY(30, -2, 0)
    PARAKARRY_ROW(PARAKARRY_HOVERS)
    CALL(btlevtcmd_StartAC, 1)
    WAIT_FRAMES(4)
    PARAKARRY_ROW(PARAKARRY_DRAWS_BACK)
    PARAKARRY_SOUND("SOUND_PARAKARRY_READY|SFX_PARTY_BATTLE_JUMP1")
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 50)
    ADD(LW(1), 30)
    ADD(LW(2), 40)
    PARAKARRY_FLY(20, -10, 11)
    WAIT_FRAMES(4)

    PM64_CAM_STAGE
    PARAKARRY_ROW(PARAKARRY_IN_SHELL_FAST)
    PARAKARRY_SOUND("SOUND_PARAKARRY_RAID_CIRCLE|SFX_BTL_NOKO_ATTACK2")
    BEGIN_SIBLING_EVENT
        LOOP(5)
            WAIT_FRAMES(36)
            CALL(pm64Fx, 19, BTL_UNIT_SELF, 20) /* he flashes and glitters */
            CALL(pm64Fx, 22, BTL_UNIT_SELF, 20)
        END_LOOP
    END_SIBLING_EVENT
    CALL(pm64Zoom, BTL_UNIT_SELF)
    PARAKARRY_SOUND("SOUND_PARAKARRY_RAID_PASS|SFX_BTL_NOKO_ATTACK2")

    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(9))
    CALL(btlevtcmd_StopAC)
    CALL(pm64GaugeDamage, LW(12), LW(9), 2, 25)
    SET_VALUE(LW(11), 5)
    SET_VALUE(LW(13), -1)
    SET_VALUE(LW(14), 0)
    CALL_CHILD(sHitAllEvt)
    PARAKARRY_STAR_POWER
    WAIT_FRAMES(20)

    /* he comes back in from his own side */
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    ADD(LW(1), 50)
    IF_INT_LESS(LW(0), 0)
        CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, -260, LW(1), LW(2))
        CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, 1)
    ELSE
        CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, 260, LW(1), LW(2))
        CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, -1)
    END_IF
    PARAKARRY_FLY_HOME(12.0f, 0)
    PARAKARRY_STYLISH_AT_HOME
    PM64_END
EVT_END()

/* Air Lift: he takes hold of the enemy and, if it works, carries it out of the battle. */
static EVT_BEGIN(sAirLiftEvt)
    PM64_BEGIN(PM64_ONE)
    PM64_CAM_TARGET
    PM64_AC_MASH
    CALL(pm64AcMeter, 87, 820)
    PM64_FACE_TARGET
    PARAKARRY_LOOK_IF_IT_HITS
    PARAKARRY_FIND_HIT_PLACE
    PARAKARRY_ROW(PARAKARRY_FLIES)
    PARAKARRY_BEFORE_HIT_PLACE(0, 0)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(5.0f))
    PARAKARRY_FLY(0, -4, 11)
    PARAKARRY_ROW(PARAKARRY_HOVERS)
    WAIT_FRAMES(30)
    PARAKARRY_ROW(PARAKARRY_HOLDS)
    PARAKARRY_SOUND("SOUND_PARAKARRY_WINGS|SFX_PARTY_BATTLE_JUMP1")
    WAIT_FRAMES(4)

    IF_INT_NOT_EQUAL(LW(5), 1)
        /* it slips away: he goes up with empty hands, turns round and flies home slowly */
        PM64_AVOID
        CALL(btlevtcmd_StopAC)
        PARAKARRY_NOT_WELL
        PM64_CAM_STAGE
        ADD(LW(1), 20)
        PARAKARRY_FLY(20, -10, 13)
        PARAKARRY_ROW(PARAKARRY_HOVERS)
        WAIT_FRAMES(20)
        CALL(btlevtcmd_GetFaceDirection, BTL_UNIT_SELF, LW(9))
        MULTIPLY(LW(9), -1)
        CALL(btlevtcmd_ChangeFaceDirection, BTL_UNIT_SELF, LW(9))
        PARAKARRY_FLY_HOME(4.0f, 0)
        GOTO(99)
    END_IF

    /* it struggles, if it can */
    WAIT_FRAMES(6)
    CALL(btlevtcmd_GetBodyId, LW(3), LW(8))
    CALL(btlevtcmd_CheckActStatus, LW(3), LW(7))
    IF_INT_EQUAL(LW(7), 1)
        CALL(btlevtcmd_AnimeChangePoseType, LW(3), LW(8), BTL_POSE_RUN)
    END_IF
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)
    WAIT_FRAMES(6)
    IF_INT_EQUAL(LW(7), 1)
        CALL(btlevtcmd_AnimeChangePoseType, LW(3), LW(8), BTL_POSE_STAY)
    END_IF
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(9))
    CALL(btlevtcmd_StopAC)
    CALL(pm64StatusWeapon, LW(12), 2, LW(9))
    CALL(parakarryGrab, LW(3))
    SET_VALUE(LW(15), 0)
    CALL_CHILD(sHitCheckedEvt)
    IF_INT_EQUAL(LW(15), 0)
        PARAKARRY_NOT_WELL
    END_IF
    PARAKARRY_STAR_POWER
    PM64_CAM_STAGE

    CALL(parakarryCarried, LW(3), LW(9))
    IF_INT_EQUAL(LW(9), 1)
        CALL(btlevtcmd_AnimeChangePoseType, LW(3), LW(8), BTL_POSE_DAMAGE)
        CALL(parakarryCarryOff, LW(3))
        WAIT_FRAMES(60)
        CALL(btlevtcmd_GetCoin, LW(3), LW(0))
        CALL(btlevtcmd_StoreCoin, LW(0))
        CALL(btlevtcmd_GetExp, LW(3), LW(0))
        CALL(btlevtcmd_StoreExp, LW(0))
        CALL(btlevtcmd_KillUnit, LW(3), 0)
    ELSE
        /* too heavy: he lets go */
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        ADD(LW(1), 20)
        PARAKARRY_FLY(10, -10, 13)
        PARAKARRY_ROW(PARAKARRY_HOVERS)
        WAIT_FRAMES(20)
    END_IF
    PARAKARRY_FLY_HOME(12.0f, 0)
    PARAKARRY_STYLISH_AT_HOME
    PM64_END
EVT_END()

#undef PARAKARRY_STILL
#undef PARAKARRY_HOVERS
#undef PARAKARRY_FLIES
#undef PARAKARRY_DRAWS_BACK
#undef PARAKARRY_DIVES
#undef PARAKARRY_HAS_DIVED
#undef PARAKARRY_INTO_SHELL
#undef PARAKARRY_IN_SHELL
#undef PARAKARRY_IN_SHELL_FAST
#undef PARAKARRY_FLIES_FAST
#undef PARAKARRY_HOLDS
#undef PARAKARRY_PUZZLED
#undef PARAKARRY_ROW
#undef PARAKARRY_SOUND
#undef PARAKARRY_FLY
#undef PARAKARRY_FIND_HIT_PLACE
#undef PARAKARRY_BEFORE_HIT_PLACE
#undef PARAKARRY_PAST_HIT_PLACE
#undef PARAKARRY_FLY_HOME
#undef PARAKARRY_NOT_WELL
#undef PARAKARRY_STAR_POWER
#undef PARAKARRY_STYLISH_AT_HOME
#undef PARAKARRY_LOOK_IF_IT_HITS
