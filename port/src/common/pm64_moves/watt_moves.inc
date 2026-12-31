/* Watt's four moves: Electro Dash, Power Shock, Turbo Charge and Mega Shock. */

/* the audience hears that it didn't go well */
#define WATT_NOT_WELL CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
/* the audience gives its Star Power */
#define WATT_STAR_POWER                  \
    CALL(evt_audience_ap_recovery)       \
    CALL(btlevtcmd_InviteApInfoReport)
/* she flies to her place (uses LW(0) to LW(2)) */
#define WATT_FLY_HOME                                                                                     \
    PM64_CAM_STAGE                                                                                        \
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)                                                               \
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))                                        \
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 60, 0, 11, 0, -1)                    \
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
/* electricity and glow, whichever are on, are gone */
#define WATT_LIGHTS_OFF CALL(pm64Fx, 0, BTL_UNIT_SELF, 0)

/* ---- Electro Dash ---- */

/* LW(8) to LW(10): where a hit lands on the enemy */
static EVT_BEGIN(sElectroDashEvt)
    PM64_BEGIN(PM64_ONE)
    PM64_CAM_TARGET
    PM64_FACE_TARGET
    WATT_AC_HOLD_A
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(8), LW(9), LW(10))
    WAIT_FRAMES(20)
    CALL(btlevtcmd_StartAC, 1)
    /* she flies up to the enemy and glows there, for as long as the player holds on */
    BEGIN_SIBLING_EVENT_GET_ID(LW(7))
        CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
        CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(8), 20)
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(8), LW(9), LW(10), 40, 0, 0, 0, -1)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 6, -1)
        CALL(evt_snd_sfxon, STRING("SOUND_WATT_BUILDS|SFX_CONDITION_CHARGE1"), 0)
        CALL(pm64Fx, 5, BTL_UNIT_SELF, 12)
        CALL(pm64Backdrop, 200, 14)
    END_SIBLING_EVENT
    CALL(btlevtcmd_ResultAC)
    DELETE_EVENT(LW(7)) /* let go early, she stops on the way */
    WAIT_FRAMES(4)
    /* the dash */
    WATT_LIGHTS_OFF
    CALL(pm64SetAnim, BTL_UNIT_SELF, 5, -1)
    CALL(evt_snd_sfxon, STRING("SOUND_WATT_LONG_SHOCK|SFX_BTL_DAMAGE_BIRIBIRI1"), 0)
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(4)
        CALL(pm64Backdrop, 0, 0)
    END_SIBLING_EVENT
    SET_VALUE(LW(0), LW(8))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 5)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(9), LW(10), 10, 0, 0, 0, -1)
    IF_INT_EQUAL(LW(5), 1)
        CALL(pm64Fx, 6, LW(3), 12)
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE
        PM64_STYLISH_ARM(48, 12) /* as she is back */
    ELSE
        /* dodged: she dips past it and up again behind */
        CALL(btlevtcmd_StopAC)
        PM64_AVOID
        BEGIN_SIBLING_EVENT
            WAIT_FRAMES(10)
            CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
        END_SIBLING_EVENT
        CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(8), 40)
        ADD(LW(9), 10)
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(8), LW(9), LW(10), 20, -20, 4, 0, -1)
        WATT_NOT_WELL
        WAIT_FRAMES(40)
    END_IF
    WATT_FLY_HOME
    PM64_STYLISH_GET
    PM64_END
EVT_END()

/* ---- Power Shock ---- */

/* She swells in three jerks with the charge, and shrinks again from the shock on: 55 frames. */
static USER_FUNC(wattSwell) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    s32 frame, tenths;
    f32 size;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    frame = event->userdata[0]++;
    if (frame < 32) {
        tenths = frame < 2 ? 14 : frame < 4 ? 18 : 22;
    } else {
        tenths = 21 - (frame - 32) / 2;
    }
    size = (f32)tenths / 10.0f;
    BtlUnit_SetScale(unit, size, size, 1.0f);
    return frame < 54 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}

