/* The file select's list of a file's earlier saves (port/src/aurora/file_backups_aurora.c, whole): which of the saves
 * in the card's backups are rows. Autosaves between two Save Blocks all have one save count; each is a save of its own.
 * One kept in several backups (another file saved meanwhile) is one row, and the save the file has now is none. */
#include "../../port/src/aurora/file_backups_aurora.c"

static GlobalWork sWork;
GlobalWork* gp = &sWork;
static CardData sCard;
static int sFails;

/* the backups, newest first */
typedef struct Kept {
    int count;
    long long time; /* seconds */
} Kept;
static const Kept* sKept;
static int sKeptCount;

CardData* cardGetFilePtr(void) { return &sCard; }
int portSavesBackupNames(char names[][96], int max) {
    int i;
    for (i = 0; i < sKeptCount && i < max; i++) {
        snprintf(names[i], 96, "%d", i);
    }
    return i;
}
int portSavesBackupSlot(const char* name, int slot, uint8_t* image) {
    (void)slot;
    image[0] = (uint8_t)atoi(name);
    return 1;
}
int portSaveImageInfo(const uint8_t* image, PortSaveInfo* info) {
    memset(info, 0, sizeof(*info));
    info->valid = 1;
    info->saveCount = sKept[image[0]].count;
    info->saveTime = sKept[image[0]].time;
    return 1;
}
void portSavesBackupDate(const char* name, char* out, int size) {
    snprintf(out, (size_t)size, "2026-12-25 12:%02lld:00", sKept[atoi(name)].time / 60);
}

/* its window, which nothing here draws */
u16 FontGetMessageWidth(const char* message) { return message[0] != '\0'; }
s32 cardGetCode(void) { return 0; }
BOOL cardIsExec(void) { return FALSE; }
void dispEntry(CameraId camera, f32 order, s32 renderMode, DispCallback callback, void* param) {
    (void)camera, (void)order, (void)renderMode, (void)callback, (void)param;
}
BOOL portCardRestoreImage(s32 slot, const void* image) { return slot < 0 || image == NULL; }
void* portLoadMenuTpl(void) { return NULL; }
int portLabOn(const char* id) { return id != NULL; }
int portMenuPoint(float* gx, float* gy) { return *gx = *gy = 0.0f, 0; }
void portPartyCursor(float x, float y, float scale) { (void)x, (void)y, (void)scale; }
int portPartyText(float x, float y, float scale, unsigned rgba, float width, const char* text) {
    return (void)x, (void)y, (void)scale, (void)rgba, (void)width, text != NULL;
}
int portPartyTextLines(float scale, float width, const char* text) { return (void)scale, (void)width, text != NULL; }
void portRandSetState(u32 state) { (void)state; }
u32 portRandState(void) { return 0; }
void portResumeForget(const char* gameId, int slot) { (void)gameId, (void)slot; }
int portSavesBackUpNow(void) { return 1; }
int portStateSyncOn(void) { return 0; }
void portTextFit(const char* where, const char* text, float width, float room, int shrunk) {
    (void)where, (void)text, (void)width, (void)room, (void)shrunk;
}
const char* portTrGame(const char* english) { return english; }
float portUiDialogFade(PortUiOpen* o, int shown, float x, float y, float w, float h, unsigned char dim) {
    return (void)o, (void)x, (void)y, (void)w, (void)h, (void)dim, (float)shown;
}
void portUiKey(float x, float y, float w, float h, int chosen, unsigned char alpha) {
    (void)x, (void)y, (void)w, (void)h, (void)chosen, (void)alpha;
}
float portUiPageGrow(void) { return 1.0f; }
s32 psndSFXOn(const char* name) { return name != NULL; }
double ttyd_sin(double v) { return v; }
void winFontInit(void) {}
void winFontSet(Vec pos, Vec scale, GXColor color, const char* fmt, ...) { (void)pos, (void)scale, (void)color, (void)fmt; }
void winTexInit(TEXPalette* texture) { (void)texture; }
void winTexSet(u32 textureId, Vec translate, Vec scale, GXColor color) {
    (void)textureId, (void)translate, (void)scale, (void)color;
}

static void check(const char* what, const Kept* kept, int n, int count, long long time, const char* want) {
    char got[64] = "";
    int i;
    sKept = kept;
    sKeptCount = n;
    memset(&sCard, 0, sizeof(sCard));
    sCard.saves[0].data.global.saveCount = count;
    sCard.saves[0].data.global.saveTime = (OSTime)time * OS_TIMER_CLOCK;
    S.slot = 0;
    build();
    for (i = 0; i < S.count; i++) {
        snprintf(got + strlen(got), sizeof(got) - strlen(got), "%s ", S.rows[i].name);
    }
    if (strcmp(got, want) != 0) {
        printf("file_backups_test: FAILED: %s: rows %snot %s\n", what, got, want);
        sFails++;
    }
}

int main(void) {
    static const Kept kAutosaves[] = {{8, 1500}, {8, 1200}, {8, 900}, {7, 600}, {6, 300}};
    static const Kept kOtherFile[] = {{8, 1500}, {8, 1500}, {8, 1200}, {8, 1200}, {7, 600}};
    static const Kept kPutBack[] = {{8, 1500}, {8, 1200}, {7, 600}};
    check("autosaves since the last Save Block", kAutosaves, 5, 8, 1800, "0 1 2 3 4 ");
    check("the same, the newest the file's own", kAutosaves, 5, 8, 1500, "1 2 3 4 ");
    check("another file's saves between them", kOtherFile, 5, 8, 1500, "2 4 ");
    check("an earlier one put back: that one is the file's now", kPutBack, 3, 8, 1200, "0 2 ");
    printf("file_backups_test: %s\n", sFails ? "FAILED" : "ok");
    return sFails != 0;
}
