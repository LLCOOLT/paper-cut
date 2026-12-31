/* The remake's pipe room, both ways (port/include/port/remake_maps.h, docs/REMAKE_MAPS.md; GitHub #104).
 *
 * The remake's one pipe room is our two (tik_16, tik_17). Each of its pipes has a number, the same at its other end,
 * and leads into a town and back:
 *   1 Petalburg, 2 the Great Tree (tik_16's ledges)     5 Keelhaul Key, 6 Poshley Heights (tik_17's ledges)
 *   3 Glitzville and Rogueport's plaza (tik_16's floor)  4 Twilight Town, 7 Fahr Outpost (tik_17's floor)
 * The ledges' pipes are the rooms' own: open by the story's step here, besides their switches (pressed ones count as
 * they did). The others are map edits (remake_maps_pc.c's table) and each room's entrance table gets theirs, so Mario
 * goes in and comes out as through any pipe of the game's. Rogueport's opens for good by a blue switch by it.
 *
 * Where a town's pipe stands: with a remake linked, where that has it (its own data for the room, by the room's fit,
 * put down on our floor); else our own spot. Twilight Town's always at ours.
 *
 * With a 0.7.0 friend online (portStateSyncRules071 0) everything here is off and the table's 0.7.0 pipes stand. In
 * an open-world or Archipelago file the ledges stay the game's: their logic counts on them. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "driver/dispdrv.h"
#include "driver/hitdrv.h"
#include "driver/icondrv.h"
#include "driver/mapdrv.h"
#include "driver/mobjdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_bero.h"
#include "evt/evt_cmd.h"
#include "evt/evt_story.h"
#include "icon_ids.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mariost.h"
#include "port/ap_native.h"
#include "port/bg_write.h"
#include "port/map_edits.h"
#include "port/open_world.h"
#include "port/remake_bridge.h"
#include "port/remake_elf.h"
#include "port/remake_maps.h"
#include "port/remake_names.h"
#include "port/remake_theatre.h"
#include "port/statesync.h"

#define PIPE_TOP 30 /* a pipe's top over its floor (map_edits_pc.c) */

typedef struct Pipe {
    const char* map;
    const char* bero; /* its collision's name, so its entrance's */
    int number;       /* 0: Rogueport's, no number */
    const char* to;
    const char* toBero;
    short x, y, z; /* our own spot, on the floor */
} Pipe;

/* the placed ones (the ledges' stand in the rooms' own tables) */
static const Pipe kPipes[] = {
    {"tik_16", PORT_RM_PIPE_NAME(0), 0, "gor_01", PORT_RM_PIPE_NAME(0), 200, 0, -30},
    {"tik_16", PORT_RM_PIPE_NAME(3), 3, "tou_01", PORT_RM_PIPE_NAME(3), -200, 0, -30},
    {"tik_17", PORT_RM_PIPE_NAME(4), 4, "usu_01", PORT_RM_PIPE_NAME(4), 200, 0, -30},
    {"tik_17", PORT_RM_PIPE_NAME(7), 7, "bom_02", PORT_RM_PIPE_NAME(7), -200, 0, -30},
    {"gor_01", PORT_RM_PIPE_NAME(0), 0, "tik_16", PORT_RM_PIPE_NAME(0), PORT_RM_PIPE_GOR},
    {"tou_01", PORT_RM_PIPE_NAME(3), 3, "tik_16", PORT_RM_PIPE_NAME(3), PORT_RM_PIPE_TOU},
    {"usu_01", PORT_RM_PIPE_NAME(4), 4, "tik_17", PORT_RM_PIPE_NAME(4), PORT_RM_PIPE_USU},
    {"muj_01", PORT_RM_PIPE_NAME(5), 5, "tik_17", "dokan_2", PORT_RM_PIPE_MUJ},
    {"bom_02", PORT_RM_PIPE_NAME(7), 7, "tik_17", PORT_RM_PIPE_NAME(7), PORT_RM_PIPE_BOM},
};
_Static_assert(PORT_RM_PIPE_STORY_1 == STORY_STG1_30_ZESS_T && PORT_RM_PIPE_STORY_2 == STORY_STG2_40_THOUSAND_YEAR_DOOR &&
                   PORT_RM_PIPE_STORY_3 == STORY_STG3_50_THOUSAND_YEAR_DOOR &&
                   PORT_RM_PIPE_STORY_4 == STORY_STG4_30_THOUSAND_YEAR_DOOR &&
                   PORT_RM_PIPE_STORY_5 == STORY_STG5_63_KEELHAUL_ANYTIME &&
                   PORT_RM_PIPE_STORY_6 == STORY_STG6_70_THOUSAND_YEAR_DOOR &&
                   PORT_RM_PIPE_STORY_7 == STORY_STG7_52_THE_PEDESTAL,
               "remake_maps.h's steps");
