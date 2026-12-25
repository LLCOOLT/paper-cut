/* Play as from Super Paper Mario's sprites (port/include/port/spm_playas.h, docs/PLAY_AS.md). The pick's SPM
 * model is read from the linked disc the first time it is asked for, its recipe's animations made on it
 * (port/src/common/anim_recipe_pc.c; the tables: tools/port/spm_playas.py), the gear SPM hides from its code
 * hidden (spm_models_pc.c portSpmModelHideGear), checked (anim_check.h) and handed to the game as a/spm_pc_<model>
 * with its texture a/spm_pc_<texture>-, as the other SPM models are. Both backends. */
#include "port/spm_playas.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include <dolphin/dvd.h>
#include "port/anim_check.h"
#include "port/anim_recipe.h"
#include "port/bg_write.h" /* (portLogFlushSoon) */
#include "port/char_pack.h"
#include "port/cosmetics.h"
#include "port/costume.h"
#include "port/gameplus.h"
#include "port/luigi.h"
#include "port/mods.h"
#include "port/peach_hair.h"
#include "port/play_as_picks.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/tr.h"
#include "port/ui_kit.h"

#include "spm_playas_luigi.inc"
#include "spm_playas_peach.inc"
#include "spm_playas_bowser.inc"

#define MODEL_MAX (8u << 20)

/* per pick (PORT_PLAY_AS_LUIGI .. BOWSER): its recipe, the file the game is handed, and its size beside the TTYD
 * model's (standing heights measured on the US discs: c_luigi 24.25 / p_luigi 23.5, c_peach 27.0 / p_peach 27.25,
 * c_koopa 43.25 / p_kuppa 37.0) */
static const struct {
    const PortRecipe* recipe;
    const char* as[3]; /* per hammer rank (Luigi's swings: his model with the hammer of each; else one) */
    float scale;
} kPicks[PORT_PLAY_AS_COUNT] = {
    {NULL, {NULL, NULL, NULL}, 1.0f},
    {&kSpmLuigiRecipe, {"spm_pc_p_luigi", "spm_pc_p_luigi_s", "spm_pc_p_luigi_u"}, 1.032f},
    {&kSpmPeachRecipe, {"spm_pc_p_peach", NULL, NULL}, 0.991f},
    {&kSpmBowserRecipe, {"spm_pc_p_kuppa", NULL, NULL}, 1.169f},
};

static uint32_t be32(const uint8_t* p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* SPM's hammer drawings in Luigi's texture (p_luigi-: three 96x136 CMPR pictures, two turned and one face on) and
 * the TTYD hammer of each rank put in their places (the player's TTYD disc's a_mario-: wooden, Super, Ultra, four
 * angles each from 19, the same size and format), so his swings carry the hammer he has */
#define HAMMER_FIRST 24
#define HAMMER_COUNT 3
#define MARIO_HAMMER_FIRST 19
#define CMPR_96x136 (96u * 136u / 2u)

/* the hammer rank's index (0 wooden, 1 Super, 2 Ultra) */
static int hammerRank(void) {
    const int lv = pouchGetHammerLv();
    return lv >= 3 ? 2 : lv == 2 ? 1 : 0;
}

/* image i of a TPL: its pixels' offset, 0 if it isn't a 96x136 CMPR picture inside the file */
static uint32_t tplImage(const uint8_t* t, size_t size, uint32_t i) {
    uint32_t n, table, head, at;
    if (size < 12) {
        return 0;
    }
    n = be32(t + 4), table = be32(t + 8);
    if (i >= n || (uint64_t)table + 8u * (i + 1) > size) {
        return 0;
    }
    head = be32(t + table + 8 * i);
    if ((uint64_t)head + 12 > size) {
        return 0;
    }
    at = be32(t + head + 8);
    if (t[head] != 0 || t[head + 1] != 136 || t[head + 2] != 0 || t[head + 3] != 96 || be32(t + head + 4) != 14 ||
        (uint64_t)at + CMPR_96x136 > size) {
        return 0;
    }
    return at;
}

static uint8_t* readDisc(const char* path, uint32_t* size) {
    DVDFileInfo info;
    uint8_t* data;
    uint32_t len;
    if (!DVDOpen(path, &info)) {
        return NULL;
    }
    *size = info.length;
    len = (*size + 31) & ~31u;
    data = malloc(len);
    if (data != NULL && DVDReadPrio(&info, data, (s32)len, 0, 2) < 0) {
        free(data);
        data = NULL;
    }
    DVDClose(&info);
    return data;
}

/* tex (SPM's texture, a copy) with rank's TTYD hammer in its hammer's places; 1 done */
static int hammerOf(uint8_t* tex, size_t size, const uint8_t* mt, uint32_t mtSize, int rank) {
    uint32_t k;
    for (k = 0; k < HAMMER_COUNT; k++) {
        const uint32_t to = tplImage(tex, size, HAMMER_FIRST + k);
        const uint32_t from = tplImage(mt, mtSize, MARIO_HAMMER_FIRST + 4u * (uint32_t)rank + k);
        if (to == 0 || from == 0) {
            return 0;
        }
        memcpy(tex + to, mt + from, CMPR_96x136);
    }
    return 1;
}

/* made this run: 0 not tried, 1 made, -1 failed (logged once; the TTYD model as before). Not game state. */
static int sMade[PORT_PLAY_AS_COUNT] PORT_HOST_DATA;

static int* setting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("spm_playas", 0, 0, 1);
    }
    return sOn;
}

