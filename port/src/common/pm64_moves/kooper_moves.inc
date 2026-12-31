/* Kooper's four moves. In all of them he runs up to a spot before Mario, goes into his shell and spins it up while the player
 * works the command; then the shell shoots off, at one enemy (Shell Toss) or past all of them on the ground. */

/* His picture rows. */
#define KOOPER_RUN 6
#define KOOPER_LIES_STILL 9
#define KOOPER_SPINS 10 /* 11, 12: faster */
#define KOOPER_SPINS_FASTEST 13
#define KOOPER_INTO_SHELL 14
#define KOOPER_OUT_OF_SHELL 15

/* The effects around the shell, for pm64Fx. */
#define KOOPER_SMOKE 3
#define KOOPER_WHIRLWIND 9
#define KOOPER_FLAME 10

/* Dizzy Shell: do the enemies it has passed spin round still? */
static struct {
    BOOL enemiesWhirl;
} sKooperDizzy PORT_STATE_DATA;

/* (0 or 1): the enemies the shell passes from now on whirl; 0: all stand still again. */
static USER_FUNC(kooperSetWhirl) {
    (void)isFirstCall;
    sKooperDizzy.enemiesWhirl = evtGetValue(event, event->args[0]) != 0;
    return EVT_RETURN_DONE;
}

/* (enemy): it spins round on the spot until kooperSetWhirl(0): 33 degrees in two frames. */
static USER_FUNC(kooperWhirl) {
    BattleUnit* enemy = evtUnit(event, event->args[0]);

    if (enemy == NULL) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (!sKooperDizzy.enemiesWhirl) {
        enemy->rotation.y = 0.0f;
        return EVT_RETURN_DONE;
    }
    event->userdata[0]++;
    enemy->rotation.y = (f32)((s32)event->userdata[0] * 33 / 2 % 360);
    return EVT_RETURN_BLOCK;
}

/* (meter, the fill at which it gets faster, out: row): how fast the shell spins, a row faster for every 20 from there. */
static USER_FUNC(kooperSpinRow) {
    const s32 above = (s32)evtGetValue(event, event->args[0]) - (s32)evtGetValue(event, event->args[1]);
    s32 row = above < 0 ? KOOPER_SPINS : KOOPER_SPINS + 1 + above / 20;

    (void)isFirstCall;
    if (row > KOOPER_SPINS_FASTEST) {
        row = KOOPER_SPINS_FASTEST;
    }
    evtSetValue(event, event->args[2], row);
    return EVT_RETURN_DONE;
}

/* (enemy, part, x where the shell's run ends, in and out: has it ended?): waits until the shell is level with the enemy.
 * Those that stand further away than it runs are reached as it gets to the end, whatever it does after that. */
static USER_FUNC(kooperReach) {
    const BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    BattleUnit* enemy = evtUnit(event, event->args[0]);
    BattleUnitPart* part;
    f32 facing, x, y, z;

    (void)isFirstCall;
    if (unit == NULL || enemy == NULL || evtGetValue(event, event->args[3]) != 0) {
        return EVT_RETURN_DONE;
    }
    facing = unit->faceDirection < 0 ? -1.0f : 1.0f;
    if ((unit->position.x - (f32)evtGetValue(event, event->args[2])) * facing > -0.01f) {
        evtSetValue(event, event->args[3], 1);
        return EVT_RETURN_DONE;
    }
    part = BattleGetUnitPartsPtr(BattleTransID(event, (s32)evtGetValue(event, event->args[0])),
                                 (s32)evtGetValue(event, event->args[1]));
    if (part == NULL) {
        return EVT_RETURN_DONE;
    }
    BtlUnit_GetHitPos(enemy, part, &x, &y, &z);
    return (unit->position.x - x) * facing >= 0.0f ? EVT_RETURN_DONE : EVT_RETURN_BLOCK;
}

/* (speed): it missed and slides on straight ahead, slower and slower, until it lies. */
static USER_FUNC(kooperSlide) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    f32 step = (f32)evtGetValue(event, event->args[0]);
    s32 i;

    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    for (i = 0; i < (s32)event->userdata[0]; i++) {
        step /= 1.2247f;
    }
    event->userdata[0]++;
    BtlUnit_SetPos(unit, unit->position.x + (unit->faceDirection < 0 ? -step : step), unit->position.y, unit->position.z);
    return step / 1.2247f < 0.5f ? EVT_RETURN_DONE : EVT_RETURN_BLOCK;
}

