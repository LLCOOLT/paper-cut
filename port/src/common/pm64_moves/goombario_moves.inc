/* Goombario's four moves: Headbonk and Multibonk (he leaps on an enemy's head and bounces on it), Tattle and Charge. */

/* His picture rows. */
#define GOOMBARIO_STANDS 1
#define GOOMBARIO_RUNS 3
#define GOOMBARIO_JUMPS 4
#define GOOMBARIO_HEAD_FIRST 6
#define GOOMBARIO_CROUCHES 7
#define GOOMBARIO_TALKS 15

/* His picture row, and how far the picture is lifted: some rows are drawn lower than the others. */
#define GOOMBARIO_SHOW(row, lift)                                                                                   \
    CALL(pm64SetAnim, BTL_UNIT_SELF, row, -1)                                                                       \
    CALL(btlevtcmd_SetDispOffset, BTL_UNIT_SELF, 0, lift, 0)

#define GOOMBARIO_SQUASH(wide, high) CALL(btlevtcmd_SetScale, BTL_UNIT_SELF, FLOAT(wide), FLOAT(high), FLOAT(1.0f))

#define GOOMBARIO_SOUND(name) CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING(name), EVT_NULLPTR, 0, EVT_NULLPTR)

#define GOOMBARIO_STAR_POWER                                                                                        \
    CALL(evt_audience_ap_recovery)                                                                                  \
    CALL(btlevtcmd_InviteApInfoReport)

/* What the variables hold in the bonks, beside those of the shared blocks:
 * LW(7) 1: Multibonk, 0: Headbonk, LW(8) bounces so far, LW(9) did it go well?, LW(10) was this landing pressed?,
 * LW(11) may he bounce once more?
 * On the way back LW(8) is the length of a jump and LW(10) that of the crouch after it, in frames. */

/* A jump to LW(0), LW(1), LW(2), and a crouch where he lands. */
static EVT_BEGIN(sGoombarioJumpAndCrouchEvt)
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), LW(8), -1)
    GOOMBARIO_SHOW(GOOMBARIO_CROUCHES, 18)
    WAIT_FRAMES(LW(10))
    GOOMBARIO_SHOW(GOOMBARIO_STANDS, 0)
    RETURN
EVT_END()

/* One more jump of the way back, along the floor. */
#define GOOMBARIO_HOP_BACK(distance, frames)                                                                        \
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), distance)                                                \
    SET_VALUE(LW(8), frames)                                                                                        \
    CALL_CHILD(sGoombarioJumpAndCrouchEvt)

/* From the enemy's head, or from the ground behind it, back to his place. LW(9) 1: in somersaults and two hops, with a
 * Stylish on the first; 0: he tumbles back a little and hops once. */
static EVT_BEGIN(sGoombarioWayBackEvt)
    PM64_CAM_STAGE
    CALL(pm64SetAnim, BTL_UNIT_SELF, GOOMBARIO_STANDS, -1)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    IF_INT_EQUAL(LW(9), 1)
        CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 60)
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.4f))
        SET_VALUE(LW(10), 2)
    ELSE
        CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), EVT_NULLPTR, LW(2))
        CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 30)
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.2f))
        SET_VALUE(LW(10), 4)
    END_IF
    CALL(goombarioReturnFrames, LW(0), LW(1), LW(2), LW(8))
    BEGIN_SIBLING_EVENT
        CALL(goombarioRoll, LW(8), LW(9))
    END_SIBLING_EVENT
    MULTIPLY(LW(8), 2) /* slow frames to ours */
    CALL_CHILD(sGoombarioJumpAndCrouchEvt)

    IF_INT_EQUAL(LW(9), 1)
        PM64_STYLISH_ARM(5, 10)
        GOOMBARIO_HOP_BACK(20, 12)
        GOOMBARIO_HOP_BACK(10, 8)
        WAIT_FRAMES(4)
        PM64_STYLISH_GET
    ELSE
        GOOMBARIO_HOP_BACK(10, 12)
        WAIT_FRAMES(4)
    END_IF
    GOOMBARIO_STAR_POWER
    PM64_HOME(GOOMBARIO_RUNS, 8.0f)
    RETURN
