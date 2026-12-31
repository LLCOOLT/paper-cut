/* Plays the animations of Paper Mario's sprites. Every part of a sprite reads its own list of 16-bit commands: show this
 * picture, shift, turn, hold it for so long, start over. */

#define PART_HEAD_BYTES 12
#define PART_LONGEST_HOLD 4095
#define PART_MOST_COMMANDS 1024 /* in one reading, so that a list that never holds can't stop the game */

/* What one reading of the list named. It is put on the part when the reading is over. */
typedef struct PartPose {
    int shifted, turned, sized;
    int shift[3];
    int turn[3];
    int percent[3];
    int axisSized[3];
} PartPose;

/* A number of 12 or 16 bits that can be below zero. */
static int partSigned12(int value) {
    value &= 0xFFF;
    return value >= 0x800 ? value - 0x1000 : value;
}

static int partSigned16(int value) {
    value &= 0xFFFF;
    return value >= 0x8000 ? value - 0x10000 : value;
}

static int partIsInside(const Pm64Sprite* s, uint32_t at, uint32_t bytes) {
    return at <= s->size && s->size - at >= bytes;
}

static int partWord(const Pm64Sprite* s, const Pm64Part* part, int index) {
    return be16(s->data + part->commandsAt + (size_t)index * 2);
}

/* Is there a word at this place of the list? */
static int partHasWord(const Pm64Part* part, int index) {
    return index >= 0 && index < part->commandCount;
}

/* The size named along one axis; full size where none was. */
static float partSizeOf(const PartPose* pose, int axis) {
    return pose->axisSized[axis] ? (float)pose->percent[axis] / 100.0f : 1.0f;
}

/* Puts on the part what the reading named. A new hold also puts everything else back to rest. */
static void partTakePose(Pm64Part* part, const PartPose* pose, int newHold) {
    /* what wasn't named is 0 in the pose, or full size: at rest */
    if (pose->shifted || newHold) {
        part->shiftX = (float)pose->shift[0];
        part->shiftY = (float)pose->shift[1];
        part->shiftZ = (float)pose->shift[2];
    }
    if (pose->turned || newHold) {
        part->rx = (float)pose->turn[0];
        part->ry = (float)pose->turn[1];
        part->rz = (float)pose->turn[2];
    }
    if (pose->sized || newHold) {
        part->sx = partSizeOf(pose, 0);
        part->sy = partSizeOf(pose, 1);
        part->sz = partSizeOf(pose, 2);
    }
}

/* Reads commands until one holds the picture. Returns 1 if one did, 0 if the reading ended in another way. */
static int partReadCommands(const Pm64Sprite* s, Pm64Part* part, PartPose* pose) {
    int lastJump = -1;
    int left, i;

    for (left = PART_MOST_COMMANDS; left > 0; left--) {
        const int at = part->pc;
        int word, v;

        if (!partHasWord(part, at)) {
            part->pc = 0; /* past the end: from the top on the next step */
            return 0;
        }
        word = partWord(s, part, at);
        v = word & 0xFFF;
        part->pc = at + 1;

        switch (word >> 12) {
        case 0x0: /* hold */
            part->wait = (float)(v != 0 ? v : PART_LONGEST_HOLD);
            return 1;
        case 0x1: /* picture, in its own colours */
            part->raster = v != 0xFFF ? v : -1;
            part->palette = -1;
            break;
        case 0x2: /* go on elsewhere */
            part->pc = partSigned12(v);
            if (part->pc >= 0 && part->pc == lastJump) {
                part->pc = 0; /* round and round without a hold */
                part->wait = 1.0f;
                return 0;
            }
            lastJump = part->pc;
            break;
        case 0x3: /* shift */
            if ((v & 0xF) <= 1 && partHasWord(part, at + 3)) {
                for (i = 0; i < 3; i++) {
                    pose->shift[i] = partSigned16(partWord(s, part, at + 1 + i));
                }
                pose->shifted = 1;
                part->pc = at + 4;
            }
            break;
        case 0x4: /* turn */
            if (partHasWord(part, at + 2)) {
                pose->turn[0] = partSigned12(v);
                pose->turn[1] = partSigned16(partWord(s, part, at + 1));
                pose->turn[2] = partSigned16(partWord(s, part, at + 2));
                pose->turned = 1;
                part->pc = at + 3;
            } else {
                part->pc = part->commandCount;
            }
            break;
        case 0x5: /* size: all three ways, or along one axis */
            if (partHasWord(part, at + 1)) {
                const int percent = partWord(s, part, at + 1);
                const int way = v & 0xF;

                for (i = 0; i < 3; i++) {
                    if (way == 0 || way == i + 1) {
                        pose->percent[i] = percent; /* in place of what was named before */
                        pose->axisSized[i] = 1;
                    }
                }
                pose->sized = 1;
                part->pc = at + 2;
            }
            break;
        case 0x6: /* other colours */
            part->palette = v != 0xFFF ? v : -1;
            break;
        case 0x7: /* repeat */
            if (part->repeatsLeft == 0) {
                part->repeatsLeft = partHasWord(part, at + 1) ? partWord(s, part, at + 1) : 0;
                part->pc = partSigned12(v);
            } else {
                part->repeatsLeft--;
                part->pc = part->repeatsLeft == 0 ? at + 2 : partSigned12(v);
            }
            break;
        case 0x8: /* hang on another part; the other kinds were for the original game */
            if ((v >> 8) == 1) {
                part->parent = v & 0xFF;
            }
            break;
        default: /* not a command */
            part->pc = 0;
            part->wait = 1.0f;
            return 0;
        }
    }
    return 0;
}

