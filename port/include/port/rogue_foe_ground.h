#pragma once
/* Roguelike's chapter areas (rogue_chapters_aurora.c): a field enemy that glides over the floor (an Ember) keeps to
 * the ground it was put on. The game's own rooms give each a place with floor all round; a run's line across may be
 * a bridge, and the game's glide takes whatever floor is up to 500 below (the water under the Palace of Shadow's). */
struct NpcEntry;
#ifdef __cplusplus
extern "C" {
#endif
/* a glide's next point (y: already hover above its floor): where that is a drop, the farthest point on the way that
 * isn't, or a step back to the enemy's own place; any other NPC's is left as it is */
void portRogueFoeGround(struct NpcEntry* npc, float* x, float* y, float* z, float hover);
#ifdef __cplusplus
}
#endif
