/* Bow's moves: Smack and Fan Smack, Outta Sight with what follows it, and Spook. */

/* the audience hears that it didn't go well */
#define BOW_NOT_WELL CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
/* the audience gives its Star Power */
#define BOW_STAR_POWER                   \
    CALL(evt_audience_ap_recovery)       \
    CALL(btlevtcmd_InviteApInfoReport)
/* a unit fades or comes back: alpha `from`, `step` more on each of the frames; goes on on the frame after (uses LW(6)) */
#define BOW_FADE(unit, from, step, frames)            \
    SET_VALUE(LW(6), from)                            \
    LOOP(frames)                                      \
        CALL(btlevtcmd_SetAlpha, unit, 1, LW(6))      \
        ADD(LW(6), step)                              \
        WAIT_FRAMES(1)                                \
    END_LOOP

/* ---- how she moves ---- */

/* Her picture trembles: 2 frames to the right, 2 to the left. (how far, in tenths; how many times) */
static USER_FUNC(bowTremble) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const f32 far = (f32)evtGetValue(event, event->args[0]) / 10.0f;
    s32 frame;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    frame = event->userdata[0]++;
    if (frame >= evtGetValue(event, event->args[1]) * 4) {
        BtlUnit_SetDispOffset(unit, 0.0f, 0.0f, 0.0f);
        return EVT_RETURN_DONE;
    }
    BtlUnit_SetDispOffset(unit, frame % 4 < 2 ? far : -far, 0.0f, 0.0f);
    return EVT_RETURN_BLOCK;
}

/* She whirls about the upright axis; goes on on the last of the frames. (from, degrees a frame, frames) */
static USER_FUNC(bowWhirl) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    s32 frame, degrees;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    frame = ++event->userdata[0];
    degrees = evtGetValue(event, event->args[0]) + evtGetValue(event, event->args[1]) * frame;
    BtlUnit_SetRotate(unit, 0.0f, (f32)(degrees % 360), 0.0f);
    return frame < evtGetValue(event, event->args[2]) ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}

/* ---- Smack and Fan Smack ---- */

