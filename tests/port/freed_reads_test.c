/* Data an effect, a partner or a table no longer has (or never had) isn't used: the game's own functions, each played alone
 * (tests/port/freed_reads_check.py builds one program for each source file, SRC, with everything it doesn't need answering
 * 0). Freed blocks are kept, filled with 0xEE: a value read from one or a byte written into one shows; the bytes around a
 * block are 0x05. A read past a table stops the program (the check builds with -fsanitize-trap=bounds). */
#include SRC
#include "memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sBad;
#define CHECK(ok, ...)           \
    do {                         \
        if (!(ok)) {             \
            printf(__VA_ARGS__); \
            printf("\n");        \
            sBad++;              \
        }                        \
    } while (0)

#define AROUND 64
static struct {
    u8* p;
    u32 size;
    int freed;
} sBlock[256];
static int sBlocks;

static void* blockNew(u32 size) {
    u8* p = malloc(size + 2 * AROUND);
    memset(p, 5, size + 2 * AROUND);
    memset(p + AROUND, 0, size);
    sBlock[sBlocks].p = p + AROUND;
    sBlock[sBlocks].freed = 0;
    sBlock[sBlocks++].size = size;
    return p + AROUND;
}

static void blockFree(void* p) {
    int i;
    for (i = 0; i < sBlocks; i++) {
        if (sBlock[i].p == p) {
            sBlock[i].freed = 1;
            memset(p, 0xEE, sBlock[i].size);
        }
    }
}

static int freedUntouched(void) {
    int i;
    u32 k;
    for (i = 0; i < sBlocks; i++) {
        for (k = 0; sBlock[i].freed && k < sBlock[i].size; k++) {
            if (sBlock[i].p[k] != 0xEE) {
                return 0;
            }
        }
    }
    return 1;
}

#undef _mapAlloc
void* __memAlloc(HEAP_TYPE heap, u32 size) { return blockNew(size); }
void __memFree(HEAP_TYPE heap, void* p) { blockFree(p); }
void* _mapAlloc(void* base, u32 size) { return blockNew(size); }
void* BattleAlloc(u32 size) { return blockNew(size); }

#if defined(CASE_HELD) || defined(CASE_CIRCLE)
#include "driver/effdrv.h"
#include "mario/mariost.h"
static GlobalWork sGlobal;
#undef gp
GlobalWork* gp = &sGlobal;
#endif

#ifdef CASE_HELD
/* A battle script that keeps an effect it made where its unit is: the effect ends first (its entry is free, or another
 * effect's by then) */
static EventEntry sEvent;
static EvtWord sArgs[4];
static BattleUnit sUnit;
static BattleUnitPart sPart;
static EffectEntry* sMade;

EvtWord evtGetValue(EventEntry* event, EvtWord v) { return v; }
BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 id) { return &sUnit; }
BattleUnitPart* BtlUnit_GetPartsPtr(BattleUnit* unit, s32 part) { return &sPart; }
void BtlUnit_GetPos(BattleUnit* unit, f32* x, f32* y, f32* z) { *x = 1.0f, *y = 2.0f, *z = 3.0f; }
void BtlUnit_GetPartsPos(BattleUnitPart* part, f32* x, f32* y, f32* z) { *x = 1.0f, *y = 2.0f, *z = 3.0f; }

static EffectEntry* made(void) {
    sMade = effEntry();
    sMade->userdata = blockNew(256);
    return sMade;
}
#ifdef HAS_FIRE
EffectEntry* effFireEntry(s32 type, s32 life, f32 x, f32 y, f32 z, f32 scale) { return made(); }
#endif
#ifdef HAS_AURA
EffectEntry* effUranokoEntry(s32 type, s32 life, f32 x, f32 y, f32 z) { return made(); }
#endif
#ifdef HAS_FLARE
EffectEntry* effThunderflareN64Entry(s32 type, s32 life, f32 x, f32 y, f32 z, f32 scale) { return made(); }
#endif
#ifdef HAS_CHARGE
EffectEntry* effPokopiPchargeN64Entry(s32 type, s32 life, f32 x, f32 y, f32 z, f32 scale) { return made(); }
#endif

