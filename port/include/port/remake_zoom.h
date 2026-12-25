#ifndef PORT_REMAKE_ZOOM_H
#define PORT_REMAKE_ZOOM_H
/* The remake look's zoom while a paper move is on (the tube, the boat, the plane, the spin hammer, the Spring Jump and
 * paper-thin): while the remake's road has the field camera (port/remake_roadcam.h) the picture closes in on Mario
 * the remake's way, instead of the GameCube's own zoom (camMain). It reads what Mario is doing and changes nothing of
 * it: the moves run as ever.
 *
 * What is shown is a part of the picture blown up to all of it, never anything outside it. The zoom is in the cameras'
 * projections, not in their views as the GameCube's: a view stays a plain turn and move, which is what everything that
 * takes the eye or a direction from it counts on (the remake look's light, fog, sky and level of detail).
 *
 * $TTYD_REMAKE_ZOOM=0: the GameCube's zoom, as before. */
#ifdef __cplusplus
extern "C" {
#endif

/* camMain, each camera once its view is made: the zoom put into the 3D camera's projection (worked out once a frame)
 * and its effect cameras'. 1 when the remake's zoom is in charge (the GameCube's stays off), else 0 */
int portRemakeZoomCamera(int cameraId);
/* the view cuts to another place (a warp, a road reset): the height the zoom follows starts over there; visit: a new
 * visit to a room, nothing of the zoom kept */
void portRemakeZoomReset(int visit);
/* The view as drawn now, for whatever finds a place in the picture (or in a copy of it) with a lens of its own instead
 * of the camera's projection: `view`, a view of the camera cam (its own, or one made like it), with this frame's zoom
 * put in, so that a plain lens of the camera's field of view lands where the picture shows the place. Exactly `view`
 * while nothing is zoomed (then 0, else 1). out may be view. Only for that: it is no turn and move while a zoom runs, so no eye or
 * direction can be taken from it */
struct CameraEntry;
int portRemakeZoomView(const struct CameraEntry* cam, float (*view)[4], float (*out)[4]);

#ifdef __cplusplus
}
#endif
#endif
