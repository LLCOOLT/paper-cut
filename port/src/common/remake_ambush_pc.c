/* The remake's two ambushes (port/include/port/remake_maps.h, "remake_ambushes", docs/REMAKE_MAPS.md; 0.7.1), each
 * once a file:
 *   Petal Meadows (hei_02)      a bush shakes; as Mario passes it a Koopa Troopa leaps out. It is the room's own one,
 *                               kept out of sight till then.
 *   Pirate's Grotto (dou_13)    after the black chest beyond (dou_07) was opened, with the room's last Bill Blasters
 *                               beaten: the ground shakes and a Bulky Bob-omb falls behind Mario.
 *
 * A script watches the room (one check of Mario's place a frame) and plays the scene; the fight itself is the game's
 * own touch of an enemy (npcdrv.c's field battle mode), a plain start, so fleeing, coins, badges, a randomizer's
 * enemies and online see an ordinary one. It starts only while Mario could fight (portRemakeSceneFree). Lost, fled or
 * won, the flag is set; a file reloaded from before has it again. With Skip scenes on the fight starts at once.
 *
 * What happens is the remake's; every place, distance and time here is our own.
 *
 * The battles' groups are the areas' own data (rels/hei, rels/dou), handed over by portRemakeSceneFoe. */
#include <stdio.h>
#include <string.h>
#include "driver/animdrv.h"
#include "driver/camdrv.h"
#include "driver/mapdrv.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cam.h"
#include "evt/evt_cmd.h"
#include "evt/evt_map.h"
#include "evt/evt_mario.h"
#include "evt/evt_npc.h"
#include "evt/evt_party.h"
#include "evt/evt_snd.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mariost.h"
#include "npc_event.h"
#include "party.h"
#include "pmario_sound.h"
#include "port/bg_write.h"
#include "port/gameplus.h"
#include "port/map_edits.h"
#include "port/remake_maps.h"
#include "port/rules.h"

void npcSetupBattleInfo(NpcEntry* npc, NpcSetupBattleInfo* setup);

/* the NPCs' names (Shift-JIS, as the rooms' own): ノコノコ; キラー大砲３ and ４; ours, and ヘビーボム's tribe */
static const char kKoopa[] = "\x83\x6D\x83\x52\x83\x6D\x83\x52";
static const char kBlaster3[] = "\x83\x4C\x83\x89\x81\x5B\x91\xE5\x96\x43\x82\x52";
static const char kBlaster4[] = "\x83\x4C\x83\x89\x81\x5B\x91\xE5\x96\x43\x82\x53";
static char kBob[] = "rm_bobomb";
static const char kBobTribe[] = "\x83\x77\x83\x72\x81\x5B\x83\x7B\x83\x80";

#define BUSH "kusa_12"

enum { AT_BUSH, AT_GROTTO, AMBUSHES };
static const struct {
    const char* map;
    const char* rel;
    short rule; /* PORT_RM_RULE_* */
    short flag;
    float plane;    /* crossed in x, either way */
    float x, y, z;  /* where the foe comes to stand */
} kAmbush[AMBUSHES] = {
    {"hei_02", "hei", PORT_RM_RULE_BUSH, PORT_GSWF_AMBUSH_BUSH, 95.0f, 185.0f, 0.0f, 0.0f},
    {"dou_13", "dou", PORT_RM_RULE_GROTTO, PORT_GSWF_AMBUSH_GROTTO, 450.0f, 530.0f, 50.0f, 0.0f},
};
#define PLANE_NEAR 250.0f /* Mario over the plane but busy (jumping, riding): it waits for him this near */
#define FALL_FROM 200.0f
#define FALL_FRAMES 24
#define FALL_TILT 15.0f
#define THROWN 35.0f /* Mario, off his feet as it lands */

static NpcSetupBattleInfo* sBattle[AMBUSHES]; /* the REL's, given again each time it is linked */

void portRemakeSceneFoe(const char* rel, void* battle) {
    int i;
    for (i = 0; i < AMBUSHES; i++) {
        if (strcmp(kAmbush[i].rel, rel) == 0) {
            sBattle[i] = (NpcSetupBattleInfo*)battle;
        }
    }
}

static int wanted(int i) {
    return portRemakeMap(PORT_RM_AMBUSHES) && portRemakeMapRule(kAmbush[i].rule) && !swGet(kAmbush[i].flag) &&
           sBattle[i] != NULL;
}

