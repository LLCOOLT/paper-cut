/* Playing together online: each guest keeps a copy of the host's adventure (port/include/port/statesync.h,
 * docs/STATE_SYNC.md "Playing together"). The host's game sends its save as it stands (a slot's GameCube
 * image, the same in every build: cardmgr.c portCardLiveImage) when it saves, when it changes rooms (at
 * most every 30 seconds) and every 3 minutes; each co-op guest's game writes it to
 *   <user>/coop/<host's name>_<room>.sav
 * through a temporary file and a rename, so a crash never leaves a half-written one. A copy not taken yet
 * is offered on the guest's next launch (or after a drop, or the host leaving): portCoopCopyPending, and
 * the menus put it into a save file of the player's choice (never over one without asking). Only the
 * host's save data crosses: 0x4000 bytes the guest's game checks before it keeps them
 * (portSaveImageInfo), nothing else of the host's computer. */
#include "manager/cardmgr.h"
#include "port/achievements.h"
#include "port/cardsave_pc.h"
#include "port/file_in_play.h"
#include "port/friends.h"
#include "port/platform.h" /* portLockstepClock */
#include "port/play_mark.h"
#include "port/save_files.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/bg_write.h"
#include <dolphin/types.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#define COPY_EXT ".sav"
#define TAKEN_EXT ".taken"
#define NAME_EXT ".name" /* beside a copy: the host's name as it is (UTF-8) */
#define MINE_EXT ".mine" /* beside a copy this player hosted on in, with play of their own: that room's session */

static void dirPath(char* out, size_t cap) {
    snprintf(out, cap, "%s/coop", portSettingsUserPath());
}

#ifdef _WIN32
static int widen(const char* path, wchar_t* w, int cap) {
    return MultiByteToWideChar(CP_UTF8, 0, path, -1, w, cap) > 0;
}
#endif

static FILE* openPath(const char* path, const char* mode) {
#ifdef _WIN32
    wchar_t w[1024], m[8];
    if (!widen(path, w, 1024) || !widen(mode, m, 8)) {
        return NULL;
    }
    return _wfopen(w, m);
#else
    return fopen(path, mode);
#endif
}

static void removePath(const char* path) {
#ifdef _WIN32
    wchar_t w[1024];
    if (widen(path, w, 1024)) {
        DeleteFileW(w);
    }
#else
    remove(path);
#endif
}

static int renamePath(const char* from, const char* to) {
#ifdef _WIN32
    wchar_t a[1024], b[1024];
    return widen(from, a, 1024) && widen(to, b, 1024) && MoveFileW(a, b);
#else
    return rename(from, to) == 0;
#endif
}

static int exists(const char* path) {
    FILE* f = openPath(path, "rb");
    if (f != NULL) {
        fclose(f);
        return 1;
    }
    return 0;
}

static void fileSafe(const char* in, char* out, size_t cap);

/* the room's part of a copy's name: its code, or, for two friends' own room, a name that gives the code away to nobody
   (the copies go into backups) and stays the same every evening */
static void roomSafe(const char* room, char* out, size_t cap) {
    char own[24];
    fileSafe(portFriendsRoomName(room, own, sizeof(own)) ? own : room != NULL && room[0] != '\0' ? room : "address", out, cap);
}

/* a name fit for a file: letters, digits, - and _ (others as _), at most 40 */
static void fileSafe(const char* in, char* out, size_t cap) {
    size_t n = 0;
    for (; in != NULL && *in != '\0' && n + 1 < cap && n < 40; in++) {
        const unsigned char c = (unsigned char)*in;
        out[n++] = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' ? (char)c : '_';
    }
    if (n == 0 && cap > 4) {
        memcpy(out, "host", 4);
        n = 4;
    }
    out[n] = '\0';
}

/* the host's name fit for a file: fileSafe's, and when that changed it ("Bob!" and "Bob?" both "Bob_"), a short
   hash of the name as it is, so two hosts never share one copy: "Bob_-h1a2b3c4d" */
