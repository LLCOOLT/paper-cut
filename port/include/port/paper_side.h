#ifndef PORT_PAPER_SIDE_H
#define PORT_PAPER_SIDE_H
/* A paper form (tube, paper-thin, spring, spin: a sheet wearing the character's picture, animPaperPoseDispSub; not the
 * plane or the boat, whose sheets are pictures painted on the disc: Luigi's are the L Emblem's, with an M) with a
 * letter on the character: Luigi's L. The picture is taken anew each frame, and the sheet shows it mirrored when he
 * faces the other way, or on a fold's back. How it shows is measured as it's drawn in the world, from the sheet's own
 * triangles, and the next frame's picture is taken for that side, on the remake's models (portRemake3dCaptureSide).
 * A side changes edge-on, so the frame between isn't seen. The GameCube's own models: as before.
 * $TTYD_REMAKE_PAPERSIDE=0: the picture always for the sheet as drawn, as before; $TTYD_REMAKE_TURN_LOG=1: a line as a
 * form's side changes. */
#include <dolphin/types.h>
#include <dolphin/mtx.h>
#ifdef __cplusplus
extern "C" {
#endif

extern int gPortPaperSide; /* a form is being measured (animPoseDrawMtx) */
/* around the draw of pose poseId's form in the world, once a pass: its triangles add up */
void portPaperSideBegin(int poseId);
void portPaperSideEnd(void);
/* one fan of it under view x model, its texture coordinates and the matrix (GX_MTX2x4, over s, t, 1, 1) that lays the
 * picture on it; cull the shape's GX cull mode */
void portPaperSideFan(MtxPtr posMtx, int n, const Vec* pos, const f32 (*uv)[2], const f32 (*tex)[4], int cull);
/* how pose poseId's form last showed its picture: 0 as taken, 1 mirrored, -1 not known (none drawn just now) */
int portPaperSide(int poseId);

#ifdef __cplusplus
}
#endif
#endif
