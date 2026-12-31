/* Bombette's four moves: she rams one enemy (Body Slam), or lights her fuse and blows up, before one enemy (Bomb) or before all
 * of them (Power Bomb, Mega Bomb). */

/* Her picture rows. */
#define BOMBETTE_STANDS 4
#define BOMBETTE_RUNS 8
#define BOMBETTE_RUNS_LIT 9
#define BOMBETTE_HAS_LANDED 14
#define BOMBETTE_BRACES 15
#define BOMBETTE_RAMS 16
#define BOMBETTE_THROWN_BACK 17
#define BOMBETTE_HAS_MISSED 18
#define BOMBETTE_ABOUT_TO_BLOW 26
#define BOMBETTE_BLOWN_AWAY 27

#define BOMBETTE_ROW(row) CALL(pm64SetAnim, BTL_UNIT_SELF, row, -1)

/* LW(0) to LW(2) become a place on the floor, so far before the spot where a hit lands on the enemy. */
#define BOMBETTE_BEFORE_ENEMY(distance)                                                                             \
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, EVT_NULLPTR, LW(1), EVT_NULLPTR)                                      \
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), EVT_NULLPTR, LW(2))                                              \
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), distance)

/* A run to that place: in so many frames, or 0: at the speed set. */
#define BOMBETTE_RUN(frames)                                                                                        \
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), frames, -1, 0)

/* A hop backwards while she is thrown back. */
#define BOMBETTE_HOP(back, frames)                                                                                  \
    BOMBETTE_ROW(BOMBETTE_THROWN_BACK)                                                                              \
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), back)                                                    \
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), frames, -1)

/* She sits for a moment where she came down. */
#define BOMBETTE_SIT                                                                                                \
    BOMBETTE_ROW(BOMBETTE_HAS_LANDED)                                                                               \
    WAIT_FRAMES(2)

/* Body Slam: she runs up to an enemy, braces herself and rams it. */
static EVT_BEGIN(sBodySlamEvt)
    PM64_BEGIN(PM64_ONE)
    PM64_CAM_TARGET
    PM64_FACE_TARGET
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
    BOMBETTE_ROW(BOMBETTE_RUNS)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(4.0f))
    BOMBETTE_BEFORE_ENEMY(40)
    BOMBETTE_RUN(0)
    BOMBETTE_ROW(BOMBETTE_BRACES)
    PM64_AC_HOLD_A
    WAIT_FRAMES(22)
    CALL(btlevtcmd_StartAC, 1)
    CALL(btlevtcmd_ResultAC)

    BOMBETTE_ROW(BOMBETTE_RAMS)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SOUND_BOMBETTE_BUMP|SFX_PARTY_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    BOMBETTE_BEFORE_ENEMY(10)
    BOMBETTE_RUN(6)
    IF_INT_EQUAL(LW(5), 1)
        CALL(evt_btl_camera_shake_h, 0, 2, 0, 6, 13)
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE

        /* she bounces off, back over the floor in four hops */
        PM64_STYLISH_ARM(40, 12)
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(0.5f))
        BOMBETTE_BEFORE_ENEMY(10)
        BOMBETTE_HOP(60, 50)
        BOMBETTE_SIT
        BOMBETTE_HOP(30, 16)
        BOMBETTE_SIT
        BOMBETTE_HOP(20, 12)
        BOMBETTE_SIT
        BOMBETTE_HOP(0, 8)
        BOMBETTE_ROW(BOMBETTE_STANDS)
        PM64_STYLISH_GET
        WAIT_FRAMES(16)
    ELSE
        PM64_AVOID
        CALL(btlevtcmd_StopAC)
        BOMBETTE_ROW(BOMBETTE_HAS_MISSED)
        WAIT_FRAMES(60)
    END_IF
    PM64_HOME(BOMBETTE_RUNS, 5.0f)
    PM64_END
EVT_END()

/* The blast has blown her away too: she whirls up out of the picture and after a while drops back to her place. */
static EVT_BEGIN(sBombetteBlownAwayEvt)
    BOMBETTE_ROW(BOMBETTE_BLOWN_AWAY)
    BEGIN_SIBLING_EVENT_GET_ID(LW(7))
        LABEL(1)
        CALL(btlevtcmd_AddRotate, BTL_UNIT_SELF, 0, 0, 16)
        WAIT_FRAMES(1)
        CALL(btlevtcmd_AddRotate, BTL_UNIT_SELF, 0, 0, 17)
        WAIT_FRAMES(1)
        GOTO(1)
    END_SIBLING_EVENT
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 50)
    ADD(LW(1), 200)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 20, 0, 0, 0, -1)
    WAIT_FRAMES(100)

    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 25)
    ADD(LW(1), 200)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    PM64_STYLISH_ARM(30, 12)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(0.6f))
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, -1)
    DELETE_EVENT(LW(7))
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    BOMBETTE_ROW(BOMBETTE_STANDS)
    PM64_STYLISH_GET
    RETURN
EVT_END()

