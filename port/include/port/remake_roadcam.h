#ifndef PORT_REMAKE_ROADCAM_H
#define PORT_REMAKE_ROADCAM_H
/* Remake cameras: in a room drawn as the Switch remake's (port/remake_3d.h, Remake maps), the field camera follows
 * the remake's own camera road (map/field/<room>.cam.zst, read by port/remake_cam.h; remake_cam_follow_pc.c),
 * instead of the GameCube's road (src/cam_road.c). The GameCube road still runs underneath
 * every frame, so everything that reads its state (cam_shift, gor_02's curve check, the door code's camRoadReset)
 * behaves as before: only the eye, look-at point and field of view it hands the camera driver change. Cutscene
 * cameras the scripts set themselves keep the game's, except where the remake films the same moment with its own
 * shot (remake_camshots_pc.c).
 *
 * On in every room drawn as the remake's ("Yes on by default"); $TTYD_REMAKE_CAM=0 turns it off
 * (the GameCube cameras with the remake room, for A/B). The GameCube look never uses it. */
#ifdef __cplusplus
extern "C" {
#endif

struct CameraParams;

/* src/cam_road.c camRoadMain, after the GameCube road ran for target (a, b, c), floor probe (d, e, f) (world units)
 * and sideways shift g: 1 when *out was replaced by the remake road's camera (world units, as camRoadMain's) */
int portRemakeRoadMain(struct CameraParams* out, float a, float b, float c, float d, float e, float f, float g);
/* camRoadReset: the next portRemakeRoadMain clears the blends, keeping the curve it was on (and its floor) */
void portRemakeRoadReset(void);
/* camRoadSetup: the next portRemakeRoadMain starts afresh (nothing kept; the curve picked from the probe) */
void portRemakeRoadSetup(void);
/* camRoadGetCurrentShiftXRate: 1 and *rate when the remake road is in charge */
int portRemakeRoadShiftXRate(float* rate);
/* cam_shift.c: the same limit for the lead's own goal and its way back when it is past it (0 with
 * $TTYD_REMAKE_CAM_LEAD=0, or when the remake road isn't in charge: the GameCube's) */
int portRemakeRoadLeadLimit(float* limit);
/* party_cloud.c, each frame Mario's Flurrie blows: side 1 she faces the picture's right, -1 its left. 1: the remake road
 * is in charge and leads the view that way itself (the GameCube's own 70 units stay off); a frame with no call means
 * she stopped, whatever ended it. */
int portRemakeRoadGust(int side);
/* mot_plane.c: 1 when the remake road is in charge, which has no lead of its own in flight (the GameCube's 70 units
 * ahead and down stay off; six rooms have a curve for it instead) */
int portRemakeRoadPlane(void);
/* the remake road's last eye and look-at in this room (GameCube units): 1, or 0 none yet */
int portRemakeRoadLast(float pos[3], float at[3]);
/* the eye the remake itself frames this view from (GameCube units), when the road is in charge and the frame is
 * narrower than 16:9 (the eye was moved back from it to show the remake's 16:9 width): 1, else 0 (the eye shown is the
 * remake's). The set's distance fog is measured from it, as the remake's (jon_06's black fog, 45..75 remake units,
 * measured from the moved eye, about 18 remake units further back on 4:3, swallowed Bonetail's whole floor) */
int portRemakeRoadFogEye(float eye[3]);
/* camdrv.c: the share of the height left that the camera closes this frame, from the GameCube's own (gc); gc itself when
 * the remake road isn't in charge */
float portRemakeRoadHeightRate(float gc);
/* a lead past its limit goes back (cam_shift.c's remakeLead, Flurrie's gust): the share of the way a frame, and how
 * far beyond the limit it aims so that it gets there. The GameCube's own release and aim (mot and party code's 0.03 and
 * mario_cam.c's 1) */
#define PORT_LEAD_BACK 0.03f
#define PORT_LEAD_PAST 1.0f
/* on unless $TTYD_REMAKE_CAM=0 */
int portRemakeRoadOn(void);
/* CALL(portEvtRoadCurve, PORT_ROAD_x, on): a room's own script (the rels, in TARGET_PC lines) at the moment the remake
 * switches one of that room's event curves; takes no time in the script, and nothing where the remake road isn't used */
enum {
    PORT_ROAD_EGG = 0, /* tou_01: the runaway egg */
    PORT_ROAD_SPY,     /* tou_12: the listener at the door */
    PORT_ROAD_EVENTS
};
struct EventEntry;
int portEvtRoadCurve(struct EventEntry* event, int isFirstCall);

/* Cutscene shots (remake_camshots_pc.c): the room the remake road just loaded (reads the remake's camera calls of
 * a room the key table names, at room load on the game thread, or at its first shot while the prep thread is still
 * reading); evt_cam.c's evt_cam3d_evt_set: pos/at (world
 * units) replaced by the remake's shot for the same moment, 1 when replaced */
void portRemakeShotsRoom(const char* map);
int portRemakeShotMap(float pos[3], float at[3]);
/* camdrv.c's cam3dMain, first thing each frame: the room's remake shots read as soon as the scripts are free (one try a
 * frame, none once they are read, never a wait), and a shot that came before that put right within half a second */
struct CameraEntry;
void portRemakeShotsFrame(struct CameraEntry* cam);
/* camdrv.c's cam3dMain, a move of the field camera under way: the road or the view a shot began from (oEye, oAt) with
 * share t, the shot stored in the camera (sEye, sAt) with the rest. The eye runs along an arc, as the remake's: look-at,
 * turn and distance each go their own way (remake_cam_arc.h). 1 and eye, at; 0: the game's straight lines (always when an
 * end isn't the remake's own: its rooms are clear for the remake's arcs only). The time and curve stay the script's.
 * $TTYD_REMAKE_CAM_ARC=0: straight lines always; =2: arcs whatever the ends */
int portRemakeShotArc(const float oEye[3], const float oAt[3], const float sEye[3], const float sAt[3], float t,
                      float eye[3], float at[3]);
/* remake_cam_follow_pc.c: a cutscene shot (GameCube units) framed for the remake's 16:9, on a frame narrower than
 * 16:9, moved back as the road's eye is (the 4:3 fit: the frame as wide at the look-at; a tester saw the remake rooms'
 * edges cut off at 4:3), its remake eye kept for the fog (portRemakeRoadFogEye). road: the road's last view, fitted
 * already (its fog eye noted). 1 when moved */
int portRemakeShotFit(float pos[3], float at[3], int road);
/* evt_msg.c: a script printed message key (evt_msg_print, _add, _insert, _add_insert, _party's own key, _select; not
 * MSG_PRINT_DIRECT text), the last one before a shot: a key row with an afterMsg answers only after that line (the
 * same literal shot used in several moments the remake films differently) */
void portRemakeShotMsg(const char* key);
/* a room whose remake road is only its placeholder curve, with $TTYD_REMAKE_CAM_RSERVE=0 (else it follows that
 * curve like any road): the old stand-in, the
 * resting view is the room's own fixed event shot (an event camera with points the reader folds, not relative to a
 * character) whose look-at lies nearest tgt (remake units); eye/at in remake units. 1 found, 0 none readable (the
 * GameCube road stays), -1 not now (the reader busy or still reading: ask again next frame) */
int portRemakeShotRest(const float tgt[3], float eye[3], float at[3]);
/* the room-script reader for the camera code, through its one prep thread (port/remake_script_prep.h; started here
 * if nothing started it yet): 1 when the rows are read and the script lock is taken (the caller reads the rows,
 * then portRemakeScriptUnlock), 0 not now (still reading, a restart, the reader busy: the GameCube's this frame).
 * Never blocks. */
int portRemakeCamScriptTake(void);
/* cheap, any time on the game thread: 1 when the 3D camera shown this frame is the remake's (the road branch with the
 * remake road in charge this frame, or a script shot whose evt_cam3d_evt_set took the remake's answer), 0 when it is
 * the GameCube's (any other script camera, the GameCube road, other camera modes) */
int portRemakeShotActive(void);
/* the remake road was in charge in camRoadMain's last frame */
int portRemakeRoadActive(void);
struct CameraEntry;
/* camdrv.c's cam3dMain, first thing: the near plane the room's camera file names (where it is farther out than the
 * game's), while the road or one of the remake's shots has the field camera, else the camera's own back. The far plane
 * stays the game's: remake_3d.cpp pushes a room's backdrop covers far out and counts on it. $TTYD_REMAKE_CAM_DEPTH=0:
 * the game's near too */
void portRemakeRoadDepth(struct CameraEntry* cam);
/* (tests: the parity dump) the road's pose now: the top layer's curve, the blended distance (remake units),
 * elevation and look-at turn (degrees), the road file's field of view, near and far. 0 when not in charge */
int portRemakeRoadPose(char* curve, int n, float* dist, float* elev, float* turn, float* fov, float* nearZ,
                       float* farZ);

#ifdef __cplusplus
}
#endif
#endif