#define HASH_TAG_LEN 10 /* "-h" and 8 hex digits */
static void hostSafe(const char* in, char* out, size_t cap) {
    fileSafe(in, out, cap);
    if (in != NULL && in[0] != '\0' && strcmp(in, out) != 0 && strlen(out) + HASH_TAG_LEN < cap) {
        uint32_t h = 2166136261u;
        const unsigned char* p;
        for (p = (const unsigned char*)in; *p != '\0'; p++) {
            h = (h ^ *p) * 16777619u;
        }
        snprintf(out + strlen(out), cap - strlen(out), "-h%08x", (unsigned)h);
    }
}

/* the host's name as a copy's file name shows it: up to its last _, without hostSafe's hash */
static void hostOfName(const char* name, char* out, size_t cap) {
    char* us;
    size_t n, i;
    snprintf(out, cap, "%s", name);
    if ((us = strrchr(out, '_')) != NULL) {
        *us = '\0';
    }
    n = strlen(out);
    if (n > HASH_TAG_LEN && out[n - HASH_TAG_LEN] == '-' && out[n - HASH_TAG_LEN + 1] == 'h') {
        for (i = n - 8; i < n && ((out[i] >= '0' && out[i] <= '9') || (out[i] >= 'a' && out[i] <= 'f')); i++) {
        }
        if (i == n) {
            out[n - HASH_TAG_LEN] = '\0';
        }
    }
}

/* ---- a copy this player played on in ----
 * Two friends' own room has one copy, by the same name every evening. When the friend leaves first and this player
 * hosts on, what is played then is in this copy alone; the friend's older adventure, opened the next evening, was
 * written over it as soon as this player joined. So a copy with play of this player's own has MINE_EXT beside it, with
 * the session it was played in (it stays that room's through a hand-off and a host back again), and a save of another
 * session, or of an earlier time in the same one, first sends it aside under a name with the date. It is listed in Save
 * files as any other. Put into a file it is safe there: the mark goes. */

#define BACK_SECONDS 30 /* the play time a host's save may be behind (a hand-off counts it from the last save) */

/* the copy written last in this run (its mark and play time, not read from the disk each time) */
static struct {
    char path[1024];
    int mine;
    int live; /* (written in this run: not only looked at) */
    uint64_t session;
    long long seconds;
} sNow;

static int readCopy(const char* path, uint8_t* image);

static void mineWrite(const char* path, uint64_t session) {
    char mark[1040];
    FILE* f;
    snprintf(mark, sizeof(mark), "%s" MINE_EXT, path);
    if ((f = openPath(mark, "wb")) != NULL) {
        fprintf(f, "%016llx\n", (unsigned long long)session);
        fclose(f);
    }
}

/* sNow as the disk has that copy */
static void nowRead(const char* path) {
    static uint8_t sOld[PORT_CARD_SLOT_SIZE];
    char mark[1040];
    FILE* f;
    memset(&sNow, 0, sizeof(sNow));
    snprintf(sNow.path, sizeof(sNow.path), "%s", path);
    snprintf(mark, sizeof(mark), "%s" MINE_EXT, path);
    if ((f = openPath(mark, "rb")) != NULL) {
        char line[24] = "";
        PortSaveInfo info;
        sNow.mine = 1;
        if (fgets(line, sizeof(line), f) != NULL) {
            sNow.session = strtoull(line, NULL, 16);
        }
        fclose(f);
        portBgFlush(); /* (whole first) */
        sNow.seconds = readCopy(path, sOld) && portSaveImageInfo(sOld, &info) ? info.seconds : 0;
    }
}

