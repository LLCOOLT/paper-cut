/* Luigi's partners' ranks (port/include/port/luigi_rank.h). Merlon ranks
 * the Thousand-Year Door's seven with Shine Sprites, and the game's 42 are exactly theirs (7 x 6: rewards-reachable),
 * so Blooey, Jerry, Torque, Hayzee, Screamy and Patty grow with the story instead, as the Pixls do
 * (spm_pixl_party_pc.c kRankStory): Super, then Ultra, each at a story moment about two chapters after the
 * chapter he joins in. A moment crossed while playing is told as Merlon's rank-up is (his jingle, BGM_FF_POWERUP1,
 * over the held music, and the game's window with no speaker: "<name> is now Super rank!"), one at a time once Mario
 * is calm. A file already past a moment when it is played (loaded, a friend joined late, "from the start") gets
 * the rank at once, with one short notice. Each member's own rank thermometer (members_pc.c portMemberSetRank):
 * never the TTYD partner's in his place. */
#include "port/luigi_rank.h"
#include "port/haven_rivals.h"
#include "port/hook_list.h"
#include "port/members.h"
#include "port/mode_lending.h"
#include "port/mod_host.h"
#include "port/open_world.h"
#include "port/pm64.h"
#include "port/postgame_extra.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/superluigi.h"
#include "port/superluigi_lang.h" /* portSlSetMessage */
#include "port/tr.h"
#include "port/ui_kit.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cmd.h"
#include "evt/evt_mario.h"
#include "evt/evt_msg.h"
#include "evt/evt_snd.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "win/win_main.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

/* each friend's two moments (the story value reached) and the chapters they are told as ("after chapter N": its boss
   beaten, haven_rivals.h, as everything told "after chapter N"; in: "in chapter N", a moment within it) */
static const struct {
    short superStory, ultraStory;
    signed char superChapter, superIn, ultraChapter, ultraIn;
} kRank[PORT_SL_FRIENDS] = {
    {0, 0, 0, 0, 0, 0},
    {PORT_HAVEN_AFTER_CH4, PORT_HAVEN_AFTER_CH6, 4, 0, 6, 0}, /* Blooey */
    {PORT_HAVEN_AFTER_CH5, PORT_HAVEN_AFTER_CH7, 5, 0, 7, 0}, /* Jerry */
    {PORT_HAVEN_AFTER_CH5, PORT_HAVEN_AFTER_CH7, 5, 0, 7, 0}, /* Torque */
    {PORT_HAVEN_AFTER_CH6, PORT_HAVEN_AFTER_CH7, 6, 0, 7, 0}, /* Hayzee */
    /* Screamy (he joins in chapter 7): Super after chapter 7, Ultra as chapter 8 begins ("in chapter 8"), the two
       moments apart (Ultra was told "after chapter 7" too, with Super "in chapter 7" at the same boss) */
    {PORT_HAVEN_AFTER_CH7, STORY_STG8_00_START, 7, 0, 8, 1},
    {PORT_HAVEN_AFTER_CH5, PORT_HAVEN_AFTER_CH7, 5, 0, 7, 0}, /* Patty */
};

#define SUPER_LINE "%s is now Super rank!<k>"
#define ULTRA_LINE "%s is now Ultra rank!<k>"
#define CAUGHT_UP "Luigi's partners caught up with the story: their ranks went up."
#define NEXT_SUPER "Super rank after chapter %d"
#define NEXT_SUPER_IN "Super rank in chapter %d"
#define NEXT_ULTRA "Ultra rank after chapter %d"
#define NEXT_ULTRA_IN "Ultra rank in chapter %d"
/* (the Party tab's, after the stars in its Rank row: short) */
#define NEXT_SUPER_SHORT "Super after ch. %d"
#define NEXT_SUPER_IN_SHORT "Super in ch. %d"
#define NEXT_ULTRA_SHORT "Ultra after ch. %d"
#define NEXT_ULTRA_IN_SHORT "Ultra in ch. %d"

#define CALM_FRAMES 45
#define TOLD_FRAMES 240 /* the catch-up notice: 4 s */
#define QUEUE 12

