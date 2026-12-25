#ifndef PORT_REMAKE_LIMITER_H
#define PORT_REMAKE_LIMITER_H

/* The remake sound's final peak limiter (remake_limiter_pc.c). The remake masters its final mix through a limiter
 * whose workings are the console SDK's, not the game's, so this one is our own: a look-ahead peak limiter, linked
 * across both sides, that keeps the remake mix just under full scale and leaves it untouched below that.
 *
 * portRemakeLimit: frames stereo frames of mix (in the mixer's 16-bit scale, as floats) to out, delayed by the
 * look-ahead while on. Off (the GameCube's own sound), mix goes straight to out, rounded and clamped as before, with
 * no delay. Turning it on or off starts it over. */
void portRemakeLimit(const float* mix, short* out, unsigned frames, int on, int rate);

#endif
