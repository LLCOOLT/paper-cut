/* Peach's ponytail (port/include/port/peach_hair.h, GitHub issue #146): the Wardrobe's Hairstyle row, from her own
 * model's after-shower data. Both backends (the tests run it headless too). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dolphin/types.h>
#include "port/peach_hair.h"
#include "port/cosmetics.h"
#include "port/platform.h"
#include "port/settings.h"
#include "driver/animdrv.h"

static int* setting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("peach_ponytail", 0, 0, 1);
    }
    return sOn;
}

int portPeachPonytailOn(void) {
    int* on = setting();
    return on != NULL && *on != 0;
}

void portPeachPonytailSet(int on) {
    int* s = setting();
    if (s == NULL) {
        return;
    }
    *s = on != 0;
    portSettingsSave();
    printf("[peach_hair] hairstyle %s\n", on ? "Ponytail" : "Original");
    fflush(stdout);
}

/* (Aurora's, port/settings/features/cosmetics.cpp: online looks; none on headless) */
__attribute__((weak)) int portCosmeticsSlotPlayer(int slot) {
    (void)slot;
    return 0;
}
__attribute__((weak)) int portCosmeticsPonytailOf(int player) {
    (void)player;
    return 0;
}

/* whose hairstyle the poses stepped now wear: 0 this screen's world's, 1-4 another player's own (their ghost) */
static int sPlayer;

void portPeachHairPlayerBegin(int player) {
    sPlayer = player > 0 ? player : 0;
}

void portPeachHairPlayerEnd(void) {
    sPlayer = 0;
}

/* wanted now: Ponytail as the player who plays her here chose it (this player's setting, or, playing together,
   the one who plays Peach's: their look's) */
static int wanted(void) {
    int player = sPlayer;
    if (player == 0) {
        player = portCosmeticsSlotPlayer(PORT_COSMETIC_PEACH_HAIR);
    }
    return player > 0 ? portCosmeticsPonytailOf(player) != 0 : portPeachPonytailOn();
}

/* her plain stand, idle, walk and run, and their after-shower twins (from behind her talk too: the game's back
 * view of it is the same pose but for the hair) */
static const char* const kAlias[][2] = {
    {"P_Z_1", "P_Z_2"},   {"P_S_1", "P_S_2"},   {"P_W_1", "P_W_2"},   {"P_R_1", "P_R_2"},
    {"P_Z_1R", "P_Z_2R"}, {"P_S_1R", "P_S_2R"}, {"P_W_1R", "P_W_2R"}, {"P_R_1R", "P_R_2R"}, {"P_T_1R", "P_T_2R"},
};
#define ALIASES ((int)(sizeof(kAlias) / sizeof(kAlias[0])))

/* each of her models in memory: whether it's her back view, the after-shower hair's parts (P_Z_2's first key:
 * shown or hidden), and the parts that set says anything about (any of the five's first key) */
#define MODELS 8
#define PARTS 8
#define TOUCHED 16
typedef struct HairModel {
    const AnimationPoseData* data;
    s32 animCount;
    int rear;
    int parts;
    s32 partVis[PARTS];
    s8 partAdd[PARTS];
    int touched;
    s32 touchVis[TOUCHED];
    s8* touches; /* per animation: -1 not looked at yet, 0 or 1 */
    u8* logged;  /* per animation: said in the log */
} HairModel;
static HairModel sModels[MODELS];
static int sModelNext;

