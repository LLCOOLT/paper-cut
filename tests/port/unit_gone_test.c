/* Native test: the battle scripts' commands on a unit that is gone (battle_event_cmd.c). A boss's script keeps the numbers of
 * the units he brought along (Cortez his four weapons'); one taken out of the fight another way than his script knows is an
 * empty place, and the command read or wrote through nothing: a crash at the winning blow. */
#include "battle/battle.h"
#include "battle/battle_event_cmd.h"
#include "battle/battle_unit.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"

#include <stdio.h>
#include <string.h>

BattleWork* _battleWorkPointer; /* (its units, all there is of it here) */
static BattleUnit sThere;
static EvtWord sVar[4];
static int sBad, sRan;

BattleUnit* BattleGetUnitPtr(BattleWork* wp, s32 id) { return (void)wp, id == 1 ? &sThere : NULL; }
s32 BattleTransID(EventEntry* event, s32 id) { return (void)event, id; }
EvtWord evtGetValue(EventEntry* event, EvtWord v) { return (void)event, v; }
f32 evtGetFloat(EventEntry* event, EvtWord v) { return (void)event, (f32)v; }
EvtWord evtSetValue(EventEntry* event, EvtWord var, EvtWord v) { return (void)event, sVar[var] = v; }
f32 evtSetFloat(EventEntry* event, EvtWord var, f32 v) { return (void)event, sVar[var] = (EvtWord)v, v; }
void* BtlUnit_GetData(BattleUnit* unit, s32 tag) { return (void)tag, unit->kindParams; } /* (reads the unit, as the game's) */
s32 BattleRunHitEventDirect(BattleUnit* unit, s32 code, void* evt) { return (void)code, (void)evt, unit->damageCode = 77, sRan++; }

static void ask(const char* what, int (*f)(EventEntry*, BOOL), EvtWord unit, EvtWord a, EvtWord b, EvtWord c, EvtWord want) {
    EvtWord args[4] = {unit, a, b, c};
    EventEntry e;
    memset(&e, 0, sizeof(e));
    e.args = args;
    sVar[0] = sVar[1] = 99;
    printf("  %s, unit %s\n", what, unit == 1 ? "there" : "gone");
    fflush(stdout); /* (a crash: the last line says at what) */
    if (f(&e, TRUE) != EVT_RETURN_DONE || sVar[1] != want) {
        printf("FAIL: %s: %d, not %d\n", what, (int)sVar[1], (int)want);
        sBad = 1;
    }
}

int main(void) {
    int u;
    sThere.work[3] = 5;
    for (u = 1; u <= 2; u++) {
        const int gone = u == 2;
        ask("SetUnitWork", btlevtcmd_SetUnitWork, u, 2, 40, 0, 99);
        ask("AddUnitWork", btlevtcmd_AddUnitWork, u, 2, 2, 0, 99);
        ask("GetUnitWork", btlevtcmd_GetUnitWork, u, 2, 1, 0, gone ? 0 : 42);
        ask("SetUnitWorkFloat", btlevtcmd_SetUnitWorkFloat, u, 4, 3, 0, 99);
        ask("GetUnitWorkFloat", btlevtcmd_GetUnitWorkFloat, u, 4, 1, 0, gone ? 0 : 3);
        ask("GetDataFromDataTable", btlevtcmd_GetDataFromDataTable, u, 1, 71, 0, 0);
        ask("RunHitEventDirect", btlevtcmd_RunHitEventDirect, u, 0, 0, 0, 99);
    }
    if (sRan != 1 || sThere.work[2] != 42 || sThere.work[3] != 5) {
        printf("FAIL: %d reactions run, work %d %d\n", sRan, (int)sThere.work[2], (int)sThere.work[3]);
        sBad = 1;
    }
    printf("unit_gone_test: %s\n", sBad ? "FAIL" : "ok");
    return sBad;
}
