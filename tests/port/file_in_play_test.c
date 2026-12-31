/* Is a save file really in play (port/include/port/file_in_play.h): each way a game starts, in the order of the
 * frame's own calls. The title comes up, then a file is loaded at it (a test's $TTYD_MAP boot and a save warp do so
 * before the frame's look at the sequence, or after it, or some frames later): it stays in play. The opening is no file. */
#include "port/file_in_play.h"
#include "driver/seqdrv.h"
#include "mario/mariost.h"
#include "port/play_mark.h"
#include <stdio.h>
#include <string.h>

static GlobalWork sWork;
GlobalWork* gp = &sWork;
static SequenceType sSeq;
static int sStory, sFails;

SequenceType seqGetSeq(void) { return sSeq; }
s32 swStoryPeek(void) { return sStory; }
static int sRoom, sWorld, sReplay; /* an online room open; the host's world here; 1 recording, 2 playing a replay */
void portWarpFromSaved(void) {}
int portStateSyncOn(void) { return sRoom; }
int portStateSyncCopyHeld(void) { return sWorld; }
int portReplayActive(void) { return sReplay != 0; }
int portReplayApart(void) { return sReplay == 2; }
int portTitleTempFile(void) { return 0; }
/* what a load is (practice_pc.c, warp_pc.c), and the slots' blocks (cardsave_pc.c) */
static int sLoads, sTaint, sRead, sRecords;
static char sBlock[4][64];
static const char *sId, *sWas = ""; /* the block of the save played, its lines (NULL: sBlock's) */
int portPracticeFileLoads(void) { return sLoads; }
void portPracticeTaint(void) { sTaint = 1; }
void portPracticeFileLoaded(void) {
    sLoads++;
    sTaint = 0;
    portFileInPlayLoaded();
}
const char* portCardSlotExtra(int slot) {
    static char text[128];
    if (sId == NULL) {
        return slot >= 0 && slot < 4 ? sBlock[slot] : "";
    }
    snprintf(text, sizeof(text), "pcx1\nid=%s\n%s%s\n", sId, sWas[0] != '\0' ? "was=" : "", sWas);
    return text;
}
void portCardSlotExtraSet(int slot, const char* text) { snprintf(sBlock[slot], sizeof(sBlock[slot]), "%s", text); }
void portCardExtraKeepNext(int slot) { (void)slot; }
void portCardExtraLoaded(int slot) { sRead = slot; }
int portCardBlockId(const char* block, char* out, int size) {
    const char* at = strstr(block, "\nid=");
    return snprintf(out, (size_t)size, "%.*s", at != NULL ? (int)strcspn(at + 4, "\n") : 0, at != NULL ? at + 4 : "");
}
int portCardSlotId(int slot, char* out, int size) { return portCardBlockId(portCardSlotExtra(slot), out, size); }
/* the shared storage's part of a state (shared_storage_pc.c; the save checker's orders play it) */
static int sStored;
void portSharedStorageStateTake(PortSharedStorageState* s, unsigned file) { s->boxCount = (int)file; }
void portSharedStorageStatePut(const PortSharedStorageState* s, unsigned file) { sStored += s->boxCount == (int)file; }
static int recordsLoad(int slot) {
    sRecords = slot;
    return 0;
}

static void check(const char* what, int is, int want) {
    if (is != want) {
        printf("file_in_play_test: FAILED: %s: %d, not %d\n", what, is, want);
        sFails++;
    }
}
static void frame(SequenceType seq) {
    sSeq = seq;
    portFileInPlayFrame();
}
/* the program's start up to the title, the frames before it seen */
static void start(void) {
    frame(SEQ_LOGO);
    frame(SEQ_LOGO);
}
static void played(const char* what) {
    frame(SEQ_MAP_CHANGE);
    frame(SEQ_GAME);
    check(what, portFileInPlay(), 1);
    check("  and it isn't the opening", portGameOpening(), 0);
    frame(SEQ_BATTLE);
    frame(SEQ_GAME);
    check("  still after a battle", portFileInPlay(), 1);
}

/* --- Which file a play is of (port/play_mark.h), for the states. A save is loaded as the game loads one: into its slot,
 * with its time and count, its block's id and "was", the name put beside it and whether it is a warp's. --- */
