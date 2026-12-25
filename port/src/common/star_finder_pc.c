/* Star Finder (port/include/port/star_finder.h): the badge, its gift at Dazzle's, the chime and its picture. */
#include "port/star_finder.h"
#include "port/badge_builder.h" /* portDecodeGameIcon */
#include "port/battlex.h"
#include "port/discover.h"
#include "port/field_click.h" /* portFieldProjectPoint */
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/ui_kit.h"
#include "data/item_data.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "win/win_main.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --- where they are (tools/port/gen_star_finder_spots.py) --- */

typedef struct Spot {
    char map[8];
    int flag;
    int sprite; /* 1 a Shine Sprite */
    short x, y, z;
} Spot;

static const Spot kSpots[] = {
#include "star_finder_spots.inc"
};
#define SPOTS (int)(sizeof(kSpots) / sizeof(kSpots[0]))

/* The chime's reach and pace, in the field's units (a room is about 1000 across; Mario about 40 tall): it starts at
   RANGE, one chime every SLOW frames, and comes faster as he nears, every FAST frames within NEAR of it. The height
   counts for half (a block over his head, a ledge's piece, are near as he stands under them). */
#define RANGE 280.0f
#define NEAR 30.0f
#define SLOW 72
#define FAST 9
#define CHIME "SFX_EVT_STARSTONE_SHINE1" /* (the Crystal Stars' twinkle; the audience's Star Power one shares it) */
#define VOL_FAR 52
#define VOL_NEAR 96
#define LIGHT 16    /* frames the picture's glow fades over, after each chime */
#define HEAD 62.0f  /* the picture over Mario's feet, in the field's units */

static int setting(const char* key, int def, int max) {
    const int* v = portSettingsDeclare(key, def, 0, max);
    return v != NULL ? *v : def;
}

int portStarFinderOn(void) {
    return setting("star_finder", 1, 1) != 0;
}

int portStarFinderWorn(void) {
    const PouchData* pouch;
    int i;
    if (!portStarFinderOn() || (pouch = pouchGetPtr()) == NULL) {
        return 0;
    }
    for (i = 0; i < (int)(sizeof(pouch->equippedBadges) / sizeof(pouch->equippedBadges[0])); i++) {
        if (pouch->equippedBadges[i] == PORT_BADGE_STAR_FINDER) {
            return 1;
        }
    }
    return 0;
}

int portStarFinderOffered(void) {
    if (!portStarFinderOn() || portStateSyncOn() || portReplayActive() || pouchGetPtr() == NULL) {
        return 0;
    }
    return pouchCheckItem(PORT_BADGE_STAR_FINDER) == 0;
}

const char* portStarFinderName(void) {
    return "Star Finder";
}

const char* portStarFinderDescription(void) {
    return "Chimes near Star Pieces and Shine Sprites not yet found.";
}

void portStarFinderFill(void) {
    ItemData* d = &itemDataTable[PORT_BADGE_STAR_FINDER];
    d->bp_cost = 1;
    d->buy_price = d->discount_price = 0;
    d->sell_price = 0;
    d->star_piece_price = 0; /* (Dazzle's gift: free, see the header) */
    d->icon_id = PORT_ICON_STAR_FINDER;
    d->type_sort_order = (s16)(itemDataTable[ITEM_HEART_FINDER].type_sort_order + 1);
    d->usable_locations = 0;
    d->battle_params = NULL;
}

/* --- its icon: Heart Finder's, in a Star Piece's gold --- */

unsigned portStarFinderIconBin(unsigned iconId) {
    return iconId == PORT_ICON_STAR_FINDER ? (unsigned)itemDataTable[ITEM_HEART_FINDER].icon_id : iconId;
}

/* the hue of an RGB pixel turned by turn degrees, its lightness and colourfulness kept (HSV) */
static void turnHue(unsigned char* p, float turn) {
    const float r = p[0] / 255.0f, g = p[1] / 255.0f, b = p[2] / 255.0f;
    const float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    const float c = mx - mn;
    float h, f, x, rr, gg, bb;
    if (c < 0.08f || mx <= 0.0f) {
        return; /* (the badge's grey rim and its white shine stay as they are) */
    }
    if (mx == r) {
        h = fmodf((g - b) / c, 6.0f);
    } else if (mx == g) {
        h = (b - r) / c + 2.0f;
    } else {
        h = (r - g) / c + 4.0f;
    }
    h = h * 60.0f + turn;
    while (h < 0.0f) {
        h += 360.0f;
    }
    h = fmodf(h, 360.0f);
    f = h / 60.0f;
    x = c * (1.0f - fabsf(fmodf(f, 2.0f) - 1.0f));
    rr = gg = bb = 0.0f;
    switch ((int)f) {
    case 0: rr = c; gg = x; break;
    case 1: rr = x; gg = c; break;
    case 2: gg = c; bb = x; break;
    case 3: gg = x; bb = c; break;
    case 4: rr = x; bb = c; break;
    default: rr = c; bb = x; break;
    }
    p[0] = (unsigned char)((rr + mx - c) * 255.0f + 0.5f);
    p[1] = (unsigned char)((gg + mx - c) * 255.0f + 0.5f);
    p[2] = (unsigned char)((bb + mx - c) * 255.0f + 0.5f);
}