static void held(const char* name, s32 (*func)(EventEntry*, BOOL), int again) {
    EffectEntry* other;
    u8 *was, *now;
    int i, moved = 0;
    memset(&sEvent, 0, sizeof(sEvent));
    sEvent.args = sArgs;
    sUnit.sizeMultiplier = 1.0f;
    sUnit.faceDirection = 1;
    func(&sEvent, TRUE);
    func(&sEvent, FALSE);
    for (i = 0; i < 256; i++) {
        moved |= ((u8*)sMade->userdata)[i];
    }
    CHECK(moved, "%s: the effect isn't moved while it lasts", name);
    effDelete(sMade);
    if (again) {
        other = effEntry();
        CHECK(other == sMade, "%s: (the test: the entry isn't taken again)", name);
        was = blockNew(256);
        now = blockNew(256);
        other->userdata = now;
        func(&sEvent, FALSE);
        func(&sEvent, FALSE);
        CHECK(memcmp(was, now, 256) == 0, "%s: wrote into another effect's data", name);
        effDelete(other);
    } else {
        func(&sEvent, FALSE);
    }
    CHECK(freedUntouched(), "%s: wrote into the ended effect's freed data", name);
    sBlocks = 0;
}
#define HELD(func) (held(#func, func, 0), held(#func, func, 1))

int main(void) {
    effInit();
#ifdef HAS_FIRE
    HELD(eff_fire);
    HELD(eff_all_fire);
#endif
#ifdef HAS_AURA
    HELD(eff_aura);
#endif
#ifdef HAS_STAFF
    HELD(eff_staff);
#endif
#ifdef HAS_STAFF1
    HELD(eff_staff1);
    HELD(eff_staff2);
#endif
    return sBad != 0;
}
#endif

#ifdef CASE_CIRCLE
/* The magic circle draws a Crystal Star that goes while the circle still fades (tik_05's evt_starstone_set) */
#include "eff/eff_starstone.h"
static MapWork sMap;
static CameraEntry sCam;
static int sDrawn;
MapWork* mapGetWork(void) { return &sMap; }
CameraEntry* camGetPtr(CameraId id) { return &sCam; }
extern void portTestStarMain(EffectEntry* effect);

static void drawStar(CameraId camera, EffectEntry* star) {
    const EffStarStoneWork* w = star->userdata;
    sDrawn++;
    CHECK(w->type == 3 && w->position.y == 77.0f && w->spinY == 12.0f, "the circle draws a star from its freed data (type %d)", (int)w->type);
}

int main(void) {
    EffectEntry *circle, *star;
    EffMahojinWork* p;
    EffStarStoneWork* w;
    int i;
    effInit();
    circle = effMahojinEntry(5, 0.0f, 0.0f, 0.0f);
    star = effEntry();
    star->flags |= EFFECT_FLAG_SOFT_DELETE;
    star->callback = portTestStarMain;
    w = star->userdata = blockNew(sizeof(EffStarStoneWork));
    w->type = 3;
    w->position.y = 77.0f;
    w->spinY = 12.0f;
    p = circle->userdata;
    p[4].arg = star;
    p[4].func = drawStar;
    effMahojinDisp(CAMERA_3D, circle);
    CHECK(sDrawn == 1, "the circle doesn't draw its star");
    effSoftDelete(star);
    star->callback(star);
    CHECK(!star->flags, "the star doesn't go");
    for (i = 0; i < 16; i++) {
        effMahojinDisp(CAMERA_3D, circle);
    }
    CHECK(sDrawn == 17, "the circle's star goes before the circle (drawn %d times)", sDrawn);
    CHECK(freedUntouched(), "wrote into the star's freed data");
    return sBad != 0;
}
#endif

#ifdef CASE_PARTNER
/* A partner who goes after this frame's draws were queued */
static MarioWork sMario;
static int sDrawn, sGone;
static void drawPartner(CameraId camera, void* param) {
    sDrawn++;
    CHECK(!sGone, "a partner who left is drawn from his freed entry");
}
static s32 killExtra(s32 slot) { portPartyKillExtraAt(slot); return 0; }
static void leaves(MarioWork* player, s32 slot, s32 (*kill)(s32)) {
    PartyEntry* party = __memAlloc(HEAP_DEFAULT, sizeof(PartyEntry));
    party->playerPtr = player;
    party->currentMemberId = 1;
    party->paperAnimGroup = -1;
    partyPtrTbl[slot] = party;
    sGone = sDrawn = 0;
    dispEntry(CAMERA_3D, 0.0f, 1, drawPartner, party);
    dispEntry(CAMERA_3D, 5.0f, 1, drawPartner, &sMario);
    if (kill != NULL) {
        kill(slot);
        sGone = partyPtrTbl[slot] == NULL;
        CHECK(sGone, "the partner doesn't leave");
        sGone = 0; /* (the other draw may) */
    }
    dispSort();
    dispDraw(CAMERA_3D);
    CHECK(sDrawn == (kill != NULL ? 1 : 2), "%d of the 2 queued draws are drawn%s", sDrawn, kill != NULL ? ", the partner gone" : "");
    dispReInit();
}