/* The three bombs, from the lit fuse on; the command is set up already. What makes them differ:
 * LW(7) slow frames between the hits on two enemies, -1: there is only one enemy,
 * LW(8) how far before the enemy she stops, LW(9) how often she trembles, LW(10) the explosion (one bigger with a full meter). */
static EVT_BEGIN(sBombetteBlowUpEvt)
    WAIT_FRAMES(20)
    CALL(btlevtcmd_StartAC, 1)
    PM64_CAM_TARGET
    PM64_FACE_TARGET
    CALL(evt_snd_sfxon, STRING("SFX_BTL_THUNDERS_ATTACK2"), LW(13))
    BOMBETTE_ROW(BOMBETTE_RUNS_LIT)
    BOMBETTE_BEFORE_ENEMY(LW(8))
    BOMBETTE_RUN(90)
    BOMBETTE_ROW(BOMBETTE_ABOUT_TO_BLOW)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(14))
    CALL(btlevtcmd_StopAC)
    LOOP(LW(9))
        CALL(btlevtcmd_SetDispOffset, BTL_UNIT_SELF, FLOAT(0.5f), 0, 0)
        WAIT_FRAMES(2)
        CALL(btlevtcmd_SetDispOffset, BTL_UNIT_SELF, FLOAT(-0.5f), 0, 0)
        WAIT_FRAMES(2)
    END_LOOP
    CALL(btlevtcmd_SetDispOffset, BTL_UNIT_SELF, 0, 0, 0)

    /* the blast */
    CALL(evt_snd_sfxoff, LW(13))
    CALL(evt_snd_sfxon, STRING("SFX_BTL_THUNDERS_ATTACK3"), 0)
    PM64_CAM_STAGE
    IF_INT_GREATER_OR_EQUAL(LW(14), 100)
        ADD(LW(10), 1)
        CALL(evt_btl_camera_shake_h, 0, 6, 0, 40, 13)
    ELSE
        CALL(evt_btl_camera_shake_h, 0, 3, 0, 30, 13)
    END_IF
    CALL(pm64Fx, LW(10), BTL_UNIT_SELF, 20)
    CALL(pm64Fx, 3, BTL_UNIT_SELF, 0)
    CALL(btlevtcmd_StageDispellFog)
    CALL(pm64BombDamage, LW(12), LW(14))
    IF_INT_EQUAL(LW(7), -1)
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitEvt)
        IF_INT_EQUAL(LW(15), 0)
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        END_IF
    ELSE
        SET_VALUE(LW(11), LW(7))
        SET_VALUE(LW(13), -1)
        SET_VALUE(LW(14), 0)
        CALL_CHILD(sHitAllEvt)
    END_IF
    CALL(evt_audience_ap_recovery)
    CALL(btlevtcmd_InviteApInfoReport)
    CALL_CHILD(sBombetteBlownAwayEvt)
    RETURN
EVT_END()

/* Bomb: one enemy. */
static EVT_BEGIN(sBombEvt)
    PM64_BEGIN(PM64_ONE)
    PM64_AC_MASH
    CALL(pm64AcMeter, 57, 940)
    SET_VALUE(LW(7), -1)
    SET_VALUE(LW(8), 20)
    SET_VALUE(LW(9), 7)
    SET_VALUE(LW(10), 15)
    CALL_CHILD(sBombetteBlowUpEvt)
    PM64_END
EVT_END()

/* Power Bomb: every enemy, all at once. */
static EVT_BEGIN(sPowerBombEvt)
    PM64_BEGIN(PM64_ALL)
    PM64_AC_MASH
    CALL(pm64AcMeter, 72, 800)
    SET_VALUE(LW(7), 0)
    SET_VALUE(LW(8), 40)
    SET_VALUE(LW(9), 12)
    SET_VALUE(LW(10), 15)
    CALL_CHILD(sBombetteBlowUpEvt)
    PM64_END
EVT_END()

/* Mega Bomb: every enemy, one after the other as the blast spreads. */
static EVT_BEGIN(sMegaBombEvt)
    PM64_BEGIN(PM64_ALL)
    PM64_AC_MASH
    CALL(pm64AcMeter, 87, 740)
    SET_VALUE(LW(7), 5)
    SET_VALUE(LW(8), 40)
    SET_VALUE(LW(9), 20)
    SET_VALUE(LW(10), 16)
    CALL_CHILD(sBombetteBlowUpEvt)
    PM64_END
EVT_END()

#undef BOMBETTE_STANDS
#undef BOMBETTE_RUNS
#undef BOMBETTE_RUNS_LIT
#undef BOMBETTE_HAS_LANDED
#undef BOMBETTE_BRACES
#undef BOMBETTE_RAMS
#undef BOMBETTE_THROWN_BACK
#undef BOMBETTE_HAS_MISSED
#undef BOMBETTE_ABOUT_TO_BLOW
#undef BOMBETTE_BLOWN_AWAY
#undef BOMBETTE_ROW
#undef BOMBETTE_BEFORE_ENEMY
#undef BOMBETTE_RUN
#undef BOMBETTE_HOP
#undef BOMBETTE_SIT
