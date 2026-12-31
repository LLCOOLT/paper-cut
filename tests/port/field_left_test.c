/* Native test: what a partner's field move leaves behind goes when it should.
 * 1. The foes Piccolo's song put to sleep wake on time whoever is out (pixl_core_pc.c, pixl_piccolo_pc.c).
 * 2. A first strike's weapon isn't kept for a later battle when its touch opened none (pixl_mario_pc.c,
 *    luigi_partners_pc.c).
 * 3. Jerry's blast throws Luigi back to a place on his own side of a wall, with floor under it (luigi_jerry_pc.c). */
#include "../../port/src/common/luigi_jerry_pc.c"

#include "eff/eff_sleep.h"
#include "eff/n64/eff_onpu_n64.h"
#include "port/pixl.h"
#include "port/spm.h"

extern const PixlDef gPixl_piccolo;

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static MarioWork sMario;
static PartyEntry sPartner;
static FieldBattleData sFbat;
static NpcEntry sFoes[2];
static NpcWork sNpcs = {2, 2, 0, sFoes, NULL};
static EventEntry sThrown;
static int sWorn, sBad;
static float sWall[2], sFloorTo; /* walls by the height of the ray (his feet, his middle), 0 none; floor up to this far */

MarioWork* marioGetPtr(void) { return &sMario; }
s32 marioGetPartyId(void) { return 0; }
PartyEntry* partyGetPtr(s32 id) { return (void)id, &sPartner; }
NpcWork* npcGetWorkPtr(void) { return &sNpcs; }
int portSpmPixlOnHost(int host) { return (void)host, sWorn; }
const PixlDef* pixlDef(int which) { return which == PIXL_PICCOLO ? &gPixl_piccolo : NULL; }
int portMemberOfPixl(int which) { return (void)which, 0; }
int pixlGateHit(int kind, const float c[3], float r) { return (void)kind, (void)c, (void)r, 0; }
void pixlGatesFrame(void) {}
void pixlBattleFrame(void) {}
void portFlip3dFrame(void) {}
void pixlBattleInit(void) {}
void pixlSoundInit(void) {}
const char* portSpmPixlName(int which) { return which == PIXL_PICCOLO ? "Piccolo" : "?"; }
int pixlSfx(const char* a, const char* b) { return (void)a, (void)b, 0; }
int pixlSfxAt(const char* a, const char* b, const float p[3]) { return (void)a, (void)b, (void)p, 0; }
s32 psndSFXOn_3D(const char* name, Vec* p) { return (void)name, (void)p, 0; }
s32 psndSFXOn(const char* name) { return (void)name, 0; }
void psndSFXOff(s32 id) { (void)id; }
void partyChgPose(PartyEntry* party, const char* pose) { (void)party, (void)pose; }
void fbatSandersBombTriggerOn(void) {}
void fbatSetAttackAnnounce(s32 kind) { (void)kind; }
PartyEntry* portHostWornEntry(int host) { return (void)host, NULL; }
int portReplayActive(void) { return 0; }
int portSpmSfxPlaying(int h) { return (void)h, 0; }
EffectEntry* effOnpuN64Entry(s32 k, f32 x, f32 y, f32 z) { return (void)k, (void)x, (void)y, (void)z, NULL; }
EffectEntry* effSleepEntry(s32 k, s32 n, f32 x, f32 y, f32 z, f32 s, f32 h) {
    return (void)k, (void)n, (void)x, (void)y, (void)z, (void)s, (void)h, NULL;
}
EffectEntry* effBombEntry(s32 k, f32 x, f32 y, f32 z, f32 s) { return (void)k, (void)x, (void)y, (void)z, (void)s, NULL; }
EffectEntry* effKemuTestEntry(s32 k, f32 x, f32 y, f32 z, f32 s) { return effBombEntry(k, x, y, z, s); }
EffectEntry* effSandarsEntry(s32 k, f32 x, f32 y, f32 z, f32 r) { return effBombEntry(k, x, y, z, r); }
EffectEntry* effFireSparkN64Entry(s32 k, s32 n, s32 life, f32 x, f32 y, f32 z, f32 rx, f32 ry, f32 s, f32 vy, f32 vz) {
    return (void)n, (void)life, (void)rx, (void)ry, (void)vy, (void)vz, effBombEntry(k, x, y, z, s);
}
void effKemuTestDrawCam(EffectEntry* e, s32 camera) { (void)e, (void)camera; }
EventEntry* evtEntryType(void* code, u8 priority, u8 flags, u8 type) {
    return (void)code, (void)priority, (void)flags, (void)type, NULL;
}
double ttyd_sin(double x) { return x * 0.0; } /* (her notes' places: no matter here) */
double ttyd_cos(double x) { return x * 0.0; }
double ttyd_hypot(double x, double y) { return sqrt(x * x + y * y); }
EventEntry* evtEntry(void* code, u8 priority, u8 flags) { return (void)code, (void)priority, (void)flags, &sThrown; }
HitEntry* hitCheckFilter(HitFilterCallback cb, f32* hx, f32* hy, f32* hz, f32* dist, f32* nx, f32* ny, f32* nz, f32 x,
                         f32 y, f32 z, f32 dx, f32 dy, f32 dz) {
    static HitEntry e;
    const float side = sMario.position.x < 0.0f ? -1.0f : 1.0f; /* (he stands away from Jerry, who is at 0) */
    (void)cb, (void)hx, (void)hz, (void)nx, (void)ny, (void)nz, (void)z, (void)dz;
    if (dy < 0.0f) {
        *hy = 0.0f;
        return (x - sMario.position.x) * side <= sFloorTo ? &e : NULL;
    } else {
        const float at = sWall[y < 15.0f ? 0 : 1];
        if (at <= 0.0f || at > *dist || dx * side <= 0.0f) {
            return NULL;
        }
        *dist = at;
        return &e;
    }
}

