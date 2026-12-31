/* The Legend difficulty (port/include/port/legend_mode.h): its rules' checks for the battle code, and the file's
 * mark (held from the new game, the story finished on it). */
#include "port/file_in_play.h"
#include "port/legend_mode.h"
#include "port/achievements.h"
#include "port/gameplus.h"
#include "port/mode_lending.h"
#include "port/open_world.h"
#include "port/replay.h"
#include "port/scrapbook.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <string.h>

int portDifficultyOverridden(void); /* gameplus_pc.c: a mode's own scaling in place of the difficulty */

int portLegendModeSet(void) {
    return portGameplus("difficulty") == PORT_LEGEND_DIFFICULTY;
}

int portLegendModeOn(void) {
    return portLegendModeSet() && !portDifficultyOverridden();
}

/* --- in battle --- */

int portLegendModeItemsShut(BattleWork* wp) {
    static int sWasShut;
    int used, shut;
    if (wp == NULL || !portLegendModeOn()) {
        sWasShut = 0;
        return 0;
    }
    used = wp->actRecord.marioAttackItems + wp->actRecord.marioSupportItems + wp->actRecord.partnerAttackItems +
           wp->actRecord.partnerSupportItems;
    shut = used >= PORT_LEGEND_ITEMS;
    if (shut != sWasShut) {
        printf("[legend] items this battle: %d of %d, the Items command %s\n", used, PORT_LEGEND_ITEMS,
               shut ? "shut" : "open");
        fflush(stdout);
    }
    sWasShut = shut;
    return shut;
}

/* the story's bosses and the optional ones, every form they take in a fight */
static int bossKind(int kind) {
    switch (kind) {
        case UNIT_LORD_CRUMP_PROLOGUE:
        case UNIT_BLOOPER:
        case UNIT_GOLD_FUZZY:
        case UNIT_HOOKTAIL:
        case UNIT_BELDAM_CHAPTER2:
        case UNIT_MARILYN_CHAPTER2:
        case UNIT_VIVIAN_CHAPTER2:
        case UNIT_MAGNUS:
        case UNIT_BOWSER_CHAPTER3:
        case UNIT_RAWK_HAWK:
        case UNIT_MACHO_GRUBBA:
        case UNIT_ATOMIC_BOO:
        case UNIT_DOOPLISS_CHAPTER4_FIGHT1:
        case UNIT_DOOPLISS_CHAPTER4_INVINCIBLE:
        case UNIT_DOOPLISS_CHAPTER4_FIGHT2:
        case UNIT_CORTEZ:
        case UNIT_CORTEZ_BONE_PILE:
        case UNIT_LORD_CRUMP_CHAPTER5:
        case UNIT_SMORG:
        case UNIT_MAGNUS2_0:
        case UNIT_GLOOMTAIL:
        case UNIT_BELDAM_CHAPTER8:
        case UNIT_MARILYN_CHAPTER8:
        case UNIT_DOOPLISS_CHAPTER8:
        case UNIT_BOWSER_CHAPTER8:
        case UNIT_KAMMY_KOOPA:
        case UNIT_GRODUS:
        case UNIT_SHADOW_QUEEN_PEACH:
        case UNIT_SHADOW_QUEEN_INVINCIBLE:
        case UNIT_SHADOW_QUEEN_DEMON:
        case UNIT_BONETAIL:
            return 1;
        default:
            return 0;
    }
}

int portLegendModeNoEscape(BattleWork* wp) {
    static int sToldTurn = -1;
    int i;
    if (wp == NULL || !portLegendModeOn()) {
        return 0;
    }
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* u = wp->units[i];
        if (u != NULL && u->alliance == 1 && (bossKind((int)u->currentKind) || bossKind((int)u->initialKind))) {
            if (sToldTurn != (int)wp->actRecord.turnCount) { /* (once a turn: the menu is made again often) */
                sToldTurn = (int)wp->actRecord.turnCount;
                printf("[legend] a boss (unit %d): no running\n", (int)u->currentKind);
                fflush(stdout);
            }
            return 1;
        }
    }
    return 0;
}

int portLegendModeGuardLate(BattleUnit* attacker, BattleUnit* target, unsigned guarded) {
    static int sTold;
    if (!guarded || attacker == NULL || target == NULL || attacker->alliance != 1 || target->alliance != 0 ||
        !portLegendModeOn()) {
        return 0;
    }
    if (!sTold) {
        sTold = 1;
        printf("[legend] a Guard: its 1 off after the %d %%\n", PORT_LEGEND_PERCENT);
        fflush(stdout);
    }
    return 1;
}

static const char* tr(const char* english) {
#ifdef TTYD_BACKEND_AURORA
    return portTrGame(english);
#else
    return english; /* the headless build has no translations */
#endif
}

