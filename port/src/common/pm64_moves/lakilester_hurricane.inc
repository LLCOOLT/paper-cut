/* Lakilester's hurricane: he blows out and breathes in by turns, clouds race across the stage and the enemies that a gale
 * can carry off spin faster and faster. Only the show: the script around it reads the buttons and decides who is blown away. */

#define HURRICANE_FRAMES PM64_FRAMES(165)
#define HURRICANE_HIDDEN_Y (-1000.0f) /* below the stage, where the breath waits while he breathes in */

static struct {
    EffectEntry* breath;    /* the cloud stream from his mouth; NULL: none */
    void* breathWork;       /* its work, by which it is known to be ours still */
    s32 frame;              /* frames shown so far */
    f32 spin;               /* degrees the enemies have been turned, to be taken back at the end */
} sHurricane PORT_STATE_DATA;

/* A value that holds from this slow frame on, until the next line. */
typedef struct HurricaneStep {
    u8 from;
    u8 value;
} HurricaneStep;

/* How hard it blows, 0 to 7. */
static const HurricaneStep sHurricaneStrength[] = {
    {0, 0},   {1, 1},   {2, 2},   {3, 3},   {4, 4},   {5, 5},   {6, 1},   {29, 2},  {31, 3},  {32, 4},  {34, 5},
    {35, 6},  {36, 7},  {38, 2},  {57, 3},  {59, 4},  {61, 5},  {62, 6},  {63, 7},  {67, 4},  {83, 2},  {84, 3},
    {86, 4},  {89, 5},  {90, 6},  {92, 7},  {98, 5},  {114, 3}, {116, 4}, {119, 5}, {121, 6}, {123, 7}, {129, 4},
    {130, 2}, {131, 1}, {132, 6}, {146, 4}, {149, 5}, {152, 6}, {153, 7}, {161, 6},
};

/* How big the breath has grown, in 50ths on top of its first size. It grows only while he blows out. */
static const HurricaneStep sHurricaneGrowth[] = {
    {0, 0},   {3, 1},   {4, 2},   {5, 3},
    {28, 4},  {30, 5},  {31, 6},  {32, 7},  {33, 8},  {34, 10}, {35, 11}, {36, 13}, {37, 15},
    {55, 16}, {57, 17}, {58, 18}, {59, 19}, {60, 20}, {61, 22}, {62, 23}, {63, 25}, {64, 27}, {65, 29}, {66, 31},
    {84, 32}, {85, 33}, {86, 34}, {87, 35}, {88, 36}, {89, 38}, {90, 39}, {91, 41}, {92, 43}, {93, 45}, {94, 47},
    {95, 49}, {96, 50}, {97, 52},
    {114, 53}, {115, 54}, {116, 55}, {117, 56}, {118, 58}, {119, 59}, {120, 60}, {121, 62}, {122, 64}, {123, 65},
    {124, 67}, {125, 69}, {126, 71}, {127, 73}, {128, 75}, {129, 76}, {130, 77},
    {146, 78}, {147, 79}, {148, 80}, {149, 82}, {150, 83}, {151, 85}, {152, 86}, {153, 88}, {154, 90}, {155, 92},
    {156, 94}, {157, 95}, {158, 97}, {159, 99}, {160, 100},
};

/* The frames on which he starts to blow out and to breathe in. */
static const struct {
    s16 out, in;
} sHurricaneBreaths[] = {{3, 15}, {57, 79}, {111, 137}, {167, 199}, {229, 267}, {293, 325}};

#define HURRICANE_COUNT(table) ((s32)(sizeof(table) / sizeof((table)[0])))

/* The table's value on a slow frame. */
static s32 hurricaneValue(const HurricaneStep* steps, s32 count, s32 slowFrame) {
    s32 value = 0;
    s32 i;

    for (i = 0; i < count && steps[i].from <= slowFrame; i++) {
        value = steps[i].value;
    }
    return value;
}

/* The breath, or NULL if the game has given its place to another effect. */
static EffKumokumoN64Particle* hurricaneBreath(void) {
    if (sHurricane.breath == NULL || !effStillOurs(sHurricane.breath, sHurricane.breathWork, "KumokumoN64")) {
        return NULL;
    }
    return sHurricane.breathWork;
}

static void hurricaneEndBreath(void) {
    if (hurricaneBreath() != NULL) {
        effSoftDelete(sHurricane.breath);
    }
    sHurricane.breath = NULL;
    sHurricane.breathWork = NULL;
}

static void hurricaneStartBreath(const BattleUnit* unit) {
    EffKumokumoN64Particle* breath;

    sHurricane.breath = effKumokumoN64Entry(0, 0, unit->position.x, HURRICANE_HIDDEN_Y, unit->position.z + 5.0f,
                                            unit->faceDirection < 0 ? 180.0f : 0.0f, -2.0f, 1.0f);
    sHurricane.breathWork = sHurricane.breath != NULL ? sHurricane.breath->userdata : NULL;
    breath = hurricaneBreath();
    if (breath != NULL) {
        breath->r1 = 20, breath->g1 = 80, breath->b1 = 255;
        breath->r2 = 200, breath->g2 = 240, breath->b2 = 240;
    }
}

