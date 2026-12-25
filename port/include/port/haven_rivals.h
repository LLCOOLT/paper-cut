#ifndef PORT_HAVEN_RIVALS_H
#define PORT_HAVEN_RIVALS_H

/* Star Haven's rivals (Super Paper Mario's and Sticker Star's bosses: spm_bosses_aurora.c, ss_bosses_aurora.c): one
 * more of each comes after each chapter, at the first story point after that chapter's boss is beaten, so a player
 * who has just won the chapter finds them there (port/src/aurora/haven_rivals_aurora.c). They came at the next
 * chapter's start before (chapter 2's title card for Fracktail, in Boggly Woods), so after Hooktail and on the way
 * to Boggly Woods there was no Fracktail yet. */

#include "evt/evt_story.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the story point (GSW 0) each chapter's rivals come at: the one the game sets as its boss's fight is won */
#define PORT_HAVEN_AFTER_CH1 STORY_STG1_17_FATHER_AND_SON_REUNITED /* Hooktail (gon_11, set with 55 after it) */
#define PORT_HAVEN_AFTER_CH2 STORY_STG2_25_AFTER_THE_BOSS_BATTLE   /* Magnus von Grapple (mri_01) */
#define PORT_HAVEN_AFTER_CH3 STORY_STG3_33_PEACH_THE_SECRET_WEAPON /* Grubba (the interlude after his fight) */
#define PORT_HAVEN_AFTER_CH4 STORY_STG4_15_DOOPLISS_BATTLE_2       /* Doopliss (jin_04, set after the fight) */
#define PORT_HAVEN_AFTER_CH5 STORY_STG5_42_PIRATES_VS_X_NAUTS      /* Lord Crump at the grotto (muj_00, after it) */
#define PORT_HAVEN_AFTER_CH6 STORY_STG6_48_SMORG_MIASMA            /* the Smorg (rsh_06, after it) */
#define PORT_HAVEN_AFTER_CH7 STORY_STG7_20_LORD_CRUMP_DEFEATED     /* Magnus von Grapple 2.0 (aji_14, after it) */
#define PORT_HAVEN_AFTER_CH8 STORY_STG8_END_AFTER_THE_BATTLE       /* the Shadow Queen (las_29) */

/* chapter (1..8): its rivals' story point */
int portHavenAfterChapter(int chapter);
/* the chapter whose rivals a story point brings (1..8), or the first chapter's for a point before them all */
int portHavenChapterOf(int story);

/* Super Paper Mario's and Sticker Star's next one still to come on this file, its English name (NULL: none to come,
 * or the bosses off); *chapter the chapter it comes after */
const char* portSpmBossNext(int* chapter);
const char* portSsBossNext(int* chapter);

/* the board's line in Star Haven (pm64_board_aurora.c): 1 and the message's text set (tag "pc_hv_rivals") with
 * either game's bosses on; 0 nothing to say */
int portHavenRivalsText(void);

#ifdef __cplusplus
}
#endif

#endif