_Static_assert(sizeof(PORT_RM_PIPE_NAME(0)) <= sizeof(((GlobalWork*)0)->beroEnterName), "a pipe's name fits beroEnterName");
#define PIPES ((int)(sizeof(kPipes) / sizeof(kPipes[0])))

/* the ledges' pipes and their towns' ends: the game's own hit objects, by the flag that raises them */
static const struct {
    const char* map;
    const char* hit;
    short flag;
    signed char number;
} kLedges[] = {
    {"tik_16", "dokan_2", GSWF_TIK16_PIPE_NOK_OPEN, 1}, {"nok_01", "dokan_1", GSWF_TIK16_PIPE_NOK_OPEN, 1},
    {"tik_16", "dokan_1", GSWF_TIK16_PIPE_MRI_OPEN, 2}, {"mri_00", "dokan_1", GSWF_TIK16_PIPE_MRI_OPEN, 2},
    {"tik_17", "dokan_2", GSWF_TIK17_PIPE_MUJ_OPEN, 5}, {"tik_17", "dokan_1", GSWF_TIK17_PIPE_PIK_OPEN, 6},
    {"pik_01", "dokan_1", GSWF_TIK17_PIPE_PIK_OPEN, 6},
};
#define LEDGES ((int)(sizeof(kLedges) / sizeof(kLedges[0])))

int portRemakePipesRule(int rule) {
    const int now = portStateSyncRules071() != 0;
    switch (rule) {
        case PORT_RM_PIPES_070: return !now;
        case PORT_RM_PIPES_071: return now;
        case PORT_RM_PIPES_071_STORY: return now && !portOpenOn() && !portApSessionOn();
        default: return 1;
    }
}

static int pipesOn(int rule) {
    return portRemakeMap(PORT_RM_PIPE_ROOM) && portRemakePipesRule(rule);
}

/* The rooms' big blocks (tik_16's wants the Super Hammer, tik_17's the Ultra Hammer) fill their floors and stand
 * before the lift, the only way up to the ledges. The game lets nobody in without that hammer; these pipes do, and off
 * a ledge Mario would be shut in for good. So the block is gone from the step the room's first ledge pipe opens at.
 * Never in a randomizer's file: its logic asks for the hammers there, the ledges' pipes are the game's, and a
 * floor's pipe stands at both ends once its chapter is that far, so Mario always has it to go back by. */
static int blockGone(int story) {
    return gp != NULL && pipesOn(PORT_RM_PIPES_071_STORY) && gp->gsw0 >= story;
}