/* Two clouds race past from behind him, one in front of the fighters and one behind them. */
static void hurricaneClouds(f32 facing, s32 strength) {
    s32 i;

    for (i = 0; i < 2; i++) {
        const BOOL front = i == 0;
        const f32 z = front ? 50.0f : -50.0f;
        const f32 y = (f32)(176 - irand(100));
        const f32 endY = y - 100.0f - (f32)irand(100);
        const f32 gust = (f32)irand(1000) / 300.0f;
        const f32 speed = (front ? 5.75f + (f32)strength : 2.75f + (f32)(strength / 2)) + gust;
        const f32 scale = front ? 0.5f + (f32)irand(1000) / 3000.0f : 0.1f + (f32)irand(1000) / 4000.0f;

        effKumokumoChipN64Entry(1, -220.0f * facing, y, z, 220.0f * facing, endY, z, PM64_PER_FRAME(speed), scale);
    }
}

/* Can a gale carry this one off at all? */
static BOOL hurricaneMoves(const BattleUnit* unit) {
    return unit != NULL && unit->kindParams != NULL && unit->kindParams->statusVulnerability != NULL &&
           unit->kindParams->statusVulnerability->galeForce > 0;
}

/* Turns every enemy that the gale gets hold of. */
static void hurricaneSpin(f32 degrees) {
    s32 i;

    for (i = 0; i < _battleWorkPointer->weaponTargets.numTargets; i++) {
        const s32 index = _battleWorkPointer->weaponTargets.targetIndices[i];
        BattleUnit* enemy = BattleGetUnitPtr(_battleWorkPointer, _battleWorkPointer->weaponTargets.targets[index].unitIdx);

        if (hurricaneMoves(enemy)) {
            BtlUnit_AddRotate(enemy, 0.0f, degrees, 0.0f);
        }
    }
}

/* (unit): the whole show, always at its full length. */
static USER_FUNC(lakilesterHurricane) {
    const BattleUnit* unit = evtUnit(event, event->args[0]);
    EffKumokumoN64Particle* breath;
    BOOL blowsOut = 0;
    s32 frame, slowFrame, strength, slot, i;
    f32 facing, degrees;

    if (unit == NULL) {
        hurricaneEndBreath();
        return EVT_RETURN_DONE;
    }
    if (isFirstCall) {
        hurricaneEndBreath(); /* of a hurricane that was broken off */
        hurricaneStartBreath(unit);
        sHurricane.frame = 0;
        sHurricane.spin = 0.0f;
    }
    if (sHurricane.frame >= HURRICANE_FRAMES) {
        hurricaneEndBreath();
        hurricaneSpin(-sHurricane.spin); /* everybody stands as before */
        return EVT_RETURN_DONE;
    }

    slowFrame = sHurricane.frame / 2;
    frame = ++sHurricane.frame;
    facing = unit->faceDirection < 0 ? -1.0f : 1.0f;
    strength = hurricaneValue(sHurricaneStrength, HURRICANE_COUNT(sHurricaneStrength), slowFrame);

    for (i = 0; i < HURRICANE_COUNT(sHurricaneBreaths) && sHurricaneBreaths[i].out <= frame; i++) {
        blowsOut = frame < sHurricaneBreaths[i].in;
        if (frame == sHurricaneBreaths[i].out) {
            psndSFXOn("SOUND_LAKI_BREATH_OUT|SFX_BTL_CLAUD_BREATH1");
        } else if (frame == sHurricaneBreaths[i].in) {
            psndSFXOn("SOUND_LAKI_BREATH_IN|SFX_BTL_CLAUD_BREATH1");
        }
    }

    /* his cheeks: puffed up or blowing */
    slot = lakiSlot(unit);
    if (slot >= 0 && frame >= sHurricaneBreaths[0].out) {
        sForced[slot].anim = blowsOut ? 23 : 22;
    }

    breath = hurricaneBreath();
    if (breath != NULL) {
        breath->x = unit->position.x + 12.0f * facing;
        breath->y = blowsOut ? unit->position.y + 15.0f : HURRICANE_HIDDEN_Y;
        breath->z = unit->position.z + 5.0f;
        breath->scale =
            1.0f + (f32)hurricaneValue(sHurricaneGrowth, HURRICANE_COUNT(sHurricaneGrowth), slowFrame) / 50.0f;
    }

    /* the harder it blows, the more clouds */
    if (frame % 2 == 0 && slowFrame % (7 - strength / 2) == 0) {
        hurricaneClouds(facing, strength);
    }

    degrees = 6.5f + 2.0f * (f32)strength;
    hurricaneSpin(degrees);
    sHurricane.spin += degrees;
    return EVT_RETURN_BLOCK;
}

#undef HURRICANE_FRAMES
#undef HURRICANE_HIDDEN_Y
#undef HURRICANE_COUNT