typedef struct Save {
    char id[16], was[48];
    int at, count; /* its time (seconds) and count */
} Save;
static int sTime = 1000;
static Save sPlayed; /* the save played: its block's lines */

static unsigned loadSave(const Save* s, int slot, const char* name, int copy) {
    sPlayed = *s;
    sId = sPlayed.id;
    sWas = sPlayed.was;
    sStory = 100;
    gp->lastSlot = gp->saveSlot = slot;
    gp->saveTime = (OSTime)s->at * OS_TIMER_CLOCK;
    gp->saveCount = s->count;
    frame(SEQ_TITLE);
    portFileInPlayCopy(copy);
    portFileInPlayNamed(name);
    portFileInPlayLoaded();
    frame(SEQ_GAME);
    return portFilePlayNumber();
}
/* what quick resume, a crash-safe snapshot or a practice state makes of the game as it is, and the name beside it */
static Save snapshot(char name[48]) {
    Save s = sPlayed;
    s.at = ++sTime;
    s.count = gp->saveCount + 1;
    snprintf(name, 48, "%s", portFilePlayName());
    return s;
}
/* a Save Block: the first save here gives a file its id (save_files.cpp's extraForSave), a copy one of its own */
static Save saved(int copy) {
    static int sIds;
    gp->saveTime = (OSTime)++sTime * OS_TIMER_CLOCK;
    gp->saveCount++;
    portFileInPlaySaved(gp->saveSlot, sTime, gp->saveCount);
    if (sPlayed.id[0] == '\0' || copy) {
        snprintf(sPlayed.was, sizeof(sPlayed.was), "%s", portFilePlayName());
        snprintf(sPlayed.id, sizeof(sPlayed.id), "s%d", ++sIds);
    }
    sPlayed.at = sTime;
    sPlayed.count = gp->saveCount;
    frame(SEQ_GAME);
    return sPlayed;
}
static Save cardSave(const char* id) {
    Save s;
    memset(&s, 0, sizeof(s));
    snprintf(s.id, sizeof(s.id), "%s", id);
    s.at = sTime += 100;
    s.count = 3;
    return s;
}

