/* (included by remake_3d_pc.c) How the remake's characters turn and move, the game's side (port/remake_charmove.h):
 * who the pose being drawn is, which way it wants to face, and the sheet's own eased angle toward that, kept beside the
 * game's. The game's turn (AnimationPose.rotationY, MarioWork.displayDirection) runs on untouched underneath. */
#include "port/remake_charmove.h"
#include "port/remake_charmove_math.h"
#include "party/party_vivian.h"
#include "port/flip3d.h"
#include "port/paper.h"
#include "port/toggles.h"
#include "port/remake_npc_backs.h"

#define MOVE_POSES 4096
#define MOVE_PLAYER (MOVE_POSES + 0)  /* (the player's front, back and event poses are three, he is one) */
#define MOVE_PARTY (MOVE_POSES + 1)   /* (and the other party slot + 2) */
#define MOVE_KEYS (MOVE_POSES + 3)

typedef struct MoveState {
    int valid;
    double now;
    RcmTurn t;
    int ended;
    unsigned turns;
    unsigned cut;        /* sCut when last drawn */
    s32 file;             /* the pose's file: another one in the same pose is another character */
    float disp, dispT;   /* the game's own angle and its target, last frame (player and partner) */
    float facing;
    int away;            /* he faces away from the camera */
    int stepping;        /* the game was turning him itself then */
} MoveState;
static MoveState* sMoves[2]; /* by view, by key */
/* the sheets of the player and the partners as last drawn, for what hangs on them (portRemakeSheetAt): by view */
typedef struct MoveSheet {
    int on, poseId, back;
    float by, d; /* turned this much from the game's angle, to d of the circle */
    float dx, dz; /* and moved (in Yoshi's saddle) */
    Vec ofs;
} MoveSheet;
static MoveSheet sSheets[2][3];
static int sSheetN;
static float sMoveRotY; /* the angle the game draws the pose with (a paper-turning one: which side it wants) */
static int sMoveAhead; /* moveDraw is asked ahead of the pass that draws: nothing kept */

static void moveSheetForget(int poseId, int view) {
    int i;
    for (i = 0; i < 3 && sSheetN > 0; i++) {
        if (sSheets[view][i].on && sSheets[view][i].poseId == poseId) {
            sSheets[view][i].on = 0;
            sSheetN--;
        }
    }
}

static int moveView(void) {
#if defined(TTYD_BACKEND_AURORA)
    return portSplitScreenSecondDrawing() ? 1 : 0;
#else
    return 0;
#endif
}

/* camera cuts and room changes: every sheet stands in place at once */
static struct {
    Vec eye;
    double at;
    char room[16];
} sCutCam[2];
static unsigned sCut[2];

static int moveOn(const char* name, int* cache) { return envDefaultOn(name, cache); }

/* $TTYD_REMAKE_MOVE_SKIP: Luigi, Peach or Bowser left as before (the one place that tells them apart) */
static int moveSkips(const char* file) {
    static const char* skip;
    static int read;
    if (!read) {
        read = 1;
        skip = getenv("TTYD_REMAKE_MOVE_SKIP");
    }
    if (skip == NULL || file == NULL) {
        return 0;
    }
    return (strchr(skip, 'L') != NULL && strncmp(file, "c_luigi", 7) == 0) ||
           (strchr(skip, 'P') != NULL && strncmp(file, "c_peach", 7) == 0) ||
           (strchr(skip, 'B') != NULL && strncmp(file, "c_koopa", 7) == 0);
}

static int moveLog(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("TTYD_REMAKE_TURN_LOG");
        on = e != NULL && e[0] != '\0' && e[0] != '0';
    }
    return on;
}

/* the pose's own clock in frames: the field's stops in a menu and in a battle, as its animations do */
static double moveClock(const AnimationPose* pose) {
    const OSTime t = pose->type == 0 ? gp->renderFieldTime : gp->renderTime;
    return (double)t * 60.0 / (double)OS_TIMER_CLOCK;
}

