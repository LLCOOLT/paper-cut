#ifndef PORT_FIGHT_BGM_H
#define PORT_FIGHT_BGM_H

/* Which of a fight's tracks the game leaves out (src/pmario_sound.c psndBGMOn_f_d), by their psbgmlist ids.
 *
 * The GameCube never starts the win fanfare after a boss: the boss's theme goes on under the Star Points. It also keeps
 * Bowser's scene music through his fight at the Glitz Pit, theme and fanfare left out. The remake has a theme for that
 * fight and a win piece for every boss but the Shadow Queen, so with its music playing those are started (own). */

#include "evt/evt_story.h"

enum {
    PORT_BGM_BOSS_FIRST = 0x80, /* BGM_BOSS_STG1_GONBABA1 */
    PORT_BGM_BOSS_BOWSER = 0x8C,
    PORT_BGM_BOSS_LAST = 0x8E, /* BGM_BOSS_STG8_LAST_BOSS2 */
    PORT_BGM_WIN1 = 0x90,
    PORT_BGM_WIN2 = 0x91,
    PORT_BGM_COUNTDOWN = 0xA4,    /* BGM_EVT_DANGER4 */
    PORT_BGM_BOWSER_SCENE = 0xC3, /* BGM_EVT_KUPPA2 */
};

static inline int portFightBgmIsWin(int id) {
    return id == PORT_BGM_WIN1 || id == PORT_BGM_WIN2;
}

static inline int portFightBgmInChapter3(int story) {
    return story >= STORY_STG3_00_WELCOME_TO_GLITZVILLE && story < STORY_STG4_00_WELCOME_TO_STAGE_4;
}

/* 1 when the game doesn't start track id: field and fight are the ids on channels 0 and 1 (-1 none), own 1 when the
 * remake has its own piece for this moment (portMusicFightOwn) */
static inline int portFightBgmRefused(int id, int field, int fight, int story, int own) {
    const int win = portFightBgmIsWin(id);
    if (own || (!win && id != PORT_BGM_BOSS_BOWSER)) {
        return 0;
    }
    if (portFightBgmInChapter3(story) && (!win || field == PORT_BGM_BOWSER_SCENE)) {
        return 1;
    }
    if (win && field == PORT_BGM_COUNTDOWN && story >= STORY_STG2_23_TIME_BOMB_ACTIVATED &&
        story < STORY_STG2_24_BOSS_BATTLE) {
        return 1;
    }
    return win && fight >= PORT_BGM_BOSS_FIRST && fight <= PORT_BGM_BOSS_LAST;
}

/* 1 for a track of Bowser's Glitz Pit fight on channel 1, started over his scene's music (own, above): the game keeps
 * everything playing while that scene's music is on, and this has to stop with the fight */
static inline int portFightBgmStops(int channel, int id) {
    return channel == 1 && (id == PORT_BGM_BOSS_BOWSER || portFightBgmIsWin(id));
}

#endif