static void noIdFiles(void) {
    char name[48], p1Name[48], p2Name[48], again[48];
    Save card = cardSave(""), four = cardSave(""), snap, p1, p2, later;
    unsigned own, warp, real;

    /* the card's file, then Continue of it, and a crash-safe snapshot: the same; and the other way round */
    own = loadSave(&card, 0, "", 0);
    snap = snapshot(name);
    check("no id: Continue after the file select", loadSave(&snap, 0, name, 0) == own, 1);
    snap = snapshot(name);
    check("no id: a snapshot made in that", loadSave(&snap, 0, name, 0) == own, 1);
    check("no id: the file select after Continue", loadSave(&card, 0, "", 0) == own, 1);
    card = cardSave("");
    snprintf(name, sizeof(name), "%d:%d", card.at, card.count); /* (what an earlier run put beside it) */
    snap = card;
    snap.at = ++sTime;
    snap.count++;
    own = loadSave(&snap, 0, name, 0);
    check("no id: Continue first, then the file select", loadSave(&card, 0, "", 0) == own, 1);
    check("no id: and Continue again", loadSave(&snap, 0, name, 0) == own, 1);
    check("no id: another file put in that slot", loadSave(&four, 0, "", 0) != own, 1);
    check("no id: the same save in another slot", loadSave(&card, 1, "", 0) != own, 1);

    /* its practice states: one file's between them, never the real one's; either first */
    check("no id: itself again", loadSave(&card, 0, "", 0) == own, 1);
    p1 = snapshot(p1Name);
    p2 = snapshot(p2Name);
    warp = loadSave(&p1, 3, p1Name, PORT_FILE_BORROWS);
    check("no id: a practice state isn't the file itself", warp != own, 1);
    check("no id: another practice state of it", loadSave(&p2, 3, p2Name, PORT_FILE_BORROWS) == warp, 1);
    check("no id: the first again", loadSave(&p1, 3, p1Name, PORT_FILE_COPY) == warp, 1);
    later = snapshot(again);
    check("no id: a practice state made in one", loadSave(&later, 3, again, PORT_FILE_BORROWS) == warp, 1);
    check("no id: the file itself after them", loadSave(&card, 0, "", 0) == own, 1);

    /* a save warp and the real file 4, of the very same save; two save warps of two files */
    real = loadSave(&four, 3, "", 0);
    warp = loadSave(&four, 3, "", PORT_FILE_BORROWS);
    check("no id: a save warp of file 4's own save", warp != real, 1);
    check("no id: it again", loadSave(&four, 3, "", PORT_FILE_BORROWS) == warp, 1);
    check("no id: a save warp of another", loadSave(&card, 3, "", PORT_FILE_BORROWS) != warp, 1);
    check("no id: the real file 4 again", loadSave(&four, 3, "", 0) == real, 1);

    /* the first save gives it an id: the same file, and so is what was made of it before */
    own = loadSave(&card, 0, "", 0);
    later = saved(0);
    check("its first save", portFilePlayNumber() == own, 1);
    check("  loaded from the card", loadSave(&later, 0, "", 0) == own, 1);
    check("  Continue of before it", loadSave(&snap, 0, name, 0) == own, 1);
    warp = loadSave(&p1, 3, p1Name, PORT_FILE_BORROWS);
    (void)loadSave(&later, 0, "", 0);
    p2 = snapshot(p2Name);
    check("  practice states of before and after it", loadSave(&p2, 3, p2Name, PORT_FILE_BORROWS) == warp, 1);

    /* the same in a run that starts after it: known by the block's "was" */
    card = cardSave("");
    snprintf(name, sizeof(name), "%d:%d", card.at, card.count);
    snap = card;
    snap.at = ++sTime;
    snprintf(card.id, sizeof(card.id), "later");
    snprintf(card.was, sizeof(card.was), "%s", name);
    card.at = ++sTime;
    own = loadSave(&snap, 0, name, 0);
    check("an old snapshot, then the file saved since", loadSave(&card, 0, "", 0) == own, 1);

    /* a state put back leaves the number; a save nobody knows the time of is a file of its own; none at the title */
    portFilePlayNumberKeep(real);
    check("a state of its put back", portFilePlayNumber() == real, 1);
    memset(&card, 0, sizeof(card));
    own = loadSave(&card, 0, "", 0);
    check("nothing known of it", loadSave(&card, 0, "", 0) != own, 1);
    frame(SEQ_TITLE);
    portFilePlayNumberKeep(own);
    check("none at the title", portFilePlayNumber() == 1, 1);
}

static void withIds(void) {
    char name[48];
    Save one = cardSave("one"), four = cardSave("four"), p, over;
    unsigned own = loadSave(&one, 0, "", 0), warp, real;
    p = snapshot(name);
    /* the find: a state made in a practice state of file 1 went into file 1, whose next save then went over file 4 */
    warp = loadSave(&p, 3, name, PORT_FILE_BORROWS);
    check("a practice state of file 1 isn't file 1", warp != own, 1);
    check("nor without the name beside it", loadSave(&p, 3, "", PORT_FILE_BORROWS) == warp, 1);
    check("file 1 after it", loadSave(&one, 0, "", 0) == own, 1);
    check("Continue of file 1", loadSave(&p, 0, name, 0) == own, 1);
    real = loadSave(&four, 3, "", 0);
    check("a backup of file 4 as a save warp", loadSave(&four, 3, "", PORT_FILE_BORROWS) != real, 1);
    /* saved at a Save Block it is file 4 from then on; the next load of the same practice state isn't */
    check("the practice state again", loadSave(&p, 3, name, PORT_FILE_BORROWS) == warp, 1);
    over = saved(1);
    check("saved over file 4", portFilePlayNumber() == warp, 1);
    check("  file 4 from the card", loadSave(&over, 3, "", 0) == warp, 1);
    check("  the practice state once more", loadSave(&p, 3, name, PORT_FILE_BORROWS) != warp, 1);
    check("  the file 4 from before", loadSave(&four, 3, "", 0) != warp, 1);
    check("  file 1", loadSave(&one, 0, "", 0) == own, 1);
}

