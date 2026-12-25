/* The remake's walking music: which of a room's zone sets the story asks for (port/remake_music_walk.h). Checked by
 * tests/port/remake_music_story_test.c */
#include <string.h>

#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "port/remake_music_walk.h"

const char* portRemakeMusicStorySet(const char* map, int* again) {
    const int story = swStoryPeek();
    *again = 0;
    if (strcmp(map, "hei_00") == 0) {
        *again = 1;
        return story < STORY_STG1_08_OPENING_THE_PATH && swGet(GSWF_HEI00_SUN_STONE_PLACED) &&
                       swGet(GSWF_HEI00_MOON_STONE_PLACED)
                   ? "_1"
                   : "";
    }
    if (strcmp(map, "hei_06") == 0) {
        return story >= STORY_STG1_06_01_GOLD_FUZZY ? "_1" : "";
    }
    if (strcmp(map, "gon_05") == 0) {
        return story >= STORY_STG1_15_03_KEY_4 && story < STORY_STG1_16_HOOKTAIL ? "_1" : "";
    }
    if (strcmp(map, "jin_04") == 0 || strcmp(map, "jin_06") == 0) {
        return story >= 200 && story <= 211 ? "_1" : "";
    }
    if (strcmp(map, "muj_05") == 0) {
        return swGet(GSWF_MUJ05_SKULL_GEM_PLACED) && story != STORY_STG5_40_TRUE_IDENTITY ? "_1" : "";
    }
    if (strcmp(map, "dou_11") == 0) {
        return story == STORY_STG5_34_KICKED_OFF || story == STORY_STG5_35_ESCAPE_ROUTE ? "_1" : "";
    }
    if (strcmp(map, "tik_05") == 0) {
        *again = 1;
        return story >= STORY_STG7_52_THE_PEDESTAL && story <= STORY_STG8_END_AFTER_THE_BATTLE ? "_1" : NULL;
    }
    if (strcmp(map, "las_20") == 0 || strcmp(map, "las_22") == 0) {
        *again = strcmp(map, "las_20") == 0;
        return story >= STORY_STG8_11_STAR_PUZZLE ? "_1" : "";
    }
    if (strcmp(map, "las_27") == 0) {
        return story == STORY_STG8_15_GRODUS ? "_1" : "";
    }
    return "";
}