/* (degrees, step): he tips over in the picture by so much a frame, until he leans that far. */
static USER_FUNC(kooperTipTo) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    const f32 lean = (f32)evtGetValue(event, event->args[0]);
    const f32 step = (f32)evtGetValue(event, event->args[1]);
    f32 z;

    (void)isFirstCall;
    if (unit == NULL) {
        return EVT_RETURN_DONE;
    }
    z = unit->rotation.z > 180.0f ? unit->rotation.z - 360.0f : unit->rotation.z; /* (kept as 0 to 360) */
    z = fabsf(lean - z) <= step ? lean : z < lean ? z + step : z - step;
    BtlUnit_SetRotate(unit, unit->rotation.x, unit->rotation.y, z);
    return z == lean ? EVT_RETURN_DONE : EVT_RETURN_BLOCK;
}

/* What the variables hold in these scripts, beside those of the shared blocks:
 * LW(7) the shell's sound, LW(8) its speed, LW(9) how the command went, LW(13) what runs beside and is ended by
 * hand, LW(14) where its run ends. */

/* The camera on him, he runs up to a spot before Mario and goes into his shell. If he stands further ahead already, he does
 * it where he is. */
static EVT_BEGIN(sKooperIntoShellEvt)
    PM64_CAM_SELF
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(6), LW(1), LW(2))
    CALL(btlevtcmd_GetPos, BTL_UNIT_MARIO, LW(0), EVT_NULLPTR, EVT_NULLPTR)
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 30)
    CALL(btlevtcmd_GetFaceDirection, BTL_UNIT_SELF, LW(8))
    SET_VALUE(LW(7), LW(0))
    SUBTRACT(LW(7), LW(6))
    MULTIPLY(LW(7), LW(8))
    IF_INT_LESS(LW(7), 0)
        SET_VALUE(LW(0), LW(6))
    END_IF
    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_RUN, -1)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, PM64_SPEED(4.0f))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)
    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_INTO_SHELL, -1)
    RETURN
EVT_END()

/* The shell begins to spin, 30 frames after he went in, and the command begins. */
#define KOOPER_START_COMMAND(sound)                                       \
    WAIT_FRAMES(30)                                                       \
    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_SPINS, -1)                    \
    CALL(btlevtcmd_StartAC, 1)                                            \
    CALL(evt_snd_sfxon, STRING(sound), LW(7))

/* The command is over, and with it the whirring and what was shown beside it. */
#define KOOPER_WAIT_FOR_COMMAND                                           \
    CALL(btlevtcmd_ResultAC)                                              \
    DELETE_EVENT(LW(13))                                                  \
    CALL(evt_snd_sfxoff, LW(7))

#define KOOPER_PUFF CALL(pm64Fx, KOOPER_SMOKE, BTL_UNIT_SELF, 4)

/* Beside the command that has the stick held to the left: the longer it is held, the faster the shell spins. */
#define KOOPER_SPIN_UP_BY_STICK                                           \
    BEGIN_SIBLING_EVENT_GET_ID(LW(13))                                    \
        SET_VALUE(LW(1), 0)                                               \
        LABEL(20)                                                         \
        CALL(btlevtcmd_AcGetOutputParam, 0, LW(0))                        \
        IF_INT_NOT_EQUAL(LW(0), 0)                                        \
            SWITCH(LW(1))                                                 \
                CASE_EQUAL(40)                                            \
                    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_SPINS + 1, -1) \
                    KOOPER_PUFF                                           \
                CASE_EQUAL(60)                                            \
                    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_SPINS + 2, -1) \
                    KOOPER_PUFF                                           \
                CASE_EQUAL(80)                                            \
                    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_SPINS_FASTEST, -1) \
                    KOOPER_PUFF                                           \
                CASE_EQUAL(100)                                           \
                    KOOPER_PUFF                                           \
            END_SWITCH                                                    \
            ADD(LW(1), 1)                                                 \
        END_IF                                                            \
        WAIT_FRAMES(1)                                                    \
        GOTO(20)                                                          \
    END_SIBLING_EVENT