/* the copy at path (dir/key.sav) out of the way of the one coming, under a name of its own; 1 the way is free */
static int setAside(const char* dir, const char* key, const char* path) {
    char kept[96], to[1024], from[1040], other[1040], host[96];
    const time_t now = time(NULL);
    const struct tm* t = localtime(&now);
    char when[24] = "";
    int i;
    FILE* f;
    portBgFlush(); /* (the copy, and its name, whole on the disk) */
    if (exists(path)) {
        strftime(when, sizeof(when), "%Y%m%d-%H%M", t);
        for (i = 1;; i++) {
            if (i == 1) {
                snprintf(kept, sizeof(kept), "%s-%s", key, when);
            } else {
                snprintf(kept, sizeof(kept), "%s-%s-%d", key, when, i);
            }
            snprintf(to, sizeof(to), "%s/%s" COPY_EXT, dir, kept);
            if (!exists(to)) {
                break;
            }
            if (i == 99) {
                return 0;
            }
        }
        /* (what is beside it first: cut off half way, the copy is still where it was) */
        snprintf(from, sizeof(from), "%s" NAME_EXT, path);
        host[0] = '\0';
        if ((f = openPath(from, "rb")) != NULL) {
            host[fread(host, 1, sizeof(host) - 1, f)] = '\0';
            fclose(f);
        }
        snprintf(other, sizeof(other), "%s" NAME_EXT, to);
        if (host[0] != '\0' && (f = openPath(other, "wb")) != NULL) {
            fputs(host, f);
            fclose(f);
        }
        mineWrite(to, 0);
        snprintf(from, sizeof(from), "%s" TAKEN_EXT, path);
        if (exists(from)) { /* (declined for good: not offered again under its new name) */
            snprintf(from, sizeof(from), "%s" TAKEN_EXT, to);
            if ((f = openPath(from, "wb")) != NULL) {
                fclose(f);
            }
        }
        if (!renamePath(path, to)) {
            removePath(other);
            removePath(from);
            snprintf(from, sizeof(from), "%s" TAKEN_EXT, to);
            removePath(from);
            snprintf(from, sizeof(from), "%s" MINE_EXT, to);
            removePath(from);
            return 0;
        }
        portAchievementsCoopCopyAside(key, kept);
        printf("[coop] a copy this player hosted on in stays in Save files (%s): another adventure comes in its place\n",
               when);
        fflush(stdout);
    }
    snprintf(from, sizeof(from), "%s" MINE_EXT, path);
    removePath(from);
    return 1;
}

/* a guest: the host's save as it came; 1 kept (queued for the writer thread, port/bg_write.h: written whole to a
   .new file, then renamed over the last). Written here, the copy's open, write, close and rename held the guest's
   game thread for seconds at a host's room change on a PC whose disk was busy or whose scanner reads each file as it
   closes: online_story 06, 58, 73 (12-21: 2 to 16 s of 20 frames, the host's scenes over before the guest's room
   was up, and once its relay link timed out meanwhile) */
int portCoopCopyWriteAs(const char* hostName, const char* room, const uint8_t* image, size_t n, uint64_t session,
                        int hosting, int played) {
    char dir[768], name[64], code[24], path[1024], key[96];
    PortSaveInfo info;
    if (image == NULL || n != PORT_CARD_SLOT_SIZE || !portSaveImageInfo(image, &info)) {
        return 0; /* (only a save the game reads as one is ever kept) */
    }
    dirPath(dir, sizeof(dir)); /* (its folder made by the writer thread) */
    hostSafe(hostName, name, sizeof(name));
    roomSafe(room, code, sizeof(code));
    snprintf(key, sizeof(key), "%s_%s", name, code);
    snprintf(path, sizeof(path), "%s/%s" COPY_EXT, dir, key);
    if (strcmp(sNow.path, path) != 0) {
        nowRead(path);
    } else if (hosting && session == 0) {
        session = sNow.session; /* (hosted on with the room closed: still that one) */
    }
    if (sNow.mine && (session != sNow.session || (session == 0 && !(hosting && sNow.live)) ||
                      (!hosting && info.seconds + BACK_SECONDS < sNow.seconds))) {
        if (!setAside(dir, key, path)) {
            printf("[coop] the copy this player hosted on in couldn't be moved: the host's save isn't kept this time\n");
            fflush(stdout);
            return 0;
        }
        sNow.mine = 0;
    }
    if (played && !sNow.mine) {
        mineWrite(path, session);
        sNow.mine = 1;
    }
    sNow.live = 1;
    sNow.session = session;
    sNow.seconds = info.seconds;
    portBgReplace(path, (const char*)image, n);
    {
        /* (a new copy is to be offered again, even if an older one of this session was taken) */
        char taken[1040];
        snprintf(taken, sizeof(taken), "%s" TAKEN_EXT, path);
        removePath(taken);
    }
    {
        /* the host's name as it is ("Test Host", not the file's "Test_Host"), for the menus that offer it */
        char named[1040];
        const char* shown = hostName != NULL && hostName[0] != '\0' ? hostName : name;
        snprintf(named, sizeof(named), "%s" NAME_EXT, path);
        portBgReplace(named, shown, strlen(shown));
    }
    return 1;
}

