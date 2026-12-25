/* A shared battle's pace: the rules (port/include/port/battle_pace.h). */
#include "port/battle_pace.h"

int portBattlePace(PortBattlePace* s, const PortBattlePaceIn* in) {
    if (in->behind <= 0 && !in->over) {
        s->fast = s->back = 0;
    } else if (in->behind >= PORT_PACE_BEHIND || in->over) {
        s->fast = 1;
        s->back |= (in->back && in->behind >= PORT_PACE_BEHIND) || in->behind >= PORT_PACE_FAR;
    }
    if (s->fast && s->back && !in->own) {
        s->shade += s->shade < PORT_PACE_CLOSING;
    } else {
        s->shade -= s->shade > 0;
    }
    if (!s->fast || in->own) {
        return 1; /* (a turn or a choice of its own is never hurried) */
    }
    return s->back && s->shade >= PORT_PACE_CLOSING ? PORT_PACE_HIDDEN : PORT_PACE_IN_VIEW;
}

int portBattleMiss(const PortMissIn* in) {
    if (in->passedAt != 0 && in->now - in->passedAt > PORT_MISS_LATE_MS + in->slack) {
        return PORT_MISS_PASSED;
    }
    if (in->part) {
        return in->now - in->since > PORT_MISS_LIMIT_MS ? PORT_MISS_DUE : PORT_MISS_NO;
    }
    if (in->now - in->heard > PORT_MISS_SILENT_MS + in->slack) {
        return PORT_MISS_SILENT;
    }
    return in->duo && in->now - in->since > PORT_MISS_STALL_MS ? PORT_MISS_DUE : PORT_MISS_NO;
}
