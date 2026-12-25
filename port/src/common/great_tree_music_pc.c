/* The Great Tree's music after chapter 2, as the remake plays it (port/include/port/great_tree_music.h).
 *
 * The remake plays the Punis' theme in a Great Tree room for one part of the story (STG2_20 up to STG2_21, and STG2_21_04 up to STG2_26) and the Great Tree's field
 * music otherwise, so from Praise from the Puni (STG2_26) on it is the Great Tree's music everywhere. The
 * GameCube game's swap (psndBGMOn) has no end; with the setting on it ends at STG2_26 too, and mri_03's own ask
 * (BGM_EVT_STG2_PUNI2, not on the disc) becomes the Great Tree's music, so that room plays it however Mario
 * came in. */
#include <stdio.h>
#include <string.h>
#include "port/great_tree_music.h"
#include "port/rules.h"
#include "port/settings.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mariost.h"

static const char kKey[] = "remake_great_tree_music";
enum { kGreatTreeBgm = 0x4F }; /* BGM_STG2_MRI1 in psbgmlist (src/pmario_sound.c) */
static int* sOn;

int portGreatTreeMusic(void) {
    if (sOn == NULL) {
        sOn = portSettingsDeclare(kKey, 0, 0, 1);
    }
    return *sOn;
}

const char* portGreatTreeMusicKey(void) {
    return kKey;
}

static int chapterOver(void) {
    return swByteGet(GSW_STORY_PROGRESS) >= STORY_STG2_26_PRAISE_FROM_THE_PUNI;
}

int portGreatTreeMusicKeep(void) {
    const int on = portGreatTreeMusic();
    const int over = chapterOver();
    const int keep = on && over; /* (before: the Punis follow Mario, their theme in the remake too) */
    if (over) {
        portRuleTrace(kKey, on, "%s after chapter 2 plays %s", gp->currentMapName,
                      keep ? "the Great Tree's music" : "the Punis' theme");
    }
    printf("[great tree music] %s story %d: BGM_STG2_MRI1 asked for, %s (chapter 2 %s, setting %s)\n",
           gp->currentMapName, (int)swByteGet(GSW_STORY_PROGRESS),
           keep ? "BGM_STG2_MRI1 plays" : "BGM_STG2_MRI2 plays in its place", over ? "over" : "not over",
           on ? "on" : "off");
    fflush(stdout);
    return keep;
}

int portGreatTreeMusicAsked(const char* name, int index) {
    int on, over, tree;
    if (name == NULL || strcmp(name, "BGM_EVT_STG2_PUNI2") != 0 || strncmp(gp->currentMapName, "mri_", 4) != 0) {
        return index;
    }
    on = portGreatTreeMusic();
    over = chapterOver();
    tree = on && over;
    printf("[great tree music] %s story %d: BGM_EVT_STG2_PUNI2 asked for, %s (chapter 2 %s, setting %s)\n",
           gp->currentMapName, (int)swByteGet(GSW_STORY_PROGRESS),
           tree ? "BGM_STG2_MRI1 in its place" : "not on the disc: the music goes on", over ? "over" : "not over",
           on ? "on" : "off");
    fflush(stdout);
    return tree ? kGreatTreeBgm : index;
}
