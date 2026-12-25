/* friends_ask_test: the battle's Change Partner list, the game's own (battle_seq_command.c's static table maker) */
#include "../../src/battle/battle_seq_command.c"

BattleWork* _battleWorkPointer = NULL;

/* the rows' kinds as the menu made them; their count */
int friendsBattleRows(int* kinds, int max) {
    static BattleWork sWork;
    int i, n;
    _battleWorkPointer = &sWork;
    memset(&sWork.commandMenu, 0, sizeof(sWork.commandMenu));
    n = _btlcmd_MakePartyTable(&sWork);
    for (i = 0; i < n && i < max; i++) {
        kinds[i] = sWork.commandMenu.party[i].kind;
    }
    return n;
}
