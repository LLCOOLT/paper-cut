/* The daily seed's game side (port/include/port/party.h, docs/MODES.md): a
 * daily file is one of Paper Cut's open-world files stamped with the day's
 * seed ("DAILY-YYYYMMDD", port/settings/features/daily.cpp puts it in the
 * randomizer's settings) and the day's choices; that seed with any other is
 * no daily file (portDailyFileOther). While one is in play its frames are counted (every
 * game frame, menus too: the clock a race would keep) and kept in
 * <user>/daily_YYYYMMDD.txt (daily_YYYYMMDD_logic3.txt from logic 3 on: other places, another game), so a restart or a load goes on from there; the
 * goal is portDailyGoalStars() Crystal Stars of any of the open world's
 * chapters (it follows PORT_OPEN_STAGE), and the frame it's reached is
 * kept as the result. Only reads the game, but for one mark: a file played
 * on with the day's rules changed is no daily file from then on. */
#include "port/file_in_play.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/mode_lending.h"
#include "port/party.h"
#include "port/date_seed.h"
#include "port/open_world.h"
#include "port/playmodes.h"
#include "port/practice.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "driver/seqdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void portCoopNotice(const char* english); /* second_player_pc.c: a notice over the picture */
int portSettingsIsOpen(void);             /* settings_ui.cpp: the settings page (F1) is up; the game goes on behind it */

static int sDate, sLogic;    /* the file whose clock is loaded */
static unsigned sFrames, sDone;
static unsigned sUnsaved;

/* the lockstep clock's day (date_seed.h): online the host's, in a replay the recording's */
int portDailyToday(void) {
    const time_t now = (time_t)portDateDay() * 86400;
    struct tm t;
#ifdef _WIN32
    gmtime_s(&t, &now);
#else
    gmtime_r(&now, &t);
#endif
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}

/* the file's daily seed's date, and whether the file is that day's game: begun with its choices, and stamped with
 * them (a file from before the first was looked at says it by its stamp alone). A friend's day played along with them, or
 * watched, is theirs: this player's own of that day had its clock run on by it, and was done as the friend's was */
static int seedDate(int* same) {
    char seed[PORT_OPEN_SEED_MAX];
    PortOpenRules rules;
    unsigned pools;
    int date, goal, logic;
    if (gp == NULL || !portOpenOn() || portStateSyncCopyHeld() || (date = portDailySeedDate(portOpenFileSeed())) == 0) {
        return 0;
    }
    portOpenStampRead(seed, sizeof(seed), &pools, &goal, &logic);
    portOpenRulesRead(&rules);
    *same = !(gp->gsw[PORT_OPEN_FLAGS] & PORT_OPEN_FLAG_OTHER_DAY) && portDailyStampIs(date, pools, goal, &rules);
    return date;
}

int portDailyFileDate(void) {
    int same = 0;
    const int date = seedDate(&same);
    return same ? date : 0;
}

int portDailyFileOther(void) {
    int same = 0;
    const int date = seedDate(&same);
    return same ? 0 : date;
}

int portDailyFileLogic(void) {
    return portDailyFileDate() != 0 ? gp->gsw[PORT_OPEN_LOGIC] : 0;
}

/* (logic 2 and older: the name every earlier version keeps the day's clock under) */
static void path(char* out, size_t size, int date, int logic) {
    if (logic >= 3) {
        snprintf(out, size, "%s/daily_%08d_logic%d.txt", portSettingsUserPath(), date, logic);
    } else {
        snprintf(out, size, "%s/daily_%08d.txt", portSettingsUserPath(), date);
    }
}

/* the frames the day was done in on this device, whatever its logic (0 not done) */
static unsigned dayDone(int date) {
    int logic;
    for (logic = 2; logic <= PORT_OPEN_LOGIC_VERSION; logic++) {
        char p[1024];
        unsigned frames = 0, done = 0;
        int read;
        FILE* f;
        path(p, sizeof(p), date, logic);
        f = portFopen(p, "r");
        if (f == NULL) {
            continue;
        }
        read = fscanf(f, "frames %u done %u", &frames, &done);
        fclose(f);
        if (read == 2 && done != 0) {
            return done;
        }
    }
    return 0;
}

