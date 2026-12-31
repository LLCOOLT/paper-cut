/* level_hold_test.c's stand-ins: the rest of the game that levels_aurora.c and map_edits_pc.c name. Each answers 0. */
#define S(name) \
    long long name(void) { return 0; }
#define D(name) long long name[512];
// clang-format off
S(animGroupBaseAsync) S(animPoseGetAnimBaseDataPtr) S(animPoseGetAnimPosePtr) S(animPoseSetAnim) S(camGetPtr)
S(caseDelete) S(dispEntry) S(enemy_common_dead_event) S(evtCheckID) S(evtDeleteID) S(evtEntry) S(evtGetFloat)
S(evtGetValue) S(evtGetWork) S(evtSetValue) S(evt_bero_mapchange) S(evt_fade_set_mapchange_type) S(evt_item_entry)
S(evt_mario_cam_off) S(evt_mario_cont_onoff) S(evt_mario_get_pos) S(evt_mario_key_onoff) S(evt_mario_normalize)
S(evt_mario_paper_pose_dokan) S(evt_mario_set_pos) S(evt_mario_wait_landon) S(evt_mobj_badgeblk) S(evt_mobj_brick)
S(evt_mobj_jumpstand_blue) S(evt_mobj_recovery_blk) S(evt_mobj_save_blk) S(evt_mobj_signboard)
S(evt_mobj_switch_blue) S(evt_msg_print) S(evt_npc_entry) S(evt_npc_set_anim) S(evt_npc_set_position)
S(evt_npc_set_ry) S(evt_npc_set_tribe) S(evt_npc_setup) S(evt_npc_start_for_event) S(evt_npc_stop_for_event)
S(evt_pouch_add_coin) S(evt_pouch_add_item) S(evt_pouch_get_coin) S(evt_run_case_evt) S(evt_snd_sfxon_3d)
S(evt_win_coin_off) S(evt_win_coin_on) S(evt_win_coin_wait) S(evt_win_other_select) S(getScreenPoint)
S(hitCheckFilter) S(hitGetName) S(hitNameToPtr) S(hitObjFlagOff) S(hitObjFlagOn) S(iconDispGxAlpha) S(itemDelete)
S(keyGetButtonTrg) S(keyGetDirTrg) S(mapBlendOff) S(mapBlendOff2) S(mapFogOff) S(mapFogOn) S(mapGetMapObj)
S(mapGetWork) S(mapGrpFlagOff) S(mapGrpFlagOn) S(mapSetBlend) S(mapSetBlend2) S(mapSetFog) S(marioStSystemLevel)
S(mobjCalcMtx) S(mobjDelete) S(mobjEntry) S(mobjNameToPtr) S(mobjNameToPtrNoAssert) S(msgSearch)
S(msgWindow_ForceClose) S(npcDelete) S(npcGetWorkPtr) S(npcNameToPtr_NoAssert) S(npcStartForEvent)
S(npcStopForEvent) S(npcTribe) S(partyGetPtr) S(partyKeyOn) S(portEvtRemakeText) S(portFileWriteClose)
S(portFileWriteOpen) S(portFopen) S(portItemGetWork) S(portMenuButtons) S(portMenuPoint) S(portMenuTapPeek)
S(portMenuTapTake) S(portMenuTapZone) S(portMobjGetWork) S(portModeGoal) S(portModeHoldingBlack)
S(portModeHudBoxesBottom) S(portModeHudReserveUnder) S(portModePlayed) S(portModeRank) S(portModeStartRefusal)
S(portModsSetMessage) S(portMovesLend) S(portMovesOfStory) S(portOpenSpeech) S(portPsndBgmCount) S(portPsndBgmName)
S(portRemakeMap) S(portRemakeMapKey) S(portRemakeMapsLive) S(portReplayActive) S(portResultsActions)
S(portResultsBegin) S(portResultsButtonAt) S(portResultsClosing) S(portResultsFell) S(portResultsNewBest)
S(portResultsNextLabel) S(portResultsPickedBy) S(portResultsRetryLabel) S(portResultsShow) S(portResultsStat)
S(portResultsSubtitle) S(portResultsTime) S(portResultsUp) S(portRuleTrace) S(portSettingsUserPath)
S(portStateSyncHostWorld) S(portStateSyncLinked) S(portStateSyncOn) S(portStatusWinSnap) S(portSymbolName)
S(portTextFromGame) S(portUiCursor) S(portUiDialogFade) S(portUiFade) S(portUiFlat) S(portUiGameFormat)
S(portUiGameText) S(portUiHalfWidth) S(portUiKey) S(portUiOpenAge) S(portUiSfx) S(portUiText) S(portUiTextLines)
S(portUiTitleTab) S(portUiTouchPlace) S(portViewMirrored) S(psndBGMOn) S(seqCheckSeq) S(seqSetSeq) S(ssBattleBusy)
S(swByteGet) S(swByteSet) S(swGet) S(swSet) S(portBeroCaseRefresh) S(portRemakePipeAt) S(portRemakePipeEntrance)
S(portRemakeShortcutEntrance) S(portRemakeShortcutTo) S(portRemakeHousePipe) S(portRemakePipesRule) S(portRemakeMapExtras) S(portRemakeSidePipes)
S(portRemakePipeStory) S(portRemakeMapRule) S(portRemakePipesFrame)
D(areaDataPtr) D(itemDataTable) D(npc_ai_type_table) D(partyCtrlNo)
void* portKeptOpen(const char* path, const char* mode, int* read) { /* (no file: a first start) */
    (void)path, (void)mode;
    *read = 1;
    return 0;
}
double ttyd_sin(double x) { return x * 0.0; }
