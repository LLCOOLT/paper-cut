/* A remake room's collision file (.csb) as plain bytes: where its tables and its mesh are, and the box round every
 * vertex of it. No game calls: remake_collision_pc.c reads the mesh through it, tests/port/remake_lightfade_test.inc
 * runs it on a file it makes. */
#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct RemakeCsb {
    size_t header;         /* its tables start here: version, the node count, ... */
    uint32_t nodes;        /* how many nodes */
    size_t names;          /* the node names' text, and its size */
    uint32_t namesSize;
    const uint8_t* verts;  /* 12 bytes each (three floats, the remake room's units) */
    uint32_t vcount;
    const uint8_t* faces;  /* 24 bytes each */
    uint32_t fcount;
} RemakeCsb;

static inline uint32_t remakeCsbU32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* 1 the file reads as one, 0 not */
static inline int remakeCsbOpen(const uint8_t* d, size_t size, RemakeCsb* c) {
    static const char kMark[] = "DEADBEEF";
    size_t h, at, m;
    uint32_t n = 0;
    for (h = 0; h + 16 <= size; h++) {
        if (d[h] == 2 && d[h + 1] == 0 && d[h + 2] == 1 && d[h + 3] == 0) {
            n = remakeCsbU32(d + h + 4);
            if (remakeCsbU32(d + h + 8) == 0 && remakeCsbU32(d + h + 12) == 10 && n > 0 && n < 100000) {
                break;
            }
        }
    }
    if (h + 16 > size) {
        return 0;
    }
    at = h + 8 + 7 * 4 * (size_t)n + 2 * (size_t)n; /* the name-offset array starts at h + 8 */
    if (at + 4 > size) {
        return 0;
    }
    c->header = h;
    c->nodes = n;
    c->namesSize = remakeCsbU32(d + at);
    c->names = at + 4;
    if ((uint64_t)c->namesSize > size - c->names) {
        return 0;
    }
    m = c->names + (size_t)c->namesSize;
    while (m + 8 <= size && memcmp(d + m, kMark, 8) != 0) {
        m++;
    }
    if (m + 0x88 > size) {
        return 0;
    }
    c->vcount = remakeCsbU32(d + m + 0x44);
    c->fcount = remakeCsbU32(d + m + 0x48);
    if ((uint64_t)c->vcount * 12ULL > size - (m + 0x88) ||
        (uint64_t)c->fcount * 24ULL > size - (m + 0x88) - (uint64_t)c->vcount * 12ULL) {
        return 0;
    }
    c->verts = d + m + 0x88;
    c->faces = c->verts + (size_t)c->vcount * 12;
    return 1;
}

/* the box round every vertex of every node, the ones nobody walks on too, in the remake room's units. 0: no mesh, or
 * a box with no size */
static inline int remakeCsbBox(const uint8_t* d, size_t size, float lo[3], float hi[3]) {
    RemakeCsb c;
    uint32_t i, seen = 0;
    int k;
    if (d == NULL || !remakeCsbOpen(d, size, &c)) {
        return 0;
    }
    for (i = 0; i < c.vcount; i++) {
        float v[3];
        for (k = 0; k < 3; k++) {
            const uint32_t u = remakeCsbU32(c.verts + (size_t)i * 12 + 4 * k);
            memcpy(&v[k], &u, 4);
        }
        if (!isfinite(v[0]) || !isfinite(v[1]) || !isfinite(v[2])) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            lo[k] = seen == 0 || v[k] < lo[k] ? v[k] : lo[k];
            hi[k] = seen == 0 || v[k] > hi[k] ? v[k] : hi[k];
        }
        seen++;
    }
    return seen > 0 && hi[0] > lo[0] && hi[2] > lo[2];
}