/* the compass direction the camera looks along (0 away along -z, 90 to +x, as the game's angles) */
static float moveCamYaw(const CameraEntry* cam) {
    return 57.29578f * atan2f(-cam->view[2][0], cam->view[2][2]);
}

static MoveState* moveState(int view, int key) {
    if (key < 0 || key >= MOVE_KEYS) {
        return NULL;
    }
    if (sMoves[view] == NULL) {
        sMoves[view] = (MoveState*)calloc(MOVE_KEYS, sizeof(MoveState));
    }
    return sMoves[view] != NULL ? &sMoves[view][key] : NULL;
}

/* frames since the state was last kept: -1 when it is stale (new, not drawn for more than 2 frames, a cut) */
static float moveElapsed(const MoveState* st, double now, unsigned cut, s32 file) {
    const double dt = now - st->now;
    double most = 2.5;
    if (portDrawFramesPose() + 0.5 > most) {
        most = portDrawFramesPose() + 0.5; /* (battery saver: the frames that weren't drawn) */
    }
    if (!st->valid || st->cut != cut || st->file != file || dt < -0.01 || dt > most) {
        return -1.0f;
    }
    /* (the clock's ticks are not quite a frame's) */
    return dt < 0.0 ? 0.0f : fabs(dt - floor(dt + 0.5)) < 0.1 ? (float)floor(dt + 0.5) : (float)dt;
}

static unsigned moveCut(const CameraEntry* cam, int view, double now, int commit) {
    if (commit) {
        const float dx = cam->cameraPos.x - sCutCam[view].eye.x, dy = cam->cameraPos.y - sCutCam[view].eye.y,
                    dz = cam->cameraPos.z - sCutCam[view].eye.z;
        if (strncmp(sCutCam[view].room, gp->currentMapName, sizeof(sCutCam[view].room) - 1) != 0) {
            snprintf(sCutCam[view].room, sizeof(sCutCam[view].room), "%s", gp->currentMapName);
            sCut[view]++;
        } else if (now != sCutCam[view].at && dx * dx + dy * dy + dz * dz > 250.0f * 250.0f) {
            sCut[view]++; /* (as far as an in-between frame takes for a cut: interp_aurora.c CAM_JUMP) */
        }
        sCutCam[view].eye = cam->cameraPos;
        sCutCam[view].at = now;
    }
    return sCut[view];
}

static int moveFlat(float disp) {
    const float a = fabsf(rcmWrap180(disp));
    return a < 1.0f || a > 179.0f;
}

/* the player's or the partner's pose, or an NPC's; NULL for the rest (a battle's units, props) */
typedef struct MoveWho {
    MarioWork* mario;
    PartyEntry* party;
    const NpcEntry* npc;
} MoveWho;

static MoveWho moveWho(int poseId, int battle) {
    MoveWho w = {NULL, NULL, NULL};
    MarioWork* m = marioGetPtr();
    int i;
    if (battle) {
        return w;
    }
    if (m != NULL) {
        const int own = m->paperAnimGroupId[marioAnimeId()];
        /* (a Play as pick's own pose stands in for his) */
        if (own == poseId || (own >= 0 && portLuigiPaperPose(animPoseGetAnimPosePtr(own)) ==
                                              animPoseGetAnimPosePtr(poseId))) {
            w.mario = m;
            return w;
        }
    }
    for (i = 0; i < 2; i++) {
        PartyEntry* p = partyGetPtr(i == 0 ? marioGetPartyId() : marioGetExtraPartyId());
        if (p != NULL && p->paperAnimGroup == poseId) {
            w.party = p;
            return w;
        }
    }
    {
        /* (a pass over the room's NPC slots, whole numbers alone: the character swap does the same one) */
        NpcWork* wp = portNpcFieldWork();
        for (i = 0; wp != NULL && wp->entries != NULL && i < wp->total; i++) {
            if ((wp->entries[i].flags & NPC_FLAG_USED) && wp->entries[i].poseId == poseId) {
                w.npc = &wp->entries[i];
                break;
            }
        }
    }
    return w;
}

