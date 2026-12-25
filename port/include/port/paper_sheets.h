#ifndef PORT_PAPER_SHEETS_H
#define PORT_PAPER_SHEETS_H

/* The plane's and the boat's paper with the Play as pick on it (port/src/common/paper_sheets_pc.c).
 *
 * The tube, the paper-thin form, the spring and the pipes wear a picture of the character taken as they are drawn. The
 * plane (p_hikohki) and the boat (p_hune) don't: their paper is painted on the disc, a sheet with Mario on it and that
 * sheet folded, one picture for each step of the fold. So Luigi, Peach and Bowser folded into Mario's picture
 * (Luigi's in the L Emblem's green, an M on his cap; Peach's and Bowser's the plain one).
 *
 * Here each of those pictures is made again for the pick, from the player's own disc: the paper as the disc has it,
 * its shading and folds kept, with Mario taken off (paper_sheets_math.h), and on it the pick himself, taken in the
 * same offscreen pass as the other forms' pictures: his Wardrobe colours, Gold and the remake look with him. Where the
 * sheet is folded, his picture is folded the same way. He leaps as Mario does on the disc's, the pose he has just
 * before he turns to paper. The side of the paper that shows him facing left is taken from him facing left, so a letter
 * on his cap reads right on both (port/emblem.h). The sheet is Mario's size whoever is on it.
 *
 * Mario keeps the disc's pictures, with the L and W Emblems' too. A texture pack's own pictures of the L Emblem's
 * sheets are Luigi's, as they were before: he keeps those the pack has. Draw only. */

#include <dolphin/gx.h>
#include <dolphin/mtx.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The paper overlay (its file's name) is the plane's or the boat's. */
int portPaperSheetKind(const char* paper);
/* From animPaperPoseDispSub, once a pose with a paper overlay has been taken: owner its pose, pick the stand-in's that
 * is to be on its paper (-1: none, the disc's own), paper the overlay's file, sheet its texture file's name. */
void portPaperSheetsTake(int owner, int pick, const char* paper, const char* sheet);
/* Each frame a pick stands in for Mario in the field: the paper of the plane and the boat made ready before they are
 * used, once the file has them (luigi_pc.c) */
void portPaperSheetsAhead(void);
/* The pose whose paper overlay is being drawn (-1: none), set by animPoseDrawMtx around it; and the picture that stands
 * for texture index of its sheet, or NULL: the disc's own. */
extern int gPortPaperSheetOwner;
GXTexObj* portPaperSheetTex(int owner, int index);

/* animdrv.c: the pose drawn into the offscreen buffer as animPaperPoseDispSub draws one, in its animation anim (NULL:
 * the one it plays) at that frame, facing left as the models do, or (mirror) right; left as it was. box: its pixels
 * (left, top, right, bottom), true to the pixel for the GameCube's model; remake: the remake's model where that look is
 * on (its box is its cards', wider than what shows). 0: none drawn. */
int portAnimCaptureDraw(int pose, const char* anim, float frame, int mirror, int remake, int box[4]);
/* luigi_pc.c: the stand-in's animation for Mario's leap (M_J_1B), as he is painted on the disc's sheets, or NULL */
const char* portLuigiPaperLeap(int pose);

#ifdef __cplusplus
}
#endif

#endif