int portRemakePipeOpen(int flag) {
    int story;
    switch (flag) {
        case GSWF_TIK16_BIG_BLOCK_BROKEN: return blockGone(PORT_RM_PIPE_STORY_1);
        case GSWF_TIK17_BIG_BLOCK_BROKEN: return blockGone(PORT_RM_PIPE_STORY_5);
        case GSWF_TIK16_PIPE_NOK_OPEN: story = PORT_RM_PIPE_STORY_1; break;
        case GSWF_TIK16_PIPE_MRI_OPEN: story = PORT_RM_PIPE_STORY_2; break;
        case GSWF_TIK17_PIPE_MUJ_OPEN: story = PORT_RM_PIPE_STORY_5; break;
        case GSWF_TIK17_PIPE_PIK_OPEN: story = PORT_RM_PIPE_STORY_6; break;
        default: return 0;
    }
    if (gp == NULL || gp->gsw0 < story || !pipesOn(PORT_RM_PIPES_071_STORY)) {
        return 0;
    }
    /* (number 5 comes out by the village now: the jungle's old pipe, raised by its switch or not, is gone with it, its
     * model and its collision by the room's own script; but not while Mario comes out of it) */
    if (flag == GSWF_TIK17_PIPE_MUJ_OPEN && strcmp(gp->currentMapName, "muj_02") == 0) {
        return strcmp(gp->beroEnterName, "dokan_1") == 0 ? 0 : -1;
    }
    return 1;
}

/* the story that opens a placed pipe: the file's; in an open-world file its own chapter's, asked at both ends alike
 * (in the sewers the room's story is Rogueport's, in the town the chapter's) */
static int pipeStory(int number, int story) {
    return portOpenOn() && number >= 1 && number <= 8 ? portOpenChapterStory(number) : story;
}

int portRemakePipeStory(const char* bero, int story) {
    const size_t n = sizeof(PORT_RM_PIPE_PREFIX) - 1;
    return bero != NULL && strncmp(bero, PORT_RM_PIPE_PREFIX, n) == 0 && bero[n + 1] == '\0' ? pipeStory(bero[n] - '0', story)
                                                                                            : story;
}

/* --- where they stand --- */

