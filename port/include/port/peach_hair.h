#ifndef PORT_PEACH_HAIR_H
#define PORT_PEACH_HAIR_H

/* Peach's ponytail (GitHub issue #146; port/src/common/peach_hair_pc.c): the Wardrobe's "Hairstyle" row,
 * Original or Ponytail. The game ties Peach's hair up only after her shower in the X-Naut Fortress (aji_15:
 * evt_peach_set_condition 1, the P_*_2 poses of c_peach and c_peach_r). Ponytail gives her that hairstyle
 * wherever she appears (her interludes, Play as Peach, the field and battle, an NPC Peach in a scene), from her own
 * model's data only:
 *
 *  - her stand, idle, walk and run (and from behind her talk too) are the game's own after-shower animations
 *    (P_Z_2, P_S_2, P_W_2, P_R_2; P_*_2R), the ponytail swinging as the game animates it, of the same lengths;
 *    they keep their face as the game has it (her smile and the shower's blush, the first key's texture
 *    changes), so she looks as in the after-shower scene (aji_15);
 *  - every other animation of hers (talking, her moods, the scenes' poses, Play as Peach's own) shows the model's
 *    ponytail parts and hides her long hair as the after-shower set does (P_Z_2's first key): the ponytail rides
 *    on her head as it moves, without a swing of its own (the game animates it only in those five). Animations that
 *    set those parts themselves (invisible Peach, the after-shower set the game asks for) are left as they are.
 *
 * With the remake look's models: her tied-up clips by the same names, and in her other clips the parts her tied-up
 * stand shows (portPeachHairPoseOn; port/settings/hd/remake_3d_chardraw.inc ponytailPose).
 * Only how she looks: nothing the game reads changes. The setting "peach_ponytail" (0 Original, 1 Ponytail). */

#ifdef __cplusplus
extern "C" {
#endif

int portPeachPonytailOn(void);
void portPeachPonytailSet(int on);
/* Online (docs/ONLINE_COLOURS.md): the hairstyle travels in the Wardrobe look's message (cosmetics.cpp, an entry an
 * older game skips). Playing together, Peach wears the hairstyle of the player who plays her; another player's own
 * Peach (their ghost, statesync_ghost_pc.c) wears theirs: the poses stepped between Begin and End are that
 * player's. portCosmeticsPonytailOf: player's (1 Ponytail), 0 when not heard or other players' looks aren't shown. */
int portCosmeticsPonytailOf(int player);
void portPeachHairPlayerBegin(int player);
void portPeachHairPlayerEnd(void);

/* (src/driver/animdrv.c) animPoseSetAnim: the name to play on a pose of c_peach / c_peach_r (and Play as Peach's
 * c_peach_pc / c_peach_r_pc): with Ponytail on, her plain stand, idle, walk and run as the after-shower ones */
const char* portPeachHairAlias(void* pose, const void* file, const char* name);
/* (src/driver/animdrv.c) the end of animPoseMain: the ponytail on the pose just stepped; switches a pose between
 * her plain and after-shower animations when the setting changed under it */
void portPeachHairPose(int poseId, void* pose, const void* file);
/* (the remake look) does pose poseId, a Peach's, wear the ponytail as it was last stepped (-1, a draw of no pose:
 * the hairstyle of the player who plays her) */
int portPeachHairPoseOn(int poseId);

#ifdef __cplusplus
}
#endif

#endif