/* LW(7): 1 with the fan; LW(8): the gauge's fill; LW(10): slaps still to come; LW(11): 1 with the back of the hand */
static EVT_BEGIN(sSmackEvt)
    PM64_BEGIN(PM64_ONE)
    CALL(pm64WeaponOf, LW(12), PTR(&partyWeapon_VivianCharmKissAttack), LW(7))
    IF_INT_EQUAL(LW(7), 1)
        SET_VALUE(LW(9), 174)
        BOW_AC_FLICK
        CALL(pm64AcMeter, 87, 850)
    ELSE
        SET_VALUE(LW(9), 114)
        BOW_AC_FLICK
        CALL(pm64AcMeter, 57, 1300)
    END_IF
    WAIT_FRAMES(20)
    /* half unseen, she flies up to the enemy */
    CALL(evt_snd_sfxon, STRING("SOUND_BOOS_GO|SFX_AUDIENCE_TELESA_INVISIBLE1"), 0)
    CALL(btlevtcmd_SetAlpha, BTL_UNIT_SELF, 1, 55)
    PM64_FACE_TARGET
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    PM64_CAM_TARGET
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(20)
        CALL(btlevtcmd_StartAC, 1)
    END_SIBLING_EVENT
    CALL(btlevtcmd_GetWidth, LW(3), LW(9))
    DIVIDE(LW(9), 2)
    ADD(LW(9), 15)
    IF_INT_EQUAL(LW(7), 1)
        ADD(LW(9), 10)
    END_IF
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), LW(9))
    ADD(LW(2), 5)
    CALL(pm64Fly, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, 0, 1)
    IF_INT_EQUAL(LW(7), 0)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    END_IF
    WAIT_FRAMES(1)
    CALL(evt_snd_sfxon, STRING("SOUND_BOOS_COME|SFX_STG4_TELESA_APPEAR1"), 0)
    BOW_FADE(BTL_UNIT_SELF, 75, 20, 10)
    /* she draws back her arm, or cheers herself on, while the gauge fills */
    CALL(evt_btl_camera_set_zoom, 0, 200)
    IF_INT_EQUAL(LW(7), 1)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 17, -1)
        WAIT_FRAMES(40)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 18, -1)
        CALL(bowTremble, 5, 60)
    ELSE
        CALL(pm64SetAnim, BTL_UNIT_SELF, 5, -1)
        WAIT_FRAMES(40)
        CALL(bowTremble, 5, 30)
    END_IF
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(8))
    CALL(btlevtcmd_StopAC)
    CALL(btlevtcmd_GetPartyTechLv, BTL_UNIT_SELF, LW(9))
    CALL(pm64BowSlaps, LW(8), LW(9), LW(7), LW(10))
    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
    IF_INT_EQUAL(LW(5), 1)
        SET_VALUE(LW(11), 0)
        LABEL(1)
            /* a slap, by turns with the palm and the back of the hand */
            CALL(btlevtcmd_SetScale, BTL_UNIT_SELF, FLOAT(1.4f), FLOAT(1.4f), FLOAT(1.0f))
            IF_INT_EQUAL(LW(7), 1)
                SET_VALUE(LW(9), 10)
                CALL(evt_snd_sfxon, STRING("SOUND_BOW_FAN_SLAP|SFX_BTL_CHUCHURINA_ATTACK2"), 0)
                CALL(pm64Fx, 18, LW(3), 0)
            ELSE
                SET_VALUE(LW(9), 7)
                CALL(evt_snd_sfxon, STRING("SOUND_BOW_SLAP|SFX_BTL_CHUCHURINA_ATTACK1"), 0)
            END_IF
            ADD(LW(9), LW(11))
            CALL(pm64SetAnim, BTL_UNIT_SELF, LW(9), -1)
            WAIT_FRAMES(4)
            CALL(btlevtcmd_SetScale, BTL_UNIT_SELF, FLOAT(1.0f), FLOAT(1.0f), FLOAT(1.0f))
            CALL(evt_btl_camera_shake_h, 0, 2, 0, 12, 13)
            IF_INT_GREATER_OR_EQUAL(LW(8), 100)
                CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
            ELSE
                CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
            END_IF
            /* the fan's swing whirls her round */
            IF_INT_EQUAL(LW(7), 1)
                BEGIN_SIBLING_EVENT
                    CALL(bowWhirl, 0, 72, 16)
                END_SIBLING_EVENT
            END_IF
            WAIT_FRAMES(16)
            SUBTRACT(LW(10), 1)
            CALL(pm64UnitHp, LW(3), LW(9))
            IF_INT_GREATER(LW(9), 0)
                IF_INT_GREATER(LW(10), 0)
                    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
                    CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_ALWAYS_HIT, LW(5))
                    IF_INT_NOT_EQUAL(LW(5), 1)
                        CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
                        GOTO(2) /* it can't be touched any more */
                    END_IF
                    SET_VALUE(LW(9), 1)
                    SUBTRACT(LW(9), LW(11))
                    SET_VALUE(LW(11), LW(9))
                    GOTO(1)
                END_IF
            END_IF
        /* that was the last one */
        IF_INT_EQUAL(LW(7), 1)
            CALL(bowWhirl, 72, 36, 16)
            WAIT_FRAMES(1)
            CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
        END_IF
        LABEL(2)
        IF_INT_GREATER_OR_EQUAL(LW(8), 100)
            CALL(btlevtcmd_GetResultPrizeLv, LW(3), 0, LW(9))
            IF_INT_NOT_EQUAL(LW(9), -1)
                CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), LW(1), LW(2))
                CALL(btlevtcmd_ACSuccessEffect, LW(9), LW(0), LW(1), LW(2))
                CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(9))
            END_IF
        ELSE
            BOW_NOT_WELL
        END_IF
        PM64_STYLISH_ARM(6, 12)
        WAIT_FRAMES(20)
        PM64_STYLISH_GET
        CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
    ELSE
        /* she misses, spins round herself and gets dizzy */
        PM64_AVOID
        IF_INT_EQUAL(LW(7), 1)
            CALL(pm64SetAnim, BTL_UNIT_SELF, 10, -1)
        ELSE
            CALL(pm64SetAnim, BTL_UNIT_SELF, 7, -1)
        END_IF
        CALL(bowWhirl, 0, -23, 40)
        WAIT_FRAMES(1)
        CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 26, -1)
        CALL(pm64Fx, 11, BTL_UNIT_SELF, 30)
        WAIT_FRAMES(60)
        CALL(pm64SetAnim, BTL_UNIT_SELF, 1, -1)
        WAIT_FRAMES(20)
        BOW_NOT_WELL
    END_IF
    BOW_STAR_POWER
    /* she vanishes on the way home and appears again there */
    PM64_CAM_STAGE
    CALL(evt_snd_sfxon, STRING("SOUND_BOOS_GO|SFX_AUDIENCE_TELESA_INVISIBLE1"), 0)
    BEGIN_SIBLING_EVENT
        BOW_FADE(BTL_UNIT_SELF, 195, -5, 40)
    END_SIBLING_EVENT
    WAIT_FRAMES(20)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(pm64Fly, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 60, 0, 1)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 2, -1)
    CALL(evt_snd_sfxon, STRING("SOUND_BOOS_COME|SFX_STG4_TELESA_APPEAR1"), 0)
    BOW_FADE(BTL_UNIT_SELF, 60, 5, 40)
    PM64_END