/* the GameCube draws no round shadow for him now: no paper one either */
static int moveNoShadow(const MoveWho* w) {
    if (w->mario != NULL) {
        return (w->mario->dispFlags & MARIO_DISP_FLAG_NO_SHADOW) != 0 || (w->mario->flags & MARIO_FLAG_BG_MODE) != 0;
    }
    if (w->party != NULL) {
        return (w->party->flags2 & PARTY_DISP_FLAG_NO_SHADOW) != 0 ||
               (w->party->currentMemberId == PARTY_MEMBER_VIVIAN && vivianGetStatus() == 2);
    }
    if (w->npc != NULL) {
        return (w->npc->flags & NPC_FLAG_NO_SHADOW) != 0 && !(w->npc->flags & NPC_FLAG_VIVIAN_TYPE);
    }
    return 0;
}

/* The player or a partner whose back may show: never in a paper form, on Yoshi's back (nor Yoshi under him), with
 * Bobbery carried or thrown, Yoshi's egg, or in a pose an event chose from the front. *rear: a script's own back pose,
 * a back whatever the angle */
static int moveMayBack(const MoveWho* w, const char* anim, int* rear) {
    const MarioWork* m = marioGetPtr();
    const size_t n = strlen(anim);
    *rear = 0;
    if (m == NULL || m->currMotionId == MARIO_MOTION_YOSHI ||
        (m->flags & MARIO_FLAG_IS_CARRYING_BOBBERY)) {
        return 0;
    }
    if (portRemakeNpcBacksOff(w->party != NULL)) {
        return 0; /* (a scene shows him from the front alone) */
    }
    if (w->party != NULL) {
        return w->party->currentMemberId != PARTY_MEMBER_EGG &&
               !(w->party->currentMemberId == PARTY_MEMBER_BOBBERY && (w->party->flags & PARTY_FLAG_IS_BEING_USED));
    }
    if (w->mario == NULL) {
        return 0;
    }
    if (n > 4 && anim[n - 1] == 'R' && anim[n - 2] != '_' && !(m->dispFlags & MARIO_DISP_FLAG_REAR_POSE)) {
        *rear = 1;
        return 1;
    }
    return !(m->dispFlags & (MARIO_DISP_FLAG_FRONT_POSE | MARIO_DISP_FLAG_ANIM_SET_2 | MARIO_DISP_FLAG_POSE_UNUSED |
                             MARIO_DISP_FLAG_PAPER_ON));
}

/* Mario's motions that turn him themselves, and his paper forms */
static int moveOwnTurn(const MarioWork* m) {
    if (m->dispFlags & (MARIO_DISP_FLAG_SLIT | MARIO_DISP_FLAG_NO_MIRROR | MARIO_DISP_FLAG_MIRROR |
                        MARIO_DISP_FLAG_FIXED_UNMIRRORED | MARIO_DISP_FLAG_FIXED_MIRRORED | MARIO_DISP_FLAG_PAPER_ON |
                        MARIO_DISP_FLAG_DIR_EVENT)) {
        return 1;
    }
    switch (m->currMotionId) {
    case MARIO_MOTION_HAMMER_2:
    case MARIO_MOTION_JABARA:
    case MARIO_MOTION_SLIT:
    case MARIO_MOTION_ROLL:
    case MARIO_MOTION_KAZE:
    case MARIO_MOTION_PLANE:
    case MARIO_MOTION_SHIP:
    case MARIO_MOTION_DOKAN:
        return 1;
    default:
        return (m->flags & MARIO_FLAG_TUBE_MODE) != 0;
    }
}

/* Mario's lean: walking with the stick near straight toward or away from the camera, his facing well past the side he
 * is shown on, his sheet stands a little out of flat (toward its picture's middle) */