EVT_END()

/* The sign for this landing ("nice", "good", ...) at the enemy's hit place. LW(6): which, -1: none. */
static EVT_BEGIN(sGoombarioSignEvt)
    CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(8), LW(6))
    IF_INT_GREATER_OR_EQUAL(LW(6), 0)
        CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
        CALL(btlevtcmd_ACSuccessEffect, LW(6), LW(0), LW(1), LW(2))
    END_IF
    RETURN
EVT_END()

/* Off its head and straight up again: the camera jumps closer and eases back while he is in the air. */
static EVT_BEGIN(sGoombarioBounceEvt)
    GOOMBARIO_SOUND("SFX_BTL_KURI_ATTACK2")
    BEGIN_SIBLING_EVENT
        CALL(evt_btl_camera_set_moveSpeedLv, 0, 0)
        CALL(evt_btl_camera_set_zoom, 0, 250)
        WAIT_FRAMES(10)
        CALL(evt_btl_camera_set_moveSpeedLv, 0, 2)
        CALL(evt_btl_camera_set_zoom, 0, 300)
    END_SIBLING_EVENT
    /* Multibonk, or Headbonk at Ultra rank: he whirls round as well */
    CALL(pm64WeaponRank, LW(12), LW(0))
    IF_INT_EQUAL(LW(7), 1)
        SET_VALUE(LW(0), 2)
    END_IF
    IF_INT_EQUAL(LW(0), 2)
        BEGIN_INLINE_EVENT
            LOOP(24)
                CALL(btlevtcmd_AddRotate, BTL_UNIT_SELF, 0, 66, 0)
                WAIT_FRAMES(1)
                CALL(btlevtcmd_AddRotate, BTL_UNIT_SELF, 0, 67, 0)
                WAIT_FRAMES(1)
            END_LOOP
        END_INLINE_EVENT
    END_IF
    CALL(goombarioLeap, LW(3), LW(4), 24, 1)
    RETURN
EVT_END()