EVT_END()

/* ---- Outta Sight ---- */

/* The turn after it: she goes home and Mario comes out. LW(13): 0 if the battle or she is gone; LW(14): her id */
static EVT_BEGIN(sBowRestEvt)
    CALL(pm64BowRestWait, 0, LW(13), LW(14))
    IF_INT_EQUAL(LW(13), 0)
        CALL(pm64BowHide, 0)
        CALL(pm64MarioCrouch, 0)
        RETURN
    END_IF
    WAIT_FRAMES(40)
    CALL(evt_snd_sfxon, STRING("SOUND_BOW_SEEN_AGAIN|SFX_STG4_TELESA_APPEAR1"), 0)
    BEGIN_SIBLING_EVENT
        CALL(pm64SetAnim, LW(14), 3, -1)
        CALL(btlevtcmd_GetHomePos, LW(14), LW(0), LW(1), LW(2))
        CALL(pm64Fly, LW(14), LW(0), LW(1), LW(2), 40, 0, 1)
        CALL(pm64SetAnim, LW(14), -1, -1)
        CALL(btlevtcmd_ResetFaceDirection, LW(14))
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        BOW_FADE(LW(14), 107, 2, 60)
        CALL(btlevtcmd_SetAlpha, LW(14), 1, 255)
    END_SIBLING_EVENT
    WAIT_FRAMES(20)
    CALL(pm64BowHide, 0)
    WAIT_FRAMES(1)
    BOW_FADE(BTL_UNIT_MARIO, 107, 2, 60)
    CALL(btlevtcmd_SetAlpha, BTL_UNIT_MARIO, 1, 255)
    CALL(pm64MarioCrouch, 0)
    WAIT_FRAMES(3)
    CALL(pm64BowOutDone) /* not before he is solid and stands */
    /* she is out of reach until the turn she loses has gone by */
    CALL(pm64BowRestWait, 1, LW(13), LW(14))
    IF_INT_NOT_EQUAL(LW(13), 0)
        CALL(btlevtcmd_OffAttribute, LW(14), UNIT_ATTR_VEILED)
        CALL(btlevtcmd_SetUnitWork, LW(14), UW_VIVIAN_VEIL_TURNS, 0)
        CALL(btlevtcmd_SetAlpha, LW(14), 1, 255)
    END_IF
    RETURN
EVT_END()

