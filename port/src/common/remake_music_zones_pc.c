/* The remake's music zones (port/include/port/remake_music_zones.h). The zones themselves are the player's own copy's:
 * no place, level or fade of them is here. */
#include "port/remake_music_zones.h"

#include "remake_sound_play.h"

#include <math.h>
#include <string.h>

enum { MARK = 6, CIRCLE = 12 }; /* (RspZone's kinds) */

#define NEAR_UNITS 1.f   /* (how near a mark takes over) */
#define FAR_UNITS 100.f  /* (past this from every zone the room's place can't be right) */
#define VOICE_UNITS 25.f /* (ours: a placed voice is gone this far from its place) */

void rmzReset(RmZones* z) {
    int i;
    memset(z, 0, sizeof(*z));
    z->current = -1;
    for (i = 0; i < RMZ_TRACKS; i++) {
        z->level[i] = z->target[i] = 1.f;
    }
}

void rmzSet(RmZones* z, const RspZone* zones, int count, int entry) {
    z->zones = zones;
    z->count = zones != NULL ? count : 0;
    z->current = -1;
    z->first = entry;
    z->far = 0;
}

static void levelTo(RmZones* z, unsigned mask, float level, float ms) {
    int i;
    for (i = 0; i < RMZ_TRACKS; i++) {
        if (mask & (1u << i)) {
            z->target[i] = level;
            if (ms <= 0.f) {
                z->level[i] = level;
                z->step[i] = 0.f;
            } else {
                z->step[i] = (level - z->level[i]) / ms;
            }
        }
    }
}

void rmzNewMusic(RmZones* z, int entry) {
    levelTo(z, ~0u, 1.f, 0.f);
    if (entry && z->current >= 0) {
        levelTo(z, z->zones[z->current].mask[0], z->zones[z->current].level, 0.f);
    }
}

static float clampf(float v, float a, float b) {
    const float lo = a < b ? a : b, hi = a < b ? b : a;
    return v < lo ? lo : v > hi ? hi : v;
}

float rmzDistance(const RspPlace* p, const float pos[3], int flat) {
    const float dy = flat ? 0.f : pos[1] - clampf(pos[1], p->a[1], p->b[1]);
    float dx = 0.f, dz = 0.f;
    if (p->shape == 1) {
        return 0.f;
    }
    if (p->shape == 3) {
        const float lx = p->b[0] - p->a[0], lz = p->b[2] - p->a[2], len = lx * lx + lz * lz;
        const float t =
            len > 0.f ? clampf(((pos[0] - p->a[0]) * lx + (pos[2] - p->a[2]) * lz) / len, 0.f, 1.f) : 0.f;
        dx = pos[0] - (p->a[0] + lx * t);
        dz = pos[2] - (p->a[2] + lz * t);
    } else if (p->shape == 4) {
        dx = pos[0] - clampf(pos[0], p->a[0], p->b[0]);
        dz = pos[2] - clampf(pos[2], p->a[2], p->b[2]);
    } else if (p->shape == 5) {
        const float off = hypotf(pos[0] - p->a[0], pos[2] - p->a[2]) - hypotf(p->b[0] - p->a[0], p->b[2] - p->a[2]);
        dx = off > 0.f ? off : 0.f;
    } else {
        return 1e9f;
    }
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static float zoneDistance(const RspZone* zone, const float pos[3]) {
    const RspPlace* p = rspZonePlaces(zone);
    float best = 1e9f;
    int i;
    for (i = 0; p != NULL && i < zone->places; i++) {
        const float d = rmzDistance(&p[i], pos, 0);
        best = d < best ? d : best;
    }
    return best;
}

float rmzVoice(const RspZone* zone, const float pos[3]) {
    const float d = zoneDistance(zone, pos);
    return d >= VOICE_UNITS ? 0.f : 1.f - d / VOICE_UNITS;
}

int rmzStep(RmZones* z, const float pos[3], float ms) {
    int i, near = -1, took = 0;
    float best = 1e9f;
    for (i = 0; i < z->count; i++) {
        if (z->zones[i].kind == MARK) {
            const float d = zoneDistance(&z->zones[i], pos);
            if (d < best) { /* (the first of two as near) */
                best = d;
                near = i;
            }
        }
    }
    if (z->first) {
        z->first = 0;
        z->far = near >= 0 && best > FAR_UNITS;
        if (near >= 0 && !z->far) {
            z->current = near;
            levelTo(z, z->zones[near].mask[0], z->zones[near].level, 0.f);
            took = 1;
        }
    } else if (near >= 0 && near != z->current && best <= NEAR_UNITS) {
        const RspZone* m = &z->zones[near];
        z->current = near;
        levelTo(z, m->mask[0] | m->mask[1], m->level, m->fade);
        took = 1;
    }
    for (i = 0; i < RMZ_TRACKS; i++) {
        if (z->step[i] != 0.f) {
            z->level[i] += z->step[i] * ms;
            if (z->step[i] > 0.f ? z->level[i] >= z->target[i] : z->level[i] <= z->target[i]) {
                z->level[i] = z->target[i];
                z->step[i] = 0.f;
            }
        }
    }
    for (i = 0; i < z->count; i++) {
        const RspZone* c = &z->zones[i];
        const RspPlace* p = c->kind == CIRCLE && c->places > 0 ? rspZonePlaces(c) : NULL;
        if (p != NULL) {
            const float rim = hypotf(p->b[0] - p->a[0], p->b[2] - p->a[2]);
            const float d = hypotf(pos[0] - p->a[0], pos[2] - p->a[2]);
            const float by = d <= c->fade ? 1.f : d >= rim ? 0.f : (rim - d) / (rim - c->fade);
            levelTo(z, c->mask[0], c->level * by, 0.f);
        }
    }
    return took;
}
