/* A playing animation of a Paper Mario sprite: up to sixteen flat parts, each moved by its own list of commands.
 * Included by port/pm64.h, behind the declaration of Pm64Sprite. */
#ifndef PORT_PM64_SPRITE_PARTS_H
#define PORT_PM64_SPRITE_PARTS_H

#define PM64_MAX_PARTS 16

typedef struct Pm64Part {
    int raster;              /* the picture; -1: nothing drawn */
    int palette;             /* -1: the picture's own */
    float x, y, z;           /* the place shown, in sprite pixels from the feet, y up */
    float rx, ry, rz;        /* degrees */
    float sx, sy, sz;        /* 1 = full size */
    int pc;                  /* where its commands are read next, in words */
    float wait;              /* what is left of the hold, in 60ths */

    /* only for the code that steps it */
    uint32_t commandsAt;     /* its commands: offset in the sprite, and how many words */
    int commandCount;
    int repeatsLeft;         /* 0: not in a repeat */
    int parent;              /* the part it hangs on; -1: none */
    float restX, restY, restZ;    /* where it is drawn when nothing moves it */
    float shiftX, shiftY, shiftZ; /* its own shift during this hold */
    float movedX, movedY, movedZ; /* that shift together with its parents' */
} Pm64Part;

typedef struct Pm64Anim {
    const Pm64Sprite* sprite;
    int anim;
    int count;
    Pm64Part part[PM64_MAX_PARTS];
} Pm64Anim;

#endif