/* --- the Koopa Troopa out of sight, and back --- */

static void hold(NpcEntry* npc, int hidden) {
    npc->flags |= NPC_FLAG_INTANGIBLE | NPC_FLAG_NO_FIND_EVENTS | (hidden ? NPC_FLAG_HIDDEN : 0u);
    if (!hidden) {
        npc->flags &= ~NPC_FLAG_HIDDEN;
    }
    if (hidden && !(npc->jumpFlags & NPC_STATUS_FROZEN)) {
        npcStopForOneEvent(npc);
    }
}

static void letGo(NpcEntry* npc) {
    npc->flags &= ~(NPC_FLAG_INTANGIBLE | NPC_FLAG_NO_FIND_EVENTS | NPC_FLAG_HIDDEN);
    npcStartForOneEvent(npc);
}

static int gone(const char* name) {
    const NpcEntry* npc = npcNameToPtr_NoAssert(name);
    return npc == NULL || (npc->jumpFlags & NPC_STATUS_DEAD);
}

/* --- the watch --- */

static float sLastX;
static int sCrossed;

/* (which, out): 0 not yet, 1 now, 2 over with (the setting off, the foe not there) */
static USER_FUNC(evt_rm_ambush_watch) {
    const int i = (int)evtGetValue(event, event->args[0]);
    const MarioWork* m = marioGetPtr();
    NpcEntry* koopa = i == AT_BUSH ? npcNameToPtr_NoAssert(kKoopa) : NULL;
    int out = 0;
    if (isFirstCall) {
        sLastX = m->position.x;
        sCrossed = 0;
    }
    if (!wanted(i) || (i == AT_BUSH && (koopa == NULL || (koopa->jumpFlags & NPC_STATUS_DEAD)))) {
        if (koopa != NULL && !(koopa->jumpFlags & NPC_STATUS_DEAD)) {
            letGo(koopa);
        }
        evtSetValue(event, event->args[1], 2);
        return EVT_RETURN_DONE;
    }
    if (koopa != NULL) {
        hold(koopa, 1);
    }
    if (m->position.y > kAmbush[i].y - 30.0f && m->position.y < kAmbush[i].y + 300.0f &&
        (sLastX < kAmbush[i].plane) != (m->position.x < kAmbush[i].plane)) {
        sCrossed = 1;
    }
    sLastX = m->position.x;
    if (sCrossed && (m->position.x < kAmbush[i].plane - PLANE_NEAR || m->position.x > kAmbush[i].plane + PLANE_NEAR)) {
        sCrossed = 0; /* (gone on without a moment for it: the next time he passes) */
    }
    if (sCrossed && i == AT_GROTTO &&
        !(swGet(GSWF_DOU07_BLACK_CHEST_OPENED) && gone(kBlaster3) && gone(kBlaster4))) {
        sCrossed = 0;
    }
    if (sCrossed && portRemakeSceneFree() && gp->fbatData->mode == 1 && m->mutekiTimer <= 0 &&
        !(gp->systemLevelFlags & SYSTEM_LEVEL_FLAG_NO_BATTLE)) {
        swSet(kAmbush[i].flag);
        printf("[remake] %s: the ambush, Mario at %.0f %.0f %.0f\n", kAmbush[i].map, m->position.x, m->position.y,
               m->position.z);
        portLogFlushSoon();
        out = 1;
    }
    if (out == 0) {
        return EVT_RETURN_BLOCK;
    }
    evtSetValue(event, event->args[1], out);
    return EVT_RETURN_DONE;
}

/* the bush: shaken for half a second, still for one, till the watch is over */
static USER_FUNC(evt_rm_bush) {
    static const signed char kSway[] = {0, 1, 2, 1, 0, -1, -2, -1};
    int f;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (!wanted(AT_BUSH)) { /* (the flag is set as the scene starts: it stands still) */
        mapObjTranslate(BUSH, 0.0f, 0.0f, 0.0f);
        return EVT_RETURN_DONE;
    }
    f = event->userdata[0]++ % 90;
    if (f <= 32) {
        mapObjTranslate(BUSH, f < 32 ? kSway[f % 8] : 0.0f, 0.0f, 0.0f);
    }
    return EVT_RETURN_BLOCK;
}

static EVT_BEGIN(rm_bush_shakes)
    CALL(evt_rm_bush)
    RETURN
EVT_END()

/* --- the scenes --- */

