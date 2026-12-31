/* minigame_speed_dance.c's stand-ins: the rest of the game that TEC's room names. The walk calls none of them but
 * portInputDanceCue; the others' addresses are the script's words. */
#define S(name) \
    long long name(void) { return 0; }
#define D(name) long long name[8];
double ttyd_sin(double x) { return x * 0.0; }
double ttyd_cos(double x) { return x * 0.0; }
// clang-format off
S(C_MTXConcat) S(C_MTXCopy) S(C_MTXIdentity) S(C_MTXLookAt) S(C_MTXOrtho) S(C_MTXRotRad) S(C_MTXScale) S(C_MTXTrans)
S(DCFlushRange) S(GXBegin) S(GXClearVtxDesc) S(GXCopyTex) S(GXGetCullMode) S(GXGetProjectionv) S(GXGetScissor)
S(GXGetTexBufferSize) S(GXGetViewportv) S(GXInitTexObj) S(GXInitTexObjLOD) S(GXLoadPosMtxImm) S(GXLoadTexMtxImm)
S(GXLoadTexObj) S(GXPixModeSync) S(GXPosition3f32) S(GXPosition3s16) S(GXSetAlphaCompare) S(GXSetBlendMode)
S(GXSetChanAmbColor) S(GXSetChanCtrl) S(GXSetChanMatColor) S(GXSetCullMode) S(GXSetCurrentMtx) S(GXSetNumChans)
S(GXSetNumTevStages) S(GXSetNumTexGens) S(GXSetProjection) S(GXSetProjectionv) S(GXSetScissor) S(GXSetTevAlphaIn)
S(GXSetTevAlphaOp) S(GXSetTevColor) S(GXSetTevColorIn) S(GXSetTevColorOp) S(GXSetTevOrder) S(GXSetTexCoordGen2)
S(GXSetTexCopyDst) S(GXSetTexCopySrc) S(GXSetViewport) S(GXSetVtxAttrFmt) S(GXSetVtxDesc) S(GXSetZCompLoc)
S(GXSetZMode) S(GXTexCoord2f32) S(GXTexCoord2s16) S(N_evt_sub_status_gauge_force_update) S(_mapAlloc)
S(animPoseDrawMtx) S(animPoseMain) S(animPoseSetAnim) S(animPoseSetLocalTime) S(animPoseSetMaterialFlagOff)
S(bero_case_entry) S(bero_close_door_play_se) S(bero_open_door_play_se) S(camGetCurPtr) S(camGetPtr) S(dispEntry)
S(effPeachFukidashiEntry) S(effSetName) S(effSetPeachFukiBatu) S(evtGetFloat) S(evtSetFloat) S(evtSetValue)
S(evt_bero_exec_wait) S(evt_bero_get_info) S(evt_bero_info_run) S(evt_bero_mapchange) S(evt_cam3d_evt_off)
S(evt_cam3d_evt_set) S(evt_eff_fukidashi) S(evt_eff_softdelete) S(evt_fade_end_wait) S(evt_fade_entry) S(evt_fade_in)
S(evt_fade_out) S(evt_fade_set_mapchange_type) S(evt_fade_softfocus_onoff) S(evt_fade_tec_onoff) S(evt_map_checkanim)
S(evt_map_pauseanim) S(evt_map_playanim) S(evt_map_replayanim) S(evt_map_set_blend) S(evt_mapobj_flag_onoff)
S(evt_mapobj_get_position) S(evt_mapobj_rotate) S(evt_mapobj_scale) S(evt_mapobj_trans) S(evt_mario_adjust_dir)
S(evt_mario_dispflag_onoff) S(evt_mario_get_dispdir) S(evt_mario_get_mode) S(evt_mario_get_party) S(evt_mario_get_pos)
S(evt_mario_jump_pos) S(evt_mario_key_onoff) S(evt_mario_kill_party) S(evt_mario_mov_pos) S(evt_mario_mov_pos2)
S(evt_mario_set_dir) S(evt_mario_set_dispdir) S(evt_mario_set_mode) S(evt_mario_set_party) S(evt_mario_set_pos)
S(evt_mario_set_pose) S(evt_mario_set_reardir) S(evt_mario_wait_move_end) S(evt_memcard_save_wrapper)
S(evt_msg_continue) S(evt_msg_print) S(evt_msg_print_party) S(evt_msg_select) S(evt_msg_toge) S(evt_npc_entry)
S(evt_npc_flag_onoff) S(evt_npc_get_position) S(evt_npc_move_position) S(evt_npc_pera_onoff) S(evt_npc_set_anim)
S(evt_npc_set_autotalkpose) S(evt_npc_set_color) S(evt_npc_set_height) S(evt_npc_set_position) S(evt_npc_set_ry)
S(evt_npc_set_tribe) S(evt_npc_set_width) S(evt_npc_setup) S(evt_npc_status_onoff) S(evt_party_move_pos2)
S(evt_party_run) S(evt_party_set_dir) S(evt_party_set_pos) S(evt_party_stop) S(evt_peach_set_condition)
S(evt_port_movie_start) S(evt_port_movie_wait) S(evt_pouch_all_party_recovery) S(evt_pouch_mario_recovery)
S(evt_run_case_evt) S(evt_seq_wait) S(evt_shuryolight_init) S(evt_snd_bgmoff) S(evt_snd_bgmoff_f) S(evt_snd_bgmon)
S(evt_snd_envoff_f) S(evt_snd_envon) S(evt_snd_envon_f) S(evt_snd_set_rev_mode) S(evt_snd_sfx_all_stop)
S(evt_snd_sfx_vol) S(evt_snd_sfxoff) S(evt_snd_sfxon) S(evt_snd_sfxon_3d) S(evt_sub_get_stopwatch)
S(evt_sub_intpl_msec_get_value) S(evt_sub_intpl_msec_init) S(evt_sub_random) S(intplGetValue) S(keyGetButtonTrg)
S(marioChgPose) S(marioChgPoseTime) S(marioGetPtr) S(npcNameToPtr) S(portInputDanceCue) S(portSceneSkipListening)
S(psndBGMStartCheck) S(reviseAngle) S(smartAlloc)
int ttyd_rand(void) { return 0; }
D(evt_shuryolight_run_evt) D(evt_sub_stopwatch) D(mapalloc_base_ptr) D(npc_init_evt) D(shuryolight_head_normal)
D(shuryolight_pow_normal) D(shuryolight_tue_normal)