const void* portStarFinderIcon(unsigned iconId, const void* gameTex, int gameFmt, int gameW, int gameH, int* w,
                               int* h) {
    enum { MAX = 128 };
    static unsigned char sRgba[MAX * MAX * 4], sTex[MAX * MAX * 4];
    static const void* sFrom;
    static int sW, sH, sOk;
    int x, y;
    if (iconId != PORT_ICON_STAR_FINDER || gameTex == NULL || gameW <= 0 || gameH <= 0 || gameW > MAX ||
        gameH > MAX || (gameW & 3) != 0 || (gameH & 3) != 0) {
        return NULL;
    }
    if (sFrom != gameTex || sW != gameW || sH != gameH) {
        sFrom = gameTex;
        sW = gameW;
        sH = gameH;
        sOk = portDecodeGameIcon(gameTex, gameFmt, gameW, gameH, sRgba);
        if (sOk) {
            /* the heart's red turned to a Star Piece's gold (red 0 degrees to about 48), then GX RGBA8's 4x4 tiles
               (AR then GB) */
            for (y = 0; y < gameH; y++) {
                for (x = 0; x < gameW; x++) {
                    unsigned char* p = sRgba + ((size_t)y * gameW + x) * 4;
                    const int t = (y & 3) * 4 + (x & 3);
                    unsigned char* tile = sTex + ((size_t)(y >> 2) * (gameW / 4) + (x >> 2)) * 64;
                    turnHue(p, 48.0f);
                    tile[t * 2] = p[3];
                    tile[t * 2 + 1] = p[0];
                    tile[32 + t * 2] = p[1];
                    tile[32 + t * 2 + 1] = p[2];
                }
            }
        }
    }
    if (!sOk) {
        return NULL;
    }
    *w = gameW;
    *h = gameH;
    return sTex;
}

/* --- the chime --- */

/* the field is Mario's: no scene, message, menu or battle */
static int fieldFree(void) {
    return gp != NULL && seqGetSeq() == SEQ_GAME && !gp->inBattle && marioGetPtr() != NULL && marioChkCtrl() &&
           marioChkKey() && marioStGetSystemLevel() == 0 && !winCheck();
}