/* Lets the part's hold run down, and shows what comes next once it is over. */
static void partStep(const Pm64Sprite* s, Pm64Part* part, float frames) {
    PartPose pose = {0};
    int newHold;

    part->wait -= frames;
    if (part->wait > 0.0f) {
        return;
    }
    part->wait = 0.0f;
    newHold = partReadCommands(s, part, &pose);
    partTakePose(part, &pose, newHold);
}

/* Finds the part's commands and its resting place. A damaged part stays without commands and shows nothing. */
static void partSetUp(const Pm64Sprite* s, Pm64Part* part, uint32_t headAt) {
    const uint8_t* head;
    uint32_t commandsAt, bytes;

    part->raster = -1;
    part->palette = -1;
    part->parent = -1;
    part->sx = part->sy = part->sz = 1.0f;
    if (!partIsInside(s, headAt, PART_HEAD_BYTES)) {
        return;
    }
    head = s->data + headAt;
    commandsAt = be32(head);
    bytes = be16(head + 4);
    if (!partIsInside(s, commandsAt, bytes)) {
        return;
    }
    part->commandsAt = commandsAt;
    part->commandCount = (int)(bytes / 2);
    part->restX = (float)partSigned16(be16(head + 6));
    part->restY = (float)partSigned16(be16(head + 8));
    part->restZ = (float)partSigned16(be16(head + 10));
}

/* On by that many 60ths of a second; 0 only shows what is due. */
void portPm64AnimStep(Pm64Anim* a, float frames) {
    int i;

    if (a->sprite == NULL) {
        return;
    }
    if (!(frames > 0.0f)) {
        frames = 0.0f; /* time doesn't run backwards; this also catches a step that is no number */
    }
    for (i = 0; i < a->count; i++) {
        partStep(a->sprite, &a->part[i], frames);
    }
    /* In the list's order: a part that hangs on a later one trails it by a step, as a ghost's body trails its head. */
    for (i = 0; i < a->count; i++) {
        Pm64Part* part = &a->part[i];

        part->movedX = part->shiftX;
        part->movedY = part->shiftY;
        part->movedZ = part->shiftZ;
        if (part->parent >= 0 && part->parent < a->count) {
            const Pm64Part* parent = &a->part[part->parent]; /* one that hangs on itself counts its own shift twice */

            part->movedX += parent->movedX;
            part->movedY += parent->movedY;
            part->movedZ += parent->movedZ;
        }
        part->x = part->movedX + part->restX;
        part->y = part->movedY + part->restY;
        part->z = part->movedZ + part->restZ;
    }
}

/* Starts an animation from its first picture. One that isn't there has no parts. */
void portPm64AnimStart(Pm64Anim* a, const Pm64Sprite* s, int anim) {
    uint32_t heads[PM64_MAX_PARTS];
    int i;

    memset(a, 0, sizeof(*a));
    a->sprite = s;
    a->anim = anim;
    if (s == NULL || s->data == NULL || anim < 0 || anim >= s->animCount || anim >= (int)(sizeof(s->anim) / sizeof(s->anim[0]))) {
        return;
    }
    a->count = readList(s, s->anim[anim], heads, PM64_MAX_PARTS);
    for (i = 0; i < a->count; i++) {
        partSetUp(s, &a->part[i], heads[i]);
    }
    portPm64AnimStep(a, 0.0f);
}

#undef PART_HEAD_BYTES
#undef PART_LONGEST_HOLD
#undef PART_MOST_COMMANDS
