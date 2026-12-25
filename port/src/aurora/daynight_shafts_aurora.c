/* Day and night's painted light: the shafts of light a window throws into a room (port/include/port/daynight.h).
 *
 * A file of its own for the save states: the map's objects are in a state with the hour's colour on them, so what the
 * game had there before (sShaft) goes with them (CMakeLists.txt: TTYD_SNAPSHOT_SECTION). Kept outside, a state loaded or
 * a rewind at another hour left the state's colour taken for the game's own, and the hour's went over it again. */
#include <stdio.h>
#include <string.h>
#include "driver/mapdrv.h"
#include "mario/mariost.h"
#include "port/daynight.h"

/* The rooms' shafts of light are map objects of their own (translucent planes textured "hikari": gon_hikari in
 * Hooktail Castle and Shhwonk Fortress, mri_hikari_* and mri_sui_hikari_* in the Great Tree...), found by that
 * texture when the room is entered. At night the sun's shafts fade out and turn to the moon's (a dim blue); at dusk
 * they are warm and fainter. The objects' colour is set over the game's own (a script's fade kept in it) and put
 * back as the game had it by day, in another room, or with the look off. Only the colour and its flag are ever
 * written: whether an object is hidden stays the scripts' (the beam of an empty Puni Orb pedestal, S_sui_hikari). */
#define SHAFT_MAX 96
static struct {
    char map[16];
    const MapObject* objects; /* the map's, as scanned (the same room loaded again has its own) */
    int n;
    int on;
    MapObject* o[SHAFT_MAX];
    u32 flags[SHAFT_MAX];
    GXColor color[SHAFT_MAX];
    GXColor set[SHAFT_MAX];
} sShaft;

static void shaftAdd(MapObject* o) {
    if (o == NULL || sShaft.n >= SHAFT_MAX) {
        return;
    }
    sShaft.o[sShaft.n++] = o;
}

static void shaftRestore(void) {
    int i;
    for (i = 0; i < sShaft.n && sShaft.on; i++) {
        MapObject* o = sShaft.o[i];
        /* (only what we set: a script that took the object's colour over since keeps its own) */
        if (o->color.r == sShaft.set[i].r && o->color.g == sShaft.set[i].g && o->color.b == sShaft.set[i].b &&
            o->color.a == sShaft.set[i].a) {
            o->flags = (o->flags & ~MAPOBJ_FLAG_COLOR_ALPHA) | (sShaft.flags[i] & MAPOBJ_FLAG_COLOR_ALPHA);
            o->color = sShaft.color[i];
        }
    }
    sShaft.on = 0;
}

void portDayNightShafts(float fade, float dusk) {
    const MapWork* mw = mapGetWork();
    const MapObject* objects = mw != NULL ? mw->entries[0].objects : NULL;
    int k;
    if (gp == NULL || strncmp(sShaft.map, gp->currentMapName, sizeof(sShaft.map)) != 0 || objects != sShaft.objects) {
        sShaft.objects = objects;
        sShaft.n = 0;
        sShaft.on = 0;
        strncpy(sShaft.map, gp != NULL ? gp->currentMapName : "", sizeof(sShaft.map) - 1);
        sShaft.map[sizeof(sShaft.map) - 1] = '\0';
        if (mw != NULL && mw->entries[0].objects != NULL) {
            for (k = 0; k < mw->entries[0].numJoints; k++) {
                MapObject* o = &mw->entries[0].objects[k];
                const MapFileJoint* j = o->joints;
                const MapMaterial* m = j != NULL && j->partCount > 0 ? j->parts[0].material : NULL;
                if (m != NULL && m->samplerCount > 0 && m->samplers[0] != NULL && m->samplers[0]->tex != NULL &&
                    m->samplers[0]->tex->name != NULL && strstr(m->samplers[0]->tex->name, "hikari") != NULL) {
                    shaftAdd(o);
                }
            }
        }
    }
    if (sShaft.n == 0) {
        return;
    }
    if (fade <= 0.01f) {
        shaftRestore();
        return;
    }
    if (sShaft.on) {
        shaftRestore(); /* (put back what the game has, then set again from it) */
    }
    {
        static char sTold[16];
        if (strncmp(sTold, sShaft.map, sizeof(sTold)) != 0) { /* (once a room) */
            memcpy(sTold, sShaft.map, sizeof(sTold));
            printf("[daynight] %d shafts of light in %s follow the hour\n", sShaft.n, sShaft.map);
            fflush(stdout);
        }
    }
    for (k = 0; k < sShaft.n; k++) {
        MapObject* o = sShaft.o[k];
        /* the moon's light: cool and dim; at dusk warmer */
        const float cool = fade * (1.0f - dusk);
        const float r = 1.0f - 0.45f * cool - 0.10f * fade * dusk;
        const float g = 1.0f - 0.25f * cool - 0.30f * fade * dusk;
        const float b = 1.0f - 0.45f * fade * dusk;
        const float a = 1.0f - 0.82f * fade;
        /* the game's own colour now, where it has one: the hour's goes over it */
        const int own = (o->flags & MAPOBJ_FLAG_COLOR_ALPHA) != 0;
        GXColor c;
        sShaft.flags[k] = o->flags;
        sShaft.color[k] = o->color;
        c.r = (u8)((own ? (float)o->color.r : 255.0f) * r);
        c.g = (u8)((own ? (float)o->color.g : 255.0f) * g);
        c.b = (u8)((own ? (float)o->color.b : 255.0f) * b);
        c.a = (u8)((own ? (float)o->color.a : 255.0f) * a);
        o->flags |= MAPOBJ_FLAG_COLOR_ALPHA;
        o->color = c;
        sShaft.set[k] = c;
    }
    sShaft.on = 1;
}
