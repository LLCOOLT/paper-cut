#ifndef PORT_REMAKE_REVERB_H
#define PORT_REMAKE_REVERB_H

/* The room effect on the remake's sounds (remake_reverb_pc.c): our own effects, driven by the room's effect preset
   from the player's remake files (its effects on aux buses A and B and their parameters). Each remake sound sends a
   share of itself to each bus (its own, from the remake's data; aux A our share where the data leaves it open); the
   buses come back into the mix. Remake sound effects only: the game's own sounds and the music don't go through it. */

#ifdef __cplusplus
extern "C" {
#endif

/* how much of the remake's sound named sound (its archive name) goes to aux bus 0 (A) or 1 (B) */
float portRemakeReverbSend(const char* sound, int bus);

/* the room the effect is for (game thread; its map name, "" or NULL none: no effect) */
void portRemakeReverbRoom(const char* room);

/* a fight's effect instead (game thread): the remake's battle preset for the theatre's size (Mario's rank, 0..3) */
void portRemakeReverbBattle(int rank);

/* (mixer thread) aux, auxB: frames of interleaved stereo the sounds sent to buses 0 and 1; aux is replaced by both
   buses' returns (auxB is used up). 1: aux holds something to mix (the effect has input or a tail still ringing),
   0: silent */
int portRemakeReverbProcess(float* aux, float* auxB, unsigned frames, int rate);

#ifdef __cplusplus
}
#endif

#endif
