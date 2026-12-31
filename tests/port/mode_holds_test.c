/* States and what is running (port/include/port/play_mark.h, mode_holds.h): the rule, the one table and the ends, with
 * each holder a switch here. A slot below is a state as savestate_aurora.c keeps it: its mark, and what the game's
 * memory was (the pouch and the story's step), so a wrong load shows as a file with another's things in it. */
#include "port/mode_holds.h"
#include "driver/seqdrv.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <string.h>

static GlobalWork sWork;
GlobalWork* gp = &sWork;
static SequenceType sSeq = SEQ_GAME;
SequenceType seqGetSeq(void) { return sSeq; }

/* --- the holders: each on or off, its end counted --- */
enum { COURSE, TRIAL, BOSS, RAID, DOJO, PUZZLE, VERSUS, ROGUE, PIT1000, GLITZ, LEVEL, CHAPTER, TOWER, PITCOOP, DRAFT, DM, CARDS, CURTAIN,
       SPECIAL, SCREENING, BADGE, ROOM, TITLE, COUNT };
static const char* const kName[COUNT] = {"time trial", "field trial", "boss modes", "raid", "dojo", "puzzle", "versus",
    "roguelike", "Pit of 1000", "Glitz career", "level", "chapter replay", "Paper Tower", "Pit in co-op", "badge draft",
    "dungeon master", "card duel", "curtain call", "special place", "screening", "badge try", "a mode's room",
    "the title's modes"};
static int on[COUNT], ended[COUNT];
static void end(int h) { on[h] = 0; ended[h]++; }
#define POUCH_MAP (PORT_LEND_POUCH | PORT_LEND_MAP)
int portCourseState(void) { return on[COURSE]; }
int portFieldTrialLending(void) { return on[TRIAL] ? PORT_LEND_MAP : 0; }
int portBossModesLending(void) { return on[BOSS] ? POUCH_MAP : 0; }
int portRaidActive(void) { return on[RAID]; }
int portDojoActive(void) { return on[DOJO]; }
int portPuzzleActive(int* a, int* b, int* c) { (void)a; (void)b; (void)c; return on[PUZZLE] ? 0 : -1; }
int portPuzzleReturning(void) { return 0; }
int portVersusBusy(void) { return on[VERSUS]; }
int portRogueLending(void) { return on[ROGUE] ? POUCH_MAP : 0; }
int portPit1000Lending(void) { return on[PIT1000] ? POUCH_MAP : 0; }
int portGlitzCareerLending(void) { return on[GLITZ] ? POUCH_MAP : 0; }
int portLevelLending(void) { return on[LEVEL] ? POUCH_MAP | PORT_LEND_WORDS : 0; }
int portChapterActive(void) { return on[CHAPTER]; }
int portTowerActive(void) { return on[TOWER]; }
int portPitCoopActive(void) { return on[PITCOOP]; }
int portRemixDrafting(void) { return on[DRAFT]; }
int gPortDmLive;
int portCardsActive(void) { return on[CARDS]; }
int portCurtainOn(void) { return on[CURTAIN]; }
int portSpecialLending(void) { return on[SPECIAL] ? POUCH_MAP : 0; }
int portScreeningLending(void) { return on[SCREENING] ? POUCH_MAP : 0; }
int portBadgeTryLending(void) { return on[BADGE]; }
static int haven; /* Mario is in Star Haven: a host map as the modes' rooms are, but the file's own */
static int screenRoom; /* ... in the screening room, whose own row (portScreeningLending) answers 0 to its own question */
int portModsIsHostMap(const char* map) { (void)map; return on[ROOM] || haven || screenRoom; }
int portScreeningRoomHere(void) { return screenRoom; }
int portPm64HavenHere(void) { return haven && sSeq == SEQ_GAME; }
int portPm64HavenRoom(void) { return haven; }
int portTitleTempFile(void) { return on[TITLE]; }
void portCourseFileGone(void) { end(COURSE); }
void portFieldTrialFileGone(void) { end(TRIAL); }
void portBossModesFileGone(void) { end(BOSS); }
void portRaidFileGone(void) { end(RAID); }
void portDojoFileGone(void) { end(DOJO); }
void portPuzzleFileGone(void) { end(PUZZLE); }
void portVersusFileGone(void) { end(VERSUS); }
void portRogueFileGone(void) { end(ROGUE); }
void portPit1000FileGone(void) { end(PIT1000); }
void portGlitzCareerFileGone(void) { end(GLITZ); }
void portLevelFileGone(void) { end(LEVEL); }
void portTowerFileGone(void) { end(TOWER); }
void portPitCoopFileGone(void) { end(PITCOOP); }
void portRemixDraftGone(void) { end(DRAFT); }
static int roomFights;
void portExhibitionFileGone(void) { roomFights++; }
void portFieldStudyFileGone(void) { roomFights++; }
static int sPending;
int portSaveStatePending(void) { return sPending; }
static unsigned sFile;
unsigned portFilePlayNumber(void) { return sFile; }