const char* portLegendModeMsg(const char* tag) {
    if (tag != NULL && strcmp(tag, "pc_lgdiff_items") == 0) {
        return tr("Legend: 3 items a battle,\nand they're used up.");
    }
    return NULL;
}

/* --- the file's mark --- */

/* each chapter's end (the prologue's .. chapter 8's): a story jump across one isn't the file's own play */
static const short kChapterEnd[] = {
    STORY_STG0_END_TO_STAGE_1,      STORY_STG1_END_TO_STAGE_2,         STORY_STG2_END_TO_GLITZVILLE,
    STORY_STG3_END_TO_STAGE_4,      STORY_STG4_END_OFF_TO_THE_KEYS,    STORY_STG5_END_THE_TRAIN_LEAVES,
    STORY_STG6_END_ULTRA_HAMMER,    STORY_STG7_END_TO_THE_LAST_DUNGEON, STORY_STG8_END_AFTER_THE_BATTLE,
};
#define ENDS ((int)(sizeof(kChapterEnd) / sizeof(kChapterEnd[0])))

static int chapterOf(int story) {
    int c = 0;
    while (c < ENDS && story >= kChapterEnd[c]) {
        c++;
    }
    return c;
}

static int sKnown, sHeld, sPrevStory, sWrites, sLostNotice;

static void lose(const char* why) {
    if (sHeld != 0) {
        printf("[legend] the file's Legend mark is gone: %s\n", why);
        fflush(stdout);
        sLostNotice = 300;
    }
    sHeld = 0;
}

void portLegendModeFrame(void) {
    const SequenceType seq = seqGetSeq();
    int story;
    if (sLostNotice > 0) {
        sLostNotice--;
        portUiPostNotice("legend-mark", PORT_UI_AT_TOP, PORT_UI_ENGLISH,
                         "Legend is off: this file's Legend mark is gone.");
    }
    if (seq == SEQ_TITLE || seq == SEQ_LOAD || seq == SEQ_LOGO || seq == SEQ_GAME_OVER || gp == NULL ||
        !portFileInPlay() || pouchGetPtr() == NULL || portReplayActive() || portStateSyncCopyHeld()) {
        sKnown = 0;
        return;
    }
    if (seq != SEQ_GAME && seq != SEQ_BATTLE && seq != SEQ_MAP_CHANGE) {
        return;
    }
    if (portGameLends(PORT_LEND_WORDS)) {
        /* (a special place's step of the story, a level's, a scene's of the screening room: no jump of the file's) */
        if (sKnown && !portLegendModeSet()) {
            lose("Legend turned off");
        }
        return;
    }
    story = swByteGet(GSW_STORY_PROGRESS);
    if (!sKnown) {
        const int slot = gp->lastSlot >= 0 && gp->lastSlot <= 3 ? (int)gp->lastSlot : -1;
        /* (a new game: held from here when Legend is on; a file loaded: what its block kept, while Legend is on) */
        const int mark = story == 0 ? 1 : slot >= 0 ? portSaveFilesLegendMark(slot) : 0;
        sHeld = portLegendModeSet() ? mark : 0;
        sKnown = 1;
        sPrevStory = story;
        sWrites = gPortStoryScriptWrites;
        sLostNotice = 0;
        printf("[legend] file %d at story %d: Legend %s, the mark %d\n", slot + 1, story,
               portLegendModeSet() ? "on" : "off", sHeld);
        fflush(stdout);
        return;
    }
    if (sHeld != 0 && !portLegendModeSet()) {
        lose("Legend turned off");
    }
    if (story != sPrevStory) {
        const int played = gPortStoryScriptWrites != sWrites && gPortStoryScriptValue == story;
        /* (an open-world file reads each room's own chapter's story: another value there is only another room) */
        if (!played && !portOpenOn() && chapterOf(story) != chapterOf(sPrevStory)) {
            lose("a story jump into another chapter");
        } else if (played && sHeld != 0 && sPrevStory < STORY_STG8_END_AFTER_THE_BATTLE &&
                   story >= STORY_STG8_END_AFTER_THE_BATTLE) {
            sHeld = 2;
            portAchievementCounterMax("legend_story", 1);
            printf("[legend] the story finished on Legend\n");
            fflush(stdout);
        }
        sPrevStory = story;
    }
    sWrites = gPortStoryScriptWrites;
}

int portLegendModeMark(int newFile, int oldMark) {
    int mark;
    if (newFile) {
        mark = portLegendModeSet() ? 1 : 0;
    } else if (sKnown) {
        mark = sHeld;
    } else {
        mark = portLegendModeSet() && oldMark >= 1 && oldMark <= 2 ? oldMark : 0;
    }
    printf("[legend] a save: the mark %d\n", mark);
    fflush(stdout);
    return mark;
}

/* port/settings/features/save_files.cpp: the block's line (a build without the save files' block: none) */
__attribute__((weak)) int portSaveFilesLegendMark(int slot) {
    (void)slot;
    return 0;
}
