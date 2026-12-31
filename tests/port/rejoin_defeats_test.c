/* Native test: the enemies beaten in a co-op guest's game as the host's whole progress takes its game's place
 * (statesync_pc.c takeSnapshot, statesync_room_pc.c ssRoomDefeatsTaken: the real code). A guest back in the room by the
 * title runs an earlier save of the host's: what was beaten in that save, and forgotten in the host's game since, must go
 * with the session's first progress, and the room be entered again; a later one (a heal) must keep every defeat told
 * since. */
#include "../../port/src/common/statesync_pc.c"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
static FieldBattleData sFb;

PouchData* pouchGetPtr(void) { return &sPouch; }
FieldBattleData* fbatGetPointer(void) { return &sFb; }
MapData* mapDataPtr(const char* map) {
    static MapData any; /* (every map of the lists is one of the game's) */
    (void)map;
    return &any;
}
s32 psndGetFlag(void) { return 0; }
void ssLog(const char* f, ...) { (void)f; }
BOOL seqCheckSeq(void) { return 1; } /* (this player's own game isn't kept here) */
int portTripIndoors(void) { return 0; }
const char* ssNetCode(void) { return "TEST"; }
int portCoopOwnKept(int slot) { (void)slot; return 1; }
void pouchReviseMarioParam(void) {}
void pouchRevisePartyParam(void) {}
int portPm64GswOwn(int gswIndex) { return 0; }
int portBadgeComboGswOwn(int i) { return 0; }
SequenceType seqGetSeq(void) { return SEQ_GAME; }
int ssNetMe(void) { return 2; }
int ssNetIsHost(void) { return 0; }
int ssNetConnected(void) { return 1; }
int ssNetLinked(int p) { return p == 1; }
unsigned long long ssNetMs(void) { return 1000; }

typedef struct {
    char back[16];
    uint32_t count;
    struct {
        char map[16];
        int32_t mask;
    } e[4];
} Held;
typedef struct {
    char map[16];
    char name[32];
    int32_t mask;
} Dead;

static int sBad;
static void want(const char* what, int got, int wanted) {
    if (got != wanted) {
        fprintf(stderr, "FAILED: %s: %d, not %d\n", what, got, wanted);
        sBad++;
    }
}

static void table(const char* a, int am, const char* b, int bm) {
    memset(&sFb, 0, sizeof(sFb));
    snprintf(sFb.deadInfo[0].mapName, sizeof(sFb.deadInfo[0].mapName), "%s", a);
    sFb.deadInfo[0].mask = am;
    snprintf(sFb.deadInfo[1].mapName, sizeof(sFb.deadInfo[1].mapName), "%s", b);
    sFb.deadInfo[1].mask = bm;
}

int main(void) {
    static Progress host;
    Held h;
    Dead d;
    int world;
    memset(&h, 0, sizeof(h));
    h.count = 2;
    snprintf(h.e[0].map, 16, "hei_02");
    snprintf(h.e[1].map, 16, "hei_03");
    h.e[1].mask = 1;
    snprintf(gp->currentMapName, sizeof(gp->currentMapName), "hei_02");
    for (world = 0; world < 2; world++) {
        /* (world 1: the guest's game holds the host's world already, from an earlier save) */
        sHostWorld = world;
        C.took = C.was = C.reenter = 0;
        table("hei_02", 6, "hei_03", 1);
        ssRoomHeldRel(1, (const uint8_t*)&h, offsetof(Held, e) + 2 * sizeof(h.e[0]));
        takeSnapshot(&host);
        want("the save's defeats of the room", sFb.deadInfo[0].mask, 0);
        want("the host's of another", sFb.deadInfo[1].mask, 1);
        want("the room entered again", C.reenter, 1);
        /* one beaten since (told while this game was in a battle), then the whole progress again */
        memset(&d, 0, sizeof(d));
        snprintf(d.map, sizeof(d.map), "hei_02");
        d.mask = 2;
        sFb.deadInfo[0].mask = 2;
        gp->inBattle = 1;
        ssRoomRel(1, SS_R_NPC_DEAD, (const uint8_t*)&d, sizeof(d));
        gp->inBattle = 0;
        C.reenter = 0;
        takeSnapshot(&host);
        want("a defeat told since", sFb.deadInfo[0].mask, 2);
        want("the room not entered again", C.reenter, 0);
        C.took = 0; /* (a new session with the same host, before its list comes again) */
        takeSnapshot(&host);
        want("a defeat told since, a new session", sFb.deadInfo[0].mask, 2);
        want("the room not entered again, a new session", C.reenter, 0);
    }
    fprintf(stderr, "rejoin_defeats_test: %s\n", sBad == 0 ? "ok" : "FAILED");
    return sBad != 0;
}
