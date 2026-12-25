// dispdrv.c: the display driver (DispEntry, dispEntry/dispDraw): per-camera draw callbacks sorted by depth.
#pragma once

#include <dolphin/types.h>
#include "driver/camdrv.h"

typedef void (*DispCallback)(CameraId cameraId, void* param);

typedef struct DispEntry {
    u8 cameraId;           // 0x0, CameraId
    u8 renderMode;         // 0x1
#ifdef TARGET_PC
    u8 portEffect;         // PC port, in the padding: queued by an effect (portDispEffects)
#endif
    f32 order;             // 0x4
    DispCallback callback; // 0x8
    void* param;           // 0xC
} DispEntry;

void dispInit(void);
void dispReInit(void);
void dispEntry(CameraId camera, f32 order, s32 renderMode, DispCallback callback, void* param);
void dispSort(void);
void dispDraw(CameraId cameraId);
f32 dispCalcZ(Vec* input);
DispEntry* dispGetCurWork(void);
#ifdef TARGET_PC
void portDispEffects(int on); // PC port: the entries queued from now on are effects' (below)
#endif
#if defined(TARGET_PC) && defined(TTYD_BACKEND_AURORA)
/* PC port: a see-through (render mode 2 or 5) draw on the 3D camera that pictures something solid draws its shape
 * again between these, into the depth alone (its texels of alpha 0x80 and up), when a pass over the 3D scene reads
 * the depth (port/remaster.h portScenePostReadsDepth): Begin returns 0 when nothing is to be drawn, End puts back
 * the entry's own state. Nothing changes on the screen; the pass then sees the picture, not what is behind it. */
int portDispDepthPassBegin(CameraId cameraId);
void portDispDepthPassEnd(void);
/* PC port: an overlay drawn on a 3D camera with a projection of its own and no depth (the Chapter clear banner,
 * eff_stageclear.c) is listed here once; while a pass over the 3D scene reads the depth, its entries are left out
 * of dispDraw (portDispDefer) and drawn after that pass (portDispDrawAfterPost: camdrv.c's camDraw and
 * interp_aurora.c's in-between frames), so the pass doesn't shade them by the scene behind them */
void portDispAfterPost(DispCallback callback);
/* the same for a Heart Block's price, only where day and night asks (port/daynight.h portDayNightSignsOver); it keeps
 * its depth test, so what stands before it still hides it */
void portDispSign(DispCallback callback);
int portDispDefer(DispEntry* entry);
void portDispDrawAfterPost(void);
/* PC port: an overlay that covers the 3D scene but must stay under the effect cameras (fadedrv.c's fades on the
 * 3D camera: the closing spot, the black and white fades, the white-out) is listed here once; while a pass over the
 * 3D scene reads the depth, those passes (sun shadow, ray-traced lighting, Remaster) run in dispDraw just before
 * its entry instead of before the 2D camera, so they shade the scene and not the fade (rim light outlined the stage
 * through a black fade, ambient occlusion shaded it through a white one). portScenePasses is the 2D camera's place
 * (camDraw, interp_aurora.c, the replay's hook): those passes unless they already ran this view, then bloom;
 * portSceneDepthPasses is the early run (the replay's PORT_INTERP_HOOK_DEPTH_PASSES runs it again). */
void portDispBeforePasses(DispCallback callback);
/* PC port: a remake room's light replaces every pixel of a solid surface it lights, and what was blended over it with
 * no depth of its own went with it: flames, light shafts, dust, sparkles, the talk balloon showed over the sky alone.
 * The effects' see-through draws and their overlays (render mode 8), those queued between portDispEffects(1) and (0)
 * (effdrv.c's effMain) on the 3D cameras, are drawn after the light instead, in their order, against the scene's
 * depth, before the overlays above; a fade on the 3D camera still covers them. portDispSceneEffects draws them: just
 * before portScenePasses' place, the passes that read the depth run first there and bloom after, for them too. portDispAfterLight: such a draw is running; one that draws a model says so with
 * portDispEffectModel and from then on is drawn in its place, for the light to take. $TTYD_FX_AFTERLIGHT=0: all in
 * their place, as before */
void portDispSceneEffects(void);
/* PC port: a GameCube smoke puff's draw in a remake room (the dust at Mario's feet, the hammer's): between Begin and End
 * it is cut out by its alpha, writes its depth and is marked as a GameCube-drawn character is (port/remake_3d.h
 * portRemakeDeferredCharBegin), so the room's light takes it; blended over the lit room it was glaring white in a dim
 * corridor. Begin 0: not in such a room, drawn as before. $TTYD_FX_LITSMOKE=0: never */
int portDispPaperBegin(CameraId cameraId);
void portDispPaperEnd(void);
int portDispAfterLight(void);
void portDispEffectModel(void);
/* PC port: 1 while the 3D cameras are drawn into a picture of its own that gets no pass (Player 2's own window): each
 * draw in its place there, none kept for the main view's passes, and none of those run for it */
void portDispOwnView(int on);
void portScenePasses(void);
void portSceneDepthPasses(void);
#endif