/* the nearest spot of this room not found yet, within RANGE: its index, and its distance; -1 none */
static int nearest(const Vec* at, float* dist) {
    int i, best = -1;
    float bestD = RANGE;
    for (i = 0; i < SPOTS; i++) {
        const Spot* s = &kSpots[i];
        float dx, dy, dz, d;
        /* (the room's name without a variant's suffix: rsh_03_a) */
        if (strncmp(gp->currentMapName, s->map, 6) != 0 || swGet(s->flag)) {
            continue;
        }
        dx = at->x - s->x;
        dy = (at->y - s->y) * 0.5f;
        dz = at->z - s->z;
        d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    *dist = bestD;
    return best;
}

static void testWear(void) {
    static int sTested;
    const char* test;
    PouchData* pouch = pouchGetPtr();
    int i;
    if (sTested) {
        return;
    }
    sTested = 1;
    test = getenv("TTYD_STAR_FINDER");
    if (test == NULL || strncmp(test, "wear", 4) != 0) {
        return;
    }
    if (pouchCheckItem(PORT_BADGE_STAR_FINDER) == 0) {
        pouchGetItem(PORT_BADGE_STAR_FINDER);
    }
    for (i = 0; i < (int)(sizeof(pouch->equippedBadges) / sizeof(pouch->equippedBadges[0])); i++) {
        if (pouch->badges[i] == PORT_BADGE_STAR_FINDER && pouch->equippedBadges[i] == 0) {
            pouch->equippedBadges[i] = PORT_BADGE_STAR_FINDER; /* (its own list slot: the lists pair) */
            break;
        }
    }
    printf("[star finder] test: the badge put on\n");
    fflush(stdout);
}

void portStarFinderFrame(void) {
    static int sWait, sLight, sSpot = -1, sWorn = -1, sDrawSprite;
    static unsigned sFoundSeen[(SPOTS + 31) / 32];
    const MarioWork* mario;
    float dist;
    int spot;
    if (seqGetSeq() != SEQ_GAME || pouchGetPtr() == NULL || gp == NULL) {
        sSpot = -1;
        sLight = 0;
        return;
    }
    testWear();
    {
        static int sHad = -1;
        const int had = pouchCheckItem(PORT_BADGE_STAR_FINDER) > 0;
        if (had != sHad) {
            if (sHad == 0 && had) {
                printf("[star finder] in the pouch\n"); /* (Dazzle's gift, or the test's) */
                fflush(stdout);
            }
            sHad = had;
        }
    }
    if (portStarFinderOffered()) {
        portDiscoverReady("star_finder");
    }
    {
        const int worn = portStarFinderWorn();
        if (worn != sWorn) {
            if (sWorn >= 0 || worn) {
                printf("[star finder] %s\n", worn ? "worn" : "taken off");
                fflush(stdout);
            }
            if (worn) {
                portDiscoverUsed("star_finder");
            }
            sWorn = worn;
        }
        if (!worn) {
            sSpot = -1;
            sLight = 0;
            return;
        }
    }
    /* one found while it chimed: said once, silent from then on (the flag is the place's, in the randomizer too) */
    if (sSpot >= 0 && swGet(kSpots[sSpot].flag) && !(sFoundSeen[sSpot / 32] & (1u << (sSpot % 32)))) {
        sFoundSeen[sSpot / 32] |= 1u << (sSpot % 32);
        printf("[star finder] found: GSWF %d in %s, silent\n", kSpots[sSpot].flag, kSpots[sSpot].map);
        fflush(stdout);
    }
    mario = marioGetPtr();
    if (!fieldFree()) {
        if (sLight > 0) {
            sLight--;
        }
        return;
    }
    spot = nearest(&mario->position, &dist);
    if (spot != sSpot) {
        if (spot >= 0) {
            printf("[star finder] near: GSWF %d in %s (a %s), %d units\n", kSpots[spot].flag, kSpots[spot].map,
                   kSpots[spot].sprite ? "Shine Sprite" : "Star Piece", (int)dist);
        } else if (sSpot >= 0) {
            printf("[star finder] nothing near: silent\n");
        }
        fflush(stdout);
        sSpot = spot;
        sWait = 0; /* (a new one: its first chime at once) */
    }
    if (spot < 0) {
        if (sLight > 0) {
            sLight--;
        }
    } else {
        const float t = dist <= NEAR ? 0.0f : (dist - NEAR) / (RANGE - NEAR); /* 0 at it, 1 at the edge */
        if (sWait > 0) {
            sWait--;
        }
        if (sWait == 0) {
            const int vol = VOL_NEAR + (int)((VOL_FAR - VOL_NEAR) * t);
            static int sChimes, sLogged = -100;
            psndSFXOnVol(CHIME, (u8)vol);
            sWait = FAST + (int)((SLOW - FAST) * t);
            sLight = LIGHT;
            sDrawSprite = kSpots[spot].sprite;
            /* (the first few, then each change of pace: nearer, faster) */
            if (sChimes++ < 3 || sWait <= sLogged - 4 || sWait >= sLogged + 4) {
                sLogged = sWait;
                printf("[star finder] chime: GSWF %d, %d units, next in %d frames\n", kSpots[spot].flag, (int)dist,
                       sWait);
                fflush(stdout);
            }
        } else if (sLight > 0) {
            sLight--;
        }
    }
    /* the picture over Mario's head: steady while one is near, its glow lit at each chime and fading */
    if (sSpot >= 0 || sLight > 0) {
        Vec head = mario->position;
        float gx, gy;
        head.y += HEAD;
        if (portFieldProjectPoint(&head, &gx, &gy)) {
            const float lit = (float)sLight / (float)LIGHT;
            const int icon = itemDataTable[sDrawSprite ? ITEM_SHINE_SPRITE : ITEM_STAR_PIECE].icon_id;
            const float a = sSpot >= 0 ? 0.75f + 0.25f * lit : lit;
            if (lit > 0.0f) {
                portUiPostGlow("starfinder", gx, gy, 46.0f + 22.0f * lit, portUiFade(0xFFE890FFu, 0.85f * lit));
            }
            portUiPostIcon("starfinder", gx, gy, icon, 0.42f, (unsigned)(255.0f * a + 0.5f));
        }
    }
}
