/* Click or tap to talk and check (input parity; port/src/common/field_click_pc.c).
 *
 * A left click (or a tap on the touch build) on a friendly NPC in the field, or on a spot A checks (a sign, a door,
 * a case on a wall: casedrv.c's "in front, A" cases), walks Mario up to it and presses A there, as a controller's
 * player would. A click on the partner out is still its ability, one on an NPC Mario can talk to now still talks at
 * once (menu_tap_pc.c), and one anywhere else is still the co-op ping's. The walk is the stick, read by the game
 * as the controller's (online and replays carry it); any stick or button of the player's ends it. */
#ifndef PORT_FIELD_CLICK_H
#define PORT_FIELD_CLICK_H

#include <dolphin/mtx.h>
#include <dolphin/pad.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the point (0-1 across the picture) is on an NPC or a check spot a click walks to (ping_pc.c: no ping then) */
int portFieldClickTargetAt(float nx, float ny);
/* a click at the point: a walk to what is there begun (1), or nothing there (0); on the game's thread */
int portFieldClickWalkStart(float nx, float ny);
/* each pad read (menu_tap_pc.c's portMenuApplyPad): the walk's stick in pad[0]; 1 when it has arrived and A is
 * to be pressed now */
int portFieldClickWalkPad(PADStatus* pad);
/* a walk under way */
int portFieldClickWalking(void);
/* tests (flows_pc.c's "dev click npc:NAME" and "dev click check:HIT"): the NPC's (by its name in the map's scripts)
 * or the check spot's middle on the picture in the game's 2D units; 0 when it isn't there or on the picture */
int portFieldNpcScreen(const char* name, float* gx, float* gy);
int portFieldCheckScreen(const char* hit, float* gx, float* gy);

/* menu_tap_pc.c: world point w through the field's 3D camera into the game's 2D units (608 x 480 about the middle,
 * y up), 0 behind it; a point on the picture (0-1) into the same units */
int portFieldProjectPoint(const Vec* w, float* gx, float* gy);
void portFieldPictureToGame(float nx, float ny, float* gx, float* gy);

#ifdef __cplusplus
}
#endif

#endif