int main(void) {
    dispInit();
    leaves(NULL, 0, NULL);
    leaves(NULL, 0, partyKill);
    leaves(NULL, 0, partyKill2);
    leaves(&sMario, 0, partyKill);
    leaves(&sMario, 0, partyKill2);
    leaves(&sMario, PORT_PARTY_SLOT_COMPANION, killExtra);
    return sBad != 0;
}
#endif

#ifdef CASE_LUIGI
/* Luigi (Brothers mode) the same: a file loaded, or the mode turned off, after this frame's draws were queued */
#include "driver/dispdrv.h"
PartyEntry* partyPtrTbl[PORT_PARTY_SLOTS];
static int sDrawn;
static void drawLuigi(CameraId camera, void* param) {
    sDrawn++;
    CHECK(*(u8*)param != 0xEE, "Luigi is drawn from his freed entry");
}

int main(void) {
    static PartyEntry other;
    int i;
    dispInit();
    for (i = 0; i < 2; i++) {
        PartyEntry* p = partyPtrTbl[LUIGI_SLOT] = __memAlloc(HEAP_DEFAULT, sizeof(PartyEntry));
        p->paperAnimGroup = -1;
        sDrawn = 0;
        dispEntry(CAMERA_3D, 0.0f, 1, drawLuigi, p);
        dispEntry(CAMERA_3D, 5.0f, 1, drawLuigi, &other);
        if (i == 1) {
            portBrothersReset();
            CHECK(partyPtrTbl[LUIGI_SLOT] == NULL, "Luigi doesn't leave");
        }
        dispSort();
        dispDraw(CAMERA_3D);
        CHECK(sDrawn == 2 - i, "%d of the 2 queued draws are drawn%s", sDrawn, i == 1 ? ", Luigi gone" : "");
        dispReInit();
    }
    return sBad != 0;
}
#endif

#ifdef CASE_QUEUED
/* An effect ended after this frame's draws were queued */
#include "driver/effdrv.h"
#include "mario/mariost.h"
static GlobalWork sGlobal;
#undef gp
GlobalWork* gp = &sGlobal;
static int sDrawn;
static void drawEffect(CameraId camera, void* param) {
    sDrawn++;
    CHECK(((EffectEntry*)param)->flags && *(u8*)((EffectEntry*)param)->userdata != 0xEE, "an ended effect is drawn from its freed data");
}

int main(void) {
    EffectEntry *stays, *goes;
    dispInit();
    effInit();
    stays = effEntry();
    stays->userdata = blockNew(16);
    goes = effEntry();
    goes->userdata = blockNew(16);
    dispEntry(CAMERA_3D, 0.0f, 2, drawEffect, stays);
    dispEntry(CAMERA_3D, 5.0f, 2, drawEffect, goes);
    effDelete(goes);
    dispSort();
    dispDraw(CAMERA_3D);
    CHECK(sDrawn == 1, "%d draws, not the one of the effect that stays", sDrawn);
    return sBad != 0;
}
#endif

#ifdef CASE_PUNI
/* A Puni outside the room's grid: what the GameCube has there (the map heap's 32 bytes before the grid). The page before the
 * grid can't be read here: any read there stops the program */
