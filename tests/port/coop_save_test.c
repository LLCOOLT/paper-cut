/* A guest's own game kept as they go online, and the copies of the room's adventure (port/src/common/coop_save_pc.c):
 * nothing of the player's is written over by another game. The file select's pick after going online from a save warp is
 * the card's own File 4; a copy the player hosted on in stays when another adventure comes under the same name. */
#include "../../port/src/common/coop_save_pc.c"

static int sFails;
#define CHECK(c)                                                   \
    do {                                                           \
        if (!(c)) {                                                \
            printf("coop_save_test: FAILED line %d: %s\n", __LINE__, #c); \
            sFails++;                                              \
        }                                                          \
    } while (0)

/* ---- the rest of the game, as far as these ask ---- */
static CardData sCard;
static char sId[4][32];         /* the card's slots' ids */
static uint8_t sGame[PORT_CARD_SLOT_SIZE]; /* the game played, as a snapshot has it */
static uint8_t sLoaded;         /* the image loaded last: its mark */
static int sCopy, sCopyNext, sHeld, sKept, sKeptMark, sKeepFails;
static unsigned sNumber = 5;
static long long sClock = 1000;
static char sUser[512];
char gPortLoadAtEntrance[16];
int (*gPortCardKeepGame)(int slot, const uint8_t* image);

CardData* cardGetFilePtr(void) { return &sCard; }
BOOL portCardSnapshot(void* image) { memcpy(image, sGame, PORT_CARD_SLOT_SIZE); return TRUE; }
BOOL portCardLoadSlotImage(s32 slot, const void* image) { (void)slot; sLoaded = ((const uint8_t*)image)[1]; return TRUE; }
BOOL portCardSlotHold(s32 slot, int keep) { (void)slot; sHeld = keep; return TRUE; }
void portContinueGame(s32 slot) { (void)slot; }
void portAreaMapsLatestNext(void) {}
void portCoopNotice(const char* english) { (void)english; }
int portCardSlotId(int slot, char* out, int size) { return snprintf(out, (size_t)size, "%s", sId[slot]); }
const char* portFilePlayName(void) { return "f"; }
unsigned portFilePlayNumber(void) { return sNumber; }
int portFileCopy(void) { return sCopy; }
void portFileInPlayNamed(const char* name) { (void)name; }
void portFileInPlayCopy(int copy) { sCopyNext = copy; }
long long portLockstepClock(void) { return sClock; }
const char* portSettingsUserPath(void) { return sUser; }
int portFriendsRoomName(const char* code, char* out, size_t size) {
    return strcmp(code, "FRND") == 0 ? snprintf(out, size, "friend-0123456789") : 0;
}
int portStateSyncCoopGuest(void) { return 0; }
void portAchievementsCoopCopyAside(const char* from, const char* to) { (void)from, (void)to; }
/* (an image here: 'S', its mark, its minutes of play) */
int portSaveImageInfo(const uint8_t* image, PortSaveInfo* info) {
    memset(info, 0, sizeof(*info));
    info->seconds = image[2] * 60;
    return info->valid = image[0] == 'S';
}
void portBgFlush(void) {}
void portBgReplace(const char* path, const char* data, size_t n) {
    FILE* f = openPath(path, "wb");
    if (f != NULL) {
        fwrite(data, 1, n, f);
        fclose(f);
    }
}
static int keepGame(int slot, const uint8_t* image) {
    (void)slot;
    if (sKeepFails) {
        return 0;
    }
    sKept++;
    sKeptMark = image[1];
    return 1;
}

static void game(uint8_t mark, int slot, unsigned number, int copy) {
    memset(sGame, 0, sizeof(sGame));
    sGame[0] = 'S';
    sGame[1] = mark;
    sNumber = number;
    sCopy = copy;
    sKept = sKeptMark = sLoaded = 0;
    (void)slot;
}

/* ---- the game left to play online ---- */
static void own(void) {
    int i;
    for (i = 0; i < 4; i++) {
        snprintf(sId[i], sizeof(sId[i]), "id%d", i);
        sCard.saves[i].data.global.saveTime = 100 + i;
    }
    portCoopOwnDrop();
    /* File 2, back through the title: as it was left */
    game(7, 1, 5, 0);
    CHECK(portCoopOwnKeep(1, 1, NULL));
    CHECK(portCoopOwnFileSelect(1) == 1 && sLoaded == 7 && sCopyNext == 0);
    portCoopOwnFileSelectAfter(1);
    portCoopOwnFileLoaded(1);
    CHECK(sKept == 0 && !portCoopOwnKept(1));
    /* a save warp, File 4 borrowed: File 4 is the card's, the warp's game in Save files */
    game(8, 3, 6, 2);
    snprintf(sId[3], sizeof(sId[3]), "warp");
    CHECK(portCoopOwnKeep(3, 1, NULL));
    snprintf(sId[3], sizeof(sId[3]), "id3"); /* (the title's files read the card) */
    CHECK(portCoopOwnFileSelect(3) == 0 && sLoaded == 0);
    portCoopOwnFileLoaded(3);
    CHECK(sKept == 1 && sKeptMark == 8 && !portCoopOwnKept(3));
    /* the same by "Back to your own adventure": the warp's game, File 4 still borrowed, the slot in memory its own */
    game(9, 3, 7, 2);
    CHECK(portCoopOwnKeep(3, 1, NULL));
    CHECK(portCoopOwnSlot() == 3 && portCoopOwnLoad(3) == 1 && sLoaded == 9 && sCopyNext == 2 && sHeld == 1);
    portCoopOwnFileLoaded(3);
    CHECK(sKept == 0 && !portCoopOwnKept(3));
    /* a warp's with nothing played goes without a word */
    game(9, 3, 7, 2);
    CHECK(portCoopOwnKeep(3, 0, NULL));
    portCoopOwnFileLoaded(3);
    CHECK(sKept == 0 && !portCoopOwnKept(3));
    /* another file copied over File 1 (an older time, another id) */
    game(10, 0, 8, 0);
    CHECK(portCoopOwnKeep(0, 1, NULL));
    snprintf(sId[0], sizeof(sId[0]), "other");
    sCard.saves[0].data.global.saveTime = 50;
    CHECK(!portCoopOwnKept(0) && portCoopOwnFileSelect(0) == 0);
    portCoopOwnFileLoaded(0);
    CHECK(sKept == 1 && sKeptMark == 10);
    /* its backup put back at the file select: the same id */
    game(11, 1, 9, 0);
    CHECK(portCoopOwnKeep(1, 1, NULL));
    portCoopOwnReplaced(2);
    CHECK(portCoopOwnKept(1));
    portCoopOwnReplaced(1);
    CHECK(sKept == 1 && sKeptMark == 11 && portCoopOwnFileSelect(1) == 0);
    /* saved since: the save is the newer one, nothing to keep */
    game(12, 1, 9, 0);
    CHECK(portCoopOwnKeep(1, 1, NULL));
    sCard.saves[1].data.global.saveTime = 2000;
    CHECK(!portCoopOwnKept(1));
    portCoopOwnFileLoaded(1);
    CHECK(sKept == 0);
    sCard.saves[1].data.global.saveTime = 101;
    /* another file picked: in Save files; where that fails, still there for its own file */
    game(13, 1, 9, 0);
    CHECK(portCoopOwnKeep(1, 1, NULL));
    sKeepFails = 1;
    portCoopOwnFileLoaded(2);
    CHECK(sKept == 0 && portCoopOwnKept(1));
    sKeepFails = 0;
    /* and online again from that one: never just replaced; the same game again only renews it */
    game(14, 2, 10, 0);
    CHECK(portCoopOwnKeep(2, 1, NULL) && sKept == 1 && sKeptMark == 13);
    CHECK(portCoopOwnKeep(2, 1, NULL) && sKept == 1 && portCoopOwnKept(2));
}

/* ---- the copies ---- */
static int put(uint8_t mark, uint8_t minutes, uint64_t session, int hosting, int played) {
    static uint8_t image[PORT_CARD_SLOT_SIZE];
    image[0] = 'S';
    image[1] = mark;
    image[2] = minutes;
    return portCoopCopyWriteAs("Test Host", "FRND", image, sizeof(image), session, hosting, played);
}

/* the copies there: how many, and whether one has that mark (mine: marked as hosted on in) */
static int copies(void) {
    PortCoopCopyInfo list[32];
    return portCoopCopyList(list, 32);
}
static int has(uint8_t mark, int mine) {
    static uint8_t image[PORT_CARD_SLOT_SIZE];
    PortCoopCopyInfo list[32];
    int i;
    const int n = portCoopCopyList(list, 32);
    for (i = 0; i < n; i++) {
        if (portCoopCopyRead(list[i].file, image) && image[1] == mark) {
            return list[i].mine == mine && strcmp(list[i].host, "Test Host") == 0;
        }
    }
    return 0;
}
static void again(void) { memset(&sNow, 0, sizeof(sNow)); } /* (the program started again) */
static void clear(void) {
    PortCoopCopyInfo list[32];
    int i, n = portCoopCopyList(list, 32);
    for (i = 0; i < n; i++) {
        CHECK(portCoopCopyDelete(list[i].file));
    }
    CHECK(copies() == 0);
}

static void theCopies(void) {
    int i;
    PortCoopCopyInfo list[32];
    clear();
    /* evenings as a guest alone: one copy */
    for (i = 1; i <= 5; i++) {
        CHECK(put((uint8_t)i, 60, (uint64_t)i, 0, 0));
        again();
    }
    CHECK(copies() == 1 && has(5, 0));
    /* hosted on without playing: still an ordinary copy */
    CHECK(put(6, 60, 10, 0, 0) && put(6, 60, 10, 1, 0));
    CHECK(put(7, 50, 11, 0, 0) && copies() == 1 && has(7, 0));
    /* hosted on and played: saved often, one copy; the room closed meanwhile (no session): the same */
    CHECK(put(20, 70, 11, 1, 1) && put(21, 71, 11, 1, 1) && put(22, 72, 0, 1, 1) && copies() == 1 && has(22, 1));
    /* the room passed back and to and fro: that play is in the host's saves, one copy still, and still marked */
    CHECK(put(23, 72, 11, 0, 0) && put(24, 75, 11, 1, 1) && put(25, 80, 11, 0, 0) && copies() == 1 && has(25, 1));
    /* the host's program again, the same session, from an older save */
    CHECK(put(26, 60, 11, 0, 0) && copies() == 2 && has(25, 1) && has(26, 0));
    clear();
    /* the next evening, this program started again or not */
    for (i = 0; i < 2; i++) {
        CHECK(put(30, 70, 12, 0, 0) && put(31, 71, 12, 1, 1));
        if (i == 0) {
            again();
        }
        CHECK(put(32, 90, 13, 0, 0) && put(33, 91, 13, 0, 0) && copies() == 2 && has(31, 1) && has(33, 0));
        clear();
    }
    /* hosted on before any save of that evening's host came */
    CHECK(put(40, 70, 14, 1, 1));
    again();
    CHECK(put(41, 60, 15, 1, 0) && copies() == 2 && has(40, 1) && has(41, 0));
    clear();
    /* the old host takes the room back with the adventure from before */
    CHECK(put(50, 70, 16, 1, 1));
    portCoopCopyApart();
    CHECK(put(51, 70, 16, 0, 0) && copies() == 2 && has(50, 1) && has(51, 0));
    clear();
    /* "Don't ask again" is no word on writing over it, and it isn't asked about under its new name either */
    CHECK(put(60, 70, 17, 1, 1) && portCoopCopyPending(NULL, 0, NULL));
    portCoopCopyDone();
    CHECK(put(61, 60, 18, 0, 0) && copies() == 2 && has(60, 1));
    portCoopCopyDone();
    CHECK(!portCoopCopyPending(NULL, 0, NULL));
    clear();
    /* put into a file: safe there, nothing more to keep */
    CHECK(put(70, 70, 19, 1, 1) && portCoopCopyPending(NULL, 0, NULL));
    portCoopCopyKept();
    CHECK(put(71, 60, 20, 0, 0) && copies() == 1 && has(71, 0));
    CHECK(put(72, 70, 20, 1, 1) && portCoopCopyList(list, 32) == 1);
    portCoopCopyMarkTaken(list[0].file);
    CHECK(put(73, 60, 21, 0, 0) && copies() == 1);
    clear();
    /* two in one minute: a name each */
    CHECK(put(80, 70, 22, 1, 1) && put(81, 60, 23, 1, 1) && put(82, 60, 24, 0, 0));
    CHECK(copies() == 3 && has(80, 1) && has(81, 1) && has(82, 0));
    clear();
}

int main(int argc, char** argv) {
    char dir[600];
    snprintf(sUser, sizeof(sUser), "%s", argc > 1 ? argv[1] : ".");
    snprintf(dir, sizeof(dir), "%s/coop", sUser);
#ifdef _WIN32
    CreateDirectoryA(dir, NULL);
#else
    mkdir(dir, 0755);
#endif
    gPortCardKeepGame = keepGame;
    own();
    theCopies();
    printf("coop_save_test: %s\n", sFails == 0 ? "ok" : "FAILED");
    return sFails != 0;
}