/* LW(8) to LW(10): where a hit lands on the enemy; LW(7): the gauge's fill */
static EVT_BEGIN(sPowerShockEvt)
    PM64_BEGIN(PM64_ONE)
    /* she flies up to it, a little lower, but not into the floor */
    PM64_CAM_TARGET
    PM64_FACE_TARGET
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(8), LW(9), LW(10))
    SET_VALUE(LW(0), LW(8))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 15)
    SET_VALUE(LW(1), LW(9))
    SUBTRACT(LW(1), 10)
    IF_INT_LESS(LW(1), 0)
        SET_VALUE(LW(1), 0)
    END_IF
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(10), 60, 0, 11, 0, -1)
    /* she charges, the harder the player presses */
    CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    CALL(evt_btl_camera_set_zoom, 0, 220)
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
    WATT_AC_MASH(1, PM64_FRAMES(72))
    CALL(pm64AcMeter, 72, 850)
    WAIT_FRAMES(1)
    CALL(btlevtcmd_StartAC, 1)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 6, -1)
    CALL(pm64Fx, 2, BTL_UNIT_SELF, 15)
    CALL(evt_snd_sfxon, STRING("SOUND_WATT_BUILDS|SFX_CONDITION_CHARGE1"), 0)
    CALL(pm64Backdrop, 225, 150)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(7))
    CALL(pm64StatusWeapon, LW(12), 1, LW(7))
    /* the charge is done: she swells and glows, the dark flickers */
    CALL(evt_snd_sfxon, STRING("SFX_BTL_THUNDERS_ATTACK1"), 0)
    CALL(evt_btl_camera_set_zoom, 0, 300)
    WATT_LIGHTS_OFF
    CALL(pm64Fx, 5, BTL_UNIT_SELF, 12)
    CALL(pm64Fx, 1, BTL_UNIT_SELF, 20)
    BEGIN_SIBLING_EVENT
        CALL(wattSwell)
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        LOOP(3)
            CALL(pm64Backdrop, 0, 0)
            WAIT_FRAMES(2)
            CALL(pm64Backdrop, 200, 0)
            WAIT_FRAMES(2)
        END_LOOP
        CALL(pm64Backdrop, 0, 0)
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(6)
        CALL(pm64Fx, 1, BTL_UNIT_SELF, 8)
        WAIT_FRAMES(34)
        WATT_LIGHTS_OFF
        WAIT_FRAMES(16)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1) /* her own size again, backing off or not */
    END_SIBLING_EVENT
    WAIT_FRAMES(32)
    IF_INT_EQUAL(LW(5), 1)
        /* the shock, and she backs off */
        CALL(evt_snd_sfxon, STRING("SOUND_WATT_LONG_SHOCK|SFX_BTL_DAMAGE_BIRIBIRI1"), 0)
        CALL(pm64Fx, 6, LW(3), 12)
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE
        CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
        CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(8), 40)
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(8), LW(9), LW(10), 30, -10, 11, 0, -1)
        PM64_STYLISH_ARM(10, 12)
        WAIT_FRAMES(60)
        PM64_STYLISH_GET
    ELSE
        CALL(btlevtcmd_StopAC)
        PM64_AVOID
        WATT_NOT_WELL
        WAIT_FRAMES(30)
    END_IF
    WATT_FLY_HOME
    PM64_END
EVT_END()

/* ---- Turbo Charge ---- */

/* Mario hops for joy on the spot. */
static EVT_BEGIN(sTurboMarioHopEvt)
    CALL(btlevtcmd_AnimeChangePose, BTL_UNIT_MARIO, 1, STRING("M_J_1B"))
    CALL(btlevtcmd_snd_se, BTL_UNIT_MARIO, STRING("SFX_PARTY_BATTLE_JUMP1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    CALL(btlevtcmd_SetFallAccel, BTL_UNIT_MARIO, PM64_ACCEL(1.0f))
    CALL(btlevtcmd_GetPos, BTL_UNIT_MARIO, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_MARIO, LW(0), LW(1), LW(2), 40, -1)
    WAIT_FRAMES(8)
    CALL(btlevtcmd_AnimeChangePoseType, BTL_UNIT_MARIO, 1, BTL_POSE_STAY)
    RETURN
EVT_END()

/* From the command's start on two things run beside it: she herself, and the power that goes over to Mario. They wait
 * for the start and not for the clock, as setting up the command can take a while.
 * LW(8): 1 if Mario can move; LW(7): the lights caught */
static EVT_BEGIN(sTurboChargeEvt)
    CALL(btlevtcmd_GetSelectEnemy, LW(3), LW(4))
    IF_INT_EQUAL(LW(3), -1)
        GOTO(99)
    END_IF
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_WeaponAftereffect, LW(12))
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    CALL(wattMarioFree, LW(8))
    WAIT_FRAMES(10)
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, -1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    PM64_FACE_TARGET
    WAIT_FRAMES(30)
    PM64_AC_THREE_LIGHTS(100)
    WAIT_FRAMES(1)
    CALL(btlevtcmd_StartAC, 1)
    CALL(evt_btl_camera_set_zoom, 0, 175)
    /* she whirls round him and flies home */
    BEGIN_SIBLING_EVENT
        CALL(pm64SetAnim, BTL_UNIT_SELF, 5, -1)
        CALL(wattOrbit, LW(8))
        CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
        CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
        CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 20, -10, 5, 0, -1)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    END_SIBLING_EVENT
    /* it crackles round him */
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(60)
        CALL(evt_snd_sfxon, STRING("SOUND_WATT_GIVES_POWER|SFX_CONDITION_CHARGE1"), 0)
        CALL(pm64Fx, 2, LW(3), 42)
        WAIT_FRAMES(118)
        WATT_LIGHTS_OFF
    END_SIBLING_EVENT
    /* however quick the player, the command's end is taken up only when Mario has all her power */
    WAIT_FRAMES(178)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 0, LW(7))
    CALL(btlevtcmd_StopAC)
    CALL(evt_btl_camera_set_zoom, 0, 250)
    IF_INT_EQUAL(LW(8), 1)
        BEGIN_SIBLING_EVENT
            CALL_CHILD(sTurboMarioHopEvt)
        END_SIBLING_EVENT
    END_IF
    WAIT_FRAMES(60)
    /* his attack goes up, for a turn and one more for each light */
    CALL(evt_btl_camera_set_mode, 0, 0)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    SET_VALUE(LW(9), LW(7))
    ADD(LW(9), 1)
    CALL(wattTurboWeapon, LW(12), LW(9))
    CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
    IF_INT_GREATER(LW(7), 0)
        SUBTRACT(LW(7), 1)
        CALL(btlevtcmd_GetResultPrizeLv, BTL_UNIT_SYSTEM, LW(7), LW(9))
        IF_INT_NOT_EQUAL(LW(9), -1)
            CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_ACSuccessEffect, LW(9), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(9))
        END_IF
    ELSE
        WATT_NOT_WELL
    END_IF
    WAIT_FRAMES(30)
    WATT_STAR_POWER
    PM64_END
