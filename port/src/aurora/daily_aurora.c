/* The daily seed's game side (port/include/port/party.h, docs/MODES.md): a
 * daily file is one of Paper Cut's open-world files stamped with the day's
 * seed ("DAILY-YYYYMMDD", port/settings/features/daily.cpp puts it in the
 * randomizer's settings) and the day's choices; that seed with any other is
 * no daily file (portDailyFileOther). While one is in play its frames are counted (every
 * game frame, menus too: the clock a race would keep) and kept in
 * <user>/daily_YYYYMMDD.txt (daily_YYYYMMDD_logic3.txt from logic 3 on: other places, another game), so a restart or a load goes on from there; the
 * goal is portDailyGoalStars() Crystal Stars of any of the open world's
 * chapters (it follows PORT_OPEN_STAGE), and the frame it's reached is
 * kept as the result. Only reads the game. */
#include "port/file_in_play.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/party.h"
#include "port/date_seed.h"
#include "port/open_world.h"
#include "port/replay.h"
#include "port/settings.h"
#include "driver/seqdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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
 * them (a file from before the first was looked at says it by its stamp alone) */
static int seedDate(int* same) {
    char seed[PORT_OPEN_SEED_MAX];
    PortOpenRules rules;
    unsigned pools;
    int date, goal, logic;
    if (gp == NULL || !portOpenOn() || (date = portDailySeedDate(portOpenFileSeed())) == 0) {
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
    char p[1024];
    FILE* f;
    if (sDate == date && sLogic == logic) {
        return;
    }
    if (sUnsaved) {
        save();
    }
    sDate = date;
    sLogic = logic;
    sFrames = sDone = 0;
    path(p, sizeof(p), date, logic);
    f = portFopen(p, "r");
    if (f != NULL) {
        if (fscanf(f, "frames %u done %u", &sFrames, &sDone) != 2) {
            sFrames = sDone = 0;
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
    if (date == 0 || portReplayPlaying()) {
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
    }
}
