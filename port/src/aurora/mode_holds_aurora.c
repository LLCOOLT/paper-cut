/* The one table of everything that holds the game (port/include/port/mode_holds.h). */
#include "port/mode_holds.h"
#include "port/badge_try.h"
#include "port/battlex.h"
#include "port/courses.h"
#include "port/dojo.h"
#include "port/dungeon_master.h"
#include "port/field_trials.h"
#include "port/glitz_career.h"
#include "port/levels.h"
#include "port/mods.h"
#include "port/party.h"
#include "port/pit1000.h"
#include "port/playmodes.h"
#include "port/pm64_media.h"
#include "port/postgame.h"
#include "port/raid.h"
#include "port/rogue.h"
#include "port/savestate.h"
#include "port/screening.h"
#include "port/special_places.h"
#include "port/file_in_play.h"
#include "port/title_menu.h"
#include "port/versus.h"
#include "port/wrapped.h"
#include "driver/seqdrv.h"
#include "mario/mariost.h"
#include <stdio.h>

/* --- what each lends now (PORT_LEND_*, port/mode_lending.h) --- */

static int raidLends(void) {
    return portRaidActive() ? PORT_LEND_POUCH | PORT_LEND_MAP : 0;
}
static int dojoLends(void) {
    return portDojoActive() ? PORT_LEND_POUCH | PORT_LEND_MAP : 0; /* (its end puts the file's pouch back, "every
                                                                      move" or not) */
}
static int puzzleLends(void) {
    return portPuzzleActive(NULL, NULL, NULL) >= 0 ? PORT_LEND_POUCH | PORT_LEND_MAP
           : portPuzzleReturning()                 ? PORT_LEND_MAP
                                                   : 0;
}
static int versusLends(void) {
    return portVersusBusy() ? PORT_LEND_POUCH | PORT_LEND_WORDS | PORT_LEND_MAP : 0;
}
static int courseLends(void) {
    /* (it lends nothing, but Leave puts the game back as it was before it: a save meanwhile would be undone) */
    return portCourseState() != PORT_COURSE_OFF ? PORT_LEND_MAP : 0;
}
/* the modes' own maps (a start's and an end's frames too: the map change asked, not yet made). Star Haven is a host map
   but no mode's: an ordinary room of the file, its board's refights and story bosses start from it as from the plaza,
   and its own fights (the dojo, the other games' bosses) are the file's like a field enemy's: asked for the room alone,
   not for its field, or each of them was a mode's (pm64_haven_aurora.c). The screening room has a row of its own above,
   which the room's own question leaves out (portScreeningRefusal): counted here too, each scene asked for in it was
   refused as if another mode ran */
static int roomLends(void) {
    return portModsIsHostMap(gp->currentMapName) && !portPm64HavenRoom() && !portScreeningRoomHere() ? PORT_LEND_MAP : 0;
}
static int badgeTryLends(void) {
    return portBadgeTryLending() ? PORT_LEND_POUCH : 0;
}

static void roomFightsGone(void) {
    portExhibitionFileGone();
    portFieldStudyFileGone();
}

/* --- the ones that lend nothing (a file is saved in them as ever), but hold a run of their own --- */

static int chapterOn(void) {
    return portChapterActive() > 0;
}
static int dmOn(void) {
    return gPortDmLive != 0;
}
static int cardsOn(void) {
    return portCardsActive();
}
static int curtainOn(void) {
    return portCurtainOn();
}

/* --- the table --- */

enum {
    OUTSIDE, /* its notes are the port's, in no state (port/src/aurora: CMakeLists.txt, TTYD_SNAPSHOT_SECTION) */
    INSIDE,  /* its notes are in the state with the game (the same list): a state across it carries it */
};
#define RETRY PORT_STATE_LET(PORT_STATE_RETRY)
#define OWN PORT_STATE_LET(PORT_STATE_OWN)
#define TURN PORT_STATE_LET(PORT_STATE_TURN)
#define MODE_WHY "Not while a mode runs: leave it first."

/* sources: the files that keep its notes (the lint's); lends or on: it holds now; lets: the states that may be made in
 * it (OUTSIDE); why: said when one may not; gone: its end as the file goes (NULL: its own does it whole, or the file's
 * next load does). The first row that holds is the state's mark: the inner ones first. */