static s32 findAnim(const AnimationPoseData* d, const char* name) {
    s32 i;
    for (i = 0; i < d->animCount; i++) {
        if (strcmp(d->anims[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static int isHers(const AnimationPoseData* d, int* rear) {
    const char* n = d->fileName;
    if (!strcmp(n, "c_peach") || !strcmp(n, "c_peach_pc")) {
        *rear = 0;
        return 1;
    }
    if (!strcmp(n, "c_peach_r") || !strcmp(n, "c_peach_r_pc")) {
        *rear = 1;
        return 1;
    }
    return 0;
}

/* an animation's first key's visibility changes, as (part, added) pairs; how many */
static int firstKeyVis(const AnimationPoseData* d, s32 anim, s32* vis, s8* add, int max) {
    const AnimData* a;
    const AnimKeyframe* kf;
    const u8* p;
    s32 idx = 0, j;
    int n = 0;
    if (anim < 0 || (a = d->anims[anim].data) == NULL || a->keyframeCount <= 0) {
        return 0;
    }
    kf = &a->keyframes[0];
    p = a->visDeltas + kf->visStart * 2;
    for (j = 0; j < kf->visCount && n < max; j++, p += 2) {
        idx += p[0];
        if (idx >= 0 && (u32)idx < d->bufferVisibilityNum) {
            vis[n] = idx;
            add[n] = (s8)p[1];
            n++;
        }
    }
    return n;
}

static HairModel* model(const AnimationPoseData* d) {
    HairModel* m;
    int i, rear, k;
    static const char* const kSet[2][5] = {{"P_Z_2", "P_S_2", "P_W_2", "P_R_2", "P_T_2"},
                                           {"P_Z_2R", "P_S_2R", "P_W_2R", "P_R_2R", "P_T_2R"}};
    if (d == NULL || !isHers(d, &rear)) {
        return NULL;
    }
    for (i = 0; i < MODELS; i++) {
        if (sModels[i].data == d && sModels[i].animCount == d->animCount && sModels[i].rear == rear) {
            return sModels[i].parts > 0 ? &sModels[i] : NULL;
        }
    }
    m = &sModels[sModelNext];
    sModelNext = (sModelNext + 1) % MODELS;
    free(m->touches);
    free(m->logged);
    memset(m, 0, sizeof(*m));
    m->data = d;
    m->animCount = d->animCount;
    m->rear = rear;
    m->parts = firstKeyVis(d, findAnim(d, kSet[rear][0]), m->partVis, m->partAdd, PARTS);
    for (k = 0; k < 5; k++) {
        s32 vis[PARTS];
        s8 add[PARTS];
        const int n = firstKeyVis(d, findAnim(d, kSet[rear][k]), vis, add, PARTS);
        for (i = 0; i < n; i++) {
            int j, seen = 0;
            for (j = 0; j < m->touched; j++) {
                seen |= m->touchVis[j] == vis[i];
            }
            if (!seen && m->touched < TOUCHED) {
                m->touchVis[m->touched++] = vis[i];
            }
        }
    }
    m->touches = (s8*)malloc((size_t)(d->animCount > 0 ? d->animCount : 1));
    m->logged = (u8*)calloc((size_t)(d->animCount > 0 ? d->animCount : 1), 1);
    if (m->touches != NULL) {
        memset(m->touches, -1, (size_t)(d->animCount > 0 ? d->animCount : 1));
    }
    printf("[peach_hair] %s: the ponytail is %d part(s) of %s, %d its set touches\n", d->fileName, m->parts,
           kSet[rear][0], m->touched);
    fflush(stdout);
    return m->parts > 0 ? m : NULL;
}

/* does animation a set any of the hair's parts itself (then it's left as it is) */
static int touchesHair(HairModel* m, s32 a) {
    const AnimData* ad;
    s32 k, j;
    if (m->touches != NULL && m->touches[a] >= 0) {
        return m->touches[a];
    }
    ad = m->data->anims[a].data;
    if (ad == NULL) {
        return 1;
    }
    {
        int hit = 0;
        for (k = 0; k < ad->keyframeCount && !hit; k++) {
            const AnimKeyframe* kf = &ad->keyframes[k];
            const u8* p = ad->visDeltas + kf->visStart * 2;
            s32 idx = 0;
            for (j = 0; j < kf->visCount && !hit; j++, p += 2) {
                int t;
                idx += p[0];
                for (t = 0; t < m->touched; t++) {
                    hit |= m->touchVis[t] == idx;
                }
            }
        }
        if (m->touches != NULL) {
            m->touches[a] = (s8)hit;
        }
        return hit;
    }
}

/* the poses playing an after-shower animation because of the setting (not because the game asked for it) */
#define ALIASED 32
static struct {
    const void* pose;
    const AnimationPoseData* data;
    s32 anim;
} sAliased[ALIASED];

static int aliasedSlot(const void* pose) {
    int i;
    for (i = 0; i < ALIASED; i++) {
        if (sAliased[i].pose == pose) {
            return i;
        }
    }
    return -1;
}

static const char* aliasOf(const char* name) {
    int i;
    for (i = 0; i < ALIASES; i++) {
        if (strcmp(name, kAlias[i][0]) == 0) {
            return kAlias[i][1];
        }
    }
    return NULL;
}

static const char* plainOf(const char* name) {
    int i;
    for (i = 0; i < ALIASES; i++) {
        if (strcmp(name, kAlias[i][1]) == 0) {
            return kAlias[i][0];
        }
    }
    return NULL;
}

static void logOnce(HairModel* m, s32 a, const char* what) {
    if (m->logged == NULL || a < 0 || a >= m->animCount || m->logged[a]) {
        return;
    }
    m->logged[a] = 1;
    printf("[peach_hair] ponytail on %s %s: %s\n", m->data->fileName, m->data->anims[a].name, what);
    fflush(stdout);
}

const char* portPeachHairAlias(void* pose, const void* file, const char* name) {
    const AnimationPoseData* d = (const AnimationPoseData*)file;
    HairModel* m;
    const char* to;
    s32 a;
    int s;
    /* (a paper pose's name is its animation's index, not a string) */
    if (name == NULL || (uintptr_t)name < 0x10000 || name[0] != 'P' || (m = model(d)) == NULL) {
        return name;
    }
    if ((s = aliasedSlot(pose)) >= 0) {
        sAliased[s].pose = NULL;
    }
    if (!wanted() || (to = aliasOf(name)) == NULL || (a = findAnim(d, to)) < 0) {
        return name;
    }
    if ((s = aliasedSlot(NULL)) < 0) {
        static int sNext;
        s = sNext;
        sNext = (sNext + 1) % ALIASED;
    }
    sAliased[s].pose = pose;
    sAliased[s].data = d;
    sAliased[s].anim = a;
    logOnce(m, a, "her own after-shower animation, her smile and blush");
    return to;
}

/* each pose's hairstyle as last stepped (another player's Peach wears theirs) */
#define POSES 1024
static u8 sPoseOn[POSES];

int portPeachHairPoseOn(int poseId) {
    return poseId >= 0 && poseId < POSES ? sPoseOn[poseId] : wanted();
}

void portPeachHairPose(int poseId, void* posePtr, const void* file) {
    const AnimationPoseData* d = (const AnimationPoseData*)file;
    AnimationPose* pose = (AnimationPose*)posePtr;
    HairModel* m = model(d);
    const int on = m != NULL && wanted();
    s32 a;
    int s, aliased, i;
    if (poseId >= 0 && poseId < POSES) {
        sPoseOn[poseId] = (u8)on;
    }
    if (m == NULL || pose == NULL || (a = pose->animId) < 0 || a >= d->animCount) {
        return;
    }
    s = aliasedSlot(pose);
    aliased = s >= 0 && sAliased[s].data == d && sAliased[s].anim == a;
    if (!portInterpInBetween()) {
        /* the setting changed under a plain or after-shower animation of ours: the other one, from the next step */
        const char* name = d->anims[a].name;
        if (on && !aliased && aliasOf(name) != NULL) {
            animPoseSetAnim(poseId, name, FALSE);
            return;
        }
        if (!on && aliased && plainOf(name) != NULL) {
            animPoseSetAnim(poseId, plainOf(name), FALSE);
            return;
        }
    }
    if (aliased) {
        /* her after-shower animation as the game has it, smile and blush included: its first key's face textures are
           left as the animation set them */
        return;
    }
    if (pose->groupVisibility == NULL || d->groupVisibility == NULL || touchesHair(m, a)) {
        return;
    }
    /* her long hair hidden and the ponytail shown as the after-shower set does, or (Original) as the model has them:
       this animation never sets those parts, so the model's own value is what it shows */
    for (i = 0; i < m->parts; i++) {
        const s32 v = m->partVis[i];
        pose->groupVisibility[v] = (s8)(d->groupVisibility[v] + (on ? m->partAdd[i] : 0));
    }
    if (on) {
        logOnce(m, a, "the ponytail's parts over this animation");
    }
}