static void want(const char* what, int ok) {
    printf("  %s: %s\n", what, ok ? "ok" : "FAIL");
    fflush(stdout);
    sBad |= !ok;
}

#define ASLEEP (NPC_FLAG_NO_FIND_EVENTS | NPC_FLAG_INTANGIBLE)
static int asleep(int i) {
    return (sFoes[i].flags & ASLEEP) == ASLEEP && (sFoes[i].jumpFlags & NPC_STATUS_FROZEN);
}

static void frames(int n) {
    while (n-- > 0) {
        pixlFrame();
    }
}

/* her song's first pulse at Mario's spot, foe 0 in its reach */
static void sing(void) {
    PixlField f;
    memset(&f, 0, sizeof(f));
    memset(sFoes, 0, sizeof(sFoes));
    sFoes[0].flags = NPC_FLAG_USED | NPC_FLAG_ACTIVE | NPC_FLAG_ENEMY;
    sFoes[0].position.x = 40.0f;
    f.which = PIXL_PICCOLO, f.party = &sPartner, f.mario = &sMario, f.step = 1, f.iwork[1] = 290; /* (playing) */
    sWorn = PIXL_PICCOLO;
    gPixl_piccolo.fieldFrame(&f);
    want("the song lulls the foe", asleep(0));
}

static void piccolo(void) {
    snprintf(sGp.currentMapName, sizeof(sGp.currentMapName), "hei_01");
    sing();
    sWorn = 0; /* another partner comes out */
    sMario.position.x = 40.0f;
    frames(300);
    want("asleep 5 seconds on, Mario on it with another partner out", asleep(0));
    frames(200);
    want("awake after its 8 seconds with another partner out", !(sFoes[0].flags & ASLEEP) && !sFoes[0].jumpFlags);
    sMario.position.x = 0.0f;
    sing();
    sWorn = 0;
    frames(1);
    snprintf(sGp.currentMapName, sizeof(sGp.currentMapName), "hei_02");
    frames(1);
    snprintf(sGp.currentMapName, sizeof(sGp.currentMapName), "hei_01");
    frames(500);
    want("the room left and entered again: the new foe there keeps its own", asleep(0));
}

