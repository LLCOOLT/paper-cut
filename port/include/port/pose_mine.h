#ifndef PORT_POSE_MINE_H
#define PORT_POSE_MINE_H

/* A pose taken with animPoseEntry and kept in a variable the save states don't hold: a room change, a battle's end or a
 * state put back gives its slot to someone else (drawn, stepped or let go in its place), or to nobody (its model is gone:
 * a crash). So it is marked as it is taken, and asked after before each use, its release too; no longer its taker's, the
 * variable is emptied and nothing let go. The mark has the model it was taken for in it as well: a state made as the same
 * variable held another. (The name it was asked for by, not the one inside the file: a mod's may have another there, and
 * its pose was nobody's then, taken anew each frame with a file's place each time, until no model had one.)
 *
 *   sPose = animPoseEntry(model, 0);
 *   portPoseTake(sPose, MAGIC, model);
 *   ...
 *   if (!portPoseMine(sPose, MAGIC, model)) { sPose = -1; }
 *
 * animPoseEntry clears the mark (src/driver/animdrv.c). tools/port/state_carry_lint.py finds a pose kept without. */
#include "driver/animdrv.h"
#include <string.h>

/* (never 0, an unmarked pose's) */
static inline u32 portPoseMark(u32 mark, const char* model) {
    for (; *model != '\0'; model++) {
        mark = (mark ^ (u8)*model) * 16777619u;
    }
    return mark != 0 ? mark : 1;
}

static inline void portPoseTake(s32 id, u32 mark, const char* model) {
    if (id >= 0) {
        const u32 own = portPoseMark(mark, model);
        memcpy(animPoseGetAnimPosePtr(id)->pad_16C, &own, sizeof(own));
    }
}

static inline int portPoseMine(s32 id, u32 mark, const char* model) {
    const AnimationPose* p;
    u32 has;
    if (id < 0 || model == NULL) {
        return 0;
    }
    p = animPoseGetAnimPosePtr(id);
    memcpy(&has, p->pad_16C, sizeof(has));
    return (p->flags & ANIM_POSE_FLAG_USED) && has == portPoseMark(mark, model);
}

#endif