static EVT_BEGIN(sOuttaSightEvt)
    SET_VALUE(LW(3), BTL_UNIT_MARIO)
    CALL(btlevtcmd_GetBodyId, LW(3), LW(4))
    CALL(btlevtcmd_CommandGetWeaponAddress, BTL_UNIT_SELF, LW(12))
    CALL(btlevtcmd_CommandPayWeaponCost, BTL_UNIT_SELF)
    CALL(btlevtcmd_RunDataEventChild, BTL_UNIT_SELF, 7)
    /* she turns round and flies over behind Mario */
    CALL(evt_btl_camera_set_mode, 0, 7)
    CALL(evt_btl_camera_set_homing_unit, 0, BTL_UNIT_SELF, -1)
    CALL(evt_btl_camera_set_moveSpeedLv, 0, 1)
    CALL(evt_btl_camera_set_zoom, 0, 260)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    BEGIN_SIBLING_EVENT
        CALL(bowWhirl, 0, 9, 20)
    END_SIBLING_EVENT
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    ADD(LW(1), 5)
    CALL(pm64Fly, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 20, 0, 1)
    WAIT_FRAMES(21)
    CALL(btlevtcmd_GetPos, LW(3), LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), 30)
    ADD(LW(1), 30)
    CALL(pm64Fly, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, 30, 1)
    /* she sinks down over him and fades */
    CALL(pm64SetAnim, BTL_UNIT_SELF, 2, -1)
    BEGIN_SIBLING_EVENT
        CALL(bowWhirl, 180, -9, 20)
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        BOW_FADE(BTL_UNIT_SELF, 253, -2, 60)
        CALL(btlevtcmd_SetAlpha, BTL_UNIT_SELF, 1, 105)
    END_SIBLING_EVENT
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 20)
    SUBTRACT(LW(1), 10)
    ADD(LW(2), 5)
    CALL(pm64Fly, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, 0, 0)
    /* and he with her */
    CALL(pm64MarioCrouch, 1)
    CALL(evt_snd_sfxon, STRING("SOUND_BOW_UNSEEN|SFX_BTL_VIVIAN_SHADOW1_2"), 0)
    BOW_FADE(LW(3), 250, -5, 30)
    CALL(pm64BowHide, 1)
    CALL(btlevtcmd_SetAlpha, LW(3), 1, 210) /* (drawn at half of it while he is hidden: nothing jumps) */
    CALL(btlevtcmd_OnAttribute, BTL_UNIT_SELF, UNIT_ATTR_VEILED)
    CALL(btlevtcmd_SetUnitWork, BTL_UNIT_SELF, UW_VIVIAN_VEIL_TURNS, 2)
    CALL(pm64BowRestStart)
    BOW_NOT_WELL
    WAIT_FRAMES(30)
    PM64_CAM_STAGE
    BOW_STAR_POWER
    CALL(btlevtcmd_StartWaitEvent, BTL_UNIT_SELF)
    RETURN /* (not PM64_END: she stays over him, faded, through the enemies' turn) */
EVT_END()

/* ---- Spook ---- */

/* how much she swells on each of 10 frames, by the gauge's fill */
static f32 bowGrowth(s32 fill) {
    return fill <= 20 ? 0.15f : fill <= 40 ? 0.2f : fill <= 60 ? 0.25f : fill <= 80 ? 0.3f : 0.35f;
}

/* She looms up in 10 frames, then throbs five times, 6 frames smaller and 6 bigger. (fill) */
static USER_FUNC(bowLoom) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const f32 growth = bowGrowth(evtGetValue(event, event->args[0]));
    s32 frame;
    f32 size;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    frame = event->userdata[0]++;
    if (frame < 10) {
        size = 1.0f + growth * (f32)(frame + 1);
    } else {
        const s32 beat = (frame - 10) % 12;
        size = 1.0f + growth * 10.0f - 0.115f * (f32)(beat < 6 ? beat + 1 : 11 - beat);
    }
    BtlUnit_SetScale(unit, size, size, size);
    return frame < 69 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}

/* And back to her own size, 10 frames. (fill) */
static USER_FUNC(bowShrink) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    f32 size;
    if (isFirstCall) {
        event->userdata[0] = 10;
    }
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    event->userdata[0]--;
    size = 1.0f + bowGrowth(evtGetValue(event, event->args[0])) * (f32)event->userdata[0];
    BtlUnit_SetScale(unit, size, size, size);
    return event->userdata[0] > 0 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}

