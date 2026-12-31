/* Sushie's Tidal Wave: she shoots about the stage as the wave herself, thrown back at its edges, with a fountain behind her.
 * The script around it does the buttons, the damage and her way home. */

#define WAVE_SPEED 16.0f
#define WAVE_START_HEADING 225.0f   /* down and back, as the script has her pointing */
#define WAVE_SIDE 160.0f            /* the stage's edges */
#define WAVE_TOP 130.0f
#define WAVE_RIPPLE_FRAME 41
#define WAVE_LAST_TURN_FRAME 181    /* later the next edge is her way out */
#define WAVE_WAY_OUT 10             /* frames she goes on past it */
#define WAVE_RADIANS(angle) ((angle) * (3.14159265f / 180.0f))

static struct {
    s32 frame;
    s32 wayOut;                 /* frames left past the last edge; 0: still on the stage */
    f32 heading;                /* degrees, seen in her own direction: 0 ahead, 90 up, 180 back, 270 down */
    f32 bend;                   /* what the heading grows by on each frame */
    BOOL soundIn;               /* the next turn's sound is "in", not "out" */
    EffectEntry* fountain;      /* NULL: none */
    void* fountainWork;         /* its work and type, by which it is known to be hers still */
    const char* fountainType;
} sTidalWave PORT_STATE_DATA;

/* The fountain, or NULL if it is gone or its place was given to another effect. */
static EffOpukuJetwN64Work* waveFountain(void) {
    if (sTidalWave.fountain != NULL &&
        !effStillOurs(sTidalWave.fountain, sTidalWave.fountainWork, sTidalWave.fountainType)) {
        sTidalWave.fountain = NULL;
    }
    return sTidalWave.fountain != NULL ? sTidalWave.fountainWork : NULL;
}

static void waveEndFountain(void) {
    if (waveFountain() != NULL) {
        effSoftDelete(sTidalWave.fountain);
    }
    sTidalWave.fountain = NULL;
}

static void waveStart(const BattleUnit* unit) {
    waveEndFountain(); /* of a wave that was cut short */
    sTidalWave.frame = 0;
    sTidalWave.wayOut = 0;
    sTidalWave.heading = WAVE_START_HEADING;
    sTidalWave.bend = 0.0f;
    sTidalWave.soundIn = 0;
    sTidalWave.fountain =
        effOpukuJetwN64Entry(1, 0, unit->position.x, unit->position.y, unit->position.z, 1.0f);
    if (sTidalWave.fountain != NULL) {
        sTidalWave.fountainWork = sTidalWave.fountain->userdata;
        sTidalWave.fountainType = sTidalWave.fountain->type;
    }
}

/* She is thrown back from an edge, on a way that bends a little, or not. */
static void waveTurn(f32 heading) {
    sTidalWave.heading = heading;
    sTidalWave.bend = (f32)(irand(5) - 2) / 4.0f;
}

/* She leaps out of the water and back into it, by turns. */
static void waveLeapSound(void) {
    psndSFXOn(sTidalWave.soundIn ? "SOUND_SUSHIE_LEAP_IN|SFX_PARTY_BATTLE_JUMP1"
                                 : "SOUND_SUSHIE_LEAP_OUT|" PM64_WATER_SFX);
    sTidalWave.soundIn = !sTidalWave.soundIn;
}