static BattleWeapon sW;
static int sScript;

static void touches(void) {
    unsigned kind = 0;
    memset(sFoes, 0, sizeof(sFoes));
    sFoes[0].flags = NPC_FLAG_USED | NPC_FLAG_ACTIVE | NPC_FLAG_ENEMY;
    sW.attackEvtScript = (void*)&sScript;
    sFbat.mode = 1;
    sWorn = PIXL_PICCOLO;
    pixlFirstStrike(&sFoes[0], &sW);
    want("a Pixl's strike is taken", pixlFieldTouch(NULL, &kind) == &sFoes[0] && kind == FBAT_HIT_SHELL);
    sFbat.mode = 5; /* the battle starts */
    want("it opens its battle", pixlFirstAttackWeapon() == &sW);
    sFbat.mode = 1;
    pixlFirstStrike(&sFoes[0], &sW);
    pixlFieldTouch(NULL, &kind); /* a weak foe with the First Attack badge: beaten, no battle */
    sWorn = 0;                   /* Koops comes out */
    kind = FBAT_HIT_SHELL;
    want("Koops's shell strikes", pixlFieldTouch(&sFoes[1], &kind) == &sFoes[1]);
    sFbat.mode = 5;
    want("a Pixl's weapon left over doesn't open the shell's battle", pixlFirstAttackWeapon() == NULL);

    sFbat.mode = 1;
    portSlFirstStrike(&sFoes[0], &sW);
    want("a friend's strike is taken", portSlFieldTouch(NULL, &kind) == &sFoes[0]);
    sFbat.mode = 5;
    want("it opens its battle", portSlFirstAttackWeapon(7) == &sW);
    sFbat.mode = 1;
    portSlFirstStrike(&sFoes[0], &sW);
    portSlFieldTouch(NULL, &kind);
    portSlFieldTouch(&sFoes[1], &kind);
    sFbat.mode = 5;
    want("a friend's weapon left over doesn't open the shell's battle", portSlFirstAttackWeapon(7) == NULL);
}

static int thrown(float luigi, float feet, float middle, float floorTo) {
    memset(&sBlast, 0, sizeof(sBlast));
    sBlast.fizz = -1, sBlast.held = 1;
    memset(&sPartner.position, 0, sizeof(sPartner.position));
    sMario.position.x = luigi, sWall[0] = feet, sWall[1] = middle, sFloorTo = floorTo;
    sThrown.lwData[3] = 0;
    goOff(&sPartner);
    return (int)sThrown.lwData[3];
}

int main(void) {
    int d;
    sGp.fbatData = &sFbat;
    sPartner.currentMemberId = 5;
    piccolo();
    touches();
    want("nothing behind Luigi: 50", thrown(20.0f, 0.0f, 0.0f, 999.0f) == 50 && thrown(-20.0f, 0.0f, 0.0f, 999.0f) == -50);
    d = thrown(-20.0f, 40.0f, 40.0f, 999.0f);
    want("a gate 40 behind him: short of it", d <= -10 && d >= -30);
    d = thrown(20.0f, 30.0f, 0.0f, 999.0f);
    want("a low fence 30 behind him: short of it", d >= 10 && d <= 20);
    d = thrown(20.0f, 18.0f, 18.0f, 999.0f);
    want("a wall at his back: a hop", d == 1);
    d = thrown(20.0f, 0.0f, 0.0f, 25.0f);
    want("a ledge 25 behind him: a hop", d == 1);
    printf("field_left_test: %s\n", sBad ? "FAIL" : "ok");
    return sBad;
}