/* Both bonks, from the run-up to the way home. LW(7) says which. */
static EVT_BEGIN(sGoombarioBonksEvt)
    PM64_CAM_TARGET
    PM64_AC_TIMED
    IF_INT_EQUAL(LW(7), 1)
        CALL(btlevtcmd_ac_timing_flag_onoff, 1, 2)
    END_IF
    PM64_FACE_TARGET
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
    CALL(pm64SetAnim, BTL_UNIT_SELF, GOOMBARIO_RUNS, -1)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, EVT_NULLPTR, LW(1), EVT_NULLPTR)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), EVT_NULLPTR, LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 70)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(5.0f))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)
    GOOMBARIO_SHOW(GOOMBARIO_CROUCHES, 18)
    WAIT_FRAMES(12)
    CALL(btlevtcmd_StartAC, 1)
    GOOMBARIO_SOUND("SFX_PARTY_BATTLE_JUMP1")
    GOOMBARIO_SHOW(GOOMBARIO_HEAD_FIRST, 9)
    CALL(goombarioLeap, LW(3), LW(4), 0, 0)
    SET_VALUE(LW(8), 0)

    IF_INT_NOT_EQUAL(LW(5), 1)
        /* nobody there any more: he falls on past it and drops on his head */
        PM64_AVOID
        CALL(btlevtcmd_StopAC)
        CALL(goombarioFall)
        CALL(pm64Fx, 3, BTL_UNIT_SELF, 0)
        CALL(evt_btl_camera_shake_h, 0, 1, 0, 10, 13)
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        WAIT_FRAMES(40)
        SET_VALUE(LW(9), 0)
        GOTO(2)
    END_IF

    /* he lands on its head and is squashed flat for a moment; that is when to press */
    LABEL(1)
    GOOMBARIO_SQUASH(1.1f, 0.8f)
    WAIT_FRAMES(2)
    GOOMBARIO_SQUASH(1.3f, 0.5f)
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(2)
        GOOMBARIO_SQUASH(1.0f, 1.0f)
    END_SIBLING_EVENT
    PM64_AC_TIMED_WINDOW
    CALL(btlevtcmd_GetResultAC, LW(0))
    SET_VALUE(LW(10), 0)
    IF_BITS_SET(LW(0), 2)
        SET_VALUE(LW(10), 1)
    END_IF

    IF_INT_EQUAL(LW(10), 0)
        /* not pressed: his last hit. Headbonk's second one is good enough all the same */
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
        SET_VALUE(LW(9), 0)
        IF_INT_EQUAL(LW(8), 0)
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
        ELSE
            IF_INT_EQUAL(LW(7), 1)
                SUBTRACT(LW(8), 1)
                CALL(btlevtcmd_GetResultPrizeLv, LW(3), LW(8), LW(6))
                CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
            ELSE
                SET_VALUE(LW(9), 1)
            END_IF
        END_IF
        CALL(btlevtcmd_StopAC)
        GOTO(2)
    END_IF

    /* pressed: a bounce follows the first hit, and in Multibonk as many more as the enemy allows */
    SET_VALUE(LW(9), 1)
    SET_VALUE(LW(11), 0)
    IF_INT_EQUAL(LW(8), 0)
        SET_VALUE(LW(11), 1)
    ELSE
        IF_INT_EQUAL(LW(7), 1)
            CALL(btlevtcmd_GetResultCountAC, LW(0))
            CALL(mario_get_renzoku_count_max, LW(3), LW(0), LW(1))
            IF_INT_LESS(LW(0), LW(1))
                SET_VALUE(LW(11), 1)
            END_IF
        END_IF
    END_IF
    IF_INT_EQUAL(LW(11), 1)
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_AC_SUCCESS, LW(5))
    ELSE
        CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
    END_IF
    CALL_CHILD(sGoombarioSignEvt)
    /* the audience hears of the first press and of the last hit */
    SET_VALUE(LW(0), LW(8))
    MULTIPLY(LW(0), LW(11)) /* 0 on either */
    IF_INT_EQUAL(LW(0), 0)
        IF_INT_GREATER_OR_EQUAL(LW(6), 0)
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(6))
        END_IF
    END_IF
    IF_INT_EQUAL(LW(11), 0)
        CALL(btlevtcmd_StopAC)
        GOTO(2)
    END_IF
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_ALWAYS_HIT, LW(5))
    IF_INT_NOT_EQUAL(LW(5), 1)
        /* there is nothing left to bounce on */
        CALL(btlevtcmd_StopAC)
        CALL(pm64KoAt0, LW(3), LW(4))
        GOTO(2)
    END_IF
    IF_INT_EQUAL(LW(7), 1)
        CALL(btlevtcmd_StartAC, 0)
    END_IF
    CALL_CHILD(sGoombarioBounceEvt)
    ADD(LW(8), 1)
    GOTO(1)

    LABEL(2)
    CALL_CHILD(sGoombarioWayBackEvt)
    RETURN
EVT_END()

/* Headbonk: on its head, and once more if the press was in time. */
static EVT_BEGIN(sHeadbonkEvt)
    PM64_BEGIN(PM64_ONE)
    SET_VALUE(LW(7), 0)
    CALL_CHILD(sGoombarioBonksEvt)
    PM64_END
EVT_END()

/* Multibonk: again and again, until a press comes too late. */
static EVT_BEGIN(sMultibonkEvt)
    PM64_BEGIN(PM64_ONE)
    SET_VALUE(LW(7), 1)
    CALL_CHILD(sGoombarioBonksEvt)
    PM64_END
EVT_END()

/* The beginning of a move without a hit: its target, its weapon and its price. */
#define GOOMBARIO_BEGIN_WITHOUT_HIT                                                                                 \
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))                                                                    \
    IF_INT_EQUAL(LW(3), -1)                                                                                         \
        GOTO(99)                                                                                                    \
    END_IF                                                                                                          \
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))                                                  \
    CALL(btlevtcmd_WeaponAftereffect, LW(12))                                                                       \
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)                                                             \
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)

