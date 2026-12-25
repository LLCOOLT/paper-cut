/* what the game's rules taken by net_carry_check.py ask of the rest of the game (net_carry_test.c answers) */
static struct {
    unsigned frame;
    int watch;
    Other pl[SS_PLAYERS + 1];
} G;
static PlaceOut sPO[SS_PLAYERS + 1];
static unsigned sPlaces[3], sDrMiss[8];
static int sHeldAgainst, sOwnResend;
#define PARTNER_UNSEEN 2
#ifdef HAVE_PASS
static PassOut sPass[SS_PLAYERS - 1][SS_PLAYERS - 1];
#endif

typedef struct Peer { /* statesync_net_pc.c's, as far as the line's hold asks */
    PortLineLag lag;
    PortLineHold news;
    int writeFailed, heldBoth;
    unsigned heldAll, slowed;
    unsigned long long heldSince, slowAt;
} Peer;
static struct {
    int line;
} S = {1};
static int sLineGoes;
static int lineOn(const Peer* P) {
    return P != NULL;
}
static int peerUp(const Peer* P) {
    return P != NULL;
}
static void linePads(Peer* P, int may, unsigned long long now) {
    (void)P, (void)may, (void)now;
}
static int linkOf(const Peer* P);
static int iceUp(int link);
static int iceSlow(int link);
#define portIceUp iceUp
#define portIceSlow iceSlow
static int writeAll(Peer* P, const void* data, size_t len);

unsigned long long ssNetMs(void);
int portNetCarryFromBy(const uint32_t* ms, int n); /* (the rule being held against: the real one, or an older) */
#define portNetCarryFrom portNetCarryFromBy
int portNetCarryToBy(uint32_t from, uint32_t newest, long long at, int most, float* t);
#define portNetCarryTo portNetCarryToBy
static int32_t nowBy(const PortNetSmooth* s); /* (as late as the line says, or later on purpose) */
#define portNetSmoothNow nowBy

int ssNetRoom(void);
int ssNetOnlyDirect(int to);
int ssNetAllDirect(void);
int ssNetDirectRoomyTo(int to);
int portStateSyncCoopHost(void);
int portStateSyncCoopGuest(void);
static int anyoneHere(void);
static int drPlaces(void);
static int lightPlaces(void);
static void playerSend(int to, const PlayerMsg* m, int now);
int ssNetMe(void);
int ssNetIsHost(void);
int ssNetLinked(int p);
static int present(int p);
static int ssNetWayOf(int to);
#define ssNetWay ssNetWayOf
static int portOnlBy(int part);
#define portOnl portOnlBy
static float saneFloat(float v) {
    return v;
}
static void forward(int origin, unsigned to, int rel, int type, const uint8_t* p, size_t n, const char* map, int urgent);
static void coopMarioWordCheck(int from, PlayerMsg* m);
static void gotPlayer(int from, const PlayerMsg* m);
static void gotOwnPlace(int from, const PlaceHead* h, const uint8_t* p, size_t n);
static void gotOwn(int from, const uint8_t* p, size_t n);
static void placeTrace(const PlayerMsg* m);
void ssNetSendTo(int to, int type, const void* p, size_t n);
static void carryLog(const char* fmt, ...) {
    (void)fmt;
}
#define ssLog carryLog