/* Any order of all of it, against what each play really is. A play is a number of its own (truth); a practice state is
 * of a file, and all plays of one file's are one until one is saved over file 4. */
static unsigned sSeed = 1;
static int rnd(int n) {
    sSeed = sSeed * 1103515245u + 12345u;
    return (int)((sSeed >> 16) % (unsigned)n);
}
static void anyOrder(void) {
    int round, step, i, bad = 0, fitted = 0;
    for (round = 0; round < 4000 && !bad; round++) {
        struct { Save s; int truth; } card[4];
        struct { Save s; char name[48]; int truth, there; } resume[4], practice[6];
        struct { unsigned number; int truth; } state[12];
        int warpOf[64], next = 4, truth = 0, copy = 0, of = 0, states = 0, practices = 0;
        memset(resume, 0, sizeof(resume));
        memset(warpOf, 0, sizeof(warpOf));
        sSeed = (unsigned)round * 7919u + 1;
        for (i = 0; i < 4; i++) {
            char id[16];
            snprintf(id, sizeof(id), "r%d_%d", round, i);
            card[i].s = cardSave(rnd(2) ? id : "");
            card[i].truth = i;
        }
        (void)loadSave(&card[0].s, 0, "", 0);
        for (step = 0; step < 30 && !bad; step++) {
            const int k = rnd(4), what = rnd(8);
            if (what == 0) {
                (void)loadSave(&card[k].s, k, "", 0);
                truth = of = card[k].truth;
                copy = 0;
            } else if (what == 1 && resume[k].there) {
                (void)loadSave(&resume[k].s, k, resume[k].name, 0);
                truth = of = resume[k].truth;
                copy = 0;
            } else if (what == 2 && practices > 0) {
                i = rnd(practices);
                (void)loadSave(&practice[i].s, 3, practice[i].name, PORT_FILE_BORROWS);
                of = practice[i].truth;
                if (warpOf[of] == 0) {
                    warpOf[of] = next++;
                }
                truth = warpOf[of];
                copy = 1;
            } else if (what == 3) {
                const int slot = gp->saveSlot;
                card[slot].s = saved(copy);
                if (copy) {
                    warpOf[of] = 0;
                    resume[slot].there = 0; /* (portResumeForget: its file is gone) */
                    of = truth;
                }
                card[slot].truth = truth;
                copy = 0;
            } else if (what == 4 && !copy) {
                i = gp->saveSlot;
                resume[i].s = snapshot(resume[i].name);
                resume[i].truth = truth;
                resume[i].there = 1;
            } else if (what == 5 && practices < 6) {
                practice[practices].s = snapshot(practice[practices].name);
                practice[practices++].truth = of;
            } else if (what == 7 && rnd(3) == 0 && k != gp->saveSlot) {
                /* the file select's Copy, at the title: a file of its own with the same save */
                i = (k + 1 + rnd(3)) % 4;
                if (i == gp->saveSlot || next >= 60) {
                    continue;
                }
                card[i] = card[k];
                snprintf(card[i].s.id, sizeof(card[i].s.id), "c%d_%d", round, next);
                card[i].s.was[0] = '\0';
                card[i].truth = next++;
                resume[i].there = 0;
            } else if (what == 6 && states < 12) {
                state[states].number = portFilePlayNumber();
                state[states++].truth = truth;
            }
            for (i = 0; i < states; i++) {
                const int fits = state[i].number == portFilePlayNumber();
                if (fits != (state[i].truth == truth)) {
                    printf("file_in_play_test: round %d, step %d (%d): a state of play %d in play %d %s\n", round, step,
                           what, state[i].truth, truth, fits ? "goes in" : "is refused");
                    bad = 1;
                }
                fitted += fits;
            }
        }
    }
    check("any order", bad, 0);
    check("any order: states went in", fitted > 1000, 1);
}