/* (out): the scene is played (Skip scenes off) */
static USER_FUNC(evt_rm_ambush_played) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], portGameplus("skip_scenes") ? 0 : 1);
    return EVT_RETURN_DONE;
}

/* (which, Mario's facing, his partner's, Mario's x y z): toward the foe's place */
static USER_FUNC(evt_rm_ambush_facing) {
    const int i = (int)evtGetValue(event, event->args[0]);
    const MarioWork* m = marioGetPtr();
    const PartyEntry* p = partyGetPtr(marioGetPartyId());
    (void)isFirstCall;
    evtSetValue(event, event->args[1], m->position.x < kAmbush[i].x ? 90 : 270);
    evtSetValue(event, event->args[2], p != NULL && p->position.x > kAmbush[i].x ? 270 : 90);
    evtSetValue(event, event->args[3], (s32)m->position.x);
    evtSetValue(event, event->args[4], (s32)m->position.y);
    evtSetValue(event, event->args[5], (s32)m->position.z);
    return EVT_RETURN_DONE;
}

/* (which, from x y z, to x y z): the camera between Mario and the foe's place, a little nearer than it is */
static USER_FUNC(evt_rm_ambush_view) {
    const int i = (int)evtGetValue(event, event->args[0]);
    const CameraEntry* cam = camGetPtr(CAMERA_3D);
    const MarioWork* m = marioGetPtr();
    const float x = 0.5f * (m->position.x + kAmbush[i].x), y = kAmbush[i].y + 35.0f;
    (void)isFirstCall;
    evtSetValue(event, event->args[1], (s32)x);
    evtSetValue(event, event->args[2], (s32)(cam->cameraPos.y - cam->cameraAt.y + y));
    evtSetValue(event, event->args[3], (s32)(cam->cameraPos.z - 60.0f));
    evtSetValue(event, event->args[4], (s32)x);
    evtSetValue(event, event->args[5], (s32)y);
    evtSetValue(event, event->args[6], (s32)cam->cameraAt.z);
    return EVT_RETURN_DONE;
}

/* the Koopa Troopa out of the bush, for the scene to move */
static USER_FUNC(evt_rm_koopa_out) {
    NpcEntry* npc = npcNameToPtr_NoAssert(kKoopa);
    (void)isFirstCall;
    if (npc != NULL) {
        hold(npc, 0);
        npc->position.x = kAmbush[AT_BUSH].x;
        npc->position.y = kAmbush[AT_BUSH].y;
        npc->position.z = kAmbush[AT_BUSH].z;
        npc->jumpFlags &= ~NPC_STATUS_FROZEN; /* (its own walk stays stopped: only the scene's steps) */
        animPoseSetLocalTimeRate(npc->poseId, 1.0f);
        psndSFXOn_3D("SFX_GRASS_SHAKE1", &npc->position);
    }
    return EVT_RETURN_DONE;
}

/* the Bulky Bob-omb set up out of sight, high over its place */
static USER_FUNC(evt_rm_bob_made) {
    NpcEntry* npc = npcNameToPtr_NoAssert(kBob);
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (npc != NULL && !(npc->flags & NPC_FLAG_ACTIVE) && ++event->userdata[0] < 60) {
        npc->flags |= NPC_FLAG_HIDDEN | NPC_FLAG_INTANGIBLE;
        return EVT_RETURN_BLOCK; /* (its first frame makes it one the room can hold still) */
    }
    if (npc != NULL) {
        npcSetupBattleInfo(npc, sBattle[AT_GROTTO]);
        npc->flags |= NPC_FLAG_ENEMY;
        npc->flags &= ~NPC_FLAG_RECORD_DEFEAT; /* (no line of the room's own list) */
        hold(npc, 1);
    }
    return EVT_RETURN_DONE;
}

/* it falls, turned, and lands upright */
static USER_FUNC(evt_rm_bob_fall) {
    NpcEntry* npc = npcNameToPtr_NoAssert(kBob);
    float t;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    if (npc == NULL) {
        return EVT_RETURN_DONE;
    }
    hold(npc, 1); /* (stays frozen: this moves it) */
    npc->flags &= ~NPC_FLAG_HIDDEN;
    t = (float)++event->userdata[0] / FALL_FRAMES;
    npc->position.x = kAmbush[AT_GROTTO].x;
    npc->position.y = kAmbush[AT_GROTTO].y + FALL_FROM * (1.0f - t * t);
    npc->position.z = kAmbush[AT_GROTTO].z;
    npc->rotation.z = FALL_TILT * (1.0f - t);
    if (event->userdata[0] < FALL_FRAMES) {
        return EVT_RETURN_BLOCK;
    }
    psndSFXOn_3D("SFX_FLD_ENM_WAN_LANDING1", &npc->position);
    return EVT_RETURN_DONE;
}