static void set(int h, int v) {
    on[h] = v;
    gPortDmLive = on[DM];
}
static void none(void) {
    int h;
    for (h = 0; h < COUNT; h++) {
        set(h, 0);
    }
    portModeHoldsFrame();
}
static int fails, checks;
static void check(const char* what, const char* who, int is, int want) {
    checks++;
    if (is != want) {
        printf("mode_holds_test: FAILED: %s%s%s: %d, not %d\n", who, who[0] ? ": " : "", what, is, want);
        fails++;
    }
}

/* --- a state --- */
typedef struct State {
    PortPlayMark mark;
} State;
static int save(State* s, int kind) {
    if (!portModeHoldsMay(kind, NULL)) {
        return 0;
    }
    s->mark = portModeMark();
    return 1;
}
static int load(const State* s, int kind) {
    PortPlayMark now;
    if (!portModeHoldsMay(kind, NULL)) {
        return -1;
    }
    now = portModeMark();
    return portPlayMarkFits(&s->mark, &now);
}

static int inside(int h) { return h == SPECIAL || h == SCREENING || h == BADGE; }
static int trial(int h) { return h == COURSE || h == TRIAL; }

int main(void) {
    int h, k;
    State story, in, before, start;
    const char* why;
    sFile = portPlayFileOf(0, "aaa", "", "");

    /* the story, nothing running */
    none();
    check("a save", "the story", save(&story, PORT_STATE_PLAYER), 1);
    check("its load", "the story", load(&story, PORT_STATE_PLAYER), PORT_MARK_FITS);
    check("a retry point", "the story", save(&in, PORT_STATE_RETRY), 1);
    check("a trial's own state with no trial", "the story", save(&in, PORT_STATE_OWN), 0);
    check("nothing lent", "the story", portModeLending(), 0);

    for (h = 0; h < COUNT; h++) {
        /* what the finds were: a story state loaded in a run; a state from a run loaded after it */
        none();
        set(h, 1);
        why = NULL;
        check("the player's save in it", kName[h], save(&in, PORT_STATE_PLAYER), inside(h));
        check("the story's state loaded in it", kName[h], load(&story, PORT_STATE_PLAYER),
              inside(h) ? PORT_MARK_FITS : -1);
        check("why", kName[h], portModeHoldsMay(PORT_STATE_PLAYER, &why) == 0 && why != NULL && why[0] != '\0',
              !inside(h));
        check("a trial's own state in it", kName[h], save(&in, PORT_STATE_OWN), trial(h) || h == TITLE);
        check("held", kName[h], portModeHeld(), !inside(h));
        for (k = 0; k < PORT_STATE_KINDS; k++) { /* whatever kind one lets be made in it never comes back after it */
            none();
            set(h, 1);
            if (!inside(h) && save(&in, k)) {
                check("its own state while it runs", kName[h], load(&in, k), PORT_MARK_FITS);
                none();
                check("its state after it", kName[h], load(&in, k) != PORT_MARK_FITS, 1);
                set(h, 1);
                check("its state in the next run of it", kName[h], load(&in, k), PORT_MARK_OVER);
            }
        }
        none();
        check("the story's state after it", kName[h], load(&story, PORT_STATE_PLAYER), PORT_MARK_FITS);

        /* the ends: the title, a Game Over, the file select, another file loaded over the field */
        for (k = 0; k < 4; k++) {
            static const SequenceType kSeq[] = {SEQ_TITLE, SEQ_GAME_OVER, SEQ_LOAD, SEQ_GAME};
            const int own = h == CHAPTER || h == DM || h == CARDS || h == CURTAIN || inside(h) || h == ROOM ||
                            h == TITLE; /* (no end here: the table says why) */
            const int was = ended[h];
            none();
            sSeq = SEQ_GAME;
            set(h, 1);
            portModeHoldsFrame();
            check("left alone in play", kName[h], on[h], 1);
            if (k == 3) {
                portModeHoldsFileGoes();
            } else {
                sSeq = kSeq[k];
                portModeHoldsFrame();
                check("its own end comes first", kName[h], on[h], 1);
                portModeHoldsFrame();
                portModeHoldsFrame();
                sPending = 1; /* (a trial's way back is being loaded) */
                portModeHoldsFrame();
                check("not under a load", kName[h], on[h], 1);
                sPending = 0;
                portModeHoldsFrame();
            }
            check("ended with its file", kName[h], on[h], own);
            check("ended once", kName[h], ended[h] - was, !own);
            sSeq = SEQ_GAME;
        }
    }

    check("their fights told", "the modes' rooms", roomFights > 0, 1);

    /* a trial: before it and its start, in it, over another course, after it, in the next one */
    none();
    set(COURSE, 1);
    check("before", "a trial", save(&before, PORT_STATE_OWN), 1);
    check("start", "a trial", save(&start, PORT_STATE_OWN), 1);
    check("try again", "a trial", load(&start, PORT_STATE_OWN), PORT_MARK_FITS);
    check("leave", "a trial", load(&before, PORT_STATE_OWN), PORT_MARK_FITS);
    sFile = portPlayFileOf(0, "bbb", "", ""); /* (the find: another file loaded under a trial still on) */
    check("leave, on another file", "a trial", load(&before, PORT_STATE_OWN), PORT_MARK_FILE);
    sFile = portPlayFileOf(0, "aaa", "", "");
    none();
    set(TRIAL, 1);
    check("a time trial's start in a field trial", "a trial", load(&start, PORT_STATE_OWN), PORT_MARK_OVER);

    /* a mode in one of its rooms, from the title's modes: the mode is the mark's, all of them must let it */
    none();
    set(TITLE, 1);
    set(ROOM, 1);
    set(ROGUE, 1);
    check("a turn's replay", "a run from the title", save(&in, PORT_STATE_TURN), 1);
    check("a battle's retry", "a run from the title", save(&in, PORT_STATE_RETRY), 0);
    /* a visit's room is the visit's */
    none();
    set(SCREENING, 1);
    set(ROOM, 1);
    check("a save", "the screening room", save(&in, PORT_STATE_PLAYER), 1);
    none();
    check("its load at home (the state has the visit)", "the screening room", load(&in, PORT_STATE_PLAYER),
          PORT_MARK_FITS);

    /* a scene asked for in that room: with its own row quiet nothing else may hold, or the projectionist refuses every
       scene ("Not while a mode runs."); a mode that really runs still does */
    none();
    screenRoom = 1;
    check("nothing lent", "the screening room's own question", portModeLending(), 0);
    set(BOSS, 1);
    check("lent", "the screening room's own question in a refight", portModeLending() != 0, 1);
    screenRoom = 0;
    none();

    /* Star Haven: a room of the file's own, so nothing holds in its field, its fights or on the way in and out; a state
       from before a fight there loads in it, and a mode begun from it holds as from anywhere */
    none();
    haven = 1;
    check("its field's save", "Star Haven", save(&before, PORT_STATE_PLAYER), 1);
    for (k = 0; k < 2; k++) {
        const char* const where = k == 0 ? "a fight in Star Haven" : "the way out of Star Haven";
        sSeq = k == 0 ? SEQ_BATTLE : SEQ_MAP_CHANGE;
        check("nothing lent", where, portModeLending(), 0);
        check("held", where, portModeHeld(), 0);
        check("a save", where, save(&in, PORT_STATE_PLAYER), 1);
        check("the field's state loaded", where, load(&before, PORT_STATE_PLAYER), PORT_MARK_FITS);
    }
    set(BOSS, 1);
    check("lent", "a refight from its board", portModeLending() != 0, 1);
    check("a save", "a refight from its board", save(&in, PORT_STATE_PLAYER), 0);
    haven = 0;
    sSeq = SEQ_GAME;

    /* the file: the same one loaded again, another, one with no id until its first save, none */
    none();
    sFile = portPlayFileOf(0, "bbb", "", "");
    check("another file's state", "the file", load(&story, PORT_STATE_PLAYER), PORT_MARK_FILE);
    sFile = portPlayFileOf(0, "aaa", "", "");
    check("the same file loaded again", "the file", load(&story, PORT_STATE_PLAYER), PORT_MARK_FITS);
    sFile = portPlayFileOf(0, "", "", ""); /* a new game */
    save(&in, PORT_STATE_PLAYER);
    portPlayFileLearn(sFile, "ccc"); /* its first save */
    sFile = portPlayFileOf(0, "ccc", "", "");
    check("a new game's, saved since and loaded again", "the file", load(&in, PORT_STATE_PLAYER), PORT_MARK_FITS);
    sFile = portPlayFileOf(0, "", "", "");
    check("the next new game", "the file", load(&in, PORT_STATE_PLAYER), PORT_MARK_FILE);
    k = (int)portPlayFileOf(0, "", "", "5:1");
    check("a save from elsewhere again", "the file", (int)portPlayFileOf(0, "", "", "5:1") == k, 1);
    check("another from elsewhere", "the file", (int)portPlayFileOf(1, "", "", "5:1") == k, 0);
    sFile = portPlayFileOf(0, "aaa", "", "");
    memset(&in, 0, sizeof(in)); /* a state with no mark: from nobody knows where */
    check("a state without a mark", "the file", load(&in, PORT_STATE_PLAYER), PORT_MARK_NO_MARK);
    for (k = 0; k < 200; k++) { /* more files than are kept: the oldest are forgotten, never taken for another */
        char id[16];
        snprintf(id, sizeof(id), "x%d", k);
        sFile = portPlayFileOf(0, id, "", "");
    }
    check("a forgotten file's state", "the file", load(&story, PORT_STATE_PLAYER), PORT_MARK_FILE);
    sFile = portPlayFileOf(0, "aaa", "", "");
    check("a forgotten file loaded again", "the file", load(&story, PORT_STATE_PLAYER), PORT_MARK_FILE);

    printf("mode_holds_test: %s (%d checks, %d failed)\n", fails ? "FAILED" : "ok", checks, fails);
    return fails != 0;
}
