#ifndef PORT_SEEN_PAST_H
#define PORT_SEEN_PAST_H
/* Online: the host judges a guest's touch or strike against the enemies where that guest saw them
 * (port/src/common/seen_past_pc.c; docs/STATE_SYNC.md). A guest's character is in the host's game as it was a while ago,
 * and the enemies that guest saw then were older still; the host's own have walked on since. So the host keeps where its
 * enemies were for the last moments, and each seat's touch is judged by them at the moment its guest was drawing.
 *
 * The guest says that moment by the host's clock, beside each place of its character. It is another player's word, so:
 * - never more than PORT_SEEN_MOST_MS back (more is cut there); one ahead of now, or seconds old, isn't believed at all;
 * - how far back moves at most a quarter as fast as time: nobody picks the moment that suits a touch;
 * - an enemy dead or gone is judged as it is now: nothing in the past brings it back;
 * - one that leapt since (a script put it elsewhere), or is further than PORT_SEEN_APART from where it was then, is judged
 *   where it is;
 * - a character nothing was heard of for a while is touched by nobody (portSeenQuiet): what goes on around it here, its
 *   guest never sees.
 * How long the limit must be (tests/port/seen_past_test.c): a good line needs 100 ms, a far direct one 270, one that loses a
 * packet in twenty on the relay 610. Cut short, a touch is judged where nobody had the enemy: at 300 ms on that line half to
 * three quarters of the fights were ones the guest never saw. A longer limit makes no touch older: how long a touch is on its
 * way is the line's doing alone.
 * One history for the room, one PortSeenLag for each seat. Plain C, no game types. */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_SEEN_FOES 64
#define PORT_SEEN_FRAMES 192 /* (over 1400 ms at any frame rate: seen_past_pc.c CLOSE_MS) */
#define PORT_SEEN_MOST_MS 750
#define PORT_SEEN_APART 300.0f /* (a fast one's way in that time) */

typedef struct PortSeenFoe {
    uint32_t id; /* the same for as long as it is the same enemy, never 0 */
    float p[3];
    int alive;
} PortSeenFoe;

typedef struct PortSeenPast {
    uint32_t at[PORT_SEEN_FRAMES];
    uint8_t n[PORT_SEEN_FRAMES];
    PortSeenFoe foe[PORT_SEEN_FRAMES][PORT_SEEN_FOES];
    int frames, head;
    uint32_t room;
} PortSeenPast;

typedef struct PortSeenLag {
    int have;
    float lag;
    uint32_t at, epoch;
} PortSeenLag;

void portSeenPastReset(PortSeenPast* h);
/* each frame in the field: the enemies as they are now. room: anything that changes with the room. With another room, or
   after a while without a frame (a battle, a load), what was before is forgotten */
void portSeenPastRecord(PortSeenPast* h, uint32_t now, uint32_t room, const PortSeenFoe* foe, int n);

/* how far back this seat's touches are judged now (ms). seen: the moment its guest drew the enemies at when its character
   was where the host has it now, 0 not said (then 0). epoch: anything that changes when its guest's words begin anew */
int portSeenLag(PortSeenLag* l, uint32_t now, uint32_t seen, uint32_t epoch);

/* where that enemy was lag ms ago: 1 with out[], 0 judge it where it is */
int portSeenPlace(const PortSeenPast* h, uint32_t now, int lag, const PortSeenFoe* today, float out[3]);

/* silent: how long nothing was heard of this seat's character (ms); still: it stood when last heard of (then its guest
   says so once a second at the least, a walking one twice). 1: too long, no enemy touches it here */
int portSeenQuiet(uint32_t silent, int still);

#ifdef __cplusplus
}
#endif
#endif