#define PAGES 0x10000
#ifdef _WIN32
void* VirtualAlloc(void* at, size_t size, unsigned long type, unsigned long protect);
static void* afterNoPage(void) {
    u8* p = VirtualAlloc(NULL, 2 * PAGES, 0x2000 /* MEM_RESERVE */, 1 /* PAGE_NOACCESS */);
    return VirtualAlloc(p + PAGES, PAGES, 0x1000 /* MEM_COMMIT */, 4 /* PAGE_READWRITE */);
}
#else
#include <sys/mman.h>
static void* afterNoPage(void) {
    u8* p = mmap(NULL, 2 * PAGES, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    mprotect(p, PAGES, PROT_NONE);
    return p + PAGES;
}
#endif

/* every place in and around a room: block -1 across, down or both */
static void maze(int kind, s32 w, s32 h, void* src) {
    static PuniData puni;
    s32 bx, bz, idx;
    u16 info, want;
    int x, z;
    Punigp->mapKind = kind;
    puniMapInit();
    puniMapDataSet(w, h, src, 50.0f, -1.0f);
    Punimap->data = afterNoPage();
    memcpy(Punimap->data, Punimap->src, w * h * sizeof(u16));
    Punimap->inRange = 1;
    for (x = -475; x < 500; x += 25) {
        for (z = -175; z < 250; z += 20) {
            puniMapPos2Blk(x, z, &bx, &bz);
            idx = bx + bz * w;
            info = puniMapGetInfo(bx, bz);
            want = idx == -12 ? 1 : idx < 0 ? 0xFFFF : Punimap->data[idx] & 0xFF ? Punimap->data[idx] : 0xFFFF;
            CHECK(info == want, "room %d, block %d, %d: %04X, not %04X", kind, (int)bx, (int)bz, info, want);
            if (idx >= 0) {
                continue;
            }
            /* looking for its way from there: back with the others where the entry is the block in use's 1, else on
             * toward the middle */
            memset(&puni, 0, sizeof(puni));
            puni.pos.x = x;
            puni.pos.z = z;
            puni.mode = PUNI_MODE_SEARCH;
            puniModeSearch(&puni);
            CHECK(puni.mode == (idx == -12 ? PUNI_MODE_JOIN : PUNI_MODE_SEARCH), "room %d, a search from block %d, %d: mode %d", kind, (int)bx,
                  (int)bz, (int)puni.mode);
            CHECK(idx == -12 ? puni.vel.x == 0.0f && puni.vel.z == 0.0f
                             : puni.vel.x * x + puni.vel.z * z < 0.0f && fabsf(puni.vel.x * z - puni.vel.z * x) < 0.01f,
                  "room %d, a search from block %d, %d: it doesn't walk to the middle (%g, %g)", kind, (int)bx, (int)bz, puni.vel.x, puni.vel.z);
        }
    }
}

int main(void) {
    static PuniWork work;
    static PuniData puni;
    Punigp = &work;
    maze(1, 13, 5, puniMapdata_MRI_06);
    maze(2, 7, 6, puniMapdata_MRI_09);
    maze(3, 11, 9, puniMapdata_MRI_16);
    /* no target: back to the others */
    puni.massTarget = puni.awayTarget = -1;
    puni.mode = PUNI_MODE_MASS;
    puniModeMass(&puni);
    CHECK(puni.mode == PUNI_MODE_JOIN, "no gather target: mode %d", (int)puni.mode);
    puni.mode = PUNI_MODE_AWAY;
    puniModeAway(&puni);
    CHECK(puni.mode == PUNI_MODE_JOIN, "nothing to flee from: mode %d", (int)puni.mode);
    return sBad != 0;
}
#endif

#ifdef CASE_SMORG
/* Smorg's swarm: each group's own speed */
const s32 g_moamoa_chain_max = 47;
MoaChain g_moamoa_chain_tbl[47];
static AnimationPose sPose;
static AnimationPose* sPosePtr = &sPose;
static Vec sWorld[4];
static Vec* sWorldPtr = sWorld;
static BattleUnitPart sPart;
AnimationPose* animPoseGetAnimPosePtr(s32 poseId) {
    sPose.worldPositions = (void*)&sWorldPtr;
    sPose.numWorldPositions = 4;
    return sPosePtr;
}
BattleUnitPart* BattleGetUnitPartsPtr(s32 unitId, s32 partId) { return &sPart; }

int main(void) {
    static EventEntry event;
    const MoamoaExtData* d;
    int i;
    moamoa_on(&event, TRUE);
    CHECK(wp->numGroups > 1, "%d groups", (int)wp->numGroups);
    for (i = 0; i < wp->numGroups; i++) {
        for (d = (const MoamoaExtData*)ext_moamoa_data; d->anim != NULL; d++) {
            if (strcmp(d->anim, wp->groups[i].anim) == 0 && strcmp(d->pose, wp->groups[i].pose) == 0 && d[1].anim != NULL &&
                strcmp(d[1].pose, d->pose) != 0) {
                CHECK(wp->groups[i].speed == d->speed, "group %d (%s): speed %g, not its own %g", i, d->pose, wp->groups[i].speed, d->speed);
                break;
            }
        }
    }
    return sBad != 0;
}
#endif

#ifdef CASE_PITCH
int main(void) {
    u32 key, root;
    for (key = 0; key < 256; key++) {
        for (root = 0; root < 256; root++) {
            const u32 pitch = sndGetPitch(key, root << 24 | 22050);
            if (key > root + 128) { /* the GameCube reads on in the table that follows */
                const u32 same = sndGetPitch(0, (key - root - 128) << 24 | 22050);
                CHECK(pitch == same, "key %u, root %u: %u, not %u", key, root, pitch, same);
            }
        }
    }
    return sBad != 0;
}
#endif

#ifdef CASE_RAND
int main(void) {
    s32 i;
    for (i = -400; i < 400; i++) {
        CHECK(effTblRandN64(1000, i) <= 1000 && effTblRandN64(1000, i) == effTblRandN64(1000, i + 128), "number %d isn't the table's", (int)i);
    }
    return sBad != 0;
}
#endif

#ifdef CASE_FLOOR
/* Earth Tremor's floor: the first and last column of a row have the mesh's words beside them for a neighbour. FLOOR_WAS is
 * what the game's own `&m->prev[r][j + 1]` and `[j - 1]` gave (this case with --plain on the sources that had them) */
#define FLOOR_WAS 0x6817D928u
BattleWork* _battleWorkPointer;
void* memcpy_as4(void* dest, const void* src, u32 count) { return memcpy(dest, src, count); }

int main(void) {
    static smartEntry mesh;
    YukaMesh* m = blockNew(sizeof(YukaMesh));
    int r, i, k;
    u32 hash = 0;
    static BattleWork battle;
    DekaWork* deka;
    _battleWorkPointer = &battle;
    deka = get_ptr();
    mesh.address = m;
    deka->mesh = &mesh;
    for (r = 0; r < 2; r++) {
        for (i = 0; i < 129; i++) {
            m->pos[r][i].x = i * 5.0f;
            m->pos[r][i].y = 40 + (i * 7 + r * 5) % 11;
            m->pos[r][i].z = r * 300.0f;
            m->u[r][i] = i * 0.0078125f;
            m->v[r][i] = r;
        }
    }
    deka->waveActive[0] = 1;
    deka->waveSpeed[0] = 1.0f;
    deka->waveAmp[0] = 9.0f;
    for (k = 0; k < 40; k++) {
        yuka_main();
        for (i = 0; i < (int)(sizeof(YukaMesh) / sizeof(u32)); i++) {
            u32 word;
            memcpy(&word, (u8*)m + i * sizeof(u32), sizeof(word));
            hash = hash * 31 + word;
        }
    }
    CHECK(hash == FLOOR_WAS, "the floor's 40 steps: %08X, not %08X", hash, FLOOR_WAS);
    return sBad != 0;
}
#endif

#ifdef CASE_GROWTH
static MarioWork sMario;
static KpaWork sKoopa;
MarioWork* marioGetPtr(void) { return &sMario; }
s32 kpaGetLevel(void) { return 1; }
f32 kpaGetBaseScale(s32 lv) { return 1.0f + lv; }
static void grows(void (*func)(void), f32 from, f32 to) {
    int i, id;
    static const f32 steps[9] = {1.0f, 0.0f, 2.0f, 1.0f, 3.0f, 2.0f, 4.0f, 3.0f, 5.0f};
    memset(&sMario, 0, sizeof(sMario));
    sMario.kpaWork = &sKoopa;
    func(); /* step 0 */
    for (i = 0; i < 9; i++) {
        for (id = 0; id < 5; id++) {
            func();
        }
        CHECK(sMario.scale.x > from + (to - from) * steps[i] / 5.0f - 0.001f && sMario.scale.x < from + (to - from) * steps[i] / 5.0f + 0.001f,
              "step %d: scale %g", i, sMario.scale.x);
    }
}
int main(void) {
    grows(kpa_powup, 1.0f, 2.0f);
    grows(kpa_powdown, 3.0f, 2.0f);
    return sBad != 0;
}
#endif

#ifdef CASE_DOORS
/* the last sound of a fade, a door's, while the doors are quiet */
static GlobalWork sGlobal;
#undef gp
GlobalWork* gp = &sGlobal;
u32 SoundEfxCheck(s32 channel) { return 1; }
u8 SoundEfxGetVolume(s32 channel) { return 100; }
void SoundEfxSetVolume(s32 channel, u8 volume) { CHECK(channel >= 0, "volume %d for channel %d", (int)volume, (int)channel); }

int main(void) {
    int i;
    for (i = 0; i < 40; i++) {
        pssfx[i].listId = 0xFFFFFFFF;
        pssfx[i].channel = -1;
    }
    for (i = 1; pssfxlist[i].fxId & (SFX_FLAG_STREAM | SFX_FLAG_SONG); i++) {
    }
    pssfx[0].listId = i;
    pssfx[0].channel = 3;
    pssfx[0].flags = PSND_SFX_FADE_OUT | PSND_SFX_DOOR_MUTE;
    psnd.flags = PSND_FLAG_MUTE_DOOR_SFX;
    psnd.sfxFadeState = 2;
    psnd.sfxFadeTime = psnd.sfxFadeMax = 1;
    psndSFXMain();
    CHECK(pssfx[0].listId == 0xFFFFFFFF, "the faded sound isn't stopped");
    return sBad != 0;
}
#endif
