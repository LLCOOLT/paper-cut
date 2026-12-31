/* A native test plays the battle's own scripts for real (evtmgr.c, evtmgr_cmd.c, battle_event_cmd.c and what they call)
 * with no game around them: this file is the rest. The maths, the memory and the stage; what's only seen or heard does
 * nothing; the port's hooks (online, co-op, the open world) change nothing. */
#include "battle/battle.h"
#include "battle/battle_camera.h"
#include "battle/battle_stage.h"
#include "battle/battle_sub.h"
#include "driver/animdrv.h"
#include "evt/evt_audience.h"
#include "evt/evt_cmd.h"
#include "evt/evt_snd.h"
#include "manager/evtmgr.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static GlobalWork sGp;
GlobalWork* gp = &sGp;
s32 _mariostSystemLevel;
static PouchData sPouch;
PouchData* pouchGetPtr(void) {
    sPouch.level = 99; /* (above every foe's: no Star Points to count) */
    return &sPouch;
}
BattleStage* BattleStageGetPtr(void) { return &_battleWorkPointer->stage; }
void* __memAlloc(s32 heap, u32 size) { return (void)heap, calloc(1, size); }
void __memFree(s32 heap, void* p) { (void)heap, free(p); }
#if VERSION >= VERSION_US /* (memory.h: the heap's base first, in US and PAL) */
void* (_mapAlloc)(void* base, u32 size) { return (void)base, calloc(1, size); }
void (_mapFree)(void* base, void* p) { (void)base, free(p); }
void* mapalloc_base_ptr;
#else
void* _mapAlloc(u32 size) { return calloc(1, size); }
void _mapFree(void* p) { free(p); }
#endif
s32 _GetStatusPoseType(void* unit) { return (void)unit, BTL_POSE_STAY; }

#undef sin
#undef cos
#undef atan2
double ttyd_sin(double x) { return sin(x); }
double ttyd_cos(double x) { return cos(x); }
s32 irand(s32 n) { return (void)n, 0; }
f32 reviseAngle(f32 a) { return a < 0.0f ? a + 360.0f : a >= 360.0f ? a - 360.0f : a; }
f32 intplGetValue(s32 mode, f32 from, f32 to, s32 at, s32 of) { return (void)mode, from + (to - from) * (f32)at / (f32)of; }
f32 distABf(f32 x1, f32 y1, f32 x2, f32 y2) { return sqrtf((x2 - x1) * (x2 - x1) + (y2 - y1) * (y2 - y1)); }
f32 angleABf(f32 x1, f32 y1, f32 x2, f32 y2) { return (f32)(atan2(x2 - x1, y1 - y2) * 180.0 / M_PI); } /* (0 to -y, 90 to +x) */
void movePos(f32* x, f32* y, f32 dist, f32 angle) {
    *x += dist * (f32)sin(angle * M_PI / 180.0), *y -= dist * (f32)cos(angle * M_PI / 180.0);
}

/* --- script commands that only show or sound */
#define NO_SHOW(name) \
    USER_FUNC(name) { return (void)event, (void)isFirstCall, EVT_RETURN_DONE; }
NO_SHOW(evt_btl_camera_set_mode)
NO_SHOW(evt_btl_camera_set_homing_unit)
NO_SHOW(evt_btl_camera_set_homing_unitparts)
NO_SHOW(evt_btl_camera_set_moveSpeedLv)
NO_SHOW(evt_btl_camera_set_zoom)
NO_SHOW(evt_btl_camera_set_posoffset)
NO_SHOW(evt_btl_camera_shake_h)
NO_SHOW(evt_audience_ap_recovery)
NO_SHOW(evt_audience_acrobat_notry)
NO_SHOW(evt_snd_sfxon)
NO_SHOW(evt_eff)
NO_SHOW(evt_msg_print)

/* --- hooks and shows that do nothing (0) */
void* portOpenChildScript(EventEntry* event, void* script) { return (void)event, script; }
int portOpenStoryCase(int story, int step, int less) { return (void)step, (void)less, story; }
AnimationPose* animPoseGetAnimPosePtr(s32 poseId) {
    static AnimationPose sStill; /* (one that stands still: nothing waits for it) */
    return (void)poseId, &sStill;
}
s32 BattleActionCommandGetDifficulty(BattleWork* work) { return (void)work, 0; }
s32 psndSFXOn_3D(const char* name, Vec* position) { return (void)name, (void)position, 0; }
void psndSFX_pit(s32 id, s16 pitch) { (void)id, (void)pitch; }
void psndSFX_vol(s32 id, u8 vol) { (void)id, (void)vol; }
u8 psndSFX_get_vol(s32 id) { return (void)id, 0; }
s32 portRulesEnemyLevel(s32 kind, s32 level) { return (void)kind, level; }
s32 portEnemyVariantEntryHp(s32 kind, s32 hp) { return (void)kind, hp; }
s32 portEnemyHp(s32 hp) { return hp; }
s32 portLevelSyncHp(s32 hp, s32 level) { return (void)level, hp; }
s32 portLevelSyncLevel(s32 level) { return level; }
void BattleDamageDirect(s32 id, BattleUnit* target, BattleUnitPart* part, s32 hp, s32 fp, u32 result, u32 pattern, s32 flag) {
    (void)id, (void)target, (void)part, (void)hp, (void)fp, (void)result, (void)pattern, (void)flag;
}
void BattleStatusIconInit(BattleUnit* unit) { (void)unit; }
void BattleStatusIconDelete(BattleUnit* unit) { (void)unit; }
void btl_camera_shake_h(s32 pri, f32 a, f32 b, s32 n, s32 type) { (void)pri, (void)a, (void)b, (void)n, (void)type; }
#define NOTHING(name) \
    int name() { return 0; }
NOTHING(evt_msg_init)
NOTHING(portStateSyncNpcTargetBegin)
NOTHING(portCoopNpcTargetBegin)
NOTHING(portStateSyncBattleEvtBegin)
NOTHING(portApEvtBegin)
NOTHING(portTroubleEvtBegin)
NOTHING(portTraceCmd)
NOTHING(portApEvtCommand)
NOTHING(portDmUserFunc)
NOTHING(portTroubleEvtEnd)
NOTHING(portApEvtEnd)
NOTHING(portStateSyncBattleEvtEnd)
NOTHING(portCoopNpcTargetEnd)
NOTHING(portStateSyncNpcTargetEnd)
NOTHING(pixlBtlAfterMove)
NOTHING(pixlBtlUnitGone)
NOTHING(portSpmPixlUnitMade)
NOTHING(portAcFramesEnd)
NOTHING(portAcFramesTarget)
NOTHING(portTroubleSwitchMark)
NOTHING(portTroubleSwitchMarked)
NOTHING(portGameplus)
NOTHING(btlDispPoseAnime)
NOTHING(btlDispChangeAnime)
NOTHING(portDmHold)
NOTHING(portPlayAsVoiceUnit)
NOTHING(portRemakeModelsOn)
NOTHING(portSettingsDeclare)
NOTHING(portRulesExp)
NOTHING(portCoopPartnersEnemyExp)
NOTHING(portRunRulesNoStarPoints)
NOTHING(portAcCueJump)
NOTHING(btlDispEntAnime)
NOTHING(portEnemyVariantFormationEntry)
NOTHING(portEnemyVariantSpawn)
int gPortDmLive;
