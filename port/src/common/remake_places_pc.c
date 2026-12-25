/* Where the linked remake has its shortcut pipes and its Save and Heart Blocks (port/include/port/remake_places.h;
 * 0.7.1), read from the player's own files when a room is entered: a room's links name the record of the pipe they
 * go through, the room's tables hold the records' places and kinds, a Heart Block's price stands in its kind's name.
 * No place, price or list of the remake's is kept here; what can't be read is the caller's own choice instead. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "port/map_edits.h"
#include "port/remake_bridge.h"
#include "port/remake_elf.h"
#include "port/remake_names.h"
#include "port/remake_places.h"

#define LINK_SIZE 0xC8
#define RECORD_SIZE 0x158

/* a place of the remake's room on our floor there: at's x and z kept, its y the floor's, within `step` of it */
static int onFloor(const char* map, float at[3], float step) {
    float p[3];
    p[0] = at[0];
    p[1] = at[1] + 20.0f;
    p[2] = at[2];
    if (!portMapEditsFloor(p) || fabsf(p[1] - at[1]) > step) {
        printf("[remake] %s: no floor of ours at %.0f %.0f %.0f\n", map, at[0], at[1], at[2]);
        return 0;
    }
    at[1] = p[1];
    return 1;
}

static const RtSym* records(RtElf* e, const char* rel, long* count) {
    const RtSym* s = rtElfSymSuffix(e, "12s_disposMobjE");
    *count = rtElfNum(e, "14disposMobj_numE");
    return s != NULL && *count > 0 && rtElfCheckTable(rel, s, RECORD_SIZE, *count) ? s : NULL;
}

static int recordPlace(const RtElf* e, const RtSym* s, long k, const char* map, float at[3]) {
    const uint64_t b = (uint64_t)k * RECORD_SIZE;
    const float r[3] = {rtElfF32(e, s, b + 0x18), rtElfF32(e, s, b + 0x1C), rtElfF32(e, s, b + 0x20)};
    return portRemakeBridgeRoomToGc(map, r, at);
}

int portRemakePlacePipe(const char* map, const char* to, float at[3]) {
    const float zero[3] = {0.0f, 0.0f, 0.0f};
    const char* remakeTo = NULL;
    char rel[96], record[96], room[32];
    const RtSym *s, *nodes;
    uint64_t into = 0, i;
    float none[3];
    uint32_t n;
    RtElf* e;
    long count, k;
    int found = 0;
    if (rtRemakeVersion() != RT_REMAKE_SUPPORTED || !portRemakeBridgeRoomToRemake(to, zero, none, &remakeTo) ||
        remakeTo == NULL) {
        return 0;
    }
    snprintf(room, sizeof(room), "%s", remakeTo);
    record[0] = '\0';
    snprintf(rel, sizeof(rel), "data/map/%s/data_MapLink.elf.zst", map);
    if ((e = rtElfLoad(rel)) == NULL) {
        return 0;
    }
    s = rtElfSymSuffix(e, "9s_mapLinkE");
    n = s != NULL ? rtElfU32(e, s, 8) : 0;
    nodes = s != NULL ? rtElfPtr(e, s, 0x10, &into) : NULL;
    if (nodes != NULL && into + (uint64_t)n * LINK_SIZE > nodes->size) {
        rtRemakeUnsupported(rel, nodes->name, "not whole 0xC8-byte link records");
        nodes = NULL;
    }
    for (i = 0; nodes != NULL && i < n && record[0] == '\0'; i++) {
        const char* target = rtElfStr(e, nodes, into + i * LINK_SIZE + 0x10);
        const char* kind = rtElfStr(e, nodes, into + i * LINK_SIZE + 0x30);
        const char* part = rtElfStr(e, nodes, into + i * LINK_SIZE + 0x38);
        /* (a pipe's kind of link, by a record's own part: "<record>/<part>") */
        if (target != NULL && kind != NULL && rtNameEq("#hd67ac15202ea35d7", kind) && part != NULL && strchr(part, '/') != NULL && strcmp(target, room) == 0) {
            snprintf(record, sizeof(record), "%.*s", (int)strcspn(part, "/"), part);
        }
    }
    rtElfFree(e);
    if (record[0] == '\0') {
        return 0;
    }
    snprintf(rel, sizeof(rel), "data/map/%s/data_Mobj.elf.zst", map);
    if ((e = rtElfLoad(rel)) == NULL) {
        return 0;
    }
    s = records(e, rel, &count);
    for (k = 0; s != NULL && k < count && !found; k++) {
        const char* name = rtElfStr(e, s, (uint64_t)k * RECORD_SIZE + 8);
        found = name != NULL && strcmp(name, record) == 0 && recordPlace(e, s, k, map, at);
    }
    rtElfFree(e);
    return found && onFloor(map, at, 20.0f);
}

/* a Heart Block's kind: its name past the prefix is the price, one or two full-width digits (UTF-8); -1 anything
 * else */
#define HEART_PREFIX 18
static int heartPrice(const char* kind) {
    const unsigned char* u;
    int v = 0, digits;
    if (strlen(kind) <= HEART_PREFIX || !rtNamePrefixIs(kind, "#pd646e03d65a383eb", HEART_PREFIX)) {
        return -1;
    }
    u = (const unsigned char*)kind + HEART_PREFIX;
    for (digits = 0; u[0] == 0xEF && u[1] == 0xBC && u[2] >= 0x90 && u[2] <= 0x99; digits++, u += 3) {
        v = v * 10 + (u[2] - 0x90);
    }
    return digits >= 1 && digits <= 2 && u[0] == '\0' ? v : -1;
}

int portRemakePlaceBlocks(const char* map, PortRemakeBlock* out, int max) {
    char rel[96];
    const RtSym* s;
    RtElf* e;
    long count, k;
    int n = 0;
    if (rtRemakeVersion() != RT_REMAKE_SUPPORTED) {
        return 0;
    }
    snprintf(rel, sizeof(rel), "data/map/%s/data_Aobj.elf.zst", map);
    if ((e = rtElfLoad(rel)) == NULL) {
        return 0;
    }
    s = records(e, rel, &count);
    for (k = 0; s != NULL && k < count && n < max; k++) {
        const char* kind = rtElfStr(e, s, (uint64_t)k * RECORD_SIZE + 0x10);
        const int isSave = kind != NULL && rtNameEq("#h2d09a86ffb6ff641", kind);
        const int price = kind != NULL && !isSave ? heartPrice(kind) : -1;
        if ((isSave || price >= 0) && recordPlace(e, s, k, map, out[n].at)) {
            out[n].heart = !isSave;
            out[n].price = isSave ? 0 : price;
            n++;
        }
    }
    rtElfFree(e);
    return n;
}
