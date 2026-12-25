#ifndef PORT_CHAPTER_GOODS_H
#define PORT_CHAPTER_GOODS_H

/* Which chapter's pictures and tracks are open (port/src/common/gameplus2_pc.c): the rule the trophy room's Art page
 * (port/art_gallery.h) and the Jukebox (qol_pc.c portJukeboxUnlocked) share. A chapter opens at once, when the story
 * is past its end and all of its Star Pieces (the pictures) or its Shine Sprites (the tracks) are found. Once the
 * story is over only what was found counts. In an open-world file each chapter goes by its own story. */

#ifdef __cplusplus
extern "C" {
#endif

/* 0 the prologue and Rogueport (its sewers too), 1-8 the chapters, 9 what opens with the end of the story */
#define PORT_CHAPTER_GOODS 10

/* 1 when group is open by its Star Pieces (sprites 0) or its Shine Sprites (sprites 1). found and total (NULL: not
 * wanted) are the group's own; total 0: it only waits for the end of the story */
int portChapterGoodsOpen(int group, int sprites, int* found, int* total);

/* Before 0.7.1 pictures and tracks opened one by one, a share for each Star Piece or Shine Sprite found. Whatever a
 * file had open then stays open for good: as a file is first played with this rule, how many Star Pieces and (with
 * the Jukebox on that rule) Shine Sprites it had is kept beside it, and which chapters' pictures were open by then.
 * 0 for a new file, and with no file in play. */
int portFileHadPieces(void);
int portFileHadSprites(void);
int portFileHadChapter(int group);

/* the Star Pieces found as that older rule counted them (every flag that names one, the hundredth the last), and all
 * there are */
int portStarPiecesFound(int* total);

/* A picture of the Art page looked at on this file (mark 1: from now on). A file with no game in play: seen. */
int portArtSeen(int piece, int mark);

#ifdef __cplusplus
}
#endif

#endif
