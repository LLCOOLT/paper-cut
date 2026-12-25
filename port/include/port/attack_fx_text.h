#ifndef PORT_ATTACK_FX_TEXT_H
#define PORT_ATTACK_FX_TEXT_H

/* The game's own Attack FX R, Y, B, G and P say which sound each plays, wherever their description shows (the Badges
 * page, the shops, the badge log, a pick-up): port/src/aurora/attack_fx_text_aurora.c. The game's text in
 * Console-accurate mode; a mod's text for the tag wins. */

#ifdef __cplusplus
extern "C" {
#endif

/* msgSearch (msgdrv.c, Aurora): tag's text in the game's encoding, or NULL when tag isn't one of theirs */
const char* portAttackFxTextMsg(const char* tag);

#ifdef __cplusplus
}
#endif

#endif
