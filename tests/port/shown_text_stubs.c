/* What evt_msg.c and restorations_pc.c name beside what shown_text_test.c looks at: never reached there (no prototypes
 * on purpose, so nothing here has to follow the game's headers). */
#include <stdio.h>
#include <stdlib.h>

#define STUB(name)                                                                                                     \
    void name(void) {                                                                                                  \
        printf("FAIL: %s was called\n", #name);                                                                        \
        exit(1);                                                                                                       \
    }

STUB(BattleGetUnitPtr)
STUB(BattleTransID)
STUB(BtlUnit_GetTalkTogePos)
STUB(animPoseEntry)
STUB(animPoseGetAnimBaseDataPtr)
STUB(animPoseGetAnimPosePtr)
STUB(animPoseGetCurrentAnim)
STUB(animPoseSetAnim)
STUB(evtGetFloat)
STUB(evtNpcNameToPtr)
STUB(getScreenPoint)
STUB(marioGetExtraPartyId)
STUB(marioGetPartyId)
STUB(marioGetPtr)
STUB(msgWindow_Add)
STUB(msgWindow_Continue)
STUB(msgWindow_Entry)
STUB(msgWindow_ForceClose)
STUB(msgWindow_Repeat)
STUB(partyGetPtr)
STUB(portAloneSceneNeedsPartner)
STUB(portClueRead)
STUB(portCoopTextOpened)
STUB(portLuigiRelease)
STUB(portMsgAdd)
STUB(portMsgAnswered)
STUB(portMsgPrintf)
STUB(portMsgSelectText)
STUB(portNpcFieldWork)
STUB(portOpenMuteLine)
STUB(portRemakeShotMsg)
STUB(portRemakeTalkAdded)
STUB(portRemakeTalkLabel)
STUB(portRemakeTalkOpened)
STUB(portSettingsDeclare)
STUB(portSettingsFind)
STUB(portStateSyncSceneSelect)
STUB(portStateSyncSceneText)
STUB(portViewMirrored)
STUB(windowCheckID)
STUB(windowDeleteID)
STUB(windowGetPointer)

void* _battleWorkPointer;
char npcTribe[1 << 16];
char nanNPCWork[1 << 16];
float __fabsf(float x) {
    return x < 0.0f ? -x : x;
}