/* One frame of the same beside a command with a meter: the fuller, the faster. LW(1): frames so far, LW(2): the row shown.
 * A row is set only when it changes, so that the shell doesn't start its turn over and over. */
#define KOOPER_SPIN_BY_METER(fasterFrom)                                  \
    CALL(btlevtcmd_AcGetOutputParam, 1, LW(0))                            \
    CALL(kooperSpinRow, LW(0), fasterFrom, LW(6))                         \
    IF_INT_NOT_EQUAL(LW(6), LW(2))                                        \
        SET_VALUE(LW(2), LW(6))                                           \
        CALL(pm64SetAnim, BTL_UNIT_SELF, LW(2), -1)                       \
    END_IF                                                                \
    SWITCH(LW(1))                                                         \
        CASE_EQUAL(30)                                                    \
            KOOPER_PUFF                                                   \
        CASE_EQUAL(70)                                                    \
            KOOPER_PUFF                                                   \
        CASE_EQUAL(110)                                                   \
            KOOPER_PUFF                                                   \
        CASE_EQUAL(130)                                                   \
            KOOPER_PUFF                                                   \
    END_SWITCH

/* What the shell leaves behind it, every few frames until LW(13) is ended. */
#define KOOPER_TRAIL(effect, up, frames)                                  \
    BEGIN_SIBLING_EVENT_GET_ID(LW(13))                                    \
        LABEL(21)                                                         \
        CALL(pm64Fx, effect, BTL_UNIT_SELF, up)                           \
        WAIT_FRAMES(frames)                                               \
        GOTO(21)                                                          \
    END_SIBLING_EVENT

#define KOOPER_STAR_POWER                                                 \
    CALL(evt_audience_ap_recovery)                                        \
    CALL(btlevtcmd_InviteApInfoReport)

/* The enemies in the shell's way, one after the other as it gets to them. LW(14): where its run ends; LW(9) 1: they whirl. */
static EVT_BEGIN(sKooperPassEnemiesEvt)
    SET_VALUE(LW(15), 0)
    SET_VALUE(LW(13), 0)
    LABEL(1)
    CALL(kooperReach, LW(3), LW(4), LW(14), LW(13))
    IF_INT_EQUAL(LW(9), 1)
        BEGIN_INLINE_EVENT
            CALL(kooperWhirl, LW(3))
        END_INLINE_EVENT
    END_IF
    CALL_CHILD(sHitEvt)
    CALL(btlevtcmd_GetSelectNextEnemy, LW(3), LW(4))
    IF_INT_NOT_EQUAL(LW(3), -1)
        GOTO(1)
    END_IF
    IF_INT_EQUAL(LW(15), 0)
        CALL(btlevtcmd_AudienceDeclareACResult, LW(12), -1)
    END_IF
    KOOPER_STAR_POWER
    RETURN
EVT_END()

/* The shell shoots straight ahead, past every enemy, at the speed LW(8). It goes on a frame after it has got there. */
#define KOOPER_SHOOT_AHEAD(distance, whirl, effect, up, frames)           \
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(14), LW(1), LW(2))           \
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(14), distance)     \
    KOOPER_TRAIL(effect, up, frames)                                      \
    BEGIN_SIBLING_EVENT                                                   \
        SET_VALUE(LW(9), whirl)                                           \
        CALL_CHILD(sKooperPassEnemiesEvt)                                 \
    END_SIBLING_EVENT                                                     \
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, LW(8))                    \
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(14), LW(1), LW(2), 0, -1, 0) \
    DELETE_EVENT(LW(13))

/* How the command with the stick went decides how fast the shell shoots off. */
#define KOOPER_SPEED_BY_STICK                                             \
    CALL(btlevtcmd_GetResultAC, LW(0))                                    \
    SET_VALUE(LW(9), 0)                                                   \
    SET_VALUE(LW(8), 5)                                                   \
    SET_VALUE(LW(6), KOOPER_SPINS)                                        \
    IF_BITS_SET(LW(0), 2)                                                 \
        SET_VALUE(LW(9), 1)                                               \
        SET_VALUE(LW(8), 8)                                               \
        SET_VALUE(LW(6), KOOPER_SPINS_FASTEST)                            \
    END_IF                                                                \
    CALL(pm64SetAnim, BTL_UNIT_SELF, LW(6), -1)