static void save(void) {
    char p[1024];
    FILE* f;
    if (sDate == 0) {
        return;
    }
    path(p, sizeof(p), sDate, sLogic);
    f = portFileWriteOpen(p, "w");
    if (f != NULL) {
        fprintf(f, "frames %u\ndone %u\n", sFrames, sDone);
        portFileWriteClose(f, p);
    }
    sUnsaved = 0;
}

static void load(int date, int logic) {
    static int sHeldDate, sHeldLogic; /* (the day whose file couldn't be read: what is played meanwhile is added to it) */
    char p[1024];
    unsigned frames, done;
    int read;
    FILE* f;
    if (sDate == date && sLogic == logic) {
        return;
    }
    if (sUnsaved) {
        save();
    }
    sDate = date;
    sLogic = logic;
    if (sHeldDate != date || sHeldLogic != logic) {
        sFrames = sDone = 0;
    }
    sHeldDate = 0;
    path(p, sizeof(p), date, logic);
    f = portKeptOpen(p, "r", &read);
    if (!read) {
        sDate = 0; /* (there, but it can't be read now: asked for again) */
        sHeldDate = date;
        sHeldLogic = logic;
    }
    if (f != NULL) {
        if (fscanf(f, "frames %u done %u", &frames, &done) == 2) {
            sFrames += frames;
            sDone = done != 0 ? done : sDone != 0 ? sFrames : 0;
        }
        fclose(f);
    }
}

unsigned portDailyFrames(void) {
    return portDailyFileDate() != 0 && portDailyFileDate() == sDate && portDailyFileLogic() == sLogic ? sFrames : 0;
}

unsigned portDailyDoneFrames(void) {
    return portDailyFileDate() != 0 && portDailyFileDate() == sDate && portDailyFileLogic() == sLogic ? sDone : 0;
}

/* YYYYMMDD's day before (the proleptic Gregorian calendar) */
static int dayBefore(int date) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int y = date / 10000, m = date / 100 % 100, d = date % 100;
    if (--d < 1) {
        if (--m < 1) {
            m = 12;
            y--;
        }
        d = kDays[m - 1] + (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 1 : 0);
    }
    return y * 10000 + m * 100 + d;
}

int portDailyStreak(void) {
    int date = portDailyFileDate(), n = 0;
    if (date == 0 || portDailyDoneFrames() == 0) {
        return 0;
    }
    for (n = 1, date = dayBefore(date); n < 366; n++, date = dayBefore(date)) {
        if (dayDone(date) == 0) {
            break;
        }
    }
    return n;
}

static int hasKey(int item) {
    const PouchData* p = pouchGetPtr();
    int i;
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        if (p->keyItems[i] == item) {
            return 1;
        }
    }
    return 0;
}

/* the Crystal Stars this build's open world has: its stage's chapters (stage
 * 1: chapters 1 and 2, 2: 1 to 5, 3 on: all 8), chapter 8 giving none */
int portDailyStageStars(void) {
    return PORT_OPEN_STAGE >= 3 ? 7 : PORT_OPEN_STAGE == 2 ? 5 : 2; /* (daily_day.h's kDayStageStars) */
}

int portDailyGoalStars(void) {
    return portDailyStageStars() < 3 ? portDailyStageStars() : 3;
}

/* the Crystal Stars Mario holds, of any chapter */
static int starsHeld(void) {
    int item, n = 0;
    for (item = ITEM_DIAMOND_STAR; item <= ITEM_CRYSTAL_STAR; item++) {
        n += hasKey(item);
    }
    return n;
}

/* The day's rules changed since the file began (the player's own put back, an easier difficulty): its time isn't the
 * day's any more. Asked as the player plays: after some seconds of it he is told to put them back, and only once he has
 * played on for a minute is the file marked, which can't be undone (loaded again for a look, with a setting that no file
 * keeps, it was before he could know). Not of what a mode or a shared battle has in place, nor of a room's copy; a room's
 * host's rules in this player's own file are asked about by what the player himself has (portDailyRuleMoved) */
#define OTHER_SAID 5
#define OTHER_SECONDS 60
static void otherDay(int date, const char* rule, const char* whose) {
    gp->gsw[PORT_OPEN_FLAGS] |= PORT_OPEN_FLAG_OTHER_DAY;
    portCoopNotice(portDailyOtherText());
    printf("[daily] %08d: %s%s isn't as the day has it any more, so the file doesn't count for it\n", date, whose, rule);
    fflush(stdout);
}