typedef struct Hold {
    const char* key;
    const char* sources;
    int (*lends)(void);
    int (*on)(void);
    int place;
    unsigned lets;
    const char* why;
    void (*gone)(void);
} Hold;

static const Hold kHolds[] = {
    {"course", "courses_aurora.c", courseLends, NULL, OUTSIDE, RETRY | OWN | TURN, "Not during a time trial.",
     portCourseFileGone},
    {"field_trial", "field_trials_aurora.c", portFieldTrialLending, NULL, OUTSIDE, RETRY | OWN | TURN,
     "Not during a time trial.", portFieldTrialFileGone},
    {"boss_modes", "modes_aurora.c", portBossModesLending, NULL, OUTSIDE, TURN, MODE_WHY, portBossModesFileGone},
    {"raid", "raid_aurora.c", raidLends, NULL, OUTSIDE, TURN, MODE_WHY, portRaidFileGone},
    {"dojo", "dojo_aurora.c", dojoLends, NULL, OUTSIDE, TURN, MODE_WHY, portDojoFileGone},
    {"puzzle", "puzzles_aurora.c", puzzleLends, NULL, OUTSIDE, 0, "not during a battle puzzle", portPuzzleFileGone},
    {"versus", "versus_aurora.c", versusLends, NULL, OUTSIDE, 0, "not during a versus fight", portVersusFileGone},
    {"rogue", "rogue_aurora.c rogue_internal.h rogue_net_aurora.c", portRogueLending, NULL, OUTSIDE, TURN, MODE_WHY,
     portRogueFileGone},
    {"pit1000", "pit1000_aurora.c pit1000_internal.h pit1000_rules_aurora.c", portPit1000Lending, NULL, OUTSIDE, TURN, MODE_WHY,
     portPit1000FileGone},
    {"glitz_career", "glitz_career_aurora.c", portGlitzCareerLending, NULL, OUTSIDE, TURN, MODE_WHY,
     portGlitzCareerFileGone},
    {"level", "levels_aurora.c", portLevelLending, NULL, OUTSIDE, RETRY | TURN, MODE_WHY, portLevelFileGone},
    {"chapter", "chapters_aurora.c", NULL, chapterOn, OUTSIDE, 0, "not while a chapter from chapter select is played",
     NULL}, /* (a replay is in the file's own save: each load says whether one goes on) */
    {"tower", "paper_tower_aurora.c", NULL, portTowerActive, OUTSIDE, 0, "not in the Paper Tower", portTowerFileGone},
    {"pit_coop", "pit_coop_aurora.c", NULL, portPitCoopActive, OUTSIDE, 0, "not during a Pit co-op run",
     portPitCoopFileGone},
    {"draft", "remix_aurora.c", NULL, portRemixDrafting, OUTSIDE, 0, "not while the badge draft is up",
     portRemixDraftGone},
    /* (a turn of its: the unit, its weapon and targets are outside the state; a load into another battle had its menu
       use the other battle's weapon) */
    {"dungeon_master", "dungeon_master_aurora.c", NULL, dmOn, OUTSIDE, 0, "not during a dungeon master's battle", NULL},
    /* (the duel, the show and their actors are the port's: a state made before left them running over the field, or over
       another battle; one made in them came back with nobody to end them) */
    {"cards", "cards_aurora.c cards_stage_aurora.c", NULL, cardsOn, OUTSIDE, 0, MODE_WHY, NULL},
    {"curtain_call", "curtain_call_aurora.c", NULL, curtainOn, OUTSIDE, 0, MODE_WHY, NULL},
    {"special_place", "special_places_pc.c", portSpecialLending, NULL, INSIDE, 0, NULL, NULL}, /* (its end: seqdrv.c's */
    {"screening", "screening_pc.c", portScreeningLending, NULL, INSIDE, 0, NULL, NULL}, /* portSpecialSeq) */
    {"badge_try", "badge_try_pc.c", badgeTryLends, NULL, INSIDE, 0, NULL, NULL}, /* (dropped as it is next asked) */
    /* (where Mario is; what goes on in it lends nothing) */
    {"room", "exhibition_aurora.c field_study_aurora.c", roomLends, NULL, OUTSIDE, RETRY | TURN, MODE_WHY,
     roomFightsGone},
    {"title_modes", "title_menu_aurora.c", NULL, portTitleTempFile, OUTSIDE, RETRY | OWN | TURN, MODE_WHY, NULL},
};
#define HOLDS ((int)(sizeof(kHolds) / sizeof(kHolds[0])))
#define ROOM (HOLDS - 2)
_Static_assert(sizeof(kHolds) / sizeof(kHolds[0]) == 23, "the last two rows: the room (ROOM), the title's modes");