/* (x, y, z): where Mario is thrown to, on the floor there */
static USER_FUNC(evt_rm_bob_throws) {
    const MarioWork* m = marioGetPtr();
    float to[3];
    (void)isFirstCall;
    to[0] = m->position.x - THROWN;
    to[1] = m->position.y + 20.0f;
    to[2] = m->position.z;
    if (!portMapEditsFloor(to)) {
        to[0] = m->position.x;
        to[1] = m->position.y;
    }
    evtSetValue(event, event->args[0], (s32)to[0]);
    evtSetValue(event, event->args[1], (s32)to[1]);
    evtSetValue(event, event->args[2], (s32)to[2]);
    return EVT_RETURN_DONE;
}

static NpcBattleInfo sKoopaOwn; /* the Koopa Troopa's battle in the room, put back if it lives on */

/* (which): the fight, as a touch in the field starts one; Mario's keys are given back right after */
static USER_FUNC(evt_rm_ambush_fight) {
    const int i = (int)evtGetValue(event, event->args[0]);
    NpcEntry* npc = npcNameToPtr_NoAssert(i == AT_BUSH ? kKoopa : kBob);
    FieldBattleData* d = gp->fbatData;
    (void)isFirstCall;
    npcStartForEvent();
    if (npc == NULL) {
        return EVT_RETURN_DONE;
    }
    if (npc->flags & NPC_FLAG_HIDDEN) {
        /* (no scene: beside Mario at once) */
        npc->position = marioGetPtr()->position;
    }
    npc->rotation.y = npc->rotation.z = 0.0f;
    letGo(npc);
    if (i == AT_BUSH) {
        sKoopaOwn = npc->battleInfo;
        npcSetupBattleInfo(npc, sBattle[i]);
    }
    npc->savedDirection = npc->direction;
    d->hitKind = FBAT_HIT_CONTACT; /* (neither side strikes first) */
    d->npc = d->target = npc;
    d->subState = 0;
    d->mode = 5;
    portRulesFieldTouch(npc);
    printf("[remake] %s: the ambush's fight\n", kAmbush[i].map);
    portLogFlushSoon();
    return EVT_RETURN_DONE;
}