EVT_END()

/* ---- Mega Shock ---- */

static EVT_BEGIN(sMegaShockEvt)
    PM64_BEGIN(PM64_ALL)
    /* she rises before them all */
    PM64_CAM_SELF
    PM64_FACE_TARGET
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 40)
    ADD(LW(1), 30)
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, 0, 11, 0, -1)
    /* she charges as it gets dark */
    CALL(pm64Backdrop, 225, 150)
    WATT_AC_MASH(11, PM64_FRAMES(87))
    CALL(pm64AcMeter, 87, 780)
    WAIT_FRAMES(1)
    CALL(btlevtcmd_StartAC, 1)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 6, -1)
    CALL(pm64Fx, 2, BTL_UNIT_SELF, 15)
    CALL(pm64Fx, 5, BTL_UNIT_SELF, 12)
    CALL(evt_snd_sfxon, STRING("SOUND_WATT_BUILDS|SFX_CONDITION_CHARGE1"), 0)
    CALL(evt_btl_camera_set_zoom, 0, 200)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(7))
    CALL(pm64StatusWeapon, LW(12), 1, LW(7))
    /* two flashes light up the stage */
    PM64_CAM_STAGE
    CALL(pm64Backdrop, 60, 0)
    CALL(pm64Backdrop, 0, 40)
    CALL(evt_snd_sfxon, STRING("SOUND_WATT_BIG_SHOCK|SFX_BTL_DAMAGE_BIRIBIRI1"), 0)
    WATT_LIGHTS_OFF
    CALL(pm64Fx, 5, BTL_UNIT_SELF, 12)
    BEGIN_SIBLING_EVENT
        CALL(evt_snd_sfxon, STRING("SOUND_WATT_BIG_WAVE|SFX_BTL_THUNDERS_ATTACK1"), 0)
        CALL(pm64Fx, 21, BTL_UNIT_SELF, 12)
        WAIT_FRAMES(20)
        WATT_LIGHTS_OFF
        CALL(evt_snd_sfxon, STRING("SOUND_WATT_BIG_WAVE|SFX_BTL_THUNDERS_ATTACK1"), 0)
        CALL(pm64Fx, 21, BTL_UNIT_SELF, 12)
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        CALL(pm64SetAnim, BTL_UNIT_SELF, 7, -1)
        WAIT_FRAMES(10)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 5, -1)
        WAIT_FRAMES(60)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    END_SIBLING_EVENT
    /* the shock goes through one after the other */
    SET_VALUE(LW(11), 5)
    SET_VALUE(LW(13), 6)
    SET_VALUE(LW(14), 0)
    CALL_CHILD(sHitAllEvt)
    CALL(btlevtcmd_StopAC)
    WATT_STAR_POWER
    PM64_STYLISH_ARM(20, 12)
    WAIT_FRAMES(60)
    PM64_STYLISH_GET
    WATT_FLY_HOME
    PM64_END
EVT_END()