int main(void) {
    int seen = 0;
    gp->lastSlot = 0;

    /* the opening's storybook: a game with no file, at the start and again after the title has waited */
    start();
    frame(SEQ_GAME);
    check("the opening at the start", portFileInPlay(), 0);
    check("  is the opening", portGameOpening(), 1);
    frame(SEQ_TITLE);
    frame(SEQ_GAME);
    check("the opening after the title waited", portFileInPlay(), 0);

    /* loaded on the title's first frame, before the frame's look (a test's map boot: trace_pc.c) */
    sStory = 100;
    start();
    sSeq = SEQ_TITLE;
    portFileInPlayLoaded();
    portFileInPlayFrame();
    check("not in play while the title is still up", portFileInPlay(), 0);
    played("loaded on the title's first frame, before the look");

    /* the same after the look (a save warp, quick resume: warp_pc.c) */
    start();
    frame(SEQ_TITLE);
    portFileInPlayLoaded();
    played("loaded on the title's first frame, after the look");

    /* with title frames before and after it */
    start();
    frame(SEQ_TITLE);
    frame(SEQ_TITLE);
    portFileInPlayLoaded();
    frame(SEQ_TITLE);
    frame(SEQ_TITLE);
    played("loaded at a title that has been up, a few frames before its map change");

    /* a map boot over the opening */
    start();
    frame(SEQ_GAME);
    portFileInPlayLoaded();
    portFileInPlayFrame();
    played("loaded over the opening");

    /* the file select: loaded as it is left, after the look (practice_pc.c) */
    start();
    frame(SEQ_TITLE);
    frame(SEQ_LOAD);
    check("the file select", portFileInPlay(), 0);
    frame(SEQ_MAP_CHANGE);
    portFileInPlayLoaded();
    check("loaded from the file select, its first frame", portFileInPlay(), 1);
    played("loaded from the file select");

    /* another file loaded while one is played (chapter select, a save warp, the own file after online) */
    portFileInPlayLoaded();
    played("loaded from the field");

    /* back to the title, by way of a map change too: no file; the opening after it neither */
    frame(SEQ_MAP_CHANGE);
    frame(SEQ_TITLE);
    check("the title after a game", portFileInPlay(), 0);
    frame(SEQ_GAME);
    check("the opening after a game", portFileInPlay(), 0);
    check("  is the opening", portGameOpening(), 1);
    frame(SEQ_TITLE);
    frame(SEQ_LOAD);
    frame(SEQ_TITLE);
    frame(SEQ_GAME);
    check("the opening after the file select was left", portFileInPlay(), 0);

    /* a borrowed file 4 (a warp's): played, with records of its own, and never saved by itself; the next load is */
    gPortSlotRecordsLoad = recordsLoad;
    frame(SEQ_TITLE);
    gp->lastSlot = gp->saveSlot = 3;
    portFileInPlayCopy(PORT_FILE_BORROWS);
    portFileInPlayLoaded();
    played("a borrowed file");
    check("  not saved by itself", portFileOwn(), 0);
    check("  borrowed", portFileCopy(), PORT_FILE_BORROWS);
    check("  its records asked for", sRecords, 3);
    portFileInPlaySaving(1);
    check("  a save elsewhere leaves it", portFileCopy(), PORT_FILE_BORROWS);
    portFileInPlayLoaded();
    check("the next one is", portFileOwn(), 1);
    portFileInPlayCopy(PORT_FILE_BORROWS);
    portFileInPlayLoaded();
    portFileInPlaySaving(3);
    check("a borrowed one the player saved there: its own", portFileOwn(), 1);
    portFileInPlayCopy(PORT_FILE_COPY);
    check("a copy's load, before it counts", portFileCopyLoading(), PORT_FILE_COPY);
    portFileInPlayLoaded();
    check("a copy with no real file 4: saved by itself", portFileOwn(), 1);
    check("  a copy until then", portFileCopy(), PORT_FILE_COPY);
    portFileInPlaySaving(3);
    check("  no more after it", portFileCopy(), 0);

    /* his own file loaded as he records, or with a room open: its records are asked for (a warp's may be in the slot);
       never for a replay's playback, nor the host's world */
    {
        static const struct { int replay, room, world, asked; } kAs[] = {{1, 0, 0, 1}, {0, 1, 0, 1}, {2, 0, 0, 0}, {0, 1, 1, 0}};
        for (int i = 0; i < 4; i++) {
            sReplay = kAs[i].replay;
            sRoom = kAs[i].room;
            sWorld = kAs[i].world;
            sRecords = -1;
            portFileInPlayLoaded();
            check(i == 0 ? "his file as he records: its records" : i == 1 ? "his file with a room open: its records"
                  : i == 2 ? "a replay's playback: none" : "the host's world: none", sRecords == 3, kAs[i].asked);
        }
        sReplay = sRoom = sWorld = 0;
    }

    /* a save state: whose play it was comes back with it */
    {
        static PortFilePlay own, warp, same, now, opening;
        portCardSlotExtraSet(3, "pcx1\nid=own4");
        portPracticeFileLoaded();
        portFilePlayTake(&own);
        check("a state of the file played now: nothing to do", portFilePlayPut(&own, &own), 0);
        check("  but its part in the shared storage", sStored, 1);
        portCardSlotExtraSet(3, "pcx1\nid=other");
        portFileInPlayCopy(PORT_FILE_BORROWS);
        portPracticeFileLoaded();
        portFilePlayTake(&warp);
        check("the real file 4's state over a save warp's play", portFilePlayPut(&own, &warp), 1);
        check("  not borrowed any more", portFileCopy(), 0);
        check("  under its own id", strcmp(portCardSlotExtra(3), "pcx1\nid=own4"), 0);
        check("  that file's settings from here on", sRead, 3);
        check("  and nothing saves by itself", sTaint, 1);
        check("  its part in the shared storage", sStored, 2);
        portFilePlayTake(&now);
        check("the warp's over the real one", portFilePlayPut(&warp, &now), 1);
        check("  borrowed", portFileCopy(), PORT_FILE_BORROWS);
        check("  under its id", strcmp(portCardSlotExtra(3), "pcx1\nid=other"), 0);
        portFileInPlaySaving(3);
        portFilePlayTake(&now);
        same = now;
        same.copy = PORT_FILE_BORROWS;
        check("a state from before he saved it there, the same load: still his", portFilePlayPut(&same, &now), 0);
        check("  not borrowed", portFileCopy(), 0);
        frame(SEQ_TITLE);
        frame(SEQ_GAME);
        portFilePlayTake(&opening);
        check("a file's state in the opening", portFilePlayPut(&own, &opening), 1);
        check("  that file is in play", portFileInPlay(), 1);
        portFilePlayTake(&now);
        portFilePlayPut(&opening, &now);
        check("the opening's state: no file's", portFileInPlay(), 0);
        frame(SEQ_TITLE);
        portPracticeFileLoaded();
        frame(SEQ_GAME);
    }
    check("a file with a story is no new game", portFileNewGame(), 0);

    sId = "";
    gp->lastSlot = gp->saveSlot = 0;

    /* a new game: told once, and no more once its story goes on (a test's boot sets it after the load) */
    frame(SEQ_TITLE);
    frame(SEQ_LOAD);
    sStory = 0;
    frame(SEQ_MAP_CHANGE);
    portFileInPlayLoaded();
    check("a new game", portFileNewGameOnce(&seen), 1);
    check("  told once", portFileNewGameOnce(&seen), 0);
    sStory = 1;
    check("  over as the story goes on", portFileNewGame(), 0);

    {
        /* the file's number (the states' mark): a new game's is its own, kept through its first save (the id then) and
           a load of it again, though nobody asked in between; another file's isn't it; none at the title */
        const unsigned game = portFilePlayNumber();
        unsigned next;
        frame(SEQ_GAME);
        portFileInPlaySaved(0, 50, 1);
        sId = "f1";
        frame(SEQ_TITLE);
        check("no file's number at the title", portFilePlayNumber() == 1, 1);
        portFileInPlayLoaded();
        frame(SEQ_GAME);
        check("the same file loaded again", portFilePlayNumber() == game, 1);
        sId = "f2";
        portFileInPlayLoaded();
        next = portFilePlayNumber();
        check("another file", next != game && next > 1, 1);
        sId = "";
        sStory = 0;
        portFileInPlayLoaded();
        check("a new game in its place", portFilePlayNumber() != game && portFilePlayNumber() != next, 1);
        sStory = 1;
    }

    noIdFiles();
    withIds();
    anyOrder();

    if (sFails) {
        printf("file_in_play_test: %d FAILED\n", sFails);
        return 1;
    }
    printf("file_in_play_test: ok\n");
    return 0;
}