/* A jump backwards, the shell still spinning. */
#define KOOPER_JUMP_BACK(distance, frames)                                \
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(0), distance)      \
    CALL(btlevtcmd_JumpPosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), frames, -1)

/* Back from an enemy: the shell bounces to a halt, far (LW(9) 1) or not so far (0), he comes out of it and runs home.
 * The last bounce, on the spot, is the moment for the Stylish. */
static EVT_BEGIN(sKooperWayBackEvt)
    PM64_CAM_STAGE
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, EVT_NULLPTR, LW(1), EVT_NULLPTR)
    CALL(btlevtcmd_GetPos, BTL_UNIT_SELF, LW(0), EVT_NULLPTR, LW(2))
    IF_INT_NOT_EQUAL(LW(9), 0)
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.4f))
        KOOPER_JUMP_BACK(60, 40)
        KOOPER_JUMP_BACK(30, 16)
        KOOPER_JUMP_BACK(20, 12)
    ELSE
        CALL(btlevtcmd_SetFallAccel, BTL_UNIT_SELF, PM64_ACCEL(1.1f))
        KOOPER_JUMP_BACK(30, 20)
        KOOPER_JUMP_BACK(20, 16)
        KOOPER_JUMP_BACK(10, 12)
    END_IF
    PM64_STYLISH_ARM(2, 10)
    KOOPER_JUMP_BACK(0, 8)
    PM64_STYLISH_GET
    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_OUT_OF_SHELL, -1)
    WAIT_FRAMES(8)
    PM64_HOME(KOOPER_RUN, 7.0f)
    RETURN
EVT_END()

/* Shell Toss missed: the shell slides on, stops, tips over and rocks back, and he crawls out. */
static EVT_BEGIN(sKooperTossMissedEvt)
    BEGIN_SIBLING_EVENT
        CALL(kooperSlide, LW(8))
        DELETE_EVENT(LW(13)) /* it lies: no more smoke */
    END_SIBLING_EVENT
    WAIT_FRAMES(8)
    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_LIES_STILL, -1)
    CALL(btlevtcmd_SetRotateOffset, BTL_UNIT_SELF, 8, 0, 0)
    CALL(kooperTipTo, -60, 15)
    WAIT_FRAMES(11)
    CALL(pm64Fx, KOOPER_SMOKE, BTL_UNIT_SELF, 0)
    CALL(kooperTipTo, 0, 6)
    WAIT_FRAMES(1)
    /* a little wobble */
    CALL(btlevtcmd_SetRotateOffset, BTL_UNIT_SELF, 0, 0, 0)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 2)
    WAIT_FRAMES(4)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, -2)
    WAIT_FRAMES(4)
    CALL(btlevtcmd_SetRotate, BTL_UNIT_SELF, 0, 0, 0)
    WAIT_FRAMES(20)
    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_OUT_OF_SHELL, -1)
    WAIT_FRAMES(20)
    KOOPER_STAR_POWER
    PM64_HOME(KOOPER_RUN, 7.0f)
    RETURN
EVT_END()

/* Shell Toss: the shell shoots at one enemy. */
static EVT_BEGIN(sShellTossEvt)
    PM64_BEGIN(PM64_ONE)
    CALL(btlevtcmd_CommandPreCheckDamage, BTL_UNIT_SELF, LW(3), LW(4), DAMAGE_FLAG_LAST_HIT, LW(5))
    PM64_FACE_TARGET
    CALL_CHILD(sKooperIntoShellEvt)
    PM64_AC_HOLD_LEFT
    KOOPER_START_COMMAND("SFX_BTL_NOKO_ATTACK1")
    KOOPER_SPIN_UP_BY_STICK
    KOOPER_WAIT_FOR_COMMAND

    /* it shoots off along the floor */
    PM64_CAM_TARGET
    CALL(evt_snd_sfxon, STRING("SFX_BTL_NOKO_ATTACK2"), 0)
    KOOPER_SPEED_BY_STICK
    CALL(btlevtcmd_GetHitPos, LW(3), LW(4), LW(0), EVT_NULLPTR, LW(2))
    ADD(LW(2), 5)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, EVT_NULLPTR, LW(1), EVT_NULLPTR)
    KOOPER_TRAIL(KOOPER_SMOKE, 4, 6)
    CALL(btlevtcmd_SetMoveSpeed, BTL_UNIT_SELF, LW(8))
    CALL(btlevtcmd_MovePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), 0, -1, 0)

    IF_INT_EQUAL(LW(5), 1)
        DELETE_EVENT(LW(13))
        SET_VALUE(LW(15), 0)
        CALL_CHILD(sHitCheckedEvt)
        PM64_ONE_DONE
        SET_VALUE(LW(9), LW(15)) /* a good hit throws it back further */
        CALL_CHILD(sKooperWayBackEvt)
    ELSE
        PM64_AVOID
        CALL(btlevtcmd_StopAC)
        CALL_CHILD(sKooperTossMissedEvt)
    END_IF
    PM64_END
