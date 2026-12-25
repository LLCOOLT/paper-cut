#ifndef PORT_PICKER_GUARD_H
#define PORT_PICKER_GUARD_H

/* When a new picker request may show (port/ios/ios_app.m: the disc, file, folder and export pickers share one).
 * Plain C, no UIKit, so tests/port/ios_pick_test.c checks it on any host.
 *
 * - A picker that answered (picked or cancelled) less than PORT_PICKER_REST seconds ago: the tap that closed it
 *   reaching the game as well, or a double tap. Answered as a cancel, nothing said (PORT_PICKER_QUIET).
 * - A picker still on screen: it answers its own; the new request is a tap behind it (PORT_PICKER_QUIET).
 * - A picker asked for less than PORT_PICKER_SHOW_WAIT seconds ago that hasn't answered yet (the system's document
 *   browser is another process and can take seconds to come up), or something presented over the game still
 *   coming or going: the player is told to try again (PORT_PICKER_WAIT, an error), never a silent cancel.
 * - Anything else shows (PORT_PICKER_GO).
 * The show wait ends when the picker answers: 0.7.0 kept it for the full 10 seconds after a picker opened, so a
 * pick, a cancel or a second tap within that time was answered as a silent cancel and the button seemed dead
 * (issue 143). Times are seconds on one clock (CFAbsoluteTime on iOS); 0 is "never". */

#define PORT_PICKER_REST 0.75
#define PORT_PICKER_SHOW_WAIT 10.0

enum { PORT_PICKER_GO = 0, PORT_PICKER_QUIET = 1, PORT_PICKER_WAIT = 2 };

typedef struct PortPickerGuard {
    double openedAt;   /* a picker asked to show, not answered yet (0: none waiting) */
    double answeredAt; /* the last answer (0: none yet) */
} PortPickerGuard;

static inline void portPickerGuardOpened(PortPickerGuard* g, double now) {
    g->openedAt = now;
}

/* picked, cancelled, or given up on (it never showed): the show wait is over */
static inline void portPickerGuardAnswered(PortPickerGuard* g, double now) {
    g->answeredAt = now;
    g->openedAt = 0;
}

/* shown: the last picker is still on screen; moving: a presented controller is coming or going */
static inline int portPickerGuardCheck(const PortPickerGuard* g, double now, int shown, int moving) {
    if (shown) {
        return PORT_PICKER_QUIET;
    }
    if (g->answeredAt > 0 && now >= g->answeredAt && now - g->answeredAt < PORT_PICKER_REST) {
        return PORT_PICKER_QUIET;
    }
    if (g->openedAt > 0 && now >= g->openedAt && now - g->openedAt < PORT_PICKER_SHOW_WAIT) {
        return PORT_PICKER_WAIT;
    }
    return moving ? PORT_PICKER_WAIT : PORT_PICKER_GO;
}

/* the error a PORT_PICKER_WAIT request is answered with (English: portPickerError translates it) */
#define PORT_PICKER_WAIT_TEXT "the last picker is still opening or closing. Try again in a moment."

#endif