static PortPlayRun sRuns[HOLDS];

static int holds(int i) {
    return kHolds[i].lends != NULL ? kHolds[i].lends() != 0 : kHolds[i].on() != 0;
}

int portModeLending(void) {
    int s = 0, i;
    if (gp == NULL) {
        return 0;
    }
    for (i = 0; i < HOLDS; i++) {
        s |= kHolds[i].lends != NULL ? kHolds[i].lends() : 0;
    }
    return s;
}

/* who holds the game now, for the states: the first row (0 none), what every one that holds lets, and the first
   one's word that lets less than kind */
static int look(int kind, unsigned* lets, const char** why) {
    int i, first = 0, inside = 0;
    *lets = ~0u;
    if (why != NULL) {
        *why = NULL;
    }
    for (i = 0; gp != NULL && i < HOLDS; i++) {
        const int on = holds(i) && !(i == ROOM && inside); /* (a visit's room goes with the visit) */
        portPlayRunSee(&sRuns[i], on);
        if (!on) {
            continue;
        }
        if (kHolds[i].place == INSIDE) {
            inside = 1;
            continue;
        }
        first = first != 0 ? first : i + 1;
        *lets &= kHolds[i].lets;
        if (why != NULL && *why == NULL && kind >= 0 && !(kHolds[i].lets & PORT_STATE_LET(kind))) {
            *why = kHolds[i].why;
        }
    }
    return first;
}

int portModeHoldsMay(int kind, const char** why) {
    unsigned lets;
    const char* said;
    const int holder = look(kind, &lets, &said);
    if (portPlayMarkMay(kind, holder, lets)) {
        return 1;
    }
    if (why != NULL) {
        *why = said != NULL ? said : MODE_WHY;
    }
    return 0;
}

int portModeHeld(void) {
    unsigned lets;
    return look(-1, &lets, NULL) != 0;
}

PortPlayMark portModeMark(void) {
    PortPlayMark m;
    unsigned lets;
    m.file = portTitleTempFile() ? PORT_PLAY_FILE_NONE : portFilePlayNumber();
    m.holder = look(-1, &lets, NULL);
    m.run = m.holder != 0 ? sRuns[m.holder - 1].run : 0;
    return m;
}

/* --- the ends --- */

static void endAll(const char* at) {
    int i;
    for (i = 0; gp != NULL && i < HOLDS; i++) {
        if (kHolds[i].gone != NULL && holds(i)) {
            printf("[holds] %s: ended with its file (%s)\n", kHolds[i].key, at);
            fflush(stdout);
            kHolds[i].gone();
            if (i != ROOM && holds(i)) { /* (the room is left with the map change) */
                printf("[holds] %s: still holds after its end\n", kHolds[i].key);
                fflush(stdout);
            }
        }
    }
}

void portModeHoldsFileGoes(void) {
    endAll("another file loads");
}

void portModeHoldsFrame(void) {
    static int sSeq = -1, sFrames, sDone;
    unsigned lets;
    const int seq = (int)seqGetSeq();
    (void)look(-1, &lets, NULL); /* (each run's start and end seen, asked for a mark or not) */
    if (seq != sSeq) {
        sSeq = seq;
        sFrames = 0;
        sDone = 0;
    }
    if (seq != SEQ_TITLE && seq != SEQ_LOGO && seq != SEQ_LOAD && seq != SEQ_GAME_OVER) {
        return;
    }
    /* (the modes see these themselves, each in its own frame, with their results and records: that comes first. And a
       trial's way back from a Game Over is a state being loaded) */
    if (sDone || ++sFrames <= 3 || portSaveStatePending()) {
        return;
    }
    sDone = 1; /* (once each time one comes: a mode started from the title's menu later holds rightly) */
    endAll(seq == SEQ_GAME_OVER ? "a Game Over" : seq == SEQ_LOAD ? "the file select" : "the title");
}