EVT_END()

/* Power Shell: straight through every enemy on the ground. */
static EVT_BEGIN(sPowerShellEvt)
    PM64_BEGIN(PM64_ALL)
    CALL_CHILD(sKooperIntoShellEvt)
    PM64_AC_HOLD_LEFT
    KOOPER_START_COMMAND("SFX_BTL_NOKO_ATTACK1")
    KOOPER_SPIN_UP_BY_STICK
    KOOPER_WAIT_FOR_COMMAND

    PM64_CAM_STAGE
    CALL(evt_snd_sfxon, STRING("SFX_BTL_NOKO_SHUBIBIN2"), 0)
    KOOPER_SPEED_BY_STICK
    CALL(btlevtcmd_StopAC)
    KOOPER_SHOOT_AHEAD(260, 0, KOOPER_SMOKE, 4, 6)
    WAIT_FRAMES(2)

    /* a fast shell comes to rest sooner here */
    IF_INT_NOT_EQUAL(LW(9), 0)
        SET_VALUE(LW(9), 0)
    ELSE
        SET_VALUE(LW(9), 1)
    END_IF
    CALL_CHILD(sKooperWayBackEvt)
    PM64_END
EVT_END()

/* Dizzy Shell and Fire Shell: the shell has gone out at the far side. It comes in again from behind and slides to a halt
 * ahead of his place. */
static EVT_BEGIN(sKooperRoundTheBackEvt)
    WAIT_FRAMES(40)
    CALL(btlevtcmd_GetHomePos, BTL_UNIT_SELF, LW(0), LW(1), LW(2))
    CALL(btlevtcmd_FaceDirectionAdd, BTL_UNIT_SELF, LW(0), 40)
    SET_VALUE(LW(10), 0)
    CALL(btlevtcmd_FaceDirectionSub, BTL_UNIT_SELF, LW(10), 200)
    CALL(btlevtcmd_SetPos, BTL_UNIT_SELF, LW(10), LW(1), LW(2))
    CALL(btlevtcmd_GetFaceDirection, BTL_UNIT_SELF, LW(11))
    SET_VALUE(LW(6), LW(0))
    SUBTRACT(LW(6), LW(10))
    MULTIPLY(LW(6), LW(11))
    DIVIDE(LW(6), 6) /* 12 in a slow frame */
    CALL(btlevtcmd_DivePosition, BTL_UNIT_SELF, LW(0), LW(1), LW(2), LW(6), 0, 6, 0, -1)
    PM64_STYLISH_ARM(10, 12)
    WAIT_FRAMES(1)
    CALL(kooperSetWhirl, 0) /* the shell has come to rest, and so do the enemies */
    WAIT_FRAMES(31)
    PM64_STYLISH_GET
    CALL(pm64SetAnim, BTL_UNIT_SELF, KOOPER_OUT_OF_SHELL, -1)
    WAIT_FRAMES(30)
    PM64_HOME(KOOPER_RUN, 7.0f)
    RETURN
EVT_END()

