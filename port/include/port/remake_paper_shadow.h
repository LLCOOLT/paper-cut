#ifndef PORT_REMAKE_PAPER_SHADOW_H
#define PORT_REMAKE_PAPER_SHADOW_H
/* What a scene does to somebody's paper-shaped shadow in a remake room (port/settings/features/room_papercast.inc):
 * takes it away for a while, or gives him a light of his own. Look alone: nothing of the game reads it, and with the
 * remake's rooms off nobody does (port/src/common/paper_pc.c). */
#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_PAPER_SHADOW_PLAIN, /* as the room has it */
    PORT_PAPER_SHADOW_NONE,  /* none, and no round one either */
    PORT_PAPER_SHADOW_LIGHT  /* by a light of his own (portPaperShadowSceneLight) */
};

/* a scene's word on one of them: the player ("mario"), his partner ("party") or an NPC by name. It holds until it is
 * taken back (PLAIN), the scene's event is over, or the room is left. event: the event that says it, or NULL */
void portPaperShadowSceneSet(const char* who, int what, const void* event);
void portPaperShadowSceneClear(void);
/* the same for the scenes' scripts, never waits: CALL(evt_port_paper_shadow, STRING(who), PORT_PAPER_SHADOW_*) */
struct EventEntry;
int evt_port_paper_shadow(struct EventEntry* event, int isFirstCall);
/* the character of pose `poseId` (role 1 the player, 2 his partner, 0 anyone else) now: PORT_PAPER_SHADOW_* */
int portPaperShadowScene(int poseId, int role);
/* that light: degrees, 1 when there is one */
int portPaperShadowSceneLight(float* azimuth, float* altitude);

#ifdef __cplusplus
}
#endif
#endif
