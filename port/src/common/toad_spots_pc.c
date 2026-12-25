/* The mode hosts' spot colours (port/include/port/toad_spots.h): which of the field's NPCs are Paper Cut's mode
 * hosts, each one's hue, and the recolour of their spots (the game look's CMPR textures here; the remake look's
 * pictures in remake_3d.cpp tinted(), through portToadSpotsShift). Nothing of the disc's or the remake's is kept
 * on disk: the copies are made in memory, from the textures as they load. */
#include "port/toad_spots.h"
#include "driver/animdrv.h"
#include "driver/npcdrv.h"
#include "mario/mariost.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The hosts and their colours. Hue turns are from the cap's red (about 0 degrees); two hosts that stand in the same
 * room never share a colour, and none is plain red, Toadette's pink or the disc's own blue and green Toads' (the
 * remake's warm light greys orange and yellow on the cream cap to nothing, so neither is used; the magenta is a
 * little deeper, or it reads Toadette's pink). The newsletter's editor and readers are one group, one colour. Not hosts (red as the game's): the player-trouble
 * clients, PM64 content's Toads, the Express's detective and witness (their own disc models). */
typedef struct {
    const char* name; /* the NPC's name; ending in '*': a prefix */
    float hue;        /* degrees turned from red */
    float value;      /* 1, or deeper */
    const char* colour;
    const char* where;
} Host;

static Host kHosts[] = { /* (not const: $TTYD_TOAD_SPOTS_TRY tries other colours, tryColours) */
    /* Rogueport plaza (gor_01): five hosts, five colours (the plaza's own Toads red and green, Toadette pink) */
    {"pc_guide", 172.0f, 1.0f, "teal", "gor_01"},
    {"pc_we_stage", 258.0f, 1.0f, "violet", "gor_01"},
    {"pc_wp_toad", 80.0f, 1.0f, "lime", "gor_01"},
    {"pc_merchant", 208.0f, 1.0f, "sky blue", "gor_01"},
    {"pg_news_*", 305.0f, 0.75f, "magenta", "gor_01 nok_00 tou_01 usu_00"},
    /* the sewers and the Thousand-Year Door's hall */
    {"pc_we_pit", 150.0f, 1.0f, "jade", "tik_06"},
    {"pc_trial_coach", 80.0f, 1.0f, "lime", "tik_01"},
    {"pc_we_door", 185.0f, 1.0f, "cyan", "tik_05"},
    /* the screening room (tik_t1) and the trophy room (tik_t0) */
    {"pc_sc_proj", 258.0f, 1.0f, "violet", "tik_t1"},
    {"pc_sc_aud3", 172.0f, 1.0f, "teal", "tik_t1"},
    {"pc_sc_usher", 305.0f, 0.75f, "magenta", "tik_t0"},
    /* the Glitz Pit's lobby (tou_02) */
    {"pc_we_clerk", 262.0f, 1.0f, "violet", "tou_02"},
    /* Star Haven's Things collector (tik_hv) */
    {"pc_ssth_toad", 208.0f, 1.0f, "sky blue", "tik_hv"},
};
#define HOSTS ((int)(sizeof(kHosts) / sizeof(kHosts[0])))

static int sOn = -1;

/* $TTYD_TOAD_SPOTS_TRY="pc_guide=175:1,pc_merchant=50:0.9": other colours for a look at them (tests; hue:value) */
static void tryColours(void) {
    const char* e = getenv("TTYD_TOAD_SPOTS_TRY");
    while (e != NULL && *e != '\0') {
        char name[32];
        float hue = 0.0f, value = 1.0f;
        int n = 0, i;
        if (sscanf(e, "%31[^=]=%f:%f%n", name, &hue, &value, &n) < 3 || n == 0) {
            break;
        }
        for (i = 0; i < HOSTS; i++) {
            if (strncmp(kHosts[i].name, name, strlen(name)) == 0) {
                kHosts[i].hue = hue;
                kHosts[i].value = value;
                kHosts[i].colour = "tried";
            }
        }
        e += n;
        e += *e == ',';
    }
}

static int on(void) {
    if (sOn < 0) {
        const char* e = getenv("TTYD_TOAD_SPOTS");
        sOn = e == NULL || e[0] != '0';
        tryColours();
    }
    return sOn;
}

static const Host* hostNamed(const char* name) {
    int i;
    for (i = 0; i < HOSTS; i++) {
        const char* h = kHosts[i].name;
        const size_t n = strlen(h);
        if (h[n - 1] == '*' ? strncmp(name, h, n - 1) == 0 : strcmp(name, h) == 0) {
            return &kHosts[i];
        }
    }
    return NULL;
}

/* --- the field's hosts this frame: their poses (rebuilt each retrace and room; a pose is checked again on use) --- */

#define SEEN 16
static struct {
    int poseId;
    const AnimationPose* pose;
    const Host* host;
    const char* npc; /* the NPC's own name (a newsletter reader's) */
} sSeen[SEEN];
static int sSeenCount;
static unsigned sSeenRetrace = 0xFFFFFFFFu;
static char sSeenMap[16];

static int isToad(int poseId) {
    const AnimationPoseData* pd = animPoseGetAnimBaseDataPtr(poseId);
    return pd != NULL && pd->fileName != NULL && strcmp(pd->fileName, "c_kinopio") == 0;
}

/* (force: a Toad's pose not in the list: an NPC entered since, or a red Toad of the game's; the list is small) */
static void refresh(int force) {
    NpcWork* fw;
    int i;
    if (gp == NULL) {
        sSeenCount = 0;
        return;
    }
    if (!force && gp->retraceCount == sSeenRetrace && strncmp(gp->currentMapName, sSeenMap, sizeof(sSeenMap)) == 0) {
        return;
    }
    sSeenRetrace = gp->retraceCount;
    sSeenCount = 0;
    fw = portNpcFieldWork();
    for (i = 0; fw != NULL && fw->entries != NULL && i < fw->total && sSeenCount < SEEN; i++) {
        const NpcEntry* n = &fw->entries[i];
        const Host* h;
        if (!(n->flags & NPC_FLAG_USED) || n->poseId < 0 || (h = hostNamed(n->description)) == NULL ||
            !isToad(n->poseId)) {
            continue;
        }
        sSeen[sSeenCount].poseId = n->poseId;
        sSeen[sSeenCount].pose = animPoseGetAnimPosePtr(n->poseId);
        sSeen[sSeenCount].host = h;
        sSeen[sSeenCount].npc = n->description;
        sSeenCount++;
    }
}

/* the logs: once a room per host and look */
static char sSaidMap[16];
static unsigned sSaid[2]; /* bit per sSeen-independent host index, per look */
static const Host* sNowHost;
static const char* sNowNpc;

static void roomCheck(void) {
    if (gp != NULL && strncmp(gp->currentMapName, sSaidMap, sizeof(sSaidMap)) != 0) {
        snprintf(sSaidMap, sizeof(sSaidMap), "%s", gp->currentMapName);
        snprintf(sSeenMap, sizeof(sSeenMap), "%s", gp->currentMapName);
        sSeenRetrace = 0xFFFFFFFFu;
        sSaid[0] = sSaid[1] = 0;
    }
}

float portToadSpotsHueFor(int poseId) {
    int i, pass;
    sNowHost = NULL;
    if (!on() || poseId < 0) {
        return PORT_TOAD_SPOTS_NONE;
    }
    if (!isToad(poseId)) {
        return PORT_TOAD_SPOTS_NONE;
    }
    roomCheck();
    for (pass = 0; pass < 2; pass++) {
        refresh(pass);
        for (i = 0; i < sSeenCount; i++) {
            if (sSeen[i].poseId == poseId) {
                sNowHost = sSeen[i].host;
                sNowNpc = sSeen[i].npc;
                return sNowHost->hue;
            }
        }
    }
    return PORT_TOAD_SPOTS_NONE;
}

float portToadSpotsValueFor(void) {
    return sNowHost != NULL ? sNowHost->value : 1.0f;
}

void portToadSpotsDrawn(int remake) {
    unsigned bit;
    if (sNowHost == NULL || gp == NULL) {
        return;
    }
    bit = 1u << (unsigned)(sNowHost - kHosts);
    remake = remake != 0;
    if (sSaid[remake] & bit) {
        return;
    }
    sSaid[remake] |= bit;
    printf("[toadspots] %s in %s: spots %s (hue %+.0f), %s look\n", sNowNpc, gp->currentMapName, sNowHost->colour,
           sNowHost->hue, remake ? "remake" : "game");
    fflush(stdout);
}

int portToadSpotsShift(float* r, float* g, float* b, float hue, float value) {
    const float mx = fmaxf(*r, fmaxf(*g, *b)), mn = fminf(*r, fminf(*g, *b));
    const float d = mx - mn;
    float h, s, v = mx, c, x, m;
    if (mx <= 0.0f || d <= 0.0f) {
        return 0;
    }
    s = d / mx;
    if (mx == *r) {
        h = 60.0f * fmodf((*g - *b) / d, 6.0f);
    } else if (mx == *g) {
        h = 60.0f * ((*b - *r) / d + 2.0f);
    } else {
        h = 60.0f * ((*r - *g) / d + 4.0f);
    }
    if (h < 0.0f) {
        h += 360.0f;
    }
    /* a spot's red only: within 14 degrees of red, saturated and not dark (the face's and the vest's skin and
       browns, the white cap and the black outline all fall outside) */
    if (!((h <= 14.0f || h >= 346.0f) && s > 0.55f && v > 0.3f)) {
        return 0;
    }
    {
        /* the red's own lightness kept part way (a cyan or a yellow at the red's value reads far lighter: pastel
           under the remake's light), and its saturation lifted a little (the remake's spots are softer than the
           disc's: a turned hue read washed out) */
        const float lum0 = 0.299f * *r + 0.587f * *g + 0.114f * *b;
        h = fmodf(h + hue + 720.0f, 360.0f);
        v *= value;
        s = s + (1.0f - s) * 0.5f;
        c = v * s;
        x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
        m = v - c;
        switch ((int)(h / 60.0f)) {
        case 0: *r = c + m; *g = x + m; *b = m; break;
        case 1: *r = x + m; *g = c + m; *b = m; break;
        case 2: *r = m; *g = c + m; *b = x + m; break;
        case 3: *r = m; *g = x + m; *b = c + m; break;
        case 4: *r = x + m; *g = m; *b = c + m; break;
        default: *r = c + m; *g = m; *b = x + m; break;
        }
        {
            const float lum = 0.299f * *r + 0.587f * *g + 0.114f * *b;
            const float want = lum0 * value + (lum - lum0 * value) * 0.5f;
            if (lum > want && lum > 0.0f) {
                *r *= want / lum;
                *g *= want / lum;
                *b *= want / lum;
            }
        }
    }
    return 1;
}


/* --- the game look: a host's pose's CMPR textures --- */

static const Host* sPoseHost; /* the pose being drawn is this host's (NULL none) */

void portToadSpotsPose(const void* pose, const char* file) {
    int i, pass;
    sPoseHost = NULL;
    if (!on() || pose == NULL || file == NULL || strcmp(file, "c_kinopio") != 0) {
        return;
    }
    roomCheck();
    for (pass = 0; pass < 2; pass++) {
        refresh(pass);
        for (i = 0; i < sSeenCount; i++) {
            if ((const void*)sSeen[i].pose == pose && (const void*)animPoseGetAnimPosePtr(sSeen[i].poseId) == pose) {
                sPoseHost = sSeen[i].host;
                sNowHost = sPoseHost;
                sNowNpc = sSeen[i].npc;
                return;
            }
        }
    }
}

/* RGB565 (big-endian, as the disc's) through portToadSpotsShift; *changed set when it moved */
static unsigned shift565(unsigned c, const Host* h, int* changed) {
    float r = (float)(c >> 11 & 31) / 31.0f, g = (float)(c >> 5 & 63) / 63.0f, b = (float)(c & 31) / 31.0f;
    if (!portToadSpotsShift(&r, &g, &b, h->hue, h->value)) {
        return c;
    }
    *changed = 1;
    return ((unsigned)(r * 31.0f + 0.5f)) << 11 | ((unsigned)(g * 63.0f + 0.5f)) << 5 | (unsigned)(b * 31.0f + 0.5f);
}

/* CMPR (DXT1 blocks of 8 bytes: two RGB565 ends, then 16 two-bit picks): each end turned, the pair kept in its
 * order (c0 > c1: four colours; else three and clear), the picks remapped where they swap (as map_edits_pc.c's
 * pipe tint). Returns 1 when any block changed. */
static int tintCmpr(unsigned char* p, int size, const Host* h) {
    int at, any = 0;
    for (at = 0; at + 8 <= size; at += 8) {
        const unsigned c0 = (unsigned)p[at] << 8 | p[at + 1], c1 = (unsigned)p[at + 2] << 8 | p[at + 3];
        int changed = 0, k;
        unsigned n0 = shift565(c0, h, &changed), n1 = shift565(c1, h, &changed);
        const int four = c0 > c1;
        if (!changed) {
            continue;
        }
        any = 1;
        if (four && n0 == n1) {
            n0 = n0 < 0xFFFF ? n0 + 1 : n0;
            n1 = n0 == n1 ? n1 - 1 : n1;
        }
        if ((four && n0 < n1) || (!four && n0 > n1)) {
            const unsigned t = n0;
            n0 = n1;
            n1 = t;
            for (k = 4; k < 8; k++) {
                unsigned char bits = p[at + k], out = 0;
                int s;
                for (s = 0; s < 8; s += 2) {
                    unsigned v = (unsigned)(bits >> s) & 3;
                    v = four ? v ^ 1 : (v < 2 ? v ^ 1 : v);
                    out = (unsigned char)(out | v << s);
                }
                p[at + k] = out;
            }
        }
        p[at] = (unsigned char)(n0 >> 8);
        p[at + 1] = (unsigned char)n0;
        p[at + 2] = (unsigned char)(n1 >> 8);
        p[at + 3] = (unsigned char)n1;
    }
    return any;
}

/* the copies: a texture's own texels (to tell a reused address), its host's colour and the copy (NULL: nothing of
 * it is a spot, the texture itself); the least recently used let go */
#define TINTS 48
static struct {
    const void* data;
    int size;
    const Host* host;
    unsigned use;
    unsigned char* was;
    unsigned char* out;
} sT[TINTS];
static unsigned sUse;

const void* portToadSpotsTex(const void* data, int width, int height, int fmt) {
    int i, size, slot = -1;
    if (sPoseHost == NULL || data == NULL || fmt != 0xE /* GX_TF_CMPR */ || width <= 0 || height <= 0) {
        return data;
    }
    size = ((width + 7) & ~7) * ((height + 7) & ~7) / 2;
    for (i = 0; i < TINTS; i++) {
        if (sT[i].data == data && sT[i].size == size && sT[i].host == sPoseHost) {
            if (memcmp(sT[i].was, data, (size_t)size) == 0) {
                sT[i].use = ++sUse;
                if (sT[i].out != NULL) {
                    portToadSpotsDrawn(0);
                    return sT[i].out;
                }
                return data;
            }
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        slot = 0;
        for (i = 0; i < TINTS; i++) {
            if (sT[i].data == NULL) {
                slot = i;
                break;
            }
            if (sT[i].use < sT[slot].use) {
                slot = i;
            }
        }
    }
    free(sT[slot].was);
    free(sT[slot].out);
    sT[slot].was = (unsigned char*)malloc((size_t)size);
    sT[slot].out = (unsigned char*)malloc((size_t)size);
    sT[slot].data = NULL;
    if (sT[slot].was == NULL || sT[slot].out == NULL) {
        free(sT[slot].was);
        free(sT[slot].out);
        sT[slot].was = sT[slot].out = NULL;
        return data;
    }
    memcpy(sT[slot].was, data, (size_t)size);
    memcpy(sT[slot].out, data, (size_t)size);
    if (!tintCmpr(sT[slot].out, size, sPoseHost)) {
        free(sT[slot].out);
        sT[slot].out = NULL;
    }
    sT[slot].data = data;
    sT[slot].size = size;
    sT[slot].host = sPoseHost;
    sT[slot].use = ++sUse;
    if (sT[slot].out == NULL) {
        return data;
    }
    portToadSpotsDrawn(0);
    return sT[slot].out;
}