/* LW(7): the gauge's fill; LW(10): 1 if it went well with one of them at least */
static EVT_BEGIN(sSpookEvt)
    PM64_BEGIN(PM64_ALL)
    SET_VALUE(LW(9), 174)
    BOW_AC_FLICK
    CALL(pm64AcMeter, 87, 850)
    WAIT_FRAMES(20)
    PM64_CAM_SELF
    CALL(evt_btl_camera_set_zoom, 0, 300)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 40)
    ADD(LW(1), 10)
    CALL(pm64Fly, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 40, 0, 1)
    WAIT_FRAMES(30)
    /* she hides her face, the camera creeps closer, and she begins to tremble */
    CALL(btlevtcmd_StartAC, 1)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 12, -1)
    BEGIN_SIBLING_EVENT_GET_ID(LW(11))
        SET_VALUE(LW(0), 300)
        LOOP(9)
            WAIT_FRAMES(20)
            CALL(evt_btl_camera_set_zoom, 0, LW(0))
            SUBTRACT(LW(0), 15)
        END_LOOP
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        WAIT_FRAMES(148)
        CALL(bowTremble, 10, 8)
        CALL(bowTremble, 20, 7)
        CALL(bowTremble, 30, 8)
    END_SIBLING_EVENT
    WAIT_FRAMES(180)
    CALL(btlevtcmd_ResultAC)
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(7))
    CALL(btlevtcmd_StopAC)
    CALL(pm64StatusWeapon, LW(12), 3, LW(7))
    /* boo! */
    DELETE_EVENT(LW(11))
    CALL(pm64SetAnim, BTL_UNIT_SELF, 14, -1)
    CALL(evt_btl_camera_set_zoom, 0, 300)
    CALL(evt_btl_camera_shake_h, 0, 4, 0, 20, 13)
    CALL(btlevtcmd_snd_se, BTL_UNIT_SELF, STRING("SOUND_BOW_BOO|SFX_ITEM_HORROR1"), EVT_NULLPTR, 0, EVT_NULLPTR)
    BEGIN_SIBLING_EVENT
        BOW_FADE(BTL_UNIT_SELF, 250, -5, 30)
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        CALL(bowLoom, LW(7))
    END_SIBLING_EVENT
    WAIT_FRAMES(10)
    CALL(pm64Fx, 20, BTL_UNIT_SELF, 32)
    WAIT_FRAMES(30)
    /* it frightens one after the other */
    SET_VALUE(LW(10), 0)
    LABEL(1)
        CALL(btlevtcmd_PreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
        IF_INT_EQUAL(LW(5), 1)
            IF_INT_GREATER_OR_EQUAL(LW(7), 100)
                CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT | DAMAGE_FLAG_AC_SUCCESS, LW(5))
                SET_VALUE(LW(10), 1)
            ELSE
                CALL(btlevtcmd_CheckDamage, BTL_UNIT_SELF, LW(3), LW(4), LW(12), DAMAGE_FLAG_LAST_HIT, LW(5))
            END_IF
        ELSE
            PM64_AVOID
        END_IF
        WAIT_FRAMES(10)
        CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
        IF_INT_NOT_EQUAL(LW(3), -1)
            GOTO(1)
        END_IF
    IF_INT_EQUAL(LW(10), 1)
        CALL(btlevtcmd_GetResultPrizeLv, BTL_UNIT_NONE, 0, LW(9))
        IF_INT_NOT_EQUAL(LW(9), -1)
            CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
            ADD(LW(1), 30)
            CALL(btlevtcmd_ACSuccessEffect, LW(9), LW(0), LW(1), LW(2))
            CALL(btlevtcmd_AudienceDeclareACResult, LW(12), LW(9))
        END_IF
    ELSE
        BOW_NOT_WELL
    END_IF
    PM64_CAM_STAGE
    PM64_STYLISH_ARM(20, 12)
    WAIT_FRAMES(60)
    PM64_STYLISH_GET
    /* she is herself again and goes home */
    BEGIN_SIBLING_EVENT
        BOW_FADE(BTL_UNIT_SELF, 110, 5, 30)
    END_SIBLING_EVENT
    BEGIN_SIBLING_EVENT
        CALL(bowShrink, LW(7))
    END_SIBLING_EVENT
    WAIT_FRAMES(10)
    CALL(pm64SetAnim, BTL_UNIT_SELF, 3, -1)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(pm64Fly, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 30, 0, 1)
    BOW_STAR_POWER
    PM64_END
EVT_END()