/* What the stage's edges do to her at this place: she turns, or late in the wave she is on her way out. */
static void waveEdges(f32 x, f32 y, f32 facing) {
    const f32 ahead = x * facing;
    const f32 stepAhead = cosf(WAVE_RADIANS(sTidalWave.heading));
    const f32 stepUp = sinf(WAVE_RADIANS(sTidalWave.heading));
    const BOOL leavesSide = (ahead > WAVE_SIDE && stepAhead > 0.0f) || (ahead < -WAVE_SIDE && stepAhead < 0.0f);
    const BOOL leavesFloorOrTop = (y > WAVE_TOP && stepUp > 0.0f) || (y < 0.0f && stepUp < 0.0f);

    if (sTidalWave.frame > WAVE_LAST_TURN_FRAME) {
        if (leavesSide || leavesFloorOrTop) {
            sTidalWave.wayOut = WAVE_WAY_OUT;
        }
        return;
    }
    if (leavesSide) {
        waveTurn(180.0f - sTidalWave.heading);
    }
    if (leavesFloorOrTop) {
        waveTurn(-sTidalWave.heading);
    }
    /* Heard on every frame outside, also when she needs a second one to come back in. The side behind her is silent. */
    if (ahead > WAVE_SIDE) {
        waveLeapSound();
    }
    if (y > WAVE_TOP || y < 0.0f) {
        waveLeapSound();
    }
}

/* (): the whole wave. */
static USER_FUNC(sushieTidalWave) {
    BattleUnit* unit = evtUnit(event, BTL_UNIT_SELF);
    EffOpukuJetwN64Work* fountain;
    f32 facing, x, y, z, behind;

    if (unit == NULL) {
        waveEndFountain();
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        waveStart(unit);
    }
    sTidalWave.frame++;
    facing = unit->faceDirection < 0 ? -1.0f : 1.0f;

    x = unit->position.x + WAVE_SPEED * cosf(WAVE_RADIANS(sTidalWave.heading)) * facing;
    y = unit->position.y + WAVE_SPEED * sinf(WAVE_RADIANS(sTidalWave.heading));
    z = unit->position.z;
    BtlUnit_SetPos(unit, x, y, z);

    if (sTidalWave.wayOut > 0) {
        if (--sTidalWave.wayOut == 0) {
            waveEndFountain();
            BtlUnit_SetRotate(unit, unit->rotation.x, unit->rotation.y, 0.0f);
            return EVT_RETURN_DONE;
        }
        behind = 0.0f; /* the fountain is at her own place now */
    } else {
        waveEdges(x, y, facing);
        if (sTidalWave.wayOut == 0) {
            const f32 size = unit->scale.x > 1.03f ? unit->scale.x - 0.03f : 1.0f; /* the water in her runs out */

            sTidalWave.heading = fmodf(sTidalWave.heading + sTidalWave.bend + 360.0f, 360.0f);
            BtlUnit_SetScale(unit, size, size, size);
        }
        BtlUnit_SetRotate(unit, unit->rotation.x, unit->rotation.y,
                          (sTidalWave.heading - WAVE_START_HEADING) * facing);
        behind = 15.0f * unit->scale.x;
    }

    fountain = waveFountain();
    if (fountain != NULL) {
        const f32 turn = sTidalWave.heading + 90.0f;

        fountain->position.x = x - behind * cosf(WAVE_RADIANS(sTidalWave.heading)) * facing;
        fountain->position.y = y - behind * sinf(WAVE_RADIANS(sTidalWave.heading));
        fountain->position.z = behind > 0.0f ? z + 5.0f : z;
        fountain->rotZ = facing < 0.0f ? 360.0f - turn : turn;
        fountain->scaleX = unit->scale.x;
        fountain->scaleY = unit->scale.x;
    }

    if (sTidalWave.frame % 2 == 1) {
        effSplashEntry(1, x, y, z + 5.0f, 1.0f);
    }
    if (sTidalWave.frame == WAVE_RIPPLE_FRAME) { /* the whole screen ripples */
        effOpukuJetwrainN64Entry(0, -50.0f * facing, 20.0f, 0.0f, 1.0f, 240);
        psndSFXOn("SOUND_SUSHIE_WAVE|" PM64_WATER_SFX);
    }
    return EVT_RETURN_BLOCK;
}

#undef WAVE_SPEED
#undef WAVE_START_HEADING
#undef WAVE_SIDE
#undef WAVE_TOP
#undef WAVE_RIPPLE_FRAME
#undef WAVE_LAST_TURN_FRAME
#undef WAVE_WAY_OUT
#undef WAVE_RADIANS