/* (which): the field back after it */
static USER_FUNC(evt_rm_ambush_over) {
    const int i = (int)evtGetValue(event, event->args[0]);
    NpcEntry* npc;
    (void)isFirstCall;
    if (gp->fbatData->mode == 5 || gp->inBattle || seqGetSeq() != SEQ_GAME) {
        return EVT_RETURN_BLOCK;
    }
    npc = npcNameToPtr_NoAssert(i == AT_BUSH ? kKoopa : kBob);
    if (npc != NULL && !(npc->jumpFlags & NPC_STATUS_DEAD) && i == AT_BUSH) {
        npc->battleInfo = sKoopaOwn;
    }
    printf("[remake] %s: the ambush is over, %s\n", kAmbush[i].map,
           npc == NULL || (npc->jumpFlags & NPC_STATUS_DEAD) ? "won" : "the foe stays");
    portLogFlushSoon();
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_bush_ambush)
    CALL(evt_rm_ambush_watch, AT_BUSH, LW(0))
    IF_INT_EQUAL(LW(0), 2)
        RETURN
    END_IF
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_npc_stop_for_event)
    CALL(evt_rm_ambush_played, LW(0))
    IF_INT_EQUAL(LW(0), 0)
        CALL(evt_rm_ambush_fight, AT_BUSH)
        CALL(evt_mario_key_onoff, 1)
        CALL(evt_rm_ambush_over, AT_BUSH)
        RETURN
    END_IF
    CALL(evt_snd_bgmoff, PSND_FADE_DIP_TO(50))
    CALL(evt_party_stop, 0)
    CALL(evt_rm_ambush_facing, AT_BUSH, LW(1), LW(2), LW(3), LW(4), LW(5))
    CALL(evt_party_set_dir, 0, LW(2), -1)
    CALL(evt_mario_set_dir, LW(1), 0, 0)
    CALL(evt_mario_jump_pos, LW(3), LW(4), LW(5), 250, 1, 12)
    IF_INT_GREATER(LW(5), 110) /* (too near the camera) */
        CALL(evt_mario_mov_pos2, LW(3), 70, FLOAT(120.0f))
        CALL(evt_mario_set_dir, LW(1), 0, 0)
    END_IF
    WAIT_MS(350)
    CALL(evt_rm_ambush_view, AT_BUSH, LW(3), LW(4), LW(5), LW(6), LW(7), LW(8))
    CALL(evt_cam3d_evt_set, LW(3), LW(4), LW(5), LW(6), LW(7), LW(8), 600, 11)
    WAIT_MS(1000)
    CALL(evt_mapobj_trans, 1, STRING(BUSH), 3, 0, 0)
    WAIT_FRAMES(3)
    CALL(evt_mapobj_trans, 1, STRING(BUSH), -3, 0, 0)
    WAIT_FRAMES(3)
    CALL(evt_mapobj_trans, 1, STRING(BUSH), 0, 0, 0)
    WAIT_MS(250)
    CALL(evt_rm_koopa_out)
    CALL(evt_npc_set_ry, PTR(kKoopa), 270)
    CALL(evt_npc_get_position, PTR(kKoopa), LW(6), LW(7), LW(8))
    CALL(evt_npc_jump_position, PTR(kKoopa), LW(6), LW(7), LW(8), 300, 0, FLOAT(20.0f), 0)
    WAIT_MS(150)
    CALL(evt_npc_jump_position, PTR(kKoopa), LW(6), LW(7), LW(8), 300, 0, FLOAT(20.0f), 0)
    WAIT_MS(250)
    CALL(evt_npc_set_anim, PTR(kKoopa), STRING("NKT_A_1"))
    CALL(evt_snd_sfxon_3d, STRING("SFX_FLD_ENM_NOKO_SHELL1"), LW(6), LW(7), LW(8), 0)
    BEGIN_SIBLING_EVENT_GET_ID(LW(14))
        LOOP(0)
            CALL(evt_npc_add_rotate, PTR(kKoopa), 0, 40, 0)
            WAIT_FRAMES(1)
        END_LOOP
    END_SIBLING_EVENT
    WAIT_MS(400)
    CALL(evt_mario_get_pos, 0, LW(3), LW(4), LW(5))
    BEGIN_INLINE_EVENT
        WAIT_MS(550)
        CALL(evt_mario_dispflag_onoff, 1, 2)
        CALL(evt_mario_set_pose, STRING("M_N_7"))
        CALL(evt_snd_sfxon_3d, STRING("SFX_VOICE_MARIO_SURPRISED1"), LW(3), LW(4), LW(5), 0)
    END_INLINE_EVENT
    CALL(evt_npc_move_position, PTR(kKoopa), LW(3), LW(5), 750, 0, 0)
    DELETE_EVENT(LW(14))
    CALL(evt_npc_set_rotate, PTR(kKoopa), 0, 0, 0)
    CALL(evt_mario_dispflag_onoff, 0, 2)
    CALL(evt_party_run, 0)
    CALL(evt_rm_ambush_fight, AT_BUSH)
    CALL(evt_mario_key_onoff, 1)
    CALL(evt_rm_ambush_over, AT_BUSH)
    CALL(evt_cam3d_evt_off, 500, 11)
    CALL(evt_snd_bgmon, PSND_FADE_RESUME | PSND_FADE_UNDIP, 0)
    RETURN
EVT_END()

static NpcSetupInfo sBobSetup[] = {
    {kBob, NPC_FLAG_NO_AUTO_UPDATE | NPC_FLAG_MOVE_ANIM, 0, NULL, hbom_move_event, NULL, enemy_common_dead_event,
     hbom_find_event, hbom_lost_event, hbom_return_event, enemy_common_blow_event},
    {NULL},
};