static int sSeen;                     /* the story was seen in play (0: not playing; the next look is a load) */
static int sSeenRank[PORT_SL_FRIENDS]; /* the rank the story gave each then */
static int sQueue[QUEUE], sQueueN;    /* moments crossed in play to tell: friend * 4 + rank */
static int sCalm, sToldLeft, sToldOnce;

static int story(void) {
    return swByteGet(0);
}

static int on(void) {
    return portLuigiPartnersSetting() > 0 && !portReplayActive() && !portStateSyncCoopGuest() && !portPm64JoinHeld();
}

/* the rank the story gives him now */
static int storyRank(int f) {
    /* (an open-world file's chapters come in any order: each moment by its own chapter, not by the room's story) */
    return !portStoryReached(kRank[f].superStory) ? 0 : portStoryReached(kRank[f].ultraStory) ? 2 : 1;
}

const char* portLuigiRankNext(int friendId, int game, int shortForm) {
    const char* (*tr)(const char*) = game ? portTrGame : portTrMessage;
    static char line[96];
    const int m = portMemberOfLuigi(friendId);
    int rank;
    if (friendId <= 0 || friendId >= PORT_SL_FRIENDS || m == PORT_MEMBER_NONE || !portMemberJoined(m)) {
        return NULL;
    }
    rank = portMemberRank(m);
    if (rank >= 2) {
        return NULL;
    }
    if (rank == 0) {
        snprintf(line, sizeof(line), tr(kRank[friendId].superIn ? (shortForm ? NEXT_SUPER_IN_SHORT : NEXT_SUPER_IN) : (shortForm ? NEXT_SUPER_SHORT : NEXT_SUPER)),
                 kRank[friendId].superChapter);
    } else {
        snprintf(line, sizeof(line),
                 tr(kRank[friendId].ultraIn ? (shortForm ? NEXT_ULTRA_IN_SHORT : NEXT_ULTRA_IN)
                                            : (shortForm ? NEXT_ULTRA_SHORT : NEXT_ULTRA)),
                 kRank[friendId].ultraChapter);
    }
    return line;
}

/* a message of ours under tag (luigi_join_pc.c's setText: the mods' table laid out as the game's, else the friends'
   own table, which msgSearch reads too) */
static void setText(const char* tag, const char* utf8) {
#ifdef PORT_MODS
    portModsSetMessage(tag, portGameLayout(utf8, 30, 3));
#else
    portSlSetMessage(tag, utf8);
#endif
}

/* Merlon's rank-up (rels/gor/src/gor_02.c powerupya_party_lank_rtn): his jingle on channel 1 over the held music,
   the game's window with no speaker; Mario's keys off while it shows */
static EVT_BEGIN(lr_fanfare)
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_snd_bgmoff, PSND_FADE_HOLD)
    CALL(evt_snd_bgmon, PSND_CH(1), STRING("BGM_FF_POWERUP1"))
    CALL(evt_msg_toge, 1, 0, 0, 0)
    CALL(evt_msg_print, 0, STRING("pc_lr_rankup"), 0, 0)
    CALL(evt_snd_bgmoff, PSND_FADE_OUT | PSND_CH(1))
    CALL(evt_snd_bgmon, PSND_FADE_RESUME | PSND_FADE_IN, 0)
    CALL(evt_mario_key_onoff, 1)
    RETURN
EVT_END()

static void rankUp(int f, int rank, int told) {
    const int m = portMemberOfLuigi(f);
    portMemberSetRank(m, rank);
    printf("[luigi] rank: %s is now %s rank (story %d, %s)\n", portSlFriendName(f), rank == 2 ? "Ultra" : "Super",
           story(), told ? "told" : "caught up");
    fflush(stdout);
    if (told && sQueueN < QUEUE) {
        sQueue[sQueueN++] = f * 4 + rank;
    }
}

/* tests ($TTYD_PM64_LOG): every partner's rank, each its own, whenever one changes (Merlon's raise of a TTYD partner
   while one of Luigi's is worn in that place never touches his, nor his the partner's) */
