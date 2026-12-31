/* choice_grow_test: the remake's choice window wide enough for its rows and for the cancel row's button mark
 * (port/include/port/choice_grow.h): the mark lay on the last letter of a long cancel answer. */
#include "port/choice_grow.h"
#include <stdio.h>

static int sBad;

/* a window of a 200 text box about x 5, faces 280 wide, the mark's left edge at 100, half the window 160 */
static void check(float textW, float cancelW, int more) {
    const float g = portChoiceGrow(textW, cancelW, 5.0f, 200.0f, 280.0f, 100.0f, 160.0f);
    const float letters = 5.0f + 0.5f * cancelW, mark = 100.0f + g;
    int ok = more ? g > 0.0f : g == 0.0f;
    if (160.0f + g < 299.9f) { /* (short of the frame's edge: everything fits) */
        ok = ok && textW <= 200.0f + 2.0f * g + 0.01f && textW + 24.0f <= 280.0f + 2.0f * g + 0.01f &&
             (cancelW <= 0.0f || letters + 2.99f <= mark);
    } else {
        ok = ok && 160.0f + g <= 300.01f;
    }
    if (!ok) {
        printf("FAILED: rows %.0f wide, the cancel row %.0f: %.1f out, its letters to %.1f, the mark from %.1f\n", textW,
               cancelW, g, letters, mark);
        sBad++;
    }
}

int main(void) {
    check(120.0f, 60.0f, 0);   /* short rows: the remake's own window */
    check(200.0f, 180.0f, 0);  /* the box full, the mark still clear */
    check(200.0f, 200.0f, 1);  /* the box full to the mark */
    check(256.0f, 60.0f, 1);   /* a long row that isn't the cancel row's: as before */
    check(256.0f, 256.0f, 1);  /* the longest is the cancel row's: past the mark too */
    check(240.0f, 240.0f, 1);
    check(500.0f, 500.0f, 1);  /* never past the 4:3 frame */
    check(256.0f, 0.0f, 1);    /* no cancel row */
    printf(sBad ? "choice_grow_test: %d wrong\n" : "choice_grow_test: ok\n", sBad);
    return sBad != 0;
}
