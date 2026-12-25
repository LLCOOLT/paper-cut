/* The added partners asleep (port/src/common/sleep_anims_pc.c): the Paper Mario 64 partners, Luigi's partners, the
 * Super Paper Mario Pixls and Kersti sleep where the Thousand-Year Door's partners do: in the field once Mario sleeps
 * deeply (mot_stay.c's marioChkDeepSleep: the partner's sleep pose, partyChgStayPose's pose 6) or a scene puts the
 * partner to sleep (evt_party_sleep_on, a scene's N_1), and in battle under the Sleep status (its pose 1, the
 * game's sleep marks over it). Each plays its own sleep animation (pm64_partner_pc.c, luigi_*_pc.c, the Pixls'
 * pixl_*_pc.c and spm_pixls_pc.c, ss_kersti_pc.c); here what they share. */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Mario sleeps deeply (marioChkDeepSleep): the ones beside him (a following Pixl, Kersti) fall asleep with him, as
   the partner does */
int portSleepMarioDeep(void);

/* "[sleep] <name> asleep (field|battle): <what plays>", once a run for each name and place (the tests read it) */
void portSleepSaid(const char* name, int battle, const char* what);

/* a pose name is a sleep pose: its kind letter (after the model's prefix) N ("PKR_N_1", "N_1") */
int portSleepPoseName(const char* anim);

/* each frame (system.c): Luigi's partners asleep, the partner's battle unit asleep: what each plays, for the log */
void portSleepAnimsFrame(void);

/* Shut eyes (port/src/common/sleep_faces_pc.c) for the sleepers whose art has none: while one sleeps, the draw
 * of the texture its eyes are painted on takes a copy made once from that texture's own texels: the eyes painted
 * over from the colours around them and a lid's line drawn in their place (Jerry's and Hayzee's faces, Bombette's
 * eye cards in the TTYD look), or (Kersti) the arcs of her glad face turned over into a sleeper's. Our numbers
 * only; nothing of the disc's is kept but in memory. */
enum {
    PORT_SLEEP_FACE_NONE,
    PORT_SLEEP_FACE_JERRY,    /* c_lp_bom's body (88x96): his white eyes */
    PORT_SLEEP_FACE_HAYZEE,   /* c_lp_pansy's face (104x120): her dark eyes */
    PORT_SLEEP_FACE_BOMBETTE, /* c_pinky's eye cards (24x32): each eye alone on its card */
    PORT_SLEEP_FACE_KERSTI,   /* p_lucie02's eye sheet (256x256): her glad face's arcs */
};
/* pose (an AnimationPose) sleeps with that face this frame (armed again each frame it does) */
void portSleepFaceArm(const void* pose, int face);
/* a frame passed (portSleepAnimsFrame): an arm lasts this frame and the next */
void portSleepFacesTick(void);
/* the Paper Mario 64 partner p sleeps in the TTYD look this frame; its stand-in's face (pm64_models_pc.c asks) */
void portSleepArmPm64(int p);
int portSleepPm64Face(int p);
/* animdrv's shape draw (by way of portPm64ShapeTex): the texture loaded in its place if pose sleeps with a face
 * (face, or < 0: as armed) and this is the texture its eyes are on; 1 if it was */
int portSleepShapeTex(const void* pose, int face, int texCount, const void* boxTex);

#ifdef __cplusplus
}
#endif
