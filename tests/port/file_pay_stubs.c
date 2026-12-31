/* file_pay_test.c's stand-ins: the rest of the game that the modes it pays from name. Each answers 0, a text itself. */
#define S(name) \
    long long name(void) { return 0; }
#define D(name) long long name[512];
const char* portTr(const char* english) { return english; }
const char* portTrGame(const char* english) { return english; }
double ttyd_sin(double x) { return x * 0.0; }
double ttyd_cos(double x) { return x * 0.0; }
const char* portPgTr(const char* english) { return english; }
const char* msgSearch(const char* key) { return key != 0 ? key : ""; }
const char* portUiGameFormat(const char* format, ...) { return format; }
void* marioGetPtr(void) {
    static long long mario[1024];
    return mario;
}
// clang-format off
S(BattleActionCommandGetDefenceResult) S(BattleAudienceSoundBooing) S(BattleAudienceSoundCheer)
S(BattleAudienceSoundWhistle) S(BattleAudience_GetAudienceNum) S(BtlUnit_GetACPossibility) S(BtlUnit_SetStatus)
S(C_MTXCopy) S(GXBegin) S(GXClearVtxDesc) S(GXColor1u32) S(GXLoadPosMtxImm) S(GXPosition3f32) S(GXSetAlphaCompare)
S(GXSetBlendMode) S(GXSetChanCtrl) S(GXSetCullMode) S(GXSetCurrentMtx) S(GXSetFog) S(GXSetNumChans)
S(GXSetNumTevStages) S(GXSetNumTexGens) S(GXSetTevAlphaIn) S(GXSetTevAlphaOp) S(GXSetTevColor) S(GXSetTevColorIn)
S(GXSetTevColorOp) S(GXSetTevOp) S(GXSetTevOrder) S(GXSetTevSwapMode) S(GXSetVtxAttrFmt) S(GXSetVtxDesc)
S(GXSetZCompLoc) S(GXSetZMode) S(_swClear) S(_swGet) S(camGetPtr) S(dispCalcZ) S(dispEntry) S(evtEntry)
S(evtSetValue) S(evt_bero_get_info) S(evt_bero_info_run) S(evt_map_entry_airport_harbor) S(evt_map_playanim)
S(evt_mario_key_onoff) S(evt_mario_set_pos) S(evt_msg_continue) S(evt_msg_print) S(evt_msg_select)
S(evt_npc_battle_start) S(evt_npc_entry) S(evt_npc_flag_onoff) S(evt_npc_get_battle_result)
S(evt_npc_get_battle_rule_keep_result) S(evt_npc_set_anim) S(evt_npc_set_battle_info) S(evt_npc_set_battle_rule)
S(evt_npc_set_position) S(evt_npc_set_tribe) S(evt_npc_setup) S(evt_npc_wait_battle_end) S(evt_party_set_pos)
S(evt_pouch_add_coin) S(evt_pouch_add_item) S(evt_pouch_get_coin) S(evt_snd_bgmon) S(evt_win_coin_off)
S(evt_win_coin_on) S(evt_win_coin_wait) S(evt_win_other_select) S(fadeIsFinish) S(getScreenPoint) S(hitNameToPtr)
S(hitObjGetPos) S(marioChkCtrl) S(marioChkSts) S(marioGetParty) S(marioPartyEntry) S(marioPartyKill)
S(marioShipForceStop) S(marioStGetSystemLevel) S(marioStSystemLevel) S(npcNameToPtr_NoAssert) S(npcSetupBattleInfo)
S(partyChkJoin) S(partyGetPtr) S(partyJoin) S(portAchievementCounterAdd) S(portBattleRecapLast)
S(portBattlexStyleCounts) S(portBrothersOn) S(portChapterActive) S(portChapterSelectUnlocked) S(portCoopNotice)
S(portCoopPlayers) S(portDifficultyOverride) S(portDirectFoundListed) S(portDuoActive) S(portDuoEnabled)
S(portEnemyVariantArm) S(portEnemyVariantInit) S(portExhibitionName) S(portExhibitionTeamFighter)
S(portExhibitionTeamSetup) S(portGameLayout) S(portHubLeave) S(portHubState) S(portLabOn) S(portLockstepClock)
S(portLockstepDay) S(portMapEditsCast) S(portMapEditsFloor) S(portMapEditsLevelAdd) S(portMapEditsLevelClear)
S(portMapEditsLevelCounts) S(portMapEditsLevelOn) S(portMapEditsLevelReset) S(portMapEditsPutMario) S(portMapMessage)
S(portMapThingInit) S(portMembersLend) S(portMembersReturn) S(portModHostAddHook) S(portModeFadeToMap)
S(portModeFadeToMapCancel) S(portModeHoldBlackAfterBattle) S(portModeHoldBlackToBattle) S(portModeLeaveName)
S(portModeLendGear) S(portModeLendRevise) S(portModeOn) S(portModeRunRaidFrame) S(portModeRunRaidGuard)
S(portModeStartRefusal) S(portModeStartWaits) S(portModeStatus) S(portModsAddHostMap) S(portModsMessageWidth)
S(portModsSetHostMapText) S(portModsSetMessage) S(portMovesLend) S(portMsgWaiting) S(portMsgWindowUp)
S(portOnlineMenuName) S(portPartyFieldReady) S(portPgAddTexts) S(portPm64JoinHold) S(portPracticeFileLoads)
S(portPracticeTainted) S(portRaidLobbyFetch) S(portRaidLobbyFetched) S(portReplayActive) S(portReplayPlaying)
S(portResultsActions) S(portResultsBattleStats) S(portResultsBegin) S(portResultsCode) S(portResultsFell)
S(portResultsRetryLabel) S(portResultsReward) S(portResultsRewardMade) S(portResultsShow) S(portResultsSplit)
S(portResultsSplitNote) S(portResultsStamp) S(portResultsStat) S(portResultsStatInt) S(portResultsSubtitle)
S(portResultsSubtitleInts) S(portResultsTime) S(portRoomFirstWay) S(portRoomShakes) S(portRunStatsBegin)
S(portSettingsDeclare) S(portSettingsFind) S(portShotRequest) S(portShotRequestIn) S(portSpecialLending)
S(portRecordOwed) S(portStateSyncBattleIsA) S(portStateSyncCoopGuest)
S(portStateSyncHostWorld) S(portStateSyncSharedBattle) S(N_marioSetBottomlessRespawnPos) S(psndGetFlag)
S(portStateSyncCode) S(portStateSyncHost) S(portStateSyncJoin) S(portStateSyncLeave)
S(portStateSyncLinked) S(portStateSyncListAs) S(portStateSyncListTag) S(portStateSyncListVersionTagged)
S(portStateSyncNote) S(portStateSyncOn) S(portStateSyncOthersAway) S(portStateSyncPaid) S(portStateSyncPartyRole)
S(portStateSyncWatcher)
S(portStateSyncPlayerName) S(portStateSyncPlayersNow) S(portStateSyncRaidSend) S(portStateSyncRaidTake)
S(portStateSyncTestRoomList) S(portStateSyncTitleSource) S(portStateSyncWatchNext) S(portStatusWinSnap)
S(portStoryPast) S(portTattlesPlusRaid) S(portTestExit) S(portTextFromGame) S(portTowerAutoGatesOff)
S(portTowerAutoInit) S(portTowerGilt) S(portTowerRoomLook) S(portTrLanguage) S(portVersusOn) S(portViewMirrored)
S(pouchAddAP) S(pouchCheckItem) S(pouchGetHP) S(pouchGetHammerLv) S(pouchGetHaveItemCnt) S(pouchGetJumpLv)
S(pouchGetMaxHP) S(pouchReviseMarioParam) S(pouchRevisePartyParam) S(psndSFXOn) S(seqCheckSeq) S(seqSetSeq)
S(portStateSyncPhase) S(ssKeysGive) S(ssMapNameOk) S(ssNetIsHost) S(ssNetMe) S(ssNetMs) S(ssPeerOf) S(winGetPtr)

D(_battleWorkPointer) D(areaDataPtr) D(gPortBadgeComboMade) D(gPortMerchantStockHook) D(gPortTroublePlaybill)
D(itemDataTable) D(partyCtrlNo)