int portCoopCopyWrite(const char* hostName, const char* room, const uint8_t* image, size_t n) {
    return portCoopCopyWriteAs(hostName, room, image, n, 0, 0, 0);
}

/* the room goes back to a host who hasn't this player's play in it: the next save is another adventure's */
void portCoopCopyApart(void) {
    if (sNow.mine) {
        sNow.session = 0;
        sNow.live = 0;
        mineWrite(sNow.path, 0);
    }
}

/* that copy (its file name) is in a save file of the player's now */
static void mineDone(const char* dir, const char* file) {
    char mark[1300];
    snprintf(mark, sizeof(mark), "%s/%s" MINE_EXT, dir, file);
    removePath(mark);
    memset(&sNow, 0, sizeof(sNow));
}

/* a copy's host name as it came (its NAME_EXT beside it); else the file's own up to its last _, without a hash
   (hostOfName); 1 from the file beside it */
static int hostNameOf(const char* dir, const char* file, char* out, size_t cap) {
    char named[1300];
    FILE* f;
    snprintf(named, sizeof(named), "%s/%s" NAME_EXT, dir, file);
    if ((f = openPath(named, "rb")) != NULL) {
        size_t n = fread(out, 1, cap - 1, f);
        fclose(f);
        out[n] = '\0';
        n = strlen(out);
        while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == '\r')) {
            out[--n] = '\0';
        }
        if (out[0] != '\0') {
            return 1;
        }
    }
    hostOfName(file, out, cap);
    return 0;
}

/* the copy at path a save the game reads (into image): 1 */
static int readCopy(const char* path, uint8_t* image) {
    PortSaveInfo info;
    size_t n;
    FILE* f = openPath(path, "rb");
    if (f == NULL) {
        return 0;
    }
    n = fread(image, 1, PORT_CARD_SLOT_SIZE, f);
    fclose(f);
    return n == PORT_CARD_SLOT_SIZE && portSaveImageInfo(image, &info);
}

/* a copy fit to offer: not taken, and readable (one short or damaged never hides the older ones behind it) */
static int offerable(const char* path, const char* taken) {
    static uint8_t sCheck[PORT_CARD_SLOT_SIZE];
    return !exists(taken) && readCopy(path, sCheck);
}

/* the copy portCoopCopyPending offered last (its file name): the one Done marks taken, whatever came since */
static char sOffered[512];

