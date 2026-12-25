#ifndef PORT_HUD_KEYS_H
#define PORT_HUD_KEYS_H

/* Two more button hints beside the D-pad's (statuswindow.c, the field's bar): the partner wheel's button ("Partners",
 * two partners to choose from) and the Partner hint's ("Hint", with that key on and somebody to say it: a partner, or
 * Mario while he is alone). With the remake's status bar only; the GameCube's look keeps its own four. They come and
 * go with the bar. Left out: a button that isn't bound, both while the touch controls show (theirs are on screen),
 * both while Mario isn't free (a scene, a shop). Drawing only.
 *
 * left: the D-pad's hints' right side; slide: how far the bar is from open; rows' heights are the linked copy's own
 * (its status bar's layout), or ours without them. 1 when drawn, with the right end and top. Its test switch:
 * $TTYD_REMAKE_HUD_KEYS=0. */
int portHudKeysDraw(float left, float slide, float* right, float* top);

#endif
