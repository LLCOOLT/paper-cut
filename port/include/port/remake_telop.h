#ifndef PORT_REMAKE_TELOP_H
#define PORT_REMAKE_TELOP_H
/* Remake menus and windows: the area name banner (src/event/evt_telop.c telop(): "Petal Meadows" as an area is first
 * entered, and Paper Cut's own place names) as the remake shows its place name: the rolled-paper scroll (the set's "place_wdw") at
 * the remake's place banner's place at the screen's lower right, sliding in and out by its layout's motions,
 * fading by their opacity, the name on its text box. Every place and motion is read at run time from the
 * player's own file. port/src/aurora/remake_telop_aurora.c; the headless build has none (the game's banner).
 * TTYD_REMAKE_GC_TELOP (anything but "0") keeps the game's. */

#ifdef __cplusplus
extern "C" {
#endif

/* one frame of a banner (slot 0 the game's, 1 Paper Cut's: each keeps its own motion) with its name (msg, the game's
 * text) at the game's alpha (-256 to 256: rising as it comes in, falling as it goes); 1 when drawn, with rect (2D
 * units, y up: left, bottom, right, top) where it is, 0 when off (the game's banner then) */
int portRemakeTelopDisp(int slot, const char* msg, int alpha, float rect[4]);

/* The small place sign (port/src/aurora/place_names_aurora.c, "area_banner_every" Small sign) as the remake's
 * (ui/cmn's place sub layout): its picture, the name on its text box, age game frames into its slide in (going 0) or
 * out (1); its top no higher than maxTop (2D units, y up: under the HUD's rows). 1 drawn, 0 when off. */
int portRemakeSignDisp(const char* msg, int going, float age, float maxTop);
/* the sign's picture from the player's files (w x h straight RGBA8, kept), NULL none
 * (port/settings/features/place_names.cpp) */
const unsigned char* portPlaceSignPicture(int* w, int* h);
/* "area_banner_every" as it is now: never picked, the sign with the remake's menus, else off (place_names.cpp) */
int portPlaceSignChoice(void);
/* the sign is on the screen (place_names_aurora.c): the on-screen time steps aside for it */
int portPlaceSignUp(void);

#ifdef __cplusplus
}
#endif

#endif