static float moveLean(const MarioWork* m, int side, float rel, float camYaw) {
    float stick;
    if (m->ctrlOffCount || m->keyOffCount || (m->dispFlags & MARIO_DISP_FLAG_DIR_LOCK) || m->baseSpeed == 0.0f ||
        (m->currMotionId != MARIO_MOTION_WALK && m->currMotionId != MARIO_MOTION_DASH) ||
        m->controlStickSensitivity <= 0.0f || (m->flags & (MARIO_FLAG_FORCED_MOVEMENT | MARIO_FLAG_USE_FORCE_DIRECTION)) ||
        m->floorMove.x != 0.0f || m->floorMove.z != 0.0f || (m->characterId == 2 && !(m->stageFlags & 1))) {
        return 0.0f;
    }
    stick = fabsf(rcmWrap180(m->controlStickAngle - camYaw));
    if ((stick > RCM_LEAN_STICK && stick < 180.0f - RCM_LEAN_STICK) || fabsf(rcmWrap180(rel - (rcmIsRight(side) ? 90.0f : 270.0f))) <= RCM_LEAN_PAST) {
        return 0.0f;
    }
    return side == RCM_FR || side == RCM_BL ? RCM_LEAN : -RCM_LEAN;
}

int portRemakeSheetAt(int poseId, float (*m)[4], int* back) {
    int i;
    const MoveSheet* s = sSheets[moveView()];
    if (sSheetN == 0 || camGetCurPtr() != camGetPtr(CAMERA_3D)) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        if (s[i].on && s[i].poseId == poseId) {
            const float ofs[3] = {s[i].ofs.x, s[i].ofs.y, s[i].ofs.z};
            Mtx flat;
            const int shadow = portPaperShadowFlat(flat);
            if (shadow) {
                rcmUnflat(flat, m, m); /* (his paper shadow: he turns first, then is laid flat) */
            }
            rcmTurnSheet(m, s[i].by, s[i].d, ofs);
            m[0][3] += s[i].dx;
            m[2][3] += s[i].dz;
            if (shadow) {
                PSMTXConcat(flat, m, m);
            }
            if (back != NULL) {
                *back = s[i].back;
            }
            return 1;
        }
    }
    return 0;
}

BOOL N_vivianDisplayTailCheck(PartyEntry* party); /* (party_vivian.c, as party.c declares it) */

/* Vivian and her sisters: the GameCube bends their tails to the floor now (not while she hides somebody, nor in the
 * scenes that switch it off): so does the remake's model */
static int tailBends(const MoveWho* w, const AnimationPose* pose, int battle) {
    static int on = -1;
    if (pose->vivianType == 0 || !(pose->flags & ANIM_POSE_FLAG_VIVIAN) || !moveOn("TTYD_REMAKE_TAILS", &on)) {
        return 0;
    }
    /* (the flag is the GameCube draw's to take away again, and the remake's is drawn in its place) */
    return battle || (w->party != NULL && N_vivianDisplayTailCheck(w->party) && vivianGetStatus() == 0) ||
           (w->npc != NULL && (w->npc->flags & NPC_FLAG_VIVIAN_TYPE) && w->npc->master == NULL);
}

static void moveTail(const AnimationPose* pose, const MoveWho* w, const CameraEntry* cam, int battle,
                     RemakeCharMove* mv) {
    float x, y, z, dist = 40.0f, nx, ny, nz, l;
    Vec at, eye;
    at.x = pose->matrix[0][3];
    at.y = pose->matrix[1][3];
    at.z = pose->matrix[2][3];
    mv->tail = 1;
    mv->tailAt[0] = at.x;
    mv->tailAt[1] = at.y;
    mv->tailAt[2] = at.z;
    mv->tailNrm[0] = mv->tailNrm[2] = 0.0f;
    mv->tailNrm[1] = 1.0f;
    /* (one look down a frame for each of them on screen, for the slope) */
    if (!battle && hitCheckFilter(NULL, &x, &y, &z, &dist, &nx, &ny, &nz, at.x, at.y + 10.0f, at.z, 0.0f, -1.0f, 0.0f) &&
        ny > 0.5f) {
        mv->tailNrm[0] = nx;
        mv->tailNrm[1] = ny;
        mv->tailNrm[2] = nz;
    }
    mv->tailSpeed = w->party != NULL ? w->party->moveSpeed : w->npc != NULL ? w->npc->moveSpeed : 0.0f;
    PSMTXMultVec(cam->view, &at, &eye);
    mv->tailTop = at.y - eye.y - eye.z * tanf(0.5f * cam->fovY * 0.017453292f);
    l = sqrtf(cam->view[0][0] * cam->view[0][0] + cam->view[0][2] * cam->view[0][2]);
    l = l > 1e-4f ? 1.0f / l : 0.0f;
    mv->right[0] = cam->view[0][0] * l;
    mv->right[2] = cam->view[0][2] * l;
    mv->right[1] = 0.0f;
    mv->fwd[0] = mv->right[2]; /* (level, across it) */
    mv->fwd[1] = -mv->right[0];
}

