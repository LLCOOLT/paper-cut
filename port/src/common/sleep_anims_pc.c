/* The added partners asleep: what they share (port/include/port/sleep_anims.h). */
#include "port/sleep_anims.h"

#include <stdio.h>
#include <string.h>

#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "driver/animdrv.h"
#include "driver/seqdrv.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mariost.h"
#include "mot/mot_stay.h"
#include "party.h"
#include "port/superluigi.h"

int portSleepMarioDeep(void) {
    return marioGetPtr() != NULL && marioChkDeepSleep() == TRUE;
}

int portSleepPoseName(const char* anim) {
    const char* u;
    if (anim == NULL || anim[0] == '\0') {
        return 0;
    }
    u = strchr(anim, '_');
    /* (a model's own name, "N_1"; else the letter after its prefix, "PKR_N_1") */
    return u == NULL ? 0 : u - anim == 1 ? anim[0] == 'N' : u[1] == 'N';
}

void portSleepSaid(const char* name, int battle, const char* what) {
    static char sSaid[24][40];
    static int sCount;
    char key[40];
    int i;
    snprintf(key, sizeof(key), "%d%s", battle ? 1 : 0, name != NULL ? name : "?");
    for (i = 0; i < sCount; i++) {
        if (strcmp(sSaid[i], key) == 0) {
            return;
        }
    }
    if (sCount < 24) {
        snprintf(sSaid[sCount++], sizeof(sSaid[0]), "%s", key);
    }
    printf("[sleep] %s asleep (%s): %s\n", name != NULL ? name : "?", battle ? "battle" : "field",
           what != NULL ? what : "?");
    fflush(stdout);
}

/* the animation a pose plays now: its name ("" none) */
static const char* playing(int poseId) {
    const AnimTableEntry* a;
    if (poseId < 0 || animPoseGetAnimPosePtr(poseId) == NULL) {
        return "";
    }
    a = animPoseGetCurrentAnim(poseId);
    return a != NULL && a->name != NULL ? a->name : "";
}

/* the partners' battle units' kinds (UNIT_GOOMBELLA on) as their party ids */
static const int kMember[7] = {1, 2, 4, 5, 6, 3, 7};

/* the shut eyes a friend of Luigi's sleeps with, where its own art has open ones only (sleep_faces_pc.c) */
static int friendFace(const PortSlFriend* f) {
    return f == NULL || f->name == NULL       ? PORT_SLEEP_FACE_NONE
           : strcmp(f->name, "Jerry") == 0  ? PORT_SLEEP_FACE_JERRY
           : strcmp(f->name, "Hayzee") == 0 ? PORT_SLEEP_FACE_HAYZEE
                                            : PORT_SLEEP_FACE_NONE;
}

void portSleepAnimsFrame(void) {
    const PortSlFriend* f;
    portSleepFacesTick();
    if (gp == NULL) {
        return;
    }
    if (gp->inBattle) {
        /* the partner's unit asleep: Luigi's partners play their own N_1 from their battle table (the Pixls and the
           Paper Mario 64 partners say theirs where they are drawn) */
        BattleWork* wp = _battleWorkPointer;
        BattleUnit* u = wp != NULL ? BattleGetPartyPtr(wp) : NULL;
        BattleUnitPart* body;
        const char* now;
        if (u == NULL || u->currentHp <= 0 || !BtlUnit_CheckStatus(u, STATUS_SLEEP) ||
            (body = BtlUnit_GetPartsPtr(u, BtlUnit_GetBodyPartsId(u))) == NULL) {
            return;
        }
        now = playing(body->poseId);
        {
            /* (whoever is drawn over it: what its own pose plays, each change, the first few) */
            static char sWas[32];
            static int sTold;
            if (strcmp(sWas, now) != 0 && sTold < 12) {
                snprintf(sWas, sizeof(sWas), "%s", now);
                sTold++;
                printf("[sleep] the partner's unit asleep plays %s (manual pose %d)\n", now,
                       (body->animFlags & PART_ANIM_MANUAL_POSE) != 0);
                fflush(stdout);
            }
        }
        f = u->currentKind >= UNIT_GOOMBELLA && u->currentKind <= UNIT_MS_MOWZ
                ? portSlFriendInSlot(kMember[u->currentKind - UNIT_GOOMBELLA])
                : NULL;
        if (f != NULL && portSleepPoseName(now)) {
            portSleepSaid(f->name, 1, now);
            if (friendFace(f) != PORT_SLEEP_FACE_NONE) {
                portSleepFaceArm(animPoseGetAnimPosePtr(body->poseId), friendFace(f));
            }
        }
        return;
    }
    {
        /* the partner out asleep in the field (pose 6, a scene's N_): Luigi's partners' own N_1 */
        const int id = marioGetPartyId();
        const PartyEntry* party = id >= 0 ? partyGetPtr(id) : NULL;
        const char* now;
        if (seqGetSeq() != SEQ_GAME || party == NULL || party->currentMemberId < 1 || party->currentMemberId > 7 ||
            (f = portSlFriendInSlot(party->currentMemberId)) == NULL) {
            return;
        }
        now = playing(party->paperAnimGroup);
        if (portSleepPoseName(now)) {
            portSleepSaid(f->name, 0, now);
            if (friendFace(f) != PORT_SLEEP_FACE_NONE) {
                portSleepFaceArm(animPoseGetAnimPosePtr(party->paperAnimGroup), friendFace(f));
            }
        }
    }
}
