/* Which of a room's zone sets the story asks for (port/src/common/remake_music_story_pc.c): each room with two of them
 * just before, at and after its story steps, its flags, and rooms with one set. Built with the game's own flags. */
#include <stdio.h>
#include <string.h>

#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "port/remake_music_walk.h"

static int sStory, sBad;
static s32 sFlags[4];
static int sFlagN;
int swStoryPeek(void) { return sStory; }
int swGet(s32 id) {
    int i;
    for (i = 0; i < sFlagN; i++) {
        if (sFlags[i] == id) {
            return 1;
        }
    }
    return 0;
}

/* want: "" its own set, "_1" the other, NULL none */
static void is(int line, const char* map, int story, const char* want, int wantAgain) {
    int again = -1;
    const char* got;
    sStory = story;
    got = portRemakeMusicStorySet(map, &again);
    if ((got == NULL) != (want == NULL) || (got != NULL && strcmp(got, want) != 0) || again != wantAgain) {
        sBad++;
        printf("FAIL %d: %s at step %d: %s, again %d\n", line, map, story, got != NULL ? got : "none", again);
    }
}
#define IS(map, story, want, again) is(__LINE__, map, story, want, again)

int main(void) {
    /* Petal Meadows: both stones in and the path not open yet */
    IS("hei_00", STORY_STG1_08_OPENING_THE_PATH - 1, "", 1);
    sFlags[sFlagN++] = GSWF_HEI00_SUN_STONE_PLACED;
    IS("hei_00", STORY_STG1_08_OPENING_THE_PATH - 1, "", 1);
    sFlags[sFlagN++] = GSWF_HEI00_MOON_STONE_PLACED;
    IS("hei_00", STORY_STG1_08_OPENING_THE_PATH - 1, "_1", 1);
    IS("hei_00", STORY_STG1_08_OPENING_THE_PATH, "", 1);
    sFlagN = 0;
    IS("hei_06", STORY_STG1_06_01_GOLD_FUZZY - 1, "", 0);
    IS("hei_06", STORY_STG1_06_01_GOLD_FUZZY, "_1", 0);
    IS("gon_05", STORY_STG1_15_03_KEY_4 - 1, "", 0);
    IS("gon_05", STORY_STG1_15_03_KEY_4, "_1", 0);
    IS("gon_05", STORY_STG1_16_HOOKTAIL - 1, "_1", 0);
    IS("gon_05", STORY_STG1_16_HOOKTAIL, "", 0);
    IS("jin_04", 199, "", 0);
    IS("jin_04", 200, "_1", 0);
    IS("jin_06", 211, "_1", 0);
    IS("jin_06", 212, "", 0);
    IS("muj_05", STORY_STG5_40_TRUE_IDENTITY - 1, "", 0);
    sFlags[sFlagN++] = GSWF_MUJ05_SKULL_GEM_PLACED;
    IS("muj_05", STORY_STG5_40_TRUE_IDENTITY - 1, "_1", 0);
    IS("muj_05", STORY_STG5_40_TRUE_IDENTITY, "", 0);
    sFlagN = 0;
    IS("dou_11", STORY_STG5_34_KICKED_OFF - 1, "", 0);
    IS("dou_11", STORY_STG5_34_KICKED_OFF, "_1", 0);
    IS("dou_11", STORY_STG5_35_ESCAPE_ROUTE, "_1", 0);
    IS("dou_11", STORY_STG5_35_ESCAPE_ROUTE + 1, "", 0);
    /* tik_05 has none outside its steps */
    IS("tik_05", STORY_STG7_52_THE_PEDESTAL - 1, NULL, 1);
    IS("tik_05", STORY_STG7_52_THE_PEDESTAL, "_1", 1);
    IS("tik_05", STORY_STG8_END_AFTER_THE_BATTLE, "_1", 1);
    IS("tik_05", STORY_STG8_END_AFTER_THE_BATTLE + 1, NULL, 1);
    IS("las_20", STORY_STG8_11_STAR_PUZZLE - 1, "", 1);
    IS("las_20", STORY_STG8_11_STAR_PUZZLE, "_1", 1);
    IS("las_22", STORY_STG8_11_STAR_PUZZLE, "_1", 0);
    IS("las_27", STORY_STG8_15_GRODUS - 1, "", 0);
    IS("las_27", STORY_STG8_15_GRODUS, "_1", 0);
    IS("las_27", STORY_STG8_15_GRODUS + 1, "", 0);
    /* a room with one set, at any step */
    IS("gor_01", 0, "", 0);
    IS("gor_01", 405, "", 0);
    IS("hei_01", STORY_STG1_08_OPENING_THE_PATH - 1, "", 0);
    printf("remake_music_story_test: %s\n", sBad ? "FAILED" : "all passed");
    return sBad != 0;
}