static void rulesLook(int date) {
    static int sOther, sLoads;
    const char* moved;
    if (sLoads != portPracticeFileLoads()) {
        sLoads = portPracticeFileLoads(); /* (each file is told for itself) */
        sOther = 0;
    }
    if (portGameLent() || portPitCoopActive() || portStateSyncCopyHeld() ||
        (portStateSyncOn() && (gp->inBattle || ssBattleBusy())) || (moved = portDailyRuleMoved(date)) == NULL) {
        sOther = 0;
        return;
    }
    if (marioStGetSystemLevel() != 0 || portSettingsIsOpen()) {
        return; /* (a menu, or a scene) */
    }
    if (++sOther == OTHER_SAID) {
        portCoopNotice(portDailyMovedText());
        printf("[daily] %08d: %s isn't as the day has it: to be put back\n", date, moved);
        fflush(stdout);
    }
    if (sOther < OTHER_SECONDS) {
        return;
    }
    sOther = 0;
    otherDay(date, moved, "");
}

/* In a friend's room its host's rules are in place in this player's own file (what a battle pays, how hard enemies are:
 * statesync_battle_pc.c), and a battle there is fought on all of the host's: each is shared, for whoever comes in, but one
 * begun with the link just down. What is won on easier ones than the day's is no time of the day's. He is told while he
 * walks about there, twice, as another notice may come over the first; walking costs him nothing, and he can leave the
 * room. A battle he begins on them after that marks the file */
#define ROOM_SAID 5   /* seconds in the field there before he is told, */
#define ROOM_KNOWS 9  /* ... before a battle counts, */
#define ROOM_AGAIN 25 /* ... and before he is told again */
static void roomLook(int date) {
    static int sWalked, sFight, sLoads; /* the seconds; the battle now: 1 begun before he knew, 2 after */
    const char* easier;
    if (sLoads != portPracticeFileLoads()) {
        sLoads = portPracticeFileLoads();
        sWalked = sFight = 0;
    }
    if (!portStateSyncOn() || (easier = portDailyRuleRoom(date, 1)) == NULL) {
        sWalked = sFight = 0;
        return;
    }
    if (portGameLent() || portPitCoopActive()) {
        return; /* (a raid, a versus fight: nothing of it is the file's) */
    }
    if (gp->inBattle || ssBattleBusy()) {
        sFight = sFight != 0 ? sFight : sWalked >= ROOM_KNOWS ? 2 : 1;
        if (sFight == 2 && gp->inBattle && (easier = portDailyRuleRoom(date, ssBattleBusy())) != NULL) {
            sWalked = sFight = 0;
            otherDay(date, easier, "a battle in a friend's room, whose ");
        }
        return;
    }
    sFight = 0;
    if (marioStGetSystemLevel() != 0 || portSettingsIsOpen()) {
        return;
    }
    if (++sWalked == ROOM_SAID || sWalked == ROOM_AGAIN) {
        portCoopNotice(portDailyRoomText());
        printf("[daily] %08d: the host's %s is easier than the day's: said\n", date, easier);
        fflush(stdout);
    }
}

void portDailyFrame(void) {
    const SequenceType seq = seqGetSeq();
    int date;
    if ((seq != SEQ_GAME && seq != SEQ_BATTLE && seq != SEQ_MAP_CHANGE && seq != SEQ_GAME_OVER) || portGameOpening()) {
        if (sUnsaved) {
            save();
        }
        return;
    }
    date = portDailyFileDate();
    if (date == 0 || portReplayApart()) {
        if (sUnsaved && portStateSyncCopyHeld()) {
            save(); /* (from the day's file into a friend's adventure) */
        }
        return; /* (a playback: not this player's own day) */
    }
    load(date, portDailyFileLogic());
    if (sDone != 0) {
        return;
    }
    sFrames++;
    if (++sUnsaved >= 600) {
        save();
    }
    if ((sFrames & 15) == 0 && starsHeld() >= portDailyGoalStars()) {
        sDone = sFrames;
        save();
        printf("[daily] %08d done in %u frames\n", date, sDone);
        fflush(stdout);
        return; /* (done on the day's rules: what the file is played with now is his own) */
    }
    if (sFrames % 60 == 0) {
        rulesLook(date);
        if (portDailyFileDate() != 0) {
            roomLook(date);
        }
    }
}
