#ifndef PORT_NET_SMOOTH_H
#define PORT_NET_SMOOTH_H
/* How far behind its own game another player's character is drawn online (port/src/common/net_smooth_pc.c;
 * docs/STATE_SYNC.md "How late the others are drawn"): as little as the link allows, by what it lately did.
 *
 * Each place that comes says how late it could be drawn at the soonest (portNetSmoothAdd's late: this game's clock
 * as it came less its own game's clock, plus the wait it left behind it): the smallest is the way there itself, the
 * rest is what the batches, the jitter and a held-up stream add. The character is drawn as late as nearly all of the
 * last 64 places needed (one in twenty may come later: a lost packet's now and then doesn't hold back all the others;
 * the character is carried on along its way meanwhile and eased onto the word that comes). On a steady
 * link that is a frame or two past the way there itself; on a jittery one as much as it jitters.
 *
 * It rises fast (the character walks at three quarters of its pace for a moment) and falls gently (a twentieth
 * faster), never at once: nothing jumps. The two games' clocks are never compared: only one clock's differences to
 * the other are used, over the last seconds, so clocks that drift apart cost nothing either. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_NET_SMOOTH_EVENTS 64 /* (two seconds of a moving player's; one of a direct line's) */

typedef struct PortNetSmooth {
    struct {
        uint32_t at;  /* this game's clock (ms) */
        int32_t late; /* the latest of what came then */
    } ev[PORT_NET_SMOOTH_EVENTS];
    int n, head;
    int32_t goal, low; /* what nearly all needed; the least any did */
    double cur;        /* where it is drawn now: this far behind (the clocks' difference in it) */
    uint32_t curAt;
    int started;
    int calm;     /* portNetSmoothCalm */
    float usual;  /* this game's frame (ms), lately; 0 not known */
} PortNetSmooth;

/* everything forgotten (another session, another clock) */
void portNetSmoothReset(PortNetSmooth* s);
/* on (the part PORT_ONL_NPC): a long frame of this game's own isn't the line's doing. What waited for it doesn't make
   the others drawn later, and nobody is held against a place that was never on the screen (portNetSmoothHeldAt). Said
   each frame, before the step; off after a Reset and until said, as before 0.7.1.
   Measured (tests/port/net_smooth_test.c): with a rule for the longer time as well (one in fifty of the last 256) a few
   hitches a minute drew the others 40 ms later for seconds; later never paid for the corrections it saved */
void portNetSmoothCalm(PortNetSmooth* s, int on);
/* this game's frame before now was far longer than its usual ones (a hitch) */
int portNetSmoothHitch(const PortNetSmooth* s, uint32_t now);
/* the moment (this game's clock) a new word is held against, for what is eased out: now, or after a hitch the last
   frame on the screen (carried on over the hitch, they'd be eased back from where nobody saw them) */
uint32_t portNetSmoothHeldAt(const PortNetSmooth* s, uint32_t now);
/* something came at now that could be drawn late ms (now - its game's clock) behind at the soonest */
void portNetSmoothAdd(PortNetSmooth* s, uint32_t now, int32_t late);
/* how far behind it should be drawn (the most cap ms past the way there itself) */
int32_t portNetSmoothWanted(const PortNetSmooth* s, int cap);
/* a frame: eased towards that; how far behind to draw now. unseen: at once (nobody would see it: the character stands
   still then and now) */
int32_t portNetSmoothStep(PortNetSmooth* s, uint32_t now, int cap, int unseen);
/* ... as the last step left it */
int32_t portNetSmoothNow(const PortNetSmooth* s);
/* for the reports: how far past the soonest it draws, and the jitter it measured (ms); 0 with nothing yet */
int portNetSmoothBehindMs(const PortNetSmooth* s);
int portNetSmoothJitterMs(const PortNetSmooth* s);

/* A character past its newest place is carried on along the line from an earlier place to it: from which one. ms: its
   places' clocks as its own game made them, the newest first; the answer is an index, 0 none (it stands at the newest).
   The one rule of both ends: a game sends nothing while the others, carrying its player on by this, have it right
   (statesync_pc.c drFits, statesync_coop_pc.inc coopOwnSend), so an end with a rule of its own draws every turn wrong.
   The nearest one whose step is a frame's or more for each place since: by the relay the two that go at a turn, a frame
   apart, are the new way, and one before them is the old way. A game that stood still and catches up makes places 2 ms
   apart, a frame's step in 2 ms being a speed nobody has: those are passed over, to the one from before it stood.
   tests/port/net_carry_check.py holds it against the last two alone and against 40 ms back */
#define PORT_NET_CARRY_LEAST_MS 12u
#define PORT_NET_CARRY_BACK 16 /* no further back than this many places, the newest one of them */
int portNetCarryFrom(const uint32_t* ms, int n);
/* ... and how far along: *t (0 at the place from, 1 at the newest) for the moment at, all their clock; 0 not past the
   newest, or nothing to carry by. most: carried on so long, ms. Two frames next to each other count as a frame apart
   whatever their clocks say (12 to 25 ms): a game steps so much a frame, not so much a ms */
int portNetCarryTo(uint32_t from, uint32_t newest, long long at, int most, float* t);

/* a correction eased out: the place drawn a moment ago less the one a new word gives (x, y, z), going to nothing
   over about a tenth of a second */
typedef struct PortNetEase {
    float d[3];
    uint32_t at;
} PortNetEase;
void portNetEaseAdd(PortNetEase* e, uint32_t now, float dx, float dy, float dz);
void portNetEaseAt(const PortNetEase* e, uint32_t now, float* x, float* y, float* z);

#ifdef __cplusplus
}
#endif
#endif