/* the recipe's own animations are checked strictly (anim_check.h) */
static int ours(const char* name, void* user) {
    return portAnimRecipeHas((const PortRecipe*)user, name);
}

static uint8_t* loadModel(const char* model, uint32_t* size) {
    char path[64];
    size_t n = 0;
    uint8_t* d;
    snprintf(path, sizeof(path), "a/%s", model);
    d = (uint8_t*)portSpmLoad(path, MODEL_MAX, &n);
    *size = (uint32_t)n;
    return d;
}

static int make(int chr) {
    const PortRecipe* r = kPicks[chr].recipe;
    uint8_t *m, *t = NULL, *out = NULL;
    uint32_t mSize = 0, outSize = 0;
    size_t tSize = 0;
    char why[200], path[96], tex[64], ourTex[80];
    m = loadModel(r->model, &mSize);
    if (m == NULL || mSize < 0x1B0) {
        printf("[spm-playas] no a/%s on the linked disc: %s stays as before\n", r->model, portPickName(chr, 0, 0, 0));
        free(m);
        return 0;
    }
    snprintf(tex, sizeof(tex), "%.63s", (const char*)m + 0x44);
    snprintf(path, sizeof(path), "a/%s-", tex);
    t = (uint8_t*)portSpmLoad(path, MODEL_MAX, &tSize);
    portAnimRecipeSetLoader(loadModel);
    if (t == NULL) {
        printf("[spm-playas] no %s on the linked disc: %s stays as before\n", path, portPickName(chr, 0, 0, 0));
    } else if (!portAnimRecipeMake(m, mSize, r, kPicks[chr].as[0], &out, &outSize, why, sizeof(why))) {
        printf("[spm-playas] couldn't make %s's model (%s): %s stays as before\n", r->model, why,
               portPickName(chr, 0, 0, 0));
    } else {
        portSpmModelHideGear(out, outSize);
        if (!portAnimCheckModel(out, outSize, ours, (void*)r, why, sizeof(why))) {
            printf("[spm-playas] %s's model fails its check (%s): %s stays as before\n", r->model, why,
                   portPickName(chr, 0, 0, 0));
        } else {
            /* each file (Luigi's: one per hammer rank), its texture's name made ours too, so a mod's or the disc's
               own a/<texture>- is never taken for it */
            uint32_t mtSize = 0;
            uint8_t* mt = kPicks[chr].as[1] != NULL ? readDisc("a/a_mario-", &mtSize) : NULL;
            int rank;
            for (rank = 0; rank < 3 && kPicks[chr].as[rank] != NULL; rank++) {
                uint8_t* tr = (uint8_t*)malloc(tSize);
                if (tr == NULL) {
                    break;
                }
                memcpy(tr, t, tSize);
                if (mt != NULL && !hammerOf(tr, tSize, mt, mtSize, rank)) {
                    printf("[spm-playas] %s's hammer pictures aren't where they're looked for: SPM's own hammer\n",
                           r->model);
                }
                snprintf(ourTex, sizeof(ourTex), "spm_pc_%.50s%s", tex, rank == 0 ? "" : rank == 1 ? "_s" : "_u");
                memset(out + 0x44, 0, 64);
                memcpy(out + 0x44, ourTex, strlen(ourTex));
                memset(out + 0x4, 0, 64);
                memcpy(out + 0x4, kPicks[chr].as[rank], strlen(kPicks[chr].as[rank]));
                snprintf(path, sizeof(path), "/a/%s", kPicks[chr].as[rank]);
                portModsSetHostFile(path, out, outSize);
                snprintf(path, sizeof(path), "/a/%s-", ourTex);
                portModsSetHostFile(path, tr, tSize);
                free(tr);
            }
            free(mt);
#ifdef TTYD_BACKEND_AURORA
            portModsHostFilesApply();
#endif
            printf("[spm-playas] %s drawn from Super Paper Mario's a/%s: %d animations of Mario's made, %u in all\n",
                   portPickName(chr, 0, 0, 0), r->model, r->nAnims, be32(out + 0x148));
            fflush(stdout);
            free(out);
            free(t);
            free(m);
            return 1;
        }
    }
    fflush(stdout);
    free(out);
    free(t);
    free(m);
    return 0;
}

/* the pick's looks are its own (SPM's model has none of the Wardrobe's colours, costumes or packs): "" so, else
 * what isn't (the log's) */