/* The pose about to be drawn in the world's camera. m: its matrix, turned here for the player and the partner; *turn and
 * *flip: a paper-turning pose's angle and mirror (portAnimPoseStepTurn's, just stepped), put in place of the game's.
 * Returns 0 when nothing is to be handed over */
static int moveDraw(int poseId, const AnimationPose* pose, const char* file, const char* anim, CameraEntry* cam,
                    float (*m)[4], float* turn, float* flip, RemakeCharMove* mv) {
    static int turnOn = -1, backsOn = -1;
    const int form = pose->paperId != -1; /* (a plane, a boat, a tube: who it is, and nothing of its turn) */
    const int kind = form ? 1 : portRemake3dCharKind(file, anim);
    const int pera = (pose->flags & ANIM_POSE_FLAG_PERA) != 0;
    const float keep = kind == 2 ? RCM_KEEP_SOLID : RCM_KEEP_PAPER;
    const int battle = seqGetSeq() == SEQ_BATTLE;
    MoveWho who;
    MoveState* st;
    MoveState s;
    unsigned cut;
    float dt;
    memset(mv, 0, sizeof(*mv));
    if (kind == 0 || moveSkips(file)) {
        return 0;
    }
    who = moveWho(poseId, battle);
    mv->key = who.mario != NULL ? MOVE_PLAYER : who.party != NULL ? MOVE_PARTY : poseId;
    if (who.party != NULL && who.party != partyGetPtr(marioGetPartyId())) {
        mv->key = MOVE_PARTY + 1;
    }
    mv->view = moveView();
    mv->role = who.mario != NULL ? 1 : mv->key == MOVE_PARTY ? 2 : 0;
    mv->battle = battle;
    mv->player = who.mario != NULL ? who.mario->characterId : 0;
    mv->now = moveClock(pose);
    mv->commit = !portInterpInBetween() || (mv->view != 0 && portInterpFrameT() == 0.0f);
    mv->back = -1;
    mv->noShadow = moveNoShadow(&who);
    mv->seen = who.npc != NULL ? portRemake3dNearNpc(who.npc->description) : 1.0f;
    if (form) {
        return 1;
    }
    if (!portPaperShadowPass() && tailBends(&who, pose, battle)) { /* (a shadow is flat: its tail as the clip has it) */
        moveTail(pose, &who, cam, battle, mv);
    }
    if ((st = moveState(mv->view, mv->key)) == NULL) {
        return 1;
    }
    s = *st;
    cut = moveCut(cam, mv->view, mv->now, mv->commit);
    if (sMoveAhead || portPaperShadowPass()) {
        mv->commit = 0; /* (a shadow takes his turn as it is or is about to be, and never makes it) */
    }
    dt = moveElapsed(&s, mv->now, cut, who.mario != NULL ? -1 : pose->fileId);
    if (moveOn("TTYD_REMAKE_TURN", &turnOn) &&
        (pera || (*turn == 0.0f && (who.mario != NULL || who.party != NULL)))) {
        const float camYaw = moveCamYaw(cam);
        const int wasEnded = s.ended;
        int snap = dt < 0.0f, side = s.t.side, own = 0;
        float lean = 0.0f, ownSheet = 0.0f;
        int backs = 0;
        if (pera) {
            /* anyone the game turns by the pose: the side it is turning to; one with a front alone ends a turn first */
            const AnimationPose* p = animPoseGetAnimPosePtr(poseId);
            const float cam0 = 57.29579f * atan2f(-(cam->cameraAt.x - cam->cameraPos.x),
                                                  -(cam->cameraAt.z - cam->cameraPos.z)) - portFlip3dPoseYaw();
            /* (a shadow drawn before its owner: the target this frame's draw is about to set, animPoseDrawMtx's sums) */
            const float to = portPaperShadowPass() ? cam0 - (sMoveRotY - 90.0f) : p->peraTargetRotY - cam0;
            const int want = rcmSideOf(0, fabsf(rcmWrap180(to)) > 90.0f);
            if (p->flags & ANIM_POSE_FLAG_INSTANT_TURN) {
                snap = 1;
            }
            if (snap || rcmEnded(&s.t)) {
                side = want;
            }
            if (who.npc != NULL && moveOn("TTYD_REMAKE_BACKS", &backsOn)) {
                /* a townsperson whose scene shows his back (remake_npc_backs.h) turns by the players' rule meanwhile */
                int live = 0;
                const char* path = portRemakeNpcBackFor(who.npc, &live);
                if (path != NULL && portRemake3dCharHasBack(file, anim, path)) {
                    const float facing = who.npc->direction;
                    if (dt < 0.0f || who.npc->moveSpeed != 0.0f || fabsf(rcmWrap180(facing - s.facing)) > 1.0f) {
                        s.away = rcmFacingBack(s.away && dt >= 0.0f, facing - camYaw);
                    }
                    if (live) {
                        side = rcmSideOf(s.away, rcmIsRight(want));
                    } else if (rcmIsBack(side)) {
                        side = want; /* (his moment is over: he turns back) */
                    }
                    if (mv->commit) {
                        s.facing = facing;
                    }
                    mv->backFile = path;
                    backs = 1;
                }
            }
            ownSheet = cam0;
        } else {
            /* the player, the partner: their turn is in the matrix */
            const MarioWork* a = who.mario;
            const PartyEntry* b = who.party;
            const float disp = a != NULL ? a->displayDirection : b->displayDirection;
            const float dispT = a != NULL ? a->displayDirectionTarget : b->displayDirectionTarget;
            const float facing = a != NULL ? a->moveDirection : b->moveDir;
            const float rel = facing - camYaw;
            const int moving = (a != NULL ? a->baseSpeed : b->moveSpeed) != 0.0f;
            const int stepping = a != NULL ? !a->ctrlOffCount && !(a->dispFlags & MARIO_DISP_FLAG_DIR_LOCK)
                                           : !(b->flags2 & PARTY_DISP_FLAG_DIR_LOCK) && !(b->flags & PARTY_FLAG_POSE_TILTED);
            const int instant = a != NULL ? (a->dispFlags & MARIO_DISP_FLAG_INSTANT_TURN) != 0
                                          : (b->flags2 & PARTY_DISP_FLAG_INSTANT_TURN) != 0;
            const int apart = fabsf(rcmWrap180(disp - dispT)) > 0.01f;
            int right = rcmIsRight(side), back = s.away, rear = 0;
            const int may = moveMayBack(&who, anim, &rear);
            /* (asked whichever way he faces: read before he turns) */
            const int has = moveOn("TTYD_REMAKE_BACKS", &backsOn) && portRemake3dCharHasBack(file, anim, NULL);
            ownSheet = disp;
            own = !moveFlat(dispT) ||
                  (a != NULL ? moveOwnTurn(a)
                             : (b->flags2 & (PARTY_DISP_FLAG_SLIT | PARTY_DISP_FLAG_NO_MIRROR | PARTY_DISP_FLAG_HALF_TURN |
                                             PARTY_DISP_FLAG_HALF_TURN_MIRRORED | PARTY_DISP_FLAG_PAPER_ON)) != 0 ||
                                   (b->flags & (PARTY_FLAG_IS_RIDING_PLANE | PARTY_FLAG_IS_RIDING_SHIP |
                                                PARTY_FLAG_IS_RIDING_JABARA)) != 0) ||
                  /* (turned by a script a frame at a time, its target left where it was) */
                  (dt >= 0.0f && !stepping && !s.stepping && apart && fabsf(rcmWrap180(disp - s.disp)) > 0.01f);
            if (dt >= 0.0f && !apart && fabsf(rcmWrap180(disp - s.disp)) > 30.0f) {
                snap = 1; /* (set there at once, by a script or a hammer swing) */
            }
            if (stepping && instant) {
                snap = 1;
            }
            if (dt < 0.0f || dispT != s.dispT || (!moving && fabsf(rcmWrap180(facing - s.facing)) > 1.0f)) {
                right = cosf(dispT * 0.017453292f) < 0.0f;
            }
            if (moving && stepping) {
                right = rcmFacingRight(right, rel);
            }
            if (moving || dt < 0.0f || fabsf(rcmWrap180(facing - s.facing)) > 1.0f) {
                back = rcmFacingBack(back && dt >= 0.0f, rel);
            }
            s.away = back; /* (kept while he may not show it: a hop off Yoshi) */
            side = rcmSideOf(has && may && (rear || back), right);
            backs = has;
            if (a != NULL) {
                lean = moveLean(a, side, rel, camYaw);
            }
            if (mv->commit) {
                s.disp = disp;
                s.dispT = dispT;
                s.facing = facing;
                s.stepping = stepping;
            }
        }
        if (own) {
            /* the game's own angle, as it is */
            s.t.d = s.t.goal = rcmFromSheet(ownSheet, rcmIsBack(side));
            s.t.side = rcmPicture(s.t.d);
        } else if (snap) {
            rcmSnap(&s.t, side, lean);
        } else {
            rcmAsk(&s.t, side, lean);
            rcmStep(&s.t, keep, dt);
        }
        if (backs) {
            mv->back = rcmIsBack(rcmPicture(s.t.d));
        }
        if (mv->back == 1 && who.npc != NULL) {
            portRemakeNpcBackShown(who.npc);
        }
        s.ended = own || rcmEnded(&s.t);
        if (wasEnded && !s.ended && !snap) {
            s.turns++;
        }
        if (!own) {
            mv->turned = 1;
            if (pera) {
                *turn = ownSheet + rcmSheet(s.t.d);
                *flip = rcmMirror(s.t.d) ? -1.0f : 1.0f;
            } else {
                const Vec* ofs = who.mario != NULL ? &who.mario->rotOfs : &who.party->rotOfs;
                MoveSheet* sheet = &sSheets[mv->view][mv->key - MOVE_PLAYER];
                sheet->by = rcmSheet(s.t.d) - ownSheet;
                sheet->d = s.t.d;
                sheet->ofs = *ofs;
                sheet->poseId = poseId;
                sheet->back = rcmIsBack(rcmPicture(s.t.d));
                sSheetN += !sheet->on;
                sheet->on = 1;
                sheet->dx = sheet->dz = 0.0f;
                if (who.mario != NULL && who.mario->currMotionId == MARIO_MOTION_YOSHI) {
                    /* in the saddle: 6 behind the middle by Yoshi's angle (party_yoshi.c), so by the sheet's */
                    const float was = (camYaw + ownSheet - 90.0f) * 0.017453292f,
                                now = (camYaw + rcmSheet(s.t.d) - 90.0f) * 0.017453292f;
                    sheet->dx = -6.0f * (sinf(now) - sinf(was));
                    sheet->dz = 6.0f * (cosf(now) - cosf(was));
                }
                portRemakeSheetAt(poseId, m, NULL);
            }
        }
        if (moveLog() && mv->commit && dt != 0.0f && rcmLeft(&s.t) != 0.0f) {
            printf("[remaketurn] %s %d%s at %.2f left %.2f side %d\n", file, poseId, own ? " (the game's)" : "", s.t.d,
                   rcmLeft(&s.t), s.t.side);
        }
    }
    mv->turns = s.turns;
    if (mv->commit) {
        s.valid = 1;
        s.now = mv->now;
        s.cut = cut;
        s.file = who.mario != NULL ? -1 : pose->fileId;
        *st = s;
    }
    return 1;
}