static EVT_BEGIN(rm_grotto_ambush)
    CALL(evt_rm_ambush_watch, AT_GROTTO, LW(0))
    IF_INT_EQUAL(LW(0), 2)
        RETURN
    END_IF
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_npc_stop_for_event)
    CALL(evt_npc_entry, PTR(kBob), STRING("c_heavy"))
    CALL(evt_npc_set_tribe, PTR(kBob), PTR(kBobTribe))
    CALL(evt_npc_set_position, PTR(kBob), 530, 250, 0)
    CALL(evt_npc_set_ry, PTR(kBob), 270)
    CALL(evt_npc_setup, PTR(sBobSetup))
    CALL(evt_rm_bob_made)
    CALL(evt_rm_ambush_played, LW(0))
    IF_INT_EQUAL(LW(0), 0)
        CALL(evt_rm_ambush_fight, AT_GROTTO)
        CALL(evt_mario_key_onoff, 1)
        CALL(evt_rm_ambush_over, AT_GROTTO)
        RETURN
    END_IF
    CALL(evt_snd_bgmoff, PSND_FADE_DIP_TO(50))
    CALL(evt_party_stop, 0)
    CALL(evt_mario_get_pos, 0, LW(3), LW(4), LW(5))
    CALL(evt_snd_sfxon, STRING("SFX_STG5_QUAKE1"), LW(15))
    BEGIN_INLINE_EVENT
        CALL(evt_cam_shake, CAMERA_3D, FLOAT(0.008f), FLOAT(0.0f), 400)
        CALL(evt_cam_shake, CAMERA_3D, FLOAT(0.005f), FLOAT(0.0f), 900)
        CALL(evt_cam_shake, CAMERA_3D, FLOAT(0.002f), FLOAT(0.0f), 1200)
        CALL(evt_snd_sfxoff, LW(15))
    END_INLINE_EVENT
    BEGIN_INLINE_EVENT
        WAIT_MS(1200)
        CALL(evt_party_set_dir, 0, 270, -1)
        WAIT_MS(400)
        CALL(evt_party_set_dir, 0, 90, -1)
    END_INLINE_EVENT
    CALL(evt_snd_sfxon_3d, STRING("SFX_VOICE_MARIO_SURPRISED1"), LW(3), LW(4), LW(5), 0)
    CALL(evt_mario_jump_pos, LW(3), LW(4), LW(5), 250, 1, 12)
    WAIT_MS(400)
    CALL(evt_mario_set_dir, 270, 100, 0)
    WAIT_MS(300)
    CALL(evt_mario_set_dir, 90, 100, 0)
    WAIT_MS(1500)
    CALL(evt_rm_ambush_view, AT_GROTTO, LW(6), LW(7), LW(8), LW(9), LW(10), LW(11))
    CALL(evt_cam3d_evt_set, LW(6), LW(7), LW(8), LW(9), LW(10), LW(11), 400, 11)
    CALL(evt_rm_bob_fall)
    BEGIN_INLINE_EVENT
        CALL(evt_cam_shake, CAMERA_3D, FLOAT(0.005f), FLOAT(0.0f), 250)
    END_INLINE_EVENT
    CALL(evt_rm_bob_throws, LW(3), LW(4), LW(5))
    CALL(evt_mario_set_pose, STRING("M_D_1"))
    CALL(evt_mario_dispflag_onoff, 1, 2)
    CALL(evt_mario_jump_pos, LW(3), LW(4), LW(5), 450, 1, 40)
    CALL(evt_mario_dispflag_onoff, 0, 2)
    CALL(evt_party_run, 0)
    CALL(evt_rm_ambush_fight, AT_GROTTO)
    CALL(evt_mario_key_onoff, 1)
    CALL(evt_rm_ambush_over, AT_GROTTO)
    CALL(evt_cam3d_evt_off, 500, 11)
    CALL(evt_snd_bgmon, PSND_FADE_RESUME | PSND_FADE_UNDIP, 0)
    RETURN
EVT_END()

void portRemakeAmbushRoom(void) {
    static s32 sFor; /* the room load its watch was started for */
    int i;
    for (i = 0; i < AMBUSHES; i++) {
        if (strcmp(gp->currentMapName, kAmbush[i].map) != 0) {
            continue;
        }
        /* (tests, $TTYD_RULE_TRACE: the setting asked as the room loads) */
        portRuleTrace("remake_ambushes", portRemakeMap(PORT_RM_AMBUSHES), "%s: the ambush %s", kAmbush[i].map,
                      wanted(i) ? "waits" : swGet(kAmbush[i].flag) ? "is over" : "left out");
        if (!wanted(i) || (gp->mapEventId != 0 && gp->mapEventId == sFor)) {
            return;
        }
        sFor = gp->mapEventId;
        evtEntry(i == AT_BUSH ? rm_bush_ambush : rm_grotto_ambush, 0, 0);
        if (i == AT_BUSH) {
            evtEntry(rm_bush_shakes, 0, 0);
        }
        return;
    }
}