static const char* notPlain(int chr) {
    int s;
    if (portPlayAsLook() != chr) {
        return "a character pack";
    }
    if (portCostumeCurrent() != 0) {
        return "a costume";
    }
    if (chr == PORT_PLAY_AS_PEACH && portPeachPonytailOn()) {
        return "Peach's ponytail";
    }
#ifdef TTYD_BACKEND_AURORA /* (the Wardrobe's colours are drawn on Aurora only: cosmetics.cpp) */
    if (portCosmeticsLookOf(chr) > 0) {
        return "a Wardrobe look"; /* (0: Original; -1 Peach's and Bowser's, who have none) */
    }
    for (s = 0; s < portCosmeticsSlotCount(); s++) {
        /* (an outline's Auto, its default, is the game's own line) */
        if (portCosmeticsSlotPick(s) == chr && portCosmeticsChoice(s) != 0 &&
            portCosmeticsChoice(s) != PORT_COSMETIC_AUTO) {
            return "a Wardrobe colour";
        }
    }
#else
    (void)s;
#endif
    return "";
}

static int plainLooks(int chr) {
    static char sLast[PORT_PLAY_AS_COUNT][24] PORT_HOST_DATA; /* (a log: once per change) */
    const char* why = notPlain(chr);
    if (strcmp(sLast[chr], why) != 0) {
        snprintf(sLast[chr], sizeof(sLast[chr]), "%s", why);
        if (why[0] != '\0') {
            printf("[spm-playas] %s keeps the usual sprites: %s\n", portPickName(chr, 0, 0, 0), why);
            fflush(stdout);
        }
    }
    return why[0] == '\0';
}

const char* portSpmPlayAsModel(int chr) {
    if (chr <= PORT_PLAY_AS_MARIO || chr >= PORT_PLAY_AS_COUNT || !*setting() || !portSpmLinked() ||
        !plainLooks(chr)) {
        return NULL;
    }
    if (sMade[chr] == 0) {
        sMade[chr] = make(chr) ? 1 : -1;
    }
    return sMade[chr] > 0 ? portSpmPlayAsFile(chr) : NULL;
}

const char* portSpmPlayAsFile(int chr) {
    int rank;
    if (chr <= PORT_PLAY_AS_MARIO || chr >= PORT_PLAY_AS_COUNT) {
        return NULL;
    }
    rank = kPicks[chr].as[1] != NULL ? hammerRank() : 0;
    return kPicks[chr].as[rank];
}

float portSpmPlayAsScale(int chr) {
    return chr > PORT_PLAY_AS_MARIO && chr < PORT_PLAY_AS_COUNT ? kPicks[chr].scale : 1.0f;
}

const char* portSpmPlayAsMoment(int where, const char* mario) {
    BattleWork* wp = _battleWorkPointer;
    BattleUnit* u;
    if (where != PORT_LUIGI_BATTLE || mario == NULL || wp == NULL || gp == NULL || !gp->inBattle) {
        return NULL;
    }
    /* burned and standing (Mario stands as ever: the game has no pose of his for it): SPM's hot-footed hop */
    if (strcmp(mario, "M_S_1") != 0 && strcmp(mario, "M_S_3") != 0) {
        return NULL;
    }
    u = BattleGetMarioPtr(wp);
    return u != NULL && u->burnTurns > 0 ? "SPM_BURN" : NULL;
}

void portSpmPlayAsFrame(void) {
    enum { QUIET = 90, SHOWN = 360 };
    static int* sTold;
    static int sQuiet, sLeft;
    const int chr = portPlayAs();
    if (sTold == NULL) {
        sTold = portSettingsDeclare("spm_playas_told", 0, 0, 1);
    }
    if (sLeft == 0) {
        if (*sTold || gp == NULL || gp->inBattle || !portPartnerWheelFieldFree() || portReplayActive() ||
            portSpmPlayAsModel(chr) == NULL) {
            sQuiet = 0;
            return;
        }
        if (++sQuiet < QUIET) {
            return;
        }
        *sTold = 1;
        portSettingsSave();
        sLeft = SHOWN;
        printf("[spm-playas] notice: %s moves as in Super Paper Mario\n", portPickName(chr, 0, 0, 0));
        fflush(stdout);
    }
    if (gp != NULL && !gp->inBattle) {
        sLeft--;
        /* ("Mario" there is the pick's name in every language: Play as's swap of Paper Cut's own texts, tr.cpp;
           "Super Paper Mario" keeps its, a title) */
        char line[320];
        /* (two texts: the second names the Play as row, whose name keeps Mario's, tr.cpp's keepsMario) */
        snprintf(line, sizeof(line), "%s %s", portTrGame("Mario now moves as in your Super Paper Mario."),
                 portTrGame("Its sprites: Settings, Adventure, Style and hero, Play as."));
        portUiPostNotice("spm_playas", PORT_UI_AT_TOP, 0, line);
    }
}