/* the linked remake's place for map's pipe to the pipe room, on our floor: 1 and at */
static int linkedSpot(const char* map, float at[3]) {
    char rel[96], record[96];
    const RtSym *s, *nodes;
    uint64_t into = 0, i;
    uint32_t n;
    RtElf* e;
    int found = 0;
    record[0] = '\0';
    if (rtRemakeVersion() != RT_REMAKE_SUPPORTED) {
        return 0;
    }
    /* the room's links: the one to the remake's pipe room names its record ("<record>/<part>") */
    snprintf(rel, sizeof(rel), "data/map/%s/data_MapLink.elf.zst", map);
    if ((e = rtElfLoad(rel)) == NULL) {
        return 0;
    }
    s = rtElfSymSuffix(e, "9s_mapLinkE");
    n = s != NULL ? rtElfU32(e, s, 8) : 0;
    nodes = s != NULL ? rtElfPtr(e, s, 0x10, &into) : NULL;
    if (nodes != NULL && into + (uint64_t)n * 0xC8 > nodes->size) {
        rtRemakeUnsupported(rel, nodes->name, "not whole 0xC8-byte link records");
        nodes = NULL;
    }
    for (i = 0; nodes != NULL && i < n && record[0] == '\0'; i++) {
        const char* part = rtElfStr(e, nodes, into + i * 0xC8 + 0x38);
        int o;
        for (o = 0x10; part != NULL && o < 0xC8; o += 8) {
            const char* to = rtElfStr(e, nodes, into + i * 0xC8 + (uint64_t)o);
            if (to != NULL && rtNameEq("#hee705af2b035441c", to)) {
                snprintf(record, sizeof(record), "%.*s", (int)strcspn(part, "/"), part);
                break;
            }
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
    s = rtElfSymSuffix(e, "12s_disposMobjE");
    {
        const long count = rtElfNum(e, "14disposMobj_numE");
        long k;
        if (s != NULL && count > 0 && rtElfCheckTable(rel, s, 0x158, count)) {
            for (k = 0; k < count && !found; k++) {
                const uint64_t b = (uint64_t)k * 0x158;
                const char* name = rtElfStr(e, s, b + 8);
                if (name != NULL && strcmp(name, record) == 0) {
                    const float r[3] = {rtElfF32(e, s, b + 0x18), rtElfF32(e, s, b + 0x1C), rtElfF32(e, s, b + 0x20)};
                    found = portRemakeBridgeRoomToGc(map, r, at);
                }
            }
        }
    }
    rtElfFree(e);
    if (found) {
        /* (our floor there, as high as the remake's within a step; else our own spot) */
        float p[3];
        p[0] = at[0];
        p[1] = at[1] + 20.0f;
        p[2] = at[2];
        if (!portMapEditsFloor(p) || fabsf(p[1] - at[1]) > 15.0f) {
            printf("[remake] %s: no floor where the remake has the pipe\n", map);
            return 0;
        }
        at[1] = p[1];
    }
    return found;
}

static const Pipe* pipeOf(const char* map, const char* bero) {
    int i;
    for (i = 0; map != NULL && bero != NULL && i < PIPES; i++) {
        if (strcmp(kPipes[i].map, map) == 0 && strcmp(kPipes[i].bero, bero) == 0) {
            return &kPipes[i];
        }
    }
    return NULL;
}

int portRemakePipeAt(const char* bero, float at[3]) {
    static char sMap[16];
    static s32 sLoad;
    static struct { /* (a pipe's place, found on its room's first visit) */
        int known; /* 0 not yet, else 1, 2 with the remake linked then */
        int linked;
        float at[3];
    } sSpot[PIPES];
    const Pipe* p = gp != NULL ? pipeOf(gp->currentMapName, bero) : NULL;
    if (p == NULL) {
        return portRemakeShortcutAt(bero, at); /* (not the pipe room's: a two-way shortcut's, remake_maps_pc.c) */
    }
    at[0] = p->x;
    at[1] = p->y;
    at[2] = p->z;
    if (strncmp(p->map, "tik_", 4) == 0) {
        return 1; /* (the room is not the remake's: our own places) */
    }
    /* (once a room: a town has one) */
    if (strcmp(sMap, p->map) != 0 || (gp->mapEventId != 0 && gp->mapEventId != sLoad)) {
        snprintf(sMap, sizeof(sMap), "%s", p->map);
        sLoad = gp->mapEventId;
        /* (kept for the session: right after linking the rooms' fits are still being made, so Rogueport's plaza had
           the pipe in our own place on the first visit and in the remake's on the next. Looked for again when the
           remake was linked or unlinked since.
           Twilight Town's always our own: where the remake has it, the GameCube's pots stand against its left side) */
        const int with = rtRemakeVersion() == RT_REMAKE_SUPPORTED ? 2 : 1;
        if (sSpot[p - kPipes].known != with) {
            sSpot[p - kPipes].known = with;
            sSpot[p - kPipes].linked = p->number != 4 && linkedSpot(p->map, sSpot[p - kPipes].at);
        }
        printf("[remake] %s: the pipe's place is %s\n", sMap,
               sSpot[p - kPipes].linked ? "the linked remake's" : "our own");
        portLogFlushSoon();
    }
    if (sSpot[p - kPipes].linked) {
        memcpy(at, sSpot[p - kPipes].at, sizeof(sSpot[0].at));
    }
    return 1;
}

int portRemakePipeTop(const char* bero, float at[3]) {
    float p[3];
    if (bero == NULL || strncmp(bero, PORT_RM_PIPE_PREFIX, sizeof(PORT_RM_PIPE_PREFIX) - 1) != 0 ||
        !portRemakePipeAt(bero, p)) {
        return 0;
    }
    at[0] = p[0];
    at[1] = p[1] + PIPE_TOP;
    at[2] = p[2];
    return 1;
}

/* --- the rooms' entrances --- */

/* Mario coming out of a placed pipe: once it stands there (its model may still be loading) */
static USER_FUNC(evt_rm_pipe_wait) {
    static int sWaited;
    if (isFirstCall) {
        sWaited = 0;
    }
    if (hitNameToPtr(gp->beroEnterName) == NULL && ++sWaited < 300) {
        return EVT_RETURN_BLOCK;
    }
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_pipe_enter)
    CALL(evt_rm_pipe_wait)
    SET_VALUE(LW(0), 0)
    RETURN
EVT_END()

#define ENTRIES 16
static BeroEntry sTable[ENTRIES];
static char sTableMap[16]; /* the room it is now ("": none) */

void portRemakePipesRoom(struct EventEntry* event) {
    const BeroEntry* own = (const BeroEntry*)event->lwData[0];
    int i, n = 0;
    if (own == sTable) {
        return;
    }
    sTableMap[0] = '\0';
    if (own == NULL || !pipesOn(PORT_RM_PIPES_071)) {
        return;
    }
    if (rtRemakeVersion() == RT_REMAKE_SUPPORTED) {
        /* (the rooms' fits, asked in any room: on a first launch they are made on a thread of their own, so they are
           there by the time Mario takes a pipe) */
        const float zero[3] = {0.f, 0.f, 0.f};
        float at[3];
        (void)portRemakeBridgeRoomToGc("gor_01", zero, at);
    }
    /* a file from before the switch: who had Rogueport's pipe (0.7.0's stood from chapter 1's end) keeps it */
    if (!swGet(PORT_GSWF_PIPE_ROOM_SEEN)) {
        const int story = portOpenOn() ? portOpenStoryNow(0) : swByteGet(GSW_STORY_PROGRESS);
        swSet(PORT_GSWF_PIPE_ROOM_SEEN);
        if (story >= STORY_STG1_31_FRANKLYS_HOUSE) {
            swSet(PORT_GSWF_PIPE_ROOM_ROGUEPORT);
            printf("[remake] pipe room: a file from before its switch: Rogueport's pipe is open\n");
        }
    }
    while (own[n].hitName != NULL) {
        n++;
    }
    for (i = 0; i < PIPES; i++) {
        const Pipe* p = &kPipes[i];
        BeroEntry* e;
        if (strcmp(p->map, gp->currentMapName) != 0 ||
            !portRemakePipesRule(p->number == 5 ? PORT_RM_PIPES_071_STORY : PORT_RM_PIPES_071)) {
            continue;
        }
        if ((const BeroEntry*)event->lwData[0] != sTable) {
            if (n + 3 > ENTRIES) {
                return;
            }
            memset(sTable, 0, sizeof(sTable));
            memcpy(sTable, own, (size_t)n * sizeof(BeroEntry));
            event->lwData[0] = (EvtWord)sTable;
            snprintf(sTableMap, sizeof(sTableMap), "%s", gp->currentMapName);
        }
        e = &sTable[n++];
        e->hitName = p->bero;
        e->type = BERO_TYPE_PIPE;
        e->directionId = BERO_DIR_DOWN;
        e->centerPosition = BERO_POS_AUTO;
        e->length = -1;
        e->enterEvent = rm_pipe_enter;
        e->caseType = 6; /* (CASE_COND_STAND_ON_STICK_DOWN, as the rooms' own) */
        e->nextMapName = p->to;
        e->nextBeroName = p->toBero;
        e->enterAnimeType = 1;
        e->exitAnimeType = 1;
    }
}

int portRemakePipeEntrance(const char* bero) {
    int i;
    if (bero == NULL || gp == NULL || strcmp(sTableMap, gp->currentMapName) != 0) {
        return 0;
    }
    for (i = 0; sTable[i].hitName != NULL; i++) {
        if (strcmp(sTable[i].hitName, bero) == 0) {
            return 1;
        }
    }
    return 0;
}

const char* portRemakePipeEnterName(const char* name) {
    /* Glitzville's plaza takes every way in but the Glitz Pit's door for the gondola's landing */
    return gp != NULL && strcmp(gp->currentMapName, "tou_01") == 0 && strcmp(name, PORT_RM_PIPE_NAME(3)) == 0
               ? "a_door_mon"
               : name;
}

const char* portRemakePipeLeads(const char* map, const char* hit) {
    if (map == NULL || hit == NULL || strncmp(map, "tik_17", 6) != 0 || strcmp(hit, "dokan_2") != 0 ||
        swStoryPeek() < PORT_RM_PIPE_STORY_5 || !pipesOn(PORT_RM_PIPES_071_STORY)) {
        return NULL; /* (raised by its switch before that: the game's, to the beach) */
    }
    return "muj_01";
}

int portRemakePipeGone(const char* map, const char* hit) {
    return map != NULL && hit != NULL && strncmp(map, "muj_02", 6) == 0 && strcmp(hit, "dokan_1") == 0 &&
           swStoryPeek() >= PORT_RM_PIPE_STORY_5 && pipesOn(PORT_RM_PIPES_071_STORY);
}

int portRemakePipeLink(int i, const char** map, const char** to) {
    int k;
    for (k = 0; k < PIPES; k++) {
        const Pipe* p = &kPipes[k];
        int open;
        switch (p->number) {
            case 0: open = swGet(PORT_GSWF_PIPE_ROOM_ROGUEPORT); break;
            case 3: open = pipeStory(3, swStoryPeek()) >= PORT_RM_PIPE_STORY_3; break;
            case 4: open = pipeStory(4, swStoryPeek()) >= PORT_RM_PIPE_STORY_4; break;
            case 5: open = pipeStory(5, swStoryPeek()) >= PORT_RM_PIPE_STORY_5; break;
            default: open = pipeStory(7, swStoryPeek()) >= PORT_RM_PIPE_STORY_7; break;
        }
        if (open && pipesOn(p->number == 5 ? PORT_RM_PIPES_071_STORY : PORT_RM_PIPES_071) && i-- == 0) {
            *map = p->map;
            *to = p->to;
            return 1;
        }
    }
    return portRemakeShortcutLink(i, map, to); /* (past the pipe room's: the two-way shortcuts') */
}

/* --- their numbers --- */

static struct {
    Vec at;
    int number;
} sShown[4];
static int sShownN;

static void numbersDisp(CameraId camera, void* param) {
    int i;
    (void)camera;
    (void)param;
    for (i = 0; i < sShownN; i++) {
        iconDispGx(&sShown[i].at, 0, (u16)(ICON_1D9 + 2 * sShown[i].number), 0.6f);
    }
}

static void show(const Vec* top, int number, float front) {
    if (sShownN < (int)(sizeof(sShown) / sizeof(sShown[0]))) {
        sShown[sShownN].at.x = top->x;
        sShown[sShownN].at.y = top->y - 24.0f;
        sShown[sShownN].at.z = top->z + front;
        sShown[sShownN++].number = number;
    }
}

void portRemakePipesFrame(void) {
    Vec top;
    int i;
    sShownN = 0;
    if (gp == NULL || gp->inBattle || !pipesOn(PORT_RM_PIPES_071)) {
        return;
    }
    for (i = 0; i < PIPES; i++) {
        if (kPipes[i].number != 0 && strcmp(kPipes[i].map, gp->currentMapName) == 0 &&
            hitNameToPtr(kPipes[i].bero) != NULL && portRemakePipeTop(kPipes[i].bero, &top.x)) {
            show(&top, kPipes[i].number, 27.0f);
        }
    }
    for (i = 0; i < LEDGES; i++) {
        if (strncmp(kLedges[i].map, "tik_", 4) != 0 && portRemake3dRoomActive()) {
            continue; /* (a town's end in the linked remake's room: that pipe has its number on it) */
        }
        if (strcmp(kLedges[i].map, gp->currentMapName) == 0 && swGet(kLedges[i].flag) &&
            pipesOn(PORT_RM_PIPES_071_STORY) && hitNameToPtr(kLedges[i].hit) != NULL) {
            hitObjGetPos(kLedges[i].hit, &top);
            show(&top, kLedges[i].number, 27.0f);
        }
    }
    if (sShownN > 0) {
        dispEntry(CAMERA_3D, 0.0f, 1, numbersDisp, NULL);
    }
}