/* Dizzy Shell: in a whirlwind past every enemy on the ground; they spin round and may be dizzy after it. */
static EVT_BEGIN(sDizzyShellEvt)
    PM64_BEGIN(PM64_ALL)
    CALL_CHILD(sKooperIntoShellEvt)
    PM64_AC_MASH
    CALL(pm64AcMeter, 72, 850)
    KOOPER_START_COMMAND("SFX_BTL_NOKO_ATTACK1")
    BEGIN_SIBLING_EVENT_GET_ID(LW(13))
        SET_VALUE(LW(1), 0)
        SET_VALUE(LW(2), KOOPER_SPINS)
        LABEL(20)
        KOOPER_SPIN_BY_METER(20)
        SWITCH(LW(1))
            CASE_EQUAL(0)
                CALL(pm64Fx, KOOPER_WHIRLWIND, BTL_UNIT_SELF, 0)
            CASE_EQUAL(109)
                CALL(pm64Fx, KOOPER_WHIRLWIND, BTL_UNIT_SELF, 0)
        END_SWITCH
        ADD(LW(1), 1)
        WAIT_FRAMES(1)
        GOTO(20)
    END_SIBLING_EVENT
    KOOPER_WAIT_FOR_COMMAND

    CALL(btlevtcmd_AcGetOutputParam, 1, LW(9))
    CALL(kooperDizzyWeapon, LW(12), LW(9))
    CALL(btlevtcmd_StopAC)
    PM64_CAM_STAGE
    CALL(evt_snd_sfxon, STRING("SFX_BTL_NOKO_ATTACK2"), 0)
    SWITCH(LW(9))
        CASE_LESS_OR_EQUAL(19)
            SET_VALUE(LW(8), 5)
        CASE_LESS_OR_EQUAL(39)
            SET_VALUE(LW(8), 6)
        CASE_LESS_OR_EQUAL(59)
            SET_VALUE(LW(8), 7)
        CASE_DEFAULT
            SET_VALUE(LW(8), 8)
    END_SWITCH
    CALL(kooperSetWhirl, 1)
    KOOPER_SHOOT_AHEAD(350, 1, KOOPER_SMOKE, 4, 6)
    CALL_CHILD(sKooperRoundTheBackEvt)
    PM64_END
EVT_END()

/* Fire Shell: in flames past every enemy on the ground. */
static EVT_BEGIN(sFireShellEvt)
    PM64_BEGIN(PM64_ALL)
    CALL_CHILD(sKooperIntoShellEvt)
    PM64_AC_MASH_LEFT
    CALL(pm64AcMeter, 72, 950)
    KOOPER_START_COMMAND("SFX_BTL_NOKO_IPPATSU1")
    BEGIN_SIBLING_EVENT_GET_ID(LW(13))
        SET_VALUE(LW(1), 0)
        SET_VALUE(LW(2), KOOPER_SPINS)
        LABEL(20)
        KOOPER_SPIN_BY_METER(40)
        SET_VALUE(LW(0), LW(1))
        MODULO(LW(0), 8)
        IF_INT_EQUAL(LW(0), 0)
            CALL(pm64Fx, KOOPER_FLAME, BTL_UNIT_SELF, 8)
        END_IF
        ADD(LW(1), 1)
        WAIT_FRAMES(1)
        GOTO(20)
    END_SIBLING_EVENT
    KOOPER_WAIT_FOR_COMMAND

    CALL(btlevtcmd_AcGetOutputParam, 1, LW(9))
    CALL(kooperFireDamage, LW(12), LW(9), LW(8))
    CALL(btlevtcmd_StopAC)
    PM64_CAM_STAGE
    CALL(evt_snd_sfxon, STRING("SFX_BTL_NOKO_IPPATSU2"), 0)
    KOOPER_SHOOT_AHEAD(350, 0, KOOPER_FLAME, 6, 4)
    CALL_CHILD(sKooperRoundTheBackEvt)
    PM64_END
EVT_END()

#undef KOOPER_RUN
#undef KOOPER_LIES_STILL
#undef KOOPER_SPINS
#undef KOOPER_SPINS_FASTEST
#undef KOOPER_INTO_SHELL
#undef KOOPER_OUT_OF_SHELL
#undef KOOPER_SMOKE
#undef KOOPER_WHIRLWIND
#undef KOOPER_FLAME
#undef KOOPER_START_COMMAND
#undef KOOPER_WAIT_FOR_COMMAND
#undef KOOPER_PUFF
#undef KOOPER_SPIN_UP_BY_STICK
#undef KOOPER_SPIN_BY_METER
#undef KOOPER_TRAIL
#undef KOOPER_STAR_POWER
#undef KOOPER_SHOOT_AHEAD
#undef KOOPER_SPEED_BY_STICK
#undef KOOPER_JUMP_BACK