/* the newest copy not taken yet: its file name (in <user>/coop), 0 none */
static int newest(char* out, size_t cap) {
    char dir[768], path[1024], taken[1040];
    int found = 0;
    portBgFlush(); /* (a copy still being written by the writer thread: whole first) */
#ifdef _WIN32
    wchar_t w[1024];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    FILETIME best = {0, 0};
    dirPath(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/*" COPY_EXT, dir);
    if (!widen(path, w, 1024) || (h = FindFirstFileW(w, &fd)) == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        char name[512];
        if (WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof(name), NULL, NULL) <= 0) {
            continue;
        }
        snprintf(taken, sizeof(taken), "%s/%s" TAKEN_EXT, dir, name);
        snprintf(path, sizeof(path), "%s/%s", dir, name);
        if ((found && CompareFileTime(&fd.ftLastWriteTime, &best) <= 0) || !offerable(path, taken)) {
            continue;
        }
        best = fd.ftLastWriteTime;
        snprintf(out, cap, "%s", name);
        found = 1;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR* d;
    struct dirent* e;
    time_t best = 0;
    dirPath(dir, sizeof(dir));
    if ((d = opendir(dir)) == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        struct stat st;
        const size_t len = strlen(e->d_name);
        if (len < 5 || strcmp(e->d_name + len - 4, COPY_EXT) != 0) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        snprintf(taken, sizeof(taken), "%s" TAKEN_EXT, path);
        if (stat(path, &st) != 0 || (found && st.st_mtime <= best) || !offerable(path, taken)) {
            continue;
        }
        best = st.st_mtime;
        snprintf(out, cap, "%s", e->d_name);
        found = 1;
    }
    closedir(d);
#endif
    return found;
}

int portCoopCopyPending(char* hostName, size_t cap, uint8_t* image) {
    char name[512], dir[768], path[1300];
    if (portStateSyncCoopGuest() || !newest(name, sizeof(name))) {
        return 0; /* (playing together now: offered once it's over) */
    }
    dirPath(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    if (image != NULL && !readCopy(path, image)) {
        return 0;
    }
    snprintf(sOffered, sizeof(sOffered), "%s", name);
    if (hostName != NULL && cap > 0) {
        hostNameOf(dir, name, hostName, cap);
    }
    return 1;
}

/* the copy offered last if it's still there and not taken, else the newest: its file name */
static int offered(char* out, size_t cap) {
    char dir[768], path[1300], taken[1310];
    if (sOffered[0] != '\0') {
        dirPath(dir, sizeof(dir));
        snprintf(path, sizeof(path), "%s/%s", dir, sOffered);
        snprintf(taken, sizeof(taken), "%s" TAKEN_EXT, path);
        if (exists(path) && !exists(taken)) {
            snprintf(out, cap, "%s", sOffered);
            return 1;
        }
    }
    return newest(out, cap);
}

/* ---- a guest's own game, as it was when the host's world came (statesync_party_pc.inc) ---- */

/* kept in memory: the end window's "Back to your own adventure" (warp_pc.c's portWarpFrame) goes back to it, never to
   the card's older save. Never written to the card by itself: a save is the player's to make */
BOOL portCardSnapshot(void* image);                      /* cardmgr.c */
BOOL portCardLoadSlotImage(s32 slot, const void* image); /* cardmgr.c */
BOOL portCardSlotHold(s32 slot, int keep);               /* cardmgr.c */
void portContinueGame(s32 slot);                         /* seq_load.c */
void portAreaMapsLatestNext(void);                       /* area_maps.h */
void portCoopNotice(const char* english);                /* second_player_pc.c */
extern char gPortLoadAtEntrance[16];                     /* seq_mapchange.c */

static OSTime cardTime(int slot) {
    const CardData* card = cardGetFilePtr();
    return card != NULL ? card->saves[slot].data.global.saveTime : 0;
}

static struct {
    uint8_t image[PORT_CARD_SLOT_SIZE];
    int kept, slot, unsaved;
    OSTime cardTime;   /* the card's save in that file then */
    OSTime at;         /* and when it was kept, by the clock a save is dated with */
    char entrance[16]; /* made inside a house: back at its room's entrance ("" where it was made) */
    char name[PORT_PLAY_FILE_NAME]; /* its file's, for one with no id yet (port/play_mark.h) */
    int copy;      /* a save warp's play, with file 4 only borrowed (portFileCopy): never that file's own */
    char id[80];   /* its file's id, as the card's slot had it ("" none) */
    unsigned play; /* and its number (portFilePlayNumber) */
    int back;      /* gone back to: what is played since is an ordinary game */
} sOwn;

/* that file saved since it was kept (the save is the newer one). The time alone changes too as the card is read for the
   first time, at the title's files after the launcher's Continue */
static int ownSaved(void) {
    return !sOwn.copy && sOwn.cardTime != cardTime(sOwn.slot) && cardTime(sOwn.slot) > sOwn.at;
}

/* The game kept here won't come back by itself (its file was replaced, or it was a save warp's and file 4 is played, or
   another game is): what wasn't saved of it goes into Save files, as a file of its own, and the player is told. 1 so */
static int ownAway(const char* why) {
    if (!sOwn.kept || !sOwn.unsaved || sOwn.back || ownSaved()) {
        return 0;
    }
    if (gPortCardKeepGame == NULL || !gPortCardKeepGame(sOwn.slot, sOwn.image)) {
        printf("[coop] file %d: the game this player left to play online couldn't be kept in Save files (%s)\n",
               sOwn.slot + 1, why);
        fflush(stdout);
        return 0;
    }
    sOwn.kept = 0;
    portCoopNotice("The game you left to play online is in Save files.");
    printf("[coop] file %d: the game this player left to play online put into Save files (%s)\n", sOwn.slot + 1, why);
    fflush(stdout);
    return 1;
}

int portCoopOwnKeep(int slot, int unsaved, const char* entrance) {
    static uint8_t sNew[PORT_CARD_SLOT_SIZE];
    if (slot < 0 || slot > 3 || !portCardSnapshot(sNew)) {
        return 0; /* (a jump, a pipe...: the one from a moment before stays) */
    }
    if (sOwn.play != portFilePlayNumber()) {
        (void)ownAway("another game goes online");
    }
    memcpy(sOwn.image, sNew, sizeof(sOwn.image));
    sOwn.kept = 1;
    sOwn.back = 0;
    sOwn.copy = portFileCopy();
    sOwn.play = portFilePlayNumber();
    portCardSlotId(slot, sOwn.id, sizeof(sOwn.id));
    sOwn.slot = slot;
    sOwn.unsaved = unsaved;
    sOwn.cardTime = cardTime(slot);
    sOwn.at = (OSTime)portLockstepClock();
    snprintf(sOwn.name, sizeof(sOwn.name), "%s", portFilePlayName());
    sOwn.entrance[0] = '\0';
    if (entrance != NULL) {
        snprintf(sOwn.entrance, sizeof(sOwn.entrance), "%s", entrance[0] != '\0' ? entrance : "*");
    }
    return 1;
}

int portCoopOwnKept(int slot) {
    char id[80];
    if (!sOwn.kept || slot < 0 || slot > 3 || sOwn.slot != slot) {
        return 0;
    }
    if (sOwn.copy) {
        return 1; /* (whatever file 4 on the card is: it comes back as the save warp's, portCoopOwnLoad) */
    }
    /* (never put back behind a save made since, nor into another file's place: its id tells the two apart, a copied file
       has the older time) */
    portCardSlotId(slot, id, sizeof(id));
    return strcmp(id, sOwn.id) == 0 && !ownSaved();
}

/* the file select writes another save into slot (Copy, Erase, a backup or a co-op copy put there: cardmgr.c), before it
   does: the game kept of the file there before is no longer that slot's, though a backup has the same id */
void portCoopOwnReplaced(int slot) {
    if (sOwn.kept && !sOwn.copy && sOwn.slot == slot) {
        (void)ownAway("its file is replaced");
        sOwn.kept = 0;
    }
}

/* a file is loaded (portStateSyncHostWorldGone), slot the one it plays as: the kept game is over with if it is that one,
   and else it isn't left to memory alone, where the end of the program took it without a word */
void portCoopOwnFileLoaded(int slot) {
    if (sOwn.kept && slot >= 0 && !ownAway("another game is played") && (sOwn.back || sOwn.slot == slot)) {
        sOwn.kept = 0;
    }
}

/* the file whose game is kept, -1 none */
int portCoopOwnSlot(void) {
    return portCoopOwnKept(sOwn.slot) ? sOwn.slot : -1;
}

int portCoopOwnUnsaved(int slot) {
    return portCoopOwnKept(slot) && sOwn.unsaved;
}

/* the file select's continue (seq_load.c), around its load: the file whose game is kept here with progress not saved yet
   (a Game Over while hosting a room taken over, then the title) comes back as it was kept, not as last saved. Never a
   save warp's: file 4 is the player's own there, and the warp's game taken for it was saved over it by the next autosave.
   1: After follows it */
int portCoopOwnFileSelect(int slot) {
    if (!portCoopOwnUnsaved(slot) || sOwn.copy || !portCardSlotHold(slot, 1)) {
        return 0;
    }
    if (!portCardLoadSlotImage(slot, sOwn.image)) {
        portCardSlotHold(slot, 0);
        return 0;
    }
    portFileInPlayNamed(sOwn.name);
    sOwn.back = 1;
    return 1;
}

void portCoopOwnFileSelectAfter(int slot) {
    portCardSlotHold(slot, 0);
    if (sOwn.entrance[0] != '\0') {
        snprintf(gPortLoadAtEntrance, sizeof(gPortLoadAtEntrance), "%s", sOwn.entrance);
    }
    portAreaMapsLatestNext(); /* (newer than the card's save: area_maps.h) */
    portCoopNotice("Your own adventure, as you left it to play online.");
    printf("[coop] file %d: this player's own game as it was kept, newer than its save\n", slot + 1);
    fflush(stdout);
}

int portCoopOwnLoad(int slot) {
    int ok;
    if (!portCoopOwnKept(slot) || !portCardSlotHold(slot, 1)) {
        return 0;
    }
    ok = portCardLoadSlotImage(slot, sOwn.image);
    if (ok) {
        portFileInPlayCopy(sOwn.copy); /* (the title's files may have read the card since: file 4's own is there then) */
        portFileInPlayNamed(sOwn.name);
        sOwn.back = 1;
        portContinueGame(slot); /* (the slot is in the game at once; the room loads after) */
        if (sOwn.entrance[0] != '\0') {
            snprintf(gPortLoadAtEntrance, sizeof(gPortLoadAtEntrance), "%s", sOwn.entrance);
        }
    }
    if (!ok || !sOwn.copy) { /* (a save warp's stays in the slot in memory, as its load leaves it: warp_pc.c) */
        portCardSlotHold(slot, 0); /* (the card's own file as it was) */
    }
    return ok;
}

void portCoopOwnDrop(void) {
    sOwn.kept = 0;
}

/* the copy's name without ".sav" (<host>_<room>, as portCoopCopyWrite names it): the guest's achievements' record */
void portCoopCopyKey(const char* hostName, const char* room, char* out, size_t cap) {
    char name[64], code[24];
    hostSafe(hostName, name, sizeof(name));
    roomSafe(room, code, sizeof(code));
    snprintf(out, cap, "%s_%s", name, code);
}

/* the copy offered now (portCoopCopyPending's), by that name; 0 none */
int portCoopCopyPendingKey(char* out, size_t cap) {
    char name[512];
    size_t len;
    if (!offered(name, sizeof(name))) {
        return 0;
    }
    len = strlen(name);
    if (len > 4 && strcmp(name + len - 4, COPY_EXT) == 0) {
        name[len - 4] = '\0';
    }
    snprintf(out, cap, "%s", name);
    return 1;
}

void portCoopCopyKept(void) {
    char name[512], dir[768];
    if (offered(name, sizeof(name))) {
        dirPath(dir, sizeof(dir));
        mineDone(dir, name);
        portCoopCopyDone();
    }
}

void portCoopCopyDone(void) {
    char name[512], dir[768], taken[1300];
    FILE* f;
    if (!offered(name, sizeof(name))) {
        return;
    }
    dirPath(dir, sizeof(dir));
    snprintf(taken, sizeof(taken), "%s/%s" TAKEN_EXT, dir, name);
    f = openPath(taken, "wb");
    if (f != NULL) {
        fclose(f);
    }
}

/* ---- every copy kept (the Save files page's Co-op copies) ---- */

static void infoFor(const char* dir, const char* name, long long mtime, int taken, PortCoopCopyInfo* out) {
    const char* us = strrchr(name, '_');
    memset(out, 0, sizeof(*out));
    snprintf(out->file, sizeof(out->file), "%s", name);
    hostNameOf(dir, name, out->host, sizeof(out->host));
    if (us != NULL) {
        snprintf(out->room, sizeof(out->room), "%s", us + 1);
        if (strlen(out->room) > 4 && !strcmp(out->room + strlen(out->room) - 4, COPY_EXT)) {
            out->room[strlen(out->room) - 4] = '\0';
        }
    }
    {
        char mark[1300];
        snprintf(mark, sizeof(mark), "%s/%s" MINE_EXT, dir, name);
        out->mine = exists(mark);
    }
    out->mtime = mtime;
    out->taken = taken;
}

int portCoopCopyList(PortCoopCopyInfo* out, int max) {
    char dir[768], path[1024], taken[1040];
    int n = 0, i, j;
    portBgFlush(); /* (a copy still being written by the writer thread: whole first) */
    if (out == NULL || max <= 0) {
        return 0;
    }
#ifdef _WIN32
    wchar_t w[1024];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    dirPath(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/*" COPY_EXT, dir);
    if (!widen(path, w, 1024) || (h = FindFirstFileW(w, &fd)) == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        char name[512];
        ULARGE_INTEGER t;
        PortCoopCopyInfo item;
        long long mtime;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof(name), NULL, NULL) <= 0 ||
            strlen(name) >= sizeof(out[0].file)) {
            continue;
        }
        snprintf(taken, sizeof(taken), "%s/%s" TAKEN_EXT, dir, name);
        t.LowPart = fd.ftLastWriteTime.dwLowDateTime;
        t.HighPart = fd.ftLastWriteTime.dwHighDateTime;
        mtime = (long long)(t.QuadPart / 10000000ull) - 11644473600ll;
        infoFor(dir, name, mtime, exists(taken), &item);
        if (n < max) {
            out[n++] = item;
            for (j = n - 1; j > 0 && out[j].mtime > out[j - 1].mtime; j--) {
                PortCoopCopyInfo tmp = out[j];
                out[j] = out[j - 1];
                out[j - 1] = tmp;
            }
        } else if (mtime > out[max - 1].mtime) {
            out[max - 1] = item;
            for (j = max - 1; j > 0 && out[j].mtime > out[j - 1].mtime; j--) {
                PortCoopCopyInfo tmp = out[j];
                out[j] = out[j - 1];
                out[j - 1] = tmp;
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR* d;
    struct dirent* e;
    dirPath(dir, sizeof(dir));
    if ((d = opendir(dir)) == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        struct stat st;
        PortCoopCopyInfo item;
        const size_t len = strlen(e->d_name);
        if (len < 5 || strcmp(e->d_name + len - 4, COPY_EXT) != 0 || len >= sizeof(out[0].file)) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        snprintf(taken, sizeof(taken), "%s" TAKEN_EXT, path);
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
            continue;
        }
        infoFor(dir, e->d_name, (long long)st.st_mtime, exists(taken), &item);
        if (n < max) {
            out[n++] = item;
            for (j = n - 1; j > 0 && out[j].mtime > out[j - 1].mtime; j--) {
                PortCoopCopyInfo tmp = out[j];
                out[j] = out[j - 1];
                out[j - 1] = tmp;
            }
        } else if (item.mtime > out[max - 1].mtime) {
            out[max - 1] = item;
            for (j = max - 1; j > 0 && out[j].mtime > out[j - 1].mtime; j--) {
                PortCoopCopyInfo tmp = out[j];
                out[j] = out[j - 1];
                out[j - 1] = tmp;
            }
        }
    }
    closedir(d);
#endif
    (void)i;
    return n;
}

/* one copy's slot image (a file name from the list, never a path); 1 read and a save */
int portCoopCopyRead(const char* file, uint8_t* image) {
    char dir[768], path[1300];
    PortSaveInfo info;
    FILE* f;
    size_t n;
    portBgFlush(); /* (a copy still being written by the writer thread: whole first) */
    if (file == NULL || strchr(file, '/') != NULL || strchr(file, '\\') != NULL || strstr(file, "..") != NULL) {
        return 0;
    }
    dirPath(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    if ((f = openPath(path, "rb")) == NULL) {
        return 0;
    }
    n = fread(image, 1, PORT_CARD_SLOT_SIZE, f);
    fclose(f);
    return n == PORT_CARD_SLOT_SIZE && portSaveImageInfo(image, &info);
}

void portCoopCopyMarkTaken(const char* file) {
    char dir[768], taken[1300];
    FILE* f;
    portBgFlush(); /* (a copy still being written by the writer thread: whole first) */
    if (file == NULL || strchr(file, '/') != NULL || strchr(file, '\\') != NULL) {
        return;
    }
    dirPath(dir, sizeof(dir));
    snprintf(taken, sizeof(taken), "%s/%s" TAKEN_EXT, dir, file);
    if ((f = openPath(taken, "wb")) != NULL) {
        fclose(f);
    }
    mineDone(dir, file);
}

int portCoopCopyDelete(const char* file) {
    char dir[768], path[1300], taken[1320];
    portBgFlush(); /* (a copy still being written by the writer thread: whole first) */
    if (file == NULL || strchr(file, '/') != NULL || strchr(file, '\\') != NULL || strstr(file, "..") != NULL) {
        return 0;
    }
    dirPath(dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/%s", dir, file);
    snprintf(taken, sizeof(taken), "%s" TAKEN_EXT, path);
    removePath(taken);
    snprintf(taken, sizeof(taken), "%s" NAME_EXT, path);
    removePath(taken);
    removePath(path);
    if (!exists(path)) {
        mineDone(dir, file);
    }
    return !exists(path);
}