/* Waits until the tattle card says so (3: it is open, 0: it is gone). */
#define GOOMBARIO_WAIT_FOR_CARD(label, state)                                                                       \
    LABEL(label)                                                                                                    \
    CALL(btlevtcmd_GetUnitWork, BTL_UNIT_SELF, 0, LW(0))                                                            \
    IF_INT_NOT_EQUAL(LW(0), state)                                                                                  \
        WAIT_FRAMES(1)                                                                                              \
        GOTO(label)                                                                                                 \
    END_IF

extern EvtWord christine_dictionary_event[]; /* the game's own: the card on the screen */

/* Tattle: he steps forward, opens the card on the enemy and tells what he knows about it. */
static EVT_BEGIN(sTattleEvt)
    GOOMBARIO_BEGIN_WITHOUT_HIT
    PM64_CAM_SELF
    CALL(pm64SetAnim, BTL_UNIT_SELF, GOOMBARIO_RUNS, -1)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 30)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(6.0f))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)
    CALL(pm64SetAnim, BTL_UNIT_SELF, GOOMBARIO_STANDS, -1)

    CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, 0, 0)
    SPAWN_EVENT(christine_dictionary_event)
    CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, 0, 1)
    PM64_CAM_STAGE
    GOOMBARIO_WAIT_FOR_CARD(1, 3)
    CALL(goombarioTattle, LW(3), LW(9))
    IF_INT_NOT_EQUAL(LW(9), 0)
        CALL(pm64SetAnim, BTL_UNIT_SELF, GOOMBARIO_TALKS, -1)
        CALL(evt_msg_print, 2, LW(9), 0, BTL_UNIT_SELF)
        CALL(pm64SetAnim, BTL_UNIT_SELF, GOOMBARIO_STANDS, -1)
    END_IF
    CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, 0, 4)
    GOOMBARIO_WAIT_FOR_CARD(2, 0)
    WAIT_FRAMES(64)
    GOOMBARIO_STAR_POWER
    PM64_HOME(GOOMBARIO_RUNS, 4.0f)
    PM64_END
EVT_END()

#define GOOMBARIO_SPARKLES CALL(pm64Fx, 1, BTL_UNIT_SELF, 15)

/* Charge: he crouches and gathers strength, and jumps for joy. */
static EVT_BEGIN(sChargeEvt)
    GOOMBARIO_BEGIN_WITHOUT_HIT
    CALL(goombarioChargeWeapon, LW(12))
    PM64_CAM_SELF
    WAIT_FRAMES(20)
    GOOMBARIO_SHOW(GOOMBARIO_CROUCHES, 19)
    CALL(evt_snd_sfxon, STRING("SFX_CONDITION_CHARGE1"), 0)
    GOOMBARIO_SPARKLES
    WAIT_FRAMES(6)
    LOOP(2)
        GOOMBARIO_SPARKLES
        WAIT_FRAMES(30)
    END_LOOP
    GOOMBARIO_SHOW(GOOMBARIO_STANDS, 0)
    PM64_CAM_STAGE
    CALL(goombarioChargeNow, LW(12))
    WAIT_FRAMES(8)

    CALL(pm64SetAnim, BTL_UNIT_SELF, GOOMBARIO_JUMPS, -1)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.4f))
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, -1)
    CALL(pm64SetAnim, BTL_UNIT_SELF, GOOMBARIO_STANDS, -1)
    WAIT_FRAMES(120)
    GOOMBARIO_STAR_POWER
    PM64_END
EVT_END()

#undef GOOMBARIO_STANDS
#undef GOOMBARIO_RUNS
#undef GOOMBARIO_JUMPS
#undef GOOMBARIO_HEAD_FIRST
#undef GOOMBARIO_CROUCHES
#undef GOOMBARIO_TALKS
#undef GOOMBARIO_SHOW
#undef GOOMBARIO_SQUASH
#undef GOOMBARIO_SOUND
#undef GOOMBARIO_STAR_POWER
#undef GOOMBARIO_HOP_BACK
#undef GOOMBARIO_BEGIN_WITHOUT_HIT
#undef GOOMBARIO_WAIT_FOR_CARD
#undef GOOMBARIO_SPARKLES