static void ranksLog(void) {
    static char sLast[256];
    char line[256];
    int m, n = 0;
    if (getenv("TTYD_PM64_LOG") == NULL) {
        return;
    }
    for (m = 1; m < PORT_MEMBER_COUNT && n < (int)sizeof(line) - 24; m++) {
        if ((m <= 7 || m >= PORT_MEMBER_LUIGI_FIRST) && portMemberJoined(m)) {
            n += snprintf(line + n, sizeof(line) - (size_t)n, " %s %d", portMemberName(m), portMemberRank(m));
        }
    }
    line[n] = '\0';
    if (strcmp(line, sLast) != 0) {
        snprintf(sLast, sizeof(sLast), "%s", line);
        printf("[luigi] ranks:%s\n", line);
        fflush(stdout);
    }
}

static void frame(void) {
    int f, caught = 0;
    if (gp == NULL || seqGetSeq() != SEQ_GAME) {
        if (gp == NULL || (seqGetSeq() != SEQ_BATTLE && seqGetSeq() != SEQ_MAP_CHANGE)) {
            sSeen = 0; /* (a file left: the next one played is caught up quietly; a room change or a battle
                                keeps it, so a moment the story crosses in a scene that changes rooms is told) */
            sQueueN = 0;
            sToldLeft = 0;
        }
        sCalm = 0;
        return;
    }
    if (gp->inBattle || !on() || portGameLends(PORT_LEND_WORDS)) {
        sCalm = 0; /* (a visit's or a level's step of the story is no moment of the file's: "Blooey is now Super rank!"
                      was told once home from Peach's room, two chapters early) */
        return;
    }
    for (f = 1; f < PORT_SL_FRIENDS; f++) {
        const int m = portMemberOfLuigi(f);
        const int want = storyRank(f), seen = sSeenRank[f];
        int have;
        sSeenRank[f] = want;
        if (m == PORT_MEMBER_NONE || !portMemberJoined(m)) {
            continue;
        }
        have = portMemberRank(m);
        if (want <= have) {
            continue;
        }
        /* crossed while playing (the moment past what was seen): told; else (a load, a late join, "from the
           start") at once, quietly */
        if (sSeen && want > seen) {
            if (have == 0 && want == 2 && seen == 0) {
                rankUp(f, 1, 1); /* (both moments crossed at once: each told) */
            }
            rankUp(f, want, 1);
        } else {
            rankUp(f, want, 0);
            caught++;
        }
    }
    sSeen = 1;
    ranksLog();
    if (caught > 0 && !sToldOnce) {
        sToldOnce = 1; /* (once a session: a file already past a moment) */
        sToldLeft = TOLD_FRAMES;
        printf("[luigi] rank: notice: caught up (%d)\n", caught);
        fflush(stdout);
    }
    if (sToldLeft > 0) {
        sToldLeft--;
        portUiPostNotice("luigirank", PORT_UI_AT_TOP, PORT_UI_SOUND | PORT_UI_ENGLISH, CAUGHT_UP);
    }
    if (sQueueN == 0) {
        sCalm = 0;
        return;
    }
    if (!marioChkCtrl() || !marioChkKey() || marioStGetSystemLevel() != 0 || winCheck() || marioGetPtr() == NULL ||
        marioGetPtr()->characterId != 0) { /* (not in Peach's or Bowser's turns, which follow a chapter's boss) */
        sCalm = 0;
        return;
    }
    if (++sCalm < CALM_FRAMES) {
        return;
    }
    sCalm = 0;
    {
        char line[160];
        const int who = sQueue[0] / 4, rank = sQueue[0] % 4;
        memmove(sQueue, sQueue + 1, sizeof(sQueue[0]) * (size_t)(--sQueueN));
        snprintf(line, sizeof(line), portTrMessage(rank == 2 ? ULTRA_LINE : SUPER_LINE),
                 portTrMessage(portSlFriendName(who)));
        setText("pc_lr_rankup", line);
        printf("[luigi] rank: told: %s is now %s rank\n", portSlFriendName(who), rank == 2 ? "Ultra" : "Super");
        fflush(stdout);
        evtEntry(lr_fanfare, 10, 0);
    }
}

void portLuigiRankRegister(void) {
    static int sDone;
    if (!sDone) {
        sDone = 1;
        portModHostAddHook(1, kSlot_marioStMain, (void*)frame);
    }
}
