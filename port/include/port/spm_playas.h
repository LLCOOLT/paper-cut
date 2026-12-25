#ifndef PORT_SPM_PLAYAS_H
#define PORT_SPM_PLAYAS_H

/* Play as from Super Paper Mario's sprites (port/src/common/spm_playas_pc.c, docs/PLAY_AS.md "With Super Paper
 * Mario linked", tools/port/spm_playas.py): with the player's own Super Paper Mario linked (port/spm.h) and
 * "spm_playas" on (Settings: "Super Paper Mario sprites", inside Play as's panel; off by default), Luigi, Peach
 * and Bowser are drawn from that game's models of them (a/p_luigi, a/p_peach, a/p_kuppa), read from the disc
 * where it is at link time. Each of Mario's animations the map has is made on that model by its recipe
 * (port/assets/luigi/art/recipes/spm_<pick>.anim), named as Mario's (battle ones "<name>@b", as the packs'),
 * with his length and loop; luigi_pc.c's stand-in plays it in place of the pick's TTYD one. What the map lacks
 * stays the pick's TTYD animation (today's). Nothing is written anywhere: the model lives in memory for the run.
 * Without the link, with the switch off, a character pack, a costume or the pick's Wardrobe colours, nothing
 * changes (SPM's model has none of those). Draw only: Mario's pose runs underneath as always. */

#ifdef __cplusplus
extern "C" {
#endif

/* the SPM model the pick chr (PORT_PLAY_AS_LUIGI .. BOWSER) is drawn with now (its file's name, made on first
 * ask), NULL: none (the pick's TTYD model as before) */
const char* portSpmPlayAsModel(int chr);
/* the name that model's file has whether it's drawn now or not (a stand-in pose's check: luigi_pc.c), NULL none */
const char* portSpmPlayAsFile(int chr);
/* its size beside the pick's TTYD model's (their standing heights): the stand-in's scale is multiplied by it */
float portSpmPlayAsScale(int chr);
/* An animation of ours for a moment Mario has none of his own for (battle: burned), in place of mario (his
 * animation now) at where (luigi.h's PORT_LUIGI_*), NULL none */
const char* portSpmPlayAsMoment(int where, const char* mario);
/* each field frame (luigi_pc.c): the notice once the sprites are ready ("Luigi moves as in Super Paper Mario") */
void portSpmPlayAsFrame(void);

#ifdef __cplusplus
}
#endif

#endif
